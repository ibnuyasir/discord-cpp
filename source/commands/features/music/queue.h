#pragma once
#include <dpp/dpp.h>

namespace music {

/// Handle the /play slash command
void handle_play(dpp::cluster& bot, const dpp::slashcommand_t& event);

/// Play the next song in the queue for a guild
void play_next_song(dpp::cluster& bot, dpp::snowflake guild_id, dpp::snowflake voice_channel_id, dpp::snowflake text_channel_id);

/// Handle YouTube track selection from button click
void handle_yt_select(dpp::cluster& bot, const dpp::button_click_t& event, int index);

} // namespace music