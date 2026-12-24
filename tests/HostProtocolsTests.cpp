#include "network/HostProtocols.h"

#include <string>
#include <string_view>

void check(bool condition, std::string_view what);

void testHostProtocols() {
    verweave::network::HostProtocols hosts;
    check(!hosts.find("a"), "an unknown host has no protocol");
    check(hosts.remember("a", 2259), "a new host is news");
    check(!hosts.remember("a", 2259), "the same protocol again is not news");
    check(hosts.remember("b", 2225), "another host is news");
    check(hosts.find("a") == std::optional{2259} && hosts.find("b") == std::optional{2225}, "each host keeps its own protocol");
    check(hosts.remember("a", 2225), "another protocol is news");
    check(hosts.find("a") == std::optional{2225}, "the latest protocol counts");
    check(!hosts.remember("", 2259) && !hosts.find(""), "a host without an id is not kept");

    for (std::size_t i = 0; i < verweave::network::HostProtocols::maxHosts; ++i) hosts.remember(std::to_string(i), 2259);
    auto const last = std::to_string(verweave::network::HostProtocols::maxHosts - 1);
    check(hosts.find(last) == std::optional{2259}, "a full table still takes new hosts");
}
