#include "network/PacketFrame.h"

#include <string_view>

void check(bool condition, std::string_view what);

void testPacketFrame() {
    using namespace noboundaries::network;

    check(packetHeaderValue(193) == 193, "plain packet id header");
    check(packetHeaderValue(193, 2, 3) == (193u | (2u << 10u) | (3u << 12u)), "split-screen header bits");

    std::string encoded = varUInt32(packetHeaderValue(193, 2, 3));
    encoded.append("\x00\x00\x08\xb1rest", 8);
    auto frame = parsePacketFrame(encoded);
    check(frame.has_value(), "frame parses");
    check(frame && frame->packetId == 193, "packet id survives parsing");
    check(frame && frame->senderSubClientId == 2, "sender subclient survives parsing");
    check(frame && frame->targetSubClientId == 3, "target subclient survives parsing");
    check(frame && frame->payload.size() == 8, "payload excludes only the header");

    check(!parsePacketFrame("").has_value(), "empty frame is rejected");
    check(!parsePacketFrame("\x80").has_value(), "truncated varint is rejected");
    check(!parsePacketFrame("\xff\xff\xff\xff\xff").has_value(), "overlong varint is rejected");

    std::string versionBytes("\x00\x00\x08\xb1", 4);
    auto version = readBigEndianInt32(versionBytes);
    check(version && *version == 2225, "big-endian protocol reads");
    std::string payload("\x00\x00\x08\xb1tail", 8);
    writeBigEndianInt32(payload, 0, 2259);
    check(payload.substr(0, 4) == std::string("\x00\x00\x08\xd3", 4), "big-endian protocol writes");

    std::string original = varUInt32(packetHeaderValue(5)) + "old";
    std::string replaced = replaceFramePayload(original, *parsePacketFrame(original), "newer");
    check(replaced == varUInt32(packetHeaderValue(5)) + "newer", "payload replacement preserves the header");
    check(makePacketFrame(193, "abcd").size() == 6, "constructed frame size");
}
