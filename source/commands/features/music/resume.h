#pragma once
#include <dpp/dpp.h>

namespace music {

/// Handle the /resume slash command
void handle_resume(dpp::cluster& bot, const dpp::slashcommand_t& event);

} // namespace music