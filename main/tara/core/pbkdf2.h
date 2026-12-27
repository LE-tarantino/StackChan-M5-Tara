// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// SHA-256 and PBKDF2-HMAC-SHA256 in software. For each of the many short rounds the accelerator of the chip needs more
// time to be set up than to compute.
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

using Digest = std::array<uint8_t, 32>;

Digest sha256(std::string_view data);
// pause is called regularly, so that other tasks get their turn
Digest pbkdf2(std::string_view phrase, std::string_view salt, uint32_t rounds, void (*pause)() = nullptr);
