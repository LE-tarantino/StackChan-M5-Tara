// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// Number pad across the whole screen for numbers and times. Only what is within the allowed range can be applied.
#pragma once
#include "kit.h"

namespace kit {

// For example "45 s", "2 min", "1 min 30 s" or "never"
std::string durationText(int seconds);

class NumPad {
public:
    struct Options {
        std::string caption;
        int value, min, max;
        const char* unit = "%";
        bool time        = false;  // seconds, entered in minutes and seconds
        int never        = 0;      // with time: this value means "never" and gets a key of its own
    };
    void open(lv_obj_t* parent, Options options, std::function<void(int)> action);
    // Runs the action, never from within a key event. It may clear parent.
    void update();
    void close();
    bool isOpen() const { return panel_ != nullptr; }

private:
    enum class End { None, Back, Ok };
    Options options_{};
    std::function<void(int)> action_;
    lv_obj_t *panel_ = nullptr, *label_ = nullptr, *keys_ = nullptr;
    End end_ = End::None;
    uint32_t okKey_ = 0;
    std::string digits_;
    int minutes_ = -1;      // with time: already confirmed as minutes, -1 = none
    bool negative_ = false, never_ = false;
    bool fresh_ = true;     // the first digit replaces the previous value

    bool valid(int& value) const;
    void onKey();
    void digit(const char* key);
    void show();
};

}  // namespace kit
