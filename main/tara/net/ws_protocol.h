// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// The WebSocket protocol (RFC 6455) from the side of the client, without the network.
#pragma once
#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ws {

struct Url {
    bool secure = false;
    std::string host, path;
    int port = 0;
};
// ws:// or wss://, false if there is no usable host or port
bool parseUrl(std::string_view text, Url& url);

using Headers = std::vector<std::pair<std::string, std::string>>;
using Random  = std::array<uint8_t, 16>;
std::string upgradeRequest(const Url& url, const Headers& headers, const Random& key);

enum class Upgrade { Incomplete, Accepted, Refused };
// received: everything so far. If it is accepted, the answer is removed and the frames behind it stay.
Upgrade readUpgrade(std::string& received);

enum class Opcode : uint8_t { Continuation = 0, Text = 1, Binary = 2, Close = 8, Ping = 9, Pong = 10 };
using Mask = std::array<uint8_t, 4>;
std::string frame(Opcode opcode, std::string_view payload, const Mask& mask);

// Puts the messages together again, no matter how the network cuts them
class Reader {
public:
    static constexpr size_t MAX_MESSAGE = 1024 * 1024;

    std::function<void(std::string_view)> onText;  // binary messages are skipped, nobody here uses them
    std::function<void(Opcode, std::string_view)> onControl;

    // false: this is no valid WebSocket, the connection has to end
    bool feed(std::string_view data);

private:
    std::string head_;     // of the frame that is just arriving
    std::string message_;  // of all frames so far
    std::string control_;  // may come between the frames of a message
    uint64_t left_ = 0;    // payload still missing
    bool inPayload_ = false, last_ = false, open_ = false, text_ = false;
    Opcode opcode_ = Opcode::Text;

    enum class Head { Incomplete, Complete, Invalid };
    Head readHead();
    void endOfFrame();
};

}  // namespace ws
