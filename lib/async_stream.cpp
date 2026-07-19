/**
 * @file async_stream.cpp
 * @brief Implementasi Boost.Beast async HTTPS streaming engine.
 *
 * STEP 5 dari flow: download audio stream secara asinkron dari URL
 * yang didapat dari sidecar, lalu pipe ke FFmpeg.
 *
 * Build flags:
 *   -lboost_system -lssl -lcrypto -lpthread
 *   -DBOOST_ASIO_NO_DEPRECATED (opsional, untuk suppress deprecated warnings)
 */

#include "async_stream.h"
#include <boost/beast/core.hpp>
#include <boost/beast/http.hpp>
#include <boost/beast/ssl.hpp>
#include <boost/beast/version.hpp>
#include <boost/asio/connect.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <boost/asio/ssl/error.hpp>
#include <boost/asio/ssl/stream.hpp>
#include <boost/asio/steady_timer.hpp>
#include <boost/asio/strand.hpp>
#include <boost/asio/thread_pool.hpp>
#include <boost/asio/post.hpp>
#include <iostream>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <regex>
#include <cstring>

namespace beast = boost::beast;
namespace http  = beast::http;
namespace net   = boost::asio;
namespace ssl   = net::ssl;
using tcp       = net::ip::tcp;

namespace beast_stream {
bool validate_magic_bytes(const uint8_t* data, size_t size) {
    if (size < 4) return false;
    // WebM (Matroska): 0x1A 0x45 0xDF 0xA3
    if (data[0] == 0x1A && data[1] == 0x45 && data[2] == 0xDF && data[3] == 0xA3) {
        return true;
    }
    // MP4/M4A (ftyp box): offset 4-7 = "ftyp"
    if (size >= 8 && data[4] == 'f' && data[5] == 't' && data[6] == 'y' && data[7] == 'p') {
        return true;
    }
    // Ogg: "OggS"
    if (data[0] == 'O' && data[1] == 'g' && data[2] == 'g' && data[3] == 'S') {
        return true;
    }
    // FLAC: "fLaC"
    if (data[0] == 'f' && data[1] == 'L' && data[2] == 'a' && data[3] == 'C') {
        return true;
    }
    // MP3: Frame sync (0xFF 0xFB, 0xFF 0xF3, 0xFF 0xF2) atau ID3 tag
    if (data[0] == 0xFF && (data[1] & 0xE0) == 0xE0) {
        return true;
    }
    if (size >= 3 && data[0] == 'I' && data[1] == 'D' && data[2] == '3') {
        return true;
    }
    // WAV: "RIFF"
    if (data[0] == 'R' && data[1] == 'I' && data[2] == 'F' && data[3] == 'F') {
        return true;
    }
    // AAC ADTS: 0xFF 0xF1 or 0xFF 0xF9
    if (data[0] == 0xFF && (data[1] == 0xF1 || data[1] == 0xF9)) {
        return true;
    }
    return false;
}

struct ParsedUrl {
    std::string scheme;
    std::string host;
    std::string port;
    std::string target;  //path + query
};

static ParsedUrl parse_stream_url(const std::string& url) {
    ParsedUrl result;
    
    static const std::regex url_regex(R"(^(https?)://([^/:?#]+)(?::(\d+))?(\/[^#]*)?$)",std::regex::icase);

    std::smatch match;
    
    if (std::regex_search(url, match, url_regex)) {
        result.scheme = match[1].str();
        result.host = match[2].str();
        result.port = match[3].matched ? match[3].str() : (result.scheme == "https" ? "443" : "80");
        result.target = match[4].matched ? match[4].str() : "/";
    }
    return result;
}

struct AsyncStreamEngine::Impl {
    net::io_context ioc;
    std::vector<std::thread> threads;
    net::executor_work_guard<net::io_context::executor_type> work_guard;
    std::atomic<size_t> active_streams{0};
    std::atomic<bool> cancelled{false};

    explicit Impl(size_t num_threads) : work_guard(net::make_work_guard(ioc)) {
        
        threads.reserve(num_threads);
        
        for (size_t i = 0; i < num_threads; ++i) {
            threads.emplace_back([this]() {
                ioc.run();
            });
        }
    }
    ~Impl() {
        work_guard.reset();
        ioc.stop();
        for (auto& t : threads) {
            if (t.joinable()) t.join();
        }
    }
};
AsyncStreamEngine::AsyncStreamEngine(size_t num_threads) : impl_(std::make_unique<Impl>(num_threads)) {}
AsyncStreamEngine::~AsyncStreamEngine() = default;

void AsyncStreamEngine::cancel_all() {
    impl_->cancelled.store(true);
}

size_t AsyncStreamEngine::active_count() const {
    return impl_->active_streams.load();
}

StreamResult AsyncStreamEngine::stream(const std::string& url, ChunkCallback on_chunk, const StreamConfig& config, ProgressCallback on_progress) {
    StreamResult result;
    impl_->active_streams.fetch_add(1);
    // RAII guard untuk decrement active count (STEP 10)
    struct ActiveGuard {
        std::atomic<size_t>& counter;
        ~ActiveGuard() { counter.fetch_sub(1); }
    } guard{impl_->active_streams};
    auto parsed = parse_stream_url(url);
    if (parsed.host.empty()) {
        result.status = StreamStatus::ConnectionFailed;
        result.error_message = "Failed to parse URL";
        return result;
    }

    bool is_https = (parsed.scheme == "https");

    try {
        // Buat io_context lokal untuk operasi sinkron (blocking dari sisi caller)
        // tapi internal tetap menggunakan Beast async patterns
        net::io_context local_ioc;
        // SSL context setup
        ssl::context ssl_ctx(ssl::context::tlsv12_client);
        ssl_ctx.set_default_verify_paths();
        ssl_ctx.set_verify_mode(ssl::verify_none);  // YouTube CDN sering pakai cert wildcard
        // Resolve
        tcp::resolver resolver(local_ioc);
        auto const results = resolver.resolve(parsed.host, parsed.port);
        if (is_https) {
            beast::ssl_stream<beast::tcp_stream> stream(local_ioc, ssl_ctx);
            if (!SSL_set_tlsext_host_name(stream.native_handle(), parsed.host.c_str())) {
                result.status = StreamStatus::TlsHandshakeFailed;
                result.error_message = "Failed to set SNI hostname";
                return result;
            }
            beast::get_lowest_layer(stream).expires_after(config.connect_timeout);
            beast::get_lowest_layer(stream).connect(results);
            beast::get_lowest_layer(stream).expires_after(config.tls_timeout);

            stream.handshake(ssl::stream_base::client);

            http::request<http::empty_body> req{http::verb::get, parsed.target, 11};
            req.set(http::field::host, parsed.host);
            req.set(http::field::user_agent, config.user_agent);

            if (!config.origin.empty()) {
                req.set(http::field::origin, config.origin);
            }
            if (!config.range.empty()) {
                req.set(http::field::range, config.range);
            }
            // Custom headers
            for (const auto& [key, val] : config.headers) {
                req.set(key, val);
            }
            // Send request
            beast::get_lowest_layer(stream).expires_after(config.read_timeout);
            http::write(stream, req);
            beast::flat_buffer buffer;
            http::response_parser<http::buffer_body> parser;
            parser.body_limit(std::numeric_limits<std::uint64_t>::max());

            http::read_header(stream, buffer, parser);

            auto& response = parser.get();
            result.http_status = response.result_int();

            if (response.count(http::field::content_type)) {
                result.content_type = std::string(response[http::field::content_type]);
            }

            if (response.count(http::field::content_length)) {
                try {
                    result.content_length = std::stoll(
                        std::string(response[http::field::content_length]));
                } catch (...) {}
            }

            if (result.http_status != 200 && result.http_status != 206) {
                result.status = StreamStatus::InvalidResponse;
                result.error_message = "HTTP " + std::to_string(result.http_status);
                beast::error_code ec;
                stream.shutdown(ec);
                return result;
            }

            if (config.validate_content_type && !result.content_type.empty()) {
                bool type_ok = false;
                for (const auto& allowed : config.allowed_content_types) {
                    if (result.content_type.find(allowed) != std::string::npos) {
                        type_ok = true;
                        break;
                    }
                }
                if (!type_ok) {
                    result.status = StreamStatus::InvalidContentType;
                    result.error_message = "Content-Type not allowed: " + result.content_type;
                    beast::error_code ec;
                    stream.shutdown(ec);
                    return result;
                }
            }

            // Read body chunks
            bool first_chunk = true;
            beast::error_code ec;

            while (!parser.is_done()) {
                if (impl_->cancelled.load()) {
                    result.status = StreamStatus::Cancelled;
                    result.error_message = "Stream cancelled";
                    break;
                }

                // Set read timeout per chunk
                beast::get_lowest_layer(stream).expires_after(config.read_timeout);

                // Prepare buffer for body chunk
                char chunk_buf[65536];
                parser.get().body().data = chunk_buf;
                parser.get().body().size = sizeof(chunk_buf);

                http::read_some(stream, buffer, parser, ec);

                if (ec == http::error::need_buffer) {
                    ec = {};  // Normal — buffer was consumed
                }
                if (ec && ec != beast::errc::not_connected) {
                    if (ec == net::error::eof || ec == beast::http::error::end_of_stream) {
                        break;  // Normal end
                    }
                    result.status = StreamStatus::NetworkError;
                    result.error_message = ec.message();
                    break;
                }

                size_t bytes_in_chunk = sizeof(chunk_buf) - parser.get().body().size;
                if (bytes_in_chunk == 0) continue;

                // STEP 6: Validate magic bytes pada chunk pertama
                if (first_chunk) {
                    first_chunk = false;
                    if (config.validate_content_type &&
                        !validate_magic_bytes(reinterpret_cast<const uint8_t*>(chunk_buf),
                                              bytes_in_chunk)) {
                        result.status = StreamStatus::InvalidContentType;
                        result.error_message = "Invalid magic bytes — not a recognized audio/video format";
                        break;
                    }
                }

                result.bytes_received += static_cast<int64_t>(bytes_in_chunk);

                // Invoke chunk callback
                if (!on_chunk(reinterpret_cast<const uint8_t*>(chunk_buf),
                              bytes_in_chunk, result.bytes_received)) {
                    result.status = StreamStatus::Cancelled;
                    result.error_message = "Cancelled by callback";
                    break;
                }

                // Progress callback
                if (on_progress) {
                    on_progress(result.bytes_received, result.content_length);
                }
            }

            // STEP 10: Graceful TLS shutdown (RAII)
            {
                beast::error_code shutdown_ec;
                stream.shutdown(shutdown_ec);
                // Ignore shutdown errors — koneksi mungkin sudah ditutup oleh server
            }

        } else {
            // ─── Plain HTTP path (jarang dipakai untuk audio, tapi support anyway) ───
            beast::tcp_stream stream(local_ioc);

            stream.expires_after(config.connect_timeout);
            stream.connect(results);

            http::request<http::empty_body> req{http::verb::get, parsed.target, 11};
            req.set(http::field::host, parsed.host);
            req.set(http::field::user_agent, config.user_agent);

            if (!config.origin.empty()) {
                req.set(http::field::origin, config.origin);
            }
            if (!config.range.empty()) {
                req.set(http::field::range, config.range);
            }
            for (const auto& [key, val] : config.headers) {
                req.set(key, val);
            }

            stream.expires_after(config.read_timeout);
            http::write(stream, req);

            beast::flat_buffer buffer;
            http::response_parser<http::buffer_body> parser;
            parser.body_limit(std::numeric_limits<std::uint64_t>::max());

            http::read_header(stream, buffer, parser);

            auto& response = parser.get();
            result.http_status = response.result_int();

            if (response.count(http::field::content_type)) {
                result.content_type = std::string(response[http::field::content_type]);
            }
            if (response.count(http::field::content_length)) {
                try {
                    result.content_length = std::stoll(
                        std::string(response[http::field::content_length]));
                } catch (...) {}
            }

            if (result.http_status != 200 && result.http_status != 206) {
                result.status = StreamStatus::InvalidResponse;
                result.error_message = "HTTP " + std::to_string(result.http_status);
                return result;
            }

            beast::error_code ec;
            bool first_chunk = true;

            while (!parser.is_done()) {
                if (impl_->cancelled.load()) {
                    result.status = StreamStatus::Cancelled;
                    break;
                }

                stream.expires_after(config.read_timeout);

                char chunk_buf[65536];
                parser.get().body().data = chunk_buf;
                parser.get().body().size = sizeof(chunk_buf);

                http::read_some(stream, buffer, parser, ec);

                if (ec == http::error::need_buffer) ec = {};
                if (ec) {
                    if (ec == net::error::eof || ec == beast::http::error::end_of_stream) break;
                    result.status = StreamStatus::NetworkError;
                    result.error_message = ec.message();
                    break;
                }

                size_t bytes_in_chunk = sizeof(chunk_buf) - parser.get().body().size;
                if (bytes_in_chunk == 0) continue;

                if (first_chunk) {
                    first_chunk = false;
                    if (config.validate_content_type &&
                        !validate_magic_bytes(reinterpret_cast<const uint8_t*>(chunk_buf),
                                              bytes_in_chunk)) {
                        result.status = StreamStatus::InvalidContentType;
                        result.error_message = "Invalid magic bytes";
                        break;
                    }
                }

                result.bytes_received += static_cast<int64_t>(bytes_in_chunk);

                if (!on_chunk(reinterpret_cast<const uint8_t*>(chunk_buf),
                              bytes_in_chunk, result.bytes_received)) {
                    result.status = StreamStatus::Cancelled;
                    break;
                }

                if (on_progress) {
                    on_progress(result.bytes_received, result.content_length);
                }
            }

            // STEP 10: Close socket
            beast::error_code close_ec;
            stream.socket().shutdown(tcp::socket::shutdown_both, close_ec);
        }

        if (result.status == StreamStatus::Success && result.bytes_received == 0) {
            result.status = StreamStatus::InvalidResponse;
            result.error_message = "No data received";
        }

    } catch (const boost::system::system_error& e) {
        result.status = StreamStatus::NetworkError;
        result.error_message = e.what();
    } catch (const std::exception& e) {
        result.status = StreamStatus::NetworkError;
        result.error_message = std::string("Exception: ") + e.what();
    }

    return result;
}

// ─────────────────────────────────────────────────────────────────────────────
// Convenience: stream to pipe
// ─────────────────────────────────────────────────────────────────────────────

StreamResult stream_to_pipe(AsyncStreamEngine& engine,
                            const std::string& url,
                            FILE* pipe,
                            const StreamConfig& config) {
    if (!pipe) {
        return StreamResult{StreamStatus::ConnectionFailed, 0, "", -1, 0, "Pipe is null"};
    }

    return engine.stream(url,
        [pipe](const uint8_t* data, size_t size, int64_t /*total*/) -> bool {
            size_t written = fwrite(data, 1, size, pipe);
            return written == size;  // false jika write gagal (pipe broken)
        },
        config
    );
}

} // namespace beast_stream