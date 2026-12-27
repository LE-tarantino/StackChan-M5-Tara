// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// The WebSocket protocol: address, request, frames in any pieces, and what is not allowed
#include "net/ws_protocol.h"
#include <iostream>

static int bad;
static void check(const char* name, bool ok)
{
    std::cout << (ok ? "ok     " : "FAILED ") << name << "\n";
    bad += !ok;
}

// As the server sends it, without a mask
static std::string server(int first, const std::string& payload)
{
    std::string f(1, static_cast<char>(first));
    const size_t n = payload.size();
    if (n < 126) {
        f += static_cast<char>(n);
    } else if (n < 65536) {
        f += {126, static_cast<char>(n >> 8), static_cast<char>(n)};
    } else {
        f += 127;
        for (int shift = 56; shift >= 0; shift -= 8) f += static_cast<char>(static_cast<uint64_t>(n) >> shift);
    }
    return f + payload;
}

int main()
{
    ws::Url u;
    check("wss", ws::parseUrl("wss://api.example.com/v1/realtime?model=x", u) && u.secure && u.host == "api.example.com" &&
                     u.port == 443 && u.path == "/v1/realtime?model=x");
    check("ws with a port", ws::parseUrl("ws://ha.local:8123", u) && !u.secure && u.host == "ha.local" && u.port == 8123 && u.path == "/");
    check("no usable address", !ws::parseUrl("http://x", u) && !ws::parseUrl("ws://", u) && !ws::parseUrl("ws://x:0", u) &&
                                   !ws::parseUrl("ws://x:70000/", u) && !ws::parseUrl("ws://x:a", u));

    ws::parseUrl("ws://ha.local:8123/api/websocket", u);
    const std::string request = ws::upgradeRequest(u, {{"Authorization", "Bearer k"}}, {'t', 'h', 'e', ' ', 's', 'a', 'm', 'p', 'l', 'e', ' ', 'n', 'o', 'n', 'c', 'e'});
    check("request", request.starts_with("GET /api/websocket HTTP/1.1\r\n") && request.ends_with("\r\n\r\n") &&
                         request.find("Host: ha.local:8123\r\n") != std::string::npos &&
                         request.find("Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n") != std::string::npos &&
                         request.find("Authorization: Bearer k\r\n") != std::string::npos);

    std::string in = "HTTP/1.1 101 Switching";
    check("answer incomplete", ws::readUpgrade(in) == ws::Upgrade::Incomplete);
    in += " Protocols\r\nUpgrade: websocket\r\n\r\n\x81\x01x";
    check("accepted, the first frame stays", ws::readUpgrade(in) == ws::Upgrade::Accepted && in == "\x81\x01x");
    in = "HTTP/1.1 401 Unauthorized\r\n\r\n";
    check("refused", ws::readUpgrade(in) == ws::Upgrade::Refused);

    const std::string sent = ws::frame(ws::Opcode::Text, "Hello", {0x37, 0xfa, 0x21, 0x3d});
    check("frame as in the RFC", sent == std::string("\x81\x85\x37\xfa\x21\x3d\x7f\x9f\x4d\x51\x58", 11));
    check("lengths", ws::frame(ws::Opcode::Text, std::string(126, 'a'), {}).size() == 126 + 8 &&
                         ws::frame(ws::Opcode::Text, std::string(65536, 'a'), {}).size() == 65536 + 14);

    std::string log;
    size_t longest = 0;
    ws::Reader reader;
    reader.onText = [&](std::string_view t) {
        longest = std::max(longest, t.size());
        log += "[" + std::string(t.substr(0, 20)) + "]";
    };
    reader.onControl = [&](ws::Opcode o, std::string_view t) { log += "<" + std::to_string(int(o)) + std::string(t) + ">"; };
    const std::string stream = server(0x81, "one") + server(0x01, "two ") + server(0x89, "ping") + server(0x80, "parts") +
                               server(0x82, "binary") + server(0x81, "") + server(0x81, std::string(70000, 'z')) + server(0x8A, "");
    const std::string expected = "[one]<9ping>[two parts][][zzzzzzzzzzzzzzzzzzzz]<10>";
    for (size_t piece : {size_t(1), size_t(7), stream.size()}) {
        log.clear();
        bool ok = true;
        for (size_t i = 0; i < stream.size(); i += piece) ok &= reader.feed(std::string_view(stream).substr(i, piece));
        check(("pieces of " + std::to_string(piece)).c_str(), ok && log == expected && longest == 70000);
    }
    auto refused = [](const std::string& data) { return !ws::Reader().feed(data); };
    check("not allowed", refused(server(0x80, "no beginning")) && refused(server(0x01, "a") + server(0x81, "b")) &&
                             refused(server(0x83, "x")) && refused(server(0xC1, "x")) && refused(server(0x09, "x")) &&
                             refused(server(0x89, std::string(126, 'x'))) && refused(ws::frame(ws::Opcode::Text, "masked", {})));
    check("too long", refused(std::string("\x81\x7f\0\0\0\0\xff\xff\xff\xff", 10)));
    std::cout << bad << " failed\n";
    return bad;
}
