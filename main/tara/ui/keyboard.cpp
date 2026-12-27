// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#include "keyboard.h"
#include "core/texts.h"
#include <cstring>

namespace kit {

lv_obj_t* keyMatrix(lv_obj_t* parent, int x, int y, int w, int h, const lv_font_t* font)
{
    lv_obj_t* k = lv_buttonmatrix_create(parent);
    lv_obj_remove_style_all(k);
    lv_obj_set_pos(k, x, y);
    lv_obj_set_size(k, w, h);
    lv_obj_set_style_pad_row(k, 3, 0);
    lv_obj_set_style_pad_column(k, 3, 0);
    lv_obj_set_style_text_font(k, font, LV_PART_ITEMS);
    lv_obj_set_style_text_color(k, lv_color_hex(TEXT), LV_PART_ITEMS);
    lv_obj_set_style_bg_opa(k, LV_OPA_COVER, LV_PART_ITEMS);
    lv_obj_set_style_bg_color(k, lv_color_hex(CARD), LV_PART_ITEMS);
    lv_obj_set_style_radius(k, 6, LV_PART_ITEMS);
    const lv_style_selector_t checked = static_cast<lv_style_selector_t>(LV_PART_ITEMS) | static_cast<lv_style_selector_t>(LV_STATE_CHECKED);
    const lv_style_selector_t pressed = static_cast<lv_style_selector_t>(LV_PART_ITEMS) | static_cast<lv_style_selector_t>(LV_STATE_PRESSED);
    lv_obj_set_style_bg_color(k, lv_color_hex(PRIMARY), checked);
    lv_obj_set_style_text_color(k, lv_color_hex(WHITE), checked);
    lv_obj_set_style_bg_color(k, lv_color_hex(dark() ? 0x5A539A : 0x9C95D0), pressed);
    return k;
}

void onKeys(lv_obj_t* matrix, std::function<void()> action)
{
    auto repeated = std::make_shared<bool>(false);
    onEvent(matrix, LV_EVENT_PRESSED, [repeated]() { *repeated = false; });
    onEvent(matrix, LV_EVENT_VALUE_CHANGED, [repeated, action = std::move(action)]() {
        lv_indev_t* indev = lv_indev_active();
        const bool held   = indev && lv_indev_get_state(indev) == LV_INDEV_STATE_PRESSED;
        if (!held && *repeated) return;
        *repeated = held;
        action();
    });
}

void showTyped(lv_obj_t* label, const std::string& typed, size_t limit)
{
    std::string text = typed;
    if (text.size() > limit) {
        size_t cut = text.size() - limit;
        while (cut < text.size() && (text[cut] & 0xC0) == 0x80) cut++;
        text = "…" + text.substr(cut);
    }
    text += "_";
    setText(label, text.c_str());
}

void eraseLast(std::string& text)
{
    while (!text.empty() && (text.back() & 0xC0) == 0x80) text.pop_back();
    if (!text.empty()) text.pop_back();
}

static const int KEY_ROWS = 4;
static const char* const LAYERS[][30] = {
    // QWERTZ
    {"q", "w", "e", "r", "t", "z", "u", "i", "o", "p", "a", "s", "d", "f", "g", "h", "j", "k", "l", SYM_DELETE,
     SYM_SHIFT, "y", "x", "c", "v", "b", "n", "m", "-", "."},
    {"1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "@", "#", "$", "%", "&", "/", "(", ")", "=", SYM_DELETE,
     "!", "?", "+", "*", ":", ";", "_", "-", ",", "."},
    {"[", "]", "{", "}", "<", ">", "\\", "|", "~", "^", "\"", "'", "`", "´", "€", "§", "°", "£", "ñ", SYM_DELETE,
     "ä", "ö", "ü", "ß", "Ä", "Ö", "Ü", "é", "è", "à"},
};
static const char* const PORTUGUESE[10] = {"ã", "õ", "ç", "á", "é", "í", "ó", "ú", "â", "ê"};  // instead of the last row
static const char* map[30 + KEY_ROWS - 1 + 3 + 1];
static char upper[30][2];
static lv_buttonmatrix_ctrl_t ctrl[33];

void Keyboard::mapKeys()
{
    const bool portuguese = currentLanguage() >= 4;
    int m = 0;
    for (int i = 0; i < 30; i++) {
        const char* k = LAYERS[layer_][i];
        if (layer_ == 0 && currentLanguage() != 0) k = !strcmp(k, "z") ? "y" : !strcmp(k, "y") ? "z" : k;  // QWERTY
        if (layer_ == 0 && shift_ && k[0] >= 'a' && k[0] <= 'z') {
            upper[i][0] = k[0] - 32;
            k           = upper[i];
        }
        if (layer_ == 2 && i >= 20 && portuguese) k = PORTUGUESE[i - 20];
        map[m++] = k;
        if (i % 10 == 9) map[m++] = "\n";
        ctrl[i] = static_cast<lv_buttonmatrix_ctrl_t>(1 | LV_BUTTONMATRIX_CTRL_CLICK_TRIG);
    }
    map[m++] = layer_ == 0 ? "123" : layer_ == 1 ? portuguese ? "[]ãç" : "[]äö" : "abc";
    map[m++] = tr(T::space);
    map[m++] = ok_.c_str();
    map[m]   = "";
    ctrl[30] = static_cast<lv_buttonmatrix_ctrl_t>(2 | LV_BUTTONMATRIX_CTRL_CLICK_TRIG | LV_BUTTONMATRIX_CTRL_NO_REPEAT);
    ctrl[31] = static_cast<lv_buttonmatrix_ctrl_t>(4 | LV_BUTTONMATRIX_CTRL_CLICK_TRIG | LV_BUTTONMATRIX_CTRL_NO_REPEAT);
    ctrl[32] = static_cast<lv_buttonmatrix_ctrl_t>(4 | LV_BUTTONMATRIX_CTRL_CLICK_TRIG | LV_BUTTONMATRIX_CTRL_CHECKED | LV_BUTTONMATRIX_CTRL_NO_REPEAT);
    if (layer_ == 0) {
        ctrl[20] = static_cast<lv_buttonmatrix_ctrl_t>(1 | LV_BUTTONMATRIX_CTRL_CLICK_TRIG | LV_BUTTONMATRIX_CTRL_NO_REPEAT | (shift_ ? LV_BUTTONMATRIX_CTRL_CHECKED : 0));
    }
    lv_buttonmatrix_set_map(keys_, map);
    lv_buttonmatrix_set_ctrl_map(keys_, ctrl);
}

Keyboard::Keyboard(lv_obj_t* parent, const Options& options, std::function<void()> onBack,
                   std::function<void(const std::string&)> onOk)
    : ok_(options.ok), max_(options.maxBytes), onOk_(std::move(onOk))
{
    int wide = 46;
    if (options.back) {
        lv_point_t text;
        lv_text_get_size(&text, options.back, &e_f14, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
        wide = text.x + 16;
        textButton(parent, 4, 4, wide, 44, BUTTON, TEXT, &e_f14, options.back, std::move(onBack));
    } else {
        backButton(parent, 4, 4, wide, 44, std::move(onBack));
    }
    lv_obj_t* field = box(parent, wide + 8, 4, W - wide - 12, 44, CARD, 8);
    line(field, 10, 4, W - wide - 30, &e_f12, TEXT, options.caption.c_str());
    label_ = line(field, 10, 20, W - wide - 30, &e_f16, TEXT, "");
    keys_  = keyMatrix(parent, 4, 52, 312, 184, &e_f16);
    mapKeys();
    onKeys(keys_, [this]() { onKey(); });
    // Passwords are shown in plain text, otherwise typing errors on the small keys cannot be found
    showTyped(label_, input_, 20);
}

void Keyboard::onKey()
{
    const uint32_t id = lv_buttonmatrix_get_selected_button(keys_);
    if (id == LV_BUTTONMATRIX_BUTTON_NONE) return;
    const char* raw = lv_buttonmatrix_get_button_text(keys_, id);
    if (!raw) return;
    const std::string key = raw;
    if (id == 32) {
        const auto action = onOk_;  // a copy, the action may replace the keyboard
        return action(std::string(input_));
    }
    if (id == 30) {
        layer_ = (layer_ + 1) % 3;
        shift_ = false;
        return mapKeys();
    }
    if (key == SYM_SHIFT) {
        shift_ = !shift_;
        return mapKeys();
    }
    if (key == SYM_DELETE) {
        eraseLast(input_);
    } else {
        const std::string add = id == 31 ? " " : key;
        if (input_.size() + add.size() <= max_) input_ += add;
        if (shift_) {
            shift_ = false;
            mapKeys();
        }
    }
    showTyped(label_, input_, 20);
}

}  // namespace kit
