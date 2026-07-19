#include "regsvr.h"
#include "../commands/bot.h"
#include <iostream>

namespace regsvr {

void register_guild_commands(dpp::cluster& bot, dpp::snowflake guild_id) {
    auto commands = get_command_definitions(bot.me.id);

    std::cout << "REGISTERING: " << guild_id << std::endl;

    bot.guild_bulk_command_create(commands, guild_id, [guild_id](const dpp::confirmation_callback_t& callback) {
        if (callback.is_error()) {
            std::cerr << "ERROR [" << guild_id << "]: " << callback.get_error().message << std::endl;
        } else {
            std::cout << "REGISTERED_TO: " << guild_id << std::endl;
        }
    });
}

std::vector<dpp::slashcommand> get_command_definitions(dpp::snowflake bot_id) {
    std::vector<dpp::slashcommand> cmds;

    // Menu command
    {
        dpp::slashcommand cmd("menu", "Show bot menu", bot_id);
        cmds.push_back(cmd);
    }

    // Show log command
    {
        dpp::slashcommand cmd("show_log", "LOGS", bot_id);
        cmds.push_back(cmd);
    }

    // Need help command
    {
        dpp::slashcommand cmd("needhelp", "Help!", bot_id);
        cmds.push_back(cmd);
    }

    // Developers command
    {
        dpp::slashcommand cmd("developers", "Author", bot_id);
        cmds.push_back(cmd);
    }

    // Test media command
    {
        dpp::slashcommand cmd("test_media", "Test send media", bot_id);
        cmds.push_back(cmd);
    }

    // Play command
    {
        dpp::slashcommand cmd("play", "Play music from YouTube in voice channel", bot_id);
        cmd.add_option(dpp::command_option(dpp::co_string, "query", "Song name or YouTube URL", true));
        cmds.push_back(cmd);
    }

    // Pause command
    {
        dpp::slashcommand cmd("pause", "Pause the currently playing music", bot_id);
        cmds.push_back(cmd);
    }

    // Resume command
    {
        dpp::slashcommand cmd("resume", "Resume the paused music", bot_id);
        cmds.push_back(cmd);
    }

    // Clear command
    {
        dpp::slashcommand cmd("clear", "Clear the music queue and stop playing", bot_id);
        cmds.push_back(cmd);
    }

    // Leave command
    {
        dpp::slashcommand cmd("leave", "Make the bot leave the voice channel", bot_id);
        cmds.push_back(cmd);
    }

    // List command
    {
        dpp::slashcommand cmd("list", "Show the current music queue", bot_id);
        cmds.push_back(cmd);
    }

    // Remove management command
    {
        dpp::slashcommand cmd("remove-management", "Manage queue removal with interactive interface", bot_id);
        cmds.push_back(cmd);
    }

    // Repeat command
    {
        dpp::slashcommand cmd("repeat", "Toggle repeat for the current song (loop one)", bot_id);
        cmds.push_back(cmd);
    }

    // Repeat all command
    {
        dpp::slashcommand cmd("repeatall", "Toggle repeat for the entire queue (loop all)", bot_id);
        cmds.push_back(cmd);
    }

    // Delete command
    {
        dpp::slashcommand cmd("delete", "Delete a specific song from the queue by its position number", bot_id);
        cmd.add_option(dpp::command_option(dpp::co_integer, "position", "The position number of the song to delete (use /list to see positions)", true).set_min_value(1));
        cmds.push_back(cmd);
    }

    // Stop command
    {
        dpp::slashcommand cmd("stop", "Stop the bot, clear the queue, and release it from the current channel", bot_id);
        cmds.push_back(cmd);
    }

    // Math LaTeX command
    {
        dpp::slashcommand cmd("math_latex", "Render LaTeX syntax into a math formula using KaTeX (PNG output)", bot_id);
        cmd.add_option(dpp::command_option(dpp::co_string, "syntax", "LaTeX/KaTeX syntax to render (e.g. \\frac{a}{b}, \\sqrt{x})", true));
        cmds.push_back(cmd);
    }

    // Scholars command
    {
        dpp::slashcommand cmd("scholars", "Search academic papers from multiple sources", bot_id);
        cmd.add_option(dpp::command_option(dpp::co_string, "query", "Search query for academic papers", true));
        cmd.add_option(
            dpp::command_option(dpp::co_string, "source", "Source to search (default: all)", false)
                .add_choice(dpp::command_option_choice("[all] All Sources", std::string("all")))
                .add_choice(dpp::command_option_choice("[Archive.svg] Archive.org", std::string("archive")))
                .add_choice(dpp::command_option_choice("[arXiv.svg] arXiv", std::string("arxiv")))
                .add_choice(dpp::command_option_choice("[CORE.svg] CORE", std::string("core")))
        );
        cmd.add_option(dpp::command_option(dpp::co_string, "doi", "Search by DOI (e.g., 10.1000/xyz123)", false));
        cmds.push_back(cmd);
    }

    // Mention role command
    {
        dpp::slashcommand cmd("mention_role", "Mention a specific role with an optional scheduled date and time", bot_id);
        cmd.add_option(dpp::command_option(dpp::co_role, "role", "The role to mention", true));
        cmd.add_option(dpp::command_option(dpp::co_string, "message", "The message to send with the role mention", true));
        cmd.add_option(dpp::command_option(dpp::co_string, "date", "Schedule date in dd/mm/yy format (optional)", false));
        cmd.add_option(dpp::command_option(dpp::co_string, "time", "Schedule time in HH:MM format, 24h (optional, requires date)", false));
        cmds.push_back(cmd);
    }

    return cmds;
}

} // namespace regsvr