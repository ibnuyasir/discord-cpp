#include "handler.h"
#include <sstream>

namespace handler {

std::string bold(const std::string& text) {
    return "**" + text + "**";
}

std::string italic(const std::string& text) {
    return "*" + text + "*";
}

const std::string player_error_handler = "There was an error playing ";
const std::string play_error = "There was an error trying to search or play that song! Please try again.";
const std::string pause_error = "There was an error trying to pause the music!";
const std::string resume_error = "There was an error trying to resume the music!";
const std::string stop_error = "There was an error trying to stop the bot!";
const std::string exit_error = "There was an error trying to leave the voice channel";
const std::string clear_error = "There was an error trying to clear the queue!";
const std::string remove_management_error = "An error occurred while processing your request.";
const std::string clear_all_error = "An error occurred while clearing the queue.";

const std::string join_first = bold("[x]") + " You need to be in a voice channel to play music!";
const std::string not_connected = "I'm not connected to a voice channel!";
const std::string no_music_playing = "There is no music currently playing!";
const std::string no_music_resume = "There is no music to resume!";
const std::string unable_pause = "Unable to pause the music!";
const std::string unable_resume = "Unable to resume the music!";
const std::string bot_not_active = "The bot is not currently active in any voice channel!";
const std::string queue_empty = "The queue is currently empty!";
const std::string queue_already_empty = "The queue is already empty!";
const std::string queue_empty_remove = "The queue is currently empty! Nothing to remove.";
const std::string queue_empty_delete = "The queue is empty! Nothing to delete.";
const std::string no_music_queue = "There is no music in the queue!";
const std::string server_only = "This command can only be used in a server!";
const std::string no_results = "No results found on YouTube for your search query!";
const std::string selection_timeout = "Selection timed out. Use " + bold("/play") + " again to search.";
const std::string queue_empty_followup = "Queue is empty. Add more songs with " + bold("/play");
const std::string invalid_selection = "Invalid selection!";
const std::string searching = italic("Searching...");
const std::string stopped = bold("Stopped playback.");
const std::string left_channel = "Left the voice channel and cleared the queue!";
const std::string queue_cleared = bold("Queue cleared!");
const std::string idle_leaving = italic("Idle.") + " Leaving now...";
const std::string no_valid_numbers = "No valid song numbers provided!";
const std::string repeat_all_on = "Repeat All " + bold("ON") + " - the entire queue will loop when it ends.";
const std::string repeat_all_off = "Repeat All " + bold("OFF") + " - queue will no longer loop.";

// Message builders
std::string channel_lock(const std::string& channel_name) {
    return "The bot is currently in use on channel " + bold(channel_name) +
           ". Run the " + bold("/stop") + " command on that channel.";
}

std::string added_to_queue(const std::string& title) {
    return bold(title) + " has been added to the queue!";
}

std::string now_playing(const std::string& title, const std::string& duration_text, const std::string& repeat_indicator) {
    return "Now playing: " + bold(title) + " [" + duration_text + "]" + repeat_indicator;
}

std::string paused(const std::string& title) {
    return "Paused: " + bold(title);
}

std::string resumed(const std::string& title) {
    return "Resumed: " + bold(title);
}

std::string player_error_song(const std::string& title) {
    return "Error playing " + bold(italic(title)) + ". Skipping to next song...";
}

std::string player_error_with_title(const std::string& title) {
    return player_error_handler + bold(italic(title));
}

std::string selected_track(const std::string& title) {
    return "Selected: " + bold(title);
}

std::string removed_song(const std::string& title) {
    return "Removed " + bold(title) + " from the queue!";
}

std::string removed_multiple(const std::vector<std::string>& titles) {
    std::ostringstream oss;
    oss << "Removed " << titles.size() << " songs from the queue:\n";
    for (const auto& t : titles) {
        oss << "• " << bold(t) << "\n";
    }
    return oss.str();
}

std::string cleared_all(int count) {
    return "Cleared all " + bold(std::to_string(count)) + " songs from the queue!";
}

std::string queue_cleared_details(const std::string& current_song, int queue_length) {
    std::string message = queue_cleared;
    if (!current_song.empty()) {
        message += "\nStopped: " + bold(current_song);
    }
    if (queue_length > 0) {
        message += "\nRemoved " + std::to_string(queue_length) + " song(s) from queue";
    }
    return message;
}

std::string deleted_song(const std::string& title, int position) {
    return "Removed " + bold(title) + " (position " + std::to_string(position) + ") from the queue.";
}

std::string invalid_position(int max_position) {
    return "Invalid position! Please enter a number between 1 and " +
           std::to_string(max_position) + ". Use " + bold("/list") + " to see the queue.";
}

std::string invalid_song_number(int max_number) {
    return "Invalid song number! Please enter a number between 1 and " + std::to_string(max_number) + ".";
}

std::string invalid_song_numbers(const std::vector<int>& invalid_nums, int max_number) {
    std::ostringstream oss;
    oss << "Invalid song numbers: ";
    for (size_t i = 0; i < invalid_nums.size(); ++i) {
        if (i > 0) oss << ", ";
        oss << invalid_nums[i];
    }
    oss << ". Please use numbers between 1 and " << max_number << ".";
    return oss.str();
}

std::string repeat_one_on(const std::string& title) {
    return "Repeat " + bold("ONE") + " - now looping: " + bold(title);
}

std::string repeat_one_off() {
    return "Repeat " + bold("OFF") + " - no longer looping the current song.";
}

} // namespace handler