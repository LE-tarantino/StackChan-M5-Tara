/**
 * @file easing.cpp
 * @author Forairaaaaa
 * @brief
 * @version 0.1
 * @date 2025-03-29
 *
 * @copyright Copyright (c) 2025
 *
 */
#include "easing.hpp"

using namespace smooth_ui_toolkit;

void Easing::init()
{
    done = false;
    value = start;
    _range = end - start;                          // precompute the difference
    _inv_duration = 1.0f / easingOptions.duration; // precompute the inverse of the duration
}

void Easing::retarget(float start, float end)
{
    this->start = start;
    this->end = end;
    _range = end - start; // compute the difference anew
    done = false;
}

bool Easing::next(float t)
{
    if (done) {
        return done;
    }

    float progress = t * _inv_duration;
    if (progress >= 1.0f) {
        value = end;
        done = true;
        return done; // nothing more to compute
    }

    value = start + _range * easingOptions.easingFunction(progress);
    return done;
}
