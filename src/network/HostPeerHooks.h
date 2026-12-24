#pragma once

#include "network/VersionBridge.h"

#include <cstddef>
#include <memory>
#include <string>

namespace verweave::network {

// The host's side of the bridge: clients on another version join this server, or this player's world.
// A connection is only translated after a client has announced its protocol on it, so the player's own
// connections to other servers are left to NetworkHooks.
bool installHostPeerHooks(std::shared_ptr<Bridge> bridge, std::string& error) noexcept;
bool uninstallHostPeerHooks() noexcept;

// How many clients are being translated.
std::size_t bridgedClientCount() noexcept;

// Disconnects every client whose packets are being translated, telling each in its own language that
// the mod was turned off. Call it while the hooks are installed, so the message still reaches them
// in their own version. Server thread only.
std::size_t disconnectBridgedClients() noexcept;

} // namespace verweave::network
