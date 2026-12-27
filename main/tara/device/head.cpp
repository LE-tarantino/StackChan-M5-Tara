// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#include "head.h"
#include "core/config.h"
#include "core/sys.h"
#include <algorithm>
#include <hal/hal.h>
#include <stackchan/stackchan.h>

static constexpr int SPEED           = 300;
static constexpr uint32_t FOLLOW_MS  = 1000;

void headTo(int yaw, int pitch)
{
    static uint32_t last = 0;
    auto& motion         = GetStackChan().motion();
    // Read the real angle before a new movement, in case somebody has turned the head. If commands follow each other
    // closely, that would take away the momentum every time.
    motion.setAutoAngleSyncEnabled(last == 0 || lv_tick_elaps(last) > FOLLOW_MS);
    motion.setAutoTorqueReleaseEnabled(true);
    motion.moveWithSpeed(yaw, pitch, SPEED);
    motion.setAutoAngleSyncEnabled(true);
    last = lv_tick_get() | 1;
}

void headToBase()
{
    const Config c = configGet();
    headTo(c.baseYaw, c.basePitch);
}

void sys::headAngles(int& yaw, int& pitch)
{
    const auto now = GetStackChan().motion().getCurrentAngles();
    yaw            = std::clamp<int>(now.x, -HEAD_YAW_MAX, HEAD_YAW_MAX);
    pitch          = std::clamp<int>(now.y, HEAD_PITCH_MIN, HEAD_PITCH_MAX);
}

void sys::headMove(int yaw, int pitch)
{
    headTo(yaw, pitch);
}
