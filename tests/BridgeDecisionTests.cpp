#include "network/BridgeDecision.h"

#include <string_view>

void check(bool condition, std::string_view what);

void testBridgeDecision() {
    using verweave::network::BridgeDecision;
    using verweave::network::decideBridge;

    auto same = decideBridge(2225, 2225);
    check(same.kind == BridgeDecision::Kind::Pass, "same protocol passes");
    check(!same.translates(), "same protocol does not translate");

    auto bridge = decideBridge(2225, 2259);
    check(bridge.kind == BridgeDecision::Kind::Bridge, "26.60 to 26.70 bridges");
    check(bridge.clientWire == 2225 && bridge.serverWire == 2259, "26.60 to 26.70 uses both wire formats");
    check(bridge.translates(), "26.60 to 26.70 translates");

    auto hotfix = decideBridge(2225, 2226);
    check(hotfix.kind == BridgeDecision::Kind::Bridge, "hotfix protocol bridges");
    check(!hotfix.translates(), "hotfix with the same wire format only rewrites the version");

    auto unknownServer = decideBridge(2225, 1);
    check(unknownServer.kind == BridgeDecision::Kind::Unsupported, "unknown server protocol is unsupported");
    check(unknownServer.reason.find("server") != std::string::npos, "unknown server protocol says which side");

    auto unknownClient = decideBridge(1, 2259);
    check(unknownClient.kind == BridgeDecision::Kind::Unsupported, "unknown client protocol is unsupported");
    check(unknownClient.reason.find("client") != std::string::npos, "unknown client protocol says which side");
}
