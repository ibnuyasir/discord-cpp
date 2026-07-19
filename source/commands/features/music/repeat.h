#pragma once
#include <dpp/dpp.h>

namespace music {

/// Handle the /repeat slash command
void handle_repeat(dpp::cluster& bot, const dpp::slashcommand_t& event);

} // namespace music