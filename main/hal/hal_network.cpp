/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */
#include "hal.h"
#include <mooncake_log.h>
#include <algorithm>
#include <array>
#include <ctime>
#include <sys/time.h>
#include <esp_sntp.h>

static std::string _tag = "Network";

static void time_sync_notification_cb(struct timeval*)
{
    mclog::tagInfo(_tag, "SNTP time synchronized");
    GetHAL().syncSystemTimeToRtc();
}

void Hal::startSntp(const std::string& servers)
{
    mclog::tagInfo(_tag, "SNTP init");

    if (esp_sntp_enabled()) {
    } else {
        esp_sntp_setoperatingmode(SNTP_OPMODE_POLL);

        // lwIP only keeps the pointers
        static std::array<std::string, CONFIG_LWIP_SNTP_MAX_SERVERS> names;
        size_t from = 0;
        for (size_t i = 0; i < names.size(); i++) {
            const size_t end = std::min(servers.find(',', from), servers.size());
            names[i]         = servers.substr(from, end - from);
            from             = std::min(end + 1, servers.size());
            esp_sntp_setservername(i, names[i].empty() ? nullptr : names[i].c_str());
        }

        sntp_set_time_sync_notification_cb(time_sync_notification_cb);

        esp_sntp_init();
    }
}
