#pragma once
#include <dpp/dpp.h>
#include <string>
#include <vector>
#include <optional>
#include <mutex>
#include <unordered_map>

namespace education {

/// Paper result structure (shared for state management)
struct ScholarPaper {
    std::string source;
    std::string identifier;
    std::string title;
    std::string creator;
    std::string url;
    std::string pdf_url;
    std::string doi;
    std::string scihub_url;
};

/// Stored scholars search session for pagination
struct ScholarsSession {
    std::vector<ScholarPaper> results;
    std::string query;
    std::string source;
    int current_page = 0;
    dpp::snowflake channel_id;
};

/// Handle the /scholars slash command
void handle_scholars(dpp::cluster& bot, const dpp::slashcommand_t& event);

/// Handle scholars button interactions (pagination and selection)
void handle_scholars_button(dpp::cluster& bot, const dpp::button_click_t& event, const std::string& custom_id);

} // namespace education