/**
 * @file spring.hpp
 * @author Forairaaaaa
 * @brief
 * @version 0.1
 * @date 2025-01-06
 *
 * @copyright Copyright (c) 2025
 *
 */
#pragma once
#include "../generators.hpp"

namespace smooth_ui_toolkit {

// For the meaning of the parameters see https://motion.dev/docs/spring#options
struct SpringOptions_t {
    float stiffness = 100.0;    // spring stiffness
    float damping = 10.0;       // damping coefficient
    float mass = 1.0;           // mass
    float velocity = 0.0;       // initial velocity
    float restSpeed = 0.1;      // below this velocity it counts as at rest
    float restDelta = 0.1;      // below this distance it counts as at rest
    float duration = 0.0;       // duration in ms
    float bounce = 0.3;         // bounce 0.05 to 1.0
    float visualDuration = 0.0; // visual duration in s
};

class Spring : public KeyFrameGenerator {
public:
    Spring() {}
    ~Spring() {}

    SpringOptions_t springOptions;

    /**
     * @brief Set spring options by duration/bounce-based options
     *
     * @param duration in ms
     * @param bounce 0.05~1.0
     * @param visualDuration in seconds
     */
    void setSpringOptions(float duration = 800.0f, float bounce = 0.3f, float visualDuration = 0.3f);
    inline void setSpringOptions(const SpringOptions_t& options)
    {
        springOptions = options;
    }

    virtual void init() override;
    virtual void retarget(float start, float end) override;
    virtual bool next(float t) override;
    virtual AnimationType type() const override
    {
        return AnimationType::Spring;
    }

protected:
    float _damping_ratio;         // damping ratio
    float _undamped_angular_freq; // undamped angular frequency
    float _current_velocity;      // current velocity

    // Computed inline, without function objects
    enum class DampingType { Underdamped, Critical, Overdamped } _damping_type;

    // Precomputed constants
    float _sqrt_stiffness_mass; // sqrt(stiffness * mass)
    float _damped_angular_freq; // damped angular frequency
    float _initial_delta;       // initial difference in position

    // Constants for the velocity
    float _velocity_c1, _velocity_c2; // coefficients of the velocity formula

    void calc_velocity(float t);
    void calc_velocity_analytical(float t);
    float calc_angular_freq(float undampedFreq, float dampingRatio);

    // Inline computation of the position
    inline float calc_position(float t);
};

} // namespace smooth_ui_toolkit
