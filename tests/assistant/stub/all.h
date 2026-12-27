// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#pragma once
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <vector>
#include <chrono>
#define ESP_LOGE(t, f, ...) printf("   E " f "\n", ##__VA_ARGS__)
#define ESP_LOGW(t, f, ...) printf("   W " f "\n", ##__VA_ARGS__)
#define ESP_LOGI(t, f, ...) printf("   I " f "\n", ##__VA_ARGS__)
using EventBits_t = int;
struct EG {
    std::mutex m;
    std::condition_variable c;
    int b = 0;
};
using EventGroupHandle_t = EG*;
#define BIT0              1
#define BIT1              2
#define BIT2              4
#define BIT3              8
#define pdFALSE           0
#define pdTRUE            1
#define pdPASS            1
#define portMAX_DELAY     0xffffffffu
#define pdMS_TO_TICKS(x)  (x)
#define MALLOC_CAP_SPIRAM 0
inline EG* xEventGroupCreate()
{
    return new EG;
}
inline void vEventGroupDelete(EG*)
{
}
inline int xEventGroupGetBits(EG* e)
{
    std::lock_guard l(e->m);
    return e->b;
}
inline void xEventGroupSetBits(EG* e, int b)
{
    std::lock_guard l(e->m);
    e->b |= b;
    e->c.notify_all();
}
inline void xEventGroupClearBits(EG* e, int b)
{
    std::lock_guard l(e->m);
    e->b &= ~b;
}
inline int xEventGroupWaitBits(EG* e, int b, int, int, uint32_t t)
{
    std::unique_lock l(e->m);
    e->c.wait_for(l, std::chrono::milliseconds(t == portMAX_DELAY ? 100000 : t), [&] { return e->b & b; });
    return e->b;
}
inline void vTaskDelay(int ms)
{
    std::this_thread::sleep_for(std::chrono::milliseconds(ms));
}
using TaskHandle_t = void*;
inline void vTaskPrioritySet(void*, int)
{
}
inline void vTaskDeleteWithCaps(void*)
{
}
inline int xTaskCreatePinnedToCoreWithCaps(void (*f)(void*), const char*, int, void* a, int, TaskHandle_t*, int, int)
{
    std::thread(f, a).detach();
    return pdPASS;
}
inline int64_t esp_timer_get_time()
{
    return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch())
        .count();
}
// Sample rate converter: 16k to 24k by repetition
struct esp_ae_rate_cvt_cfg_t {
    uint32_t src_rate, dest_rate;
    uint8_t channel, bits_per_sample, complexity;
    int perf_type;
};
#define ESP_AE_RATE_CVT_PERF_TYPE_SPEED 0
#define ESP_AE_ERR_OK                   0
inline int esp_ae_rate_cvt_open(void*, void** h)
{
    *h = (void*)1;
    return 0;
}
inline void esp_ae_rate_cvt_close(void*)
{
}
inline void esp_ae_rate_cvt_reset(void*)
{
}
inline int esp_ae_rate_cvt_get_max_out_sample_num(void*, uint32_t n, uint32_t* o)
{
    *o = n * 3 / 2 + 8;
    return 0;
}
inline int esp_ae_rate_cvt_process(void*, void*, uint32_t n, void*, uint32_t* o)
{
    *o = n * 3 / 2;
    return 0;
}
inline int mbedtls_base64_encode(unsigned char* d, size_t, size_t* o, const unsigned char* s, size_t n)
{
    static const char* T = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    size_t w             = 0;
    for (size_t i = 0; i < n; i += 3) {
        int v  = s[i] << 16 | (i + 1 < n ? s[i + 1] << 8 : 0) | (i + 2 < n ? s[i + 2] : 0);
        d[w++] = T[v >> 18];
        d[w++] = T[v >> 12 & 63];
        d[w++] = i + 1 < n ? T[v >> 6 & 63] : '=';
        d[w++] = i + 2 < n ? T[v & 63] : '=';
    }
    *o = w;
    return 0;
}
inline int mbedtls_base64_decode(unsigned char* d, size_t cap, size_t* o, const unsigned char* s, size_t n)
{
    size_t w = 0;
    int v = 0, b = 0;
    for (size_t i = 0; i < n && s[i] != '='; i++) {
        int c = s[i];
        int x = c >= 'a' ? c - 71 : c >= 'A' ? c - 65 : c >= '0' ? c + 4 : c == '+' ? 62 : 63;
        v     = v << 6 | x;
        b += 6;
        if (b >= 8) {
            b -= 8;
            if (w >= cap) return -1;
            d[w++] = v >> b;
        }
    }
    *o = w;
    return 0;
}

class WebSocket {  // the other end, in the same process
public:
    std::function<void(std::string_view)> onText;
    std::function<void()> onPong, onClosed;
    static inline std::function<bool(WebSocket*, const std::string&)> onConnect;
    static inline std::function<void(WebSocket*, const std::string&)> onSend;
    static inline std::atomic<WebSocket*> cur{nullptr};
    static inline std::atomic<int> inflight{0};
    static inline std::atomic<bool> silent{false};

    explicit WebSocket(int = 2)
    {
    }
    ~WebSocket()
    {
        WebSocket* me = this;
        cur.compare_exchange_strong(me, nullptr);
        while (inflight) vTaskDelay(1);
    }  // as in the original: waits for the receiving task
    bool connected() const
    {
        return up;
    }
    bool connect(const std::string& u, const std::vector<std::pair<std::string, std::string>>& = {})
    {
        up = onConnect(this, u);
        return up;
    }
    bool send(std::string_view s)
    {
        if (!up) return false;
        onSend(this, std::string(s));
        return true;
    }
    void close()
    {
        if (up.exchange(false) && onClosed) onClosed();
    }
    void ping()
    {
        if (!silent && onPong) onPong();
    }

private:
    std::atomic<bool> up{false};
};
