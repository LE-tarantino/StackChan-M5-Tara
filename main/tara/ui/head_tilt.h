// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// Keys that raise and lower the head
#pragma once
#include "core/config.h"
#include "core/sys.h"
#include <algorithm>
#include <lvgl.h>

class HeadTilt {
public:
    static constexpr int STEP = 50;  // tenths of a degree per press

    // The servo limits it once more itself, also to the range before a blockage
    void by(int step)
    {
        if (!movedAt_ || lv_tick_elaps(movedAt_) > TARGET_MS) sys::headAngles(yaw_, pitch_);
        to(yaw_, std::clamp(pitch_ + step, HEAD_PITCH_MIN, HEAD_PITCH_MAX));
    }
    void to(int yaw, int pitch)
    {
        yaw_     = yaw;
        pitch_   = pitch;
        movedAt_ = lv_tick_get() | 1;
        sys::headMove(yaw_, pitch_);
    }

private:
    static constexpr uint32_t TARGET_MS = 1500;  // how long the next press goes on from the last target
    int yaw_ = 0, pitch_ = 0;                    // where the head was last sent to
    uint32_t movedAt_ = 0;
};
