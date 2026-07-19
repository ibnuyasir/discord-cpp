#include "latex.h"
#include "../../../lib/http_client.h"
#include "../../../lib/handler.h"
#include <algorithm>
#include <iostream>

namespace education {

static std::string truncate(const std::string& str, size_t max_len) {
    if (str.empty()) return "N/A";
    if (str.size() <= max_len) return str;
    return str.substr(0, max_len - 3) + "...";
}

static std::string sanitize_filename(const std::string& str) {
    std::string result;
    for (char c : str) {
        if (std::isalnum(c)) {
            result += c;
        } else {
            result += '_';
        }
    }
    // Collapse multiple underscores
    std::string collapsed;
    bool last_was_underscore = false;
    for (char c : result) {
        if (c == '_') {
            if (!last_was_underscore) collapsed += c;
            last_was_underscore = true;
        } else {
            collapsed += c;
            last_was_underscore = false;
        }
    }
    if (collapsed.size() > 30) collapsed = collapsed.substr(0, 30);
    return collapsed;
}

/// Fetch LaTeX rendered as PNG from codecogs API
static std::optional<std::vector<uint8_t>> fetch_latex_png(const std::string& latex) {
    // Primary: codecogs
    std::string encoded = http::url_encode(latex);
    std::string url = "https://latex.codecogs.com/png.latex?\\dpi{200}\\bg_white%20" + encoded;

    auto data = http::download(url, {"Accept: image/png, */*"});
    if (data && data->size() > 100) {
        return data;
    }

    // Fallback: Google Charts
    url = "https://chart.googleapis.com/chart?cht=tx&chs=50&chl=" + encoded;
    data = http::download(url, {"Accept: image/png, */*"});
    if (data && data->size() > 100) {
        return data;
    }

    return std::nullopt;
}

void handle_latex(dpp::cluster& bot, const dpp::slashcommand_t& event) {
    std::string syntax = std::get<std::string>(event.get_parameter("syntax"));

    // Defer the reply (shows "thinking..." indicator) — single interaction response.
    // Previously this used event.reply() which sent a visible message, then
    // bot.message_create() sent a SECOND message causing the "double render" bug.
    // Now we defer once, then edit_response once = exactly 1 message to the user.
    event.thinking(false, [&bot, event, syntax](const dpp::confirmation_callback_t&) {
        auto png_data = fetch_latex_png(syntax);

        if (!png_data) {
            dpp::message msg(event.command.channel_id,
                "**[x] Failed to render LaTeX as image.** Please check your syntax.\n"
                "**Input:** ```latex\n" + truncate(syntax, 500) + "\n```");
            event.edit_response(msg);
            return;
        }

        std::string safe_name = sanitize_filename(syntax);
        std::string filename = "latex_" + safe_name + ".png";

        // Create embed
        dpp::embed embed;
        embed.set_title("LaTeX Render");
        embed.set_color(0x6C63FF);
        embed.add_field("Input", "```latex\n" + truncate(syntax, 1000) + "\n```", false);
        embed.add_field("Engine", "KaTeX", true);
        embed.add_field("Format", "PNG (white background)", true);
        embed.set_image("attachment://" + filename);
        embed.set_footer(dpp::embed_footer().set_text("KaTeX LaTeX Renderer"));
        embed.set_timestamp(time(nullptr));

        // Edit the deferred response with the rendered image — single message
        dpp::message msg(event.command.channel_id, "");
        msg.add_embed(embed);
        msg.add_file(filename, std::string(png_data->begin(), png_data->end()));

        event.edit_response(msg);
    });
}

} // namespace education