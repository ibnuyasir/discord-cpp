#pragma once
/**
 * @file http_proxy.h
 * @brief HTTP Proxy configuration dan rotation support.
 *
 * Opsional — digunakan jika bot perlu merotasi IP untuk menghindari
 * rate-limiting dari YouTube atau service lain.
 *
 * Mendukung:
 *   - Single proxy (SOCKS5 / HTTP)
 *   - Proxy list rotation (round-robin / random)
 *   - Health check per proxy
 */

#include <string>
#include <vector>
#include <optional>
#include <mutex>
#include <atomic>

namespace http {

/// Proxy type enumeration
enum class ProxyType {
    None,
    Http,
    Https,
    Socks5
};

/// Single proxy entry
struct ProxyEntry {
    std::string host;
    int port = 0;
    ProxyType type = ProxyType::Http;
    std::string username;   // optional auth
    std::string password;   // optional auth
    bool is_healthy = true;
    int consecutive_failures = 0;

    /// Format sebagai "host:port" string
    std::string to_string() const;

    /// Format sebagai URL (e.g., "http://user:pass@host:port")
    std::string to_url() const;
};

/// Rotation strategy
enum class RotationStrategy {
    RoundRobin,
    Random,
    LeastFailed
};

/// Proxy pool manager
class ProxyPool {
public:
    ProxyPool() = default;

    /// Load proxy list dari file (format: type://[user:pass@]host:port per line)
    bool load_from_file(const std::string& filepath);

    /// Add single proxy
    void add_proxy(ProxyEntry entry);

    /// Get next proxy berdasarkan strategy
    std::optional<ProxyEntry> next(RotationStrategy strategy = RotationStrategy::RoundRobin);

    /// Report proxy success (reset failure counter)
    void report_success(const std::string& host, int port);

    /// Report proxy failure (increment counter, mark unhealthy jika threshold)
    void report_failure(const std::string& host, int port, int threshold = 3);

    /// Reset semua proxy ke healthy
    void reset_all();

    /// Get jumlah proxy healthy
    size_t healthy_count() const;

    /// Get total proxy count
    size_t total_count() const;

    /// Check apakah pool kosong
    bool empty() const;

private:
    mutable std::mutex mutex_;
    std::vector<ProxyEntry> proxies_;
    std::atomic<size_t> round_robin_index_{0};
};

/// Global proxy pool (singleton-like, untuk kemudahan akses)
ProxyPool& global_proxy_pool();

} // namespace http