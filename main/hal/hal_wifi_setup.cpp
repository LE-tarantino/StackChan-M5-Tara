/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */
#include "hal.h"
#include <core/stored.h>
#include <esp_system.h>

// The assistant runs without the menu. Reboot into the Wi-Fi page of the settings
// rather than creating UI in the network tasks.
[[noreturn]] void Hal::requestWifiSetup()
{
    stored::setNumber("warm_boot", "wifi_setup", 1);
    esp_restart();
}

bool Hal::consumeWifiSetupRequest()
{
    const bool requested = stored::number("warm_boot", "wifi_setup", 0) != 0;
    if (requested) {
        stored::setNumber("warm_boot", "wifi_setup", 0);
    }
    return requested;
}
