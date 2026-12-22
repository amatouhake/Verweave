#include "network/VersionBridge.h"

#include "network/PacketFrame.h"

#include <bedrock/protocol/stream.hpp>

#include <string>
#include <string_view>

void check(bool condition, std::string_view what);

namespace {

std::string handshakeFrame(int protocol) {
    std::string payload(4, '\0');
    verweave::network::writeBigEndianInt32(payload, 0, protocol);
    return verweave::network::makePacketFrame(193, payload);
}

std::string loginFrame(int protocol) {
    std::string payload(4, '\0');
    verweave::network::writeBigEndianInt32(payload, 0, protocol);
    payload.push_back('\0');
    return verweave::network::makePacketFrame(1, payload);
}

std::string networkSettings2225() {
    std::string payload;
    bedrock::protocol::BinaryWriter writer{payload};
    writer.write<std::uint16_t>(512);
    writer.write<std::uint16_t>(0);
    writer.write<bool>(false);
    writer.write<std::uint8_t>(0);
    writer.write<float>(1.0f);
    return payload;
}

} // namespace

void testVersionBridge() {
    using namespace verweave;

    int peer = 0;
    app::Config config;
    config.mode = verweave::app::Mode::Manual;
    config.targetProtocol = 2259;
    network::start(config, {});
    auto handshake = network::processOutgoing(&peer, handshakeFrame(2225));
    check(handshake.kind == network::OutgoingResult::Kind::Replace, "handshake is rewritten");
    auto handshakeFrameParsed = network::parsePacketFrame(handshake.data);
    check(handshakeFrameParsed && network::readBigEndianInt32(handshakeFrameParsed->payload) == std::optional{2259},
          "handshake announces the target protocol");

    auto login = network::processOutgoing(&peer, loginFrame(2225));
    check(login.kind == network::OutgoingResult::Kind::Replace, "login is rewritten");
    auto loginFrameParsed = network::parsePacketFrame(login.data);
    check(loginFrameParsed && network::readBigEndianInt32(loginFrameParsed->payload) == std::optional{2259},
          "login announces the target protocol");

    std::string settings2259 = networkSettings2225() + '\0';
    std::string incoming = network::makePacketFrame(143, settings2259);
    auto incomingResult = network::processIncoming(&peer, incoming);
    check(incomingResult.kind == network::IncomingResult::Kind::Replace, "clientbound packet is translated");
    auto incomingFrame = network::parsePacketFrame(incoming);
    check(incomingFrame && incomingFrame->payload == networkSettings2225(),
          "clientbound translation preserves the header and rewrites the payload");
    network::stop();

    int passthroughPeer = 0;
    config.targetProtocol = 2225;
    network::start(config, {});
    auto unchanged = network::processOutgoing(&passthroughPeer, handshakeFrame(2225));
    check(unchanged.kind == network::OutgoingResult::Kind::Pass, "matching server protocol passes through");
    network::stop();

    int routedPeer = 0;
    config.targetProtocol = 2226;
    network::start(config, {});
    auto rewriteOnly = network::processOutgoing(&routedPeer, handshakeFrame(2225));
    check(rewriteOnly.kind == network::OutgoingResult::Kind::Replace, "wire-identical hotfix still rewrites the version");
    auto routedFrame = network::parsePacketFrame(rewriteOnly.data);
    check(routedFrame && network::readBigEndianInt32(routedFrame->payload) == std::optional{2226},
          "wire-identical hotfix announces its exact protocol");
    network::stop();

    int disabledPeer = 0;
    config.mode = verweave::app::Mode::Off;
    config.targetProtocol = 2259;
    network::start(config, {});
    auto disabled = network::processOutgoing(&disabledPeer, handshakeFrame(2225));
    check(disabled.kind == network::OutgoingResult::Kind::Pass, "disabled bridge passes through");
    network::stop();

    int unsupportedPeer = 0;
    config.mode = verweave::app::Mode::Manual;
    config.targetProtocol = 1;
    network::start(config, {});
    auto unsupported = network::processOutgoing(&unsupportedPeer, handshakeFrame(2225));
    check(unsupported.kind == network::OutgoingResult::Kind::Pass, "unsupported target passes through");
    network::stop();
}
