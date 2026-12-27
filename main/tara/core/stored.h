// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// Single values in the unencrypted part of the storage. space and key: at most 15 characters. If something cannot be
// read, the fallback applies. If it cannot be written, that is only logged.
#pragma once
#include <cstdint>
#include <string>

namespace stored {

int32_t number(const char* space, const char* key, int32_t fallback);
bool flag(const char* space, const char* key, bool fallback);
std::string text(const char* space, const char* key, const char* fallback);

void setNumber(const char* space, const char* key, int32_t value);
void setText(const char* space, const char* key, const std::string& value);

}  // namespace stored
