/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once
#include <cstdint>
#include <lvgl.h>
#include <driver/i2c_master.h>

class SoundCard;
class StackChanAvatarDisplay;

namespace hal_bridge {

struct TouchPoint_t {
    int num = 0;
    int x   = -1;
    int y   = -1;
};

struct Data_t {
    TouchPoint_t touchPoint;
    bool touchWakesOnly = false;
};

void lock();
void unlock();
Data_t& get_data();

void set_touch_point(int num, int x, int y);
// The screen is off: the next touch only wakes it and is not passed on to LVGL
void set_touch_wakes_only(bool on);

void disply_lvgl_lock();
void disply_lvgl_unlock();
lv_disp_t* display_get_lvgl_display();

void board_init();

i2c_master_bus_handle_t board_get_i2c_bus();
StackChanAvatarDisplay& board_get_display();
SoundCard& board_get_sound_card();
int board_get_battery_level();
bool board_is_battery_charging();
bool board_is_on_battery();  // no cable; false until the first reading
void board_set_backlight_brightness(uint8_t brightness, bool permanent = false);
void board_set_awake(bool awake);  // somebody talks to the assistant or not, decides about saving energy
void board_card_power(bool on);  // supply of the memory card
void board_camera_reset(bool on);
void board_power_off();

}  // namespace hal_bridge
