#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace verweave::network {

// The languages of the messages players see in the game. The log is always in English.
enum class Language {
    English,
    Japanese,
    SimplifiedChinese,
    TraditionalChinese,
};

// The language for a code such as "ja_JP". English for every language without a translation.
Language languageFromCode(std::string_view code);

// The game's language setting ("LanguageCode") from the payload of a Login packet, which holds it
// in the client's token. English when it cannot be read. It only picks the wording of messages, so
// the token's signature is not checked here.
Language loginLanguage(std::string_view loginPayload);

std::string translationFailedMessage(Language language, std::int32_t clientProtocol, std::int32_t serverProtocol);
std::string unsignedChatMessage(Language language);
std::string turnedOffMessage(Language language);

} // namespace verweave::network
