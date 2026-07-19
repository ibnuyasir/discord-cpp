#pragma once
#include <dpp/dpp.h>

namespace education {

/// Handle the /math_latex slash command
void handle_latex(dpp::cluster& bot, const dpp::slashcommand_t& event);

} // namespace education