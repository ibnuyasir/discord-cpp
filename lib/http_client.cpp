/**
 * @file http_client.cpp
 * @brief Implementasi HTTP Client menggunakan cpp-httplib.
 *
 * CPPHTTPLIB_OPENSSL_SUPPORT di-define via CMakeLists.txt
 * (target_compile_definitions) sehingga tidak perlu define di sini.
 *
 * Build: pastikan link dengan OpenSSL (-lssl -lcrypto) dan
 * httplib::httplib target dari CMake.
 */

#include <httplib.h>
#include "http_client.h"

#include <algorithm>
#include <regex>
#include <sstream>
#include <iomanip>
#include <iostream>

namespace http {

// ─────────────────────────────────────────────────────────────────────────────
// Global default config
// ─────────────────────────────────────────────────────────────────────────────

static RequestConfig g_default_config;

RequestConfig& default_config() {
    return g_default_config;
}

// ─────────────────────────────────────────────────────────────────────────────
// Internal helpers
// ─────────────────────────────────────────────────────────────────────────────

/// Parse "Header-Name: value" string into key-value pair
static std::pair<std::string, std::string> parse_header_line(const std::string& line) {
    auto pos = line.find(':');
    if (pos == std::string::npos) return {line, ""};
    std::string key = line.substr(0, pos);
    std::string val = line.substr(pos + 1);
    // Trim leading whitespace from value
    while (!val.empty() && val[0] == ' ') val.erase(val.begin());
    return {key, val};
}

/// Apply headers vector ke httplib::Headers
static httplib::Headers build_headers(const std::vector<std::string>& headers,
                                       const RequestConfig& cfg) {
    httplib::Headers h;
    h.emplace("User-Agent", cfg.user_agent);
    for (const auto& line : headers) {
        auto [key, val] = parse_header_line(line);
        if (!key.empty()) {
            h.emplace(key, val);
        }
    }
    return h;
}

/// Create appropriate httplib::Client based on URL scheme
static std::unique_ptr<httplib::Client> make_client(const UrlComponents& url_parts,
                                                     const RequestConfig& cfg) {
    int port = url_parts.port;
    if (port == 0) {
        port = (url_parts.scheme == "https") ? 443 : 80;
    }

    // httplib::Client constructor: scheme://host:port
    std::string base = url_parts.scheme + "://" + url_parts.host + ":" + std::to_string(port);
    auto cli = std::make_unique<httplib::Client>(base);

    cli->set_connection_timeout(cfg.connection_timeout_sec, 0);
    cli->set_read_timeout(cfg.read_timeout_sec, 0);
    cli->set_follow_location(cfg.follow_redirects);

    if (!cfg.proxy_host.empty() && cfg.proxy_port > 0) {
        cli->set_proxy(cfg.proxy_host, cfg.proxy_port);
    }

    return cli;
}

// ─────────────────────────────────────────────────────────────────────────────
// URL parsing
// ─────────────────────────────────────────────────────────────────────────────

UrlComponents parse_url(const std::string& url) {
    UrlComponents result;

    static const std::regex url_regex(
        R"(^(https?)://([^/:?#]+)(?::(\d+))?(\/[^?#]*)?(\?[^#]*)?)",
        std::regex::icase
    );

    std::smatch match;
    if (std::regex_search(url, match, url_regex)) {
        result.scheme = match[1].str();
        std::transform(result.scheme.begin(), result.scheme.end(),
                       result.scheme.begin(), ::tolower);
        result.host = match[2].str();
        if (match[3].matched) {
            result.port = std::stoi(match[3].str());
        }
        result.path = match[4].matched ? match[4].str() : "/";
        result.query = match[5].matched ? match[5].str() : "";
    }

    if (result.path.empty()) result.path = "/";
    return result;
}

// ─────────────────────────────────────────────────────────────────────────────
// Public API implementations
// ─────────────────────────────────────────────────────────────────────────────

Response get(const std::string& url,
             const std::vector<std::string>& headers,
             const RequestConfig& cfg) {
    Response resp;
    auto parts = parse_url(url);
    if (parts.host.empty()) {
        resp.status_code = 0;
        resp.body = "Invalid URL";
        return resp;
    }

    auto client = make_client(parts, cfg);
    auto h = build_headers(headers, cfg);

    std::string path = parts.path + parts.query;
    auto res = client->Get(path, h);

    if (!res) {
        resp.status_code = 0;
        resp.body = "Connection failed: " + httplib::to_string(res.error());
        return resp;
    }

    resp.status_code = res->status;
    resp.body = res->body;
    for (const auto& [key, val] : res->headers) {
        resp.headers[key] = val;
    }
    return resp;
}

Response post(const std::string& url,
              const std::string& body,
              const std::string& content_type,
              const std::vector<std::string>& headers,
              const RequestConfig& cfg) {
    Response resp;
    auto parts = parse_url(url);
    if (parts.host.empty()) {
        resp.status_code = 0;
        resp.body = "Invalid URL";
        return resp;
    }

    auto client = make_client(parts, cfg);
    auto h = build_headers(headers, cfg);

    std::string path = parts.path + parts.query;
    auto res = client->Post(path, h, body, content_type);

    if (!res) {
        resp.status_code = 0;
        resp.body = "Connection failed: " + httplib::to_string(res.error());
        return resp;
    }

    resp.status_code = res->status;
    resp.body = res->body;
    for (const auto& [key, val] : res->headers) {
        resp.headers[key] = val;
    }
    return resp;
}

std::optional<std::vector<uint8_t>> download(
    const std::string& url,
    const std::vector<std::string>& headers,
    const RequestConfig& cfg) {

    auto parts = parse_url(url);
    if (parts.host.empty()) return std::nullopt;

    auto client = make_client(parts, cfg);
    auto h = build_headers(headers, cfg);

    std::string path = parts.path + parts.query;
    auto res = client->Get(path, h);

    if (!res || res->status < 200 || res->status >= 300) {
        return std::nullopt;
    }

    std::vector<uint8_t> data(res->body.begin(), res->body.end());
    return data;
}

bool download_stream(const std::string& url,
                     StreamCallback callback,
                     const std::vector<std::string>& headers,
                     const RequestConfig& cfg) {
    auto parts = parse_url(url);
    if (parts.host.empty()) return false;

    auto client = make_client(parts, cfg);
    auto h = build_headers(headers, cfg);

    std::string path = parts.path + parts.query;

    auto res = client->Get(path, h,
        [&callback](const char* data, size_t data_length) -> bool {
            return callback(data, data_length);
        }
    );

    return (res && res->status >= 200 && res->status < 300);
}

std::string url_encode(const std::string& str) {
    std::ostringstream encoded;
    encoded.fill('0');
    encoded << std::hex;

    for (unsigned char c : str) {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
            encoded << c;
        } else {
            encoded << '%' << std::setw(2) << static_cast<int>(c);
        }
    }
    return encoded.str();
}

std::string url_decode(const std::string& str) {
    std::string decoded;
    decoded.reserve(str.size());

    for (size_t i = 0; i < str.size(); ++i) {
        if (str[i] == '%' && i + 2 < str.size()) {
            int val = 0;
            std::istringstream iss(str.substr(i + 1, 2));
            if (iss >> std::hex >> val) {
                decoded += static_cast<char>(val);
                i += 2;
            } else {
                decoded += str[i];
            }
        } else if (str[i] == '+') {
            decoded += ' ';
        } else {
            decoded += str[i];
        }
    }
    return decoded;
}

} // namespace http