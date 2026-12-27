// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#include "ai/assistant.h"
#include "battery_logic.h"
#include "device.h"
#include "leds.h"
#include "sounds.h"
#include "tone.h"
#include <assets/assets.h>
#include <hal/board/hal_bridge.h>
#include <hal/hal.h>

void batteryUpdate(bool inAi)
{
    static BatteryWatch watch;
    static uint32_t last = 0;
    const uint32_t now   = GetHAL().millis();
    if (now - last < 1000) return;
    last = now;

    leds::battery(watch.update(GetHAL().getBatteryLevel(), hal_bridge::board_is_on_battery()));
    if (!watch.toneDue(now)) return;
    if (inAi) {
        // Not into a conversation, but right after it
        if (!assistant::resting()) return;
        assistant::play(OGG_PLING, Sound::System);
    } else if (!tonePlay({{1568, 220, 2500, true}, {0, 60}, {1568, 420, 2500, true}}, soundVolume(Sound::System))) {
        return;
    }
    watch.toned(now);
}
