#include "autoleave.h"
#include "music_queue.h"
#include "../../../lib/handler.h"
#include <unordered_map>
#include <mutex>

namespace music {

// Store timer handles per guild for idle auto-leave
static std::unordered_map<uint64_t, dpp::timer> idle_timers;
static dpp::cluster* bot_ref = nullptr;
static std::mutex timer_mutex;

void start_idle_timer(dpp::cluster& bot, dpp::snowflake guild_id, dpp::snowflake channel_id) {
    std::lock_guard<std::mutex> lock(timer_mutex);
    bot_ref = &bot;

    // Cancel existing timer if any
    auto it = idle_timers.find(static_cast<uint64_t>(guild_id));
    if (it != idle_timers.end()) {
        bot.stop_timer(it->second);
        idle_timers.erase(it);
    }

    // Start a new timer (120 seconds = 2 minutes idle timeout)
    dpp::timer handle = bot.start_timer([&bot, guild_id, channel_id](dpp::timer timer_id) {
        // Auto-leave after idle timeout
        bot.message_create(dpp::message(channel_id, handler::idle_leaving));

        {
            std::lock_guard<std::mutex> q_lock(get_mutex());
            clear_queue(guild_id);
            clear_active_session(guild_id);
        }

        // disconnect_voice lives on the shard (discord_client), not on
        // dpp::cluster, so look up the guild's shard first
        dpp::guild* g = dpp::find_guild(guild_id);
        if (g) {
            if (dpp::discord_client* shard = bot.get_shard(g->shard_id)) {
                shard->disconnect_voice(guild_id);
            }
        }

        // Clean up timer reference
        {
            std::lock_guard<std::mutex> t_lock(timer_mutex);
            idle_timers.erase(static_cast<uint64_t>(guild_id));
        }

        bot.stop_timer(timer_id);
    }, 120, [](dpp::timer) {});

    idle_timers[static_cast<uint64_t>(guild_id)] = handle;
}

void cancel_idle_timer(dpp::snowflake guild_id) {
    std::lock_guard<std::mutex> lock(timer_mutex);
    auto it = idle_timers.find(static_cast<uint64_t>(guild_id));
    if (it != idle_timers.end()) {
        if (bot_ref) {
            bot_ref->stop_timer(it->second);
        }
        idle_timers.erase(it);
    }
}

} // namespace music