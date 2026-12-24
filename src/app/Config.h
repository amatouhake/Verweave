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
    Auto,   // each server is asked for its protocol when the player joins it by address
};

struct Config {
    Mode mode = Mode::Auto;
    std::int32_t targetProtocol = 2259; // Bedrock 26.70; used in manual mode
    bool logPackets = false;
    // Publish the player's own world as 26.70 and translate for the friends who join it.
    bool shareWorldAs2670 = false;
};

struct ConfigParseResult {
    Config config;
    std::vector<std::string> warnings;
};

// True when the packet bridge translates to the fixed target protocol.
inline bool bridgesToTarget(Config const& config) { return config.mode == Mode::Manual; }

// True when the packet bridge looks at new connections at all.
inline bool bridgeIsActive(Config const& config) { return config.mode != Mode::Off; }

std::string_view modeName(Mode mode);
std::optional<Mode> parseMode(std::string_view text);

ConfigParseResult parseConfig(std::string_view text);
std::string defaultConfigText();

} // namespace verweave::app
