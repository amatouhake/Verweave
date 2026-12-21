#include "app/Config.h"

#include <string_view>

void check(bool condition, std::string_view what);

void testConfig() {
    using namespace noboundaries::app;

    auto empty = parseConfig("{}");
    check(empty.warnings.empty(), "empty object has no warnings");
    check(!empty.config.enabled, "enabled defaults off");
    check(empty.config.targetProtocol == 2259, "target defaults to Bedrock 26.70");
    check(!empty.config.logPackets, "packet logging defaults off");

    auto parsed = parseConfig("{\"enabled\":false,\"target_protocol\":2225,\"log_packets\":true}");
    check(parsed.warnings.empty(), "valid config has no warnings");
    check(!parsed.config.enabled, "enabled parses");
    check(parsed.config.targetProtocol == 2225, "target protocol parses");
    check(parsed.config.logPackets, "packet logging parses");

    auto invalid = parseConfig("not json");
    check(!invalid.warnings.empty(), "invalid JSON warns");
    check(invalid.config.targetProtocol == 2259, "invalid JSON keeps defaults");

    auto wrongTypes = parseConfig("{\"enabled\":1,\"target_protocol\":\"2259\",\"log_packets\":1}");
    check(wrongTypes.warnings.size() == 3, "wrong field types warn");
    check(defaultConfigText().find("2259") != std::string::npos, "default config names the target");
}
