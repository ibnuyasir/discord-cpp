#include "cooldown.h"
#include <unordered_map>
#include <chrono>

namespace cooldown {

static std::unordered_map<std::string, uint64_t> cooldowns;

static uint64_t now_ms() {
    return static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now().time_since_epoch()
        ).count()
    );
}

bool check(const std::string& user_id, uint64_t cooldown_ms) {
    uint64_t now = now_ms();
    auto it = cooldowns.find(user_id);
    uint64_t last_used = (it != cooldowns.end()) ? it->second : 0;

    if (now - last_used < cooldown_ms) {
        return true; // still on cooldown
    }

    cooldowns[user_id] = now;
    return false;
}

void clear(const std::string& user_id) {
    cooldowns.erase(user_id);
}

}