// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// Speech bubble above the face: what the StackChan has understood. All calls need the LVGL lock.
#pragma once
#include <lvgl.h>

class UserBubble {
public:
    explicit UserBubble(lv_obj_t* parent);
    ~UserBubble();
    void setFont(const lv_font_t* font);
    void show(const char* text);
    void hide();
    // The bubble is gone while it answers. If the recognized text only comes shortly before or after the first word,
    // it still stays long enough to be read.
    void setAnswering(bool on);

private:
    static constexpr uint32_t READ_MS = 1800;
    lv_obj_t *panel_, *label_;
    lv_timer_t* timer_;
    const lv_font_t* font_ = nullptr;
    uint32_t shownAt_      = 0;
    bool answering_        = false;
};
