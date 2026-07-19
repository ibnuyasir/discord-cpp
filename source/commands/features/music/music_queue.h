#pragma once
#include <dpp/dpp.h>
#include <string>
#include <vector>
#include <unordered_map>
#include <mutex>
#include <optional>
#include <atomic>

namespace music {

/// Repeat mode enumeration
enum class RepeatMode {
    Off,
    One,
    All
};

/// Song information
struct Song {
    std::string title;
    std::string url;
    std::string video_id;
    std::string duration;        // in seconds as string
    std::string thumbnail;
    std::string requested_by;
};

/// Active session info (which channel the bot is using in a guild)
struct ActiveSession {
    dpp::snowflake channel_id;
    std::string channel_name;
};

/// Per-guild music queue
struct GuildQueue {
    std::vector<Song> songs;
    bool is_playing = false;
    std::optional<Song> current_song;
    float volume = 0.5f;
    RepeatMode repeat_mode = RepeatMode::Off;
};

/// Pending audio info for voice_ready callback
struct PendingAudio {
    std::string audio_url;
    dpp::snowflake voice_channel_id;
    dpp::snowflake text_channel_id;
};

/// Stored search result for button interactions
struct StoredSearchResult {
    std::string title;
    std::string video_id;
    int duration_seconds = 0;
    std::string thumbnail;
};

/// Stored search session for a guild
struct SearchSession {
    std::vector<StoredSearchResult> results;
    std::string requested_by;
    dpp::snowflake voice_channel_id;
    dpp::snowflake text_channel_id;
};

/// Get or create a queue for a guild
GuildQueue& get_queue(dpp::snowflake guild_id);

/// Clear queue for a guild
void clear_queue(dpp::snowflake guild_id);

/// Set active session for a guild
void set_active_session(dpp::snowflake guild_id, dpp::snowflake channel_id, const std::string& channel_name);

/// Get active session for a guild
std::optional<ActiveSession> get_active_session(dpp::snowflake guild_id);

/// Clear active session for a guild
void clear_active_session(dpp::snowflake guild_id);

/// Get the global mutex for queue operations
std::mutex& get_mutex();

/// Set pending audio for when voice connection becomes ready
void set_pending_audio(dpp::snowflake guild_id, const std::string& audio_url,
                       dpp::snowflake voice_channel_id, dpp::snowflake text_channel_id);

/// Get and consume pending audio for a guild
std::optional<PendingAudio> consume_pending_audio(dpp::snowflake guild_id);

/// Store search results for button interaction
void store_search_results_impl(dpp::snowflake guild_id, const std::vector<StoredSearchResult>& results,
                               const std::string& requested_by,
                               dpp::snowflake voice_channel_id, dpp::snowflake text_channel_id);

/// Get stored search session for a guild
std::optional<SearchSession> get_search_session(dpp::snowflake guild_id);

/// Clear search session for a guild
void clear_search_session(dpp::snowflake guild_id);

/// Get the atomic stop flag for a guild's streaming thread (lock-free)
std::atomic<bool>& get_stop_flag(dpp::snowflake guild_id);

/// Signal the streaming thread to stop (lock-free)
void signal_stop(dpp::snowflake guild_id);

/// Clear the stop flag (call before starting a new stream)
void clear_stop_flag(dpp::snowflake guild_id);

} // namespace music