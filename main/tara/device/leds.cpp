// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#include "leds.h"
#include "leds_logic.h"
#include <hal/hal.h>
#include <mutex>

static std::mutex mutex;  // protects state
static LedState state;
static bool stopped = false;

// 0 means "never"
static uint32_t now()
{
    return std::max<uint32_t>(GetHAL().millis(), 1);
}

namespace leds {

void error(uint32_t ms)
{
    std::lock_guard<std::mutex> lock(mutex);
    state.errorAt = now();
    state.errorMs = ms;
}

void clearError()
{
    std::lock_guard<std::mutex> lock(mutex);
    state.errorAt = 0;
}

void playing()
{
    std::lock_guard<std::mutex> lock(mutex);
    state.playedAt = now();
}

void recording()
{
    std::lock_guard<std::mutex> lock(mutex);
    state.recordedAt = now();
}

void message(bool waiting)
{
    std::lock_guard<std::mutex> lock(mutex);
    state.messageAt = waiting ? now() : 0;
}

void unread(bool pulse)
{
    std::lock_guard<std::mutex> lock(mutex);
    state.unread = pulse;
}

void wake(bool waiting)
{
    std::lock_guard<std::mutex> lock(mutex);
    state.wake = waiting;
}

void battery(BatteryAlert alert)
{
    std::lock_guard<std::mutex> lock(mutex);
    state.battery = alert;
}

void progress(int count)
{
    std::lock_guard<std::mutex> lock(mutex);
    state.progress = count;
}

void print(bool done, bool paused)
{
    std::lock_guard<std::mutex> lock(mutex);
    state.printDone   = done;
    state.printPaused = paused;
}

void update()
{
    static uint32_t last = 0;
    static LedPicture shown{.color = 1};  // always write the first time
    const uint32_t t = now();
    if (stopped || t - last < 50) return;
    last = t;
    LedPicture picture;
    {
        std::lock_guard<std::mutex> lock(mutex);
        picture = ledPicture(state, t, t - lv_display_get_inactive_time(nullptr), COUNT);
    }
    if (picture == shown) return;
    shown = picture;
    for (int i = 0; i < COUNT; i++) {
        const uint32_t c = i < picture.count ? picture.color : 0;
        GetHAL().setRgbColor(i, c >> 16, c >> 8, c);
    }
    GetHAL().refreshRgb();
}

void off()
{
    stopped = true;
    GetHAL().showRgbColor(0, 0, 0);
}

}  // namespace leds
