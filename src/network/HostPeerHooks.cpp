#include "network/HostPeerHooks.h"

#include "network/PacketFrame.h"

#include "ll/api/memory/Hook.h"
#include "ll/api/service/Bedrock.h"
#include "ll/api/thread/ServerThreadExecutor.h"
#include "mc/common/SubClientId.h"
#include "mc/network/BatchedNetworkPeer.h"
#include "mc/network/Compressibility.h"
#include "mc/network/NetworkConnection.h"
#include "mc/network/NetworkIdentifier.h"
#include "mc/network/NetworkPeer.h"
#include "mc/network/NetworkSystem.h"
#include "mc/network/ServerNetworkHandler.h"

#include <array>
#include <cstddef>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

namespace verweave::network {
namespace {

// The bridge names directions from the client's side: "outgoing" is client to server and "incoming"
// is server to client. On a server the first is what a peer receives and the second what it sends.

bool sendInstalled = false;
bool receiveInstalled = false;
bool closeInstalled = false;

constexpr std::size_t maxPeerChain = 8;
constexpr int requestNetworkSettingsPacket = 193;

std::mutex hostBridgeMutex;
std::shared_ptr<Bridge> hostBridge;

std::shared_ptr<Bridge> currentHostBridge() noexcept {
    std::lock_guard lock(hostBridgeMutex);
    return hostBridge;
}

// The connections this game opened itself. The other end must not be able to turn one of them into a
// hosted one by announcing a protocol on it. Always empty in a dedicated server.
std::mutex ownPeersMutex;
std::unordered_set<void const*> ownPeers;

bool isOwnPeer(void const* peer) {
    std::lock_guard lock(ownPeersMutex);
    return ownPeers.contains(peer);
}

void noteOwnPeer(void const* peer, std::string const& data) noexcept {
    try {
        auto const frame = parsePacketFrame(data);
        if (!frame || frame->packetId != requestNetworkSettingsPacket) return;
        std::lock_guard lock(ownPeersMutex);
        ownPeers.insert(peer);
    } catch (...) {}
}

// Set while a packet that is already in the client's version goes out, so the send hook leaves it alone.
thread_local bool sendingTranslated = false;

struct BridgedConnection {
    ::NetworkIdentifier id;
    Language language = Language::English;
};

// The connections being translated: all of them, or only the one that uses `peer`.
std::vector<BridgedConnection> bridgedConnections(void const* peer) {
    std::vector<BridgedConnection> found;
    auto const bridge = currentHostBridge();
    if (!bridge) return found;
    auto system = ll::service::getNetworkSystem();
    if (!system) return found;
    std::recursive_mutex& mutex = system->mConnectionsMutex;
    std::lock_guard lock(mutex);
    std::vector<std::unique_ptr<::NetworkConnection>>& connections = system->mConnections;
    for (auto const& connection : connections) {
        if (!connection) continue;
        std::weak_ptr<::BatchedNetworkPeer>& weak = connection->mBatchedPeer;
        auto const batched = weak.lock();
        if (!batched || (peer && batched.get() != peer) || !bridge->isBridged(batched.get())) continue;
        found.push_back({connection->mId, bridge->language(batched.get())});
    }
    return found;
}

// The player has been sent the reason. Have the server let go of the connection too, outside the
// packet it is handling now. The peer is only compared, so it may be gone by then.
void closeFailedConnection(void const* peer) noexcept {
    try {
        ll::thread::ServerThreadExecutor::getDefault().execute([peer] {
            try {
                auto handler = ll::service::getServerNetworkHandler();
                if (!handler) return;
                for (auto const& connection : bridgedConnections(peer)) {
                    handler->disconnectClient(connection.id, ::SubClientId::PrimaryClient, ::Connection::DisconnectFailReason::Unknown);
                }
            } catch (...) {}
        });
    } catch (...) {}
}

// Sends what the translation added for this client: extra packets, or after a translation error the
// Disconnect that tells the player why.
void sendInjected(Bridge& bridge, ::BatchedNetworkPeer& peer) noexcept {
    try {
        std::string packet;
        while (bridge.takeInjectedIncoming(&peer, packet)) {
            sendingTranslated = true;
            peer.sendPacket(packet, ::NetworkPeer::Reliability::ReliableOrdered, ::Compressibility::Compressible);
            sendingTranslated = false;
        }
    } catch (...) {
        sendingTranslated = false;
    }
}

LL_TYPE_INSTANCE_HOOK(
    HostPeerSendHook,
    ll::memory::HookPriority::Normal,
    BatchedNetworkPeer,
    &BatchedNetworkPeer::$sendPacket,
    void,
    ::std::string const& data,
    ::NetworkPeer::Reliability reliability,
    ::Compressibility compressible
) {
    if (sendingTranslated) {
        origin(data, reliability, compressible);
        return;
    }
    auto const bridge = currentHostBridge();
    if (!bridge || !bridge->isBridged(this)) {
        noteOwnPeer(this, data);
        origin(data, reliability, compressible);
        return;
    }
    std::string packet;
    try {
        packet = data;
    } catch (...) {
        return; // no memory for the copy: the client cannot read the original, so drop it
    }
    bool const failedBefore = bridge->hasFailed(this);
    if (bridge->processIncoming(this, packet).kind != IncomingResult::Kind::Drop) {
        origin(packet, reliability, compressible);
    }
    sendInjected(*bridge, *this);
    if (!failedBefore && bridge->hasFailed(this)) closeFailedConnection(this);
}

LL_TYPE_INSTANCE_HOOK(
    HostPeerReceiveHook,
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

        auto const bridge = currentHostBridge();
        if (!bridge || isOwnPeer(this)) return status;
        bool const failedBefore = bridge->hasFailed(this);
        auto processed = bridge->processOutgoing(this, outData);
        if (processed.kind == OutgoingResult::Kind::Drop) {
            if (!failedBefore && bridge->hasFailed(this)) {
                // Tell the player now: the server may be waiting for this packet and send nothing more.
                sendInjected(*bridge, *this);
                closeFailedConnection(this);
            }
            continue;
        }
        if (processed.kind == OutgoingResult::Kind::Replace) outData = std::move(processed.data);
        return status;
    }
}

LL_TYPE_INSTANCE_HOOK(
    HostConnectionClosedHook,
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
    if (auto const bridge = currentHostBridge()) bridge->closePeers(std::span<void const* const>(peers.data(), count));
    try {
        std::lock_guard lock(ownPeersMutex);
        for (std::size_t i = 0; i < count; ++i) ownPeers.erase(peers[i]);
    } catch (...) {}
}

} // namespace

bool installHostPeerHooks(std::shared_ptr<Bridge> bridge, std::string& error) noexcept {
    try {
        {
            std::lock_guard lock(hostBridgeMutex);
            hostBridge = std::move(bridge);
        }
        (void)HostPeerSendHook::_AutoHookCount;
        (void)HostPeerReceiveHook::_AutoHookCount;
        (void)HostConnectionClosedHook::_AutoHookCount;
        // Sending goes first: a connection is only bridged once a packet has been received.
        if (!sendInstalled) {
            if (auto const rc = HostPeerSendHook::hook(true); rc != 0) {
                error = "BatchedNetworkPeer::sendPacket hook failed with code " + std::to_string(rc);
                return false;
            }
            sendInstalled = true;
        }
        if (!closeInstalled) {
            if (auto const rc = HostConnectionClosedHook::hook(true); rc != 0) {
                error = "NetworkSystem::onConnectionClosed hook failed with code " + std::to_string(rc);
                uninstallHostPeerHooks();
                return false;
            }
            closeInstalled = true;
        }
        if (!receiveInstalled) {
            if (auto const rc = HostPeerReceiveHook::hook(true); rc != 0) {
                error = "BatchedNetworkPeer::_receivePacket hook failed with code " + std::to_string(rc);
                uninstallHostPeerHooks();
                return false;
            }
            receiveInstalled = true;
        }
        return true;
    } catch (...) {
        error = "hook installation threw an exception";
        uninstallHostPeerHooks();
        return false;
    }
}

bool uninstallHostPeerHooks() noexcept {
    bool ok = true;
    try {
        if (receiveInstalled) {
            ok = HostPeerReceiveHook::unhook(true) && ok;
            receiveInstalled = false;
        }
        if (closeInstalled) {
            ok = HostConnectionClosedHook::unhook(true) && ok;
            closeInstalled = false;
        }
        if (sendInstalled) {
            ok = HostPeerSendHook::unhook(true) && ok;
            sendInstalled = false;
        }
    } catch (...) {
        return false;
    }
    if (ok) {
        std::lock_guard lock(hostBridgeMutex);
        hostBridge.reset();
    }
    return ok;
}

std::size_t bridgedClientCount() noexcept {
    auto const bridge = currentHostBridge();
    return bridge ? bridge->sessionCount() : 0;
}

std::size_t disconnectBridgedClients() noexcept {
    std::size_t count = 0;
    try {
        auto handler = ll::service::getServerNetworkHandler();
        if (!handler) return 0;
        for (auto const& connection : bridgedConnections(nullptr)) {
            handler->disconnectClientWithMessage(
                connection.id,
                ::SubClientId::PrimaryClient,
                ::Connection::DisconnectFailReason::Unknown,
                turnedOffMessage(connection.language),
                std::nullopt
            );
            ++count;
        }
    } catch (...) {}
    return count;
}

} // namespace verweave::network
