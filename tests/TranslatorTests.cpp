#include "verweave/Translator.h"

#include <bedrock/protocol/stream.hpp>
#include <bedrock/protocol/text.h>

#include <algorithm>
#include <string>
#include <string_view>
#include <variant>

void check(bool condition, std::string_view what);

void testTranslator() {
    using namespace verweave::engine;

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

    namespace bp = bedrock::protocol;
    bp::ChatPacket chat;
    chat.signed_chat.key_id        = "key";
    chat.signed_chat.sender_id     = "1234567890123456";
    chat.signed_chat.scan_text     = "hello rude";
    chat.signed_chat.redacted_text = "hello ****";
    chat.signed_chat.author_name   = "Alex";
    chat.signed_chat.signature     = "signature";
    auto const readText = [](std::string_view payload) {
        bp::BinaryReader in{payload};
        return bp::Serializer<bp::TextPacket_<2225>, 2225>::deserialize(in);
    };
    for (auto const older : {2168, 2193, 2225}) {
        Translator toOlder(2259, older);
        check(toOlder.action(361) == Action::Translate, "signed chat reaches older clients");
        auto const shown = toOlder.translate(361, *bp::encode_<2259>(chat));
        check(shown.status == TranslationResult::Status::Translated, "signed chat translation succeeds");
        check(shown.packetId == std::optional{9}, "signed chat is sent on as a Text packet");
        auto const text = readText(shown.payload);
        check(text.has_value(), "signed chat becomes a readable text packet");
        if (!text) continue;
        auto const* body = std::get_if<bp::TextPacket_<2225>::AuthorAndMessage>(&text->body);
        check(body && body->type == bp::TextPacketType::Chat, "signed chat becomes a chat message");
        check(body && body->author == "Alex" && body->message == "hello ****", "chat shows the author and the redacted text");
        check(text->xuid == "1234567890123456", "chat keeps the sender's XUID");
        check(shown.payload.find("rude") == std::string::npos, "the text before redaction is not passed on");
    }

    auto formatted = chat;
    formatted.signed_chat.sender_id = "not-a-number";
    formatted.formatting = bp::ChatPacket::ChatFormatting{.name_prefix = "[A] ", .message_postfix = "!"};
    auto const formattedText = readText(backward.translate(361, *bp::encode_<2259>(formatted)).payload);
    check(formattedText.has_value(), "formatted chat becomes a readable text packet");
    if (formattedText) {
        auto const* body = std::get_if<bp::TextPacket_<2225>::AuthorAndMessage>(&formattedText->body);
        check(body && body->author == "[A] Alex" && body->message == "hello ****!", "chat keeps the server's formatting");
        check(formattedText->xuid.empty(), "a sender id that is not a XUID is not used as one");
    }

    auto withheld = chat;
    withheld.signed_chat.redacted_text.clear();
    check(backward.translate(361, *bp::encode_<2259>(withheld)).status == TranslationResult::Status::Cancelled,
          "chat without redacted text is not shown");
    check(backward.translate(361, "\x05").status == TranslationResult::Status::Error, "a broken chat packet is an error");
}
