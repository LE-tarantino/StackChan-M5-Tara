// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// Shown while the AI assistant starts: a turning hourglass instead of the mouth and a status line at the bottom.
// All calls need the LVGL lock.
#pragma once
#include "kit.h"

class BusyFace {
public:
    // turning: only for a face that is deleted again. Hidden behind another one the hourglass would keep redrawing.
    BusyFace(lv_obj_t* parent, const char* text, bool turning);
    ~BusyFace();
    static void eyes(lv_obj_t* parent);  // same place and size as the eyes of the avatar at rest

private:
    lv_obj_t *mouth_, *text_;
};
