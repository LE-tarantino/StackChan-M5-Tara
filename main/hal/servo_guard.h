// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// Recognizes from the readings of a servo whether it is blocked or too hot. Without access to the device, so that it
// can be tested on a PC. Positions are raw values of the servo, one step is 0.3125 degrees.
#pragma once
#include <cstdint>
#include <cstdlib>

struct ServoSample {
    int position, current, load, celsius;
};

class ServoGuard {
public:
    enum class Verdict { Ok, Stalled, Hot };

    // confirm: this many suspicious readings in a row count as blocked
    explicit ServoGuard(int confirm) : confirm_(confirm) {}

    Verdict check(uint32_t now, int target, const ServoSample& s)
    {
        if (s.celsius >= HOT) hot_ = true;
        if (s.celsius < COOL) hot_ = false;
        if (hot_) return Verdict::Hot;

        const int delta = target - s.position;
        const int side  = delta > 0 ? 1 : -1;
        if (std::abs(delta) < NEAR) {
            reset();
            return Verdict::Ok;
        }
        if (!known_ || side != direction_ || std::abs(s.position - last_.position) > STUCK) {
            // It moves or has only just started
            hits_       = 0;
            stuckSince_ = now;
        } else {
            const bool strained = std::abs(s.current) >= CURRENT || std::abs(s.load) >= LOAD ||
                                  std::abs(s.current) - std::abs(last_.current) >= CURRENT_RISE ||
                                  std::abs(s.load) - std::abs(last_.load) >= LOAD_RISE;
            if (strained) hits_++;
        }
        known_     = true;
        direction_ = side;
        last_      = s;
        // Something that does not move without a high current is stuck somewhere, too
        return hits_ >= confirm_ || (std::abs(delta) >= FAR && now - stuckSince_ >= STUCK_MS) ? Verdict::Stalled : Verdict::Ok;
    }

    void reset()
    {
        known_ = false;
        hits_  = 0;
    }
    bool hot() const { return hot_; }
    int direction() const { return direction_; }  // where it wanted to go when it was blocked

    static constexpr int HOT = 65, COOL = 55;  // degrees Celsius

private:
    // Limits for current and load as in the stall protection of the factory firmware
    static constexpr int NEAR = 8, FAR = 16, STUCK = 1;
    static constexpr int CURRENT = 350, LOAD = 650, CURRENT_RISE = 80, LOAD_RISE = 150;
    static constexpr uint32_t STUCK_MS = 1500;

    const int confirm_;
    ServoSample last_{};
    bool known_ = false, hot_ = false;
    int direction_ = 0, hits_ = 0;
    uint32_t stuckSince_ = 0;
};
