#pragma once
#include <string>
#include <vector>
#include <optional>

namespace xml {

std::optional<std::string> extract_value(const std::string& xml, const std::string& tag);
std::vector<std::string> extract_all(const std::string& xml, const std::string& tag);
std::vector<std::string> extract_blocks(const std::string& xml, const std::string& tag);
std::optional<std::string> extract_attribute(const std::string& tag_str, const std::string& attr_name);

}