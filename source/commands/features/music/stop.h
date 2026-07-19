#pragma once
#include <dpp/dpp.h>

namespace music {

/// Handle the /stop slash command
void handle_stop(dpp::cluster& bot, const dpp::slashcommand_t& event);

} // namespace music