#pragma once
#include <dpp/dpp.h>
#include <vector>

namespace regsvr {

/// Register all slash commands for a specific guild
void register_guild_commands(dpp::cluster& bot, dpp::snowflake guild_id);

/// Get all slash command definitions
std::vector<dpp::slashcommand> get_command_definitions(dpp::snowflake bot_id);

} // namespace regsvr