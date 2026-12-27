// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// Licenses of the open source components included
#pragma once

struct License {
    const char* name;
    const char* version;         // empty: belongs to ESP-IDF or has no number
    const char* kind;
    const char* notice;          // copyright holder
    const char* const* text;     // blocks, nullptr at the end
};

extern const License LICENSES[];
extern const int LICENSE_COUNT;
