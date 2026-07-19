#include "config.h"
#include <fstream>
#include <iostream>
#include <cstdlib>

namespace config {

static std::unordered_map<std::string, std::string> config_vars;

void load(const std::string& path) {
    std::ifstream file(path);
    if (!file.is_open()) {
        std::cerr << "[config] Warning: Could not open " << path << std::endl;
        return;
    }

    std::string line;
    while (std::getline(file, line)) {
        // Skip empty lines and comments
        if (line.empty() || line[0] == '#') continue;

        auto eq_pos = line.find('=');
        if (eq_pos == std::string::npos) continue;

        std::string key = line.substr(0, eq_pos);
        std::string value = line.substr(eq_pos + 1);

        // Trim whitespace
        while (!key.empty() && (key.back() == ' ' || key.back() == '\t')) key.pop_back();
        while (!value.empty() && (value.front() == ' ' || value.front() == '\t')) value.erase(value.begin());

        // Remove surrounding quotes if present
        if (value.size() >= 2 && ((value.front() == '"' && value.back() == '"') ||
                                   (value.front() == '\'' && value.back() == '\''))) {
            value = value.substr(1, value.size() - 2);
        }

        config_vars[key] = value;
    }
}

std::string get(const std::string& key, const std::string& default_value) {
    // Check loaded config first
    auto it = config_vars.find(key);
    if (it != config_vars.end()) {
        return it->second;
    }

    // Fall back to system environment
    const char* val = std::getenv(key.c_str());
    if (val) return std::string(val);

    return default_value;
}

} // namespace config