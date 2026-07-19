#include "list.h"
#include "music_queue.h"
#include "../../../lib/handler.h"
#include <sstream>

namespace music {

void handle_list(dpp::cluster& bot, const dpp::slashcommand_t& event) {
    dpp::snowflake guild_id = event.command.guild_id;

    if (guild_id == 0) {
        event.reply(dpp::message(handler::server_only).set_flags(dpp::m_ephemeral));
        return;
    }

    std::lock_guard<std::mutex> lock(get_mutex());
    auto& queue = get_queue(guild_id);

    if (queue.songs.empty() && !queue.current_song.has_value()) {
        event.reply(dpp::message(handler::queue_empty).set_flags(dpp::m_ephemeral));
        return;
    }

    dpp::embed embed;
    embed.set_color(0x0099FF);
    embed.set_title("> Current Music Queue");
    embed.set_timestamp(time(nullptr));

    // Show repeat mode
    std::string repeat_status = "Repeat: OFF";
    if (queue.repeat_mode == RepeatMode::One) {
        repeat_status = "Repeat: ONE (current song)";
    } else if (queue.repeat_mode == RepeatMode::All) {
        repeat_status = "Repeat: ALL (entire queue)";
    }
    embed.set_description(repeat_status);

    if (queue.current_song.has_value()) {
        embed.add_field(
            "Now Playing",
            handler::bold(queue.current_song->title) + "\nRequested by: " + queue.current_song->requested_by,
            false
        );
    }

    if (!queue.songs.empty()) {
        std::ostringstream oss;
        size_t show_count = std::min(queue.songs.size(), size_t(10));
        for (size_t i = 0; i < show_count; ++i) {
            oss << (i + 1) << ". " << handler::bold(queue.songs[i].title)
                << "\n   Requested by: " << queue.songs[i].requested_by << "\n\n";
        }

        embed.add_field("Up Next", oss.str(), false);

        if (queue.songs.size() > 10) {
            embed.add_field(
                "Queue Info",
                "... and " + std::to_string(queue.songs.size() - 10) + " more songs in queue\nTotal songs: " + std::to_string(queue.songs.size()),
                false
            );
        } else {
            embed.add_field("Queue Info", "Total songs: " + std::to_string(queue.songs.size()), false);
        }
    } else if (queue.current_song.has_value()) {
        embed.add_field("Queue Info", "No songs in queue", false);
    }

    dpp::message msg(event.command.channel_id, "");
    msg.add_embed(embed);
    event.reply(msg);
}

} // namespace music