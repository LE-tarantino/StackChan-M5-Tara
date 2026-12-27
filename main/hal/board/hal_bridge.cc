/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */
#include "hal_bridge.h"
#include "stackchan_display.h"
#include <esp_lvgl_port.h>
#include <mutex>

namespace hal_bridge {

/* -------------------------------------------------------------------------- */
/*                            State and touch point                           */
/* -------------------------------------------------------------------------- */

static std::mutex _mutex;
static Data_t _data;

void lock()
{
    _mutex.lock();
}

void unlock()
{
    _mutex.unlock();
}

Data_t& get_data()
{
    return _data;
}

void set_touch_point(int num, int x, int y)
{
    std::lock_guard<std::mutex> lock(_mutex);
    _data.touchPoint.num = num;
    _data.touchPoint.x   = x;
    _data.touchPoint.y   = y;
}

void set_touch_wakes_only(bool on)
{
    std::lock_guard<std::mutex> lock(_mutex);
    _data.touchWakesOnly = on;
}

/* -------------------------------------------------------------------------- */
/*                                   Display                                  */
/* -------------------------------------------------------------------------- */

lv_disp_t* display_get_lvgl_display()
{
    return board_get_display().lvglDisplay();
}

void disply_lvgl_lock()
{
    lvgl_port_lock(0);
}

void disply_lvgl_unlock()
{
    lvgl_port_unlock();
}

}  // namespace hal_bridge
