#pragma once

#include "app/Config.h"
#include "network/Messages.h"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>

namespace verweave::network {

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

// The server a connection goes to, as auto mode found it.
struct JoinedServer {
    std::int32_t protocol = 0;
    // Another player's world rather than a server.
    bool playerHosted = false;

    JoinedServer(std::int32_t protocol, bool playerHosted = false) : protocol(protocol), playerHosted(playerHosted) {}
};

struct Session;

// The packet bridge for one game session: its settings, its log and one state per connection.
// Connections are identified by their BatchedNetworkPeer address.
class Bridge {
public:
    // Asked for the server when a connection starts in auto mode. May wait briefly.
    using ServerProtocolSource = std::function<std::optional<JoinedServer>()>;

    Bridge(app::Config config, LogSink log, ServerProtocolSource serverProtocol = {});
    ~Bridge();

    Bridge(Bridge const&) = delete;
    Bridge& operator=(Bridge const&) = delete;

    OutgoingResult processOutgoing(void const* peer, std::string_view data) noexcept;
    IncomingResult processIncoming(void const* peer, std::string& data) noexcept;
    bool takeInjectedIncoming(void const* peer, std::string& out) noexcept;

    // Forgets the connections whose peer is one of `peers`. Returns how many were forgotten.
    std::size_t closePeers(std::span<void const* const> peers) noexcept;
    std::size_t sessionCount() const noexcept;
    // True when packets of this connection are being changed.
    bool isBridged(void const* peer) const noexcept;
    // True after a translation error, when the connection is being closed.
    bool hasFailed(void const* peer) const noexcept;
    // The language of the player on this connection, known once the game has sent its login.
    Language language(void const* peer) const noexcept;
    void clearSessions() noexcept;

    app::Config const& config() const { return activeConfig; }

private:
    OutgoingResult processOutgoingUnsafe(void const* peer, std::string_view data);
    IncomingResult processIncomingUnsafe(void const* peer, std::string& data);
    std::shared_ptr<Session> findSession(void const* peer) const;
    std::shared_ptr<Session> createSession(std::int32_t announcedClientProtocol);
    void failSession(Session& session);
    void explainUnsignedChat(Session& session, int packetId, std::string_view payload);
    void logPacketOnce(Session& session, int packetId, bool incoming, char const* outcome);
    void logInfo(std::string const& message) noexcept;
    void logWarn(std::string const& message) noexcept;
    void logErrorBounded(std::string const& message) noexcept;

    app::Config activeConfig;
    LogSink activeLog;
    ServerProtocolSource serverProtocolSource;
    mutable std::mutex sessionsMutex;
    std::unordered_map<void const*, std::shared_ptr<Session>> sessions;
    std::atomic<unsigned> errorLogCount{0};
};

// The bridge the network hooks use. start() replaces it; stop() removes it.
void start(app::Config const& config, LogSink log, Bridge::ServerProtocolSource serverProtocol = {});
void stop() noexcept;
std::size_t closePeers(std::span<void const* const> peers) noexcept;
bool isBridged(void const* peer) noexcept;
bool hasFailed(void const* peer) noexcept;
Language language(void const* peer) noexcept;

OutgoingResult processOutgoing(void const* peer, std::string_view data) noexcept;
IncomingResult processIncoming(void const* peer, std::string& data) noexcept;
bool takeInjectedIncoming(void const* peer, std::string& out) noexcept;

} // namespace verweave::network
