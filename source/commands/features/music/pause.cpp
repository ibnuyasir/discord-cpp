#include "pause.h"
#include "music_queue.h"
#include "../../../lib/handler.h"

namespace music {

void handle_pause(dpp::cluster& bot, const dpp::slashcommand_t& event) {
    dpp::snowflake guild_id = event.command.guild_id;

    // Check if bot is in a voice channel (DPP v10 voice access)
    dpp::voiceconn* vc = event.from()->get_voice(guild_id);
    if (!vc || !vc->voiceclient || !vc->voiceclient->is_ready()) {
        event.reply(handler::not_connected);
        return;
    }

    // Check channel lock
    dpp::guild* g = dpp::find_guild(guild_id);
    if (g) {
        dpp::user issuing_user = event.command.get_issuing_user();
        auto voice_member = g->voice_members.find(issuing_user.id);
        if (voice_member != g->voice_members.end()) {
            auto session = get_active_session(guild_id);
            if (session && session->channel_id != voice_member->second.channel_id) {
                event.reply(handler::channel_lock(session->channel_name));
                return;
            }
        }
    }

    std::lock_guard<std::mutex> lock(get_mutex());
    auto& queue = get_queue(guild_id);

    if (!queue.is_playing || !queue.current_song.has_value()) {
        event.reply(handler::no_music_playing);
        return;
    }

    try {
        vc->voiceclient->pause_audio(true);
        event.reply(handler::paused(queue.current_song->title));
    } catch (...) {
        event.reply(handler::pause_error);
    }
}

} // namespace music