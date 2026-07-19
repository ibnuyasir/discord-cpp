#pragma once
#include <dpp/dpp.h>

namespace music {

/// Handle the /remove-management slash command
void handle_remove_management(dpp::cluster& bot, const dpp::slashcommand_t& event);

} // namespace music