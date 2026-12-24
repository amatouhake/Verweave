#include "network/FriendWorldHooks.h"

#include "app/Runtime.h"
#include "network/BridgeDecision.h"
#include "network/HostProtocols.h"
#include "verweave/Translator.h"

#include "ll/api/Versions.h"
#include "ll/api/memory/Hook.h"
#include "ll/api/memory/Signature.h"
#include "mc/client/social/MultiplayerGameInfo.h"
#include "mc/network/GameConnectionInfo.h"
#include "mc/network/MinecraftPacketIds.h"
#include "mc/network/NetworkIdentifier.h"
#include "mc/network/NetworkSystem.h"
#include "mc/network/Packet.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <cstddef>
#include <cstring>
#include <span>
#include <string_view>
#include <vector>

namespace verweave::network {
namespace {

using GameInfo = ::Social::MultiplayerGameInfo;
using ReadSession = GameInfo* (*)(GameInfo* out, void const* properties);

// The protocol of the game the SDK's MultiplayerGameInfo layout belongs to.
constexpr std::int32_t sdkProtocol = 2225;

// Social::MultiplayerGameInfo::createFromSessionProperties, from its start to where it puts together
// the name of the first property, "ownerId". Stack offsets and call targets are left open. Found
// exactly once in 1.26.60.05, 1.26.70.03 and 1.26.71.01.
constexpr std::string_view readSessionCode =
    "55 41 57 41 56 41 55 41 54 56 57 53 48 81 EC ? ? 00 00 48 8D AC 24 80 00 00 00 0F 29 B5 ? ? 00 00 "
    "48 C7 85 ? ? 00 00 FE FF FF FF 48 89 D6 48 89 8D ? ? 00 00 E8 ? ? ? ? 90 48 89 F1 E8 ? ? ? ? 90 84 C0 "
    "0F 85 ? ? 00 00 48 C7 85 ? ? 00 00 00 00 00 00 48 C7 85 ? ? 00 00 07 00 00 00 "
    "48 C7 85 ? ? 00 00 0F 00 00 00 C7 85 ? ? 00 00 6F 77 6E 65 C7 85 ? ? 00 00 65 72 49 64";

ll::memory::FuncPtr readSessionTarget = nullptr; // kept after unhooking: the code is searched once
ll::memory::FuncPtr readSessionOrigin = nullptr;
bool readSessionInstalled = false;
bool sendInstalled = false;

HostProtocols hosts;

// The host this thread is sending the first packet of a connection to.
thread_local std::string firstPacketHost;

void logInfo(std::string const& message) noexcept {
    try {
        app::Runtime::instance().self().getLogger().info(message);
    } catch (...) {}
}

std::string hostId(::NetherNet::NetworkID const& id) { return id.isValid() ? id.toString() : std::string{}; }

std::string ownVersion() {
    auto version = ll::getGameVersion().to_string();
    if (auto const plus = version.find('+'); plus != std::string::npos) version.erase(plus);
    return version;
}

void showAsOwnVersion(GameInfo& game) {
    int& protocol = game.protocol;
    std::string& version = game.version;
    std::vector<::Social::GameConnectionInfo> const& connections = game.supportedConnections;

    std::int32_t const real = protocol;
    std::int32_t const own = ll::getNetworkProtocolVersion();
    bool reachable = false;
    bool news = false;
    for (auto const& connection : connections) {
        auto const id = hostId(connection.mNetherNetId);
        if (id.empty()) continue;
        reachable = true;
        news = hosts.remember(id, real) || news;
    }
    // Without a host id the bridge could not tell the real protocol later, so the game keeps refusing.
    if (!reachable) return;
    auto const kind = decideBridge(own, real).kind;
    if (kind == BridgeDecision::Kind::Pass || kind == BridgeDecision::Kind::Unsupported) return;

    auto const shown = ownVersion();
    if (news) {
        logInfo(
            "Friend list: a world on " + version + " (protocol " + std::to_string(real)
            + ") can be joined through the bridge"
        );
    }
    protocol = own;
    // Both fit in the string's own buffer, so no memory moves between the game and the mod.
    if (version.capacity() <= 15 && shown.size() <= 15) version = shown;
}

GameInfo* readSessionDetour(GameInfo* out, void const* properties) {
    auto* const result = reinterpret_cast<ReadSession>(readSessionOrigin)(out, properties);
    try {
        if (result) showAsOwnVersion(*result);
    } catch (...) {}
    return result;
}

LL_TYPE_INSTANCE_HOOK(
    SendToHostHook,
    ll::memory::HookPriority::Normal,
    NetworkSystem,
    &NetworkSystem::_sendInternal,
    void,
    ::NetworkIdentifier const& id,
    ::Packet const& packet,
    ::std::string const& data
) {
    if (packet.getId() != ::MinecraftPacketIds::RequestNetworkSettings) return origin(id, packet, data);
    try {
        firstPacketHost = id.mType == ::NetworkIdentifier::Type::NetherNet ? hostId(id.mNetherNetId) : std::string{};
    } catch (...) {
        firstPacketHost.clear();
    }
    origin(id, packet, data);
    firstPacketHost.clear();
}

// The .text section of the game's executable.
std::span<std::byte> gameCode() {
    auto* const base = reinterpret_cast<std::byte*>(GetModuleHandleW(nullptr));
    if (!base) return {};
    auto const* const dos = reinterpret_cast<IMAGE_DOS_HEADER const*>(base);
    auto const* const nt = reinterpret_cast<IMAGE_NT_HEADERS64 const*>(base + dos->e_lfanew);
    auto const* section = IMAGE_FIRST_SECTION(nt);
    for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++section) {
        if (std::memcmp(section->Name, ".text\0\0", 8) == 0) {
            return {base + section->VirtualAddress, section->Misc.VirtualSize};
        }
    }
    return {};
}

bool findReadSession(std::string& error) {
    if (readSessionTarget) return true;
    auto const signature = ll::memory::Signature::parse(readSessionCode);
    auto const code = gameCode();
    auto* const found = code.empty() ? nullptr : static_cast<std::byte*>(signature.view().resolve(code, true));
    if (!found) {
        error = "this game build has no known function that reads a friend's session";
        return false;
    }
    auto const rest = code.subspan(static_cast<std::size_t>(found - code.data()) + 1);
    if (signature.view().resolve(rest, true)) {
        error = "more than one function in this game build looks like the one that reads a friend's session";
        return false;
    }
    readSessionTarget = found;
    return true;
}

} // namespace

bool installFriendWorldHooks(std::string& error) noexcept {
    try {
        (void)SendToHostHook::_AutoHookCount;
        if (engine::routeProtocolVersion(ll::getNetworkProtocolVersion()) != std::optional{sdkProtocol}) {
            error = "this game version is not the one Verweave was built for";
            return false;
        }
        if (!findReadSession(error)) return false;
        // This one first: a session must not be shown as joinable while the bridge cannot learn
        // its real protocol.
        if (!sendInstalled) {
            if (auto const rc = SendToHostHook::hook(true); rc != 0) {
                error = "NetworkSystem::_sendInternal hook failed with code " + std::to_string(rc);
                return false;
            }
            sendInstalled = true;
        }
        if (!readSessionInstalled) {
            if (auto const rc = ll::memory::hook(
                    readSessionTarget,
                    reinterpret_cast<ll::memory::FuncPtr>(&readSessionDetour),
                    &readSessionOrigin,
                    ll::memory::HookPriority::Normal
                );
                rc != 0) {
                error = "session hook failed with code " + std::to_string(rc);
                uninstallFriendWorldHooks();
                return false;
            }
            readSessionInstalled = true;
        }
        return true;
    } catch (...) {
        error = "installation threw an exception";
        uninstallFriendWorldHooks();
        return false;
    }
}

bool uninstallFriendWorldHooks() noexcept {
    try {
        if (readSessionInstalled
            && ll::memory::unhook(readSessionTarget, reinterpret_cast<ll::memory::FuncPtr>(&readSessionDetour))) {
            readSessionInstalled = false;
        }
        // Keep this one while sessions are still shown with another version.
        if (!readSessionInstalled && sendInstalled && SendToHostHook::unhook(true)) sendInstalled = false;
        return !readSessionInstalled && !sendInstalled;
    } catch (...) {
        return false;
    }
}

std::optional<std::int32_t> currentFriendWorldProtocol() noexcept {
    try {
        if (firstPacketHost.empty()) return std::nullopt;
        return hosts.find(firstPacketHost);
    } catch (...) {
        return std::nullopt;
    }
}

} // namespace verweave::network
