#include "network/HttpProbe.h"

#include "network/ServerProtocol.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <winhttp.h>

#include <chrono>
#include <string>

namespace verweave::network {
namespace {

std::wstring widen(std::string const& text) {
    if (text.empty()) return {};
    int const size = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    std::wstring wide(static_cast<std::size_t>(size), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), wide.data(), size);
    return wide;
}

struct Handle {
    HINTERNET value = nullptr;
    ~Handle() {
        if (value) WinHttpCloseHandle(value);
    }
};

std::string lastError(char const* step) { return std::string(step) + " failed (" + std::to_string(GetLastError()) + ")"; }

constexpr std::size_t maxBody = 4096;

} // namespace

HttpProbeResult httpGet(
    std::string const& host,
    int port,
    bool https,
    std::string const& pathAndQuery,
    int timeoutMs
) noexcept {
    HttpProbeResult result;
    auto const started = std::chrono::steady_clock::now();
    auto finish = [&] {
        result.elapsedMs =
            std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - started).count();
        return result;
    };
    try {
        Handle session{WinHttpOpen(
            L"Verweave/" VERWEAVE_VERSION,
            WINHTTP_ACCESS_TYPE_NO_PROXY,
            WINHTTP_NO_PROXY_NAME,
            WINHTTP_NO_PROXY_BYPASS,
            0
        )};
        if (!session.value) {
            result.error = lastError("WinHttpOpen");
            return finish();
        }
        WinHttpSetTimeouts(session.value, timeoutMs, timeoutMs, timeoutMs, timeoutMs);

        Handle connection{WinHttpConnect(session.value, widen(urlHost(host)).c_str(), static_cast<INTERNET_PORT>(port), 0)};
        if (!connection.value) {
            result.error = lastError("WinHttpConnect");
            return finish();
        }
        Handle request{WinHttpOpenRequest(
            connection.value,
            L"GET",
            widen(pathAndQuery).c_str(),
            nullptr,
            WINHTTP_NO_REFERER,
            WINHTTP_DEFAULT_ACCEPT_TYPES,
            https ? WINHTTP_FLAG_SECURE : 0
        )};
        if (!request.value) {
            result.error = lastError("WinHttpOpenRequest");
            return finish();
        }
        // Ask only the server the player chose. Following a redirect would let a server send this
        // request to any host the player's computer can reach, including the local network.
        DWORD disabled = WINHTTP_DISABLE_REDIRECTS;
        if (!WinHttpSetOption(request.value, WINHTTP_OPTION_DISABLE_FEATURE, &disabled, sizeof(disabled))) {
            result.error = lastError("WinHttpSetOption");
            return finish();
        }
        if (!WinHttpSendRequest(request.value, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0)) {
            result.error = lastError("WinHttpSendRequest");
            return finish();
        }
        if (!WinHttpReceiveResponse(request.value, nullptr)) {
            result.error = lastError("WinHttpReceiveResponse");
            return finish();
        }
        DWORD status = 0;
        DWORD statusSize = sizeof(status);
        WinHttpQueryHeaders(
            request.value,
            WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
            WINHTTP_HEADER_NAME_BY_INDEX,
            &status,
            &statusSize,
            WINHTTP_NO_HEADER_INDEX
        );
        result.ok = true;
        result.status = status;

        while (result.body.size() < maxBody) {
            DWORD available = 0;
            if (!WinHttpQueryDataAvailable(request.value, &available) || available == 0) break;
            std::string chunk(available, '\0');
            DWORD read = 0;
            if (!WinHttpReadData(request.value, chunk.data(), available, &read) || read == 0) break;
            chunk.resize(read);
            result.body += chunk;
        }
        if (result.body.size() > maxBody) result.body.resize(maxBody);
    } catch (...) {
        result.error = "unexpected exception";
    }
    return finish();
}

} // namespace verweave::network
