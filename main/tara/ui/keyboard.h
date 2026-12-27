// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// On-screen keyboard with an input field across the whole screen: letters, digits and special characters
#pragma once
#include "kit.h"

namespace kit {

// Keys in the look of the settings
// Action for a key matrix. Keys count when released, and holding one repeats it without counting the release again.
void onKeys(lv_obj_t* matrix, std::function<void()> action);
lv_obj_t* keyMatrix(lv_obj_t* parent, int x, int y, int w, int h, const lv_font_t* font);
// Input with a cursor. The end stays visible, text that is too long is shortened at the front.
void showTyped(lv_obj_t* label, const std::string& text, size_t limit);
void eraseLast(std::string& text);  // deletes a character, even if it consists of several bytes

// The objects belong to parent. The actions may only clear parent after the key event.
class Keyboard {
public:
    struct Options {
        std::string caption;
        const char* back;  // label, nullptr = back arrow
        const char* ok;
        size_t maxBytes = 64;
    };
    Keyboard(lv_obj_t* parent, const Options& options, std::function<void()> onBack,
             std::function<void(const std::string&)> onOk);
    Keyboard(const Keyboard&)            = delete;
    Keyboard& operator=(const Keyboard&) = delete;

private:
    std::string input_;
    std::string ok_;
    size_t max_;
    std::function<void(const std::string&)> onOk_;
    lv_obj_t *label_, *keys_;
    int layer_  = 0;
    bool shift_ = false;

    void mapKeys();
    void onKey();
};

}  // namespace kit
