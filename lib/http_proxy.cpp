/**
 * @file http_proxy.cpp
 * @brief Implementasi HTTP Proxy pool dan rotation.
 */

#include "http_proxy.h"
#include <fstream>
#include <sstream>
#include <algorithm>
#include <random>
#include <regex>
#include <iostream>

namespace http {

// ─────────────────────────────────────────────────────────────────────────────
// ProxyEntry
// ─────────────────────────────────────────────────────────────────────────────

std::string ProxyEntry::to_string() const {
    return host + ":" + std::to_string(port);
}

std::string ProxyEntry::to_url() const {
    std::string scheme;
    switch (type) {
        case ProxyType::Http:   scheme = "http://"; break;
        case ProxyType::Https:  scheme = "https://"; break;
        case ProxyType::Socks5: scheme = "socks5://"; break;
        default: return "";
    }

    std::string auth;
    if (!username.empty()) {
        auth = username;
        if (!password.empty()) auth += ":" + password;
        auth += "@";
    }

    return scheme + auth + host + ":" + std::to_string(port);
}

// ─────────────────────────────────────────────────────────────────────────────
// ProxyPool
// ─────────────────────────────────────────────────────────────────────────────

bool ProxyPool::load_from_file(const std::string& filepath) {
    std::ifstream file(filepath);
    if (!file.is_open()) return false;

    // Format per line: type://[user:pass@]host:port
    // Contoh:
    //   http://proxy1.example.com:8080
    //   socks5://user:pass@proxy2.example.com:1080
    //   https://proxy3.example.com:443
    static const std::regex proxy_regex(
        R"(^(https?|socks5)://(?:([^:@]+)(?::([^@]+))?@)?([^:]+):(\d+)\s*$)",
        std::regex::icase
    );

    std::string line;
    int loaded = 0;

    while (std::getline(file, line)) {
        // Skip empty lines dan comments
        if (line.empty() || line[0] == '#') continue;

        std::smatch match;
        if (std::regex_match(line, match, proxy_regex)) {
            ProxyEntry entry;
            std::string type_str = match[1].str();
            std::transform(type_str.begin(), type_str.end(), type_str.begin(), ::tolower);

            if (type_str == "http") entry.type = ProxyType::Http;
            else if (type_str == "https") entry.type = ProxyType::Https;
            else if (type_str == "socks5") entry.type = ProxyType::Socks5;

            entry.username = match[2].str();
            entry.password = match[3].str();
            entry.host = match[4].str();
            entry.port = std::stoi(match[5].str());
            entry.is_healthy = true;
            entry.consecutive_failures = 0;

            add_proxy(std::move(entry));
            ++loaded;
        }
    }

    return loaded > 0;
}

void ProxyPool::add_proxy(ProxyEntry entry) {
    std::lock_guard<std::mutex> lock(mutex_);
    proxies_.push_back(std::move(entry));
}

std::optional<ProxyEntry> ProxyPool::next(RotationStrategy strategy) {
    std::lock_guard<std::mutex> lock(mutex_);

    if (proxies_.empty()) return std::nullopt;

    // Filter healthy proxies
    std::vector<size_t> healthy_indices;
    for (size_t i = 0; i < proxies_.size(); ++i) {
        if (proxies_[i].is_healthy) {
            healthy_indices.push_back(i);
        }
    }

    if (healthy_indices.empty()) {
        // Fallback: semua unhealthy, reset dan coba lagi
        for (auto& p : proxies_) {
            p.is_healthy = true;
            p.consecutive_failures = 0;
        }
        for (size_t i = 0; i < proxies_.size(); ++i) {
            healthy_indices.push_back(i);
        }
    }

    size_t selected_idx = 0;

    switch (strategy) {
        case RotationStrategy::RoundRobin: {
            size_t rr = round_robin_index_.fetch_add(1) % healthy_indices.size();
            selected_idx = healthy_indices[rr];
            break;
        }
        case RotationStrategy::Random: {
            static thread_local std::mt19937 rng(std::random_device{}());
            std::uniform_int_distribution<size_t> dist(0, healthy_indices.size() - 1);
            selected_idx = healthy_indices[dist(rng)];
            break;
        }
        case RotationStrategy::LeastFailed: {
            int min_failures = std::numeric_limits<int>::max();
            for (size_t idx : healthy_indices) {
                if (proxies_[idx].consecutive_failures < min_failures) {
                    min_failures = proxies_[idx].consecutive_failures;
                    selected_idx = idx;
                }
            }
            break;
        }
    }

    return proxies_[selected_idx];
}

void ProxyPool::report_success(const std::string& host, int port) {
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto& p : proxies_) {
        if (p.host == host && p.port == port) {
            p.consecutive_failures = 0;
            p.is_healthy = true;
            break;
        }
    }
}

void ProxyPool::report_failure(const std::string& host, int port, int threshold) {
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto& p : proxies_) {
        if (p.host == host && p.port == port) {
            p.consecutive_failures++;
            if (p.consecutive_failures >= threshold) {
                p.is_healthy = false;
            }
            break;
        }
    }
}

void ProxyPool::reset_all() {
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto& p : proxies_) {
        p.is_healthy = true;
        p.consecutive_failures = 0;
    }
}

size_t ProxyPool::healthy_count() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return std::count_if(proxies_.begin(), proxies_.end(),
                         [](const ProxyEntry& p) { return p.is_healthy; });
}

size_t ProxyPool::total_count() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return proxies_.size();
}

bool ProxyPool::empty() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return proxies_.empty();
}

// ─────────────────────────────────────────────────────────────────────────────
// Global singleton
// ─────────────────────────────────────────────────────────────────────────────

ProxyPool& global_proxy_pool() {
    static ProxyPool pool;
    return pool;
}

} // namespace http