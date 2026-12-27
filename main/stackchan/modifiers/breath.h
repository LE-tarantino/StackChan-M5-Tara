/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once
#include "../modifiable.h"
#include <hal/hal.h>
#include <cstdint>
#include <cmath>

namespace stackchan {

/**
 * @brief
 *
 */
class BreathModifier : public Modifier {
public:
    /**
     * @param destroyAfterMs duration (0 = forever)
     * @param amplitude amplitude of the breathing in pixels
     * @param breathCycleMs period of one breath (in and out)
     * @param updateIntervalMs update interval
     */
    BreathModifier(uint32_t destroyAfterMs = 0, int amplitude = 16, uint32_t breathCycleMs = 6600,
                   uint32_t updateIntervalMs = 600)
        : _amplitude(amplitude), _breath_cycle_ms(breathCycleMs), _update_interval_ms(updateIntervalMs)
    {
        _start_tick = GetHAL().millis();
        if (destroyAfterMs > 0) {
            _destroy_at   = _start_tick + destroyAfterMs;
            _has_lifetime = true;
        }
    }

    void _update(Modifiable& stackchan) override
    {
        if (!stackchan.hasAvatar()) return;

        uint32_t now = GetHAL().millis();

        // Destruction
        if (_has_lifetime && now >= _destroy_at) {
            reset_position(stackchan.avatar());  // back to the original place before the destruction
            requestDestroy();
            return;
        }

        if (now - _last_update_tick < _update_interval_ms) {
            return;
        }
        _last_update_tick = now;

        // The offset follows a sine wave:
        // (now - _start_tick) / cycle is the progress, times 2 PI for sin
        float phase   = (float)((now - _start_tick) % _breath_cycle_ms) / _breath_cycle_ms;
        float sin_val = sinf(phase * 2.0f * M_PI);

        // Current offset
        int current_offset = static_cast<int>(sin_val * _amplitude);

        // Apply the change of the offset
        apply_relative_offset(stackchan.avatar(), current_offset);
    }

private:
    void apply_relative_offset(avatar::Avatar& avatar, int new_offset)
    {
        // How far to move this time
        int delta = new_offset - _last_applied_offset;
        if (delta == 0) return;

        // Move all parts of the face
        move_component(avatar.leftEye(), delta);
        move_component(avatar.rightEye(), delta);
        move_component(avatar.mouth(), delta);

        _last_applied_offset = new_offset;
    }

    void move_component(avatar::Feature& comp, int delta_y)
    {
        auto pos = comp.getPosition();
        pos.y += delta_y;
        comp.setPosition(pos);
    }

    void reset_position(avatar::Avatar& avatar)
    {
        // Set the offset back to zero
        apply_relative_offset(avatar, 0);
    }

    int _amplitude;
    uint32_t _breath_cycle_ms;
    uint32_t _update_interval_ms;
    uint32_t _start_tick       = 0;
    uint32_t _last_update_tick = 0;
    uint32_t _destroy_at       = 0;
    bool _has_lifetime         = false;

    int _last_applied_offset = 0;  // offset applied last, for the change
};

}  // namespace stackchan
