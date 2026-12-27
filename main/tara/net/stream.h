// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// A connection to a server, encrypted or not. One task may read while others write.
#pragma once
#include <mutex>
#include <string>
#include <string_view>

typedef struct esp_tls esp_tls_t;

class Stream {
public:
    // Longer than a dropout of Wi-Fi, shorter than what the microphone keeps in stock (AssistantAudio)
    static constexpr int WRITE_TIMEOUT_MS = 4000;

    Stream() = default;
    ~Stream();
    Stream(const Stream&)            = delete;
    Stream& operator=(const Stream&) = delete;

    bool open(const std::string& host, int port, bool secure);  // up to ten seconds, once per object
    // Waits until everything is handed over. If nothing moves for too long, the connection ends.
    bool write(std::string_view data);
    // Waits for data. 0 or less: the connection has ended
    int read(char* data, size_t size);
    void shut();  // wakes up read(), nothing goes through any more

private:
    esp_tls_t* tls_ = nullptr;
    int socket_     = -1;
    // The TLS library does not allow reading and writing at the same moment. The socket never blocks, so the lock is only
    // held for moments, and the waiting happens without it.
    std::mutex busy_;
    std::mutex writing_;  // keeps the messages of several tasks apart

    enum class Wait { None, Readable, Writable };
    Wait reason(int result) const;
    bool wait(Wait what, int timeoutMs) const;
};
