// SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// Tells tapping from stroking on the three touch areas of the head. Without hardware, so that it can be tested on a PC.
#pragma once
#include <algorithm>
#include <cstdint>

enum class HeadPetGesture { None, Press, Tap, Release, SwipeForward, SwipeBackward };

class HeadGestureRecognizer {
public:
    static constexpr uint32_t PERIOD_MS = 30;  // between two readings

    // Takes the strength (0 to 3) of the three areas. Every touch ends with Tap or Release.
    // The sensor also reports touches that nobody made, for example while the head moves or the camera runs. They last
    // up to two seconds and wander over the areas, but never get stronger than 2. A finger reaches 3.
    HeadPetGesture update(const uint8_t (&strength)[3], uint32_t now)
    {
        const int total = strength[0] + strength[1] + strength[2];
        if (total == 0) {
            if (!touched_) return HeadPetGesture::None;
            // One empty reading can be the gap between two areas, or a weak contact
            if (++empty_ < 2) return HeadPetGesture::None;
            touched_       = false;
            const bool tap = firm() && !swiped_ && readings_ >= 2 && last_ - start_ <= TAP_MAX_MS;
            return tap ? HeadPetGesture::Tap : HeadPetGesture::Release;
        }

        const int position = (strength[2] - strength[0]) * 100 / total;  // -100 front to 100 back
        empty_             = 0;
        last_              = now;
        if (!touched_) {
            touched_  = true;
            swiped_   = false;
            readings_ = 1;
            start_    = now;
            first_    = position;
            std::copy_n(strength, 3, peak_);
            return HeadPetGesture::Press;
        }
        readings_++;
        for (int i = 0; i < 3; i++) peak_[i] = std::max(peak_[i], strength[i]);
        if (swiped_ || !firm() || (position - first_ <= SWIPE_MIN && first_ - position <= SWIPE_MIN)) return HeadPetGesture::None;
        swiped_ = true;
        return position > first_ ? HeadPetGesture::SwipeForward : HeadPetGesture::SwipeBackward;
    }

    // The last touch, for the log
    const uint8_t (&peak() const)[3] { return peak_; }
    uint32_t duration() const { return last_ - start_; }
    bool stroked() const { return swiped_; }
    bool firm() const { return std::max({peak_[0], peak_[1], peak_[2]}) == 3; }

private:
    // A finger that settles between two areas moves the position by up to 50, a stroke to the next area by 100
    static constexpr int SWIPE_MIN       = 60;
    static constexpr uint32_t TAP_MAX_MS = 1000;  // a hand that rests on the head is no tap

    bool touched_ = false, swiped_ = false;
    int empty_ = 0, readings_ = 0, first_ = 0;
    uint8_t peak_[3] = {};
    uint32_t start_ = 0, last_ = 0;
};
