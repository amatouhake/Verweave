#include "network/BridgeDecision.h"

#include "verweave/Translator.h"

namespace verweave::network {

BridgeDecision decideBridge(std::int32_t clientProtocol, std::int32_t serverProtocol) {
    BridgeDecision decision;
    decision.clientProtocol = clientProtocol;
    decision.serverProtocol = serverProtocol;
    if (clientProtocol == serverProtocol) return decision;

    auto const clientWire = engine::routeProtocolVersion(clientProtocol);
    auto const serverWire = engine::routeProtocolVersion(serverProtocol);
    if (!clientWire || !serverWire) {
        decision.kind = BridgeDecision::Kind::Unsupported;
        decision.reason = !clientWire ? "client protocol " + std::to_string(clientProtocol) + " is not supported"
                                      : "server protocol " + std::to_string(serverProtocol) + " is not supported";
        return decision;
    }
    decision.kind = BridgeDecision::Kind::Bridge;
    decision.clientWire = *clientWire;
    decision.serverWire = *serverWire;
    return decision;
}

} // namespace verweave::network
