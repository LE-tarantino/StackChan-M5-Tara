// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#include "user_bubble.h"
#include "kit.h"

static constexpr int MAX_WIDTH = 308, PAD_X = 14, PAD_Y = 5, LINES = 2;

UserBubble::UserBubble(lv_obj_t* parent)
{
    panel_ = kit::box(parent, 0, 0, MAX_WIDTH, 40, kit::PRIMARY, 16);
    label_ = kit::label(panel_, &e_f20, kit::WHITE, "");
    lv_obj_set_style_text_align(label_, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(label_, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_remove_flag(panel_, LV_OBJ_FLAG_CLICKABLE);  // the face below can still be tapped
    lv_obj_add_flag(panel_, LV_OBJ_FLAG_HIDDEN);
    setFont(&e_f20);
    timer_ = lv_timer_create(
        [](lv_timer_t* timer) {
            auto* self = static_cast<UserBubble*>(lv_timer_get_user_data(timer));
            if (self->answering_ && lv_tick_elaps(self->shownAt_) >= READ_MS) self->hide();
        },
        100, this);
}

UserBubble::~UserBubble()
{
    lv_timer_delete(timer_);
    lv_obj_delete(panel_);
}

void UserBubble::setFont(const lv_font_t* font)
{
    font_ = font;
    lv_obj_set_style_text_font(label_, font, 0);
}

void UserBubble::show(const char* text)
{
    if (!text || !text[0]) return hide();
    const int maxWidth = MAX_WIDTH - 2 * PAD_X;
    lv_point_t size;
    lv_text_get_size(&size, text, font_, 0, 0, maxWidth, LV_TEXT_FLAG_NONE);
    const int height = LV_MIN(size.y, LINES * lv_font_get_line_height(font_));
    lv_obj_set_size(label_, LV_MIN(size.x + 2, maxWidth), height);
    lv_label_set_text(label_, text);
    lv_obj_set_size(panel_, LV_MIN(size.x + 2, maxWidth) + 2 * PAD_X, height + 2 * PAD_Y);
    lv_obj_align(panel_, LV_ALIGN_TOP_MID, 0, 4);
    lv_obj_center(label_);
    lv_obj_remove_flag(panel_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(panel_);
    shownAt_ = lv_tick_get();
}

void UserBubble::hide()
{
    lv_obj_add_flag(panel_, LV_OBJ_FLAG_HIDDEN);
}

void UserBubble::setAnswering(bool on)
{
    answering_ = on;
}
