#include "app/Config.h"

#include <string_view>

void check(bool condition, std::string_view what);

void testConfig() {
    using namespace verweave::app;

    auto empty = parseConfig("{}");
    check(empty.warnings.empty(), "empty object has no warnings");
    check(empty.config.mode == Mode::Auto, "mode defaults to auto");
    check(!bridgesToTarget(empty.config), "auto mode does not use the fixed target");
    check(bridgeIsActive(empty.config), "auto mode is active");
    check(empty.config.targetProtocol == 2259, "target defaults to Bedrock 26.70");
    check(!empty.config.logPackets, "packet logging defaults off");
    check(!empty.config.shareWorldAs2670, "sharing a world as 26.70 defaults off");
    check(!parseConfig(defaultConfigText()).config.shareWorldAs2670, "a new config does not share a world as 26.70");

    auto parsed = parseConfig("{\"mode\":\"manual\",\"target_protocol\":2225,\"log_packets\":true}");
    check(parsed.warnings.empty(), "valid config has no warnings");
    check(parsed.config.mode == Mode::Manual, "manual mode parses");
    check(bridgesToTarget(parsed.config), "manual mode bridges");
    check(parsed.config.targetProtocol == 2225, "target protocol parses");
    check(parsed.config.logPackets, "packet logging parses");

    auto shared = parseConfig("{\"share_world_as_26_70\":true}");
    check(shared.warnings.empty() && shared.config.shareWorldAs2670, "sharing a world as 26.70 parses");
    auto badShare = parseConfig("{\"share_world_as_26_70\":\"yes\"}");
    check(badShare.warnings.size() == 1 && !badShare.config.shareWorldAs2670, "a wrong type leaves sharing off");

    auto automatic = parseConfig("{\"mode\":\"auto\"}");
    check(automatic.warnings.empty(), "auto mode has no warnings");
    check(automatic.config.mode == Mode::Auto, "auto mode parses");
    check(!bridgesToTarget(automatic.config), "auto mode does not bridge to the fixed target");

    auto badMode = parseConfig("{\"mode\":\"on\"}");
    check(badMode.warnings.size() == 1, "unknown mode warns");
    check(badMode.config.mode == Mode::Auto, "unknown mode keeps the default");

    auto legacyOn = parseConfig("{\"enabled\":true}");
    check(legacyOn.config.mode == Mode::Manual, "legacy enabled true means manual");
    check(legacyOn.warnings.size() == 1, "legacy enabled warns");
    auto legacyOff = parseConfig("{\"enabled\":false}");
    check(legacyOff.config.mode == Mode::Off, "legacy enabled false means off");

    auto both = parseConfig("{\"mode\":\"off\",\"enabled\":true}");
    check(both.config.mode == Mode::Off, "mode wins over enabled");
    check(both.warnings.size() == 1, "mode with enabled warns");

    auto invalid = parseConfig("not json");
    check(!invalid.warnings.empty(), "invalid JSON warns");
    check(invalid.config.targetProtocol == 2259, "invalid JSON keeps defaults");

    auto wrongTypes = parseConfig("{\"mode\":1,\"target_protocol\":\"2259\",\"log_packets\":1}");
    check(wrongTypes.warnings.size() == 3, "wrong field types warn");
    check(defaultConfigText().find("2259") != std::string::npos, "default config names the target");
    check(defaultConfigText().find("\"mode\": \"auto\"") != std::string::npos, "default config is auto");
    check(!bridgeIsActive(parseConfig("{\"mode\":\"off\"}").config), "off mode is not active");
    check(parseConfig(defaultConfigText()).warnings.empty(), "default config parses cleanly");
}
