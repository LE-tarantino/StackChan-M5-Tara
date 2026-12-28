// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// App "Messages": list of all messages, read them, delete one or all
#pragma once
#include "notes.h"
#include "ui/kit.h"

std::string fromText(const std::string& sender);  // "From ..."

class NotesView {
public:
    NotesView(lv_obj_t* parent, std::function<void()> onSettings);
    ~NotesView();
    void update();

private:
    static constexpr size_t STEP = 20;
    lv_obj_t *root_, *list_ = nullptr;
    std::function<void()> onSettings_;
    kit::Dialog dialog_;
    unsigned open_ = 0, wanted_ = 0;  // message being read, 0 = list. wanted_ applies from the next update().
    unsigned generation_ = 0;
    bool rebuild_        = false;  // the order has changed
    size_t shown_        = STEP;  // every row takes up memory, the older ones only on request
    int scroll_          = 0;  // state of the list when a message was opened

    void build();
    void buildList(std::vector<Note> notes);
    void buildOrder(bool bySender);
    void buildNote(const Note& note);
    void buildEmpty();
};
