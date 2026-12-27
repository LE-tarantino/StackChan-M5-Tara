// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// Choice of time zones with their POSIX rules (as of tzdata 2026f)
#pragma once
#include <cstring>
#include <string>

struct TimeZone { const char *name, *rule; };

static const TimeZone TIME_ZONES[] = {
  {"UTC", "UTC0"},
  {"Atlantic/Azores", "<-01>1<+00>,M3.5.0/0,M10.5.0/1"},
  {"Europe/Lisbon", "WET0WEST,M3.5.0/1,M10.5.0"},
  {"Europe/London", "GMT0BST,M3.5.0/1,M10.5.0"},
  {"Europe/Berlin", "CET-1CEST,M3.5.0,M10.5.0/3"},
  {"Europe/Brussels", "CET-1CEST,M3.5.0,M10.5.0/3"},
  {"Europe/Luxembourg", "CET-1CEST,M3.5.0,M10.5.0/3"},
  {"Europe/Madrid", "CET-1CEST,M3.5.0,M10.5.0/3"},
  {"Europe/Paris", "CET-1CEST,M3.5.0,M10.5.0/3"},
  {"Europe/Rome", "CET-1CEST,M3.5.0,M10.5.0/3"},
  {"Europe/Vienna", "CET-1CEST,M3.5.0,M10.5.0/3"},
  {"Europe/Warsaw", "CET-1CEST,M3.5.0,M10.5.0/3"},
  {"Europe/Zurich", "CET-1CEST,M3.5.0,M10.5.0/3"},
  {"Europe/Athens", "EET-2EEST,M3.5.0/3,M10.5.0/4"},
  {"Europe/Helsinki", "EET-2EEST,M3.5.0/3,M10.5.0/4"},
  {"Europe/Kyiv", "EET-2EEST,M3.5.0/3,M10.5.0/4"},
  {"Europe/Istanbul", "<+03>-3"},
  {"Africa/Tunis", "CET-1"},
  {"Africa/Johannesburg", "SAST-2"},
  {"Asia/Dubai", "<+04>-4"},
  {"Asia/Kolkata", "IST-5:30"},
  {"Asia/Bangkok", "<+07>-7"},
  {"Asia/Shanghai", "CST-8"},
  {"Asia/Singapore", "<+08>-8"},
  {"Asia/Tokyo", "JST-9"},
  {"Australia/Sydney", "AEST-10AEDT,M10.1.0,M4.1.0/3"},
  {"Pacific/Auckland", "NZST-12NZDT,M9.5.0,M4.1.0/3"},
  {"America/Sao_Paulo", "<-03>3"},
  {"America/Halifax", "AST4ADT,M3.2.0,M11.1.0"},
  {"America/New_York", "EST5EDT,M3.2.0,M11.1.0"},
  {"America/Toronto", "EST5EDT,M3.2.0,M11.1.0"},
  {"America/Chicago", "CST6CDT,M3.2.0,M11.1.0"},
  {"America/Denver", "MST7MDT,M3.2.0,M11.1.0"},
  {"America/Phoenix", "MST7"},
  {"America/Los_Angeles", "PST8PDT,M3.2.0,M11.1.0"},
  {"America/Anchorage", "AKST9AKDT,M3.2.0,M11.1.0"},
  {"Pacific/Honolulu", "HST10"},
};
static const int TIME_ZONE_COUNT = sizeof(TIME_ZONES) / sizeof(TIME_ZONES[0]);

inline const char* zoneName(const std::string& rule)
{
    // Several places share a rule, Berlin stands for German time
    if (rule == "CET-1CEST,M3.5.0,M10.5.0/3") return "Europe/Berlin";
    for (const TimeZone& z : TIME_ZONES) {
        if (rule == z.rule) return z.name;
    }
    return "UTC";
}

inline const char* zoneRule(const char* name)  // nullptr = unknown
{
    for (const TimeZone& z : TIME_ZONES) {
        if (!strcmp(name, z.name)) return z.rule;
    }
    return nullptr;
}
