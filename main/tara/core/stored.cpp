// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#include "stored.h"
#include <esp_log.h>
#include <nvs.h>

static const char* TAG = "stored";

namespace {
class Space {
public:
    Space(const char* name, nvs_open_mode_t mode) : result(nvs_open(name, mode, &handle)) {}
    ~Space()
    {
        if (handle) nvs_close(handle);
    }
    nvs_handle_t handle = 0;
    esp_err_t result;
};
}  // namespace

int32_t stored::number(const char* space, const char* key, int32_t fallback)
{
    const Space s(space, NVS_READONLY);
    int32_t value;
    return s.result == ESP_OK && nvs_get_i32(s.handle, key, &value) == ESP_OK ? value : fallback;
}

bool stored::flag(const char* space, const char* key, bool fallback)
{
    const Space s(space, NVS_READONLY);
    uint8_t value;
    return s.result == ESP_OK && nvs_get_u8(s.handle, key, &value) == ESP_OK ? value != 0 : fallback;
}

std::string stored::text(const char* space, const char* key, const char* fallback)
{
    const Space s(space, NVS_READONLY);
    size_t size = 0;
    if (s.result != ESP_OK || nvs_get_str(s.handle, key, nullptr, &size) != ESP_OK || size == 0) return fallback;
    std::string value(size, '\0');
    if (nvs_get_str(s.handle, key, value.data(), &size) != ESP_OK) return fallback;
    value.resize(size - 1);  // without the zero at the end
    return value;
}

// write(handle) sets the value
template <typename F>
static void change(const char* space, const char* key, F write)
{
    const Space s(space, NVS_READWRITE);
    esp_err_t err = s.result;
    if (err == ESP_OK) err = write(s.handle);
    if (err == ESP_OK) err = nvs_commit(s.handle);
    if (err != ESP_OK) ESP_LOGE(TAG, "%s/%s not saved: %s", space, key, esp_err_to_name(err));
}

void stored::setNumber(const char* space, const char* key, int32_t value)
{
    change(space, key, [&](nvs_handle_t h) { return nvs_set_i32(h, key, value); });
}

void stored::setText(const char* space, const char* key, const std::string& value)
{
    change(space, key, [&](nvs_handle_t h) { return nvs_set_str(h, key, value.c_str()); });
}
