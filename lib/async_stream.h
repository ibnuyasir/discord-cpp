#pragma once
/**
 * @file async_stream.h
 * @brief Async HTTPS streaming engine menggunakan Boost.Beast + OpenSSL.
 *
 * Ini adalah STEP 5 dari flow — setelah mendapat URL audio dari sidecar,
 * modul ini melakukan koneksi HTTPS asinkron ke URL tersebut dan membaca
 * data chunk-by-chunk untuk diteruskan ke FFmpeg pipe.
 * Dependensi:
 *   - Boost.Beast (boost/beast.hpp)
 *   - Boost.Asio (boost/asio.hpp)
 *   - OpenSSL (untuk TLS/SSL)
 *
 * Build flags:
 *   -lboost_system -lssl -lcrypto -lpthread
 */

#include <string>
#include <vector>
#include <functional>
#include <memory>
#include <optional>
#include <chrono>
#include <atomic>
#include <unordered_map>

namespace beast_stream {
enum class StreamStatus {
    Success,
    ConnectionFailed,
    TlsHandshakeFailed,
    Timeout,
    InvalidResponse,
    InvalidContentType,
    Cancelled,
    NetworkError
};

/// Stream result metadata
struct StreamResult {
    StreamStatus status = StreamStatus::Success;
    long http_status = 0;
    std::string content_type;
    int64_t content_length = -1;  // -1 = unknown (chunked)
    int64_t bytes_received = 0;
    std::string error_message;

    bool ok() const {
        return status == StreamStatus::Success && (http_status == 200 || http_status == 206);
    }
};

/// Configuration untuk stream session
struct StreamConfig {
    /// Timeout untuk DNS resolve + TCP connect
    std::chrono::seconds connect_timeout{10};
    /// Timeout untuk TLS handshake
    std::chrono::seconds tls_timeout{10};
    /// Timeout untuk idle read (tidak ada data masuk)
    std::chrono::seconds read_timeout{30};
    /// Maximum total duration untuk satu stream session
    std::chrono::seconds total_timeout{600};  // 10 menit max
    /// Buffer size per read operation
    size_t read_buffer_size = 65536;  // 64KB
    /// Custom headers
    std::unordered_map<std::string, std::string> headers;
    /// User-Agent default
    std::string user_agent = "Mozilla/5.0 (Windows NT 10.0; Win64; x64) "
                             "AppleWebKit/537.36 (KHTML, like Gecko) "
                             "Chrome/120.0.0.0 Safari/537.36";
    /// Origin header (untuk bypass CORS-like checks dari CDN)
    std::string origin = "https://www.youtube.com";
    /// Range request (untuk resume / partial download)
    /// Format: "bytes=START-END" atau "bytes=START-"
    std::string range;
    /// Apakah harus validasi content-type (STEP 6)
    bool validate_content_type = true;
    /// Allowed content types (prefix match)
    std::vector<std::string> allowed_content_types = {
        "audio/", "video/", "application/octet-stream"
    };
};
/* Callback yang dipanggil setiap kali chunk data diterima
 * Parameter: (data_ptr, data_size, total_received_so_far)
 * Return false untuk cancel streaming*/
using ChunkCallback = std::function<bool(const uint8_t* data, size_t size, int64_t total)>;
/// Callback untuk progress reporting
/// Parameter: (bytes_received, content_length_or_minus1)
using ProgressCallback = std::function<void(int64_t received, int64_t total)>;

/**
 * @class AsyncStreamEngine
 * @brief Engine utama untuk async HTTPS streaming.
 *
 * Menjalankan io_context di thread pool internal.
 * Thread-safe — bisa dipanggil dari thread manapun.
 */
class AsyncStreamEngine {
public:
    explicit AsyncStreamEngine(size_t num_threads = 2);
    ~AsyncStreamEngine();
    AsyncStreamEngine(const AsyncStreamEngine&) = delete;
    AsyncStreamEngine& operator=(const AsyncStreamEngine&) = delete;

    /**
     * @brief Start streaming dari URL, panggil callback per chunk.
     *
     * Blocking call — akan return setelah stream selesai atau error.
     * Untuk non-blocking, panggil dari std::thread terpisah.
     *
     * @param url        HTTPS URL audio stream
     * @param on_chunk   Callback per data chunk
     * @param config     Stream configuration
     * @param on_progress Optional progress callback
     * @return StreamResult dengan status dan metadata
     */
    StreamResult stream(const std::string& url, ChunkCallback on_chunk, const StreamConfig& config = {}, ProgressCallback on_progress = nullptr);
    /**
     * @brief Cancel semua active streams (untuk cleanup, STEP 10).
     */
    void cancel_all();
    /**
     * @brief Get jumlah active streams saat ini.
     */
    size_t active_count() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

/**
 * @brief Peek beberapa byte pertama dari stream untuk validasi magic number.
 *
 * STEP 6 — sebelum commit ke FFmpeg pipe, cek apakah data benar-benar
 * audio/video berdasarkan magic bytes.
 *
 * @param data   Pointer ke data awal
 * @param size   Ukuran data yang tersedia
 * @return true jika magic number cocok dengan format audio/video yang dikenal
 */
bool validate_magic_bytes(const uint8_t* data, size_t size);

/**
 * @brief Convenience function: stream langsung ke FILE* pipe (e.g., FFmpeg stdin).
 *
 * @param url     HTTPS URL
 * @param pipe    FILE* yang sudah di-popen() dengan mode "w"
 * @param config  Stream configuration
 * @return StreamResult
 */
StreamResult stream_to_pipe(AsyncStreamEngine& engine, const std::string& url, FILE* pipe, const StreamConfig& config = {});
} // namespace beast_stream