#include "ServerHooks.h"

#include "network/VersionBridge.h"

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
#include <vector>

namespace verweave::server {
namespace {

// The bridge names directions from the client's side: "outgoing" is client to server and "incoming"
// is server to client. On a server the first is what a peer receives and the second what it sends.

bool sendInstalled = false;
bool receiveInstalled = false;
bool closeInstalled = false;

constexpr std::size_t maxPeerChain = 8;

// Set while a packet that is already in the client's version goes out, so the send hook leaves it alone.
thread_local bool sendingTranslated = false;

struct BridgedConnection {
    ::NetworkIdentifier id;
    network::Language language = network::Language::English;
};

// The connections being translated: all of them, or only the one that uses `peer`.
std::vector<BridgedConnection> bridgedConnections(void const* peer) {
    std::vector<BridgedConnection> found;
    auto system = ll::service::getNetworkSystem();
    if (!system) return found;
    std::recursive_mutex& mutex = system->mConnectionsMutex;
    std::lock_guard lock(mutex);
    std::vector<std::unique_ptr<::NetworkConnection>>& connections = system->mConnections;
    for (auto const& connection : connections) {
        if (!connection) continue;
        std::weak_ptr<::BatchedNetworkPeer>& weak = connection->mBatchedPeer;
        auto const batched = weak.lock();
        if (!batched || (peer && batched.get() != peer) || !network::isBridged(batched.get())) continue;
        found.push_back({connection->mId, network::language(batched.get())});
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
void sendInjected(::BatchedNetworkPeer& peer) noexcept {
    try {
        std::string packet;
        while (network::takeInjectedIncoming(&peer, packet)) {
            sendingTranslated = true;
            peer.sendPacket(packet, ::NetworkPeer::Reliability::ReliableOrdered, ::Compressibility::Compressible);
            sendingTranslated = false;
        }
    } catch (...) {
        sendingTranslated = false;
    }
}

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
    if (sendingTranslated || !network::isBridged(this)) {
        origin(data, reliability, compressible);
        return;
    }
    std::string packet;
    try {
        packet = data;
    } catch (...) {
        return; // no memory for the copy: the client cannot read the original, so drop it
    }
    bool const failedBefore = network::hasFailed(this);
    if (network::processIncoming(this, packet).kind != network::IncomingResult::Kind::Drop) {
        origin(packet, reliability, compressible);
    }
    sendInjected(*this);
    if (!failedBefore && network::hasFailed(this)) closeFailedConnection(this);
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

        bool const failedBefore = network::hasFailed(this);
        auto processed = network::processOutgoing(this, outData);
        if (processed.kind == network::OutgoingResult::Kind::Drop) {
            if (!failedBefore && network::hasFailed(this)) {
                // Tell the player now: the server may be waiting for this packet and send nothing more.
                sendInjected(*this);
                closeFailedConnection(this);
            }
            continue;
        }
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
                network::turnedOffMessage(connection.language),
                std::nullopt
            );
            ++count;
        }
    } catch (...) {}
    return count;
}

} // namespace verweave::server
