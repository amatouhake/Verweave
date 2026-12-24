#include "network/VersionBridge.h"

#include "network/PacketFrame.h"

#include <bedrock/protocol/network.h>
#include <bedrock/protocol/stream.hpp>
#include <bedrock/protocol/text.h>

#include <string>
#include <string_view>
#include <variant>
#include <vector>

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

    // Signed chat reaches an old client as another packet, so the id in the header changes too.
    bedrock::protocol::ChatPacket chat;
    chat.signed_chat.author_name   = "Alex";
    chat.signed_chat.redacted_text = "hello";
    std::string chatData = network::varUInt32(network::packetHeaderValue(361, 1, 2)) + *bedrock::protocol::encode_<2259>(chat);
    check(network::processIncoming(&peer, chatData).kind == network::IncomingResult::Kind::Replace, "signed chat is translated");
    auto const chatFrame = network::parsePacketFrame(chatData);
    check(chatFrame && chatFrame->packetId == 9, "signed chat arrives with the id of a Text packet");
    check(chatFrame && chatFrame->senderSubClientId == 1 && chatFrame->targetSubClientId == 2,
          "changing the packet id keeps the split-screen ids");
    if (chatFrame) {
        bedrock::protocol::BinaryReader reader{chatFrame->payload};
        auto const text = bedrock::protocol::Serializer<bedrock::protocol::TextPacket_<2225>, 2225>::deserialize(reader);
        check(text.has_value(), "the translated chat frame holds a readable text packet");
    }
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

    // Each connection keeps its own state: closing one leaves the other translating.
    config.mode = verweave::app::Mode::Manual;
    config.targetProtocol = 2259;
    network::Bridge bridge(config, {});
    int first = 0;
    int second = 0;
    bridge.processOutgoing(&first, handshakeFrame(2225));
    bridge.processOutgoing(&second, handshakeFrame(2225));
    check(bridge.sessionCount() == 2, "two connections have two states");
    void const* closing[] = {&first};
    check(bridge.closePeers(closing) == 1, "closing one connection forgets one state");
    check(bridge.sessionCount() == 1, "the other connection keeps its state");
    std::string stillTranslated = network::makePacketFrame(143, networkSettings2225() + '\0');
    check(bridge.processIncoming(&second, stillTranslated).kind == network::IncomingResult::Kind::Replace,
          "the other connection still translates");
    std::string forgotten = network::makePacketFrame(143, networkSettings2225() + '\0');
    check(bridge.processIncoming(&first, forgotten).kind == network::IncomingResult::Kind::Pass,
          "a closed connection passes through");
    void const* unknown[] = {&config};
    check(bridge.closePeers(unknown) == 0, "closing an unknown peer forgets nothing");

    // A new handshake on the same peer address replaces the old state, also when it needs no bridge.
    network::Bridge reuse(config, {});
    int reused = 0;
    reuse.processOutgoing(&reused, handshakeFrame(2225));
    check(reuse.sessionCount() == 1, "bridged handshake keeps a state");
    reuse.processOutgoing(&reused, handshakeFrame(2259));
    check(reuse.sessionCount() == 0, "same-version handshake on a reused address drops the old state");

    // Without start() there is no bridge, and the free functions pass everything through.
    int noBridge = 0;
    check(network::processOutgoing(&noBridge, handshakeFrame(2225)).kind == network::OutgoingResult::Kind::Pass,
          "stopped bridge passes through");

    // A packet that cannot be translated closes the connection with a reason the player sees.
    network::Bridge failing(config, {});
    int broken = 0;
    failing.processOutgoing(&broken, handshakeFrame(2225));
    std::string truncated = network::makePacketFrame(143, std::string("\x01", 1));
    check(failing.processIncoming(&broken, truncated).kind == network::IncomingResult::Kind::Drop,
          "untranslatable packet is dropped");
    std::string injected;
    check(failing.takeInjectedIncoming(&broken, injected), "untranslatable packet queues a disconnect");
    auto disconnectFrame = network::parsePacketFrame(injected);
    check(disconnectFrame && disconnectFrame->packetId == 5, "queued packet is a Disconnect");
    if (disconnectFrame) {
        auto decoded = bedrock::protocol::decode_<2225, bedrock::protocol::DisconnectPacket>(disconnectFrame->payload);
        check(decoded.has_value(), "Disconnect decodes as protocol 2225");
        if (decoded) {
            auto const* messages = std::get_if<bedrock::protocol::DisconnectPacketMessages>(&decoded->messages);
            check(messages && messages->message.find("Verweave") != std::string::npos, "Disconnect names Verweave");
        }
    }
    check(!failing.takeInjectedIncoming(&broken, injected), "only one disconnect is queued");
    std::string afterFailure = network::makePacketFrame(143, networkSettings2225() + '\0');
    check(failing.processIncoming(&broken, afterFailure).kind == network::IncomingResult::Kind::Drop,
          "packets after the failure are dropped");
    check(failing.processOutgoing(&broken, loginFrame(2225)).kind == network::OutgoingResult::Kind::Drop,
          "outgoing packets after the failure are dropped");

    // Auto mode asks for the server's protocol when a connection starts.
    app::Config automatic;
    automatic.mode = verweave::app::Mode::Auto;
    int asked = 0;
    network::Bridge newer(automatic, {}, [&asked] { ++asked; return std::optional<std::int32_t>{2259}; });
    int autoPeer = 0;
    auto autoHandshake = newer.processOutgoing(&autoPeer, handshakeFrame(2225));
    check(autoHandshake.kind == network::OutgoingResult::Kind::Replace, "auto mode bridges a newer server");
    auto autoFrame = network::parsePacketFrame(autoHandshake.data);
    check(autoFrame && network::readBigEndianInt32(autoFrame->payload) == std::optional{2259},
          "auto mode announces the detected protocol");
    check(asked == 1, "auto mode asks once per connection");
    newer.processOutgoing(&autoPeer, loginFrame(2225));
    check(asked == 1, "later packets do not ask again");

    network::Bridge sameVersion(automatic, {}, [] { return std::optional<std::int32_t>{2225}; });
    check(sameVersion.processOutgoing(&autoPeer, handshakeFrame(2225)).kind == network::OutgoingResult::Kind::Pass,
          "auto mode passes a same-version server through");

    network::Bridge undetected(automatic, {}, [] { return std::optional<std::int32_t>{}; });
    check(undetected.processOutgoing(&autoPeer, handshakeFrame(2225)).kind == network::OutgoingResult::Kind::Pass,
          "auto mode passes through when the protocol is unknown");
    check(undetected.sessionCount() == 0, "unknown protocol keeps no state");

    network::Bridge unsupportedServer(automatic, {}, [] { return std::optional<std::int32_t>{1}; });
    check(unsupportedServer.processOutgoing(&autoPeer, handshakeFrame(2225)).kind == network::OutgoingResult::Kind::Pass,
          "auto mode passes an unsupported server through");

    network::Bridge noSource(automatic, {});
    check(noSource.processOutgoing(&autoPeer, handshakeFrame(2225)).kind == network::OutgoingResult::Kind::Pass,
          "auto mode without a protocol source passes through");

    // A player's world on 26.70 drops chat that is not signed, so the player is told once.
    auto const typedFrame = [](bedrock::protocol::TextPacketType type) {
        using Text = bedrock::protocol::TextPacket_<2225>;
        Text text;
        if (type == bedrock::protocol::TextPacketType::Chat) {
            text.body = Text::AuthorAndMessage{.type = type, .author = "Alex", .message = "hello"};
        } else {
            text.body = Text::MessageOnly{.type = type, .message = "hello"};
        }
        return network::makePacketFrame(9, *bedrock::protocol::encode_<2225>(text));
    };
    auto const typed = typedFrame(bedrock::protocol::TextPacketType::Chat);
    network::Bridge friendWorld(automatic, {}, [] { return std::optional{network::JoinedServer{2259, true}}; });
    int friendPeer = 0;
    std::string notice;
    friendWorld.processOutgoing(&friendPeer, handshakeFrame(2225));
    friendWorld.processOutgoing(&friendPeer, typedFrame(bedrock::protocol::TextPacketType::Raw));
    check(!friendWorld.takeInjectedIncoming(&friendPeer, notice), "text that is not chat gives no notice");
    check(friendWorld.processOutgoing(&friendPeer, typed).kind == network::OutgoingResult::Kind::Replace, "chat is still sent");
    check(friendWorld.takeInjectedIncoming(&friendPeer, notice), "chat a player's world drops gives a notice");
    auto const noticeFrame = network::parsePacketFrame(notice);
    check(noticeFrame && noticeFrame->packetId == 9 && noticeFrame->payload.find("/tell") != std::string_view::npos,
          "the notice names /tell");
    if (noticeFrame) {
        bedrock::protocol::BinaryReader reader{noticeFrame->payload};
        auto const text = bedrock::protocol::Serializer<bedrock::protocol::TextPacket_<2225>, 2225>::deserialize(reader);
        auto const* body = text ? std::get_if<bedrock::protocol::TextPacket_<2225>::MessageOnly>(&text->body) : nullptr;
        check(body && body->type == bedrock::protocol::TextPacketType::SystemMessage, "the notice is a system message");
    }
    friendWorld.processOutgoing(&friendPeer, typed);
    check(!friendWorld.takeInjectedIncoming(&friendPeer, notice), "the notice is given once per connection");

    int serverPeer = 0;
    newer.processOutgoing(&serverPeer, handshakeFrame(2225));
    newer.processOutgoing(&serverPeer, typed);
    check(!newer.takeInjectedIncoming(&serverPeer, notice), "a server gives no notice, since it takes unsigned chat");

    // A connection that needs no bridge says why in the log, once.
    std::vector<std::string> lines;
    network::LogSink sink;
    sink.info = [&lines](std::string const& line) { lines.push_back(line); };
    app::Config logged;
    logged.mode = app::Mode::Auto;
    network::Bridge sameAuto(logged, sink, [] { return std::optional<std::int32_t>{2225}; });
    int samePeer = 0;
    sameAuto.processOutgoing(&samePeer, handshakeFrame(2225));
    sameAuto.processOutgoing(&samePeer, loginFrame(2225));
    check(lines.size() == 1 && lines[0].find("both use protocol 2225") != std::string::npos,
          "auto mode logs that both sides use one protocol");
    lines.clear();
    logged.mode = app::Mode::Manual;
    logged.targetProtocol = 2225;
    network::Bridge sameManual(logged, sink);
    sameManual.processOutgoing(&samePeer, handshakeFrame(2225));
    check(lines.size() == 1 && lines[0].find("target_protocol 2225") != std::string::npos,
          "manual mode logs that the client already uses the target");

    // On a 26.60 server, each client is bridged by the protocol it announces: a newer one is
    // translated the other way round, and one on the server's version is left alone.
    app::Config serverSide;
    serverSide.mode = app::Mode::Auto;
    network::Bridge server(serverSide, {}, [] { return std::optional<std::int32_t>{2225}; });
    int newerClient = 0;
    int sameClient = 0;
    auto newerHandshake = server.processOutgoing(&newerClient, handshakeFrame(2259));
    check(newerHandshake.kind == network::OutgoingResult::Kind::Replace, "a newer client's handshake is rewritten");
    auto newerFrame = network::parsePacketFrame(newerHandshake.data);
    check(newerFrame && network::readBigEndianInt32(newerFrame->payload) == std::optional{2225},
          "an older server sees its own protocol");
    auto newerLogin = server.processOutgoing(&newerClient, loginFrame(2259));
    auto newerLoginFrame = network::parsePacketFrame(newerLogin.data);
    check(newerLoginFrame && network::readBigEndianInt32(newerLoginFrame->payload) == std::optional{2225},
          "a newer client's login names the server's protocol");
    check(server.processOutgoing(&sameClient, handshakeFrame(2225)).kind == network::OutgoingResult::Kind::Pass,
          "a client on the server's version passes through");
    check(server.isBridged(&newerClient) && !server.isBridged(&sameClient), "only the newer client is bridged");
    std::string toNewer = network::makePacketFrame(143, networkSettings2225());
    check(server.processIncoming(&newerClient, toNewer).kind == network::IncomingResult::Kind::Replace,
          "a packet to the newer client is translated");
    auto toNewerFrame = network::parsePacketFrame(toNewer);
    check(toNewerFrame && toNewerFrame->payload == networkSettings2225() + '\0', "the newer client gets its own layout");
    std::string toSame = network::makePacketFrame(143, networkSettings2225());
    check(server.processIncoming(&sameClient, toSame).kind == network::IncomingResult::Kind::Pass,
          "a packet to the same-version client is unchanged");

    // A packet from the client that cannot be translated also queues a reason in the client's version.
    check(!server.hasFailed(&newerClient), "a working connection has not failed");
    auto brokenStatus = server.processOutgoing(&newerClient, network::makePacketFrame(129, std::string()));
    check(brokenStatus.kind == network::OutgoingResult::Kind::Drop, "an untranslatable packet to the server is dropped");
    check(server.hasFailed(&newerClient), "the connection counts as failed");
    std::string reason;
    check(server.takeInjectedIncoming(&newerClient, reason), "the disconnect is ready without another packet");
    auto reasonFrame = network::parsePacketFrame(reason);
    check(reasonFrame && reasonFrame->packetId == 5
              && bedrock::protocol::decode_<2259, bedrock::protocol::DisconnectPacket>(reasonFrame->payload).has_value(),
          "the disconnect is in the client's version");
    check(!server.hasFailed(&sameClient), "another connection is unaffected");
}
