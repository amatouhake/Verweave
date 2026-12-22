#include "network/VersionBridge.h"

#include "network/PacketFrame.h"
#include "verweave/Translator.h"

#include <atomic>
#include <deque>
#include <memory>
#include <mutex>
#include <optional>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace verweave::network {
namespace {

constexpr int requestNetworkSettingsPacket = 193;
constexpr int loginPacket = 1;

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
};

std::mutex sessionsMutex;
std::unordered_map<void const*, std::shared_ptr<Session>> sessions;
app::Config activeConfig;
std::atomic<bool> running{false};
LogSink activeLog;
std::atomic<unsigned> errorLogCount{0};

void logInfo(std::string const& message) noexcept {
    try {
        if (activeLog.info) activeLog.info(message);
    } catch (...) {}
}

void logWarn(std::string const& message) noexcept {
    try {
        if (activeLog.warn) activeLog.warn(message);
    } catch (...) {}
}

void logErrorBounded(std::string const& message) noexcept {
    if (errorLogCount.fetch_add(1) >= 50) return;
    try {
        if (activeLog.error) activeLog.error(message);
    } catch (...) {}
}

std::string packetLabel(int packetId) {
    if (auto name = engine::packetName(packetId)) return *name + " (" + std::to_string(packetId) + ")";
    return "packet " + std::to_string(packetId);
}

std::shared_ptr<Session> findSession(void const* peer) {
    std::lock_guard lock(sessionsMutex);
    if (auto it = sessions.find(peer); it != sessions.end()) return it->second;
    return nullptr;
}

bool shouldLogPacket(Session& session, int packetId, bool incoming) {
    std::lock_guard lock(session.packetLogMutex);
    auto& seen = incoming ? session.loggedClientbound : session.loggedServerbound;
    return seen.insert(packetId).second;
}

void logPacketOnce(Session& session, int packetId, bool incoming, char const* outcome) {
    if (!activeConfig.logPackets || !shouldLogPacket(session, packetId, incoming)) return;
    logInfo(
        std::string(incoming ? "clientbound " : "serverbound ") + packetLabel(packetId) + " " + outcome
        + " while translating " + std::to_string(session.clientWireProtocol) + " <-> "
        + std::to_string(session.targetWireProtocol)
    );
}

std::shared_ptr<Session> createSession(std::int32_t announcedClientProtocol) {
    if (!app::bridgesToTarget(activeConfig)) return nullptr;
    if (announcedClientProtocol == activeConfig.targetProtocol) return nullptr;

    auto const clientWire = engine::routeProtocolVersion(announcedClientProtocol);
    auto const targetWire = engine::routeProtocolVersion(activeConfig.targetProtocol);
    if (!clientWire) {
        logWarn("Verweave does not recognize client protocol " + std::to_string(announcedClientProtocol));
        return nullptr;
    }
    if (!targetWire) {
        logWarn("Verweave does not recognize target protocol " + std::to_string(activeConfig.targetProtocol));
        return nullptr;
    }

    auto session = std::make_shared<Session>();
    session->announcedClientProtocol = announcedClientProtocol;
    session->announcedTargetProtocol = activeConfig.targetProtocol;
    session->clientWireProtocol = *clientWire;
    session->targetWireProtocol = *targetWire;

    if (*clientWire != *targetWire) {
        try {
            session->serverbound = std::make_unique<engine::Translator>(*clientWire, *targetWire);
            session->clientbound = std::make_unique<engine::Translator>(*targetWire, *clientWire);
        } catch (std::exception const& error) {
            logWarn(std::string("Could not create the protocol translator: ") + error.what());
            return nullptr;
        }
    }

    logInfo(
        "Bridging protocol " + std::to_string(announcedClientProtocol) + " to "
        + std::to_string(activeConfig.targetProtocol) + " (wire " + std::to_string(*clientWire) + " -> "
        + std::to_string(*targetWire) + ")"
    );
    return session;
}

std::shared_ptr<Session> sessionForHandshake(void const* peer, PacketFrame const& frame) {
    if (frame.packetId != requestNetworkSettingsPacket) return findSession(peer);
    auto const announced = readBigEndianInt32(frame.payload);
    if (!announced) return nullptr;
    auto session = createSession(*announced);
    if (!session) return nullptr;

    std::lock_guard lock(sessionsMutex);
    auto [it, inserted] = sessions.insert_or_assign(peer, session);
    return it->second;
}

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

OutgoingResult processOutgoingUnsafe(void const* peer, std::string_view data) {
    OutgoingResult result;
    if (!running.load() || !app::bridgesToTarget(activeConfig)) return result;
    auto const frame = parsePacketFrame(data);
    if (!frame) return result;

    auto session = sessionForHandshake(peer, *frame);
    if (!session) return result;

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
        logErrorBounded(
            "Could not translate serverbound " + packetLabel(frame->packetId) + ": " + translated.error
            + "; the packet was dropped"
        );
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
    result.data = replaceFramePayload(data, *frame, translated.payload);
    return result;
}

IncomingResult processIncomingUnsafe(void const* peer, std::string& data) {
    IncomingResult result;
    if (!running.load() || !app::bridgesToTarget(activeConfig)) return result;
    auto session = findSession(peer);
    if (!session || !session->clientbound) return result;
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
        logErrorBounded(
            "Could not translate clientbound " + packetLabel(frame->packetId) + ": " + translated.error
            + "; the packet was dropped"
        );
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
    data = replaceFramePayload(data, *frame, translated.payload);
    result.kind = IncomingResult::Kind::Replace;
    return result;
}

} // namespace

void start(app::Config const& config, LogSink log) {
    activeConfig = config;
    activeLog = std::move(log);
    running.store(app::bridgesToTarget(activeConfig));
    if (!app::bridgesToTarget(activeConfig)) return;
    auto const targetWire = engine::routeProtocolVersion(activeConfig.targetProtocol);
    if (!targetWire) {
        logWarn(
            "Target protocol " + std::to_string(activeConfig.targetProtocol)
            + " is not supported; packets pass through unchanged"
        );
    }
}

void stop() noexcept {
    running.store(false);
    clearSessions();
    activeLog = {};
}

void clearSessions() noexcept {
    try {
        std::lock_guard lock(sessionsMutex);
        sessions.clear();
    } catch (...) {}
}

OutgoingResult processOutgoing(void const* peer, std::string_view data) noexcept {
    try {
        return processOutgoingUnsafe(peer, data);
    } catch (...) {
        logErrorBounded("Verweave outgoing packet processing failed; the packet passed through");
        return {};
    }
}

IncomingResult processIncoming(void const* peer, std::string& data) noexcept {
    try {
        return processIncomingUnsafe(peer, data);
    } catch (...) {
        logErrorBounded("Verweave incoming packet processing failed; the packet passed through");
        return {};
    }
}

bool takeInjectedIncoming(void const* peer, std::string& out) noexcept {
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

} // namespace verweave::network
