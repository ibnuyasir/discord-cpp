#include <dpp/dpp.h>
#include <iostream>
#include <string>
#include <cstdlib>
#include <regex>
#include <sstream>
#include <thread>
#include <cstring>
#include "lib/config.h"
#include "lib/regsvr.h"
#include "lib/handler.h"
#include "commands/bot.h"
#include "commands/features/music/music_queue.h"
#include "commands/features/music/queue.h"
#include "commands/features/education/scholars.h"

/// Stream audio from URL to voice client using FFmpeg (for voice_ready callback)
///
/// Uses FFmpeg to decode the source URL into Ogg/Opus at 128kbps, 48kHz stereo,
/// then feeds complete Opus pages to DPP via send_audio_opus(). This avoids the
/// raw PCM bitrate/frame-size mismatch that caused audio corruption, and lets
/// FFmpeg handle all codec work in-process (via popen pipe) with proper bitrate
/// control rather than relying on raw PCM frame alignment.
static void stream_audio_from_ready(dpp::cluster* bot_ptr, dpp::voiceconn* vc, std::string audio_url, dpp::snowflake guild_id, dpp::snowflake voice_channel_id, dpp::snowflake text_channel_id) 
{
    // FFmpeg outputs RAW PCM: signed 16-bit little-endian, 48kHz, stereo.
    // We hand this straight to DPP's send_audio_raw(), which opus-encodes and
    // packetizes it internally. This replaces the previous approach of piping
    // an Ogg/Opus container into send_audio_opus() — that function expects
    // pre-demuxed Opus PACKETS, not a raw Ogg byte stream, so feeding it
    // arbitrary 16KB slices of an Ogg container (page headers, segment
    // tables, etc. mixed in with the audio) corrupted the stream and is why
    // no audio (or garbage audio) was reaching Discord.
    std::string cmd = "ffmpeg -reconnect 1 -reconnect_streamed 1 -reconnect_at_eof 1 "
                      "-reconnect_delay_max 5 "
                      "-user_agent 'Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 "
                      "(KHTML, like Gecko) Chrome/124.0.0.0 Safari/537.36' "
                      "-headers 'Referer: https://www.youtube.com/\\r\\nOrigin: https://www.youtube.com\\r\\n' "
                      "-i '" + audio_url + "' "
                      "-f s16le -ar 48000 -ac 2 "
                      "-loglevel quiet pipe:1";

    FILE* pipe = popen(cmd.c_str(), "r");
    if (!pipe) {
        bot_ptr->message_create(dpp::message(text_channel_id, "Error: Failed to start audio stream."));
        return;
    }

    // DPP recommends sending raw PCM in chunks of send_audio_raw_max_length
    // (11520 bytes = 60ms of 48kHz/stereo/16-bit audio) so it is not left to
    // split/pad partial frames itself.
    constexpr size_t PCM_CHUNK_SIZE = 11520;
    std::vector<uint8_t> buffer(PCM_CHUNK_SIZE);

    // Helper to read one full chunk (fread can return short reads on a pipe).
    auto read_full_chunk = [&](std::vector<uint8_t>& buf) -> size_t {
        size_t total = 0;
        while (total < buf.size()) {
            size_t n = fread(buf.data() + total, 1, buf.size() - total, pipe);
            if (n == 0) break; // EOF or error
            total += n;
        }
        return total;
    };

    // Pre-buffer a handful of chunks (~300ms) to smooth out the start.
    constexpr int PRE_BUFFER_CHUNKS = 5;
    std::vector<std::vector<uint8_t>> pre_buffer;
    for (int i = 0; i < PRE_BUFFER_CHUNKS; ++i) {
        std::vector<uint8_t> chunk(PCM_CHUNK_SIZE);
        size_t got = read_full_chunk(chunk);
        if (got == 0) break;
        chunk.resize(got);
        pre_buffer.push_back(std::move(chunk));
    }

    if (vc && vc->voiceclient && vc->voiceclient->is_ready()) {
        for (auto& chunk : pre_buffer) {
            vc->voiceclient->send_audio_raw(reinterpret_cast<uint16_t*>(chunk.data()), chunk.size());
        }
    }
    pre_buffer.clear();

    // Main streaming loop
    while (true) {
        if (!vc || !vc->voiceclient || !vc->voiceclient->is_ready()) break;
        if (music::get_stop_flag(guild_id).load(std::memory_order_acquire)) break;

        size_t bytes_read = read_full_chunk(buffer);
        if (bytes_read == 0) break;

        vc->voiceclient->send_audio_raw(reinterpret_cast<uint16_t*>(buffer.data()), bytes_read);

        // Throttle: wait if DPP's internal buffer has >5s of audio queued
        while (vc && vc->voiceclient && vc->voiceclient->is_ready() &&
               vc->voiceclient->get_secs_remaining() > 5.0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
    }

    pclose(pipe);

    // Song finished naturally - play next
    bool should_play_next = false;
    {
        std::lock_guard<std::mutex> lock(music::get_mutex());
        auto& queue = music::get_queue(guild_id);
        if (queue.is_playing) {
            should_play_next = true;
        }
    }

    if (should_play_next) {
        // play_next_song() locks internally; do not wrap it in a lock here.
        music::play_next_song(*bot_ptr, guild_id, voice_channel_id, text_channel_id);
    }
}

int main()
{
    config::load("api.conf");
    std::string token = config::get("DISCORD_TOKEN");
    if (token.empty())
    {
        std::cerr << "Error: DISCORD_TOKEN not set in api.conf" << std::endl;
        return 1;
    }
    commands::init();

    dpp::cluster bot(token, dpp::i_guilds | dpp::i_guild_messages | dpp::i_guild_voice_states);
    bot.on_log(dpp::utility::cout_logger());


    bot.on_ready([&bot](const dpp::ready_t &event) {
        std::cout << "BOT AS " << bot.me.username << "#" << bot.me.discriminator << std::endl;
        for (auto& [guild_id, guild] : dpp::get_guild_cache()->get_container()) {
            regsvr::register_guild_commands(bot, guild_id);
        }
    });

    bot.on_guild_create([&bot](const dpp::guild_create_t &event) {
        std::cout << "Joining "
                  << event.created.name
                  << " - ID_["
                  << event.created.id
                  << "] servers..."
                  << std::endl;

        regsvr::register_guild_commands(bot, event.created.id);
    });

    bot.on_slashcommand([&bot](const dpp::slashcommand_t &event) {
        std::string cmd_name = event.command.get_command_name();
        const auto* handler = commands::get_handler(cmd_name);
        if (handler) {
            try{
                (*handler)(bot, event);
            }catch (const std::exception& e) {
                std::cerr << "Error executing command '" << cmd_name << "': " << e.what() << std::endl;
                // Only attempt error reply if interaction is fresh (< 14 minutes old)
                // and hasn't been acknowledged yet. Stale interactions cause
                // "Malformed HTTP response" errors (token expired after 15 min).
                auto age = std::chrono::duration_cast<std::chrono::seconds>(
                    std::chrono::system_clock::now() -
                    std::chrono::system_clock::from_time_t(
                        static_cast<time_t>((static_cast<uint64_t>(event.command.id) >> 22) / 1000 + 1420070400)
                    )
                ).count();
                if (age < 840) { // 14 minutes = 840 seconds
                    try {
                        event.reply(dpp::message("An error occurred. Please try again.").set_flags(dpp::m_ephemeral));
                    } catch (...) {
                        // Interaction may already be acknowledged — ignore
                    }
                }
            }
        }
    });

    bot.on_button_click([&bot](const dpp::button_click_t &event) {
        std::string custom_id = event.custom_id;

        // YouTube track selection - actually queue the selected song
        // Button IDs are 1-based (yt_select_1 through yt_select_5) matching display labels.
        // Convert to 0-based index for array access.
        if (custom_id.rfind("yt_select_", 0) == 0) {
            std::string index_str = custom_id.substr(10); // "yt_select_".length() == 10
            int index = 0;
            try { index = std::stoi(index_str) - 1; } catch (...) { index = -1; }
            if (index < 0) {
                event.reply(dpp::message("Invalid selection.").set_flags(dpp::m_ephemeral));
                return;
            }
            music::handle_yt_select(bot, event, index);
            return;
        }

        if (custom_id == "remove_single") {
            dpp::interaction_modal_response modal("single_remove_modal", "Remove Single Song");
            modal.add_component(dpp::component().set_label("Song Number to Remove")
                                                .set_id("song_number")
                                                .set_type(dpp::cot_text)
                                                .set_placeholder("Enter the number (e.g., 1, 2, 3...)")
                                                .set_min_length(1)
                                                .set_max_length(3)
                                                .set_text_style(dpp::text_short));
            event.dialog(modal);
            return;
        }
        if (custom_id == "remove_multiple") {
            dpp::interaction_modal_response modal("multiple_remove_modal", "Remove Multiple Songs");
            modal.add_component(
                dpp::component().set_label("Song Numbers to Remove")
                                .set_id("song_numbers")
                                .set_type(dpp::cot_text)
                                .set_placeholder("Enter numbers separated by commas (e.g., 1,3,5)")
                                .set_min_length(1)
                                .set_max_length(50)
                                .set_text_style(dpp::text_short));
            event.dialog(modal);
            return;
        }
        if (custom_id == "clear_all") {
            dpp::snowflake guild_id = event.command.guild_id;
            std::lock_guard<std::mutex> lock(music::get_mutex());
            auto& queue = music::get_queue(guild_id);
            int count = static_cast<int>(queue.songs.size());
            queue.songs.clear();
            event.reply(dpp::message(handler::cleared_all(count)).set_flags(dpp::m_ephemeral));
            return;
        }

        // Scholars pagination and selection - handle properly
        if (custom_id.rfind("scholars_select_", 0) == 0 ||
            custom_id == "scholars_prev" || custom_id == "scholars_next") {
            education::handle_scholars_button(bot, event, custom_id);
            return;
        }
    });

    bot.on_form_submit([&bot](const dpp::form_submit_t &event) {
        std::string modal_id = event.custom_id;
        dpp::snowflake guild_id = event.command.guild_id;
        if (modal_id == "single_remove_modal") {
            std::string song_num_str = std::get<std::string>(event.components[0].components[0].value);
            int song_number = 0;
            try { song_number = std::stoi(song_num_str); } catch (...) {}

            std::lock_guard<std::mutex> lock(music::get_mutex());
            auto& queue = music::get_queue(guild_id);

            if (song_number < 1 || song_number > static_cast<int>(queue.songs.size())) {
                event.reply(dpp::message(handler::invalid_song_number(static_cast<int>(queue.songs.size()))).set_flags(dpp::m_ephemeral));
                return;
            }
            std::string title = queue.songs[song_number - 1].title;
            queue.songs.erase(queue.songs.begin() + (song_number - 1));
            event.reply(dpp::message(handler::removed_song(title)).set_flags(dpp::m_ephemeral));
            return;
        }
        if (modal_id == "multiple_remove_modal") {
            std::string numbers_str = std::get<std::string>(event.components[0].components[0].value);
            std::vector<int> numbers;
            std::istringstream iss(numbers_str);
            std::string token;
            while (std::getline(iss, token, ',')) {
                try {
                    int n = std::stoi(token);
                    numbers.push_back(n);
                } catch (...) {}
            }
            if (numbers.empty()) {
                event.reply(dpp::message(handler::no_valid_numbers).set_flags(dpp::m_ephemeral));
                return;
            }
            std::lock_guard<std::mutex> lock(music::get_mutex());
            auto& queue = music::get_queue(guild_id);
            std::vector<int> invalid_nums;
            for (int n : numbers) {
                if (n < 1 || n > static_cast<int>(queue.songs.size())) {
                    invalid_nums.push_back(n);
                }
            }
            if (!invalid_nums.empty()) {
                event.reply(dpp::message(handler::invalid_song_numbers(invalid_nums, static_cast<int>(queue.songs.size()))).set_flags(dpp::m_ephemeral));
                return;
            }
            std::sort(numbers.begin(), numbers.end(), std::greater<int>());
            std::vector<std::string> removed_titles;
            for (int n : numbers) {
                removed_titles.push_back(queue.songs[n - 1].title);
                queue.songs.erase(queue.songs.begin() + (n - 1));
            }
            event.reply(dpp::message(handler::removed_multiple(removed_titles)).set_flags(dpp::m_ephemeral));
            return;
        }
    });

    bot.on_voice_state_update([&bot](const dpp::voice_state_update_t &event) {
        /*Do Nothing*/
    });

    bot.on_voice_ready([&bot](const dpp::voice_ready_t &event) {
        std::cout << "[Voice] Voice connection ready for guild " << event.voice_channel_id << std::endl;

        // Check if there's pending audio to stream for this guild
        // We need to find the guild_id from the voice channel
        dpp::channel* ch = dpp::find_channel(event.voice_channel_id);
        if (!ch) return;

        dpp::snowflake guild_id = ch->guild_id;

        auto pending = music::consume_pending_audio(guild_id);
        if (pending) {
            // Get the voice connection
            dpp::guild* g = dpp::find_guild(guild_id);
            if (!g) return;

            dpp::discord_client* shard = bot.get_shard(g->shard_id);
            if (!shard) return;

            dpp::voiceconn* vc = shard->get_voice(guild_id);
            if (vc && vc->voiceclient && vc->voiceclient->is_ready()) {
                // Stream audio in a detached thread
                std::thread audio_thread(stream_audio_from_ready, &bot, vc,
                                          pending->audio_url, guild_id,
                                          pending->voice_channel_id, pending->text_channel_id);
                audio_thread.detach();
            }
        }
    });

    bot.start(dpp::st_wait);
    return 0;
}
