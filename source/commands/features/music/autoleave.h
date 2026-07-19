#pragma once
#include <dpp/dpp.h>

namespace music {

/// Start the idle timer for a guild (auto-leave after 2 minutes)
void start_idle_timer(dpp::cluster& bot, dpp::snowflake guild_id, dpp::snowflake channel_id);

/// Cancel the idle timer for a guild
void cancel_idle_timer(dpp::snowflake guild_id);

} // namespace music