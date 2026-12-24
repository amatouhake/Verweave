#include "network/HttpProbe.h"
#include "network/ServerProtocol.h"

#include <chrono>
#include <string_view>
#include <thread>

void check(bool condition, std::string_view what);

void testServerProtocol() {
    using namespace verweave::network;
    using namespace std::chrono_literals;

    auto direct = resolveJoinTarget("127.0.0.1", "", 19132);
    check(direct && direct->host == "127.0.0.1" && direct->port == 19132 && !direct->https, "ip and port resolve");
    auto byName = resolveJoinTarget("", "play.example.com", 19132);
    check(byName && byName->host == "play.example.com" && byName->port == 19132, "a name without a scheme uses the port");
    auto byUrl = resolveJoinTarget("", "https://play.example.com:8443/path", 19132);
    check(byUrl && byUrl->https && byUrl->host == "play.example.com" && byUrl->port == 8443, "an https URL resolves");
    auto defaultPort = resolveJoinTarget("", "http://play.example.com", 19132);
    check(defaultPort && defaultPort->port == 80, "an http URL without a port uses 80");
    check(!resolveJoinTarget("", "", 19132), "no address does not resolve");
    check(!resolveJoinTarget("127.0.0.1", "", 0), "port 0 does not resolve");
    check(!resolveJoinTarget("", "http://host:port", 19132), "a bad URL port does not resolve");

    auto v6Url = resolveJoinTarget("", "http://[2001:db8::1]:8080", 19132);
    check(v6Url && v6Url->host == "[2001:db8::1]" && v6Url->port == 8080, "an IPv6 URL with a port resolves");
    auto v6Default = resolveJoinTarget("", "https://[2001:db8::1]/", 19132);
    check(v6Default && v6Default->host == "[2001:db8::1]" && v6Default->port == 443, "an IPv6 URL without a port resolves");
    check(urlHost("2001:db8::1") == "[2001:db8::1]", "an IPv6 address gets brackets");
    check(urlHost("[2001:db8::1]") == "[2001:db8::1]", "brackets are not doubled");
    check(urlHost("play.example.com") == "play.example.com" && urlHost("127.0.0.1") == "127.0.0.1", "other hosts are unchanged");

    auto named = resolveNameTarget("play.example.com", 19132);
    check(named && named->https && named->host == "play.example.com" && named->port == 443, "a name is also asked over HTTPS");
    check(!resolveNameTarget("192.0.2.1", 19132) && !resolveNameTarget("2001:db8::1", 19132), "an IP address is not");
    check(!resolveNameTarget("play.example.com", 19170), "nor is a name with another port, which may be another server");
    check(!resolveNameTarget("localhost", 19132) && !resolveNameTarget("", 19132), "nor a name without a dot");
    check(!resolveNameTarget("http://play.example.com", 19132) && !resolveNameTarget("play.example.com:8443", 19132), "nor a URL or a name with a port");

    check(parseJoinStatusProtocol(R"({"name":"lab","protocol":2259,"version":"1.26.70"})") == std::optional<std::int32_t>{2259},
          "a /v1/join answer gives its protocol");
    check(!parseJoinStatusProtocol(R"({"protocol":"2259"})"), "a protocol that is not a number is ignored");
    check(!parseJoinStatusProtocol("not json"), "a body that is not JSON is ignored");
    check(!parseJoinStatusProtocol(R"({"name":"lab"})"), "an answer without a protocol is ignored");

    ServerProtocolSlot slot;
    check(!slot.take(0ms), "no probe gives nothing");
    auto const first = slot.begin();
    slot.finish(first, 2259);
    check(slot.take(0ms) == std::optional<std::int32_t>{2259}, "a finished probe gives its protocol");
    check(!slot.take(0ms), "one probe answers one connection");

    auto const old = slot.begin();
    auto const latest = slot.begin();
    slot.finish(old, 2225);
    check(!slot.take(0ms), "an older probe's answer is ignored");

    auto const older = slot.begin();
    auto const newest = slot.begin();
    slot.finish(older, 2225);
    slot.finish(newest, 2259);
    check(slot.take(0ms) == std::optional<std::int32_t>{2259}, "the latest probe's answer is used");
    (void)latest;

    auto const slow = slot.begin();
    std::thread late([&slot, slow] {
        std::this_thread::sleep_for(30ms);
        slot.finish(slow, 2259);
    });
    check(slot.take(500ms) == std::optional<std::int32_t>{2259}, "take waits for a running probe");
    late.join();

    auto const timedOut = slot.begin();
    check(!slot.take(10ms), "a probe that does not finish in time gives nothing");
    slot.finish(timedOut, 2259);
    check(!slot.take(0ms), "a late answer does not reach the next connection");

    auto const stale = slot.begin();
    slot.finish(stale, 2259);
    // The clock can read the same value twice in a row, which would make the probe exactly 0 old.
    std::this_thread::sleep_for(1ms);
    check(!slot.take(0ms, 0s), "a probe older than maxAge gives nothing");
    check(!slot.take(0ms), "a stale probe is used up too");

    // A server joined by name is also asked over HTTPS.
    auto const both = slot.begin();
    slot.finishFallback(both, 2225);
    slot.finish(both, 2259);
    check(slot.take(0ms) == std::optional<std::int32_t>{2259}, "the server's own answer counts before the other one");
    auto const onlyNamed = slot.begin();
    slot.finishFallback(onlyNamed, 2259);
    slot.finish(onlyNamed, std::nullopt);
    check(slot.take(0ms) == std::optional<std::int32_t>{2259}, "the other answer counts when the server gives none");
    auto const silent = slot.begin();
    slot.finishFallback(silent, 2259);
    auto const before = std::chrono::steady_clock::now();
    check(slot.take(5s) == std::optional<std::int32_t>{2259}, "the other answer counts while the server stays silent");
    auto const waited = std::chrono::steady_clock::now() - before;
    check(waited > 500ms && waited < 4s, "after giving the server a moment, not the whole wait");
    auto const replaced = slot.begin();
    auto const current = slot.begin();
    slot.finishFallback(replaced, 2259);
    slot.finish(current, std::nullopt);
    check(!slot.take(0ms), "an older probe's other answer is ignored");

    auto const neither = slot.begin();
    slot.expectFallback(neither);
    slot.finish(neither, std::nullopt);
    std::thread otherAnswer([&slot, neither] {
        std::this_thread::sleep_for(30ms);
        slot.finishFallback(neither, 2259);
    });
    check(slot.take(5s) == std::optional<std::int32_t>{2259}, "take waits for the other answer after the server failed");
    otherAnswer.join();
    auto const alone = slot.begin();
    slot.finish(alone, std::nullopt);
    auto const failedAt = std::chrono::steady_clock::now();
    check(!slot.take(5s) && std::chrono::steady_clock::now() - failedAt < 1s, "a failed probe with no other place does not wait");

    // Nothing listens on port 1. The request must get as far as the connection, not fail on the address.
    auto const v6 = httpGet("::1", 1, false, "/v1/join", 500);
    check(!v6.ok && v6.error.starts_with("WinHttpSendRequest"), "an IPv6 address can be asked");

    // One join passes through two of the game's functions, and both ask for a probe.
    JoinTarget const lab{"127.0.0.1", 19170, false};
    JoinTarget const other{"127.0.0.1", 19132, false};
    auto const joined = slot.beginFor(lab, 10s);
    check(joined.has_value(), "a join starts a probe");
    check(!slot.beginFor(lab, 10s), "the same join does not start a second one");
    slot.finish(*joined, 2259);
    check(!slot.beginFor(lab, 10s), "nor once the first has answered");
    check(slot.take(0ms) == std::optional<std::int32_t>{2259}, "the one probe serves the connection");

    auto const again = slot.beginFor(lab, 10s);
    check(again.has_value(), "the next join of the same server asks again");
    auto const elsewhere = slot.beginFor(other, 10s);
    check(elsewhere.has_value(), "a join of another server starts its own probe");
    slot.finish(*again, 2259);
    slot.finish(*elsewhere, 2225);
    check(slot.take(0ms) == std::optional<std::int32_t>{2225}, "the other server's answer is used");

    auto const failed = slot.beginFor(lab, 10s);
    slot.finish(*failed, std::nullopt);
    check(slot.beginFor(lab, 10s).has_value(), "a failed probe is not reused");
    check(slot.beginFor(lab, 0ms).has_value(), "a probe older than the reuse window is not reused");
    slot.begin();
    check(slot.beginFor(lab, 10s).has_value(), "a join without an address is not taken for this server");
}
