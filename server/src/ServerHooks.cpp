#include "ServerHooks.h"

#include "network/VersionBridge.h"

#include "ll/api/memory/Hook.h"
#include "mc/network/BatchedNetworkPeer.h"
#include "mc/network/Compressibility.h"
#include "mc/network/NetworkPeer.h"
#include "mc/network/NetworkSystem.h"

#include <array>
#include <cstddef>
#include <memory>
#include <span>
#include <string>

namespace verweave::server {
namespace {

// The bridge names directions from the client's side: "outgoing" is client to server and "incoming"
// is server to client. On a server the first is what a peer receives and the second what it sends.

bool sendInstalled = false;
bool receiveInstalled = false;
bool closeInstalled = false;

constexpr std::size_t maxPeerChain = 8;

LL_TYPE_INSTANCE_HOOK(
    ServerPeerSendHook,
    ll::memory::HookPriority::Normal,
    BatchedNetworkPeer,
    &BatchedNetworkPeer::$sendPacket,
    void,
    ::std::string const& data,
    ::NetworkPeer::Reliability reliability,
    ::Compressibility compressible
) {
    if (!network::isBridged(this)) {
        origin(data, reliability, compressible);
        return;
    }
    std::string packet = data;
    if (network::processIncoming(this, packet).kind != network::IncomingResult::Kind::Drop) {
        origin(packet, reliability, compressible);
    }
    // Packets the translation adds follow the one that caused them. After a translation error
    // this is the Disconnect that tells the player why.
    while (network::takeInjectedIncoming(this, packet)) {
        origin(packet, ::NetworkPeer::Reliability::ReliableOrdered, ::Compressibility::Compressible);
    }
}

LL_TYPE_INSTANCE_HOOK(
    ServerPeerReceiveHook,
    ll::memory::HookPriority::Normal,
    BatchedNetworkPeer,
    &BatchedNetworkPeer::$_receivePacket,
    ::NetworkPeer::DataStatus,
    ::std::string& outData,
    ::std::shared_ptr<::std::chrono::steady_clock::time_point> const& timepointPtr
) {
    while (true) {
        auto const status = origin(outData, timepointPtr);
        if (status != ::NetworkPeer::DataStatus::HasData) return status;

        auto processed = network::processOutgoing(this, outData);
        if (processed.kind == network::OutgoingResult::Kind::Drop) continue;
        if (processed.kind == network::OutgoingResult::Kind::Replace) outData = std::move(processed.data);
        return status;
    }
}

LL_TYPE_INSTANCE_HOOK(
    ServerConnectionClosedHook,
    ll::memory::HookPriority::Normal,
    NetworkSystem,
    &NetworkSystem::$onConnectionClosed,
    void,
    ::NetworkIdentifier const& id,
    ::Connection::DisconnectFailReason const discoReason,
    ::std::string const& messageFromServer,
    ::std::string const& messageBodyOverride,
    bool skipDisconnectMessage,
    ::Json::Value const& sessionSummary
) {
    // Collect the closing connection's peers before the game releases them, as the client hook does.
    std::array<void const*, maxPeerChain> peers{};
    std::size_t count = 0;
    try {
        ::NetworkPeer* peer = this->getPeerForUser(id);
        while (peer && count < peers.size()) {
            peers[count++] = peer;
            std::shared_ptr<::NetworkPeer> const& next = peer->mPeer;
            peer = next.get();
        }
    } catch (...) {
        count = 0;
    }
    origin(id, discoReason, messageFromServer, messageBodyOverride, skipDisconnectMessage, sessionSummary);
    network::closePeers(std::span<void const* const>(peers.data(), count));
}

} // namespace

bool installServerHooks(std::string& error) noexcept {
    try {
        (void)ServerPeerSendHook::_AutoHookCount;
        (void)ServerPeerReceiveHook::_AutoHookCount;
        (void)ServerConnectionClosedHook::_AutoHookCount;
        // Sending goes first: a connection is only bridged once a packet has been received.
        if (!sendInstalled) {
            if (auto const rc = ServerPeerSendHook::hook(true); rc != 0) {
                error = "BatchedNetworkPeer::sendPacket hook failed with code " + std::to_string(rc);
                return false;
            }
            sendInstalled = true;
        }
        if (!closeInstalled) {
            if (auto const rc = ServerConnectionClosedHook::hook(true); rc != 0) {
                error = "NetworkSystem::onConnectionClosed hook failed with code " + std::to_string(rc);
                uninstallServerHooks();
                return false;
            }
            closeInstalled = true;
        }
        if (!receiveInstalled) {
            if (auto const rc = ServerPeerReceiveHook::hook(true); rc != 0) {
                error = "BatchedNetworkPeer::_receivePacket hook failed with code " + std::to_string(rc);
                uninstallServerHooks();
                return false;
            }
            receiveInstalled = true;
        }
        return true;
    } catch (...) {
        error = "hook installation threw an exception";
        uninstallServerHooks();
        return false;
    }
}

bool uninstallServerHooks() noexcept {
    bool ok = true;
    try {
        if (receiveInstalled) {
            ok = ServerPeerReceiveHook::unhook(true) && ok;
            receiveInstalled = false;
        }
        if (closeInstalled) {
            ok = ServerConnectionClosedHook::unhook(true) && ok;
            closeInstalled = false;
        }
        if (sendInstalled) {
            ok = ServerPeerSendHook::unhook(true) && ok;
            sendInstalled = false;
        }
    } catch (...) {
        return false;
    }
    return ok;
}

} // namespace verweave::server
