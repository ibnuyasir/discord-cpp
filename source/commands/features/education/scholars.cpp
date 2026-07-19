#include "scholars.h"
#include "../../../lib/http_client.h"
#include "../../../lib/xml_parser.h"
#include "../../../lib/handler.h"
#include <nlohmann/json.hpp>
#include <iostream>
#include <sstream>
#include <algorithm>
#include <regex>
#include <set>
#include <thread>
#include <chrono>

namespace education {

using json = nlohmann::json;

static const int RESULTS_PER_PAGE = 5;

// Session storage for scholars pagination
static std::unordered_map<uint64_t, ScholarsSession> scholars_sessions;
static std::mutex scholars_mutex;

static std::string truncate(const std::string& str, size_t max_len) {
    if (str.empty()) return "N/A";
    if (str.size() <= max_len) return str;
    return str.substr(0, max_len - 3) + "...";
}

static std::string get_scihub_url(const std::string& doi) {
    if (doi.empty()) return "";
    return "https://sci-hub.red/" + doi;
}

/// Search Archive.org
static std::vector<ScholarPaper> search_archive_org(const std::string& query) {
    std::vector<ScholarPaper> results;
    std::string encoded = http::url_encode(query) + "+format:(PDF)";
    std::string url = "https://archive.org/advancedsearch.php?q=" + encoded +
                      "&fl[]=identifier&fl[]=title&fl[]=creator&output=json&rows=30&page=1";

    auto resp = http::get(url);
    if (!resp.ok()) return results;

    try {
        auto j = json::parse(resp.body);
        if (!j.contains("response") || !j["response"].contains("docs")) return results;

        for (const auto& doc : j["response"]["docs"]) {
            ScholarPaper p;
            p.source = "Archive.org";
            p.identifier = doc.value("identifier", "");
            p.title = doc.value("title", "Untitled");
            if (doc.contains("creator")) {
                if (doc["creator"].is_array()) {
                    std::ostringstream oss;
                    for (size_t i = 0; i < doc["creator"].size(); ++i) {
                        if (i > 0) oss << ", ";
                        oss << doc["creator"][i].get<std::string>();
                    }
                    p.creator = oss.str();
                } else {
                    p.creator = doc["creator"].get<std::string>();
                }
            } else {
                p.creator = "Unknown";
            }
            p.url = "https://archive.org/details/" + p.identifier;
            results.push_back(p);
        }
    } catch (...) {}

    return results;
}

/// Search arXiv
static std::vector<ScholarPaper> search_arxiv(const std::string& query) {
    std::vector<ScholarPaper> results;
    std::string encoded = http::url_encode(query);
    std::string url = "https://export.arxiv.org/api/query?search_query=all:" + encoded + "&start=0&max_results=30";

    // Rate limiting
    static auto last_request = std::chrono::steady_clock::now() - std::chrono::seconds(5);
    auto now = std::chrono::steady_clock::now();
    auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - last_request).count();
    if (elapsed < 3500) {
        std::this_thread::sleep_for(std::chrono::milliseconds(3500 - elapsed));
    }
    last_request = std::chrono::steady_clock::now();

    auto resp = http::get(url, {
        "User-Agent: QuickResearchBot/1.0 (Discord Bot)",
        "Accept: application/atom+xml"
    });
    if (!resp.ok()) return results;

    // Parse XML entries
    auto entries = xml::extract_blocks(resp.body, "entry");
    for (const auto& entry : entries) {
        ScholarPaper p;
        p.source = "arXiv";

        auto id = xml::extract_value(entry, "id");
        p.identifier = id.value_or("");
        // Extract just the arxiv ID
        auto slash_pos = p.identifier.rfind("/abs/");
        if (slash_pos != std::string::npos) {
            p.identifier = p.identifier.substr(slash_pos + 5);
        }

        auto title = xml::extract_value(entry, "title");
        p.title = title.value_or("Untitled");
        // Clean whitespace
        p.title = std::regex_replace(p.title, std::regex("\\s+"), " ");

        // Extract authors
        auto names = xml::extract_all(entry, "name");
        std::ostringstream oss;
        for (size_t i = 0; i < names.size(); ++i) {
            if (i > 0) oss << ", ";
            oss << names[i];
        }
        p.creator = oss.str().empty() ? "Unknown" : oss.str();

        p.url = id.value_or("");

        // PDF link
        std::regex pdf_re(R"re(<link[^>]*title="pdf"[^>]*href="([^"]+)")re");
        std::smatch pdf_match;
        if (std::regex_search(entry, pdf_match, pdf_re)) {
            p.pdf_url = pdf_match[1].str();
        } else {
            p.pdf_url = std::regex_replace(p.url, std::regex("abs"), "pdf") + ".pdf";
        }

        // DOI
        std::regex doi_re(R"(<arxiv:doi[^>]*>(.*?)</arxiv:doi>)");
        std::smatch doi_match;
        if (std::regex_search(entry, doi_match, doi_re)) {
            p.doi = doi_match[1].str();
        }

        results.push_back(p);
    }

    return results;
}

/// Search CORE
static std::vector<ScholarPaper> search_core(const std::string& query) {
    std::vector<ScholarPaper> results;
    std::string encoded = http::url_encode(query);
    std::string url = "https://api.core.ac.uk/v3/search/works?q=" + encoded + "&limit=30";

    auto resp = http::get(url, {"Accept: application/json"});
    if (!resp.ok()) return results;

    try {
        auto j = json::parse(resp.body);
        if (!j.contains("results") || !j["results"].is_array()) return results;

        for (const auto& doc : j["results"]) {
            ScholarPaper p;
            p.source = "CORE";
            p.identifier = doc.contains("id") ? std::to_string(doc["id"].get<int>()) : "";
            p.title = doc.value("title", "Untitled");

            if (doc.contains("authors") && doc["authors"].is_array()) {
                std::ostringstream oss;
                for (size_t i = 0; i < doc["authors"].size(); ++i) {
                    if (i > 0) oss << ", ";
                    oss << doc["authors"][i].value("name", "");
                }
                p.creator = oss.str();
            } else {
                p.creator = "Unknown";
            }

            p.url = doc.value("downloadUrl", "");
            if (p.url.empty() && doc.contains("sourceFulltextUrls") && doc["sourceFulltextUrls"].is_array() && !doc["sourceFulltextUrls"].empty()) {
                p.url = doc["sourceFulltextUrls"][0].get<std::string>();
            }
            if (p.url.empty()) {
                p.url = "https://core.ac.uk/works/" + p.identifier;
            }

            p.pdf_url = doc.value("downloadUrl", "");
            p.doi = doc.value("doi", "");

            results.push_back(p);
        }
    } catch (...) {}

    return results;
}

/// Search by DOI
static std::optional<ScholarPaper> search_by_doi(const std::string& doi) {
    std::string url = "https://api.crossref.org/works/" + http::url_encode(doi);
    auto resp = http::get(url);
    if (!resp.ok()) return std::nullopt;

    try {
        auto j = json::parse(resp.body);
        auto& work = j["message"];

        ScholarPaper p;
        p.source = "DOI Lookup";
        p.identifier = doi;
        p.title = (work.contains("title") && work["title"].is_array() && !work["title"].empty())
                  ? work["title"][0].get<std::string>() : "Untitled";

        if (work.contains("author") && work["author"].is_array()) {
            std::ostringstream oss;
            for (size_t i = 0; i < work["author"].size(); ++i) {
                if (i > 0) oss << ", ";
                oss << work["author"][i].value("given", "") << " " << work["author"][i].value("family", "");
            }
            p.creator = oss.str();
        } else {
            p.creator = "Unknown";
        }

        p.url = work.value("URL", "https://doi.org/" + doi);
        p.doi = doi;
        p.scihub_url = get_scihub_url(doi);

        return p;
    } catch (...) {
        return std::nullopt;
    }
}

/// Combined search
static std::vector<ScholarPaper> search_all(const std::string& query, const std::string& source) {
    std::vector<ScholarPaper> combined;

    if (source == "all" || source == "archive") {
        auto r = search_archive_org(query);
        combined.insert(combined.end(), r.begin(), r.end());
    }
    if (source == "all" || source == "arxiv") {
        auto r = search_arxiv(query);
        combined.insert(combined.end(), r.begin(), r.end());
    }
    if (source == "all" || source == "core") {
        auto r = search_core(query);
        combined.insert(combined.end(), r.begin(), r.end());
    }

    // Remove duplicates by title similarity
    std::set<std::string> seen;
    std::vector<ScholarPaper> unique;
    for (const auto& p : combined) {
        std::string key = p.title.substr(0, std::min(p.title.size(), size_t(50)));
        std::transform(key.begin(), key.end(), key.begin(), ::tolower);
        if (seen.find(key) == seen.end()) {
            seen.insert(key);
            unique.push_back(p);
        }
    }

    if (unique.size() > 100) unique.resize(100);
    return unique;
}

static std::string get_source_label(const std::string& source) {
    if (source == "all") return "All Sources (Archive.org, arXiv, CORE)";
    if (source == "archive") return "Archive.org";
    if (source == "arxiv") return "arXiv";
    if (source == "core") return "CORE";
    return "All Sources";
}

/// Build an embed for a specific page of results
static dpp::message build_page_message(const ScholarsSession& session, dpp::snowflake channel_id) {
    int total_pages = (static_cast<int>(session.results.size()) + RESULTS_PER_PAGE - 1) / RESULTS_PER_PAGE;
    int page = session.current_page;
    int start_idx = page * RESULTS_PER_PAGE;
    int end_idx = std::min(start_idx + RESULTS_PER_PAGE, static_cast<int>(session.results.size()));

    dpp::embed embed;
    embed.set_title("Scholar Search: \"" + truncate(session.query, 40) + "\"");
    embed.set_color(0x3498db);
    embed.set_timestamp(time(nullptr));

    std::string source_text = (session.source == "all") ? "All Sources" :
                              (session.source.empty() ? "All Sources" : session.source);

    std::ostringstream desc;
    for (int i = start_idx; i < end_idx; ++i) {
        int display_num = i - start_idx + 1;
        desc << "**" << display_num << ".** " << truncate(session.results[i].title, 70)
             << "\n   _by " << truncate(session.results[i].creator, 35) << "_\n\n";
    }
    embed.set_description(desc.str());
    embed.set_footer(dpp::embed_footer().set_text(
        "Page " + std::to_string(page + 1) + "/" + std::to_string(total_pages) + " • " +
        std::to_string(session.results.size()) + " results • Source: " + source_text
    ));

    // Selection buttons for current page items
    dpp::component row1;
    row1.set_type(dpp::cot_action_row);
    for (int i = 0; i < (end_idx - start_idx); ++i) {
        row1.add_component(
            dpp::component()
                .set_type(dpp::cot_button)
                .set_label(std::to_string(i + 1))
                .set_style(dpp::cos_primary)
                .set_id("scholars_select_" + std::to_string(start_idx + i))
        );
    }

    // Navigation buttons
    dpp::component row2;
    row2.set_type(dpp::cot_action_row);
    row2.add_component(
        dpp::component()
            .set_type(dpp::cot_button)
            .set_label("< Previous")
            .set_style(dpp::cos_secondary)
            .set_id("scholars_prev")
            .set_disabled(page <= 0)
    );
    row2.add_component(
        dpp::component()
            .set_type(dpp::cot_button)
            .set_label("Next >")
            .set_style(dpp::cos_secondary)
            .set_id("scholars_next")
            .set_disabled(page >= total_pages - 1)
    );

    dpp::message msg(channel_id, "");
    msg.add_embed(embed);
    msg.add_component(row1);
    msg.add_component(row2);

    return msg;
}

void handle_scholars(dpp::cluster& bot, const dpp::slashcommand_t& event) {
    // Check for DOI parameter
    std::string doi;
    auto doi_param = event.get_parameter("doi");
    if (std::holds_alternative<std::string>(doi_param)) {
        doi = std::get<std::string>(doi_param);
    }

    if (!doi.empty()) {
        event.thinking(false, [&bot, event, doi](const dpp::confirmation_callback_t&) {
            auto result = search_by_doi(doi);
            if (!result) {
                event.edit_response("Could not find a paper with that DOI. Please verify the DOI is correct.");
                return;
            }

            dpp::embed embed;
            embed.set_title(truncate(result->title, 200));
            embed.set_color(0x2ecc71);
            embed.add_field("Author", truncate(result->creator, 100), true);
            embed.add_field("DOI", result->doi, true);
            embed.add_field("Source Link", result->url, false);

            if (!result->scihub_url.empty()) {
                embed.add_field("🔓 Sci-Hub", "[Open in Sci-Hub](" + result->scihub_url + ")", false);
            }

            embed.set_footer(dpp::embed_footer().set_text("DOI Lookup • Sci-Hub mirror available"));
            embed.set_timestamp(time(nullptr));

            dpp::message msg(event.command.channel_id, "");
            msg.add_embed(embed);
            event.edit_response(msg);
        });
        return;
    }

    std::string query = std::get<std::string>(event.get_parameter("query"));
    std::string source = "all";
    auto source_param = event.get_parameter("source");
    if (std::holds_alternative<std::string>(source_param)) {
        source = std::get<std::string>(source_param);
    }

    std::string source_label = get_source_label(source);
    dpp::snowflake guild_id = event.command.guild_id;

    event.thinking(false, [&bot, event, query, source, source_label, guild_id](const dpp::confirmation_callback_t&) {
        auto results = search_all(query, source);

        if (results.empty()) {
            event.edit_response("No documents found for your query. Try different keywords or a different source.");
            return;
        }

        // Store session for pagination
        ScholarsSession session;
        session.results = results;
        session.query = query;
        session.source = source;
        session.current_page = 0;
        session.channel_id = event.command.channel_id;

        {
            std::lock_guard<std::mutex> lock(scholars_mutex);
            scholars_sessions[static_cast<uint64_t>(guild_id)] = session;
        }

        // Build first page
        dpp::message msg = build_page_message(session, event.command.channel_id);
        event.edit_response(msg);
    });
}

void handle_scholars_button(dpp::cluster& bot, const dpp::button_click_t& event, const std::string& custom_id) {
    dpp::snowflake guild_id = event.command.guild_id;

    std::lock_guard<std::mutex> lock(scholars_mutex);
    auto it = scholars_sessions.find(static_cast<uint64_t>(guild_id));
    if (it == scholars_sessions.end()) {
        event.reply(dpp::message("No active search session. Use `/scholars` to start a new search.").set_flags(dpp::m_ephemeral));
        return;
    }

    auto& session = it->second;

    if (custom_id == "scholars_prev") {
        if (session.current_page > 0) {
            session.current_page--;
        }
        dpp::message msg = build_page_message(session, session.channel_id);
        event.reply(dpp::ir_update_message, msg);
        return;
    }

    if (custom_id == "scholars_next") {
        int total_pages = (static_cast<int>(session.results.size()) + RESULTS_PER_PAGE - 1) / RESULTS_PER_PAGE;
        if (session.current_page < total_pages - 1) {
            session.current_page++;
        }
        dpp::message msg = build_page_message(session, session.channel_id);
        event.reply(dpp::ir_update_message, msg);
        return;
    }

    // Selection: scholars_select_<absolute_index>
    if (custom_id.rfind("scholars_select_", 0) == 0) {
        std::string idx_str = custom_id.substr(16); // "scholars_select_".length() == 16
        int idx = 0;
        try { idx = std::stoi(idx_str); } catch (...) {}

        if (idx < 0 || idx >= static_cast<int>(session.results.size())) {
            event.reply(dpp::message("Invalid selection.").set_flags(dpp::m_ephemeral));
            return;
        }

        const auto& paper = session.results[idx];

        // Build detailed embed for the selected paper
        dpp::embed embed;
        embed.set_title(truncate(paper.title, 200));
        embed.set_color(0x2ecc71);
        embed.add_field("Author(s)", truncate(paper.creator, 200), false);
        embed.add_field("Source", paper.source, true);

        if (!paper.url.empty()) {
            embed.add_field("🔗 Link", "[Open](" + paper.url + ")", true);
        }
        if (!paper.pdf_url.empty()) {
            embed.add_field("📄 PDF", "[Download PDF](" + paper.pdf_url + ")", true);
        }
        if (!paper.doi.empty()) {
            embed.add_field("DOI", paper.doi, false);
            std::string scihub = get_scihub_url(paper.doi);
            if (!scihub.empty()) {
                embed.add_field("🔓 Sci-Hub", "[Open in Sci-Hub](" + scihub + ")", false);
            }
        }

        embed.set_footer(dpp::embed_footer().set_text("Scholar Search • " + paper.source));
        embed.set_timestamp(time(nullptr));

        dpp::message msg(session.channel_id, "");
        msg.add_embed(embed);
        msg.set_flags(dpp::m_ephemeral);
        event.reply(msg);
        return;
    }
}

} // namespace education