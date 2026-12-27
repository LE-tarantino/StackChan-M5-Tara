// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// Time and date as written in the chosen language
#pragma once
#include <ctime>
#include <string>

std::string clockText(time_t at);    // 20:17, in English 8:17 PM. "--:--" as long as the clock is not set
std::string arrivalText(time_t at);  // today only the time, otherwise only the date
std::string dateText(time_t at);     // 25.12.2026
