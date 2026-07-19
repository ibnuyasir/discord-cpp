#pragma once
#include <string>
#include <vector>
#include <functional>

namespace handler {

extern const std::string player_error_handler;
extern const std::string play_error;
extern const std::string pause_error;
extern const std::string resume_error;
extern const std::string stop_error;
extern const std::string exit_error;
extern const std::string clear_error;
extern const std::string remove_management_error;
extern const std::string clear_all_error;

// Common values
extern const std::string join_first;
extern const std::string not_connected;
extern const std::string no_music_playing;
extern const std::string no_music_resume;
extern const std::string unable_pause;
extern const std::string unable_resume;
extern const std::string bot_not_active;
extern const std::string queue_empty;
extern const std::string queue_already_empty;
extern const std::string queue_empty_remove;
extern const std::string queue_empty_delete;
extern const std::string no_music_queue;
extern const std::string server_only;
extern const std::string no_results;
extern const std::string selection_timeout;
extern const std::string queue_empty_followup;
extern const std::string invalid_selection;
extern const std::string searching;
extern const std::string stopped;
extern const std::string left_channel;
extern const std::string queue_cleared;
extern const std::string idle_leaving;
extern const std::string no_valid_numbers;
extern const std::string repeat_all_on;
extern const std::string repeat_all_off;

// Message builders
std::string channel_lock(const std::string& channel_name);
std::string added_to_queue(const std::string& title);
std::string now_playing(const std::string& title, const std::string& duration_text, const std::string& repeat_indicator = "");
std::string paused(const std::string& title);
std::string resumed(const std::string& title);
std::string player_error_song(const std::string& title);
std::string player_error_with_title(const std::string& title);
std::string selected_track(const std::string& title);
std::string removed_song(const std::string& title);
std::string removed_multiple(const std::vector<std::string>& titles);
std::string cleared_all(int count);
std::string queue_cleared_details(const std::string& current_song, int queue_length);
std::string deleted_song(const std::string& title, int position);
std::string invalid_position(int max_position);
std::string invalid_song_number(int max_number);
std::string invalid_song_numbers(const std::vector<int>& invalid_nums, int max_number);
std::string repeat_one_on(const std::string& title);
std::string repeat_one_off();

// Formatting helpers (Discord markdown)
std::string bold(const std::string& text);
std::string italic(const std::string& text);

} // namespace handler