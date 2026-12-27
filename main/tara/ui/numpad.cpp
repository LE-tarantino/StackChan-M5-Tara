// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#include "numpad.h"
#include "core/texts.h"
#include "keyboard.h"
#include <cstring>

namespace kit {

static constexpr const char* KEY_SIGN = "+/–";
static constexpr const char* KEY_MIN  = "min";

static std::string minutesAndSeconds(int seconds)
{
    if (seconds < 60) return std::to_string(seconds) + " s";
    return std::to_string(seconds / 60) + " min" + (seconds % 60 ? " " + std::to_string(seconds % 60) + " s" : "");
}

std::string durationText(int seconds)
{
    return seconds < 0 ? tr(T::never) : minutesAndSeconds(seconds);
}

void NumPad::open(lv_obj_t* parent, Options options, std::function<void(int)> action)
{
    close();
    options_ = std::move(options);
    action_  = std::move(action);
    end_     = End::None;
    fresh_   = true;
    minutes_ = -1;
    digits_.clear();
    const int value = options_.value;
    never_          = options_.time && value == options_.never;
    negative_       = !options_.time && value < 0;
    if (!never_) {
        if (options_.time && value >= 60) minutes_ = value / 60;
        const int rest = options_.time ? value % 60 : std::abs(value);
        if (minutes_ < 0 || rest) digits_ = std::to_string(rest);
    }

    panel_ = box(parent, 0, 0, W, H, BG);
    lv_obj_add_flag(panel_, LV_OBJ_FLAG_CLICKABLE);
    backButton(panel_, 4, 4, 46, 44, [this]() { end_ = End::Back; });
    lv_obj_t* field = box(panel_, 54, 4, 262, 44, CARD, 8);
    line(field, 10, 4, 244, &e_f12, TEXT, options_.caption.c_str());
    label_ = line(field, 10, 20, 105, &e_f16, TEXT, "");
    char range[48];
    auto text = [this](int v) { return options_.time ? minutesAndSeconds(v) : std::to_string(v) + options_.unit; };
    lv_snprintf(range, sizeof(range), tr(T::numberRange), text(options_.min).c_str(), text(options_.max).c_str());
    line(field, 118, 23, 136, &e_f12, ACCENT, range, LV_TEXT_ALIGN_RIGHT);

    keys_ = keyMatrix(panel_, 4, 52, 312, 184, &e_f20);
    // LVGL only remembers the pointers, there is at most one number pad open at any time
    static const char* map[20];
    static lv_buttonmatrix_ctrl_t ctrl[16];
    std::vector<const char*> k;
    if (options_.time) {
        k = {"1", "2", "3", SYM_DELETE, "\n", "4", "5", "6", KEY_MIN, "\n", "7", "8", "9", tr(T::never), "\n", "0", tr(T::okKey), ""};
    } else if (options_.min < 0) {
        k = {"1", "2", "3", "\n", "4", "5", "6", "\n", "7", "8", "9", "\n", KEY_SIGN, "0", SYM_DELETE, tr(T::okKey), ""};
    } else {
        k = {"1", "2", "3", "\n", "4", "5", "6", "\n", "7", "8", "9", "\n", SYM_DELETE, "0", tr(T::okKey), ""};
    }
    size_t n = 0;
    for (size_t i = 0; i < k.size(); i++) {
        map[i] = k[i];
        if (!strcmp(k[i], "\n") || !k[i][0]) continue;
        // Only takes effect when released and does not repeat
        ctrl[n++] = static_cast<lv_buttonmatrix_ctrl_t>(1 | LV_BUTTONMATRIX_CTRL_CLICK_TRIG | LV_BUTTONMATRIX_CTRL_NO_REPEAT);
    }
    okKey_ = n - 1;
    ctrl[okKey_] =
        static_cast<lv_buttonmatrix_ctrl_t>((options_.time ? 3 : 1) | LV_BUTTONMATRIX_CTRL_CLICK_TRIG | LV_BUTTONMATRIX_CTRL_CHECKED | LV_BUTTONMATRIX_CTRL_NO_REPEAT);
    lv_buttonmatrix_set_map(keys_, map);
    lv_buttonmatrix_set_ctrl_map(keys_, ctrl);
    // Only e_f16 has the delete symbol
    static lv_font_t withSymbol = e_f20;
    withSymbol.fallback         = &e_f16;
    lv_obj_set_style_text_font(keys_, &withSymbol, LV_PART_ITEMS);
    const auto disabled = static_cast<lv_style_selector_t>(LV_PART_ITEMS) | static_cast<lv_style_selector_t>(LV_STATE_DISABLED);
    lv_obj_set_style_bg_color(keys_, lv_color_hex(BUTTON), disabled);
    lv_obj_set_style_text_opa(keys_, LV_OPA_40, disabled);
    onEvent(keys_, LV_EVENT_VALUE_CHANGED, [this]() { onKey(); });
    show();
}

void NumPad::close()
{
    if (panel_) lv_obj_delete_async(panel_);
    panel_ = label_ = keys_ = nullptr;
}

void NumPad::update()
{
    if (!panel_ || end_ == End::None) return;
    int value;
    const bool ok     = end_ == End::Ok && valid(value);
    const auto action = std::move(action_);
    close();
    if (ok) action(value);
}

bool NumPad::valid(int& value) const
{
    if (never_) {
        value = options_.never;
        return true;
    }
    if (digits_.empty() && minutes_ < 0) return false;
    value = digits_.empty() ? 0 : atoi(digits_.c_str());
    if (minutes_ >= 0) value += minutes_ * 60;
    if (negative_) value = -value;
    return value >= options_.min && value <= options_.max;
}

void NumPad::digit(const char* key)
{
    if (fresh_ || never_) {
        digits_.clear();
        minutes_ = -1;
        never_ = negative_ = false;
    }
    std::string next = digits_ == "0" ? key : digits_ + key;
    // What is beyond the allowed range is not accepted in the first place
    const int limit = !options_.time ? std::max(std::abs(options_.min), std::abs(options_.max)) : minutes_ >= 0 ? 59 : options_.max;
    if (atoi(next.c_str()) <= limit) digits_ = std::move(next);
}

void NumPad::onKey()
{
    const uint32_t id = lv_buttonmatrix_get_selected_button(keys_);
    const char* key   = id == LV_BUTTONMATRIX_BUTTON_NONE ? nullptr : lv_buttonmatrix_get_button_text(keys_, id);
    if (!key || end_ != End::None) return;
    if (id == okKey_) {
        int value;
        if (valid(value)) end_ = End::Ok;
        return;
    }
    if (!strcmp(key, SYM_DELETE)) {
        if (never_ || fresh_) {
            digits_.clear();
            minutes_ = -1;
            never_ = negative_ = false;
        } else if (!digits_.empty()) {
            digits_.pop_back();
        } else if (minutes_ >= 0) {
            digits_  = std::to_string(minutes_);
            minutes_ = -1;
        } else {
            negative_ = false;
        }
    } else if (!strcmp(key, KEY_SIGN)) {
        negative_ = !negative_;
    } else if (!strcmp(key, KEY_MIN)) {
        // The number before were minutes
        const int minutes = atoi(digits_.c_str());
        if (never_ || minutes_ >= 0 || digits_.empty() || minutes * 60 > options_.max) return;
        minutes_ = minutes;
        digits_.clear();
    } else if (options_.time && !strcmp(key, tr(T::never))) {
        never_ = true;
        digits_.clear();
        minutes_ = -1;
    } else {
        digit(key);
    }
    fresh_ = false;
    show();
}

void NumPad::show()
{
    std::string text;
    if (never_) {
        text = tr(T::never);
    } else if (options_.time) {
        if (minutes_ >= 0) text = std::to_string(minutes_) + " min";
        if (!digits_.empty()) text += (text.empty() ? "" : " ") + digits_ + " s";
    } else {
        text = (negative_ ? "-" : "") + digits_ + (digits_.empty() ? "" : options_.unit);
    }
    setText(label_, text.empty() ? "_" : text.c_str());
    int value;
    if (valid(value)) {
        lv_buttonmatrix_clear_button_ctrl(keys_, okKey_, LV_BUTTONMATRIX_CTRL_DISABLED);
    } else {
        lv_buttonmatrix_set_button_ctrl(keys_, okKey_, LV_BUTTONMATRIX_CTRL_DISABLED);
    }
}

}  // namespace kit
