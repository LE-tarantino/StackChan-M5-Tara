// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// The settings of the menus on the setup page: names, limits and conversion between Config and JSON
#pragma once
#include "core/config.h"
#include <ArduinoJson.h>

// Current values, choices and the texts of the device, so that both say the same
void describeSettings(const Config& c, JsonObject doc);
// Takes over what the page has changed. false = a value is not allowed, then nothing should be stored.
// Unknown names are ignored, the caller takes care of those that are not in Config.
// Date "2026-12-31" and time "23:59" as entered on the page. Empty parts leave t as it is.
bool readClock(const std::string& day, const std::string& time, struct tm& t);
bool applySettings(JsonObjectConst changes, Config& c);
