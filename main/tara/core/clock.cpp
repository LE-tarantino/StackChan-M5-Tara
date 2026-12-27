// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#include "clock.h"
#include "texts.h"

static constexpr time_t CLOCK_SET = 1700000000;  // earlier times mean that the clock is not set

static std::string format(time_t at, const char* pattern)
{
    char text[32];
    struct tm t;
    localtime_r(&at, &t);
    strftime(text, sizeof(text), pattern, &t);
    return text;
}

static bool english()
{
    return currentLanguage() == 1;
}

std::string clockText(time_t at)
{
    if (at < CLOCK_SET) return "--:--";
    const std::string text = format(at, english() ? "%I:%M %p" : "%H:%M");
    return english() && text[0] == '0' ? text.substr(1) : text;
}

std::string dateText(time_t at)
{
    return format(at, english() ? "%Y-%m-%d" : currentLanguage() >= 2 ? "%d/%m/%Y" : "%d.%m.%Y");
}

std::string arrivalText(time_t at)
{
    const time_t now = time(nullptr);
    return at >= CLOCK_SET && now >= CLOCK_SET && dateText(at) != dateText(now) ? dateText(at) : clockText(at);
}
