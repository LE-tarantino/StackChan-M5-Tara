// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#include "ws_protocol.h"
#include <algorithm>
#include <cctype>
#include <charconv>

namespace ws {

bool parseUrl(std::string_view text, Url& url)
{
    if (text.starts_with("wss://")) {
        url.secure = true;
        text.remove_prefix(6);
    } else if (text.starts_with("ws://")) {
        url.secure = false;
        text.remove_prefix(5);
    } else {
        return false;
    }
    const size_t slash = std::min(text.find_first_of("/?"), text.size());
    url.path           = text.substr(slash);
    if (!url.path.starts_with('/')) url.path.insert(0, "/");
    std::string_view host = text.substr(0, slash);
    url.port              = url.secure ? 443 : 80;
    if (const size_t colon = host.rfind(':'); colon != std::string_view::npos) {
        const std::string_view port = host.substr(colon + 1);
        const auto result           = std::from_chars(port.data(), port.data() + port.size(), url.port);
        if (result.ec != std::errc() || result.ptr != port.data() + port.size() || url.port < 1 || url.port > 65535) return false;
        host = host.substr(0, colon);
    }
    url.host = host;
    return !url.host.empty();
}

static std::string base64(const Random& data)
{
    static const char* const DIGITS = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    uint32_t bits = 0;
    int count     = 0;
    for (const uint8_t byte : data) {
        bits = bits << 8 | byte;
        for (count += 8; count >= 6; count -= 6) out += DIGITS[bits >> (count - 6) & 63];
    }
    if (count) out += DIGITS[bits << (6 - count) & 63];
    while (out.size() % 4) out += '=';
    return out;
}

std::string upgradeRequest(const Url& url, const Headers& headers, const Random& key)
{
    const bool usualPort = url.port == (url.secure ? 443 : 80);
    std::string text     = "GET " + url.path + " HTTP/1.1\r\nHost: " + url.host + (usualPort ? "" : ":" + std::to_string(url.port)) +
                       "\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Version: 13\r\nSec-WebSocket-Key: " +
                       base64(key) + "\r\n";
    for (const auto& [name, value] : headers) text += name + ": " + value + "\r\n";
    return text + "\r\n";
}

Upgrade readUpgrade(std::string& received)
{
    constexpr size_t MAX_ANSWER = 8192;
    const size_t end            = received.find("\r\n\r\n");
    if (end == std::string::npos) return received.size() > MAX_ANSWER ? Upgrade::Refused : Upgrade::Incomplete;
    if (!received.starts_with("HTTP/1.1 101")) return Upgrade::Refused;
    received.erase(0, end + 4);
    return Upgrade::Accepted;
}

std::string frame(Opcode opcode, std::string_view payload, const Mask& mask)
{
    std::string out;
    out.reserve(payload.size() + 14);
    out += static_cast<char>(0x80 | static_cast<uint8_t>(opcode));
    // The length in 7 bits, or a mark there and the length in the 2 or 8 bytes behind it
    const uint64_t size = payload.size();
    const int extra     = size < 126 ? 0 : size < 65536 ? 2 : 8;
    out += static_cast<char>(0x80 | (extra == 0 ? size : extra == 2 ? 126 : 127));
    for (int i = extra - 1; i >= 0; i--) out += static_cast<char>(size >> (8 * i));
    for (const uint8_t byte : mask) out += static_cast<char>(byte);
    for (size_t i = 0; i < payload.size(); i++) out += static_cast<char>(payload[i] ^ mask[i & 3]);
    return out;
}

Reader::Head Reader::readHead()
{
    const auto byte = [this](size_t i) { return static_cast<uint8_t>(head_[i]); };
    if (head_.size() < 2) return Head::Incomplete;
    // Bits of extensions nobody has agreed on, and a server must not mask
    if (byte(0) & 0x70 || byte(1) & 0x80) return Head::Invalid;
    const int extra = byte(1) == 126 ? 2 : byte(1) == 127 ? 8 : 0;
    if (head_.size() < 2u + extra) return Head::Incomplete;
    left_ = extra ? 0 : byte(1);
    for (int i = 0; i < extra; i++) left_ = left_ << 8 | byte(2 + i);

    last_   = byte(0) & 0x80;
    opcode_ = static_cast<Opcode>(byte(0) & 0x0F);
    switch (opcode_) {
        case Opcode::Text:
        case Opcode::Binary:
            if (open_) return Head::Invalid;
            open_ = true;
            text_ = opcode_ == Opcode::Text;
            message_.clear();
            break;
        case Opcode::Continuation:
            if (!open_) return Head::Invalid;
            break;
        case Opcode::Close:
        case Opcode::Ping:
        case Opcode::Pong:
            control_.clear();
            return last_ && left_ < 126 ? Head::Complete : Head::Invalid;
        default: return Head::Invalid;
    }
    if (left_ > MAX_MESSAGE - message_.size()) return Head::Invalid;
    return Head::Complete;
}

bool Reader::feed(std::string_view data)
{
    while (true) {
        if (!inPayload_) {
            // Byte by byte, a head has ten at most
            Head head = Head::Incomplete;
            while (head == Head::Incomplete) {
                if (data.empty()) return true;
                head_ += data.front();
                data.remove_prefix(1);
                head = readHead();
            }
            if (head == Head::Invalid) return false;
            head_.clear();
            inPayload_ = true;
        }
        std::string& target         = opcode_ >= Opcode::Close ? control_ : message_;
        const std::string_view part = data.substr(0, left_);
        target += part;
        left_ -= part.size();
        data.remove_prefix(part.size());
        if (left_) return true;
        inPayload_ = false;
        endOfFrame();
    }
}

void Reader::endOfFrame()
{
    if (opcode_ >= Opcode::Close) {
        if (onControl) onControl(opcode_, control_);
    } else if (last_) {
        open_ = false;
        if (text_ && onText) onText(message_);
        // One long message must not keep its memory forever
        if (message_.capacity() > 65536) message_ = {};
    }
}

}  // namespace ws
