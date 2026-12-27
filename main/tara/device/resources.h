// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// Big files in a flash partition of their own ("assets"). tools/pack_resources.py builds it, and it is written together
// with the application.
#pragma once
#include <cstdint>
#include <optional>
#include <span>

namespace resources {

constexpr const char* WAKE_WORDS = "wake_words";  // models for ESP-SR
constexpr const char* TEXT_FONT  = "text_font";   // with the characters that the built-in fonts lack

// Stays valid. Nothing if the partition is empty or damaged.
std::optional<std::span<const uint8_t>> find(const char* name);

}  // namespace resources
