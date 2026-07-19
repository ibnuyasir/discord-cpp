#pragma once
/**
 * @file sidecar_bridge.hpp
 * @brief High-level bridge antara DPP bot (C++) dan Python sidecar.
 *
 * Menggabungkan:
 *   - cpp-httplib client (STEP 1: request ke sidecar)
 *   - Circuit breaker (STEP 7: proteksi dari overload)
 *   - Retry policy (STEP 7: exponential backoff)
 *   - Stream validator (STEP 6: validasi response)
 *   - Async stream engine (STEP 5: download via Boost.Beast)
 *
 * Ini adalah modul utama yang dipanggil dari command handler (/play).
 */

// CPPHTTPLIB_OPENSSL_SUPPORT di-define via CMakeLists target_compile_definitions
#include <httplib.h>
#include <nlohmann/json.hpp>

#include "circuit_breaker.hpp"
#include "retry_policy.hpp"
#include "stream_validator.hpp"
#include "../lib/async_stream.h"

#include <string>
#include <optional>
#include <memory>
#include <mutex>
#include <functional>
#include <iostream>
#include <chrono>

namespace dpp_yt {

/// Stream info dari sidecar response
struct StreamInfo {
    std::string url;
    std::string title;
    double duration_seconds = 0.0;
    bool cached = false;
};

/// Fetch status dari sidecar
enum class FetchStatus {
    Ok,                      // Berhasil mendapat stream URL
    TemporarilyUnavailable,  // Sidecar circuit breaker cooldown (503)
    ValidationFailed,        // Response tidak lolos validasi (STEP 6)
    CircuitOpen,             // Local circuit breaker open
    Failed                   // Gagal permanen setelah semua retry
};

/// Complete fetch result
struct FetchResult {
    FetchStatus status = FetchStatus::Failed;
    std::optional<StreamInfo> info;
    std::string error_message;
    int attempts_made = 0;
};

/// Bridge configuration
struct BridgeConfig {
    /// Sidecar connection
    std::string sidecar_host = "127.0.0.1";
    int sidecar_port = 8787;

    /// Timeouts untuk koneksi ke sidecar
    int connection_timeout_sec = 3;
    int read_timeout_sec = 25;

    /// Retry policy
    RetryConfig retry;

    /// Circuit breaker
    CircuitBreakerConfig circuit_breaker;

    /// Stream engine threads
    size_t stream_threads = 2;
};

/**
 * @class SidecarBridge
 * @brief Unified interface untuk komunikasi dengan sidecar + streaming.
 *
 * Thread-safe — bisa dipanggil dari multiple guild command handlers.
 */
class SidecarBridge {
public:
    explicit SidecarBridge(BridgeConfig config = {})
        : config_(std::move(config)),
          client_(config_.sidecar_host, config_.sidecar_port),
          breaker_(config_.circuit_breaker),
          stream_engine_(config_.stream_threads) {

        client_.set_connection_timeout(config_.connection_timeout_sec);
        client_.set_read_timeout(config_.read_timeout_sec);
    }

    /**
     * @brief Fetch stream info dari sidecar (STEP 1-4).
     *
     * Includes: circuit breaker check, retry, validation.
     *
     * @param video_id  YouTube video ID (11 chars alphanumeric)
     * @return FetchResult dengan status dan info
     */
    FetchResult fetch_stream(const std::string& video_id) {
        FetchResult result;

        // STEP 7: Check local circuit breaker
        if (!breaker_.allow_request()) {
            result.status = FetchStatus::CircuitOpen;
            result.error_message = "Local circuit breaker open, cooldown " +
                std::to_string(breaker_.remaining_cooldown().count()) + "s";
            return result;
        }

        // STEP 7: Retry with exponential backoff
        auto retry_result = with_retry<StreamInfo>(
            config_.retry,
            [this, &video_id](int attempt) -> std::optional<StreamInfo> {
                return attempt_fetch(video_id);
            },
            [](int attempt, int delay_ms) {
                std::cerr << "[SidecarBridge] Retry attempt " << attempt
                          << ", waiting " << delay_ms << "ms..." << std::endl;
            }
        );

        result.attempts_made = retry_result.attempts_made;

        if (retry_result.success) {
            breaker_.record_success();
            result.status = FetchStatus::Ok;
            result.info = std::move(retry_result.value);
        } else {
            breaker_.record_failure();
            result.status = FetchStatus::Failed;
            result.error_message = retry_result.last_error;

            // Detect jika sidecar mengembalikan 503 (circuit breaker sidecar)
            if (retry_result.last_error.find("503") != std::string::npos ||
                retry_result.last_error.find("cooldown") != std::string::npos) {
                result.status = FetchStatus::TemporarilyUnavailable;
            }
        }

        return result;
    }

    /**
     * @brief Stream audio ke FILE* pipe (STEP 5).
     *
     * Setelah mendapat URL dari fetch_stream(), gunakan ini untuk
     * download dan pipe ke FFmpeg.
     *
     * @param url     HTTPS URL dari StreamInfo
     * @param pipe    FILE* dari popen("ffmpeg ...", "w")
     * @param config  Optional stream configuration override
     * @return StreamResult dari Boost.Beast engine
     */
    beast_stream::StreamResult stream_to_ffmpeg(
        const std::string& url,
        FILE* pipe,
        const beast_stream::StreamConfig& config = {}) {

        return beast_stream::stream_to_pipe(stream_engine_, url, pipe, config);
    }

    /**
     * @brief Stream audio dengan custom chunk callback (STEP 5).
     *
     * Untuk kasus di mana caller ingin kontrol penuh atas data chunks.
     */
    beast_stream::StreamResult stream_with_callback(
        const std::string& url,
        beast_stream::ChunkCallback on_chunk,
        const beast_stream::StreamConfig& config = {},
        beast_stream::ProgressCallback on_progress = nullptr) {

        return stream_engine_.stream(url, std::move(on_chunk), config, std::move(on_progress));
    }

    /**
     * @brief Cancel semua active streams (STEP 10: cleanup).
     */
    void cancel_all_streams() {
        stream_engine_.cancel_all();
    }

    /**
     * @brief Health check ke sidecar.
     */
    bool check_sidecar_health() {
        auto res = client_.Get("/health");
        return res && res->status == 200;
    }

    /// Get circuit breaker state (untuk monitoring/logging)
    std::string circuit_state() const {
        return breaker_.state_string();
    }

    /// Get active stream count
    size_t active_streams() const {
        return stream_engine_.active_count();
    }

private:
    /// Single attempt to fetch from sidecar (tanpa retry)
    std::optional<StreamInfo> attempt_fetch(const std::string& video_id) {
        auto res = client_.Get("/stream?id=" + video_id);

        if (!res) {
            throw std::runtime_error("Cannot connect to sidecar");
        }

        if (res->status == 200) {
            return parse_response(res->body);
        }

        if (res->status == 503) {
            // Sidecar circuit breaker sedang cooldown
            throw std::runtime_error("Sidecar 503: " + res->body);
        }

        if (res->status == 502) {
            // Extraction failed — bisa di-retry
            throw std::runtime_error("Sidecar 502: extraction failed");
        }

        if (res->status == 400) {
            // Bad request — jangan retry, ini error permanen
            throw std::runtime_error("Bad request: " + res->body);
        }

        throw std::runtime_error(
            "Unexpected status " + std::to_string(res->status) + ": " + res->body);
    }

    /// Parse JSON response dari sidecar dan validasi (STEP 6)
    std::optional<StreamInfo> parse_response(const std::string& body) {
        try {
            auto j = nlohmann::json::parse(body);

            StreamInfo info;
            info.url = j.at("url").get<std::string>();
            info.title = j.value("title", "Unknown");
            info.duration_seconds = j.value("duration", 0.0);
            info.cached = j.value("cached", false);

            // STEP 6: Validate response
            auto validation = validate_sidecar_response(
                info.url, info.title, info.duration_seconds);

            if (!validation.all_passed()) {
                std::cerr << "[SidecarBridge] Validation failed: "
                          << validation.first_failure() << std::endl;
                return std::nullopt;
            }

            return info;
        } catch (const nlohmann::json::exception& e) {
            std::cerr << "[SidecarBridge] JSON parse error: " << e.what() << std::endl;
            return std::nullopt;
        }
    }

    BridgeConfig config_;
    httplib::Client client_;
    CircuitBreaker breaker_;
    beast_stream::AsyncStreamEngine stream_engine_;
};

/// Create BridgeConfig from environment variables
BridgeConfig config_from_env();

/// Get the global singleton SidecarBridge instance (lazy-initialized, thread-safe)
SidecarBridge& global_bridge();

/// Format a FetchResult for logging
std::string format_fetch_result(const FetchResult& result);

/// Convenience: fetch stream URL from sidecar then stream to FFmpeg pipe
std::pair<bool, std::string> fetch_and_stream(
    SidecarBridge& bridge,
    const std::string& video_id,
    const std::string& ffmpeg_cmd);

} // namespace dpp_yt