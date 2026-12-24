#include "verweave/Translator.h"

#include "endweave/protocol/handler.h"

#include <bedrock/protocol/network.h>
#include <bedrock/protocol/text.h>

#include <algorithm>
#include <stdexcept>
#include <variant>

namespace verweave::engine {

namespace bp = bedrock::protocol;

namespace {

// 26.70 carries player chat in a packet of its own, signed by Microsoft's chat service. Older
// clients know only the Text packet, and Endweave drops what they do not know.
constexpr std::int32_t signedChatSince = 2259;

bool needsChatAsText(std::int32_t from, std::int32_t to, int packetId) {
    return packetId == bp::ChatPacket::Id && from >= signedChatSince && to < signedChatSince;
}

std::string decorate(
    std::string_view                  text,
    std::optional<std::string> const& prefix,
    std::optional<std::string> const& postfix
) {
    std::string result = prefix.value_or("");
    result += text;
    result += postfix.value_or("");
    return result;
}

TranslationResult chatAsText(std::string_view payload) {
    TranslationResult result;
    bp::BinaryReader  in{payload};
    auto const        chat = bp::Serializer<bp::ChatPacket, 2259>::deserialize(in);
    if (!chat) {
        result.error = "chat packet could not be read";
        return result;
    }

    auto const& message = chat->signed_chat;
    // Only the redacted text is shown: an old client cannot apply the player's chat settings to
    // the other one the way a 26.70 client does. With nothing redacted for display, show nothing.
    if (message.redacted_text.empty()) {
        result.status = TranslationResult::Status::Cancelled;
        return result;
    }
    auto const formatting = chat->formatting.value_or(bp::ChatPacket::ChatFormatting{});

    using Text = bp::TextPacket_<2225>;
    Text                   text;
    Text::AuthorAndMessage body;
    body.type    = bp::TextPacketType::Chat;
    body.author  = decorate(message.author_name, formatting.name_prefix, formatting.name_postfix);
    body.message = decorate(message.redacted_text, formatting.message_prefix, formatting.message_postfix);
    text.body    = std::move(body);
    // The client looks up muted and blocked players by XUID, which is a decimal number.
    auto const& sender = message.sender_id;
    if (!sender.empty() && std::ranges::all_of(sender, [](char c) { return c >= '0' && c <= '9'; })) text.xuid = sender;

    // The Text layout is the same in every supported protocol before 26.70.
    auto encoded = bp::encode_<2225>(text);
    if (!encoded) {
        result.error = "chat packet could not be written as text";
        return result;
    }
    result.status  = TranslationResult::Status::Translated;
    result.payload = std::move(*encoded);
    result.packetId = Text::Id;
    return result;
}

} // namespace

struct Translator::Impl {
    endweave::Translator engine;
    endweave::BlockConnectionStorage blockConnections;
    endweave::ItemRegistryStorage itemRegistry;
    endweave::DimensionDataStorage dimensionData;
    std::int32_t from = 0;
    std::int32_t to = 0;
};

Translator::Translator(std::int32_t fromProtocol, std::int32_t toProtocol) : impl(std::make_unique<Impl>()) {
    auto const from = endweave::ProtocolVersions::getProtocolVersion(fromProtocol);
    auto const to = endweave::ProtocolVersions::getProtocolVersion(toProtocol);
    if (!from || !to) throw std::invalid_argument("unsupported Bedrock protocol version pair");
    impl->engine = endweave::getTranslator(*from, *to);
    impl->from = *from;
    impl->to = *to;
}

Translator::~Translator() = default;
Translator::Translator(Translator&&) noexcept = default;
Translator& Translator::operator=(Translator&&) noexcept = default;

std::int32_t Translator::fromProtocol() const { return impl->from; }
std::int32_t Translator::toProtocol() const { return impl->to; }

Action Translator::action(int packetId) const {
    if (needsChatAsText(impl->from, impl->to, packetId)) return Action::Translate;
    switch (impl->engine.getAction(packetId)) {
    case endweave::Action::Translate: return Action::Translate;
    case endweave::Action::Cancel: return Action::Cancel;
    default: return Action::Passthrough;
    }
}

TranslationResult Translator::translate(int packetId, std::string_view payload) {
    if (needsChatAsText(impl->from, impl->to, packetId)) return chatAsText(payload);

    TranslationResult result;
    auto const handler = impl->engine.get(packetId);
    if (handler == nullptr) {
        result.status = TranslationResult::Status::Translated;
        result.payload = payload;
        return result;
    }

    std::string translated;
    bp::BinaryWriter out{translated};
    bp::BinaryReader in{payload};
    bool cancelled = false;
    auto const handled = handler(
        cancelled,
        endweave::Storages{impl->blockConnections, impl->itemRegistry, impl->dimensionData},
        in,
        out
    );
    if (!handled) {
        result.status = TranslationResult::Status::Error;
        result.error = handled.error().message();
        return result;
    }
    if (cancelled) {
        result.status = TranslationResult::Status::Cancelled;
        return result;
    }
    result.status = TranslationResult::Status::Translated;
    result.payload = std::move(translated);
    return result;
}

std::vector<std::pair<int, std::string>> Translator::takeScheduledPackets() {
    std::vector<std::pair<int, std::string>> packets;
    for (auto const& payload : impl->engine.writeUnsentBlocks(impl->blockConnections)) {
        packets.emplace_back(static_cast<int>(bp::MinecraftPacketIds::UpdateBlock), payload);
    }
    return packets;
}

std::optional<std::int32_t> routeProtocolVersion(std::int32_t protocol) {
    return endweave::ProtocolVersions::getProtocolVersion(protocol);
}

std::vector<std::int32_t> supportedProtocolVersions() {
    auto const& versions = endweave::ProtocolVersions::SUPPORTED_VERSIONS;
    return {versions.begin(), versions.end()};
}

std::optional<std::string> packetName(int packetId) {
    auto const name = bp::enum_name(static_cast<bp::MinecraftPacketIds>(packetId));
    if (name.empty()) return std::nullopt;
    return std::string(name);
}

std::optional<std::string> disconnectPayload(std::int32_t wireProtocol, std::string_view message) {
    // The Disconnect layout (reason, then the message and its filtered copy) has not changed
    // since protocol 712, and every protocol Endweave supports is newer.
    if (wireProtocol < 712) return std::nullopt;
    bp::DisconnectPacket packet;
    packet.reason = bp::DisconnectFailReason::Unknown;
    packet.messages = bp::DisconnectPacketMessages{.message = std::string(message), .filtered_message = std::string(message)};
    auto encoded = bp::encode_<2259>(packet);
    if (!encoded) return std::nullopt;
    return std::move(*encoded);
}

bool isPlayerChat(std::int32_t wireProtocol, int packetId, std::string_view payload) {
    if (packetId != bp::TextPacket::Id || wireProtocol < 2168 || wireProtocol >= signedChatSince) return false;
    bp::BinaryReader in{payload};
    auto const text = bp::Serializer<bp::TextPacket_<2225>, 2225>::deserialize(in);
    if (!text) return false;
    auto const* body = std::get_if<bp::TextPacket_<2225>::AuthorAndMessage>(&text->body);
    return body && body->type == bp::TextPacketType::Chat;
}

std::optional<std::string> systemMessagePayload(std::int32_t wireProtocol, std::string_view message) {
    if (wireProtocol < 2168 || wireProtocol >= signedChatSince) return std::nullopt;
    bp::TextPacket_<2225> text;
    text.body = bp::TextPacket_<2225>::MessageOnly{.type = bp::TextPacketType::SystemMessage, .message = std::string(message)};
    auto encoded = bp::encode_<2225>(text);
    if (!encoded) return std::nullopt;
    return std::move(*encoded);
}

bool chatNeedsSignature(std::int32_t clientWire, std::int32_t serverWire) {
    return clientWire < signedChatSince && serverWire >= signedChatSince;
}

} // namespace verweave::engine
