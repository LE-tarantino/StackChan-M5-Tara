// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#include "kit.h"
#include "core/sys.h"
#include "core/texts.h"
#include <atomic>
#include <cstring>

namespace kit {

static constexpr Palette DARK = {
    .bg = 0x000000, .text = 0xF2F4F7, .soft = 0xC3CAD2, .dim = 0xA9B2BD, .faint = 0x4A5362, .dot = 0x6B7480,
    .card = 0x171A20, .button = 0x333B47, .button2 = 0x262B33, .blue = 0x4FA8F5, .orange = 0xFF9800, .green = 0x4CAF50,
    .play = 0x6BE675, .red = 0xFF6B5E, .yellow = 0xFFD54F,
    .accent = 0xACA6EC, .selected = 0x3B3769,
};
static constexpr Palette LIGHT = {
    .bg = 0xEEF1F5, .text = 0x12161C, .soft = 0x3A434F, .dim = 0x515C69, .faint = 0xB4BCC7, .dot = 0x98A2AF,
    .card = 0xFFFFFF, .button = 0xCBD4DF, .button2 = 0xDCE2EA, .blue = 0x1565C0, .orange = 0xA84B00, .green = 0x2E7D32,
    .play = 0x2E7D32, .red = 0xC62828, .yellow = 0x7A5600,
    .accent = 0x615B9E, .selected = 0xD5D0F2,
};
static std::atomic<const Palette*> current{&DARK};

void setDark(bool on)
{
    current = on ? &DARK : &LIGHT;
}

bool dark()
{
    return current == &DARK;
}

const Palette& colors()
{
    return *current;
}

lv_obj_t* box(lv_obj_t* parent, int x, int y, int w, int h, uint32_t color, int radius)
{
    lv_obj_t* o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_set_style_bg_color(o, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(o, radius, 0);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE);
    return o;
}

lv_obj_t* label(lv_obj_t* parent, const lv_font_t* font, uint32_t color, const char* text)
{
    lv_obj_t* l = lv_label_create(parent);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
    lv_label_set_text(l, text);
    return l;
}

lv_obj_t* labelAt(lv_obj_t* parent, int x, int y, const lv_font_t* font, uint32_t color, const char* text)
{
    lv_obj_t* l = label(parent, font, color, text);
    lv_obj_set_pos(l, x, y);
    return l;
}

lv_obj_t* line(lv_obj_t* parent, int x, int y, int w, const lv_font_t* font, uint32_t color, const char* text,
               lv_text_align_t align)
{
    lv_obj_t* l = labelAt(parent, x, y, font, color, text);
    lv_obj_set_size(l, w, lv_font_get_line_height(font));
    lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_style_text_align(l, align, 0);
    return l;
}

lv_obj_t* icon(lv_obj_t* parent, const lv_image_dsc_t* image, uint32_t color)
{
    lv_obj_t* i = lv_image_create(parent);
    lv_image_set_src(i, image);
    lv_obj_set_style_image_recolor(i, lv_color_hex(color), 0);
    lv_obj_set_style_image_recolor_opa(i, LV_OPA_COVER, 0);
    return i;
}

// LVGL keeps an object pressed even after the finger has left it
static bool fingerOn(lv_obj_t* obj)
{
    lv_indev_t* indev = lv_indev_active();
    if (!indev) return true;  // sent by code
    lv_point_t p;
    lv_area_t area;
    lv_indev_get_point(indev, &p);
    lv_obj_get_click_area(obj, &area);
    return p.x >= area.x1 && p.x <= area.x2 && p.y >= area.y1 && p.y <= area.y2;
}

void onEvent(lv_obj_t* obj, lv_event_code_t code, std::function<void()> action)
{
    auto* heap = new std::function<void()>(std::move(action));
    lv_obj_add_event_cb(
        obj,
        [](lv_event_t* e) {
            const lv_event_code_t code = lv_event_get_code(e);
            const bool needsFinger     = code == LV_EVENT_CLICKED || code == LV_EVENT_SHORT_CLICKED || code == LV_EVENT_LONG_PRESSED ||
                                     code == LV_EVENT_LONG_PRESSED_REPEAT;
            if (needsFinger && !fingerOn(lv_event_get_current_target_obj(e))) return;
            // A copy, because the action may delete the object
            auto run = *static_cast<std::function<void()>*>(lv_event_get_user_data(e));
            run();
        },
        code, heap);
    lv_obj_add_event_cb(
        obj, [](lv_event_t* e) { delete static_cast<std::function<void()>*>(lv_event_get_user_data(e)); },
        LV_EVENT_DELETE, heap);
}

lv_obj_t* button(lv_obj_t* parent, int x, int y, int w, int h, uint32_t color, int radius, std::function<void()> action)
{
    lv_obj_t* b = box(parent, x, y, w, h, color, radius);
    lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_opa(b, LV_OPA_70, LV_STATE_PRESSED);
    lv_obj_set_style_opa(b, LV_OPA_40, LV_STATE_DISABLED);
    lv_obj_add_event_cb(
        b,
        [](lv_event_t* e) {
            lv_obj_t* obj = lv_event_get_current_target_obj(e);
            lv_obj_set_state(obj, LV_STATE_PRESSED, fingerOn(obj));
        },
        LV_EVENT_PRESSING, nullptr);
    if (action) onEvent(b, LV_EVENT_CLICKED, std::move(action));
    return b;
}

lv_obj_t* textButton(lv_obj_t* parent, int x, int y, int w, int h, uint32_t color, uint32_t textColor,
                     const lv_font_t* font, const char* text, std::function<void()> action)
{
    lv_obj_t* b = button(parent, x, y, w, h, color, LV_MIN(h / 4, 13), std::move(action));
    lv_obj_t* l = label(b, font, textColor, text);
    lv_obj_center(l);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    return b;
}

lv_obj_t* backButton(lv_obj_t* parent, int x, int y, int w, int h, std::function<void()> action)
{
    lv_obj_t* b = button(parent, x, y, w, h, BUTTON, LV_MIN(h / 4, 13), std::move(action));
    lv_obj_center(icon(b, &e_icon_back, TEXT));
    return b;
}

void header(lv_obj_t* parent, const char* title, std::function<void()> back)
{
    const int x = back ? 62 : 8;
    line(parent, x, back ? 10 : 6, W - 8 - x, &e_f12, DIM, title);
    if (back) lv_obj_set_ext_click_area(backButton(parent, 8, 3, 46, 28, std::move(back)), 6);
}

lv_obj_t* scrollArea(lv_obj_t* parent, int y, int padBottom)
{
    lv_obj_t* area = box(parent, 0, y, W, H - y, BG);
    lv_obj_add_flag(area, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(area, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_scroll_dir(area, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(area, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_style_width(area, 4, LV_PART_SCROLLBAR);
    lv_obj_set_style_radius(area, 2, LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_color(area, lv_color_hex(ACCENT), LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(area, LV_OPA_70, LV_PART_SCROLLBAR);
    lv_obj_set_style_pad_right(area, 2, LV_PART_SCROLLBAR);
    lv_obj_set_style_pad_bottom(area, padBottom, 0);
    return area;
}

MenuRow menuRow(lv_obj_t* parent, int y, int height, uint32_t color, const char* name, const char* detail, bool next)
{
    lv_obj_t* b     = button(parent, 8, y, 304, height, color, 10, nullptr);
    const int width = next ? 256 : 280;
    MenuRow row{b, line(b, 12, 5, width, &e_f16, TEXT, name), line(b, 12, 26, width, &e_f12, SOFT, detail), nullptr};
    if (next) lv_obj_align(row.next = label(b, &e_f14, ACCENT, SYM_NEXT), LV_ALIGN_RIGHT_MID, -12, 0);
    return row;
}

lv_obj_t* slider(lv_obj_t* parent, int x, int y, int w, int min, int value, std::function<void(int, bool)> slide)
{
    lv_obj_t* s = lv_slider_create(parent);
    lv_obj_remove_style_all(s);
    lv_obj_set_pos(s, x, y);
    lv_obj_set_size(s, w, 14);
    lv_obj_remove_flag(s, LV_OBJ_FLAG_SCROLL_CHAIN);
    lv_slider_set_range(s, min, 100);
    lv_slider_set_value(s, value, LV_ANIM_OFF);
    for (auto part : {LV_PART_MAIN, LV_PART_INDICATOR, LV_PART_KNOB}) {
        lv_obj_set_style_radius(s, 10, part);
        lv_obj_set_style_bg_opa(s, LV_OPA_COVER, part);
        lv_obj_set_style_bg_color(s, lv_color_hex(part == LV_PART_MAIN ? BUTTON : ACCENT), part);
    }
    lv_obj_set_style_pad_all(s, 4, LV_PART_KNOB);
    auto saved = std::make_shared<int>(value);
    onEvent(s, LV_EVENT_VALUE_CHANGED, [slide, s]() { slide(lv_slider_get_value(s), false); });
    onEvent(s, LV_EVENT_RELEASED, [slide, s, saved]() {
        *saved = lv_slider_get_value(s);
        slide(*saved, true);
    });
    // A swipe from the edge only brushed the slider
    onEvent(s, LV_EVENT_INDEV_RESET, [slide, s, saved]() {
        lv_slider_set_value(s, *saved, LV_ANIM_OFF);
        slide(*saved, true);
    });
    return s;
}

void setText(lv_obj_t* l, const char* text)
{
    // Checksum instead of comparing texts, because LVGL shortens texts in the label itself
    uint32_t hash = 2166136261u;
    for (const char* c = text; *c; c++) hash = (hash ^ static_cast<uint8_t>(*c)) * 16777619u;
    void* mark = reinterpret_cast<void*>(static_cast<uintptr_t>(hash));
    if (lv_obj_get_user_data(l) == mark) return;
    lv_obj_set_user_data(l, mark);
    lv_label_set_text(l, text);
}

void setTextColor(lv_obj_t* o, uint32_t color)
{
    lv_color_t c = lv_color_hex(color);
    if (!lv_color_eq(lv_obj_get_style_text_color(o, LV_PART_MAIN), c)) lv_obj_set_style_text_color(o, c, 0);
}

void setBgColor(lv_obj_t* o, uint32_t color)
{
    lv_color_t c = lv_color_hex(color);
    if (!lv_color_eq(lv_obj_get_style_bg_color(o, LV_PART_MAIN), c)) lv_obj_set_style_bg_color(o, c, 0);
}

void setVisible(lv_obj_t* o, bool on)
{
    if (on == lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN)) lv_obj_set_flag(o, LV_OBJ_FLAG_HIDDEN, !on);
}

void setEnabled(lv_obj_t* o, bool on)
{
    if (on == lv_obj_has_state(o, LV_STATE_DISABLED)) lv_obj_set_state(o, LV_STATE_DISABLED, !on);
}

/* ---------------------------------- Pager ---------------------------------- */

// A swipe always changes by exactly one page, no matter how long or fast it is. So LVGL does not snap, the target page
// is fixed as soon as the finger lets go.
static constexpr int HOME_SLOT  = 1;
static constexpr int SWIPE_MIN  = 35;  // change from this many pixels on
static constexpr int SWIPE_BACK = 35;  // pulled back this far, the swipe counts as cancelled

Pager::Pager(lv_obj_t* parent, int count, uint32_t dotOn, uint32_t dotOff, int dotY)
{
    scroller_ = box(parent, 0, 0, W, H, 0);
    lv_obj_set_style_bg_opa(scroller_, LV_OPA_TRANSP, 0);
    lv_obj_add_flag(scroller_, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_flag(scroller_, LV_OBJ_FLAG_SCROLLABLE, count > 1);
    lv_obj_remove_flag(scroller_, LV_OBJ_FLAG_SCROLL_MOMENTUM);
    lv_obj_set_scroll_dir(scroller_, LV_DIR_HOR);
    lv_obj_set_scrollbar_mode(scroller_, LV_SCROLLBAR_MODE_OFF);
    for (int i = 0; i < count; i++) {
        pages_.push_back(box(scroller_, 0, 0, W, H, 0));
        lv_obj_set_style_bg_opa(pages_[i], LV_OPA_TRANSP, 0);
        slot_.push_back(i);
    }
    if (count == 2) {
        // The other page moves to the side the finger swipes to, this keeps room for it on both
        lv_obj_set_style_bg_opa(box(scroller_, 3 * W - 1, 0, 1, 1, 0), LV_OPA_TRANSP, 0);
    }
    if (count > 1) {
        for (int i = 0; i < count; i++) {
            dots_.push_back(box(parent, 0, 0, 6, 6, dotOff, 6));
            lv_obj_set_style_bg_color(dots_[i], lv_color_hex(dotOn), LV_STATE_CHECKED);
            lv_obj_align(dots_[i], LV_ALIGN_TOP_MID, (2 * i - count + 1) * 7, dotY);
        }
    }
    for (auto code : {LV_EVENT_SCROLL_BEGIN, LV_EVENT_SCROLL, LV_EVENT_SCROLL_END}) {
        lv_obj_add_event_cb(
            scroller_, [](lv_event_t* e) { static_cast<Pager*>(lv_event_get_user_data(e))->onScroll(e); }, code, this);
    }
    show(0);
}

void Pager::place()
{
    for (size_t i = 0; i < pages_.size(); i++) lv_obj_set_x(pages_[i], slot_[i] * W);
    lv_obj_update_layout(scroller_);
}

int Pager::visibleSlot() const
{
    int slot = (lv_obj_get_scroll_x(scroller_) + W / 2) / W;
    return LV_CLAMP(0, slot, slots() - 1);
}

int Pager::current() const
{
    int visible = visibleSlot();
    for (size_t i = 0; i < pages_.size(); i++) {
        if (slot_[i] == visible) return i;
    }
    for (size_t i = 0; i < pages_.size(); i++) {
        if (slot_[i] == target_) return i;
    }
    return 0;
}

// The shown page goes to HOME_SLOT, the others are to its left and right
void Pager::show(int index)
{
    const int n = pages_.size();
    moving_     = true;
    for (int i = 0; i < n; i++) slot_[i] = n >= 3 ? (i - index + HOME_SLOT + n) % n : n == 2 ? HOME_SLOT + (i != index) : 0;
    target_ = n >= 2 ? HOME_SLOT : 0;
    place();
    lv_obj_scroll_to_x(scroller_, target_ * W, LV_ANIM_OFF);
    moving_ = false;
    update();
}

void Pager::onScroll(lv_event_t* e)
{
    if (moving_) return;
    const lv_event_code_t code = lv_event_get_code(e);
    auto* anim                 = code == LV_EVENT_SCROLL_BEGIN ? static_cast<lv_anim_t*>(lv_event_get_param(e)) : nullptr;
    if (anim) lv_anim_set_duration(anim, 200);
    const int n = pages_.size();

    // Take the page at the target to the middle without moving the picture
    auto recenter = [this, n]() {
        if (n < 2 || target_ == HOME_SLOT) return;
        const int shift = target_ - HOME_SLOT;
        moving_         = true;
        for (int& s : slot_) s = n == 2 ? s - shift : (s - shift + n) % n;
        place();
        lv_obj_scroll_by(scroller_, shift * W, 0, LV_ANIM_OFF);
        moving_ = false;
        target_ = HOME_SLOT;
    };

    if (code == LV_EVENT_SCROLL_BEGIN && !anim) {
        // Touched, possibly still during the last change
        lv_anim_delete(scroller_, nullptr);
        recenter();
        dragging_ = true;
        start_ = low_ = high_ = lv_obj_get_scroll_x(scroller_);
    } else if (code == LV_EVENT_SCROLL && dragging_) {
        const int x = lv_obj_get_scroll_x(scroller_);
        low_        = LV_MIN(low_, x);
        high_       = LV_MAX(high_, x);
        if (n == 2 && x != HOME_SLOT * W) {
            const int side = x > HOME_SLOT * W ? HOME_SLOT + 1 : HOME_SLOT - 1;
            int& other     = slot_[slot_[0] == HOME_SLOT ? 1 : 0];
            if (other != side) {
                other   = side;
                moving_ = true;
                place();
                moving_ = false;
            }
        }
    } else if (code == LV_EVENT_SCROLL_END && dragging_) {
        dragging_   = false;
        const int x = lv_obj_get_scroll_x(scroller_);
        int step    = 0;
        if (x - start_ >= SWIPE_MIN && high_ - x < SWIPE_BACK) step = 1;
        if (start_ - x >= SWIPE_MIN && x - low_ < SWIPE_BACK) step = -1;
        target_ = LV_CLAMP(0, target_ + step, slots() - 1);
        lv_obj_scroll_to_x(scroller_, target_ * W, LV_ANIM_ON);
    } else if (code == LV_EVENT_SCROLL_END && !lv_anim_get(scroller_, nullptr)) {
        recenter();
    }
}

void Pager::update()
{
    const int n = pages_.size(), page = current();
    if (dots_.empty() || page == shownDot_) return;
    shownDot_ = page;
    for (int i = 0; i < n; i++) {
        const bool on = i == page;
        lv_obj_set_state(dots_[i], LV_STATE_CHECKED, on);
        lv_obj_set_size(dots_[i], on ? 9 : 6, on ? 9 : 6);
        lv_obj_set_style_translate_y(dots_[i], on ? -1 : 0, 0);
    }
}

/* -------------------------------- StatusBar -------------------------------- */

StatusBar::StatusBar(lv_obj_t* parent, uint32_t color, uint32_t faint) : color_(color), faint_(faint)
{
    lv_obj_t* bar = box(parent, 216, 5, 98, 16, 0);
    lv_obj_set_style_bg_opa(bar, LV_OPA_TRANSP, 0);
    for (int i = 0; i < 4; i++) bars_[i] = box(bar, 78 + i * 5, 11 - i * 3, 3, 3 + i * 3, faint);
    lv_obj_t* shell = box(bar, 46, 2, 23, 12, 0, 3);
    lv_obj_set_style_bg_opa(shell, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(shell, 1, 0);
    lv_obj_set_style_border_color(shell, lv_color_hex(color), 0);
    box(bar, 70, 5, 2, 6, color);
    fill_    = box(bar, 48, 4, 19, 8, color, 1);
    bolt_    = nullptr;
    percent_ = line(bar, 0, 0, 42, &e_f12, color, "", LV_TEXT_ALIGN_RIGHT);
    update();
}

void StatusBar::update()
{
    int rssi    = sys::wifiRssi();
    int level   = rssi == 0 ? 0 : rssi >= -55 ? 4 : rssi >= -67 ? 3 : rssi >= -75 ? 2 : 1;
    int percent = LV_CLAMP(0, sys::batteryPercent(), 100);
    bool charging = sys::batteryCharging();
    if (level != shownBars_) {
        shownBars_ = level;
        for (int i = 0; i < 4; i++) setBgColor(bars_[i], i < level ? color_ : faint_);
    }
    if (percent != shownPercent_ || charging != shownCharging_) {
        shownPercent_  = percent;
        shownCharging_ = charging;
        char text[16];
        lv_snprintf(text, sizeof(text), "%d%%", percent);
        setText(percent_, text);
        lv_obj_set_width(fill_, LV_MAX(2, 19 * percent / 100));
        // Green while charging, red shortly before empty
        setBgColor(fill_, charging ? 0x2E9E44 : percent <= 15 ? 0xE0483E : color_);
    }
}

/* ---------------------------------- Dialog --------------------------------- */

lv_obj_t* question(lv_obj_t* parent, const char* title, const char* text, const char* yes, uint32_t color,
                   std::function<void()> onNo, std::function<void()> onYes)
{
    lv_obj_t* panel = box(parent, 0, 0, W, H, BG);
    lv_obj_add_flag(panel, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_t* t = label(panel, &e_f20, TEXT, title);
    lv_obj_set_width(t, 296);
    lv_obj_set_style_text_align(t, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(t, LV_ALIGN_TOP_MID, 0, 22);
    lv_obj_t* d = label(panel, &e_f14, SOFT, text);
    lv_obj_set_width(d, 296);
    lv_obj_set_style_max_height(d, 72, 0);
    lv_label_set_long_mode(d, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_style_text_align(d, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align_to(d, t, LV_ALIGN_OUT_BOTTOM_MID, 0, 8);
    textButton(panel, 12, 158, 144, 70, BUTTON, TEXT, &e_f16, tr(T::no), std::move(onNo));
    textButton(panel, 164, 158, 144, 70, color, WHITE, &e_f16, yes, std::move(onYes));
    return panel;
}

void Dialog::open(lv_obj_t* parent, const char* title, const char* text, const char* yes, uint32_t color,
                  std::function<void()> action)
{
    close();
    panel_ = question(parent, title, text, yes, color, [this]() { close(); }, [this, action]() {
        close();
        action();
    });
}

void Dialog::close()
{
    if (panel_) lv_obj_delete_async(panel_);
    panel_ = nullptr;
}

/* ---------------------------------- Toast ---------------------------------- */

void Toast::show(lv_obj_t* parent, const char* text)
{
    close();
    label_ = label(parent, &e_f14, BG, text);
    lv_obj_set_style_bg_color(label_, lv_color_hex(TEXT), 0);
    lv_obj_set_style_bg_opa(label_, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(label_, 1, 0);
    lv_obj_set_style_border_color(label_, lv_color_hex(BG), 0);
    lv_obj_set_style_radius(label_, 9, 0);
    lv_obj_set_style_pad_hor(label_, 12, 0);
    lv_obj_set_style_pad_ver(label_, 8, 0);
    // With a maximum width instead of a fixed one LVGL cuts off texts that are just too long for a line
    lv_point_t size;
    lv_text_get_size(&size, text, &e_f14, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    if (size.x > 300 - 2 * 12 - 2) lv_obj_set_width(label_, 300);
    lv_obj_set_style_text_align(label_, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(label_, LV_ALIGN_BOTTOM_MID, 0, -26);
    until_ = lv_tick_get() + 3500;
}

void Toast::update()
{
    if (label_ && static_cast<int32_t>(lv_tick_get() - until_) >= 0) close();
}

void Toast::close()
{
    if (label_) lv_obj_delete(label_);
    label_ = nullptr;
}

}  // namespace kit
