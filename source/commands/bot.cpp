#include "bot.h"
#include "msg/menu.h"
#include "msg/dev.h"
#include "features/music/queue.h"
#include "features/music/pause.h"
#include "features/music/resume.h"
#include "features/music/stop.h"
#include "features/music/exit.h"
#include "features/music/list.h"
#include "features/music/remove.h"
#include "features/music/remove_management.h"
#include "features/music/repeat.h"
#include "features/music/repeatall.h"
#include "features/music/delete_cmd.h"
#include "features/education/latex.h"
#include "features/education/scholars.h"
#include "features/role_management/mention_role.h"
#include "../lib/handler.h"
#include <filesystem>
#include <iostream>

namespace commands {

static std::unordered_map<std::string, CommandHandler> handlers;

void register_handler(const std::string& name, CommandHandler handler) {
    handlers[name] = std::move(handler);
}

const CommandHandler* get_handler(const std::string& name) {
    auto it = handlers.find(name);
    if (it != handlers.end()) {
        return &it->second;
    }
    return nullptr;
}

void init() {
    // Menu command
    register_handler("menu", [](dpp::cluster& bot, const dpp::slashcommand_t& event) {
        event.reply(msg::menu_text());
    });

    // Show log command
    register_handler("show_log", [](dpp::cluster& bot, const dpp::slashcommand_t& event) {
        std::string file_path = std::filesystem::current_path().string() + "/src/commands/cache/logs.txt";
        dpp::message msg(event.command.channel_id, "");
        msg.add_file("logs.txt", dpp::utility::read_file(file_path));
        event.reply(msg);
    });

    // Need help command
    register_handler("needhelp", [](dpp::cluster& bot, const dpp::slashcommand_t& event) {
        event.reply("Lorem Ipsum Dolor Sit Amet");
    });

    // Developers command
    // FIX: Previously called both edit_response AND reply after thinking (defer),
    // which triggered 40060 "Interaction has already been acknowledged" error.
    // After thinking(), only edit_response or followUp is valid — never reply().
    register_handler("developers", [](dpp::cluster& bot, const dpp::slashcommand_t& event) {
        event.thinking(false, [&bot, event](const dpp::confirmation_callback_t& cb) {
            event.edit_response(dev::github() + "\n" + dev::dev_name());
        });
    });

    // Test media command
    register_handler("test_media", [](dpp::cluster& bot, const dpp::slashcommand_t& event) {
        std::string file_path = std::filesystem::current_path().string() + "/src/commands/cache/t.txt";
        dpp::message msg(event.command.channel_id, "");
        msg.add_file("t.txt", dpp::utility::read_file(file_path));
        event.reply(msg);
    });

    // Music commands
    register_handler("play", music::handle_play);
    register_handler("pause", music::handle_pause);
    register_handler("resume", music::handle_resume);
    register_handler("stop", music::handle_stop);
    register_handler("leave", music::handle_exit);
    register_handler("list", music::handle_list);
    register_handler("clear", music::handle_remove);
    register_handler("remove-management", music::handle_remove_management);
    register_handler("repeat", music::handle_repeat);
    register_handler("repeatall", music::handle_repeatall);
    register_handler("delete", music::handle_delete);

    // Education commands
    register_handler("math_latex", education::handle_latex);
    register_handler("scholars", education::handle_scholars);

    // Role management commands
    register_handler("mention_role", role_mgmt::handle_mention_role);
}

} // namespace commands