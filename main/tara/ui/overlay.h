// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// What lies above all apps, in the menu as well as in the AI assistant:
//  - after a swipe from the upper or lower edge: status bar and sliders at the top, house, settings and the keys for
//  the head
//    at the bottom
//  - the pop-up for new messages
// Everything on lv_layer_top. Calls with the LVGL lock.
#pragma once
#include "kit.h"
#include "notes/notes.h"

class Overlay {
public:
    // onNote: a pop-up opens, nullptr = it closes
    explicit Overlay(std::function<void(const Note* note)> onNote);
    ~Overlay();
    // Targets of the keys at the bottom left. Without home, that is in the main menu, there is no house.
    void setTargets(std::function<void()> home, std::function<void()> settings);
    // holdNotes: do not show new messages yet
    void update(bool screenOff, bool holdNotes = false);
    bool active() const { return card_ != nullptr || mask_ != nullptr; }

private:
    std::function<void()> home_, settings_;
    std::function<void(const Note*)> onNote_;

    // Swiping from the edge
    lv_timer_t* timer_;
    enum class Touch { None, Edge, Other } touch_ = Touch::None;
    lv_point_t start_ = {};
    void track();

    // Bars at the top and bottom
    lv_obj_t *mask_ = nullptr, *bar_ = nullptr, *keys_ = nullptr;
    lv_obj_t *clock_ = nullptr, *unread_ = nullptr, *count_ = nullptr;
    std::unique_ptr<kit::StatusBar> status_;
    uint32_t shownAt_ = 0, refreshedAt_ = 0;
    bool hiding_ = false;
    std::function<void()>* target_ = nullptr;  // pressed key, takes effect with the next update()
    int yaw_ = 0, pitch_ = 0;                  // where the head was last sent to
    uint32_t movedAt_ = 0;
    void show();
    void buildSliders();
    void buildKeys();
    void tilt(int step);
    void moveHead();
    void hide(bool animated);
    void refresh();

    // Pop-up
    lv_obj_t *card_ = nullptr, *more_ = nullptr;
    bool notePrint_ = false;  // the one shown reports a finished print
    unsigned noteId_ = 0, lastNote_ = 0, generation_ = 0;
    std::vector<unsigned> waiting_;  // arrived but not shown yet
    uint32_t noteAt_ = 0;
    enum class Answer { None, Read, Delete } answer_ = Answer::None;
    void updateNotes(bool screenOff);
    void openNote(const Note& note);
    void closeNote();
};
