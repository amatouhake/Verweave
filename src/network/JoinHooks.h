#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>

namespace verweave::network {

// Auto mode: when the player joins a server by address, ask the server for its protocol with
// GET /v1/join in the background. The bridge collects the answer at the connection's first packet.
bool installJoinHooks(std::string& error) noexcept;
bool uninstallJoinHooks() noexcept;

// The protocol of the server being joined, waiting up to `wait` for the answer.
std::optional<std::int32_t> takeJoinedServerProtocol(std::chrono::milliseconds wait) noexcept;

} // namespace verweave::network
