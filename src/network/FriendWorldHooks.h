#pragma once

#include <cstdint>
#include <optional>
#include <string>

namespace verweave::network {

// Lets the game join a friend's world that is on another version Verweave can translate. The game
// refuses such a world by the version in its Xbox session, so the session is shown with the game's
// own version, and the real protocol is kept for the bridge. Everything else about the join is left
// to the game, including the nonce by which the host recognizes a player of the session.
//
// The function that reads the session has no symbol. It is looked up by its code, and when this
// game build does not have it exactly once, nothing is hooked and `error` says so.
bool installFriendWorldHooks(std::string& error) noexcept;
bool uninstallFriendWorldHooks() noexcept;

// The protocol of the friend's world the current thread is sending its first packet to. Empty for
// any other server.
std::optional<std::int32_t> currentFriendWorldProtocol() noexcept;

} // namespace verweave::network
