#pragma once

#include <cstddef>
#include <string>

namespace verweave::server {

bool installServerHooks(std::string& error) noexcept;
bool uninstallServerHooks() noexcept;

// Disconnects every client whose packets are being translated, showing `message`. Call it while the
// hooks are installed, so the message still reaches them in their own version. Server thread only.
std::size_t disconnectBridgedClients(std::string const& message) noexcept;

} // namespace verweave::server
