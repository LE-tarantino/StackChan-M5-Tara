// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// A WebSocket to a server. The callbacks run in a task of its own.
#pragma once
#include "ws_protocol.h"
#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <string_view>

class Stream;

class WebSocket {
public:
    // Set these before connect()
    std::function<void(std::string_view)> onText;
    std::function<void()> onPong;
    std::function<void()> onClosed;  // by the server or the network, once. Not when the object is deleted.

    // priority of the receiving task
    explicit WebSocket(int priority = 2);
    // Waits for a callback that is still running, so never delete it in one of them
    ~WebSocket();
    WebSocket(const WebSocket&)            = delete;
    WebSocket& operator=(const WebSocket&) = delete;

    bool connect(const std::string& url, const ws::Headers& headers = {});  // blocks, once per object
    bool connected() const { return connected_; }
    bool send(std::string_view text);
    void ping();
    void close();  // says goodbye, the end is reported when the server has answered

private:
    struct Signals;
    const int priority_;
    std::unique_ptr<Signals> signals_;
    std::unique_ptr<Stream> stream_;
    std::atomic<bool> connected_{false}, deleting_{false};
    bool receiving_ = false;

    bool sendFrame(ws::Opcode opcode, std::string_view payload);
    void receive();
};
