#pragma once
#include <dpp/dpp.h>

namespace music {

/// Handle the /repeatall slash command
void handle_repeatall(dpp::cluster& bot, const dpp::slashcommand_t& event);

} // namespace music