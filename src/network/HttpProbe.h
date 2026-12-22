#pragma once

#include <string>

namespace verweave::network {

// One HTTP GET against a server's NetherNet signaling endpoint. Windows only (WinHTTP).
// Never throws; failures are reported in `error`.
struct HttpProbeResult {
    bool ok = false;           // a response was received (any status code)
    unsigned long status = 0;  // HTTP status code
    std::string body;          // first bytes of the body (truncated)
    std::string error;         // set when no response was received
    long long elapsedMs = 0;
};

HttpProbeResult httpGet(
    std::string const& host,
    int port,
    bool https,
    std::string const& pathAndQuery,
    int timeoutMs
) noexcept;

} // namespace verweave::network
