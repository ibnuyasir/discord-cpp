#pragma once
#include <dpp/dpp.h>

namespace music {

/// Handle the /clear slash command
void handle_remove(dpp::cluster& bot, const dpp::slashcommand_t& event);

} // namespace music