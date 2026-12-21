#pragma once

#include "app/Config.h"

#include <functional>
#include <string>
#include <string_view>

namespace noboundaries::network {

struct LogSink {
    std::function<void(std::string const&)> info;
    std::function<void(std::string const&)> warn;
    std::function<void(std::string const&)> error;
};

struct OutgoingResult {
    enum class Kind {
        Pass,
        Replace,
        Drop,
    };

    Kind kind = Kind::Pass;
    std::string data;
};

struct IncomingResult {
    enum class Kind {
        Pass,
        Replace,
        Drop,
    };

    Kind kind = Kind::Pass;
};

void start(app::Config const& config, LogSink log);
void stop() noexcept;
void clearSessions() noexcept;

OutgoingResult processOutgoing(void const* peer, std::string_view data) noexcept;
IncomingResult processIncoming(void const* peer, std::string& data) noexcept;
bool takeInjectedIncoming(void const* peer, std::string& out) noexcept;

} // namespace noboundaries::network
