#include "network/JoinHooks.h"

#include "app/Runtime.h"
#include "network/HttpProbe.h"
#include "network/ServerProtocol.h"

#include "ll/api/memory/Hook.h"
#include "mc/client/events/PlayerJoinWorldContext.h"
#include "mc/client/game/MinecraftGame.h"
#include "mc/network/GameConnectionInfo.h"

#include <string>
#include <thread>

namespace verweave::network {
namespace {

bool withAddressInstalled = false;
bool remoteAddressInstalled = false;

constexpr int probeTimeoutMs = 2000;

ServerProtocolSlot slot;

void logInfo(std::string const& message) noexcept {
    try {
        app::Runtime::instance().self().getLogger().info(message);
    } catch (...) {}
}

// Asks one place for its protocol and logs the answer.
std::optional<std::int32_t> ask(JoinTarget const& target) {
    auto const answer = httpGet(target.host, target.port, target.https, "/v1/join", probeTimeoutMs);
    std::optional<std::int32_t> protocol;
    if (answer.ok && answer.status >= 200 && answer.status < 300) protocol = parseJoinStatusProtocol(answer.body);
    auto const where = (target.https ? "https://" : "") + urlHost(target.host) + ":" + std::to_string(target.port);
    if (protocol) {
        logInfo(
            "Auto mode: " + where + " reports protocol " + std::to_string(*protocol) + " ("
            + std::to_string(answer.elapsedMs) + " ms)"
        );
    } else if (!answer.ok) {
        logInfo("Auto mode: " + where + " did not answer /v1/join: " + answer.error);
    } else {
        logInfo("Auto mode: " + where + " answered /v1/join with HTTP " + std::to_string(answer.status)
                + " and no protocol");
    }
    return protocol;
}

void probe(::Social::GameConnectionInfo const& connection) noexcept {
    try {
        std::string const ip = connection.mHostIpAddress;
        std::string const url = connection.mUnresolvedUrl;
        auto const target = resolveJoinTarget(ip, url, connection.mPort);
        if (!target) {
            slot.finish(slot.begin(), std::nullopt);
            logInfo("Auto mode: this server has no address to ask for its protocol");
            return;
        }
        auto const started = slot.beginFor(*target);
        if (!started) return;
        if (auto const named = resolveNameTarget(url, connection.mPort); named && *named != *target) {
            slot.expectFallback(*started);
            std::thread([target = *named, number = *started] {
                std::optional<std::int32_t> protocol;
                try {
                    protocol = ask(target);
                } catch (...) {}
                slot.finishFallback(number, protocol);
            }).detach();
        }
        std::thread([target = *target, number = *started] {
            std::optional<std::int32_t> protocol;
            try {
                protocol = ask(target);
            } catch (...) {}
            slot.finish(number, protocol);
        }).detach();
    } catch (...) {
        logInfo("Auto mode: could not ask the server for its protocol");
    }
}

LL_TYPE_INSTANCE_HOOK(
    JoinMultiplayerWithAddressHook,
    ll::memory::HookPriority::Normal,
    MinecraftGame,
    &MinecraftGame::$joinMultiplayerWithAddress,
    void,
    ::Social::GameConnectionInfo gameConnection,
    bool joiningLocalServer,
    ::std::string const& serverName,
    ::std::string const& worldName,
    ::NetworkType networkTypeOverride,
    ::std::shared_ptr<bool> userCancelled,
    ::PlayerJoinWorldContext context
) {
    if (!joiningLocalServer) probe(gameConnection);
    return origin(
        std::move(gameConnection),
        joiningLocalServer,
        serverName,
        worldName,
        networkTypeOverride,
        userCancelled,
        std::move(context)
    );
}

LL_TYPE_INSTANCE_HOOK(
    JoinRemoteServerWithAddressHook,
    ll::memory::HookPriority::Normal,
    MinecraftGame,
    &MinecraftGame::$joinRemoteServerWithAddress,
    void,
    ::Social::GameConnectionInfo gameConnection,
    ::std::string const& serverName,
    ::std::string const& worldName,
    ::NetworkType networkTypeOverride,
    ::std::shared_ptr<bool> userCancelled,
    ::PlayerJoinWorldContext context
) {
    probe(gameConnection);
    return origin(std::move(gameConnection), serverName, worldName, networkTypeOverride, userCancelled, std::move(context));
}

template <class Hook>
bool hookOne(char const* name, bool& installed, std::string& error) {
    (void)Hook::_AutoHookCount;
    if (installed) return true;
    if (auto const rc = Hook::hook(true); rc != 0) {
        if (!error.empty()) error += "; ";
        error += std::string(name) + " hook failed with code " + std::to_string(rc);
        return false;
    }
    installed = true;
    return true;
}

template <class Hook>
bool unhookOne(bool& installed) {
    if (!installed) return true;
    bool const ok = Hook::unhook(true);
    if (ok) installed = false;
    return ok;
}

} // namespace

bool installJoinHooks(std::string& error) noexcept {
    try {
        bool const a = hookOne<JoinMultiplayerWithAddressHook>("joinMultiplayerWithAddress", withAddressInstalled, error);
        bool const b = hookOne<JoinRemoteServerWithAddressHook>("joinRemoteServerWithAddress", remoteAddressInstalled, error);
        return a || b;
    } catch (...) {
        error = "join hook installation threw an exception";
        return false;
    }
}

bool uninstallJoinHooks() noexcept {
    try {
        bool const a = unhookOne<JoinMultiplayerWithAddressHook>(withAddressInstalled);
        bool const b = unhookOne<JoinRemoteServerWithAddressHook>(remoteAddressInstalled);
        return a && b;
    } catch (...) {
        return false;
    }
}

std::optional<std::int32_t> takeJoinedServerProtocol(std::chrono::milliseconds wait) noexcept {
    try {
        return slot.take(wait);
    } catch (...) {
        return std::nullopt;
    }
}

} // namespace verweave::network
