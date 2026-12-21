#include "app/Runtime.h"

#include "network/NetworkHooks.h"
#include "network/VersionBridge.h"
#include "noboundaries/Translator.h"

#include "ll/api/io/FileSink.h"
#include "ll/api/io/PatternFormatter.h"
#include "ll/api/io/RotatePolicy.h"
#include "ll/api/mod/RegisterHelper.h"

#include <filesystem>
#include <fstream>
#include <sstream>

namespace noboundaries::app {

namespace {

void configureFileLog(ll::mod::NativeMod& mod) {
    try {
        ll::io::RotatePolicy rotation;
        rotation.maxFileSize = 4 * 1024 * 1024;
        rotation.maxFiles = 5;
        rotation.totalSizeCap = 16 * 1024 * 1024;
        rotation.compress = false;
        auto sink = std::make_shared<ll::io::FileSink>(
            mod.getModDir() / "logs" / "noboundaries.log",
            ll::makePolymorphic<ll::io::PatternFormatter>("[{3:.3%F %T.} {2}][{1}] {0}", false),
            rotation
        );
        sink->setFlushLevel(ll::io::LogLevel::Info);
        mod.getLogger().setSink("noboundaries_file", std::move(sink));
    } catch (std::exception const& error) {
        mod.getLogger().warn("Could not create the Noboundaries log file: {}", error.what());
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
    network::start(activeConfig, std::move(log));
    if (!activeConfig.enabled) {
        mod.getLogger().info("Noboundaries is disabled in config.json");
        return true;
    }

    std::string error;
    if (!network::installNetworkHooks(error)) {
        mod.getLogger().error("Noboundaries could not install its network hooks: {}", error);
        network::stop();
        return false;
    }
    hooksInstalled = true;

    auto supported = engine::supportedProtocolVersions();
    std::string versions;
    for (auto const version : supported) {
        if (!versions.empty()) versions += ", ";
        versions += std::to_string(version);
    }
    mod.getLogger().info(
        "Noboundaries enabled: target protocol {}, engine protocols {}",
        activeConfig.targetProtocol,
        versions
    );
    return true;
}

bool Runtime::disable() {
    network::stop();
    if (!hooksInstalled) return true;
    bool const removed = network::uninstallNetworkHooks();
    if (removed) hooksInstalled = false;
    else mod.getLogger().error("Noboundaries could not remove one or more network hooks");
    return removed;
}

} // namespace noboundaries::app

LL_REGISTER_MOD(noboundaries::app::Runtime, noboundaries::app::Runtime::instance());
