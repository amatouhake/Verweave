#include "network/NetworkHooks.h"

#include "network/VersionBridge.h"

#include "ll/api/memory/Hook.h"
#include "mc/network/BatchedNetworkPeer.h"
#include "mc/network/NetworkPeer.h"
#include "mc/network/NetworkSystem.h"

#include <array>
#include <cstddef>
#include <memory>
#include <span>

namespace verweave::network {
namespace {

bool sendInstalled = false;
bool receiveInstalled = false;
bool closeInstalled = false;

constexpr std::size_t maxPeerChain = 8;

LL_TYPE_INSTANCE_HOOK(
    BatchedPeerSendHook,
    ll::memory::HookPriority::Normal,
    BatchedNetworkPeer,
    &BatchedNetworkPeer::$sendPacket,
    void,
    ::std::string const& data,
    ::NetworkPeer::Reliability reliability,
    ::Compressibility compressible
) {
    auto processed = processOutgoing(this, data);
    if (processed.kind == OutgoingResult::Kind::Drop) return;
    if (processed.kind == OutgoingResult::Kind::Replace) {
        origin(processed.data, reliability, compressible);
        return;
    }
    origin(data, reliability, compressible);
}

LL_TYPE_INSTANCE_HOOK(
    BatchedPeerReceiveHook,
    ll::memory::HookPriority::Normal,
    BatchedNetworkPeer,
    &BatchedNetworkPeer::$_receivePacket,
    ::NetworkPeer::DataStatus,
    ::std::string& outData,
    ::std::shared_ptr<::std::chrono::steady_clock::time_point> const& timepointPtr
) {
    while (true) {
        if (takeInjectedIncoming(this, outData)) return ::NetworkPeer::DataStatus::HasData;

        auto const status = origin(outData, timepointPtr);
        if (status != ::NetworkPeer::DataStatus::HasData) return status;

        auto processed = processIncoming(this, outData);
        if (processed.kind != IncomingResult::Kind::Drop) return status;
    }
}

LL_TYPE_INSTANCE_HOOK(
    NetworkConnectionClosedHook,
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
    // Collect the closing connection's peers before the game releases them. BatchedNetworkPeer
    // sits somewhere in the chain of decorating peers, each holding the next in mPeer.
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
    closePeers(std::span<void const* const>(peers.data(), count));
}

} // namespace

bool installNetworkHooks(std::string& error) noexcept {
    try {
        (void)BatchedPeerSendHook::_AutoHookCount;
        (void)BatchedPeerReceiveHook::_AutoHookCount;
        (void)NetworkConnectionClosedHook::_AutoHookCount;
        if (!sendInstalled) {
            if (auto const rc = BatchedPeerSendHook::hook(true); rc != 0) {
                error = "BatchedNetworkPeer::sendPacket hook failed with code " + std::to_string(rc);
                return false;
            }
            sendInstalled = true;
        }
        if (!receiveInstalled) {
            if (auto const rc = BatchedPeerReceiveHook::hook(true); rc != 0) {
                error = "BatchedNetworkPeer::_receivePacket hook failed with code " + std::to_string(rc);
                uninstallNetworkHooks();
                return false;
            }
            receiveInstalled = true;
        }
        if (!closeInstalled && NetworkConnectionClosedHook::hook(true) == 0) closeInstalled = true;
        return true;
    } catch (...) {
        error = "hook installation threw an exception";
        uninstallNetworkHooks();
        return false;
    }
}

bool uninstallNetworkHooks() noexcept {
    bool ok = true;
    try {
        if (closeInstalled) {
            ok = NetworkConnectionClosedHook::unhook(true) && ok;
            closeInstalled = false;
        }
        if (receiveInstalled) {
            ok = BatchedPeerReceiveHook::unhook(true) && ok;
            receiveInstalled = false;
        }
        if (sendInstalled) {
            ok = BatchedPeerSendHook::unhook(true) && ok;
            sendInstalled = false;
        }
    } catch (...) {
        return false;
    }
    return ok;
}

} // namespace verweave::network
