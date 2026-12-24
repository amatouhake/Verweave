#include "network/HostSessionHooks.h"

#include "app/Runtime.h"
#include "network/GameCode.h"
#include "verweave/Translator.h"

#include "ll/api/Versions.h"
#include "ll/api/memory/Hook.h"
#include "mc/client/social/MultiplayerGameInfo.h"

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>
#include <string>
#include <string_view>

namespace verweave::network {
namespace {

using GameInfo = ::Social::MultiplayerGameInfo;
using WriteSession = void* (*)(void* session);
using WriteProperty = void* (*)(char const* name, void* value, void* target);

constexpr std::int32_t sdkProtocol = 2225;
constexpr std::int32_t publishedProtocol = 2259;
constexpr std::string_view publishedVersion = "1.26.70";

// The function that writes the player's own world into its Xbox session, from its start. Call targets
// are left open. Found exactly once in 1.26.60.05, and in no other version looked at.
constexpr std::string_view writeSessionCode =
    "55 41 57 41 56 41 55 41 54 56 57 53 48 81 EC 98 00 00 00 48 8D AC 24 80 00 00 00 48 C7 45 10 FE FF FF FF "
    "48 89 CE 48 8B 89 10 06 00 00 48 8B 01 48 8B 40 20 48 8D 55 D0 FF 15 ? ? ? ? 48 8B 4D D0 48 8B 01 "
    "48 8B 80 A8 01 00 00 48 8D 55 C0 FF 15 ? ? ? ? 90 8B 5D C0 48 8B 7D D8 48 85 FF 74 2B F0 FF 4F 08";

// The session object keeps the world's MultiplayerGameInfo here.
constexpr std::size_t gameInfoOffset = 0x8;
static_assert(gameInfoOffset + offsetof(GameInfo, version) == 0x138);
static_assert(gameInfoOffset + offsetof(GameInfo, protocol) == 0x228);

// Where that function reads the two values, names them and calls the function that writes a property.
constexpr std::size_t readsVersion = 0x3f2;
constexpr std::size_t namesVersion = 0x403;
constexpr std::size_t writesVersion = 0x412;
constexpr std::size_t readsProtocol = 0x4ae;
constexpr std::size_t namesProtocol = 0x4be;
constexpr std::size_t writesProtocol = 0x4cd;

ll::memory::FuncPtr writeSessionTarget = nullptr; // kept after unhooking: the code is searched once
ll::memory::FuncPtr writeSessionOrigin = nullptr;
ll::memory::FuncPtr writePropertyTarget = nullptr;
ll::memory::FuncPtr writePropertyOrigin = nullptr;
bool writeSessionInstalled = false;
bool writePropertyInstalled = false;

// Set while this thread writes a session with the published values.
thread_local bool publishing = false;
thread_local bool wroteVersion = false;
thread_local bool wroteProtocol = false;

std::atomic<std::int64_t> lastLogged{0}; // steady clock, seconds; 0 before the first line

void logInfo(std::string const& message) noexcept {
    try {
        app::Runtime::instance().self().getLogger().info(message);
    } catch (...) {}
}

// The game writes the session again whenever something about it changes, so say it once a minute.
void logPublished() noexcept {
    try {
        auto const now =
            std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
        auto const last = lastLogged.load();
        if (last != 0 && now - last < 60) return;
        lastLogged = now;
        logInfo(
            "Hosted world: published as " + std::string(publishedVersion) + " (protocol "
            + std::to_string(publishedProtocol) + "); the game itself is on protocol "
            + std::to_string(ll::getNetworkProtocolVersion())
        );
    } catch (...) {}
}

// Shows the published values in the game's own copy, and puts the real ones back when it goes away.
class PublishedValues {
public:
    explicit PublishedValues(GameInfo& game) : protocol(game.protocol), version(game.version) {
        // Both fit in the string's own buffer, so no memory moves between the game and the mod.
        if (protocol != ll::getNetworkProtocolVersion() || version.capacity() > 15) return;
        realProtocol = protocol;
        realVersion = version;
        protocol = publishedProtocol;
        version = publishedVersion;
        active = true;
        publishing = true;
        wroteVersion = false;
        wroteProtocol = false;
    }
    ~PublishedValues() {
        if (!active) return;
        publishing = false;
        protocol = realProtocol;
        version = realVersion;
    }
    PublishedValues(PublishedValues const&) = delete;
    PublishedValues& operator=(PublishedValues const&) = delete;

    bool active = false;

private:
    int& protocol;
    std::string& version;
    int realProtocol = 0;
    std::string realVersion;
};

void* writeSessionDetour(void* session) {
    auto const origin = reinterpret_cast<WriteSession>(writeSessionOrigin);
    if (!session || publishing) return origin(session);
    void* result = nullptr;
    bool published = false;
    {
        PublishedValues const values(*reinterpret_cast<GameInfo*>(static_cast<std::byte*>(session) + gameInfoOffset));
        result = origin(session);
        published = values.active && wroteVersion && wroteProtocol;
    }
    if (published) logPublished();
    return result;
}

// Only looks: the game can leave the function above without writing anything, and the log must not
// claim a world was published then.
void* writePropertyDetour(char const* name, void* value, void* target) {
    if (publishing && name) {
        if (std::strcmp(name, "version") == 0) wroteVersion = true;
        else if (std::strcmp(name, "protocol") == 0) wroteProtocol = true;
    }
    return reinterpret_cast<WriteProperty>(writePropertyOrigin)(name, value, target);
}

std::byte const* relativeTarget(std::byte const* operand) {
    std::int32_t distance = 0;
    std::memcpy(&distance, operand, sizeof distance);
    return operand + sizeof distance + distance;
}

bool hasBytes(std::byte const* at, std::string_view bytes) { return std::memcmp(at, bytes.data(), bytes.size()) == 0; }

bool findFunctions(std::string& error) {
    using namespace std::string_view_literals;
    if (writeSessionTarget) return true;
    auto* const found = findGameFunction(writeSessionCode, "writes a world's session", error);
    if (!found) return false;
    // Changing the wrong memory would be worse than not having the feature, so make sure that the
    // function reads the two values from where they are changed.
    auto const* const code = static_cast<std::byte const*>(found);
    bool const known = hasBytes(code + readsVersion, "\x48\x8D\x96\x38\x01\x00\x00"sv)
                    && hasBytes(code + readsProtocol, "\x8B\x96\x28\x02\x00\x00"sv)
                    && hasBytes(code + namesVersion, "\x48\x8D\x0D"sv) && hasBytes(code + namesProtocol, "\x48\x8D\x0D"sv)
                    && hasBytes(relativeTarget(code + namesVersion + 3), "version\0"sv)
                    && hasBytes(relativeTarget(code + namesProtocol + 3), "protocol\0"sv)
                    && hasBytes(code + writesVersion, "\xE8"sv) && hasBytes(code + writesProtocol, "\xE8"sv)
                    && relativeTarget(code + writesVersion + 1) == relativeTarget(code + writesProtocol + 1);
    if (!known) {
        error = "the function that writes a world's session is not the known one";
        return false;
    }
    writePropertyTarget = const_cast<std::byte*>(relativeTarget(code + writesProtocol + 1));
    writeSessionTarget = found;
    return true;
}

} // namespace

bool installHostSessionHooks(std::string& error) noexcept {
    try {
        if (engine::routeProtocolVersion(ll::getNetworkProtocolVersion()) != std::optional{sdkProtocol}) {
            error = "this game version is not the one Verweave was built for";
            return false;
        }
        if (!findFunctions(error)) return false;
        if (!writePropertyInstalled) {
            if (auto const rc = ll::memory::hook(
                    writePropertyTarget,
                    reinterpret_cast<ll::memory::FuncPtr>(&writePropertyDetour),
                    &writePropertyOrigin,
                    ll::memory::HookPriority::Normal
                );
                rc != 0) {
                error = "session property hook failed with code " + std::to_string(rc);
                return false;
            }
            writePropertyInstalled = true;
        }
        if (!writeSessionInstalled) {
            if (auto const rc = ll::memory::hook(
                    writeSessionTarget,
                    reinterpret_cast<ll::memory::FuncPtr>(&writeSessionDetour),
                    &writeSessionOrigin,
                    ll::memory::HookPriority::Normal
                );
                rc != 0) {
                error = "session writer hook failed with code " + std::to_string(rc);
                uninstallHostSessionHooks();
                return false;
            }
            writeSessionInstalled = true;
        }
        return true;
    } catch (...) {
        error = "installation threw an exception";
        uninstallHostSessionHooks();
        return false;
    }
}

bool uninstallHostSessionHooks() noexcept {
    try {
        if (writeSessionInstalled
            && ll::memory::unhook(writeSessionTarget, reinterpret_cast<ll::memory::FuncPtr>(&writeSessionDetour))) {
            writeSessionInstalled = false;
        }
        if (writePropertyInstalled
            && ll::memory::unhook(writePropertyTarget, reinterpret_cast<ll::memory::FuncPtr>(&writePropertyDetour))) {
            writePropertyInstalled = false;
        }
        return !writeSessionInstalled && !writePropertyInstalled;
    } catch (...) {
        return false;
    }
}

} // namespace verweave::network
