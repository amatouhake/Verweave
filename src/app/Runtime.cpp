#include "app/Runtime.h"

#include "network/FriendWorldHooks.h"
#include "network/JoinHooks.h"
#include "network/NetworkHooks.h"
#include "network/VersionBridge.h"
#include "verweave/Translator.h"

#include "ll/api/io/FileSink.h"
#include "ll/api/io/PatternFormatter.h"
#include "ll/api/io/RotatePolicy.h"
#include "ll/api/mod/RegisterHelper.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace verweave::app {

namespace {

void configureFileLog(ll::mod::NativeMod& mod) {
    try {
        ll::io::RotatePolicy rotation;
        rotation.maxFileSize = 4 * 1024 * 1024;
        rotation.maxFiles = 5;
        rotation.totalSizeCap = 16 * 1024 * 1024;
        rotation.compress = false;
        auto sink = std::make_shared<ll::io::FileSink>(
            mod.getModDir() / "logs" / "verweave.log",
            ll::makePolymorphic<ll::io::PatternFormatter>("[{3:.3%F %T.} {2}][{1}] {0}", false),
            rotation
        );
        sink->setFlushLevel(ll::io::LogLevel::Info);
        mod.getLogger().setSink("verweave_file", std::move(sink));
    } catch (std::exception const& error) {
        mod.getLogger().warn("Could not create the Verweave log file: {}", error.what());
    }
}

std::string readTextFile(std::filesystem::path const& path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream text;
    text << in.rdbuf();
    return text.str();
}

void writeTextFile(std::filesystem::path const& path, std::string_view text) {
    std::filesystem::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << text;
}

} // namespace

Runtime& Runtime::instance() {
    static Runtime runtime;
    return runtime;
}

bool Runtime::load() {
    configureFileLog(mod);
    auto const path = mod.getConfigDir() / "config.json";
    try {
        if (!std::filesystem::exists(path)) writeTextFile(path, defaultConfigText());
        auto parsed = parseConfig(readTextFile(path));
        activeConfig = parsed.config;
        for (auto const& warning : parsed.warnings) mod.getLogger().warn("Config: {}", warning);
    } catch (std::exception const& error) {
        activeConfig = {};
        mod.getLogger().error("Could not load config.json; defaults are active: {}", error.what());
    }
    return true;
}

bool Runtime::enable() {
    network::LogSink log;
    log.info = [this](std::string const& message) { mod.getLogger().info(message); };
    log.warn = [this](std::string const& message) { mod.getLogger().warn(message); };
    log.error = [this](std::string const& message) { mod.getLogger().error(message); };
    // The prototype was installed as mods/Noboundaries. Running both would hook the same functions twice.
    auto const oldMod = mod.getModDir().parent_path() / "Noboundaries" / "Noboundaries.dll";
    std::error_code existsError;
    if (std::filesystem::exists(oldMod, existsError)) {
        mod.getLogger().error(
            "The old Noboundaries mod is still installed at {}. Delete the mods/Noboundaries folder "
            "(copy config/config.json first if you changed it) and start the game again. "
            "Verweave stays off until then.",
            oldMod.string()
        );
        return false;
    }

    if (activeConfig.mode == Mode::Off) {
        network::start(activeConfig, std::move(log));
        mod.getLogger().info("Verweave is off (\"mode\": \"off\" in config.json)");
        return true;
    }

    network::Bridge::ServerProtocolSource serverProtocol;
    if (activeConfig.mode == Mode::Auto) {
        std::string joinError;
        if (network::installJoinHooks(joinError)) {
            joinHooksInstalled = true;
            if (!joinError.empty()) mod.getLogger().warn("Some join hooks are not active: {}", joinError);
            // The first packet of a connection waits at most this long for the server's answer.
            serverProtocol = []() -> std::optional<network::JoinedServer> {
                if (auto const world = network::currentFriendWorldProtocol()) return network::JoinedServer{*world, true};
                if (auto const server = network::takeJoinedServerProtocol(std::chrono::milliseconds(1500))) return *server;
                return std::nullopt;
            };
        } else {
            mod.getLogger().warn(
                "Auto mode cannot ask servers for their protocol ({}), so connections pass through unchanged. "
                "Use \"mode\": \"manual\" instead.",
                joinError
            );
        }
    }
    network::start(activeConfig, std::move(log), serverProtocol);

    std::string error;
    if (!network::installNetworkHooks(error)) {
        mod.getLogger().error("Verweave could not install its network hooks: {}", error);
        network::stop();
        if (joinHooksInstalled && network::uninstallJoinHooks()) joinHooksInstalled = false;
        return false;
    }
    hooksInstalled = true;

    if (serverProtocol) {
        std::string friendError;
        if (!network::installFriendWorldHooks(friendError)) {
            mod.getLogger().warn(
                "Friends' worlds on another version cannot be joined: {}. Everything else works as usual.",
                friendError
            );
        }
    }

    auto supported = engine::supportedProtocolVersions();
    std::string versions;
    for (auto const version : supported) {
        if (!versions.empty()) versions += ", ";
        versions += std::to_string(version);
    }
    if (activeConfig.mode == Mode::Manual) {
        mod.getLogger().info(
            "Verweave is on in manual mode: target protocol {}, engine protocols {}",
            activeConfig.targetProtocol,
            versions
        );
    } else {
        mod.getLogger().info("Verweave is on in auto mode: engine protocols {}", versions);
    }
    return true;
}

bool Runtime::disable() {
    // First, so that no world is shown as joinable once the bridge is gone.
    if (!network::uninstallFriendWorldHooks()) {
        mod.getLogger().error("Verweave could not remove one or more friend world hooks");
    }
    network::stop();
    if (joinHooksInstalled) {
        if (network::uninstallJoinHooks()) joinHooksInstalled = false;
        else mod.getLogger().error("Verweave could not remove one or more join hooks");
    }
    if (!hooksInstalled) return true;
    bool const removed = network::uninstallNetworkHooks();
    if (removed) hooksInstalled = false;
    else mod.getLogger().error("Verweave could not remove one or more network hooks");
    return removed;
}

} // namespace verweave::app

LL_REGISTER_MOD(verweave::app::Runtime, verweave::app::Runtime::instance());
