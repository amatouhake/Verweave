#pragma once

#include <cstddef>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>

namespace verweave::network {

// The protocol of each world in the friend list, by the network id its host is reached at.
class HostProtocols {
public:
    // More hosts than a friend list shows; the list is read again and again while it is open.
    static constexpr std::size_t maxHosts = 1024;

    // Returns true when this is news: a new host, or another protocol than before.
    bool remember(std::string const& hostId, std::int32_t protocol) {
        if (hostId.empty()) return false;
        std::lock_guard lock(mutex);
        if (auto const it = protocols.find(hostId); it != protocols.end()) {
            bool const changed = it->second != protocol;
            it->second = protocol;
            return changed;
        }
        if (protocols.size() >= maxHosts) protocols.clear();
        protocols.emplace(hostId, protocol);
        return true;
    }

    std::optional<std::int32_t> find(std::string const& hostId) const {
        std::lock_guard lock(mutex);
        if (auto const it = protocols.find(hostId); it != protocols.end()) return it->second;
        return std::nullopt;
    }

private:
    mutable std::mutex mutex;
    std::unordered_map<std::string, std::int32_t> protocols;
};

} // namespace verweave::network
