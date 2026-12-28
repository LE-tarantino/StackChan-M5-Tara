// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// A text whose memory comes from the PSRAM however short it is. For long lists, see big_json.h.
#pragma once
#include <cstdlib>
#include <new>
#include <string>
#ifdef ESP_PLATFORM
#include <esp_heap_caps.h>
#endif

template <class T>
struct BigAllocator {
    using value_type = T;
    BigAllocator()   = default;
    template <class U>
    BigAllocator(const BigAllocator<U>&)
    {
    }
    T* allocate(size_t count)
    {
#ifdef ESP_PLATFORM
        void* block = heap_caps_malloc_prefer(count * sizeof(T), 2, MALLOC_CAP_SPIRAM, MALLOC_CAP_8BIT);
#else
        void* block = malloc(count * sizeof(T));
#endif
        if (!block) abort();
        return static_cast<T*>(block);
    }
    void deallocate(T* block, size_t) { free(block); }
    template <class U>
    bool operator==(const BigAllocator<U>&) const
    {
        return true;
    }
};

struct BigText : std::basic_string<char, std::char_traits<char>, BigAllocator<char>> {
    using Base = std::basic_string<char, std::char_traits<char>, BigAllocator<char>>;
    using Base::Base;
    BigText() = default;
    BigText(const std::string& text) : Base(text.data(), text.size()) {}
    operator std::string() const { return {data(), size()}; }
};
