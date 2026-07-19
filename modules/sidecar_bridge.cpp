/**
 * @file sidecar_bridge.cpp
 * @brief Implementasi tambahan untuk SidecarBridge.
 *
 * Sebagian besar logic sudah inline di header (template + simple methods).
 * File ini berisi:
 *   - Factory function untuk default configuration
 *   - Logging utilities
 *   - Integration helpers untuk DPP bot
 */

#include "sidecar_bridge.hpp"
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace dpp_yt {

// ─────────────────────────────────────────────────────────────────────────────
// Factory: create bridge dari environment variables
// ─────────────────────────────────────────────────────────────────────────────

BridgeConfig config_from_env() {
    BridgeConfig cfg;

    // Sidecar connection
    if (const char* host = std::getenv("SIDECAR_HOST")) {
        cfg.sidecar_host = host;
    }
    if (const char* port = std::getenv("SIDECAR_PORT")) {
        try { cfg.sidecar_port = std::stoi(port); } catch (...) {}
    }

    // Timeouts
    if (const char* ct = std::getenv("SIDECAR_CONNECT_TIMEOUT")) {
        try { cfg.connection_timeout_sec = std::stoi(ct); } catch (...) {}
    }
    if (const char* rt = std::getenv("SIDECAR_READ_TIMEOUT")) {
        try { cfg.read_timeout_sec = std::stoi(rt); } catch (...) {}
    }

    // Retry
    if (const char* mr = std::getenv("SIDECAR_MAX_RETRIES")) {
        try { cfg.retry.max_retries = std::stoi(mr); } catch (...) {}
    }
    if (const char* bd = std::getenv("SIDECAR_BACKOFF_BASE_MS")) {
        try { cfg.retry.base_delay_ms = std::stoi(bd); } catch (...) {}
    }

    // Circuit breaker
    if (const char* ft = std::getenv("SIDECAR_CB_THRESHOLD")) {
        try { cfg.circuit_breaker.failure_threshold = std::stoi(ft); } catch (...) {}
    }
    if (const char* cd = std::getenv("SIDECAR_CB_COOLDOWN_SEC")) {
        try {
            cfg.circuit_breaker.cooldown_duration = std::chrono::seconds(std::stoi(cd));
        } catch (...) {}
    }

    // Stream engine
    if (const char* st = std::getenv("STREAM_THREADS")) {
        try { cfg.stream_threads = std::stoul(st); } catch (...) {}
    }

    return cfg;
}

// ─────────────────────────────────────────────────────────────────────────────
// Singleton-like global bridge (opsional, untuk kemudahan akses)
// ─────────────────────────────────────────────────────────────────────────────

static std::unique_ptr<SidecarBridge> g_bridge;
static std::once_flag g_bridge_init;

SidecarBridge& global_bridge() {
    std::call_once(g_bridge_init, []() {
        g_bridge = std::make_unique<SidecarBridge>(config_from_env());
    });
    return *g_bridge;
}

// ─────────────────────────────────────────────────────────────────────────────
// Helper: format FetchResult untuk logging
// ─────────────────────────────────────────────────────────────────────────────

std::string format_fetch_result(const FetchResult& result) {
    std::ostringstream oss;
    oss << "FetchResult{status=";

    switch (result.status) {
        case FetchStatus::Ok:
            oss << "OK";
            if (result.info) {
                oss << ", title=\"" << result.info->title << "\""
                    << ", duration=" << result.info->duration_seconds << "s"
                    << ", cached=" << (result.info->cached ? "true" : "false");
            }
            break;
        case FetchStatus::TemporarilyUnavailable:
            oss << "TEMPORARILY_UNAVAILABLE";
            break;
        case FetchStatus::ValidationFailed:
            oss << "VALIDATION_FAILED";
            break;
        case FetchStatus::CircuitOpen:
            oss << "CIRCUIT_OPEN";
            break;
        case FetchStatus::Failed:
            oss << "FAILED";
            break;
    }

    oss << ", attempts=" << result.attempts_made;
    if (!result.error_message.empty()) {
        oss << ", error=\"" << result.error_message << "\"";
    }
    oss << "}";

    return oss.str();
}

// ─────────────────────────────────────────────────────────────────────────────
// Helper: stream audio dengan full pipeline (fetch + validate + stream)
// ─────────────────────────────────────────────────────────────────────────────

/**
 * @brief Full pipeline: fetch URL dari sidecar lalu stream ke FFmpeg pipe.
 *
 * Ini adalah fungsi convenience yang menggabungkan STEP 1-6 dalam satu call.
 *
 * @param bridge    SidecarBridge instance
 * @param video_id  YouTube video ID
 * @param ffmpeg_cmd FFmpeg command (akan di-popen)
 * @return pair<bool success, string error_or_title>
 */
std::pair<bool, std::string> fetch_and_stream(
    SidecarBridge& bridge,
    const std::string& video_id,
    const std::string& ffmpeg_cmd)
{
    // STEP 1-4: Fetch stream URL dari sidecar
    auto fetch = bridge.fetch_stream(video_id);

    if (fetch.status != FetchStatus::Ok || !fetch.info) {
        return {false, fetch.error_message};
    }

    // Open FFmpeg pipe
    FILE* pipe = popen(ffmpeg_cmd.c_str(), "w");
    if (!pipe) {
        return {false, "Failed to open FFmpeg pipe"};
    }

    // STEP 5: Stream via Boost.Beast
    beast_stream::StreamConfig stream_cfg;
    stream_cfg.validate_content_type = true;

    auto stream_result = bridge.stream_to_ffmpeg(fetch.info->url, pipe, stream_cfg);

    pclose(pipe);

    if (!stream_result.ok()) {
        return {false, stream_result.error_message};
    }

    return {true, fetch.info->title};
}

} // namespace dpp_yt