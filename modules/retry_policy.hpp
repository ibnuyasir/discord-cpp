#pragma once
/**
 * @file retry_policy.hpp
 * @brief STEP 7 — Retry policy dengan exponential backoff + jitter.
 *
 * Digunakan di sisi C++ untuk retry request ke sidecar.
 * Komplemen dari retry yang sudah ada di dalam sidecar (Python).
 */

#include <chrono>
#include <thread>
#include <random>
#include <functional>
#include <optional>
#include <string>
#include <iostream>

namespace dpp_yt {

/// Retry configuration
struct RetryConfig {
    /// Maximum number of retry attempts
    int max_retries = 3;

    /// Base delay untuk exponential backoff (ms)
    int base_delay_ms = 300;

    /// Maximum delay cap (ms)
    int max_delay_ms = 5000;

    /// Jitter factor (0.0 - 1.0): random tambahan delay
    double jitter_factor = 0.3;

    /// Multiplier per attempt (2 = double setiap retry)
    double backoff_multiplier = 2.0;
};

/// Result dari retry operation
template<typename T>
struct RetryResult {
    bool success = false;
    T value{};
    int attempts_made = 0;
    std::string last_error;
};

/// Calculate delay untuk attempt ke-N
inline std::chrono::milliseconds calculate_backoff(const RetryConfig& config, int attempt) {
    // Exponential: base * multiplier^(attempt-1)
    double delay = config.base_delay_ms *
                   std::pow(config.backoff_multiplier, attempt - 1);

    // Cap
    if (delay > config.max_delay_ms) {
        delay = config.max_delay_ms;
    }

    // Jitter: tambah random [0, delay * jitter_factor]
    if (config.jitter_factor > 0) {
        static thread_local std::mt19937 rng(std::random_device{}());
        std::uniform_real_distribution<double> dist(0.0, delay * config.jitter_factor);
        delay += dist(rng);
    }

    return std::chrono::milliseconds(static_cast<int>(delay));
}

/**
 * @brief Execute function with retry policy.
 *
 * @tparam T         Return type dari function
 * @param config     Retry configuration
 * @param func       Function yang akan di-retry. Return std::optional<T>.
 *                   Return std::nullopt untuk trigger retry.
 * @param on_retry   Optional callback saat retry (attempt_number, delay_ms)
 * @return RetryResult<T>
 */
template<typename T>
RetryResult<T> with_retry(
    const RetryConfig& config,
    std::function<std::optional<T>(int attempt)> func,
    std::function<void(int attempt, int delay_ms)> on_retry = nullptr)
{
    RetryResult<T> result;

    for (int attempt = 1; attempt <= config.max_retries; ++attempt) {
        result.attempts_made = attempt;

        try {
            auto value = func(attempt);
            if (value.has_value()) {
                result.success = true;
                result.value = std::move(*value);
                return result;
            }
            result.last_error = "Function returned nullopt";
        } catch (const std::exception& e) {
            result.last_error = e.what();
        }

        // Jangan sleep setelah attempt terakhir
        if (attempt < config.max_retries) {
            auto delay = calculate_backoff(config, attempt);
            if (on_retry) {
                on_retry(attempt, static_cast<int>(delay.count()));
            }
            std::this_thread::sleep_for(delay);
        }
    }

    result.success = false;
    return result;
}

/**
 * @brief Simplified retry untuk void functions (return bool success).
 */
inline bool retry_until_success(
    const RetryConfig& config,
    std::function<bool(int attempt)> func,
    std::function<void(int attempt, int delay_ms, const std::string& error)> on_retry = nullptr)
{
    std::string last_error;

    for (int attempt = 1; attempt <= config.max_retries; ++attempt) {
        try {
            if (func(attempt)) return true;
            last_error = "Attempt " + std::to_string(attempt) + " returned false";
        } catch (const std::exception& e) {
            last_error = e.what();
        }

        if (attempt < config.max_retries) {
            auto delay = calculate_backoff(config, attempt);
            if (on_retry) {
                on_retry(attempt, static_cast<int>(delay.count()), last_error);
            }
            std::this_thread::sleep_for(delay);
        }
    }

    return false;
}

} // namespace dpp_yt