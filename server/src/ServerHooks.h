#pragma once

#include <cstddef>
#include <string>

namespace verweave::server {

bool installServerHooks(std::string& error) noexcept;
bool uninstallServerHooks() noexcept;

// Disconnects every client whose packets are being translated, telling each in its own language that
// the mod was turned off. Call it while the hooks are installed, so the message still reaches them
// in their own version. Server thread only.
std::size_t disconnectBridgedClients() noexcept;

} // namespace verweave::server
