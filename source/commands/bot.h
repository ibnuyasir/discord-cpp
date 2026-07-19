#pragma once
#include <dpp/dpp.h>
#include <string>
#include <functional>
#include <unordered_map>

namespace commands {

/// Type alias for command handler functions
using CommandHandler = std::function<void(dpp::cluster&, const dpp::slashcommand_t&)>;

/// Initialize all command handlers
void init();

/// Get the handler for a command name, or nullptr if not found
const CommandHandler* get_handler(const std::string& name);

/// Register a command handler
void register_handler(const std::string& name, CommandHandler handler);

} // namespace commands