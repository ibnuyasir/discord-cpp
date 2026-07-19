#pragma once
/**
 * @file http_client.h
 * @brief HTTP Client module menggunakan cpp-httplib.
 *
 * Menggantikan implementasi berbasis libcurl sebelumnya.
 * Digunakan untuk komunikasi sinkron ke sidecar (STEP 1)
 * dan request HTTP biasa (metadata, search, dll).
 *
 * Dependensi:
 *   - cpp-httplib (header-only, https://github.com/yhirose/cpp-httplib)
 *   - OpenSSL (untuk HTTPS support)
 */

#include <string>
#include <vector>
#include <optional>
#include <cstdint>
#include <unordered_map>
#include <functional>

namespace http {

/// HTTP Response structure
struct Response {
    long status_code = 0;
    std::string body;
    std::unordered_map<std::string, std::string> headers;

    bool ok() const { return status_code >= 200 && status_code < 300; }
    bool is_redirect() const { return status_code >= 300 && status_code < 400; }
    bool is_server_error() const { return status_code >= 500; }
    bool is_client_error() const { return status_code >= 400 && status_code < 500; }
};

/// Request configuration
struct RequestConfig {
    int connection_timeout_sec = 5;
    int read_timeout_sec = 30;
    std::string user_agent = "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 "
                             "(KHTML, like Gecko) Chrome/120.0.0.0 Safari/537.36";
    bool follow_redirects = true;
    int max_redirects = 5;
    std::string proxy_host;
    int proxy_port = 0;
};

/// Default global config (dapat di-override per-call)
RequestConfig& default_config();

/// HTTP GET request
Response get(const std::string& url,
             const std::vector<std::string>& headers = {},
             const RequestConfig& cfg = default_config());

/// HTTP POST request
Response post(const std::string& url,
              const std::string& body,
              const std::string& content_type = "application/json",
              const std::vector<std::string>& headers = {},
              const RequestConfig& cfg = default_config());

/// Download binary data
std::optional<std::vector<uint8_t>> download(
    const std::string& url,
    const std::vector<std::string>& headers = {},
    const RequestConfig& cfg = default_config());

/// Streaming download with callback (untuk chunk-based processing)
/// Callback menerima pointer ke data dan ukurannya, return false untuk stop
using StreamCallback = std::function<bool(const char* data, size_t len)>;
bool download_stream(const std::string& url,
                     StreamCallback callback,
                     const std::vector<std::string>& headers = {},
                     const RequestConfig& cfg = default_config());

/// URL encode utility
std::string url_encode(const std::string& str);

/// URL decode utility
std::string url_decode(const std::string& str);

/// Parse URL into components
struct UrlComponents {
    std::string scheme;   // "http" or "https"
    std::string host;
    int port = 0;
    std::string path;
    std::string query;
};
UrlComponents parse_url(const std::string& url);

} // namespace http