// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// On battery the AI assistant falls asleep when nobody talks to it, and later it switches off.
#pragma once
#include <atomic>
#include <functional>

class IdleTimer {
public:
    std::function<void(bool)> onSleep;  // true = falls asleep, false = wakes up
    std::function<void()> onEnd;        // comes again every second until the device is off

    // In seconds, offAfter 0 = never
    void set(int sleepAfter, int offAfter)
    {
        sleepAfter_ = offAfter && offAfter < sleepAfter ? offAfter : sleepAfter;
        offAfter_   = offAfter;
    }

    // Once per second. counting: battery operation and nobody is talking
    void tick(bool counting)
    {
        if (!counting) return wake();
        const int seconds = ++seconds_;
        if (seconds >= sleepAfter_ && !asleep_.exchange(true) && onSleep) onSleep(true);
        if (offAfter_ && seconds >= offAfter_ && onEnd) onEnd();
    }

    void wake()
    {
        seconds_ = 0;
        if (asleep_.exchange(false) && onSleep) onSleep(false);
    }

private:
    int sleepAfter_ = 0, offAfter_ = 0;
    std::atomic<int> seconds_{0};
    std::atomic<bool> asleep_{false};
};
