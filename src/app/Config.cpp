#include "app/Config.h"

#include <nlohmann/json.hpp>

namespace noboundaries::app {

ConfigParseResult parseConfig(std::string_view text) {
    ConfigParseResult result;
    nlohmann::json json;
    try {
        json = nlohmann::json::parse(text);
    } catch (nlohmann::json::exception const& error) {
        result.warnings.push_back(std::string("config is not valid JSON: ") + error.what());
        return result;
    }
    if (!json.is_object()) {
        result.warnings.push_back("config root must be an object; defaults were used");
        return result;
    }
    if (auto it = json.find("enabled"); it != json.end()) {
        if (it->is_boolean()) result.config.enabled = it->get<bool>();
        else result.warnings.push_back("enabled must be a boolean; the default was used");
    }
    if (auto it = json.find("target_protocol"); it != json.end()) {
        if (it->is_number_integer()) {
            auto const value = it->get<long long>();
            if (value > 0 && value < 100000) result.config.targetProtocol = static_cast<std::int32_t>(value);
            else result.warnings.push_back("target_protocol is outside the supported integer range; the default was used");
        } else {
            result.warnings.push_back("target_protocol must be an integer; the default was used");
        }
    }
    if (auto it = json.find("log_packets"); it != json.end()) {
        if (it->is_boolean()) result.config.logPackets = it->get<bool>();
        else result.warnings.push_back("log_packets must be a boolean; the default was used");
    }
    return result;
}

std::string defaultConfigText() {
    return "{\n"
           "  \"enabled\": false,\n"
           "  \"target_protocol\": 2259,\n"
           "  \"log_packets\": false\n"
           "}\n";
}

} // namespace noboundaries::app
