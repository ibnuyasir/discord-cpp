#pragma once
#include <dpp/dpp.h>

namespace music {

/// Handle the /leave slash command
void handle_exit(dpp::cluster& bot, const dpp::slashcommand_t& event);

} // namespace music