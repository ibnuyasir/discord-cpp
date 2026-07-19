#include "remove_management.h"
#include "music_queue.h"
#include "../../../lib/handler.h"
#include <sstream>

namespace music {

void handle_remove_management(dpp::cluster& bot, const dpp::slashcommand_t& event) {
    dpp::snowflake guild_id = event.command.guild_id;

    if (guild_id == 0) {
        event.reply(dpp::message(handler::server_only).set_flags(dpp::m_ephemeral));
        return;
    }

    std::lock_guard<std::mutex> lock(get_mutex());
    auto& queue = get_queue(guild_id);

    if (queue.songs.empty()) {
        event.reply(dpp::message(handler::queue_empty_remove).set_flags(dpp::m_ephemeral));
        return;
    }

    // Build embed showing current queue
    dpp::embed embed;
    embed.set_color(0xFF6B6B);
    embed.set_title("Queue Removal Management");
    embed.set_description("Select songs to remove from the queue");
    embed.set_timestamp(time(nullptr));

    // Show currently playing song
    if (queue.current_song.has_value()) {
        embed.add_field(
            "Currently Playing (Cannot Remove)",
            "** - " + queue.current_song->title + "** Requested by: " + queue.current_song->requested_by,
            false
        );
    }

    // Show queue with numbers
    std::ostringstream oss;
    for (size_t i = 0; i < queue.songs.size(); ++i) {
        oss << handler::bold("[ " + std::to_string(i + 1) + " ].") << " " << queue.songs[i].title << "\n";
    }

    embed.add_field("Queue (Select by number)\n", oss.str().empty() ? "No songs in queue" : oss.str(), false);
    embed.add_field(
        "\n\nInstructions",
        "- Click \"Remove Single\" to remove one song by number\n"
        "- Click \"Remove Multiple\" to remove several songs at once\n"
        "- Click \"Clear All\" to empty the entire queue",
        false
    );

    // Create buttons
    dpp::component action_row;
    action_row.set_type(dpp::cot_action_row);
    action_row.add_component(
        dpp::component()
            .set_type(dpp::cot_button)
            .set_label("Remove Single")
            .set_style(dpp::cos_primary)
            .set_id("remove_single")
    );
    action_row.add_component(
        dpp::component()
            .set_type(dpp::cot_button)
            .set_label("Remove Multiple")
            .set_style(dpp::cos_secondary)
            .set_id("remove_multiple")
    );
    action_row.add_component(
        dpp::component()
            .set_type(dpp::cot_button)
            .set_label("Clear All")
            .set_style(dpp::cos_danger)
            .set_id("clear_all")
    );

    dpp::message msg(event.command.channel_id, "");
    msg.add_embed(embed);
    msg.add_component(action_row);
    event.reply(msg);

    // Note: Button interactions are handled in the main event loop
    // via on_button_click. See main.cpp for the button handler registration.
}

} // namespace music