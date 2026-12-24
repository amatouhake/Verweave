#include "app/Config.h"

#include <nlohmann/json.hpp>

namespace verweave::app {

std::string_view modeName(Mode mode) {
    switch (mode) {
    case Mode::Off: return "off";
    case Mode::Manual: return "manual";
    case Mode::Auto: return "auto";
    }
    return "off";
}

std::optional<Mode> parseMode(std::string_view text) {
    if (text == "off") return Mode::Off;
    if (text == "manual") return Mode::Manual;
    if (text == "auto") return Mode::Auto;
    return std::nullopt;
}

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

    auto const modeIt = json.find("mode");
    if (modeIt != json.end()) {
        std::optional<Mode> mode;
        if (modeIt->is_string()) mode = parseMode(modeIt->get<std::string>());
        if (mode) result.config.mode = *mode;
        else result.warnings.push_back("mode must be \"off\", \"manual\" or \"auto\"; the default was used");
    }
    // `enabled` is the older form of `mode`. It still works when `mode` is absent.
    if (auto it = json.find("enabled"); it != json.end()) {
        if (modeIt != json.end()) {
            result.warnings.push_back("enabled is ignored because mode is set; remove enabled");
        } else if (it->is_boolean()) {
            result.config.mode = it->get<bool>() ? Mode::Manual : Mode::Off;
            result.warnings.push_back(
                std::string("enabled is replaced by mode; treating it as \"mode\": \"")
                + std::string(modeName(result.config.mode)) + "\""
            );
        } else {
            result.warnings.push_back("enabled must be a boolean; the default was used");
        }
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
    if (auto it = json.find("share_world_as_26_70"); it != json.end()) {
        if (it->is_boolean()) result.config.shareWorldAs2670 = it->get<bool>();
        else result.warnings.push_back("share_world_as_26_70 must be a boolean; the default was used");
    }
    return result;
}

std::string defaultConfigText() {
    return "{\n"
           "  \"mode\": \"auto\",\n"
           "  \"target_protocol\": 2259,\n"
           "  \"log_packets\": false\n"
           "}\n";
}

} // namespace verweave::app
