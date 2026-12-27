// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#include "stream.h"
#include <cerrno>
#include <esp_crt_bundle.h>
#include <esp_log.h>
#include <esp_timer.h>
#include <esp_tls.h>
#include <fcntl.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <netinet/tcp.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <utility>

static const char* TAG = "Stream";

// The TLS session of the last connection. With it the server leaves out its certificate, and checking that takes this
// chip more than a second. If the server has forgotten it, the usual handshake follows.
namespace {
class LastSession {
public:
    esp_tls_client_session_t* take(const std::string& host)
    {
        std::lock_guard lock(mutex_);
        return host == host_ ? std::exchange(session_, nullptr) : nullptr;
    }
    void keep(const std::string& host, esp_tls_client_session_t* session)
    {
        std::lock_guard lock(mutex_);
        if (session_) esp_tls_free_client_session(session_);
        session_ = session;
        host_    = host;
    }

private:
    std::mutex mutex_;
    std::string host_;
    esp_tls_client_session_t* session_ = nullptr;
} lastSession;
}  // namespace

bool Stream::open(const std::string& host, int port, bool secure)
{
    tls_ = esp_tls_init();
    if (!tls_) return false;
    esp_tls_cfg_t config = {};
    config.timeout_ms    = 10000;
    config.is_plain_tcp  = !secure;
    if (secure) {
        config.crt_bundle_attach = esp_crt_bundle_attach;
        config.client_session    = lastSession.take(host);
    }
    const bool connected = esp_tls_conn_new_sync(host.c_str(), host.size(), port, &config, tls_) == 1;
    if (config.client_session) {
        ESP_LOGI(TAG, "The last session was offered again");
        esp_tls_free_client_session(config.client_session);
    }
    if (!connected) {
        esp_tls_error_handle_t error;
        const esp_err_t code = esp_tls_get_error_handle(tls_, &error) == ESP_OK ? error->last_error : ESP_FAIL;
        ESP_LOGW(TAG, "No connection to port %d: %s", port, esp_err_to_name(code));
        return false;
    }
    if (secure) lastSession.keep(host, esp_tls_get_client_session(tls_));

    int socket = -1;
    if (esp_tls_get_conn_sockfd(tls_, &socket) != ESP_OK || socket < 0) return false;
    const int flags = fcntl(socket, F_GETFL, 0);
    if (flags < 0 || fcntl(socket, F_SETFL, flags | O_NONBLOCK) < 0) return false;
    // The end of a message must not wait for the confirmation of its beginning
    const int on = 1;
    setsockopt(socket, IPPROTO_TCP, TCP_NODELAY, &on, sizeof(on));
    socket_ = socket;
    return true;
}

Stream::~Stream()
{
    std::lock_guard lock(busy_);
    if (tls_) esp_tls_conn_destroy(tls_);  // closes the socket, too
}

void Stream::shut()
{
    if (socket_ >= 0) shutdown(socket_, SHUT_RDWR);
}

// Why did the last call not get through?
Stream::Wait Stream::reason(int result) const
{
    if (result == ESP_TLS_ERR_SSL_WANT_READ) return Wait::Readable;
    if (result == ESP_TLS_ERR_SSL_WANT_WRITE) return Wait::Writable;
    return Wait::None;
}

bool Stream::wait(Wait what, int timeoutMs) const
{
    fd_set set;
    FD_ZERO(&set);
    FD_SET(socket_, &set);
    timeval limit = {.tv_sec = timeoutMs / 1000, .tv_usec = timeoutMs % 1000 * 1000};
    const bool in = what == Wait::Readable;
    return select(socket_ + 1, in ? &set : nullptr, in ? nullptr : &set, nullptr, timeoutMs < 0 ? nullptr : &limit) > 0;
}

bool Stream::write(std::string_view data)
{
    std::lock_guard whole(writing_);
    int64_t moved = esp_timer_get_time();
    while (!data.empty()) {
        int done;
        Wait why;
        {
            std::lock_guard lock(busy_);
            done = esp_tls_conn_write(tls_, data.data(), data.size());
            why  = reason(done);
            // Without encryption the socket itself answers
            if (done == -1 && (errno == EAGAIN || errno == EWOULDBLOCK)) why = Wait::Writable;
        }
        const int64_t now = esp_timer_get_time();
        if (done > 0) {
            data.remove_prefix(done);
            moved = now;
            continue;
        }
        const int left = WRITE_TIMEOUT_MS - static_cast<int>((now - moved) / 1000);
        if (why == Wait::None || left <= 0) {
            ESP_LOGW(TAG, "Sending failed: %d, %u bytes left", done, static_cast<unsigned>(data.size()));
            // Half a message is out, nothing can follow it. read() notices the end and reports it.
            shut();
            return false;
        }
        if (why == Wait::Writable) {
            wait(why, left);
        } else {
            vTaskDelay(pdMS_TO_TICKS(10));  // what is missing arrives in read()
        }
    }
    return true;
}

int Stream::read(char* data, size_t size)
{
    while (true) {
        int got;
        Wait why;
        {
            std::lock_guard lock(busy_);
            got = esp_tls_conn_read(tls_, data, size);
            why = reason(got);
            if (got == -1 && (errno == EAGAIN || errno == EWOULDBLOCK)) why = Wait::Readable;
        }
        if (got >= 0 || why == Wait::None) return got;
        wait(why, -1);
    }
}
