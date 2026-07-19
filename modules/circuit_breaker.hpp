#pragma once
/**
 * @file circuit_breaker.hpp
 * @brief Circuit Breaker pattern implementation untuk C++ side.
 *
 * STEP 7 — Retry & Recovery: circuit breaker di sisi C++ (lapis kedua).
 * Lapis pertama ada di sidecar (Python). Ini melindungi bot dari
 * terus-menerus menghantam sidecar yang sedang overloaded.
 *
 * States:
 *   CLOSED  -> normal operation, request diteruskan
 *   OPEN    -> semua request langsung ditolak (cooldown period)
 *   HALF_OPEN -> izinkan 1 request percobaan untuk test recovery
 */

#include <chrono>
#include <mutex>
#include <atomic>
#include <string>

namespace dpp_yt {

enum class CircuitState {
    Closed,
    Open,
    HalfOpen
};

/// Configuration untuk circuit breaker
struct CircuitBreakerConfig {
    /// Jumlah kegagalan beruntun sebelum circuit open
    int failure_threshold = 5;

    /// Durasi cooldown saat circuit open
    std::chrono::seconds cooldown_duration{30};

    /// Jumlah success berturut-turut di half-open untuk kembali ke closed
    int success_threshold = 2;
};

class CircuitBreaker {
public:
    explicit CircuitBreaker(CircuitBreakerConfig config = {})
        : config_(std::move(config)) {}

    /// Check apakah request boleh diteruskan
    /// Return true jika boleh, false jika circuit open
    bool allow_request() {
        std::lock_guard<std::mutex> lock(mutex_);
        auto now = std::chrono::steady_clock::now();

        switch (state_) {
            case CircuitState::Closed:
                return true;

            case CircuitState::Open: {
                auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(
                    now - opened_at_);
                if (elapsed >= config_.cooldown_duration) {
                    // Cooldown selesai -> transition ke half-open
                    state_ = CircuitState::HalfOpen;
                    half_open_successes_ = 0;
                    return true;  // Izinkan 1 percobaan
                }
                return false;  // Masih dalam cooldown
            }

            case CircuitState::HalfOpen:
                return true;  // Izinkan percobaan
        }
        return false;
    }

    /// Record successful request
    void record_success() {
        std::lock_guard<std::mutex> lock(mutex_);
        consecutive_failures_ = 0;

        if (state_ == CircuitState::HalfOpen) {
            half_open_successes_++;
            if (half_open_successes_ >= config_.success_threshold) {
                // Recovery confirmed -> kembali ke closed
                state_ = CircuitState::Closed;
            }
        }
    }

    /// Record failed request
    void record_failure() {
        std::lock_guard<std::mutex> lock(mutex_);
        consecutive_failures_++;
        half_open_successes_ = 0;

        if (state_ == CircuitState::HalfOpen) {
            // Gagal di half-open -> langsung buka lagi
            state_ = CircuitState::Open;
            opened_at_ = std::chrono::steady_clock::now();
        } else if (state_ == CircuitState::Closed &&
                   consecutive_failures_ >= config_.failure_threshold) {
            state_ = CircuitState::Open;
            opened_at_ = std::chrono::steady_clock::now();
        }
    }

    /// Get current state
    CircuitState state() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return state_;
    }

    /// Get state as string (untuk logging)
    std::string state_string() const {
        switch (state()) {
            case CircuitState::Closed:   return "CLOSED";
            case CircuitState::Open:     return "OPEN";
            case CircuitState::HalfOpen: return "HALF_OPEN";
        }
        return "UNKNOWN";
    }

    /// Get remaining cooldown time (0 jika tidak dalam cooldown)
    std::chrono::seconds remaining_cooldown() const {
        std::lock_guard<std::mutex> lock(mutex_);
        if (state_ != CircuitState::Open) return std::chrono::seconds{0};

        auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(
            std::chrono::steady_clock::now() - opened_at_);
        auto remaining = config_.cooldown_duration - elapsed;
        return remaining.count() > 0 ? remaining : std::chrono::seconds{0};
    }

    /// Reset circuit breaker ke initial state
    void reset() {
        std::lock_guard<std::mutex> lock(mutex_);
        state_ = CircuitState::Closed;
        consecutive_failures_ = 0;
        half_open_successes_ = 0;
    }

    /// Get consecutive failure count
    int failure_count() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return consecutive_failures_;
    }

private:
    mutable std::mutex mutex_;
    CircuitBreakerConfig config_;
    CircuitState state_ = CircuitState::Closed;
    int consecutive_failures_ = 0;
    int half_open_successes_ = 0;
    std::chrono::steady_clock::time_point opened_at_;
};

} // namespace dpp_yt