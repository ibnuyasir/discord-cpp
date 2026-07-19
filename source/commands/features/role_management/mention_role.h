#pragma once
#include <dpp/dpp.h>

namespace role_mgmt {

/// Handle the /mention_role slash command
void handle_mention_role(dpp::cluster& bot, const dpp::slashcommand_t& event);

} // namespace role_mgmt