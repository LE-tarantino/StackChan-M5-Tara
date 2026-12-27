/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */
#include "hal.h"
#include "servo_guard.h"
#include "drivers/FTServo_Arduino/src/SCSCL.h"
#include <device/leds.h>
#include <stackchan/stackchan.h>
#include <smooth_ui_toolkit.hpp>
#include <mooncake_log.h>
#include <core/stored.h>
#include <algorithm>

using namespace smooth_ui_toolkit;
using namespace stackchan::motion;

static SCSCL _scs_bus;

struct ServoConfig_t {
    int id             = -1;
    int defaultZeroPos = 0;
    Vector2i angleLimit;
    Vector2i rawPosLimit;
    std::string settingNs;
    std::string settingZeroPositionKey;
    int stallConfirmSamples = 2;
};

class ScsServo : public Servo {
public:
    static inline const std::string _tag = "ScsServo";

    ScsServo(const ServoConfig_t& config) : _config(config), _runtime_raw_pos_limit(config.rawPosLimit), _guard(config.stallConfirmSamples)
    {
    }

    void init() override
    {
        reset_runtime_limits();
        set_angle_limit(_config.angleLimit);
        get_zero_pos_from_nvs();
        Servo::init();
    }

    void get_zero_pos_from_nvs()
    {
        _zero_pos     = _config.defaultZeroPos;
        bool is_valid = false;

        {
            int nvs_zero_pos = stored::number(_config.settingNs.c_str(), _config.settingZeroPositionKey.c_str(), -1);

            // Limit check
            if (nvs_zero_pos >= _config.rawPosLimit.x && nvs_zero_pos <= _config.rawPosLimit.y) {
                _zero_pos = nvs_zero_pos;
                is_valid  = true;
                mclog::tagInfo(_tag, "id: {} get zero pos: {} from settings", _config.id, _zero_pos);
            } else {
                is_valid = false;
                mclog::tagWarn(_tag, "id: {} get invalid zero pos: {} from settings", _config.id, nvs_zero_pos);
            }
        }

        if (!is_valid) {
            _zero_pos = _config.defaultZeroPos;
            mclog::tagInfo(_tag, "id: {} override zero pos to default: {}", _config.id, _zero_pos);

            stored::setNumber(_config.settingNs.c_str(), _config.settingZeroPositionKey.c_str(), _zero_pos);
        }
    }

    void update() override
    {
        Servo::update();
        protect();
    }

    void set_angle_impl(int angle) override
    {
        if (_guard.hot()) {
            return;
        }

        // The spring animation may overshoot its target
        angle            = uitk::clamp(angle, getAngleLimit().x, getAngleLimit().y);
        int mapped_angle = _zero_pos + angle * 16 / 5 / 10;  // one step is 0.3125 degrees, 0.3125 = 5/16
        mapped_angle     = uitk::clamp(mapped_angle, _runtime_raw_pos_limit.x, _runtime_raw_pos_limit.y);

        _target_raw_pos = mapped_angle;
        _command_tick   = GetHAL().millis();
        _active         = true;
        _scs_bus.WritePos(_config.id, mapped_angle, 20, 0);
    }

    int getCurrentAngle() override
    {
        int current_pos = _scs_bus.ReadPos(_config.id);
        if (!is_raw_pos_valid(current_pos)) {
            int fallback_angle = uitk::clamp(Servo::getCurrentAngle(), getAngleLimit().x, getAngleLimit().y);
            mclog::tagWarn(_tag, "id: {} ignore invalid current pos: {}, fallback angle: {}", _config.id, current_pos,
                           fallback_angle);
            return fallback_angle;
        }

        int angle = raw_pos_to_angle(current_pos);
        angle     = uitk::clamp(angle, getAngleLimit().x, getAngleLimit().y);
        // mclog::tagInfo(_tag, "id: {} current pos: {} angle: {}", _id, current_pos, angle);
        return angle;
    }

    bool is_moving_impl() override
    {
        int moving = _scs_bus.ReadMove(_config.id);
        // mclog::tagInfo(_tag, "id: {} moving: {}", _id, moving);
        return moving > 0;  // -1 is a read error, that must not keep the torque on
    }

    void setTorqueEnabled(bool enabled) override
    {
        Servo::setTorqueEnabled(enabled);
        _scs_bus.EnableTorque(_config.id, enabled ? 1 : 0);
        // mclog::tagInfo(_tag, "id: {} set torque: {}", _id, enabled);
    }

    bool getTorqueEnabled() override
    {
        int torque_enable = _scs_bus.ReadToqueEnable(_config.id);
        // mclog::tagInfo(_tag, "id: {} torque enable: {}", _id, torque_enable);
        return torque_enable > 0;
    }

private:
    ServoConfig_t _config;
    Vector2i _runtime_raw_pos_limit;
    int _zero_pos = 0;

    static constexpr uint32_t kCheckIntervalMs  = 50;
    static constexpr uint32_t kCoolingCheckMs   = 2000;
    static constexpr uint32_t kHoldMs           = 5000;   // hold a position at most this long
    static constexpr uint32_t kStallLimitMs     = 30000;  // keep away from an obstacle for this long
    static constexpr uint32_t kErrorLightMs     = 15000;
    static constexpr int kMaxReadErrors         = 10;

    ServoGuard _guard;
    int _target_raw_pos      = 0;
    uint32_t _command_tick   = 0;
    uint32_t _check_tick     = 0;
    uint32_t _limited_tick   = 0;
    bool _active             = false;  // moving or holding, torque is on
    bool _limited            = false;
    int _read_errors         = 0;

    bool is_raw_pos_valid(int raw_pos) const
    {
        return raw_pos >= _config.rawPosLimit.x && raw_pos <= _config.rawPosLimit.y;
    }

    int raw_pos_to_angle(int raw_pos) const
    {
        return (raw_pos - _zero_pos) * 5 * 10 / 16;
    }

    void reset_runtime_limits()
    {
        _runtime_raw_pos_limit = _config.rawPosLimit;
        set_angle_limit(_config.angleLimit);
        _limited = false;
        _guard.reset();
    }

    void release()
    {
        stop_motion_at_angle(getCurrentAngle());
        setTorqueEnabled(false);
        _guard.reset();
        _active = false;
    }

    // Runs with every update while the servo is moving or holding its position
    void protect()
    {
        const uint32_t now = GetHAL().millis();
        if (_limited && now - _limited_tick > kStallLimitMs) {
            reset_runtime_limits();
        }
        if ((!_active && !_guard.hot()) || now - _check_tick < (_guard.hot() ? kCoolingCheckMs : kCheckIntervalMs)) {
            return;
        }
        _check_tick = now;

        if (_active && now - _command_tick > kHoldMs) {
            release();
            return;
        }

        const int raw_pos = _scs_bus.FeedBack(_config.id) < 0 ? -1 : _scs_bus.ReadPos(-1);
        if (!is_raw_pos_valid(raw_pos)) {
            _guard.reset();
            if (++_read_errors == kMaxReadErrors) {
                mclog::tagError(_tag, "id: {} does not answer", _config.id);
                leds::error(kErrorLightMs);
            }
            return;
        }
        _read_errors = 0;

        const bool was_hot = _guard.hot();
        const ServoSample sample{raw_pos, _scs_bus.ReadCurrent(-1), _scs_bus.ReadLoad(-1), _scs_bus.ReadTemper(-1)};
        switch (_guard.check(now, _target_raw_pos, sample)) {
            case ServoGuard::Verdict::Hot:
                if (!was_hot) {
                    mclog::tagError(_tag, "id: {} too hot: {} C", _config.id, sample.celsius);
                    leds::error(kErrorLightMs);
                    release();
                }
                break;
            case ServoGuard::Verdict::Stalled:
                handle_stall(sample);
                break;
            default:
                break;
        }
    }

    void handle_stall(const ServoSample& sample)
    {
        const int angle  = uitk::clamp(raw_pos_to_angle(sample.position), _config.angleLimit.x, _config.angleLimit.y);
        auto angle_limit = getAngleLimit();
        if (_guard.direction() > 0) {
            _runtime_raw_pos_limit.y = std::min(_runtime_raw_pos_limit.y, sample.position);
            angle_limit.y            = std::min(angle_limit.y, angle);
        } else {
            _runtime_raw_pos_limit.x = std::max(_runtime_raw_pos_limit.x, sample.position);
            angle_limit.x            = std::max(angle_limit.x, angle);
        }
        set_angle_limit(angle_limit);
        _limited      = true;
        _limited_tick = GetHAL().millis();
        mclog::tagWarn(_tag, "id: {} stall detected, raw: {}, angle: {}, dir: {}, current: {}, load: {}, limit: [{}, {}]",
                       _config.id, sample.position, angle, _guard.direction(), sample.current, sample.load, angle_limit.x,
                       angle_limit.y);
        leds::error(kErrorLightMs);
        release();
    }
};

void Hal::servo_init()
{
    mclog::tagInfo("HAL-Servo", "init");

    _scs_bus.begin(UART_NUM_1, 1000000, 6, 7);

    ServoConfig_t yaw_servo_config;
    yaw_servo_config.id                     = 1;
    yaw_servo_config.defaultZeroPos         = 460;
    yaw_servo_config.angleLimit             = Vector2i(-1280, 1280);
    yaw_servo_config.rawPosLimit            = Vector2i(0, 1000);
    yaw_servo_config.settingNs              = "servo";
    yaw_servo_config.settingZeroPositionKey = "zero_pos_1";
    // Turning sideways carries the whole head, a short peak at the start is normal
    yaw_servo_config.stallConfirmSamples    = 4;

    ServoConfig_t pitch_servo_config;
    pitch_servo_config.id                     = 2;
    pitch_servo_config.defaultZeroPos         = 620;
    pitch_servo_config.angleLimit             = Vector2i(50, 850);  // M5Stack: 5 to 85 degrees
    pitch_servo_config.rawPosLimit            = Vector2i(0, 1000);
    pitch_servo_config.settingNs              = "servo";
    pitch_servo_config.settingZeroPositionKey = "zero_pos_2";

    auto yaw_servo   = std::make_unique<ScsServo>(yaw_servo_config);
    auto pitch_servo = std::make_unique<ScsServo>(pitch_servo_config);
    auto motion      = std::make_unique<Motion>(std::move(yaw_servo), std::move(pitch_servo));
    motion->init();

    GetStackChan().attachMotion(std::move(motion));
}
