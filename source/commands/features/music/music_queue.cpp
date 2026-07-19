#include "music_queue.h"

namespace music {

static std::unordered_map<uint64_t, GuildQueue> queues;
static std::unordered_map<uint64_t, ActiveSession> active_sessions;
static std::unordered_map<uint64_t, PendingAudio> pending_audios;
static std::unordered_map<uint64_t, SearchSession> search_sessions;
static std::unordered_map<uint64_t, std::unique_ptr<std::atomic<bool>>> stop_flags;
static std::mutex queue_mutex;

GuildQueue& get_queue(dpp::snowflake guild_id) {
    auto it = queues.find(static_cast<uint64_t>(guild_id));
    if (it == queues.end()) {
        queues[static_cast<uint64_t>(guild_id)] = GuildQueue{};
    }
    return queues[static_cast<uint64_t>(guild_id)];
}

void clear_queue(dpp::snowflake guild_id) {
    queues.erase(static_cast<uint64_t>(guild_id));
    active_sessions.erase(static_cast<uint64_t>(guild_id));
}

void set_active_session(dpp::snowflake guild_id, dpp::snowflake channel_id, const std::string& channel_name) {
    active_sessions[static_cast<uint64_t>(guild_id)] = ActiveSession{channel_id, channel_name};
}

std::optional<ActiveSession> get_active_session(dpp::snowflake guild_id) {
    auto it = active_sessions.find(static_cast<uint64_t>(guild_id));
    if (it != active_sessions.end()) {
        return it->second;
    }
    return std::nullopt;
}

void clear_active_session(dpp::snowflake guild_id) {
    active_sessions.erase(static_cast<uint64_t>(guild_id));
}

std::mutex& get_mutex() {
    return queue_mutex;
}

void set_pending_audio(dpp::snowflake guild_id, const std::string& audio_url,
                       dpp::snowflake voice_channel_id, dpp::snowflake text_channel_id) {
    pending_audios[static_cast<uint64_t>(guild_id)] = PendingAudio{audio_url, voice_channel_id, text_channel_id};
}

std::optional<PendingAudio> consume_pending_audio(dpp::snowflake guild_id) {
    auto it = pending_audios.find(static_cast<uint64_t>(guild_id));
    if (it != pending_audios.end()) {
        auto result = it->second;
        pending_audios.erase(it);
        return result;
    }
    return std::nullopt;
}

// Explicit template instantiation is not ideal here, so we use a concrete function
// that accepts the StoredSearchResult vector directly
void store_search_results_impl(dpp::snowflake guild_id, const std::vector<StoredSearchResult>& results,
                               const std::string& requested_by,
                               dpp::snowflake voice_channel_id, dpp::snowflake text_channel_id) {
    SearchSession session;
    session.results = results;
    session.requested_by = requested_by;
    session.voice_channel_id = voice_channel_id;
    session.text_channel_id = text_channel_id;
    search_sessions[static_cast<uint64_t>(guild_id)] = session;
}

std::optional<SearchSession> get_search_session(dpp::snowflake guild_id) {
    auto it = search_sessions.find(static_cast<uint64_t>(guild_id));
    if (it != search_sessions.end()) {
        return it->second;
    }
    return std::nullopt;
}

void clear_search_session(dpp::snowflake guild_id) {
    search_sessions.erase(static_cast<uint64_t>(guild_id));
}

std::atomic<bool>& get_stop_flag(dpp::snowflake guild_id) {
    auto key = static_cast<uint64_t>(guild_id);
    auto it = stop_flags.find(key);
    if (it == stop_flags.end()) {
        stop_flags[key] = std::make_unique<std::atomic<bool>>(false);
    }
    return *stop_flags[key];
}

void signal_stop(dpp::snowflake guild_id) {
    get_stop_flag(guild_id).store(true, std::memory_order_release);
}

void clear_stop_flag(dpp::snowflake guild_id) {
    get_stop_flag(guild_id).store(false, std::memory_order_release);
}

} // namespace music