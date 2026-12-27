// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#include "calibrate_view.h"
#include "core/config.h"
#include "core/sys.h"
#include "core/texts.h"
#include "hal/servo_zero.h"

using namespace kit;

namespace {

void stroke(lv_obj_t* parent, const lv_point_precise_t* points, int count, uint32_t color)
{
    lv_obj_t* line = lv_line_create(parent);
    lv_line_set_points(line, points, count);
    lv_obj_set_style_line_color(line, lv_color_hex(color), 0);
    lv_obj_set_style_line_width(line, 3, 0);
    lv_obj_set_style_line_rounded(line, true, 0);
}

// The StackChan from the side, 88 x 52: with the display to the front (right) or facing up (wrong)
void sideView(lv_obj_t* parent, int x, int y, bool right)
{
    static const lv_point_precise_t FRONT[] = {{43, 17}, {57, 17}, {51, 11}, {57, 17}, {51, 23}};
    static const lv_point_precise_t UP[]    = {{53, 24}, {53, 9}, {47, 15}, {53, 9}, {59, 15}};
    static const lv_point_precise_t TICK[]  = {{66, 25}, {71, 31}, {79, 18}};
    static const lv_point_precise_t CROSS[] = {{67, 18}, {79, 30}, {73, 24}, {79, 18}, {67, 30}};
    lv_obj_t* view = box(parent, x, y, 88, 52, CARD, 8);
    box(view, 9, 44, 36, 4, DIM, 2);  // foot
    box(view, 20, 32, 12, 12, DIM);   // neck
    box(view, 12, right ? 5 : 11, right ? 26 : 30, right ? 26 : 20, SOFT, 4);
    box(view, right ? 35 : 12, right ? 5 : 8, right ? 5 : 30, right ? 26 : 5, ACCENT, 2);  // display
    stroke(view, right ? FRONT : UP, 5, ACCENT);
    if (right) return stroke(view, TICK, 3, GREEN);
    stroke(view, CROSS, 5, RED);
}

}  // namespace

LanguageView::LanguageView(lv_obj_t* parent, std::function<void(int)> done) : root_(box(parent, 0, 0, W, H, BG))
{
    line(root_, 14, 14, 292, &e_f20, TEXT, "Language · Sprache");
    for (int i = 0; i < LANGUAGE_COUNT; i++) {
        textButton(root_, 12 + i % 2 * 152, 50 + i / 2 * 62, 144, 54, BUTTON, TEXT, &e_f14, LANGUAGE_NAMES[i], [done, i]() { done(i); });
    }
}

CalibrateView::CalibrateView(lv_obj_t* parent, Mode mode, std::function<void(bool)> done)
    : mode_(mode), done_(std::move(done)), root_(box(parent, 0, 0, W, H, BG))
{
    update();
}

CalibrateView::~CalibrateView()
{
    sys::headFree(false);
    toast_.close();
    lv_obj_delete(root_);
}

void CalibrateView::go(Step step)
{
    step_    = step;
    pending_ = true;
}

void CalibrateView::title()
{
    if (mode_ == Mode::Settings) return header(root_, tr(T::servos), [this]() { done_(false); });
    line(root_, 14, 10, 292, &e_f20, TEXT, tr(T::servos));
}

void CalibrateView::build()
{
    dialog_.close();
    lv_obj_clean(root_);
    position_ = nullptr;
    title();
    const bool place = step_ == Step::Place;
    lv_obj_t* text   = labelAt(root_, 14, 42, &e_f14, TEXT, tr(place ? T::calibratePlace : T::calibrateCheck));
    lv_obj_set_width(text, place ? 196 : 292);
    if (place) {
        sideView(root_, 220, 42, true);
        sideView(root_, 220, 99, false);
        sys::headFree(true);
        position_ = line(root_, 14, 156, 292, &e_f12, SOFT, "", LV_TEXT_ALIGN_CENTER);
        showPosition();
        const bool later = mode_ == Mode::First;
        if (later) textButton(root_, 12, 178, 104, 52, BUTTON, TEXT, &e_f14, tr(T::later), [this]() { done_(false); });
        textButton(root_, later ? 124 : 12, 178, later ? 184 : 296, 52, PRIMARY, WHITE, &e_f14, tr(T::calibrateTake), [this]() { take(); });
        return;
    }
    sys::headFree(false);
    sys::headMove(HEAD_RESET_YAW, HEAD_RESET_PITCH);
    textButton(root_, 12, 178, 144, 52, BUTTON, TEXT, &e_f14, tr(T::calibrateAgain), [this]() { go(Step::Place); });
    textButton(root_, 164, 178, 144, 52, PRIMARY, WHITE, &e_f14, tr(T::calibrateDone), [this]() { done_(true); });
}

void CalibrateView::showPosition()
{
    int yaw, pitch;
    char text[80];
    if (sys::headRead(yaw, pitch)) {
        lv_snprintf(text, sizeof(text), "%s %d · %s %d", tr(T::turn), yaw, tr(T::tilt), pitch);
    } else {
        lv_snprintf(text, sizeof(text), "%s", tr(T::servoSilent));
    }
    setText(position_, text);
}

void CalibrateView::take()
{
    int yaw, pitch;
    toast_.close();
    if (!sys::headRead(yaw, pitch)) return toast_.show(lv_layer_top(), tr(T::servoSilent));
    if (servo_zero::usual(yaw, pitch)) return store(yaw, pitch);
    dialog_.open(root_, tr(T::calibrateFar), tr(T::calibrateFarHint), tr(T::calibrateFarYes), 0xC62828,
                 [this, yaw, pitch]() { store(yaw, pitch); });
}

void CalibrateView::store(int yaw, int pitch)
{
    if (!sys::headStoreZero(yaw, pitch)) return toast_.show(lv_layer_top(), tr(T::phraseFailed));
    go(Step::Check);
}

void CalibrateView::update()
{
    if (pending_) {
        pending_ = false;
        build();
    }
    toast_.update();
    if (position_ && lv_tick_elaps(last_) > 300) {
        last_ = lv_tick_get();
        showPosition();
    }
}
