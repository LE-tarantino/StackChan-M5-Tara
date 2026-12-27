// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// Head movements outside the animations of the AI assistant. Angles in tenths of a degree, calls with the LVGL lock.
#pragma once

void headTo(int yaw, int pitch);
void headToBase();  // base position from the settings
