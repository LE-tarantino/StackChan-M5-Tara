// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// First steps of a new device and the calibration of the servos. Cover the whole screen.
#pragma once
#include "ui/kit.h"

// Asks for the language before anything else has to be read
class LanguageView {
public:
    LanguageView(lv_obj_t* parent, std::function<void(int)> done);
    ~LanguageView() { lv_obj_delete(root_); }

private:
    lv_obj_t* root_;
};

// The user turns the head by hand until it looks straight ahead, this becomes the zero position of the motors.
class CalibrateView {
public:
    // First: when the device starts and the zero positions are unknown
    enum class Mode { First, Settings };
    // done(true) after a calibration, done(false) if the user wants to do it later
    CalibrateView(lv_obj_t* parent, Mode mode, std::function<void(bool)> done);
    ~CalibrateView();
    void update();

private:
    enum class Step { Place, Check };

    Mode mode_;
    std::function<void(bool)> done_;
    lv_obj_t *root_, *position_ = nullptr;
    kit::Dialog dialog_;
    kit::Toast toast_;
    Step step_     = Step::Place;
    bool pending_  = true;
    uint32_t last_ = 0;

    void go(Step step);  // takes effect with the next update()
    void build();
    void title();
    void showPosition();
    void take();
    void store(int yaw, int pitch);
};
