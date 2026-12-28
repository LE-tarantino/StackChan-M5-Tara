// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#pragma once
#include <cstdint>
#include <cstring>
#include <map>
#include <string>
#include <random>
typedef int esp_err_t;
enum { ESP_OK = 0, ESP_FAIL = -1, ESP_ERR_NOT_FOUND = 0x105, ESP_ERR_NVS_NOT_FOUND = 0x1102 };
inline const char* esp_err_to_name(int)
{
    return "err";
}
#define ESP_LOGE(t, ...) ((void)t)
#define ESP_LOGW(t, ...) ((void)t)
#include <random>
inline void esp_fill_random(void* p, size_t n)
{
    static std::mt19937 r(7);
    for (size_t i = 0; i < n; i++) ((uint8_t*)p)[i] = r();
}  // predictable on purpose
inline void bootloader_random_enable()
{
}
inline void bootloader_random_disable()
{
}
#include <chrono>
inline int64_t esp_timer_get_time()
{
    return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch())
               .count() *
           200;
}  // a PC is much faster
#define RTC_NOINIT_ATTR
inline void vTaskDelay(int)
{
}
inline void vTaskDelete(void*)
{
}
#include <thread>
enum { pdPASS = 1 };
inline int xTaskCreate(void (*f)(void*), const char*, int, void* a, int, void*)
{
    std::thread(f, a).detach();
    return pdPASS;
}
enum { ESP_RST_POWERON = 1, ESP_RST_SW = 3 };
inline int resetReason = 1;
inline int esp_reset_reason()
{
    return resetReason;
}
inline void (*shutdownHandler)() = nullptr;
inline int esp_register_shutdown_handler(void (*f)())
{
    shutdownHandler = f;
    return 0;
}
inline int nvsFail = 0;
typedef std::string* nvs_handle_t;
enum nvs_open_mode_t { NVS_READONLY, NVS_READWRITE, NVS_READWRITE_PURGE };
inline std::map<std::string, std::string> nvsData;
inline int nvs_open(const char* ns, int mode, nvs_handle_t* h)
{
    std::string p = std::string(ns) + "/";
    if (!mode) {
        auto i = nvsData.lower_bound(p);
        if (i == nvsData.end() || i->first.rfind(p, 0)) return ESP_ERR_NVS_NOT_FOUND;
    }
    *h = new std::string(p);
    return 0;
}
// The second partition is part of the same map, its namespaces begin with "apps:"
inline bool partitionMissing = false;
inline int nvs_open_from_partition(const char* partition, const char* ns, int mode, nvs_handle_t* h)
{
    if (partitionMissing) return ESP_ERR_NOT_FOUND;
    return nvs_open((std::string(partition) + ":" + ns).c_str(), mode, h);
}
inline int nvs_flash_init_partition(const char*)
{
    return partitionMissing ? ESP_ERR_NOT_FOUND : ESP_OK;
}
inline int nvs_flash_deinit_partition(const char*)
{
    return ESP_OK;
}
inline int nvs_flash_erase_partition(const char* partition)
{
    std::erase_if(nvsData, [&](auto& x) { return x.first.rfind(std::string(partition) + ":", 0) == 0; });
    return ESP_OK;
}
inline void nvs_close(nvs_handle_t h)
{
    delete h;
}
inline int nvs_commit(nvs_handle_t)
{
    return 0;
}
inline int nvs_erase_all(nvs_handle_t h)
{
    std::erase_if(nvsData, [&](auto& x) { return x.first.rfind(*h, 0) == 0; });
    return 0;
}
inline int nvs_erase_key(nvs_handle_t h, const char* k)
{
    return nvsData.erase(*h + k) ? 0 : ESP_ERR_NVS_NOT_FOUND;
}
inline int nvs_set_blob(nvs_handle_t h, const char* k, const void* d, size_t n)
{
    // n > 0: the n-th one and all after it fail, like a full storage or a power failure
    if (nvsFail == 1) return ESP_FAIL;
    if (nvsFail) nvsFail--;
    nvsData[*h + k] = std::string((const char*)d, n);
    return 0;
}
inline int nvs_get_blob(nvs_handle_t h, const char* k, void* d, size_t* n)
{
    auto i = nvsData.find(*h + k);
    if (i == nvsData.end()) return ESP_ERR_NVS_NOT_FOUND;
    if (d) memcpy(d, i->second.data(), i->second.size());
    *n = i->second.size();
    return 0;
}
inline int nvs_set_str(nvs_handle_t h, const char* k, const char* s)
{
    return nvs_set_blob(h, k, s, strlen(s) + 1);
}
inline int nvs_get_str(nvs_handle_t h, const char* k, char* d, size_t* n)
{
    return nvs_get_blob(h, k, d, n);
}
inline int nvs_set_i32(nvs_handle_t h, const char* k, int32_t v)
{
    return nvs_set_blob(h, k, &v, 4);
}
inline int nvs_purge_all(nvs_handle_t)
{
    return 0;
}
inline int nvs_find_key(nvs_handle_t h, const char* k, void*)
{
    return nvsData.count(*h + k) ? 0 : ESP_ERR_NVS_NOT_FOUND;
}
inline int nvs_get_u8(nvs_handle_t h, const char* k, uint8_t* v)
{
    size_t n;
    return nvs_get_blob(h, k, v, &n);
}
inline int nvs_get_i32(nvs_handle_t h, const char* k, int32_t* v)
{
    size_t n;
    return nvs_get_blob(h, k, v, &n);
}
