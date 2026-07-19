#include "xml_parser.h"
#include <regex>

namespace xml {

std::optional<std::string> extract_value(const std::string& xml, const std::string& tag) {
    std::string open_pattern = "<" + tag + "[^>]*>";
    std::string close_tag = "</" + tag + ">";

    std::regex re(open_pattern + "([\\s\\S]*?)" + close_tag);
    std::smatch match;
    if (std::regex_search(xml, match, re)) {
        return match[1].str();
    }
    return std::nullopt;
}

std::vector<std::string> extract_all(const std::string& xml, const std::string& tag) {
    std::vector<std::string> results;
    std::string open_pattern = "<" + tag + "[^>]*>";
    std::string close_tag = "</" + tag + ">";

    std::regex re(open_pattern + "([\\s\\S]*?)" + close_tag);
    auto begin = std::sregex_iterator(xml.begin(), xml.end(), re);
    auto end = std::sregex_iterator();

    for (auto it = begin; it != end; ++it) {
        results.push_back((*it)[1].str());
    }
    return results;
}

std::vector<std::string> extract_blocks(const std::string& xml, const std::string& tag) {
    std::vector<std::string> results;
    std::string pattern = "<" + tag + ">([\\s\\S]*?)</" + tag + ">";

    std::regex re(pattern);
    auto begin = std::sregex_iterator(xml.begin(), xml.end(), re);
    auto end = std::sregex_iterator();

    for (auto it = begin; it != end; ++it) {
        results.push_back((*it)[1].str());
    }
    return results;
}

std::optional<std::string> extract_attribute(const std::string& tag_str, const std::string& attr_name) {
    std::string pattern = attr_name + "=\"([^\"]+)\"";
    std::regex re(pattern);
    std::smatch match;
    if (std::regex_search(tag_str, match, re)) {
        return match[1].str();
    }
    return std::nullopt;
}

} // namespace xml