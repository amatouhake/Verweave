#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace noboundaries::app {

struct Config {
    bool enabled = false;
    std::int32_t targetProtocol = 2259; // Bedrock 26.70
    bool logPackets = false;
};

struct ConfigParseResult {
    Config config;
    std::vector<std::string> warnings;
};

ConfigParseResult parseConfig(std::string_view text);
std::string defaultConfigText();

} // namespace noboundaries::app
