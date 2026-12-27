/**
 * @file easing.hpp
 * @author Forairaaaaa
 * @brief
 * @version 0.1
 * @date 2025-03-29
 *
 * @copyright Copyright (c) 2025
 *
 */
#pragma once
#include "../generators.hpp"
#include "core/easing/ease.hpp"
#include <functional>

namespace smooth_ui_toolkit {

struct EasingOptions_t {
    float duration = 1.0f;                                               // duration in s
    std::function<float(float)> easingFunction = ease::ease_in_out_quad; // easing function
};

class Easing : public KeyFrameGenerator {
public:
    Easing() {}
    ~Easing() {}

    EasingOptions_t easingOptions;

    inline void setEasingOptions(float duration, std::function<float(float)> easingFunction)
    {
        easingOptions.duration = duration;
        easingOptions.easingFunction = easingFunction;
        _inv_duration = 1.0f / duration; // update the inverse of the duration
    }
    inline void setEasingOptions(const EasingOptions_t& options)
    {
        easingOptions = options;
        _inv_duration = 1.0f / options.duration; // update the inverse of the duration
    }

    virtual void init() override;
    virtual void retarget(float start, float end) override;
    virtual bool next(float t) override;
    virtual AnimationType type() const override
    {
        return AnimationType::Easing;
    }

private:
    float _range = 0.0f;        // cached end - start
    float _inv_duration = 1.0f; // cached 1.0f / duration
};

} // namespace smooth_ui_toolkit
