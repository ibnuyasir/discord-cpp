#include "queue.h"
#include "music_queue.h"
#include "autoleave.h"
#include "../../../lib/handler.h"
#include "sidecar_bridge.hpp"
#include <nlohmann/json.hpp>
#include <iostream>
#include <regex>
#include <array>
#include <cstdio>
#include <sstream>
#include <iomanip>
#include <thread>
#include <cstring>
#include <chrono>

namespace music
{
    using json = nlohmann::json;

    static bool is_interaction_fresh(const dpp::interaction &cmd)
    {
        constexpr uint64_t DISCORD_EPOCH = 1420070400ULL;
        uint64_t interaction_ms = static_cast<uint64_t>(cmd.id) >> 22;
        auto interaction_time = std::chrono::system_clock::from_time_t(static_cast<time_t>(interaction_ms / 1000 + DISCORD_EPOCH));
        auto age = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now() - interaction_time).count();
        return age < 840;
    }
    static std::string format_duration(int seconds)
    {
        if (seconds <= 0) return "0:00";
        int hrs = seconds / 3600;
        int mins = (seconds % 3600) / 60;
        int secs = seconds % 60;

        std::ostringstream oss;
        if (hrs > 0)
        {
            oss << hrs << ":" << std::setfill('0') << std::setw(2) << mins << ":" << std::setfill('0') << std::setw(2) << secs;
        }
        else
        {
            oss << mins << ":" << std::setfill('0') << std::setw(2) << secs;
        }
        return oss.str();
    }
    static std::string get_direct_audio_url(const std::string &video_id)
    {
        auto result = dpp_yt::global_bridge().fetch_stream(video_id);
        if (result.status == dpp_yt::FetchStatus::Ok && result.info)
        {
            return result.info->url;
        }

        std::cerr << "[queue] fetch_stream failed for " << video_id << ": " << result.error_message << " (attempts=" << result.attempts_made << ")" << std::endl;
        return "";
    }
    struct VideoInfo
    {
        std::string title;
        int duration = 0;
        std::string thumbnail;
    };
    static std::optional<VideoInfo> get_video_info(const std::string &video_id)
    {
        auto result = dpp_yt::global_bridge().fetch_stream(video_id);

        if (result.status != dpp_yt::FetchStatus::Ok || !result.info)
        {
            std::cerr << "[queue] get_video_info failed for " << video_id << ": " << result.error_message << std::endl;
            return std::nullopt;
        }
        VideoInfo info;
        info.title = result.info->title;
        info.duration = static_cast<int>(result.info->duration_seconds);
        info.thumbnail = "https://img.youtube.com/vi/" + video_id + "/hqdefault.jpg";
        return info;
    }

    struct SearchResultInternal
    {
        std::string title;
        std::string video_id;
        int duration_seconds = 0;
        std::string thumbnail;
    };

    static std::string exec_command(const std::string &cmd, int timeout_sec = 30)
    {
        std::string result;
        std::array<char, 4096> buffer;
        std::string full_cmd = "timeout " + std::to_string(timeout_sec) + " " + cmd + " 2>/dev/null";
        FILE *pipe = popen(full_cmd.c_str(), "r");
        if (!pipe) return "";
        
        while (fgets(buffer.data(), buffer.size(), pipe) != nullptr) {
            result += buffer.data();
        }
        pclose(pipe);
        return result;
    }

    static std::vector<SearchResultInternal> search_youtube(const std::string &query, int limit = 5)
    {
        std::vector<SearchResultInternal> results;

        std::string output = exec_command(
            "yt-dlp --dump-json --no-playlist --skip-download "
            "--flat-playlist 'ytsearch" +
                std::to_string(limit) + ":" + query + "'",
            20);

        if (output.empty()) return results;

        std::istringstream stream(output);
        std::string line;
        while (std::getline(stream, line))
        {
            if (line.empty()) continue;
            try
            {
                auto j = json::parse(line);
                SearchResultInternal sr;
                sr.title = j.value("title", "Unknown Title");
                sr.video_id = j.value("id", "");
                sr.duration_seconds = j.value("duration", 0);
                if (j.contains("thumbnail"))
                {
                    sr.thumbnail = j["thumbnail"].get<std::string>();
                }
                else if (j.contains("thumbnails") && j["thumbnails"].is_array() && !j["thumbnails"].empty())
                {
                    sr.thumbnail = j["thumbnails"].back().value("url", "");
                }
                if (!sr.video_id.empty())
                {
                    results.push_back(sr);
                }
            }
            catch (...)
            {
                continue;
            }
        }

        return results;
    }

    static std::string check_channel_lock(dpp::snowflake guild_id, dpp::snowflake voice_channel_id)
    {
        auto session = get_active_session(guild_id);
        if (session && session->channel_id != voice_channel_id)
        {
            return handler::channel_lock(session->channel_name);
        }
        return "";
    }

    static void stream_audio_to_voice(dpp::cluster *bot_ptr, dpp::voiceconn *vc, std::string audio_url,
                                      dpp::snowflake guild_id, dpp::snowflake voice_channel_id,
                                      dpp::snowflake text_channel_id)
    {
        std::string ffmpeg_cmd = "ffmpeg -reconnect 1 -reconnect_streamed 1 -reconnect_at_eof 1 "
                                 "-reconnect_delay_max 5 "
                                 "-user_agent 'Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 "
                                 "(KHTML, like Gecko) Chrome/124.0.0.0 Safari/537.36' "
                                 "-headers 'Referer: https://www.youtube.com/\\r\\nOrigin: https://www.youtube.com\\r\\n' "
                                 "-i '" +
                                 audio_url + "' "
                                             "-f s16le -ar 48000 -ac 2 "
                                             "-loglevel quiet pipe:1";

        FILE *pipe = popen(ffmpeg_cmd.c_str(), "r");
        if (!pipe)
        {
            bot_ptr->message_create(dpp::message(text_channel_id, "Error: Failed to start audio stream."));
            return;
        }

        constexpr size_t PCM_CHUNK_SIZE = 11520;
        std::vector<uint8_t> buffer(PCM_CHUNK_SIZE);

        auto read_full_chunk = [&](std::vector<uint8_t> &buf) -> size_t
        {
            size_t total = 0;
            while (total < buf.size())
            {
                size_t n = fread(buf.data() + total, 1, buf.size() - total, pipe);
                if (n == 0)
                    break;
                total += n;
            }
            return total;
        };

        constexpr int PRE_BUFFER_CHUNKS = 5;
        std::vector<std::vector<uint8_t>> pre_buffer;
        for (int i = 0; i < PRE_BUFFER_CHUNKS; ++i)
        {
            std::vector<uint8_t> chunk(PCM_CHUNK_SIZE);
            size_t got = read_full_chunk(chunk);
            if (got == 0)
                break;
            chunk.resize(got);
            pre_buffer.push_back(std::move(chunk));
        }

        if (vc && vc->voiceclient && vc->voiceclient->is_ready())
        {
            for (auto &chunk : pre_buffer)
            {
                vc->voiceclient->send_audio_raw(reinterpret_cast<uint16_t *>(chunk.data()), chunk.size());
            }
        }
        pre_buffer.clear();

        while (true)
        {
            if (!vc || !vc->voiceclient || !vc->voiceclient->is_ready())
            {
                break;
            }

            if (get_stop_flag(guild_id).load(std::memory_order_acquire))
            {
                break;
            }

            size_t bytes_read = read_full_chunk(buffer);
            if (bytes_read == 0)
            {
                break;
            }

            vc->voiceclient->send_audio_raw(reinterpret_cast<uint16_t *>(buffer.data()), bytes_read);

            while (vc && vc->voiceclient && vc->voiceclient->is_ready() &&
                   vc->voiceclient->get_secs_remaining() > 5.0)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(20));
            }
        }

        pclose(pipe);

        bool should_play_next = false;
        {
            std::lock_guard<std::mutex> lock(get_mutex());
            auto &queue = get_queue(guild_id);
            if (queue.is_playing)
            {
                should_play_next = true;
            }
        }

        if (should_play_next)
        {
            play_next_song(*bot_ptr, guild_id, voice_channel_id, text_channel_id);
        }
    }

    void play_next_song(dpp::cluster &bot, dpp::snowflake guild_id, dpp::snowflake voice_channel_id, dpp::snowflake text_channel_id)
    {
        Song song;
        RepeatMode repeat_mode;

        {
            std::lock_guard<std::mutex> lock(get_mutex());
            auto &queue = get_queue(guild_id);

            if (queue.songs.empty() && queue.repeat_mode != RepeatMode::One)
            {
                queue.is_playing = false;
                queue.current_song = std::nullopt;

                start_idle_timer(bot, guild_id, text_channel_id);

                bot.message_create(dpp::message(text_channel_id, handler::queue_empty_followup));
                return;
            }

            if (queue.repeat_mode == RepeatMode::One && queue.current_song.has_value())
            {
                song = queue.current_song.value();
            }
            else if (queue.repeat_mode == RepeatMode::All)
            {
                if (queue.current_song.has_value())
                {
                    queue.songs.push_back(queue.current_song.value());
                }
                if (queue.songs.empty())
                {
                    queue.is_playing = false;
                    queue.current_song = std::nullopt;
                    return;
                }
                song = queue.songs.front();
                queue.songs.erase(queue.songs.begin());
            }
            else
            {
                if (queue.songs.empty())
                {
                    queue.is_playing = false;
                    queue.current_song = std::nullopt;
                    return;
                }
                song = queue.songs.front();
                queue.songs.erase(queue.songs.begin());
            }

            queue.current_song = song;
            queue.is_playing = true;
            repeat_mode = queue.repeat_mode;
        }

        cancel_idle_timer(guild_id);

        clear_stop_flag(guild_id);

        std::cout << "Playing song: " << song.title << " " << song.video_id << std::endl;

        std::string audio_url = get_direct_audio_url(song.video_id);
        if (audio_url.empty())
        {
            bot.message_create(dpp::message(text_channel_id, handler::player_error_with_title(song.title)));

            bool has_more = false;
            {
                std::lock_guard<std::mutex> lock(get_mutex());
                auto &queue = get_queue(guild_id);
                queue.is_playing = false;
                has_more = !queue.songs.empty();
            }
            if (has_more)
            {
                play_next_song(bot, guild_id, voice_channel_id, text_channel_id);
            }
            return;
        }

        int duration_sec = 0;
        try
        {
            duration_sec = std::stoi(song.duration);
        }
        catch (...)
        {
        }
        std::string duration_text = format_duration(duration_sec);

        std::string repeat_indicator;
        if (repeat_mode == RepeatMode::One)
            repeat_indicator = "RES{SINGLE_REPEAT_ON}";
        if (repeat_mode == RepeatMode::All)
            repeat_indicator = "⟳";

        bot.message_create(dpp::message(text_channel_id, handler::now_playing(song.title, duration_text, repeat_indicator)));

        dpp::guild *g = dpp::find_guild(guild_id);
        if (!g)
            return;

        dpp::discord_client *shard = bot.get_shard(g->shard_id);
        if (!shard)
            return;

        dpp::voiceconn *vc = shard->get_voice(guild_id);

        if (vc && vc->voiceclient && vc->voiceclient->is_ready())
        {
            vc->voiceclient->stop_audio();

            std::thread audio_thread(stream_audio_to_voice, &bot, vc, audio_url,
                                     guild_id, voice_channel_id, text_channel_id);
            audio_thread.detach();
        }
        else
        {
            set_pending_audio(guild_id, audio_url, voice_channel_id, text_channel_id);
            shard->connect_voice(guild_id, voice_channel_id, false, false);
        }
    }

    void handle_yt_select(dpp::cluster &bot, const dpp::button_click_t &event, int index)
    {
        dpp::snowflake guild_id = event.command.guild_id;

        Song song;
        dpp::snowflake voice_channel_id;
        dpp::snowflake text_channel_id;
        bool should_play = false;

        {
            std::lock_guard<std::mutex> lock(get_mutex());
            auto session = get_search_session(guild_id);

            if (!session)
            {
                event.reply(dpp::message(handler::invalid_selection).set_flags(dpp::m_ephemeral));
                return;
            }

            if (index < 0 || index >= static_cast<int>(session->results.size()))
            {
                event.reply(dpp::message(handler::invalid_selection).set_flags(dpp::m_ephemeral));
                return;
            }

            const auto &selected = session->results[index];
            std::string video_url = "https://www.youtube.com/watch?v=" + selected.video_id;

            song = Song{
                selected.title,
                video_url,
                selected.video_id,
                std::to_string(selected.duration_seconds),
                selected.thumbnail,
                session->requested_by};

            auto &queue = get_queue(guild_id);
            queue.songs.push_back(song);

            voice_channel_id = session->voice_channel_id;
            text_channel_id = session->text_channel_id;

            clear_search_session(guild_id);

            should_play = !queue.is_playing;
        }

        event.reply(dpp::message(handler::selected_track(song.title)).set_flags(dpp::m_ephemeral));

        if (should_play)
        {
            play_next_song(bot, guild_id, voice_channel_id, text_channel_id);
        }
    }

    void handle_play(dpp::cluster &bot, const dpp::slashcommand_t &event)
    {
        dpp::snowflake guild_id = event.command.guild_id;

        dpp::guild *g = dpp::find_guild(guild_id);
        if (!g)
        {
            event.reply(handler::join_first);
            return;
        }

        dpp::user issuing_user = event.command.get_issuing_user();
        auto voice_member = g->voice_members.find(issuing_user.id);
        if (voice_member == g->voice_members.end() || voice_member->second.channel_id == 0)
        {
            event.reply(handler::join_first);
            return;
        }

        dpp::snowflake voice_channel_id = voice_member->second.channel_id;
        dpp::channel *vc = dpp::find_channel(voice_channel_id);
        std::string voice_channel_name = vc ? vc->name : "Unknown";

        std::string lock_msg = check_channel_lock(guild_id, voice_channel_id);
        if (!lock_msg.empty())
        {
            event.reply(lock_msg);
            return;
        }

        std::string search_query = std::get<std::string>(event.get_parameter("query"));

        event.thinking(false, [&bot, event, guild_id, voice_channel_id, voice_channel_name, search_query](const dpp::confirmation_callback_t &)
                       {
        {
            std::lock_guard<std::mutex> lock(get_mutex());
            set_active_session(guild_id, voice_channel_id, voice_channel_name);
            cancel_idle_timer(guild_id);
        }

        std::regex yt_regex(R"((?:youtube\.com\/(?:watch\?v=|shorts\/)|youtu\.be\/)([a-zA-Z0-9_-]{11}))");
        std::smatch match;

        dpp::user issuing_user = event.command.get_issuing_user();

        if (std::regex_search(search_query, match, yt_regex)) {
            std::string video_id = match[1].str();
            std::string video_url = "https://www.youtube.com/watch?v=" + video_id;

            std::string song_title = "Unknown Title";
            std::string song_duration = "0";
            std::string song_thumbnail;

            auto info = get_video_info(video_id);
            if (info) {
                song_title = info->title;
                song_duration = std::to_string(info->duration);
                song_thumbnail = info->thumbnail;
            }

            Song song{song_title, video_url, video_id, song_duration, song_thumbnail, issuing_user.format_username()};

            bool should_play = false;
            {
                std::lock_guard<std::mutex> lock(get_mutex());
                auto& queue = get_queue(guild_id);
                queue.songs.push_back(song);
                should_play = !queue.is_playing;
            }

            if (is_interaction_fresh(event.command)) {
                event.edit_response(handler::added_to_queue(song.title));
            }

            if (should_play) {
                play_next_song(bot, guild_id, voice_channel_id, event.command.channel_id);
            }
        } else {
            event.edit_response(handler::searching);

            auto results = search_youtube(search_query, 5);
            if (results.empty()) {
                event.edit_response(handler::no_results);
                return;
            }

            std::vector<StoredSearchResult> stored_results;
            for (const auto& r : results) {
                stored_results.push_back(StoredSearchResult{r.title, r.video_id, r.duration_seconds, r.thumbnail});
            }

            {
                std::lock_guard<std::mutex> lock(get_mutex());
                store_search_results_impl(guild_id, stored_results, issuing_user.format_username(),
                                          voice_channel_id, event.command.channel_id);
            }

            dpp::embed embed;
            embed.set_color(0xFF0000);
            embed.set_title("Available music");
            embed.set_description("Results for: " + handler::bold(search_query) + "\nSelect a track by clicking a button below.");
            embed.set_timestamp(time(nullptr));

            for (size_t i = 0; i < results.size(); ++i) {
                std::string duration_text = format_duration(results[i].duration_seconds);
                embed.add_field(
                    std::to_string(i + 1) + ". " + results[i].title,
                    "|$_times| Duration: `" + duration_text + "`",
                    false
                );
            }

            if (!results.empty() && !results[0].thumbnail.empty()) {
                embed.set_thumbnail(results[0].thumbnail);
            }

            dpp::component action_row;
            action_row.set_type(dpp::cot_action_row);
            for (size_t i = 0; i < results.size(); ++i) {
                action_row.add_component(
                    dpp::component()
                        .set_type(dpp::cot_button)
                        .set_label(std::to_string(i + 1))
                        .set_style(dpp::cos_primary)
                        .set_id("yt_select_" + std::to_string(i + 1))
                );
            }

            dpp::message msg(event.command.channel_id, "");
            msg.add_embed(embed);
            msg.add_component(action_row);
            event.edit_response(msg);
        } });
    }
}
