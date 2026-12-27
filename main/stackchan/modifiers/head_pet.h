/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once
#include "../modifiable.h"
#include "../avatar/decorators/decorators.h"
#include "../utils/random.h"
#include <smooth_ui_toolkit.hpp>
#include <hal/hal.h>
#include <cstdint>
#include <functional>
#include <memory>

namespace stackchan {

/**
 * @brief
 *
 */
class HeadPetModifier : public Modifier {
public:
    // sure: false if it may have been a disturbance, because the touch was light or the servos were running
    HeadPetModifier(std::function<void(bool sure)> onTap = {}, uint32_t restoreDelayMs = 3000)
        : _on_tap(std::move(onTap)), _restore_delay_ms(restoreDelayMs)
    {
        // Connect the signals
        _signal_connection = GetHAL().onHeadPetGesture.connect([this](HeadPetGesture gesture) {
            if (gesture == HeadPetGesture::SwipeForward || gesture == HeadPetGesture::SwipeBackward) {
                _event_swipe = true;
            } else if (gesture == HeadPetGesture::Release) {
                _event_release = true;
            } else if (gesture == HeadPetGesture::Press) {
                _event_press = true;
            } else if (gesture == HeadPetGesture::Tap || gesture == HeadPetGesture::LightTap) {
                _is_light_tap = gesture == HeadPetGesture::LightTap;
                _event_tap    = true;
            }
        });
    }

    ~HeadPetModifier()
    {
        GetHAL().onHeadPetGesture.disconnect(_signal_connection);
    }

    void _update(Modifiable& stackchan) override
    {
        uint32_t now = GetHAL().millis();

        // Being petted
        if (_event_swipe) {
            _event_swipe = false;
            handle_swipe(stackchan);
            // As long as it is petted, the recovery is postponed
            _is_waiting_restore = false;
        }

        if (_event_press) {
            _event_press    = false;
            _moved_at_press = stackchan.motion().isMoving();
        }

        // The callback runs here and not in the task of the sensor, so it may use the display
        if (_event_tap) {
            _event_tap = false;
            if (_on_tap) _on_tap(!_is_light_tap && !_moved_at_press && !stackchan.motion().isMoving());
        }

        // The hand has let go
        if (_event_release) {
            _event_release = false;
            if (_in_happy_state) {
                _is_waiting_restore = true;
                _restore_tick       = now + _restore_delay_ms;
            }
        }

        // Recovery
        if (_is_waiting_restore && now >= _restore_tick) {
            _is_waiting_restore = false;
            restore_original_state(stackchan);
        }
    }

    // The head belongs somewhere else now, so do not turn it back to where it was before the petting
    void setRestoreAngles(int yaw, int pitch)
    {
        _prev_yaw   = yaw;
        _prev_pitch = pitch;
    }

private:
    void handle_swipe(Modifiable& stackchan)
    {
        auto& avatar = stackchan.avatar();

        // Remember the original state when it becomes happy
        if (!_in_happy_state) {
            _in_happy_state = true;
            _prev_emotion   = avatar.getEmotion();
            auto angles     = stackchan.motion().getCurrentAngles();
            _prev_yaw       = angles.x;
            _prev_pitch     = angles.y;
        }

        // Face
        avatar.setEmotion(avatar::Emotion::Happy);

        // Add the heart
        int duration = Random::getInstance().getInt(1500, 2500);
        avatar.removeDecorator(_heart_decorator_id);
        avatar.removeDecorator(_shy_decorator_id);
        _heart_decorator_id =
            avatar.addDecorator(std::make_unique<avatar::HeartDecorator>(lv_screen_active(), duration, 500));
        _shy_decorator_id = avatar.addDecorator(std::make_unique<avatar::ShyDecorator>(lv_screen_active(), duration));

        // Movement
        perform_pet_motion(stackchan);
    }

    void restore_original_state(Modifiable& stackchan)
    {
        if (!_in_happy_state) {
            return;
        }

        stackchan.avatar().setEmotion(_prev_emotion);
        stackchan.motion().moveWithSpeed(_prev_yaw, _prev_pitch, 200);

        _in_happy_state = false;
    }

    void perform_pet_motion(Modifiable& stackchan)
    {
        auto& motion = stackchan.motion();
        if (motion.isModifyLocked() || motion.isMoving()) {
            return;
        }

        int action = Random::getInstance().getInt(0, 2);
        int speed  = Random::getInstance().getInt(300, 500);

        int32_t target_yaw   = _prev_yaw;
        int32_t target_pitch = _prev_pitch;

        switch (action) {
            case 0:  // raise the head
                target_pitch += Random::getInstance().getInt(150, 250);
                target_yaw += Random::getInstance().getInt(-50, 50);
                break;
            case 1:  // tilt the head
                target_pitch -= Random::getInstance().getInt(0, 50);
                target_yaw += (Random::getInstance().getInt(0, 1) == 0 ? 150 : -150);
                break;
            case 2:  // very happy
                target_pitch += Random::getInstance().getInt(250, 400);
                break;
        }

        // Keep within a natural range
        target_pitch = uitk::clamp(target_pitch, 0, 540);
        target_yaw   = uitk::clamp(target_yaw, -512, 512);

        motion.moveWithSpeed(target_yaw, target_pitch, speed);
    }

    // Signals
    int _signal_connection;
    volatile bool _event_swipe   = false;
    volatile bool _event_release = false;
    volatile bool _event_tap     = false;
    volatile bool _event_press   = false;
    volatile bool _is_light_tap  = false;
    bool _moved_at_press         = false;
    std::function<void(bool sure)> _on_tap;

    // State machine
    bool _in_happy_state     = false;
    bool _is_waiting_restore = false;
    uint32_t _restore_tick   = 0;
    uint32_t _restore_delay_ms;
    int _heart_decorator_id = -1;
    int _shy_decorator_id   = -1;

    // Remembered state
    avatar::Emotion _prev_emotion = avatar::Emotion::Neutral;
    int32_t _prev_yaw             = 0;
    int32_t _prev_pitch           = 0;
};

}  // namespace stackchan
