#include "network/ServerProtocol.h"

#include <nlohmann/json.hpp>

#include <charconv>

namespace verweave::network {

std::optional<JoinTarget> resolveJoinTarget(std::string_view ip, std::string_view url, int port) {
    JoinTarget target;
    std::string_view rest;
    if (url.starts_with("https://")) {
        target.https = true;
        rest = url.substr(8);
    } else if (url.starts_with("http://")) {
        rest = url.substr(7);
    }
    if (!rest.empty()) {
        if (auto const slash = rest.find('/'); slash != std::string_view::npos) rest = rest.substr(0, slash);
        auto const colon = rest.rfind(':');
        if (colon != std::string_view::npos && rest.find(']') == std::string_view::npos) {
            target.host = std::string(rest.substr(0, colon));
            auto const digits = rest.substr(colon + 1);
            int parsed = 0;
            auto const [end, error] = std::from_chars(digits.data(), digits.data() + digits.size(), parsed);
            if (error != std::errc{} || end != digits.data() + digits.size()) return std::nullopt;
            target.port = parsed;
        } else {
            target.host = std::string(rest);
            target.port = target.https ? 443 : 80;
        }
    } else {
        target.host = std::string(!ip.empty() ? ip : url);
        target.port = port;
    }
    if (target.host.empty() || target.port <= 0 || target.port > 65535) return std::nullopt;
    return target;
}

std::optional<std::int32_t> parseJoinStatusProtocol(std::string_view body) {
    auto const json = nlohmann::json::parse(body, nullptr, false);
    if (!json.is_object()) return std::nullopt;
    auto const it = json.find("protocol");
    if (it == json.end() || !it->is_number_integer()) return std::nullopt;
    auto const value = it->get<long long>();
    if (value <= 0 || value >= 100000) return std::nullopt;
    return static_cast<std::int32_t>(value);
}

unsigned ServerProtocolSlot::begin() {
    std::lock_guard lock(mutex);
    return beginLocked();
}

std::optional<unsigned> ServerProtocolSlot::beginFor(JoinTarget const& target, std::chrono::milliseconds reuse) {
    std::lock_guard lock(mutex);
    bool const failed = finished && !protocol;
    if (running && !failed && latestTarget == target && Clock::now() - startedAt < reuse) return std::nullopt;
    auto const number = beginLocked();
    latestTarget = target;
    return number;
}

unsigned ServerProtocolSlot::beginLocked() {
    ++latest;
    running = true;
    finished = false;
    protocol.reset();
    latestTarget.reset();
    startedAt = Clock::now();
    return latest;
}

void ServerProtocolSlot::finish(unsigned probe, std::optional<std::int32_t> result) {
    {
        std::lock_guard lock(mutex);
        if (probe != latest) return;
        finished = true;
        protocol = result;
    }
    changed.notify_all();
}

std::optional<std::int32_t> ServerProtocolSlot::take(std::chrono::milliseconds wait, std::chrono::seconds maxAge) {
    std::unique_lock lock(mutex);
    if (!running) return std::nullopt;
    // A probe serves the first connection after it, answered or not. An answer that comes late,
    // or a probe whose join was cancelled long ago, must not decide a later connection.
    running = false;
    if (Clock::now() - startedAt > maxAge) return std::nullopt;
    changed.wait_for(lock, wait, [this] { return finished; });
    if (!finished) return std::nullopt;
    return protocol;
}

} // namespace verweave::network
