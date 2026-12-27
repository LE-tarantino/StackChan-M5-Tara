// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// Takes the packets out of an Ogg file with a single stream (RFC 3533).
#pragma once
#include <string>
#include <string_view>
#include <vector>

// Stops at the first damaged page and returns what came before it
std::vector<std::string> oggPackets(std::string_view file);

// Samples at 48 kHz to leave out at the beginning (RFC 7845). head: the first packet
int opusPreSkip(std::string_view head);
