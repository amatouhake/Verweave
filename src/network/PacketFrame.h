#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace verweave::network {

struct PacketFrame {
    std::uint32_t header = 0;
    int packetId = 0;
    int senderSubClientId = 0;
    int targetSubClientId = 0;
    std::size_t headerSize = 0;
    std::string_view payload;
};

inline constexpr std::uint32_t packetHeaderValue(
    std::uint32_t packetId,
    std::uint32_t senderSubClientId = 0,
    std::uint32_t targetSubClientId = 0
) {
    return (packetId & 0x3ffu) | ((senderSubClientId & 0x3u) << 10u) | ((targetSubClientId & 0x3u) << 12u);
}

inline void writeVarUInt32(std::string& out, std::uint32_t value) {
    do {
        auto byte = static_cast<char>((value & 0x7fu) | (value >= 0x80u ? 0x80u : 0u));
        out.push_back(byte);
        value >>= 7u;
    } while (value != 0);
}

inline std::string varUInt32(std::uint32_t value) {
    std::string out;
    writeVarUInt32(out, value);
    return out;
}

inline std::optional<PacketFrame> parsePacketFrame(std::string_view data) {
    std::uint32_t value = 0;
    std::size_t used = 0;
    for (; used < data.size() && used < 5; ++used) {
        auto const byte = static_cast<std::uint8_t>(data[used]);
        if (used == 4 && (byte & 0xf0u) != 0) return std::nullopt;
        value |= static_cast<std::uint32_t>(byte & 0x7fu) << (used * 7u);
        if ((byte & 0x80u) == 0) {
            ++used;
            PacketFrame frame;
            frame.header = value;
            frame.packetId = static_cast<int>(value & 0x3ffu);
            frame.senderSubClientId = static_cast<int>((value >> 10u) & 0x3u);
            frame.targetSubClientId = static_cast<int>((value >> 12u) & 0x3u);
            frame.headerSize = used;
            frame.payload = data.substr(used);
            return frame;
        }
    }
    return std::nullopt;
}

inline std::string replaceFramePayload(std::string_view original, PacketFrame const& frame, std::string_view payload) {
    std::string out(original.substr(0, frame.headerSize));
    out.append(payload);
    return out;
}

// The same, for a payload that belongs to another packet: only the id in the header changes.
inline std::string replaceFramePacket(PacketFrame const& frame, int packetId, std::string_view payload) {
    std::string out = varUInt32((frame.header & ~0x3ffu) | (static_cast<std::uint32_t>(packetId) & 0x3ffu));
    out.append(payload);
    return out;
}

inline std::string makePacketFrame(std::uint32_t packetId, std::string_view payload) {
    std::string out = varUInt32(packetHeaderValue(packetId));
    out.append(payload);
    return out;
}

inline std::optional<std::int32_t> readBigEndianInt32(std::string_view data) {
    if (data.size() < 4) return std::nullopt;
    auto const b0 = static_cast<std::uint32_t>(static_cast<std::uint8_t>(data[0]));
    auto const b1 = static_cast<std::uint32_t>(static_cast<std::uint8_t>(data[1]));
    auto const b2 = static_cast<std::uint32_t>(static_cast<std::uint8_t>(data[2]));
    auto const b3 = static_cast<std::uint32_t>(static_cast<std::uint8_t>(data[3]));
    return static_cast<std::int32_t>((b0 << 24u) | (b1 << 16u) | (b2 << 8u) | b3);
}

inline void writeBigEndianInt32(std::string& data, std::size_t offset, std::int32_t value) {
    if (data.size() < offset + 4) return;
    auto const bits = static_cast<std::uint32_t>(value);
    data[offset + 0] = static_cast<char>((bits >> 24u) & 0xffu);
    data[offset + 1] = static_cast<char>((bits >> 16u) & 0xffu);
    data[offset + 2] = static_cast<char>((bits >> 8u) & 0xffu);
    data[offset + 3] = static_cast<char>(bits & 0xffu);
}

} // namespace verweave::network
