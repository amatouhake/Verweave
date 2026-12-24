#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace verweave::engine {

enum class Action {
    Passthrough,
    Translate,
    Cancel,
};

struct TranslationResult {
    enum class Status {
        Translated,
        Cancelled,
        Error,
    };

    Status status = Status::Error;
    std::string payload;
    std::string error;
    // Set when the payload belongs to another packet than the one given.
    std::optional<int> packetId;
};

class Translator {
public:
    Translator(std::int32_t fromProtocol, std::int32_t toProtocol);
    ~Translator();
    Translator(Translator&&) noexcept;
    Translator& operator=(Translator&&) noexcept;
    Translator(Translator const&) = delete;
    Translator& operator=(Translator const&) = delete;

    [[nodiscard]] std::int32_t fromProtocol() const;
    [[nodiscard]] std::int32_t toProtocol() const;
    [[nodiscard]] Action action(int packetId) const;
    [[nodiscard]] TranslationResult translate(int packetId, std::string_view payload);
    [[nodiscard]] std::vector<std::pair<int, std::string>> takeScheduledPackets();

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

std::optional<std::int32_t> routeProtocolVersion(std::int32_t protocol);
std::vector<std::int32_t> supportedProtocolVersions();
std::optional<std::string> packetName(int packetId);

// The payload of a clientbound Disconnect packet (id 5) in the given wire protocol, showing
// `message` to the player. Empty when the protocol is older than the layout this knows.
std::optional<std::string> disconnectPayload(std::int32_t wireProtocol, std::string_view message);

} // namespace verweave::engine
