// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// Main menu: the visible apps and the settings, each across the whole screen, changed by swiping
#pragma once
#include "kit.h"

class MenuView {
public:
    // An app is its number in enum App, APP_COUNT stands for the settings. If start is hidden, the menu shows the next
    // one.
    MenuView(lv_obj_t* parent, int start, std::function<void(int)> onOpen);
    ~MenuView();
    void update();
    bool outdated();  // the memory card came or went, and with it the camera
    int current() const { return apps_[pager_->current()]; }

private:
    lv_obj_t* root_;
    std::unique_ptr<kit::Pager> pager_;
    std::vector<int> apps_;  // one per page
    lv_obj_t *unread_ = nullptr, *count_ = nullptr;
    int shownUnread_ = 0;
    bool camera_     = false;  // whether it is in the menu
    uint32_t checkedAt_ = 0;
};
