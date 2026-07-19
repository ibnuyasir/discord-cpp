/**
 * @file http_handler.cpp
 * @brief Implementasi HTTP handler utilities.
 */

// CPPHTTPLIB_OPENSSL_SUPPORT di-define via CMakeLists target_compile_definitions
#include <httplib.h>
#include <nlohmann/json.hpp>

#include "http_handler.hpp"

#include <random>
#include <sstream>
#include <iomanip>
#include <iostream>
#include <thread>
#include <chrono>
#include <ctime>

namespace dpp_yt {
namespace handler {

// ─────────────────────────────────────────────────────────────────────────────
// Request ID generation
// ─────────────────────────────────────────────────────────────────────────────

std::string generate_request_id() {
    static thread_local std::mt19937 rng(std::random_device{}());
    std::uniform_int_distribution<uint32_t> dist(0, 0xFFFFFFFF);

    uint32_t val = dist(rng);
    std::ostringstream oss;
    oss << std::hex << std::setfill('0') << std::setw(8) << val;
    return oss.str();
}

// ─────────────────────────────────────────────────────────────────────────────
// Log entry formatting
// ─────────────────────────────────────────────────────────────────────────────

std::string LogEntry::format() const {
    // Format: timestamp | LEVEL | component | req_id=X guild=Y video=Z | message | elapsed_ms
    auto now = std::chrono::system_clock::now();
    auto time_t_now = std::chrono::system_clock::to_time_t(now);
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        now.time_since_epoch()) % 1000;

    std::ostringstream oss;

    // Timestamp
    struct tm tm_buf;
    localtime_r(&time_t_now, &tm_buf);
    oss << std::put_time(&tm_buf, "%Y-%m-%d %H:%M:%S")
        << "." << std::setfill('0') << std::setw(3) << ms.count();

    oss << " | " << level
        << " | " << component
        << " | req_id=" << request_id;

    if (!guild_id.empty()) oss << " guild=" << guild_id;
    if (!video_id.empty()) oss << " video=" << video_id;

    oss << " | " << message;

    if (elapsed_ms > 0) {
        oss << " | " << std::fixed << std::setprecision(1) << elapsed_ms << "ms";
    }

    return oss.str();
}

// ─────────────────────────────────────────────────────────────────────────────
// Global metrics
// ─────────────────────────────────────────────────────────────────────────────

Metrics& global_metrics() {
    static Metrics instance;
    return instance;
}

// ─────────────────────────────────────────────────────────────────────────────
// Discord webhook alerting (STEP 9)
// ─────────────────────────────────────────────────────────────────────────────

void send_webhook_alert(const std::string& webhook_url,
                        const std::string& title,
                        const std::string& description,
                        int color) {
    if (webhook_url.empty()) return;

    // Fire and forget — jalankan di thread terpisah supaya tidak blocking
    std::thread([webhook_url, title, description, color]() {
        try {
            // Parse webhook URL
            // Format: https://discord.com/api/webhooks/ID/TOKEN
            std::string host = "discord.com";
            std::string path;

            auto pos = webhook_url.find("discord.com");
            if (pos != std::string::npos) {
                path = webhook_url.substr(pos + 11);  // setelah "discord.com"
            } else {
                return;
            }

            httplib::Client cli("https://discord.com");
            cli.set_connection_timeout(5);
            cli.set_read_timeout(5);

            nlohmann::json payload = {
                {"embeds", {{
                    {"title", title},
                    {"description", description},
                    {"color", color},
                    {"timestamp", []() {
                        auto now = std::chrono::system_clock::now();
                        auto t = std::chrono::system_clock::to_time_t(now);
                        struct tm tm_buf;
                        gmtime_r(&t, &tm_buf);
                        char buf[64];
                        strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%SZ", &tm_buf);
                        return std::string(buf);
                    }()}
                }}}
            };

            cli.Post(path, payload.dump(), "application/json");
        } catch (...) {
            // Webhook gagal — tidak critical, jangan crash
        }
    }).detach();
}

} // namespace handler
} // namespace dpp_yt