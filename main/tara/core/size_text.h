// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// Size of a memory as people read it, such as "29.7 GB". Counted in steps of 1024 like in Windows.
#pragma once
#include <cstdint>
#include <cstdio>
#include <string>

inline std::string sizeText(uint64_t bytes, bool comma)
{
    static constexpr const char* UNITS[] = {"KB", "MB", "GB", "TB"};
    double value = bytes / 1024.0;
    int unit     = 0;
    while (value >= 1000 && unit < 3) {
        value /= 1024;
        unit++;
    }
    char text[24];
    // From 100 on, and in the smallest unit, nobody needs a decimal place
    snprintf(text, sizeof(text), unit && value < 99.95 ? "%.1f %s" : "%.0f %s", value, UNITS[unit]);
    std::string out = text;
    if (const size_t dot = out.find('.'); comma && dot != std::string::npos) out[dot] = ',';
    return out;
}
