#pragma once
/**
 * @file http_handler.hpp
 * @brief HTTP request/response handler utilities.
 *
 * Menyediakan abstraksi tingkat tinggi untuk berbagai jenis
 * HTTP operations yang dibutuhkan bot:
 *   - Sidecar communication
 *   - YouTube metadata fetching (via sidecar)
 *   - Health monitoring
 *   - Webhook notifications (STEP 9)
 */

#include <string>
#include <optional>
#include <functional>
#include <chrono>
#include <vector>

namespace dpp_yt {
namespace handler {

/// Request priority levels
enum class Priority {
    Low,      // Background tasks (health checks, metrics)
    Normal,   // Regular user requests
    High      // Currently playing audio (retry lebih agresif)
};

/// Request metadata untuk logging (STEP 9)
struct RequestMeta {
    std::string request_id;
    std::string guild_id;
    std::string video_id;
    Priority priority = Priority::Normal;
    std::chrono::steady_clock::time_point started_at;

    RequestMeta() : started_at(std::chrono::steady_clock::now()) {}

    /// Elapsed time in milliseconds
    double elapsed_ms() const {
        auto now = std::chrono::steady_clock::now();
        return std::chrono::duration<double, std::milli>(now - started_at).count();
    }
};

/// Generate unique request ID (8 chars hex)
std::string generate_request_id();

/// Structured log entry (STEP 9)
struct LogEntry {
    std::string request_id;
    std::string level;      // INFO, WARN, ERROR
    std::string component;  // "sidecar", "stream", "ffmpeg"
    std::string message;
    double elapsed_ms = 0.0;
    std::string guild_id;
    std::string video_id;

    /// Format sebagai structured log line
    std::string format() const;
};

/// Metrics collector (STEP 9)
struct Metrics {
    std::atomic<uint64_t> total_requests{0};
    std::atomic<uint64_t> successful_requests{0};
    std::atomic<uint64_t> failed_requests{0};
    std::atomic<uint64_t> cache_hits{0};
    std::atomic<uint64_t> retries{0};
    std::atomic<uint64_t> circuit_opens{0};

    double success_rate() const {
        uint64_t total = total_requests.load();
        if (total == 0) return 0.0;
        return static_cast<double>(successful_requests.load()) / total;
    }

    /// Reset all counters
    void reset() {
        total_requests = 0;
        successful_requests = 0;
        failed_requests = 0;
        cache_hits = 0;
        retries = 0;
        circuit_opens = 0;
    }
};

/// Global metrics instance
Metrics& global_metrics();

/// Send Discord webhook notification (untuk alerting, STEP 9)
/// Non-blocking — fire and forget
void send_webhook_alert(const std::string& webhook_url,
                        const std::string& title,
                        const std::string& description,
                        int color = 0xFF0000);

} // namespace handler
} // namespace dpp_yt