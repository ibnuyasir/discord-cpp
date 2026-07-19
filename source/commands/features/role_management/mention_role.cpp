#include "mention_role.h"
#include "../../../lib/handler.h"
#include <iostream>
#include <regex>
#include <chrono>
#include <ctime>
#include <sstream>
#include <iomanip>
#include <unordered_map>
#include <vector>
#include <mutex>

namespace role_mgmt {

struct ScheduledMention {
    dpp::snowflake role_id;
    std::string role_name;
    std::string message;
    std::chrono::system_clock::time_point scheduled_at;
    dpp::snowflake channel_id;
    std::string scheduled_by;
    dpp::timer timer_handle;
};

static std::unordered_map<uint64_t, std::vector<ScheduledMention>> scheduled_mentions;
static std::mutex schedule_mutex;
static std::optional<std::tm> parse_date(const std::string& date_str) {
    std::regex date_re(R"(^(\d{1,2})/(\d{1,2})/(\d{2,4})$)");
    std::smatch match;
    if (!std::regex_match(date_str, match, date_re)) return std::nullopt;

    int day = std::stoi(match[1].str());
    int month = std::stoi(match[2].str()) - 1; // 0-indexed
    int year = std::stoi(match[3].str());

    if (year < 100) year += 2000;

    std::tm tm = {};
    tm.tm_mday = day;
    tm.tm_mon = month;
    tm.tm_year = year - 1900;
    tm.tm_isdst = -1;

    std::time_t t = std::mktime(&tm);
    if (t == -1) return std::nullopt;

    std::tm* result = std::localtime(&t);
    if (result->tm_mday != day || result->tm_mon != month || result->tm_year != (year - 1900)) {
        return std::nullopt;
    }

    return tm;
}

/// Parse time string in HH:MM or HH:MM:SS format
struct ParsedTime {
    int hours;
    int minutes;
    int seconds;
};

static std::optional<ParsedTime> parse_time(const std::string& time_str) {
    std::regex time_re(R"(^(\d{1,2}):(\d{2})(?::(\d{2}))?$)");
    std::smatch match;
    if (!std::regex_match(time_str, match, time_re)) return std::nullopt;

    int hours = std::stoi(match[1].str());
    int minutes = std::stoi(match[2].str());
    int seconds = match[3].matched ? std::stoi(match[3].str()) : 0;

    if (hours < 0 || hours > 23) return std::nullopt;
    if (minutes < 0 || minutes > 59) return std::nullopt;
    if (seconds < 0 || seconds > 59) return std::nullopt;

    return ParsedTime{hours, minutes, seconds};
}

void handle_mention_role(dpp::cluster& bot, const dpp::slashcommand_t& event) {
    dpp::snowflake guild_id = event.command.guild_id;

    if (guild_id == 0) {
        event.reply(dpp::message(handler::bold("[x]") + " This command can only be used in a server!").set_flags(dpp::m_ephemeral));
        return;
    }

    // Get parameters
    dpp::snowflake role_id = std::get<dpp::snowflake>(event.get_parameter("role"));
    std::string message = std::get<std::string>(event.get_parameter("message"));

    std::string date_str;
    auto date_param = event.get_parameter("date");
    if (std::holds_alternative<std::string>(date_param)) {
        date_str = std::get<std::string>(date_param);
    }

    std::string time_str;
    auto time_param = event.get_parameter("time");
    if (std::holds_alternative<std::string>(time_param)) {
        time_str = std::get<std::string>(time_param);
    }

    // If time is provided without date, show error
    if (!time_str.empty() && date_str.empty()) {
        event.reply(dpp::message(
            handler::bold("[x]") + " You must provide a " + handler::bold("date") +
            " when specifying a " + handler::bold("time") + "."
        ).set_flags(dpp::m_ephemeral));
        return;
    }

    // Immediate mention if no date
    if (date_str.empty()) {
        dpp::embed embed;
        embed.set_color(0x5865F2);
        embed.set_description("<@&" + std::to_string(role_id) + "> " + message);
        embed.set_footer(dpp::embed_footer().set_text("Mentioned by " + event.command.usr.format_username()));
        embed.set_timestamp(time(nullptr));

        dpp::message msg(event.command.channel_id, "<@&" + std::to_string(role_id) + ">");
        msg.add_embed(embed);
        msg.allowed_mentions.parse_roles = true;
        event.reply(msg);
        return;
    }

    // Parse date
    auto parsed_date = parse_date(date_str);
    if (!parsed_date) {
        event.reply(dpp::message(
            handler::bold("[x]") + " Invalid date format! Please use " +
            handler::bold("dd/mm/yy") + " format (e.g., 25/12/25 for December 25, 2025)."
        ).set_flags(dpp::m_ephemeral));
        return;
    }

    // Apply time if provided
    if (!time_str.empty()) {
        auto parsed_time = parse_time(time_str);
        if (!parsed_time) {
            event.reply(dpp::message(
                handler::bold("[x]") + " Invalid time format! Please use " +
                handler::bold("HH:MM") + " format in 24-hour (e.g., 14:30 for 2:30 PM)."
            ).set_flags(dpp::m_ephemeral));
            return;
        }
        parsed_date->tm_hour = parsed_time->hours;
        parsed_date->tm_min = parsed_time->minutes;
        parsed_date->tm_sec = parsed_time->seconds;
    }

    std::time_t scheduled_time = std::mktime(&parsed_date.value());
    auto scheduled_tp = std::chrono::system_clock::from_time_t(scheduled_time);
    auto now = std::chrono::system_clock::now();

    if (scheduled_tp <= now) {
        event.reply(dpp::message(
            handler::bold("[x]") + " The scheduled date/time must be in the future!"
        ).set_flags(dpp::m_ephemeral));
        return;
    }

    auto delay = std::chrono::duration_cast<std::chrono::seconds>(scheduled_tp - now).count();
    dpp::snowflake channel_id = event.command.channel_id;
    std::string user_tag = event.command.usr.format_username();

    // Schedule the mention using D++ timer.
    // CRITICAL FIX: stop_timer MUST be called FIRST in the callback to prevent
    // the timer from firing a second time (start_timer fires repeatedly at the
    // given interval). Previously stop_timer was called AFTER message_create,
    // creating a race window where the timer could fire again before being stopped,
    // causing the "double message" bug.
    dpp::timer handle = bot.start_timer([&bot, guild_id, role_id, message, channel_id, user_tag](dpp::timer timer_id) {
        // IMMEDIATELY stop the timer to prevent re-firing (one-shot behavior)
        bot.stop_timer(timer_id);

        // Send the scheduled mention
        dpp::embed embed;
        embed.set_color(0x5865F2);
        embed.set_title("Scheduled Role Mention");
        embed.set_description("<@&" + std::to_string(role_id) + "> " + message);
        embed.set_footer(dpp::embed_footer().set_text("Scheduled by " + user_tag));
        embed.set_timestamp(time(nullptr));

        dpp::message msg(channel_id, "<@&" + std::to_string(role_id) + ">");
        msg.add_embed(embed);
        msg.allowed_mentions.parse_roles = true;
        bot.message_create(msg);

        // Remove from scheduled list
        std::lock_guard<std::mutex> lock(schedule_mutex);
        auto it = scheduled_mentions.find(static_cast<uint64_t>(guild_id));
        if (it != scheduled_mentions.end()) {
            auto& list = it->second;
            list.erase(std::remove_if(list.begin(), list.end(),
                [timer_id](const ScheduledMention& sm) { return sm.timer_handle == timer_id; }),
                list.end());
        }
    }, static_cast<uint64_t>(delay), [](dpp::timer) {});

    // Store scheduled mention
    {
        std::lock_guard<std::mutex> lock(schedule_mutex);
        dpp::guild* g = dpp::find_guild(guild_id);
        dpp::role* r = dpp::find_role(role_id);
        std::string role_name = r ? r->name : "Unknown";

        scheduled_mentions[static_cast<uint64_t>(guild_id)].push_back(ScheduledMention{
            role_id, role_name, message, scheduled_tp, channel_id, user_tag, handle
        });
    }

    // Reply with confirmation
    std::string display_time = time_str.empty() ? "00:00" : time_str;

    dpp::embed embed;
    embed.set_color(0x57F287);
    embed.add_field("Role", "<@&" + std::to_string(role_id) + ">", true);
    embed.add_field("Scheduled Date", date_str, true);
    embed.add_field("Scheduled Time", display_time, true);
    embed.add_field("Message", message, false);
    embed.set_footer(dpp::embed_footer().set_text("Scheduled by " + user_tag));
    embed.set_timestamp(time(nullptr));

    dpp::message msg(event.command.channel_id, "");
    msg.add_embed(embed);
    event.reply(msg);
}

} // namespace role_mgmt