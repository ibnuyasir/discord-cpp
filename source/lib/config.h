#pragma once
#include <string>
#include <unordered_map>

namespace config {

/// Load configuration from api.conf file
void load(const std::string& path = "api.conf");

/// Get a configuration value by key
std::string get(const std::string& key, const std::string& default_value = "");

}