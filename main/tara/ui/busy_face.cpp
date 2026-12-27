// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#include "busy_face.h"

using namespace kit;

static constexpr int MOUTH_Y = 148;                        // middle of the hourglass
static constexpr uint32_t TURN_MS = 700, REST_MS = 600;    // half a turn, then the sand runs

BusyFace::BusyFace(lv_obj_t* parent, const char* text, bool turning)
{
    mouth_         = icon(parent, &e_icon_hourglass, TEXT);
    const int size = e_icon_hourglass.header.w;
    lv_obj_set_pos(mouth_, (W - size) / 2, MOUTH_Y - size / 2);
    lv_image_set_pivot(mouth_, size / 2, size / 2);
    text_ = line(parent, 8, 204, W - 16, &e_f16, TEXT, text, LV_TEXT_ALIGN_CENTER);
    if (!turning) return;

    // Both halves look the same, so half a turn over and over again is one steady movement
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, mouth_);
    lv_anim_set_values(&a, 0, 1800);
    lv_anim_set_duration(&a, TURN_MS);
    lv_anim_set_repeat_delay(&a, REST_MS);
    lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_in_out);
    lv_anim_set_exec_cb(&a, [](void* o, int32_t angle) { lv_image_set_rotation(static_cast<lv_obj_t*>(o), angle); });
    lv_anim_start(&a);
}

BusyFace::~BusyFace()
{
    lv_obj_delete(mouth_);
    lv_obj_delete(text_);
}

void BusyFace::eyes(lv_obj_t* parent)
{
    for (int x : {90, 230}) box(parent, x - 8, 96, 16, 16, TEXT, 8);
}
