// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// The twelve LEDs show what is going on. The most important always wins:
//   Red     error             Blue  speaker on          Green  microphone is recording
//   Orange or red, pulsating  battery below 20 or 10 %, no cable
//   Green   outside the AI assistant: a print is finished, until confirmed or until the printer app is left
//   Violet  there is a new message. Pulsates in the main menu as long as there are unread ones
//   Yellow  StackChan wants to be woken or the print is paused
//   White   progress of the print
// All of these may be reported from any task.
#pragma once
#include "battery_logic.h"
#include <cstdint>

namespace leds {

constexpr int COUNT           = 12;
constexpr uint32_t UNTIL_TOUCH = 0;

// Red for ms milliseconds, at the longest until the next touch of the display
void error(uint32_t ms = 60000);
void clearError();

// Call with every piece of audio that is really played or sent
void playing();
void recording();

void unread(bool pulse);    // unread messages in the main menu
void message(bool waiting);  // also goes out with the next touch
void wake(bool waiting);
void battery(BatteryAlert alert);
void progress(int count);  // 0 = no print
void print(bool done, bool paused);  // done: finished and not confirmed yet

void update();  // from the main loop with the LVGL lock
void off();     // before a reboot, everything stays dark afterwards

}  // namespace leds
