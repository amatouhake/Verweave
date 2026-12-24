#include "network/Messages.h"

#include <cstddef>
#include <optional>

namespace verweave::network {
namespace {

std::optional<std::string_view> takeLengthPrefixed(std::string_view& data) {
    if (data.size() < 4) return std::nullopt;
    std::uint32_t length = 0;
    for (std::size_t i = 0; i < 4; ++i) length |= static_cast<std::uint32_t>(static_cast<std::uint8_t>(data[i])) << (8 * i);
    data.remove_prefix(4);
    if (length > data.size()) return std::nullopt;
    auto const taken = data.substr(0, length);
    data.remove_prefix(length);
    return taken;
}

bool skipVarUInt32(std::string_view& data) {
    for (std::size_t i = 0; i < 5 && i < data.size(); ++i) {
        if ((static_cast<std::uint8_t>(data[i]) & 0x80u) == 0) {
            data.remove_prefix(i + 1);
            return true;
        }
    }
    return false;
}

// Base64 with the URL alphabet and no padding, as tokens use it. Stops at the first other character.
std::string decodeBase64Url(std::string_view text) {
    std::string out;
    out.reserve(text.size() / 4 * 3 + 3);
    std::uint32_t bits = 0;
    unsigned count = 0;
    for (char const c : text) {
        std::uint32_t value = 0;
        if (c >= 'A' && c <= 'Z') value = static_cast<std::uint32_t>(c - 'A');
        else if (c >= 'a' && c <= 'z') value = static_cast<std::uint32_t>(c - 'a') + 26;
        else if (c >= '0' && c <= '9') value = static_cast<std::uint32_t>(c - '0') + 52;
        else if (c == '-' || c == '+') value = 62;
        else if (c == '_' || c == '/') value = 63;
        else break;
        bits = ((bits << 6) | value) & 0xffffffu;
        count += 6;
        if (count >= 8) {
            count -= 8;
            out.push_back(static_cast<char>((bits >> count) & 0xffu));
        }
    }
    return out;
}

// The value of a string property. The token also holds the whole skin, so it is searched rather
// than parsed.
std::string_view stringProperty(std::string_view json, std::string_view quotedName) {
    auto const isSpace = [](char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };
    auto at = json.find(quotedName);
    if (at == std::string_view::npos) return {};
    at += quotedName.size();
    while (at < json.size() && isSpace(json[at])) ++at;
    if (at >= json.size() || json[at] != ':') return {};
    ++at;
    while (at < json.size() && isSpace(json[at])) ++at;
    if (at >= json.size() || json[at] != '"') return {};
    ++at;
    auto const end = json.find('"', at);
    return end == std::string_view::npos ? std::string_view{} : json.substr(at, end - at);
}

} // namespace

Language languageFromCode(std::string_view code) {
    if (code == "ja" || code.starts_with("ja_") || code.starts_with("ja-")) return Language::Japanese;
    if (code == "zh_CN" || code == "zh-CN") return Language::SimplifiedChinese;
    if (code == "zh_TW" || code == "zh-TW") return Language::TraditionalChinese;
    return Language::English;
}

Language loginLanguage(std::string_view loginPayload) {
    // The protocol, then the connection request: its size, the identity chain and the client's token.
    if (loginPayload.size() < 4) return Language::English;
    auto rest = loginPayload.substr(4);
    if (!skipVarUInt32(rest) || !takeLengthPrefixed(rest)) return Language::English;
    auto const token = takeLengthPrefixed(rest);
    if (!token) return Language::English;
    // header.body.signature
    auto const bodyStart = token->find('.');
    if (bodyStart == std::string_view::npos) return Language::English;
    auto const body = decodeBase64Url(token->substr(bodyStart + 1));
    return languageFromCode(stringProperty(body, "\"LanguageCode\""));
}

std::string translationFailedMessage(Language language, std::int32_t clientProtocol, std::int32_t serverProtocol) {
    auto const client = std::to_string(clientProtocol);
    auto const server = std::to_string(serverProtocol);
    if (language == Language::Japanese) {
        return "Verweave がパケットを変換できなかったため、接続を閉じました（クライアントのプロトコル: " + client
             + "、サーバーのプロトコル: " + server + "）。詳しくは mods/Verweave/logs/verweave.log を見てください。";
    }
    if (language == Language::SimplifiedChinese) {
        return "Verweave 无法转换某个数据包，因此已断开连接（客户端协议：" + client + "，服务器协议：" + server
             + "）。详情请查看 mods/Verweave/logs/verweave.log。";
    }
    if (language == Language::TraditionalChinese) {
        return "Verweave 無法轉換某個封包，因此已中斷連線（用戶端通訊協定：" + client + "，伺服器通訊協定：" + server
             + "）。詳情請查看 mods/Verweave/logs/verweave.log。";
    }
    return "Verweave could not translate a packet between this client (protocol " + client + ") and the server (protocol "
         + server + "), so it closed the connection. Details are in mods/Verweave/logs/verweave.log.";
}

std::string unsignedChatMessage(Language language) {
    if (language == Language::Japanese) {
        return "Verweave: このワールドでは、あなたのチャットはほかのプレイヤーに見えません。26.70 のチャットに必要な署名を、"
               "このバージョンのゲームでは付けられないためです。/tell <プレイヤー名> <メッセージ> は使えます。";
    }
    if (language == Language::SimplifiedChinese) {
        return "Verweave：此世界中的其他玩家看不到你的聊天消息，因为当前游戏版本无法为消息添加 26.70 聊天所需的签名。"
               "你仍然可以使用 /tell <玩家> <消息>。";
    }
    if (language == Language::TraditionalChinese) {
        return "Verweave：這個世界的其他玩家看不到你的聊天訊息，因為目前的遊戲版本無法為訊息加上 26.70 聊天所需的簽章。"
               "你仍然可以使用 /tell <玩家> <訊息>。";
    }
    return "Verweave: players in this world cannot see your chat, because this game version cannot sign it the way "
           "26.70 does. You can still use /tell <player> <message>.";
}

std::string turnedOffMessage(Language language) {
    if (language == Language::Japanese) {
        return "このサーバーの Verweave がオフになりました。ゲームのバージョンがサーバーと違うため、接続を閉じました。";
    }
    if (language == Language::SimplifiedChinese) {
        return "此服务器已关闭 Verweave。由于你的游戏版本与服务器不同，连接已断开。";
    }
    if (language == Language::TraditionalChinese) {
        return "此伺服器已關閉 Verweave。由於你的遊戲版本與伺服器不同，連線已中斷。";
    }
    return "Verweave was turned off on this server, and your game is on another version.";
}

} // namespace verweave::network
