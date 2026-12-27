// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// What the robot does when the pop-up for a message opens or closes. Call with the LVGL lock.
#pragma once
#include "notes/notes.h"

void noteEffects(const Note* note);  // nullptr = closed
