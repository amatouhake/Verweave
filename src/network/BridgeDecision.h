#pragma once

#include <cstdint>
#include <string>

namespace verweave::network {

// What to do with one connection, decided from the protocol the client announces and the
// protocol the server expects. It does not depend on the game, so the same decision serves
// manual mode, auto mode and a future server-side bridge.
struct BridgeDecision {
    enum class Kind {
        Pass,        // same protocol: leave every packet alone
        Bridge,      // rewrite the announced protocol, and translate when the wire formats differ
        Unsupported, // the engine does not know one side: leave every packet alone and say why
    };

    Kind kind = Kind::Pass;
    std::int32_t clientProtocol = 0;
    std::int32_t serverProtocol = 0;
    std::int32_t clientWire = 0; // set for Bridge
    std::int32_t serverWire = 0; // set for Bridge
    std::string reason; // set for Unsupported

    bool translates() const { return kind == Kind::Bridge && clientWire != serverWire; }
};

BridgeDecision decideBridge(std::int32_t clientProtocol, std::int32_t serverProtocol);

} // namespace verweave::network
