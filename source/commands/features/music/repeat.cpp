#include "repeat.h"
#include "music_queue.h"
#include "../../../lib/handler.h"

namespace music {

void handle_repeat(dpp::cluster& bot, const dpp::slashcommand_t& event) {
    dpp::snowflake guild_id = event.command.guild_id;

    std::lock_guard<std::mutex> lock(get_mutex());
    auto& queue = get_queue(guild_id);

    if (!queue.current_song.has_value()) {
        event.reply(handler::no_music_playing);
        return;
    }

    if (queue.repeat_mode == RepeatMode::One) {
        queue.repeat_mode = RepeatMode::Off;
        event.reply(handler::repeat_one_off());
    } else {
        queue.repeat_mode = RepeatMode::One;
        event.reply(handler::repeat_one_on(queue.current_song->title));
    }
}

} // namespace music