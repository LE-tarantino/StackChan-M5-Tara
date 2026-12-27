// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// When the battery warns. Without access to the device, so that it can be tested on a PC.
#pragma once
#include <cstdint>

enum class BatteryAlert : uint8_t { None, Low, Critical };

class BatteryWatch {
public:
    // onBattery: no cable is connected
    BatteryAlert update(int percent, bool onBattery)
    {
        // The reading fluctuates by one percent. A level therefore ends slightly higher than it begins.
        const bool critical = percent < CRITICAL + (alert_ == BatteryAlert::Critical ? SLACK : 0);
        const bool low      = percent < LOW + (alert_ != BatteryAlert::None ? SLACK : 0);
        alert_              = !onBattery ? BatteryAlert::None
                              : critical ? BatteryAlert::Critical
                              : low      ? BatteryAlert::Low
                                         : BatteryAlert::None;
        return alert_;
    }

    bool toneDue(uint32_t now) const { return alert_ == BatteryAlert::Critical && (!toned_ || now - tonedAt_ >= TONE_MS); }
    void toned(uint32_t now)
    {
        toned_   = true;
        tonedAt_ = now;
    }

private:
    static constexpr int LOW = 20, CRITICAL = 10, SLACK = 2;
    static constexpr uint32_t TONE_MS = 2 * 60 * 1000;

    BatteryAlert alert_ = BatteryAlert::None;
    bool toned_         = false;
    uint32_t tonedAt_   = 0;
};
