#pragma once

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>

namespace verweave::network {

// Where to send GET /v1/join for a server the player joins by address.
struct JoinTarget {
    std::string host;
    int port = 0;
    bool https = false;

    bool operator==(JoinTarget const&) const = default;
};

// Prefers an explicit URL (http[s]://host[:port]) when the entry has one, otherwise ip and port.
std::optional<JoinTarget> resolveJoinTarget(std::string_view ip, std::string_view url, int port);

// A server joined by name may answer only over HTTPS on the default port of that name, for example
// behind a web proxy. That answer does not say which game port it is for, so it is only asked for
// the default port; another port may be a different server on the same name. Empty for any other
// port, and when the player gave a URL, an IP address or a name without a dot.
std::optional<JoinTarget> resolveNameTarget(std::string_view url, int port);

// The host as it goes into a URL: an IPv6 address needs brackets.
std::string urlHost(std::string_view host);

// The "protocol" field of a /v1/join answer, e.g. {"protocol":2259,"version":"1.26.70",...}.
std::optional<std::int32_t> parseJoinStatusProtocol(std::string_view body);

// Holds the protocol found for the server being joined. A new join starts a new probe and makes
// the result of any older one stale.
class ServerProtocolSlot {
public:
    using Clock = std::chrono::steady_clock;

    // Starts a probe and returns its number, to hand to finish().
    unsigned begin();
    // Starts a probe of `target`, unless the latest one asks the same server, started within
    // `reuse` and still waits for its connection: one join passes through more than one of the
    // game's join functions. Empty when that probe serves this join too. One that already failed
    // does not.
    std::optional<unsigned> beginFor(JoinTarget const& target, std::chrono::milliseconds reuse = std::chrono::seconds(1));
    // Records the answer of probe `probe`; ignored when a newer probe has started.
    void finish(unsigned probe, std::optional<std::int32_t> protocol);
    // Says that a second place is asked too for probe `probe`, and records what it answered. Its answer
    // counts only when the probe itself has none: at once if that failed, else after `fallbackAfter`.
    void expectFallback(unsigned probe);
    void finishFallback(unsigned probe, std::optional<std::int32_t> protocol);
    // The protocol of the latest probe, waiting up to `wait` for it to finish. Each probe is taken
    // once, by the first connection after it, even when it gives nothing. Empty when no probe is
    // waiting, it started more than `maxAge` ago, it failed, or it did not finish in time.
    std::optional<std::int32_t> take(std::chrono::milliseconds wait, std::chrono::seconds maxAge = std::chrono::seconds(10));

    static constexpr std::chrono::milliseconds fallbackAfter{1000};

private:
    unsigned beginLocked();

    std::mutex mutex;
    std::condition_variable changed;
    unsigned latest = 0;
    bool running = false;
    bool finished = false;
    bool fallbackPending = false;
    std::optional<std::int32_t> protocol;
    std::optional<std::int32_t> fallback;
    std::optional<JoinTarget> latestTarget;
    Clock::time_point startedAt{};
};

} // namespace verweave::network
