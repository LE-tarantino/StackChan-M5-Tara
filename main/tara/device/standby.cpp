// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#include "core/config.h"
#include "core/sys.h"
#include "device.h"
#include <algorithm>
#include <atomic>
#include <hal/board/hal_bridge.h>
#include <hal/hal.h>

static std::atomic<int> preview{-1};
static int shown       = -1;
static uint32_t wokeAt = 0;

void sys::setPreviewBrightness(int percent)
{
    preview = percent;
}

void standbyWake()
{
    wokeAt = lv_tick_get();
}

bool standbyOff()
{
    return shown == 0;
}

static void update(const Config& c, int app)
{
    const int dim = c.dims(app) ? c.dimAfter : WAIT_NEVER, off = c.turnsOff(app) ? c.offAfter : WAIT_NEVER;
    const uint32_t idle = std::min(lv_display_get_inactive_time(nullptr), lv_tick_elaps(wokeAt)) / 1000;

    int level = c.bright;
    if (preview >= 0) {
        level = preview;
    } else {
        if (dim > 0 && idle >= static_cast<uint32_t>(dim)) level = std::min(c.dim, c.bright);
        if (off > 0 && idle >= static_cast<uint32_t>(off)) level = 0;
    }
    if (level == shown) return;
    // From darkness the first touch only wakes, it should not trigger anything
    hal_bridge::set_touch_wakes_only(level == 0);
    GetHAL().setBackLightBrightness(level);
    shown = level;
}

static bool due()
{
    static uint32_t last = 0;
    if (shown >= 0 && lv_tick_elaps(last) < 100) return false;
    last = lv_tick_get();
    return true;
}

void standbyUpdate(int app)
{
    if (!due()) return;
    const Config c = configGet();
    update(c, app);
}

void standbyUpdateAi(bool busy)
{
    if (busy) standbyWake();
    if (!due()) return;
    const Config c = configGet();
    update(c, APP_AI);
}
