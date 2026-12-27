// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#include "http.h"
#include <algorithm>
#include <cctype>
#include <esp_crt_bundle.h>
#include <esp_http_client.h>
#include <esp_log.h>

#ifndef CONFIG_MBEDTLS_CERTIFICATE_BUNDLE_CROSS_SIGNED_VERIFY
#error "OpenAI cannot be reached without CONFIG_MBEDTLS_CERTIFICATE_BUNDLE_CROSS_SIGNED_VERIFY. Turn it on in menuconfig, or delete sdkconfig and build again."
#endif

static const char* TAG = "tara-http";

void HttpClient::close()
{
    if (client_) esp_http_client_cleanup(client_);
    client_ = nullptr;
}

HttpReply HttpClient::once(const char* method, const std::string& url, const HttpHeaders& headers,
                           const std::string& body, int timeoutMs, size_t maxBody)
{
    HttpReply reply;
    if (!client_) {
        esp_http_client_config_t config = {};
        config.url                      = url.c_str();
        config.timeout_ms               = timeoutMs;
        config.crt_bundle_attach        = esp_crt_bundle_attach;
        config.buffer_size              = 4096;  // some servers send long response headers
        config.buffer_size_tx           = 2048;  // long keys in the headers
        config.keep_alive_enable        = true;
        config.disable_auto_redirect    = true;
        client_                         = esp_http_client_init(&config);
        if (!client_) return reply;
    } else {
        esp_http_client_set_url(client_, url.c_str());
        esp_http_client_set_timeout_ms(client_, timeoutMs);
    }
    std::string verb = method;
    esp_http_client_set_method(client_, verb == "POST"     ? HTTP_METHOD_POST
                                        : verb == "DELETE" ? HTTP_METHOD_DELETE
                                                           : HTTP_METHOD_GET);
    for (const auto& [key, value] : headers) esp_http_client_set_header(client_, key.c_str(), value.c_str());

    if (esp_err_t err = esp_http_client_open(client_, body.size()); err != ESP_OK) {
        ESP_LOGW(TAG, "%s: keine Verbindung, %s, errno %d", method, esp_err_to_name(err), esp_http_client_get_errno(client_));
        return reply;
    }
    size_t sent = 0;
    while (sent < body.size()) {
        int n = esp_http_client_write(client_, body.data() + sent, body.size() - sent);
        if (n <= 0) {
            reply.status = HttpReply::BROKEN;
            return reply;
        }
        sent += n;
    }
    int64_t length = esp_http_client_fetch_headers(client_);
    if (length < 0) {
        reply.status = length == -ESP_ERR_HTTP_EAGAIN ? HttpReply::TIMEOUT : HttpReply::BROKEN;
        return reply;
    }
    if (length > static_cast<int64_t>(maxBody)) {
        reply.status = HttpReply::BROKEN;
        return reply;
    }
    if (length > 0) reply.body.reserve(length);
    char chunk[1024];
    while (true) {
        int n = esp_http_client_read(client_, chunk, sizeof(chunk));
        if (n == 0 && esp_http_client_is_complete_data_received(client_)) break;
        if (n <= 0 || reply.body.size() + n > maxBody) {
            reply.status = n == -ESP_ERR_HTTP_EAGAIN ? HttpReply::TIMEOUT : HttpReply::BROKEN;
            reply.body.clear();
            return reply;
        }
        reply.body.append(chunk, n);
    }
    reply.status = esp_http_client_get_status_code(client_);
    return reply;
}

HttpReply HttpClient::request(const char* method, const std::string& url, const HttpHeaders& headers,
                              const std::string& body, int timeoutMs, bool keepAlive, size_t maxBody)
{
    const bool reused = client_ != nullptr;
    HttpReply reply   = once(method, url, headers, body, timeoutMs, maxBody);
    if (reply.status < 0) {
        close();
        // A connection kept open may be dead by now: try once with a new one. Not after a timeout, and not if a
        // command may already have arrived.
        const bool safe = reply.status == HttpReply::NO_CONNECTION || std::string(method) == "GET";
        if (reused && safe && reply.status != HttpReply::TIMEOUT) reply = once(method, url, headers, body, timeoutMs, maxBody);
        if (reply.status < 0) {
            ESP_LOGW(TAG, "%s: Fehler %d", method, reply.status);
            close();
        }
    }
    if (!keepAlive) close();
    return reply;
}

std::string urlEncodePath(const std::string& text)
{
    static const char hex[] = "0123456789ABCDEF";
    std::string out;
    for (unsigned char c : text) {
        if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~' || c == '/') {
            out += static_cast<char>(c);
        } else {
            out += '%';
            out += hex[c >> 4];
            out += hex[c & 15];
        }
    }
    return out;
}
