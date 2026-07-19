#pragma once
/**
 * @file sidecar_client.hpp
 * @brief Client dari sisi DPP bot (C++) ke sidecar Python — versi terbaru.
 *
 * Menggantikan STEP 1 lama (hit langsung ke youtube.com).
 * Sekarang menggunakan:
 *   - cpp-httplib untuk HTTP request ke sidecar (STEP 1-4)
 *   - Boost.Beast untuk HTTPS streaming download (STEP 5)
 *   - Circuit breaker + retry policy (STEP 7)
 *   - Stream validation (STEP 6)
 *
 * Ini adalah wrapper tipis di atas modules/sidecar_bridge.hpp
 * untuk backward compatibility dengan code yang sudah ada.
 *
 * Dependensi:
 *   - cpp-httplib (header-only)
 *   - nlohmann/json
 *   - Boost.Beast + Boost.Asio
 *   - OpenSSL
 */

#include "../modules/sidecar_bridge.hpp"

namespace dpp_yt {

/**
 * @class SidecarClient
 * @brief Backward-compatible wrapper.
 *
 * Untuk code lama yang sudah menggunakan SidecarClient,
 * interface tetap sama tapi internal sekarang pakai SidecarBridge.
 */
class SidecarClient {
public:
    explicit SidecarClient(const std::string& host = "127.0.0.1", int port = 8787) {
        BridgeConfig cfg;
        cfg.sidecar_host = host;
        cfg.sidecar_port = port;
        bridge_ = std::make_unique<SidecarBridge>(std::move(cfg));
    }

    /// Fetch stream info dari sidecar (STEP 1-4 + STEP 6 validation)
    FetchResult fetch_stream(const std::string& video_id, int max_local_retries = 3) {
        // Override retry count jika caller specify
        // (bridge sudah handle retry internally)
        return bridge_->fetch_stream(video_id);
    }

    /// Stream audio ke FFmpeg pipe (STEP 5)
    beast_stream::StreamResult stream_audio(const std::string& url, FILE* pipe) {
        return bridge_->stream_to_ffmpeg(url, pipe);
    }

    /// Health check
    bool is_sidecar_healthy() {
        return bridge_->check_sidecar_health();
    }

    /// Get circuit breaker state
    std::string circuit_state() const {
        return bridge_->circuit_state();
    }

    /// Cancel all active streams (STEP 10)
    void cancel_all() {
        bridge_->cancel_all_streams();
    }

    /// Access underlying bridge untuk advanced usage
    SidecarBridge& bridge() { return *bridge_; }

private:
    std::unique_ptr<SidecarBridge> bridge_;
};

} // namespace dpp_yt