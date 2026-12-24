#pragma once

#include <string>

namespace verweave::network {

// While installed, a world the player opens to friends is published in its Xbox session as 1.26.70
// (protocol 2259), so that games on that version offer to join it. Only those two values change, only
// while the game writes them, and everything else about the session stays the game's own. Install the
// host's bridge first: who joins because of this has to be translated.
bool installHostSessionHooks(std::string& error) noexcept;
bool uninstallHostSessionHooks() noexcept;

} // namespace verweave::network
