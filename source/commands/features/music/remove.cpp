#include "remove.h"
#include "music_queue.h"
#include "autoleave.h"
#include "../../../lib/handler.h"

namespace music {

void handle_remove(dpp::cluster& bot, const dpp::slashcommand_t& event) {
    dpp::snowflake guild_id = event.command.guild_id;

    // Check if bot is in a voice channel
    dpp::voiceconn* vc = event.from()->get_voice(guild_id);
    if (!vc || !vc->voiceclient || !vc->voiceclient->is_ready()) {
        event.reply(handler::not_connected);
        return;
    }

    std::lock_guard<std::mutex> lock(get_mutex());
    auto& queue = get_queue(guild_id);

    if (queue.songs.empty() && !queue.current_song.has_value()) {
        event.reply(handler::queue_already_empty);
        return;
    }

    try {
        // Stop audio
        vc->voiceclient->stop_audio();

        // Cancel idle timer
        cancel_idle_timer(guild_id);

        int queue_length = static_cast<int>(queue.songs.size());
        std::string current_song_title = queue.current_song.has_value() ? queue.current_song->title : "";

        clear_queue(guild_id);

        event.reply(handler::queue_cleared_details(current_song_title, queue_length));
    } catch (...) {
        event.reply(handler::clear_error);
    }
}

} // namespace music