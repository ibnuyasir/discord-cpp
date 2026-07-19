#pragma once
#include <string>
#include <cstdint>

namespace cooldown {

/// Check if a user is on cooldown. Returns true if still on cooldown.
/// If not on cooldown, records the current time and returns false.
bool check(const std::string& user_id, uint64_t cooldown_ms = 5000);

/// Clear cooldown for a user
void clear(const std::string& user_id);

} // namespace cooldown