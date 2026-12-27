// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#include "web_socket.h"
#include "stream.h"
#include <esp_log.h>
#include <esp_random.h>
#include <freertos/FreeRTOS.h>
#include <freertos/event_groups.h>
#include <freertos/task.h>

static const char* TAG = "WebSocket";

static constexpr int ACCEPTED = BIT0, REFUSED = BIT1, FINISHED = BIT2;
static constexpr int ANSWER_MS = 10000;

struct WebSocket::Signals {
    EventGroupHandle_t handle = xEventGroupCreate();
    ~Signals() { vEventGroupDelete(handle); }
    void set(int bits) { xEventGroupSetBits(handle, bits); }
    int wait(int bits, TickType_t ticks) { return xEventGroupWaitBits(handle, bits, pdFALSE, pdFALSE, ticks); }
};

WebSocket::WebSocket(int priority) : priority_(priority), signals_(std::make_unique<Signals>())
{
}

WebSocket::~WebSocket()
{
    deleting_ = true;
    if (receiving_) {
        stream_->shut();
        signals_->wait(FINISHED, portMAX_DELAY);
    }
}

bool WebSocket::connect(const std::string& address, const ws::Headers& headers)
{
    ws::Url url;
    if (stream_ || !ws::parseUrl(address, url)) return false;
    stream_ = std::make_unique<Stream>();
    if (!stream_->open(url.host, url.port, url.secure)) return false;

    ws::Random key;
    esp_fill_random(key.data(), key.size());
    if (!stream_->write(ws::upgradeRequest(url, headers, key))) return false;

    auto task = [](void* param) {
        auto* self       = static_cast<WebSocket*>(param);
        Signals& signals = *self->signals_;
        self->receive();
        signals.set(FINISHED);  // from here on self may be gone
        vTaskDelete(nullptr);
    };
    receiving_ = xTaskCreate(task, "web_socket", 5120, this, priority_, nullptr) == pdPASS;
    if (!receiving_) return false;
    if (signals_->wait(ACCEPTED | REFUSED, pdMS_TO_TICKS(ANSWER_MS)) & ACCEPTED) return true;
    ESP_LOGW(TAG, "The server did not accept the connection");
    deleting_ = true;  // reports nothing any more
    stream_->shut();
    return false;
}

void WebSocket::receive()
{
    ws::Reader reader;
    bool ended       = false;
    reader.onText    = [this](std::string_view text) { if (onText && !deleting_) onText(text); };
    reader.onControl = [&](ws::Opcode opcode, std::string_view payload) {
        if (opcode == ws::Opcode::Ping) sendFrame(ws::Opcode::Pong, payload);
        if (opcode == ws::Opcode::Pong && onPong && !deleting_) onPong();
        if (opcode == ws::Opcode::Close) ended = true;
    };

    std::string answer;  // until the server has accepted
    std::string buffer(1500, '\0');
    while (!ended) {
        const int got = stream_->read(buffer.data(), buffer.size());
        if (got <= 0) break;
        std::string_view data(buffer.data(), got);
        if (!connected_) {
            answer += data;
            const ws::Upgrade result = ws::readUpgrade(answer);
            if (result == ws::Upgrade::Incomplete) continue;
            if (result == ws::Upgrade::Refused) break;
            connected_ = true;
            signals_->set(ACCEPTED);
            data = answer;
        }
        if (!reader.feed(data)) {
            ESP_LOGW(TAG, "Unreadable data");
            break;
        }
    }
    signals_->set(REFUSED);  // without effect after ACCEPTED, connect() asks for that first
    if (connected_.exchange(false) && !deleting_ && onClosed) onClosed();
}

bool WebSocket::sendFrame(ws::Opcode opcode, std::string_view payload)
{
    if (!connected_) return false;
    ws::Mask mask;
    esp_fill_random(mask.data(), mask.size());
    return stream_->write(ws::frame(opcode, payload, mask));
}

bool WebSocket::send(std::string_view text)
{
    return sendFrame(ws::Opcode::Text, text);
}

void WebSocket::ping()
{
    sendFrame(ws::Opcode::Ping, {});
}

void WebSocket::close()
{
    sendFrame(ws::Opcode::Close, {});
}
