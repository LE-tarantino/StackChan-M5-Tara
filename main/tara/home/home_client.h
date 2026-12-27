// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// Connection to Home Assistant over WebSocket in a task of its own
#pragma once
#include "core/config.h"
#include "home_areas.h"

void homeBegin();
void homeReconfigure();  // address, key or devices changed
HomeLink homeGet(std::vector<HomeEntity>& out, unsigned& generation);  // only fills out if there is something new
void homeTap(const std::string& entity);
void homeDim(const std::string& entity, int percent);

// Evaluates a template over a short connection of its own and waits for the result
enum class HomeReply { Ok, NoAnswer, Rejected, Broken };
HomeReply homeRender(const Config& c, const std::string& request, JsonDocument& result, uint32_t timeoutMs);
