#include "verweave/Translator.h"

#include "endweave/protocol/handler.h"

#include <bedrock/protocol/network.h>
#include <stdexcept>

namespace verweave::engine {

namespace bp = bedrock::protocol;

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
    switch (impl->engine.getAction(packetId)) {
    case endweave::Action::Translate: return Action::Translate;
    case endweave::Action::Cancel: return Action::Cancel;
    default: return Action::Passthrough;
    }
}

TranslationResult Translator::translate(int packetId, std::string_view payload) {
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

} // namespace verweave::engine
