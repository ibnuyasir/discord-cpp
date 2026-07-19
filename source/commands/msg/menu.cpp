#include "menu.h"

namespace msg {

static const std::string menu_str =
    "# Available Commands:\n\n"
    "**SCIENCE AND EDUCATION: **\n"
    "> - `/math_latex [syntax]` - Convert your syntax latex to math formula\n"
    "> - `/scholars [query]` - download and view all research results around worldwide\n"
    "**MUSIC UTILITIES: **\n"
    "> - `/play [query]` - streaming your favorites music\n"
    "> - `/repeat [num_of_tracks]` - repeat single tracks\n"
    "> - `/repeatall` - repeat all tracks\n"
    "> - `/list` - show the current tracks\n"
    "> - `/delete [num_of_tracks]` - delete selected tracks\n"
    "> - `/clear` - clear all tracks\n"
    "> - `/remove-management` - manage queue removal with interactive interface\n"
    "**ROLE MANAGEMENT: **\n"
    "> - `/mention_role [role] [message]` - mention a role with optional scheduled time\n"
    "**OTHER: **\n"
    "> - `/developers` - show bot developer info\n"
    "> - `/needhelp` - get help";

const std::string& menu_text() {
    return menu_str;
}

} // namespace msg