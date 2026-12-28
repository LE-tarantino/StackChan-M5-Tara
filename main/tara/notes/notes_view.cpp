// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#include "notes_view.h"
#include "core/clock.h"
#include "core/config.h"
#include "core/texts.h"

using namespace kit;

std::string fromText(const std::string& sender)
{
    char text[NOTE_SENDER_MAX + 16];
    snprintf(text, sizeof(text), tr(T::noteFrom), sender.c_str());
    return text;
}

NotesView::NotesView(lv_obj_t* parent, std::function<void()> onSettings) : onSettings_(std::move(onSettings))
{
    root_ = box(parent, 0, 0, W, H, BG);
    build();
}

NotesView::~NotesView()
{
    lv_obj_delete(root_);
}

void NotesView::build()
{
    dialog_.close();
    lv_obj_clean(root_);
    list_ = nullptr;
    if (open_) notesMarkRead(open_);
    generation_      = notesGeneration();
    auto notes       = notesGet();
    for (const Note& n : notes) {
        if (n.id == open_) return buildNote(n);
    }
    open_ = wanted_ = 0;  // deleted or displaced in the meantime
    notes.empty() ? buildEmpty() : buildList(std::move(notes));
}

// Two halves, the chosen one is filled
void NotesView::buildOrder(bool bySender)
{
    int x = 8;
    for (const bool sender : {false, true}) {
        const bool on = sender == bySender;
        textButton(list_, x, 0, 149, 28, on ? PRIMARY : static_cast<uint32_t>(BUTTON), on ? WHITE : static_cast<uint32_t>(TEXT), &e_f14,
                   tr(sender ? T::noteBySender : T::noteByTime), [this, sender, on]() {
                       if (on) return;
                       configUpdate([sender](Config& c) { c.noteBySender = sender; });
                       scroll_  = 0;
                       shown_   = STEP;
                       rebuild_ = true;
                   });
        x += 155;
    }
}

void NotesView::buildList(std::vector<Note> notes)
{
    header(root_, tr(T::notes));
    lv_obj_t* all = textButton(root_, 196, 3, 116, 28, BUTTON, TEXT, &e_f14, tr(T::notesDeleteAll), [this]() {
        dialog_.open(root_, tr(T::askNotesDelete), tr(T::askNotesDeleteHint), tr(T::yesDelete), 0xC62828, []() { notesClear(); });
    });
    lv_obj_set_ext_click_area(all, 4);

    list_ = scrollArea(root_, HEADER_BACK);
    int y = 0;
    bool bySender = false;
    if (notes.size() > 1) {
        bySender = configGet().noteBySender;
        buildOrder(bySender);
        y += 34;
    }
    if (bySender) notesSortBySender(notes);
    const Note* last  = nullptr;
    const size_t more = notes.size() > shown_ ? notes.size() - shown_ : 0;
    if (more) notes.resize(shown_);
    for (const Note& n : notes) {
        if (bySender && (!last || !sameSender(*last, n))) {
            line(list_, 14, y + 4, 292, &e_f14, SOFT, n.sender.empty() ? tr(T::noteNoSender) : n.sender.c_str());
            y += 25;
        }
        last = &n;
        lv_obj_t* b = button(list_, 8, y, 304, 52, n.unread ? BUTTON2 : CARD, 11, nullptr);
        if (n.unread) box(b, 0, 10, 4, 32, PRIMARY, 2);
        const bool titled = !n.title.empty();
        line(b, 12, 7, 206, &e_f16, TEXT, (titled ? n.title : n.text).c_str());
        line(b, 220, 9, 76, &e_f12, SOFT, arrivalText(n.time).c_str(), LV_TEXT_ALIGN_RIGHT);
        // The heading already names the sender when sorted by it
        std::string below = bySender ? "" : n.sender;
        if (titled && !n.text.empty()) below += (below.empty() ? "" : ": ") + n.text;
        line(b, 12, 29, 284, &e_f12, SOFT, below.c_str());
        onEvent(b, LV_EVENT_SHORT_CLICKED, [this, id = n.id]() { wanted_ = id; });
        y += 57;
    }
    if (more) {
        textButton(list_, 8, y, 304, 40, BUTTON, TEXT, &e_f14, (std::string(tr(T::notesMore)) + " (" + std::to_string(more) + ")").c_str(), [this]() {
            shown_ += STEP;
            scroll_  = lv_obj_get_scroll_y(list_);
            rebuild_ = true;
        });
    }
    lv_obj_update_layout(list_);
    lv_obj_scroll_to_y(list_, scroll_, LV_ANIM_OFF);
}

void NotesView::buildNote(const Note& note)
{
    header(root_, arrivalText(note.time).c_str(), [this]() { wanted_ = 0; });
    lv_obj_t* del = textButton(root_, 216, 3, 96, 28, 0xC62828, WHITE, &e_f14, tr(T::noteDelete), [this]() {
        notesDelete(open_);
        wanted_ = 0;
    });
    lv_obj_set_ext_click_area(del, 5);

    lv_obj_t* area = scrollArea(root_, HEADER_BACK + 6);
    int y          = 0;
    auto paragraph = [&](const lv_font_t* font, uint32_t color, const std::string& text) {
        if (text.empty()) return;
        lv_obj_t* l = labelAt(area, 14, y, font, color, text.c_str());
        lv_obj_set_width(l, 290);
        lv_obj_update_layout(l);
        y += lv_obj_get_height(l) + 6;
    };
    if (!note.sender.empty()) paragraph(&e_f14, ACCENT, fromText(note.sender));
    paragraph(&e_f20, TEXT, note.title);
    paragraph(&e_f16, SOFT, note.text);
}

void NotesView::buildEmpty()
{
    header(root_, tr(T::notes));
    const bool receiving = configGet().noteReceive;
    lv_obj_t* text       = label(root_, &e_f16, TEXT, tr(receiving ? T::notesNone : T::notesOff));
    lv_obj_set_width(text, 290);
    lv_obj_set_style_text_align(text, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(text, LV_ALIGN_TOP_MID, 0, receiving ? 108 : 80);
    if (!receiving) textButton(root_, 60, 150, 200, 48, BUTTON, TEXT, &e_f14, tr(T::openSettings), onSettings_);
}

void NotesView::update()
{
    if (wanted_ != open_) {
        if (!open_ && list_) scroll_ = lv_obj_get_scroll_y(list_);
        open_ = wanted_;
        return build();
    }
    if (rebuild_) {
        rebuild_ = false;
        return build();
    }
    if (notesGeneration() == generation_ || dialog_.isOpen()) return;
    // Do not rebuild under the finger
    lv_indev_t* touch = lv_indev_get_next(nullptr);
    if (touch && lv_indev_get_state(touch) == LV_INDEV_STATE_PRESSED) return;
    if (list_ && lv_obj_is_scrolling(list_)) return;
    if (list_) scroll_ = lv_obj_get_scroll_y(list_);
    build();
}
