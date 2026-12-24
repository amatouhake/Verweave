#include "network/VersionBridge.h"

#include "network/BridgeDecision.h"
#include "network/PacketFrame.h"
#include "verweave/Translator.h"

#include <deque>
#include <optional>
#include <unordered_set>
#include <utility>

namespace verweave::network {

struct Session {
    std::int32_t announcedClientProtocol = 0;
    std::int32_t announcedTargetProtocol = 0;
    std::int32_t clientWireProtocol = 0;
    std::int32_t targetWireProtocol = 0;
    std::unique_ptr<engine::Translator> serverbound;
    std::unique_ptr<engine::Translator> clientbound;
    std::mutex serverboundMutex;
    std::mutex clientboundMutex;
    std::mutex injectionMutex;
    std::deque<std::string> injectedIncoming;
    std::mutex packetLogMutex;
    std::unordered_set<int> loggedServerbound;
    std::unordered_set<int> loggedClientbound;
    unsigned droppedIncoming = 0;
    unsigned droppedOutgoing = 0;
    unsigned translationErrors = 0;
    // Set after a translation error. The connection is being closed: drop its packets.
    std::atomic<bool> failed{false};
    // The host drops chat this client cannot have signed, and the player has not been told yet.
    std::atomic<bool> chatUnexplained{false};
    std::atomic<Language> language{Language::English};
};

namespace {

constexpr int requestNetworkSettingsPacket = 193;
constexpr int loginPacket = 1;

std::string packetLabel(int packetId) {
    if (auto name = engine::packetName(packetId)) return *name + " (" + std::to_string(packetId) + ")";
    return "packet " + std::to_string(packetId);
}

bool shouldLogPacket(Session& session, int packetId, bool incoming) {
    std::lock_guard lock(session.packetLogMutex);
    auto& seen = incoming ? session.loggedClientbound : session.loggedServerbound;
    return seen.insert(packetId).second;
}

constexpr int disconnectPacket = 5;
constexpr int textPacket = 9;

bool rewritesVersionPacket(int packetId) {
    return packetId == requestNetworkSettingsPacket || packetId == loginPacket;
}

void enqueueScheduledPacketsLocked(Session& session) {
    if (!session.clientbound) return;
    auto scheduled = session.clientbound->takeScheduledPackets();
    if (scheduled.empty()) return;
    std::lock_guard injectionLock(session.injectionMutex);
    for (auto const& [packetId, payload] : scheduled) {
        session.injectedIncoming.push_back(makePacketFrame(static_cast<std::uint32_t>(packetId), payload));
    }
}

std::mutex activeBridgeMutex;
std::shared_ptr<Bridge> activeBridge;

std::shared_ptr<Bridge> currentBridge() noexcept {
    std::lock_guard lock(activeBridgeMutex);
    return activeBridge;
}

} // namespace

Bridge::Bridge(app::Config config, LogSink log, ServerProtocolSource serverProtocol)
: activeConfig(std::move(config)),
  activeLog(std::move(log)),
  serverProtocolSource(std::move(serverProtocol)) {
    if (app::bridgesToTarget(activeConfig) && !engine::routeProtocolVersion(activeConfig.targetProtocol)) {
        logWarn(
            "Target protocol " + std::to_string(activeConfig.targetProtocol)
            + " is not supported; packets pass through unchanged"
        );
    }
}

Bridge::~Bridge() = default;

void Bridge::logInfo(std::string const& message) noexcept {
    try {
        if (activeLog.info) activeLog.info(message);
    } catch (...) {}
}

void Bridge::logWarn(std::string const& message) noexcept {
    try {
        if (activeLog.warn) activeLog.warn(message);
    } catch (...) {}
}

void Bridge::logErrorBounded(std::string const& message) noexcept {
    if (errorLogCount.fetch_add(1) >= 50) return;
    try {
        if (activeLog.error) activeLog.error(message);
    } catch (...) {}
}

std::shared_ptr<Session> Bridge::findSession(void const* peer) const {
    std::lock_guard lock(sessionsMutex);
    if (auto it = sessions.find(peer); it != sessions.end()) return it->second;
    return nullptr;
}

void Bridge::logPacketOnce(Session& session, int packetId, bool incoming, char const* outcome) {
    if (!activeConfig.logPackets || !shouldLogPacket(session, packetId, incoming)) return;
    logInfo(
        std::string(incoming ? "clientbound " : "serverbound ") + packetLabel(packetId) + " " + outcome
        + " while translating " + std::to_string(session.clientWireProtocol) + " <-> "
        + std::to_string(session.targetWireProtocol)
    );
}

std::shared_ptr<Session> Bridge::createSession(std::int32_t announcedClientProtocol) {
    if (!app::bridgeIsActive(activeConfig)) return nullptr;

    std::int32_t serverProtocol = activeConfig.targetProtocol;
    bool playerHosted = false;
    if (activeConfig.mode == app::Mode::Auto) {
        auto const detected = serverProtocolSource ? serverProtocolSource() : std::nullopt;
        if (!detected) {
            logInfo(
                "Auto mode could not find this server's protocol, so the connection passes through unchanged. "
                "If the server is on a newer version, set \"mode\": \"manual\" and \"target_protocol\" in config.json."
            );
            return nullptr;
        }
        serverProtocol = detected->protocol;
        playerHosted = detected->playerHosted;
    }

    auto const decision = decideBridge(announcedClientProtocol, serverProtocol);
    if (decision.kind == BridgeDecision::Kind::Pass) {
        auto const protocol = std::to_string(decision.serverProtocol);
        logInfo(
            (activeConfig.mode == app::Mode::Auto ? "The client and the server both use protocol " + protocol
                                                  : "The client already uses target_protocol " + protocol)
            + ", so the connection passes through unchanged"
        );
        return nullptr;
    }
    if (decision.kind == BridgeDecision::Kind::Unsupported) {
        logWarn("Verweave passes this connection through unchanged: " + decision.reason);
        return nullptr;
    }

    auto session = std::make_shared<Session>();
    session->announcedClientProtocol = decision.clientProtocol;
    session->announcedTargetProtocol = decision.serverProtocol;
    session->clientWireProtocol = decision.clientWire;
    session->targetWireProtocol = decision.serverWire;
    session->chatUnexplained = playerHosted && engine::chatNeedsSignature(decision.clientWire, decision.serverWire);

    if (decision.translates()) {
        try {
            session->serverbound = std::make_unique<engine::Translator>(decision.clientWire, decision.serverWire);
            session->clientbound = std::make_unique<engine::Translator>(decision.serverWire, decision.clientWire);
        } catch (std::exception const& error) {
            logWarn(std::string("Could not create the protocol translator: ") + error.what());
            return nullptr;
        }
    }

    logInfo(
        "Bridging protocol " + std::to_string(decision.clientProtocol) + " to "
        + std::to_string(decision.serverProtocol) + " (wire " + std::to_string(decision.clientWire) + " -> "
        + std::to_string(decision.serverWire) + ")"
    );
    return session;
}

void Bridge::failSession(Session& session) {
    if (session.failed.exchange(true)) return;
    // Packets after a failed one can leave the client and the server out of step, which shows
    // up as rubber-banding or a lost inventory. Close the connection with a reason instead, as
    // Endweave does on a server.
    auto const message = translationFailedMessage(
        session.language.load(),
        session.announcedClientProtocol,
        session.announcedTargetProtocol
    );
    auto payload = engine::disconnectPayload(session.clientWireProtocol, message);
    if (!payload) {
        logErrorBounded("Could not build the disconnect message; packets on this connection are now dropped");
        return;
    }
    {
        std::lock_guard lock(session.injectionMutex);
        session.injectedIncoming.push_back(makePacketFrame(disconnectPacket, *payload));
    }
    logWarn("Closing the connection after a translation error");
}

void Bridge::explainUnsignedChat(Session& session, int packetId, std::string_view payload) {
    if (packetId != textPacket || !session.chatUnexplained.load()) return;
    if (!engine::isPlayerChat(session.clientWireProtocol, packetId, payload)) return;
    if (!session.chatUnexplained.exchange(false)) return;
    auto const notice =
        engine::systemMessagePayload(session.clientWireProtocol, unsignedChatMessage(session.language.load()));
    if (!notice) return;
    std::lock_guard lock(session.injectionMutex);
    session.injectedIncoming.push_back(makePacketFrame(textPacket, *notice));
}

OutgoingResult Bridge::processOutgoingUnsafe(void const* peer, std::string_view data) {
    OutgoingResult result;
    if (!app::bridgeIsActive(activeConfig)) return result;
    auto const frame = parsePacketFrame(data);
    if (!frame) return result;

    std::shared_ptr<Session> session;
    if (frame->packetId == requestNetworkSettingsPacket) {
        // A new connection starts here. Whatever this peer address held before is replaced.
        auto const announced = readBigEndianInt32(frame->payload);
        if (!announced) return result;
        session = createSession(*announced);
        std::lock_guard lock(sessionsMutex);
        if (session) sessions.insert_or_assign(peer, session);
        else sessions.erase(peer);
    } else {
        session = findSession(peer);
    }
    if (!session) return result;
    if (session->failed.load()) {
        result.kind = OutgoingResult::Kind::Drop;
        return result;
    }

    if (frame->packetId == loginPacket) session->language = loginLanguage(frame->payload);
    explainUnsignedChat(*session, frame->packetId, frame->payload);

    std::string rewritten;
    std::string_view payload = frame->payload;
    if (rewritesVersionPacket(frame->packetId) && frame->payload.size() >= 4) {
        rewritten.assign(data);
        writeBigEndianInt32(rewritten, frame->headerSize, session->announcedTargetProtocol);
        payload = std::string_view(rewritten).substr(frame->headerSize);
    }

    if (!session->serverbound) {
        if (!rewritten.empty()) {
            result.kind = OutgoingResult::Kind::Replace;
            result.data = std::move(rewritten);
        }
        return result;
    }

    auto const action = session->serverbound->action(frame->packetId);
    if (action == engine::Action::Passthrough) {
        if (!rewritten.empty()) {
            result.kind = OutgoingResult::Kind::Replace;
            result.data = std::move(rewritten);
        }
        return result;
    }
    if (action == engine::Action::Cancel) {
        ++session->droppedOutgoing;
        logPacketOnce(*session, frame->packetId, false, "dropped");
        result.kind = OutgoingResult::Kind::Drop;
        return result;
    }

    engine::TranslationResult translated;
    {
        std::lock_guard lock(session->serverboundMutex);
        translated = session->serverbound->translate(frame->packetId, payload);
    }
    if (translated.status == engine::TranslationResult::Status::Error) {
        ++session->translationErrors;
        logErrorBounded("Could not translate serverbound " + packetLabel(frame->packetId) + ": " + translated.error);
        failSession(*session);
        result.kind = OutgoingResult::Kind::Drop;
        return result;
    }
    if (translated.status == engine::TranslationResult::Status::Cancelled) {
        ++session->droppedOutgoing;
        logPacketOnce(*session, frame->packetId, false, "refused");
        result.kind = OutgoingResult::Kind::Drop;
        return result;
    }

    logPacketOnce(*session, frame->packetId, false, "translated");
    result.kind = OutgoingResult::Kind::Replace;
    result.data = translated.packetId ? replaceFramePacket(*frame, *translated.packetId, translated.payload)
                                      : replaceFramePayload(data, *frame, translated.payload);
    return result;
}

IncomingResult Bridge::processIncomingUnsafe(void const* peer, std::string& data) {
    IncomingResult result;
    if (!app::bridgeIsActive(activeConfig)) return result;
    auto session = findSession(peer);
    if (!session || !session->clientbound) return result;
    if (session->failed.load()) {
        result.kind = IncomingResult::Kind::Drop;
        return result;
    }
    auto const frame = parsePacketFrame(data);
    if (!frame) return result;

    auto const action = session->clientbound->action(frame->packetId);
    if (action == engine::Action::Passthrough) return result;
    if (action == engine::Action::Cancel) {
        ++session->droppedIncoming;
        logPacketOnce(*session, frame->packetId, true, "dropped");
        result.kind = IncomingResult::Kind::Drop;
        return result;
    }

    engine::TranslationResult translated;
    {
        std::lock_guard lock(session->clientboundMutex);
        translated = session->clientbound->translate(frame->packetId, frame->payload);
        if (translated.status != engine::TranslationResult::Status::Error) enqueueScheduledPacketsLocked(*session);
    }
    if (translated.status == engine::TranslationResult::Status::Error) {
        ++session->translationErrors;
        logErrorBounded("Could not translate clientbound " + packetLabel(frame->packetId) + ": " + translated.error);
        failSession(*session);
        result.kind = IncomingResult::Kind::Drop;
        return result;
    }
    if (translated.status == engine::TranslationResult::Status::Cancelled) {
        ++session->droppedIncoming;
        logPacketOnce(*session, frame->packetId, true, "refused");
        result.kind = IncomingResult::Kind::Drop;
        return result;
    }

    logPacketOnce(*session, frame->packetId, true, "translated");
    data = translated.packetId ? replaceFramePacket(*frame, *translated.packetId, translated.payload)
                               : replaceFramePayload(data, *frame, translated.payload);
    result.kind = IncomingResult::Kind::Replace;
    return result;
}

OutgoingResult Bridge::processOutgoing(void const* peer, std::string_view data) noexcept {
    try {
        return processOutgoingUnsafe(peer, data);
    } catch (...) {
        logErrorBounded("Verweave outgoing packet processing failed; the packet passed through");
        return {};
    }
}

IncomingResult Bridge::processIncoming(void const* peer, std::string& data) noexcept {
    try {
        return processIncomingUnsafe(peer, data);
    } catch (...) {
        logErrorBounded("Verweave incoming packet processing failed; the packet passed through");
        return {};
    }
}

bool Bridge::takeInjectedIncoming(void const* peer, std::string& out) noexcept {
    try {
        auto session = findSession(peer);
        if (!session) return false;
        std::lock_guard lock(session->injectionMutex);
        if (session->injectedIncoming.empty()) return false;
        out = std::move(session->injectedIncoming.front());
        session->injectedIncoming.pop_front();
        return true;
    } catch (...) {
        return false;
    }
}

std::size_t Bridge::closePeers(std::span<void const* const> peers) noexcept {
    try {
        std::lock_guard lock(sessionsMutex);
        std::size_t removed = 0;
        for (auto const* peer : peers) removed += sessions.erase(peer);
        return removed;
    } catch (...) {
        return 0;
    }
}

std::size_t Bridge::sessionCount() const noexcept {
    try {
        std::lock_guard lock(sessionsMutex);
        return sessions.size();
    } catch (...) {
        return 0;
    }
}

bool Bridge::isBridged(void const* peer) const noexcept {
    try {
        return findSession(peer) != nullptr;
    } catch (...) {
        return false;
    }
}

Language Bridge::language(void const* peer) const noexcept {
    try {
        auto const session = findSession(peer);
        return session ? session->language.load() : Language::English;
    } catch (...) {
        return Language::English;
    }
}

bool Bridge::hasFailed(void const* peer) const noexcept {
    try {
        auto const session = findSession(peer);
        return session && session->failed.load();
    } catch (...) {
        return false;
    }
}

void Bridge::clearSessions() noexcept {
    try {
        std::lock_guard lock(sessionsMutex);
        sessions.clear();
    } catch (...) {}
}

void start(app::Config const& config, LogSink log, Bridge::ServerProtocolSource serverProtocol) {
    auto bridge = std::make_shared<Bridge>(config, std::move(log), std::move(serverProtocol));
    std::lock_guard lock(activeBridgeMutex);
    activeBridge = std::move(bridge);
}

void stop() noexcept {
    std::shared_ptr<Bridge> old;
    {
        std::lock_guard lock(activeBridgeMutex);
        old = std::move(activeBridge);
    }
    if (old) old->clearSessions();
}

std::size_t closePeers(std::span<void const* const> peers) noexcept {
    auto bridge = currentBridge();
    return bridge ? bridge->closePeers(peers) : 0;
}

bool isBridged(void const* peer) noexcept {
    auto bridge = currentBridge();
    return bridge && bridge->isBridged(peer);
}

Language language(void const* peer) noexcept {
    auto bridge = currentBridge();
    return bridge ? bridge->language(peer) : Language::English;
}

bool hasFailed(void const* peer) noexcept {
    auto bridge = currentBridge();
    return bridge && bridge->hasFailed(peer);
}

OutgoingResult processOutgoing(void const* peer, std::string_view data) noexcept {
    auto bridge = currentBridge();
    return bridge ? bridge->processOutgoing(peer, data) : OutgoingResult{};
}

IncomingResult processIncoming(void const* peer, std::string& data) noexcept {
    auto bridge = currentBridge();
    return bridge ? bridge->processIncoming(peer, data) : IncomingResult{};
}

bool takeInjectedIncoming(void const* peer, std::string& out) noexcept {
    auto bridge = currentBridge();
    return bridge ? bridge->takeInjectedIncoming(peer, out) : false;
}

} // namespace verweave::network
