#include "exit.h"
#include "music_queue.h"
#include "autoleave.h"
#include "../../../lib/handler.h"

namespace music {

void handle_exit(dpp::cluster& bot, const dpp::slashcommand_t& event) {
    dpp::snowflake guild_id = event.command.guild_id;

    // Check if bot is in a voice channel
    dpp::voiceconn* vc = event.from()->get_voice(guild_id);
    if (!vc || !vc->voiceclient || !vc->voiceclient->is_ready()) {
        event.reply(handler::not_connected);
        return;
    }

    try {
        // Signal the streaming thread to stop (lock-free, immediate)
        signal_stop(guild_id);

        // Stop audio
        vc->voiceclient->stop_audio();

        // Cancel idle timer and clear queue
        cancel_idle_timer(guild_id);
        {
            std::lock_guard<std::mutex> lock(get_mutex());
            clear_queue(guild_id);
            clear_active_session(guild_id);
        }

        // Disconnect from voice - disconnect_voice lives on the shard
        // (discord_client), not on dpp::cluster
        event.from()->disconnect_voice(guild_id);

        event.reply(handler::left_channel);
    } catch (...) {
        event.reply(handler::exit_error);
    }
}

} // namespace music