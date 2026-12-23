#include "ServerHooks.h"

#include "app/Config.h"
#include "network/VersionBridge.h"
#include "verweave/Translator.h"

#include "ll/api/Versions.h"
#include "ll/api/io/FileSink.h"
#include "ll/api/io/PatternFormatter.h"
#include "ll/api/io/RotatePolicy.h"
#include "ll/api/mod/NativeMod.h"
#include "ll/api/mod/RegisterHelper.h"

#include <filesystem>
#include <fstream>
#include <sstream>

namespace verweave::server {

// The dedicated server side: clients on another version join this server. Each client announces its
// own protocol in its first packet and the server knows its own, so nothing has to be asked or set.
class ServerRuntime {
public:
    static ServerRuntime& instance() {
        static ServerRuntime runtime;
        return runtime;
    }

    bool load() {
        openLog();
        auto const path = mod.getConfigDir() / "config.json";
        try {
            if (!std::filesystem::exists(path)) {
                std::filesystem::create_directories(path.parent_path());
                std::ofstream(path, std::ios::binary) << "{\n  \"mode\": \"auto\",\n  \"log_packets\": false\n}\n";
            }
            std::ifstream in(path, std::ios::binary);
            std::ostringstream text;
            text << in.rdbuf();
            auto parsed = app::parseConfig(text.str());
            config = parsed.config;
            for (auto const& warning : parsed.warnings) mod.getLogger().warn("Config: {}", warning);
        } catch (std::exception const& error) {
            config = {};
            mod.getLogger().error("Could not load config.json; defaults are active: {}", error.what());
        }
        if (config.mode == app::Mode::Manual) {
            mod.getLogger().warn("\"mode\": \"manual\" has no meaning on a server; using \"auto\"");
            config.mode = app::Mode::Auto;
        }
        return true;
    }

    bool enable() {
        if (config.mode == app::Mode::Off) {
            mod.getLogger().info("Verweave is off (\"mode\": \"off\" in config.json)");
            return true;
        }
        std::int32_t const protocol = ll::getNetworkProtocolVersion();
        if (!engine::routeProtocolVersion(protocol)) {
            mod.getLogger().warn("This server's protocol {} is not supported, so Verweave stays off", protocol);
            return true;
        }

        network::LogSink log;
        log.info = [this](std::string const& message) { mod.getLogger().info(message); };
        log.warn = [this](std::string const& message) { mod.getLogger().warn(message); };
        log.error = [this](std::string const& message) { mod.getLogger().error(message); };
        network::start(config, std::move(log), [protocol] { return std::optional<std::int32_t>{protocol}; });

        if (std::string error; !installServerHooks(error)) {
            network::stop();
            mod.getLogger().error("Verweave could not install its network hooks: {}", error);
            return false;
        }
        std::string versions;
        for (auto const version : engine::supportedProtocolVersions()) {
            if (!versions.empty()) versions += ", ";
            versions += std::to_string(version);
        }
        mod.getLogger().info("Verweave is on for this server: protocol {}, engine protocols {}", protocol, versions);
        return true;
    }

    bool disable() {
        // Players on another version cannot be understood once the hooks are gone, so they leave first.
        if (auto const count = disconnectBridgedClients(
                "Verweave was turned off on this server, and your game is on another version."
            );
            count != 0) {
            mod.getLogger().info("Disconnected {} client(s) on another version", count);
        }
        bool const removed = uninstallServerHooks();
        network::stop();
        if (!removed) mod.getLogger().error("Verweave could not remove one or more network hooks");
        return removed;
    }

    ll::mod::NativeMod& self() { return mod; }

private:
    void openLog() {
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

    ll::mod::NativeMod& mod = *ll::mod::NativeMod::current();
    app::Config config;
};

} // namespace verweave::server

LL_REGISTER_MOD(verweave::server::ServerRuntime, verweave::server::ServerRuntime::instance());
