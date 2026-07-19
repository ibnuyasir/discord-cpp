#include "repeatall.h"
#include "music_queue.h"
#include "../../../lib/handler.h"

namespace music {

void handle_repeatall(dpp::cluster& bot, const dpp::slashcommand_t& event) {
    dpp::snowflake guild_id = event.command.guild_id;

    std::lock_guard<std::mutex> lock(get_mutex());
    auto& queue = get_queue(guild_id);

    if (!queue.current_song.has_value() && queue.songs.empty()) {
        event.reply(handler::no_music_queue);
        return;
    }

    if (queue.repeat_mode == RepeatMode::All) {
        queue.repeat_mode = RepeatMode::Off;
        event.reply(handler::repeat_all_off);
    } else {
        queue.repeat_mode = RepeatMode::All;
        event.reply(handler::repeat_all_on);
    }
}

} // namespace music