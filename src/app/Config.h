#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace verweave::app {

enum class Mode {
    Off,    // every packet passes through unchanged
    Manual, // every remote connection is bridged to targetProtocol
    Auto,   // the server's protocol is detected before connecting (not implemented yet: behaves like Off)
};

struct Config {
    Mode mode = Mode::Off;
    std::int32_t targetProtocol = 2259; // Bedrock 26.70; used in manual mode
    bool logPackets = false;
};

struct ConfigParseResult {
    Config config;
    std::vector<std::string> warnings;
};

// True when the packet bridge translates to the fixed target protocol.
inline bool bridgesToTarget(Config const& config) { return config.mode == Mode::Manual; }

std::string_view modeName(Mode mode);
std::optional<Mode> parseMode(std::string_view text);

ConfigParseResult parseConfig(std::string_view text);
std::string defaultConfigText();

} // namespace verweave::app
