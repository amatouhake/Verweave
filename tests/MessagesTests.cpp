#include "network/Messages.h"

#include "app/Config.h"
#include "network/PacketFrame.h"
#include "network/VersionBridge.h"

#include <bedrock/protocol/network.h>
#include <bedrock/protocol/stream.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

void check(bool condition, std::string_view what);

namespace {

// Tokens with the bodies {"GameVersion":"1.26.60","LanguageCode":"ja_JP",...}, {"LanguageCode" : "en_US"}
// and {"GameVersion":"1.26.60"}.
constexpr std::string_view japaneseToken = "eyJhbGciOiJFUzM4NCJ9.eyJHYW1lVmVyc2lvbiI6IjEuMjYuNjAiLCJMYW5ndWFnZUNvZGUiOiJqYV9KUCIsIlRoaXJkUGFydHlOYW1lIjoiQWxleD8_PiJ9.c2ln";
constexpr std::string_view englishToken = "eyJhbGciOiJFUzM4NCJ9.eyJMYW5ndWFnZUNvZGUiIDogImVuX1VTIn0.c2ln";
constexpr std::string_view noLanguageToken = "eyJhbGciOiJFUzM4NCJ9.eyJHYW1lVmVyc2lvbiI6IjEuMjYuNjAifQ.c2ln";

std::string lengthPrefixed(std::string_view text) {
    std::string out;
    for (int i = 0; i < 4; ++i) out.push_back(static_cast<char>((text.size() >> (8 * i)) & 0xffu));
    out += text;
    return out;
}

std::string loginPayload(std::string_view token) {
    auto const request = lengthPrefixed("{}") + lengthPrefixed(token);
    bedrock::protocol::LoginPacket login;
    login.client_network_version = 2225;
    for (char const c : request) login.connection_request.push_back(static_cast<std::byte>(c));
    return *bedrock::protocol::encode_<2225>(login);
}

} // namespace

void testMessages() {
    using namespace verweave;
    using network::Language;

    check(network::languageFromCode("ja_JP") == Language::Japanese, "ja_JP is Japanese");
    check(network::languageFromCode("zh_CN") == Language::SimplifiedChinese, "zh_CN is Simplified Chinese");
    check(network::languageFromCode("zh_TW") == Language::TraditionalChinese, "zh_TW is Traditional Chinese");
    check(network::languageFromCode("en_US") == Language::English, "en_US is English");
    check(network::languageFromCode("fr_FR") == Language::English, "a language without a translation gets English");
    check(network::languageFromCode("") == Language::English, "no language gets English");

    auto const japanese = loginPayload(japaneseToken);
    check(network::loginLanguage(japanese) == Language::Japanese, "the login names the game's language");
    check(network::loginLanguage(loginPayload(englishToken)) == Language::English, "an English game gets English");
    check(network::loginLanguage(loginPayload(noLanguageToken)) == Language::English, "a login without a language gets English");
    check(network::loginLanguage(loginPayload("not a token")) == Language::English, "a broken token gets English");
    for (std::size_t size = 0; size < japanese.size(); ++size) {
        (void)network::loginLanguage(std::string_view(japanese).substr(0, size));
    }
    check(network::loginLanguage(std::string_view(japanese).substr(0, 20)) == Language::English, "a cut-off login gets English");

    for (auto const language : {Language::Japanese, Language::SimplifiedChinese, Language::TraditionalChinese}) {
        auto const notice = network::unsignedChatMessage(language);
        check(notice.find("/tell") != std::string::npos, "a translated notice names /tell");
        check(notice != network::unsignedChatMessage(Language::English), "the chat notice is translated");
        auto const failure = network::translationFailedMessage(language, 2225, 2259);
        check(failure.find("2225") != std::string::npos && failure.find("2259") != std::string::npos,
              "a translated failure names both protocols");
        check(failure != network::translationFailedMessage(Language::English, 2225, 2259), "the failure is translated");
        check(network::turnedOffMessage(language) != network::turnedOffMessage(Language::English),
              "the server's message is translated");
    }
    auto const failed = network::translationFailedMessage(Language::Japanese, 2225, 2259);
    check(failed != network::translationFailedMessage(Language::SimplifiedChinese, 2225, 2259),
          "Japanese and Chinese have their own texts");
    check(network::unsignedChatMessage(Language::SimplifiedChinese) != network::unsignedChatMessage(Language::TraditionalChinese),
          "Simplified and Traditional Chinese have their own texts");

    // The bridge learns the language from the login and uses it for its own messages.
    app::Config config;
    config.mode = app::Mode::Auto;
    network::Bridge bridge(config, {}, [] { return std::optional{network::JoinedServer{2259, true}}; });
    int peer = 0;
    std::string handshake(4, '\0');
    network::writeBigEndianInt32(handshake, 0, 2225);
    bridge.processOutgoing(&peer, network::makePacketFrame(193, handshake));
    check(bridge.language(&peer) == Language::English, "a connection starts in English");
    bridge.processOutgoing(&peer, network::makePacketFrame(1, japanese));
    check(bridge.language(&peer) == Language::Japanese, "the connection takes the login's language");
    std::string broken = network::makePacketFrame(143, std::string("\x01", 1));
    bridge.processIncoming(&peer, broken);
    std::string injected;
    check(bridge.takeInjectedIncoming(&peer, injected) && injected.find(failed) != std::string::npos,
          "the disconnect message is in the player's language");
}
