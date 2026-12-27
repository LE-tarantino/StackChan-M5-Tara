/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once
#include "../modifiable.h"
#include "../utils/random.h"
#include <hal/hal.h>
#include <algorithm>
#include <cstdint>

namespace stackchan {

/**
 * @brief
 *
 */
class BlinkModifier : public Modifier {
public:
    /**
     * @param destroyAfterMs stop blinking and destroy after this time (0 = never)
     * @param openIntervalMs how long the eyes stay open
     * @param closeIntervalMs how long the eyes stay closed (a moment)
     */
    BlinkModifier(uint32_t destroyAfterMs = 0, uint32_t openIntervalMs = 5200, uint32_t closeIntervalMs = 200)
        : _open_interval_ms(openIntervalMs), _close_interval_ms(closeIntervalMs)
    {
        uint32_t now = GetHAL().millis();

        // Time of destruction
        if (destroyAfterMs > 0) {
            _destroy_at   = now + destroyAfterMs;
            _has_lifetime = true;
        }

        // Begin with open eyes that are about to close
        _state           = State::OPEN;
        _next_state_tick = now + _open_interval_ms;
    }

    void resyncEyeWeights()
    {
        _needs_resync = true;
    }

    void _update(Modifiable& stackchan) override
    {
        if (!stackchan.hasAvatar() || stackchan.avatar().isModifyLocked()) {
            return;
        }

        uint32_t now = GetHAL().millis();

        // 1. Destruction
        if (_has_lifetime && now >= _destroy_at) {
            // The eyes must be open before the destruction
            if (_state == State::CLOSED) {
                apply_eye_weights(stackchan, _left_eye_weight, _right_eye_weight);
            }
            requestDestroy();
            return;
        }

        // 2. Take over a changed weight.
        // While the eyes are closed it is only remembered and applied when they open
        if (_needs_resync) {
            _needs_resync     = false;
            _left_eye_weight  = stackchan.avatar().leftEye().getWeight();
            _right_eye_weight = stackchan.avatar().rightEye().getWeight();
        }

        // 3. State machine
        if (now >= _next_state_tick) {
            if (_state == State::OPEN) {
                // open -> closed
                _state           = State::CLOSED;
                _next_state_tick = now + _close_interval_ms;

                // Remember the current weight when closing (it may have been changed from outside)
                _left_eye_weight  = stackchan.avatar().leftEye().getWeight();
                _right_eye_weight = stackchan.avatar().rightEye().getWeight();

                // An eye that is already closed further, such as while winking, stays that way
                apply_eye_weights(stackchan, std::min(_left_eye_weight, 25), std::min(_right_eye_weight, 25));
            } else {
                // closed -> open
                _state = State::OPEN;
                // A little randomness in the open time looks more natural
                uint32_t jitter  = Random::getInstance().getInt(0, 500);
                _next_state_tick = now + _open_interval_ms + jitter;

                apply_eye_weights(stackchan, _left_eye_weight, _right_eye_weight);
            }
        }
    }

private:
    enum class State { OPEN, CLOSED };

    void apply_eye_weights(Modifiable& stackchan, int left, int right)
    {
        stackchan.avatar().leftEye().setWeight(left);
        stackchan.avatar().rightEye().setWeight(right);
    }

    State _state;
    uint32_t _next_state_tick = 0;
    uint32_t _open_interval_ms;
    uint32_t _close_interval_ms;

    uint32_t _destroy_at  = 0;
    bool _has_lifetime    = false;
    bool _needs_resync    = false;
    int _left_eye_weight  = 100;
    int _right_eye_weight = 100;
};

}  // namespace stackchan
