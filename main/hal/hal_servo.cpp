/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */
#include "hal.h"
#include "servo_guard.h"
#include "servo_zero.h"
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

// The head does not move while its zero positions are unknown or somebody is turning it by hand
static bool _zero_known = false;
static bool _head_free  = false;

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

    // Without a trustworthy value nothing is stored, the head stays still until the calibration
    void get_zero_pos_from_nvs()
    {
        const int stored_pos = stored::number(_config.settingNs.c_str(), _config.settingZeroPositionKey.c_str(), -1);
        _zero_pos            = servo_zero::valid(stored_pos) ? stored_pos : _config.defaultZeroPos;
        mclog::tagInfo(_tag, "id: {} zero pos: {} ({})", _config.id, _zero_pos, stored_pos);
    }

    int read_raw_pos()
    {
        const int raw_pos = _scs_bus.ReadPos(_config.id);
        return is_raw_pos_valid(raw_pos) ? raw_pos : -1;
    }

    bool store_zero_pos(int raw_pos)
    {
        stored::setNumber(_config.settingNs.c_str(), _config.settingZeroPositionKey.c_str(), raw_pos);
        if (stored::number(_config.settingNs.c_str(), _config.settingZeroPositionKey.c_str(), -1) != raw_pos) {
            return false;
        }
        _zero_pos = raw_pos;
        reset_runtime_limits();
        mclog::tagInfo(_tag, "id: {} new zero pos: {}", _config.id, _zero_pos);
        return true;
    }

    // Motor off, so that the head can be turned by hand
    void let_go()
    {
        release();
    }

    void update() override
    {
        Servo::update();
        protect();
    }

    void set_angle_impl(int angle) override
    {
        if (_guard.hot() || !_zero_known || _head_free) {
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

static ScsServo* _yaw   = nullptr;
static ScsServo* _pitch = nullptr;

static constexpr const char* NS   = "servo";
static constexpr const char* MARK = "zero_set";

bool Hal::servoCalibrated()
{
    return _zero_known;
}

void Hal::setHeadFree(bool on)
{
    if (on && !_head_free) {
        _yaw->let_go();
        _pitch->let_go();
    }
    _head_free = on;
}

bool Hal::readServos(int& yaw, int& pitch)
{
    yaw   = _yaw->read_raw_pos();
    pitch = _pitch->read_raw_pos();
    return yaw >= 0 && pitch >= 0;
}

bool Hal::storeServoZero(int yaw, int pitch)
{
    if (!servo_zero::valid(yaw) || !servo_zero::valid(pitch)) return false;
    // Half a calibration must not count after a power failure
    stored::setNumber(NS, MARK, servo_zero::HALF);
    if (stored::number(NS, MARK, servo_zero::NONE) != servo_zero::HALF) return false;
    if (!_yaw->store_zero_pos(yaw) || !_pitch->store_zero_pos(pitch)) return false;
    stored::setNumber(NS, MARK, servo_zero::DONE);
    _zero_known = true;
    return true;
}

void Hal::servo_init()
{
    mclog::tagInfo("HAL-Servo", "init");

    _scs_bus.begin(UART_NUM_1, 1000000, 6, 7);

    ServoConfig_t yaw_servo_config;
    yaw_servo_config.id                     = 1;
    yaw_servo_config.defaultZeroPos         = servo_zero::YAW;
    yaw_servo_config.angleLimit             = Vector2i(-1280, 1280);
    yaw_servo_config.rawPosLimit            = Vector2i(0, 1000);
    yaw_servo_config.settingNs              = NS;
    yaw_servo_config.settingZeroPositionKey = "zero_pos_1";
    // Turning sideways carries the whole head, a short peak at the start is normal
    yaw_servo_config.stallConfirmSamples    = 4;

    ServoConfig_t pitch_servo_config;
    pitch_servo_config.id                     = 2;
    pitch_servo_config.defaultZeroPos         = servo_zero::PITCH;
    pitch_servo_config.angleLimit             = Vector2i(50, 850);  // M5Stack: 5 to 85 degrees
    pitch_servo_config.rawPosLimit            = Vector2i(0, 1000);
    pitch_servo_config.settingNs              = NS;
    pitch_servo_config.settingZeroPositionKey = "zero_pos_2";

    auto yaw_servo   = std::make_unique<ScsServo>(yaw_servo_config);
    auto pitch_servo = std::make_unique<ScsServo>(pitch_servo_config);
    _yaw             = yaw_servo.get();
    _pitch           = pitch_servo.get();
    _zero_known      = servo_zero::known(stored::number(NS, yaw_servo_config.settingZeroPositionKey.c_str(), -1),
                                         stored::number(NS, pitch_servo_config.settingZeroPositionKey.c_str(), -1),
                                         stored::number(NS, MARK, servo_zero::NONE));
    if (!_zero_known) mclog::tagWarn("HAL-Servo", "not calibrated, the head stays still");
    auto motion      = std::make_unique<Motion>(std::move(yaw_servo), std::move(pitch_servo));
    motion->init();

    GetStackChan().attachMotion(std::move(motion));
}
