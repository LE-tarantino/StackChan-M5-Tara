// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// Set, enter or change the phrase. Covers the whole screen.
#pragma once
#include "ui/keyboard.h"
#include "ui/kit.h"

class PhraseView {
public:
    // Auto: confirm the phrase in order not to be asked for it any more
    enum class Mode { Create, Unlock, Change, Auto };
    // done(true) as soon as the phrase is accepted. done(false) only happens with Change and Auto when going back.
    PhraseView(lv_obj_t* parent, Mode mode, std::function<void(bool)> done);
    ~PhraseView();
    void update();

private:
    enum class Step { Intro, Old, New, Repeat, When, Busy };

    Mode mode_;
    std::function<void(bool)> done_;
    lv_obj_t* root_;
    std::unique_ptr<kit::Keyboard> keyboard_;
    kit::Dialog dialog_;
    kit::Toast toast_;
    Step step_;
    bool pending_ = true;
    std::string old_, phrase_;

    void go(Step step);  // takes effect with the next update()
    void build();
    void buildIntro();
    void buildWhen();
    bool canLeave() const { return mode_ == Mode::Change || mode_ == Mode::Auto; }
    void ask(const char* caption, const char* back, std::function<void()> onBack, std::function<void(const std::string&)> onOk);
    void start(bool askWhenOn);
    void finish();
};
