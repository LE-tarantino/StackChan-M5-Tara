// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// For JSON documents with many entries. Every text in them is a small memory block of its own, and ESP-IDF puts small
// blocks into the scarce internal memory that Wi-Fi and sockets need.
#pragma once
#include <ArduinoJson.h>
#ifdef ESP_PLATFORM
#include <esp_heap_caps.h>

inline ArduinoJson::Allocator* bigJson()
{
    struct Psram : ArduinoJson::Allocator {
        void* allocate(size_t size) override { return heap_caps_malloc(size, MALLOC_CAP_SPIRAM); }
        void deallocate(void* block) override { heap_caps_free(block); }
        void* reallocate(void* block, size_t size) override { return heap_caps_realloc(block, size, MALLOC_CAP_SPIRAM); }
    };
    static Psram psram;
    return &psram;
}
#else
inline ArduinoJson::Allocator* bigJson()
{
    return ArduinoJson::detail::DefaultAllocator::instance();
}
#endif
