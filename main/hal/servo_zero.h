// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// The zero positions of the servos: raw values at which the head looks straight ahead and the display is upright.
// Without access to the device, so that it can be tested on a PC. One step is 0.3125 degrees.
#pragma once
#include <cstdlib>

namespace servo_zero {

constexpr int YAW = 460, PITCH = 620;  // typical values, used by the factory firmware when nothing is stored
constexpr int LOWEST = 0, HIGHEST = 1000;
constexpr int USUAL_RANGE = 48;  // 15 degrees

constexpr bool valid(int raw)
{
    return raw >= LOWEST && raw <= HIGHEST;
}

// Whether the stored values can be trusted. The factory firmware and versions before 1.22.0 store the typical values
// when there are none, for example after the flash was erased.
enum Mark { NONE = -1, HALF = 0, DONE = 1 };  // from the calibration of this firmware, HALF = was interrupted
constexpr bool known(int yaw, int pitch, int mark)
{
    if (!valid(yaw) || !valid(pitch) || mark == HALF) return false;
    return mark == DONE || yaw != YAW || pitch != PITCH;
}

// Further away the head was probably not straight during the calibration
inline bool usual(int yaw, int pitch)
{
    return std::abs(yaw - YAW) <= USUAL_RANGE && std::abs(pitch - PITCH) <= USUAL_RANGE;
}

}  // namespace servo_zero
