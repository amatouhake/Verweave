#include "noboundaries/Translator.h"

#include <bedrock/protocol/stream.hpp>

#include <algorithm>
#include <string>
#include <string_view>

void check(bool condition, std::string_view what);

void testTranslator() {
    using namespace noboundaries::engine;

    auto const supported = supportedProtocolVersions();
    check(std::ranges::find(supported, 2225) != supported.end(), "Bedrock 26.60 is supported");
    check(std::ranges::find(supported, 2259) != supported.end(), "Bedrock 26.70 is supported");
    check(routeProtocolVersion(2225) && *routeProtocolVersion(2225) == 2225, "26.60 routes exactly");
    check(routeProtocolVersion(2226) && *routeProtocolVersion(2226) == 2225, "one-past hotfix routes to 26.60");
    check(!routeProtocolVersion(1), "ancient protocol is rejected");

    Translator translator(2225, 2259);
    check(translator.fromProtocol() == 2225, "translator source protocol");
    check(translator.toProtocol() == 2259, "translator target protocol");

    std::string payload("\x00\x00\x08\xb1", 4);
    auto translated = translator.translate(193, payload);
    check(translated.status == TranslationResult::Status::Translated, "request network settings passes through the engine");
    check(translated.payload == payload, "unchanged packet payload is preserved");
    check(packetName(193).has_value(), "packet names resolve");

    std::string settings2225;
    bedrock::protocol::BinaryWriter settingsWriter{settings2225};
    settingsWriter.write<std::uint16_t>(512);
    settingsWriter.write<std::uint16_t>(0);
    settingsWriter.write<bool>(false);
    settingsWriter.write<std::uint8_t>(0);
    settingsWriter.write<float>(1.0f);
    check(settings2225.size() == 10, "26.60 network settings test payload size");
    check(translator.action(143) == Action::Translate, "network settings translates forward");
    auto settingsForward = translator.translate(143, settings2225);
    check(settingsForward.status == TranslationResult::Status::Translated, "network settings forward translation succeeds");
    check(settingsForward.payload.size() == 11 && settingsForward.payload.back() == '\0',
          "network settings gains the default recovery profile");

    Translator backward(2259, 2225);
    std::string settings2259 = settingsForward.payload;
    settings2259.back() = '\x01';
    check(backward.action(143) == Action::Translate, "network settings translates backward");
    auto settingsBackward = backward.translate(143, settings2259);
    check(settingsBackward.status == TranslationResult::Status::Translated, "network settings backward translation succeeds");
    check(settingsBackward.payload == settings2225, "network settings backward translation drops the new field");
}
