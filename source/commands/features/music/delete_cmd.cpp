#include "delete_cmd.h"
#include "music_queue.h"
#include "../../../lib/handler.h"

namespace music {
void handle_delete(dpp::cluster& bot, const dpp::slashcommand_t& event) {
    dpp::snowflake guild_id = event.command.guild_id;
    std::lock_guard<std::mutex> lock(get_mutex());

    auto& queue = get_queue(guild_id);

    if (queue.songs.empty()) {
        event.reply(handler::queue_empty_delete);
        return;
    }
    int64_t position = std::get<int64_t>(event.get_parameter("position"));
    if (position < 1 || position > static_cast<int64_t>(queue.songs.size())) {
        event.reply(handler::invalid_position(static_cast<int>(queue.songs.size())));
        return;
    }
    Song removed = queue.songs[position - 1];
    queue.songs.erase(queue.songs.begin() + (position - 1));
    event.reply(handler::deleted_song(removed.title, static_cast<int>(position)));
}
}