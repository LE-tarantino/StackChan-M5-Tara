// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// Small HTTP client based on esp_http_client. It blocks, so only use it from your own tasks.
#pragma once
#include <string>
#include <utility>
#include <vector>

typedef struct esp_http_client* esp_http_client_handle_t;

struct HttpReply {
    // HTTP status or one of the constants
    static constexpr int NO_CONNECTION = -1;  // nothing sent
    static constexpr int TIMEOUT       = -2;  // sent, but no answer in time
    static constexpr int BROKEN        = -3;  // connection broke during the answer
    int status = NO_CONNECTION;
    std::string body;
    bool ok() const { return status >= 200 && status < 300; }
};

using HttpHeaders = std::vector<std::pair<std::string, std::string>>;

class HttpClient {
public:
    HttpClient() = default;
    ~HttpClient() { close(); }
    HttpClient(const HttpClient&)            = delete;
    HttpClient& operator=(const HttpClient&) = delete;

    // Keeps the connection open for the next request if keepAlive is set
    HttpReply request(const char* method, const std::string& url, const HttpHeaders& headers = {},
                      const std::string& body = {}, int timeoutMs = 10000, bool keepAlive = false,
                      size_t maxBody = 512 * 1024);
    bool isOpen() const { return client_ != nullptr; }
    void close();

private:
    esp_http_client_handle_t client_ = nullptr;
    HttpReply once(const char* method, const std::string& url, const HttpHeaders& headers, const std::string& body,
                   int timeoutMs, size_t maxBody);
};

std::string urlEncodePath(const std::string& text);
