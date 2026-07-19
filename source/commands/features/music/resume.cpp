#include "resume.h"
#include "music_queue.h"
#include "../../../lib/handler.h"

namespace music {

void handle_resume(dpp::cluster& bot, const dpp::slashcommand_t& event) {
    dpp::snowflake guild_id = event.command.guild_id;

    // Check if bot is in a voice channel
    dpp::voiceconn* vc = event.from()->get_voice(guild_id);
    if (!vc || !vc->voiceclient || !vc->voiceclient->is_ready()) {
        event.reply(handler::not_connected);
        return;
    }

    // Check channel lock
    dpp::guild* g = dpp::find_guild(guild_id);
    if (g) {
        auto voice_member = g->voice_members.find(event.command.usr.id);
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

    if (!queue.current_song.has_value()) {
        event.reply(handler::no_music_resume);
        return;
    }

    try {
        vc->voiceclient->pause_audio(false);
        event.reply(handler::resumed(queue.current_song->title));
    } catch (...) {
        event.reply(handler::resume_error);
    }
}

} // namespace music