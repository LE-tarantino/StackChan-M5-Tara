// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#include "overlay.h"
#include "core/clock.h"
#include "core/config.h"
#include "core/sys.h"
#include "core/texts.h"
#include "notes/notes_view.h"
#include <algorithm>
#include <utility>

using namespace kit;

static constexpr int EDGE         = 20;  // the swipe has to begin this close to the edge
static constexpr int SWIPE        = 28;  // and go this far
static constexpr int STATUS_HEIGHT = 27, SLIDER_STEP = 28, BAR_HEIGHT = STATUS_HEIGHT + 3 * SLIDER_STEP + 2;
static constexpr int KEYS_HEIGHT  = 51;  // visible part, the keys reach over the lower edge
static constexpr int HOUSE_WIDTH  = 76, KEY_WIDTH = 57, KEY_GAP = 2;
static constexpr int TILT_STEP    = 50;  // tenths of a degree per press
static constexpr uint32_t TILT_MS = 1500;  // how long the next press goes on from the last target
static constexpr int SLIDE_MS     = 220;
static constexpr uint32_t SHOW_MS = 4000;
// If nobody reacts to a message for this long, it releases the app again and stays unread
static constexpr uint32_t NOTE_MS = 60000;

static void slide(lv_obj_t* obj, int from, int to, lv_anim_completed_cb_t done = nullptr)
{
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, obj);
    lv_anim_set_values(&a, from, to);
    lv_anim_set_duration(&a, SLIDE_MS);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
    lv_anim_set_exec_cb(&a, [](void* o, int32_t y) { lv_obj_set_y(static_cast<lv_obj_t*>(o), y); });
    if (done) lv_anim_set_completed_cb(&a, done);
    lv_anim_start(&a);
}

Overlay::Overlay(std::function<void(const Note*)> onNote) : onNote_(std::move(onNote))
{
    timer_ = lv_timer_create(
        [](lv_timer_t* timer) { static_cast<Overlay*>(lv_timer_get_user_data(timer))->track(); }, 20, this);
    // What was there before is in the app "Messages"
    for (const Note& n : notesGet()) lastNote_ = std::max(lastNote_, n.id);
}

Overlay::~Overlay()
{
    lv_timer_delete(timer_);
    hide(false);
    if (card_) lv_obj_delete(card_);
}

void Overlay::setTargets(std::function<void()> home, std::function<void()> settings)
{
    home_     = std::move(home);
    settings_ = std::move(settings);
    hide(false);
}

/* --------------------------- Swiping from the edge --------------------------- */

void Overlay::track()
{
    lv_indev_t* indev = lv_indev_get_next(nullptr);
    if (!indev) return;
    if (lv_indev_get_state(indev) != LV_INDEV_STATE_PRESSED) {
        touch_ = Touch::None;
        return;
    }
    lv_point_t p;
    lv_indev_get_point(indev, &p);
    if (touch_ == Touch::None) {
        start_ = p;
        touch_ = !card_ && (p.y < EDGE || p.y >= H - EDGE) ? Touch::Edge : Touch::Other;
    }
    if (touch_ != Touch::Edge) return;
    const int way = start_.y < EDGE ? p.y - start_.y : start_.y - p.y;
    if (way < SWIPE || way <= LV_ABS(p.x - start_.x)) return;
    touch_ = Touch::Other;
    // Do not stop pages halfway that already move sideways
    lv_obj_t* scrolled = lv_indev_get_scroll_obj(indev);
    if (scrolled && lv_indev_get_scroll_dir(indev) == LV_DIR_HOR) return;
    // The app below should not take the swipe for a tap
    lv_indev_reset(indev, nullptr);
    lv_indev_wait_release(indev);
    show();
}

/* ------------------------ Bars at the top and bottom ------------------------- */

void Overlay::show()
{
    shownAt_ = lv_tick_get();
    if (mask_ && !hiding_) return;
    hide(false);
    mask_ = box(lv_layer_top(), 0, 0, W, H, 0);
    lv_obj_set_style_bg_opa(mask_, LV_OPA_TRANSP, 0);
    lv_obj_add_flag(mask_, LV_OBJ_FLAG_CLICKABLE);
    onEvent(mask_, LV_EVENT_CLICKED, [this]() { hide(true); });

    bar_ = box(mask_, 0, -BAR_HEIGHT, W, BAR_HEIGHT, BG);
    lv_obj_set_style_border_width(bar_, 1, 0);
    lv_obj_set_style_border_side(bar_, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_border_color(bar_, lv_color_hex(FAINT), 0);
    status_ = std::make_unique<StatusBar>(bar_, SOFT, FAINT);
    clock_  = labelAt(bar_, 8, 4, &e_f14, SOFT, "");
    unread_ = box(bar_, 130, 3, 60, 20, PRIMARY, 10);
    lv_obj_set_pos(icon(unread_, &e_icon_letter, WHITE), 9, 1);
    count_ = line(unread_, 30, 3, 26, &e_f12, WHITE, "", LV_TEXT_ALIGN_CENTER);
    refresh();
    buildSliders();
    slide(bar_, -BAR_HEIGHT, 0);
    buildKeys();
    slide(keys_, H, H - KEYS_HEIGHT);
}

void Overlay::buildSliders()
{
    const Config c = configGet();
    int y          = STATUS_HEIGHT;
    // Saved when released
    auto add = [this, &y](T name, int min, int value, std::function<void(int, bool)> set) {
        line(bar_, 8, y + 7, 102, &e_f12, SOFT, tr(name));
        lv_obj_t* percent = line(bar_, 272, y + 7, 40, &e_f12, SOFT, (std::to_string(value) + "%").c_str(), LV_TEXT_ALIGN_RIGHT);
        lv_obj_t* s       = slider(bar_, 118, y + 7, 146, min, value, [percent, set](int v, bool done) {
            setText(percent, (std::to_string(v) + "%").c_str());
            set(v, done);
        });
        lv_obj_set_ext_click_area(s, 7);  // the rows are close together
        y += SLIDER_STEP;
        return percent;
    };
    // Volumes with a sample. If the system sounds were off, the slider switches them on.
    lv_obj_t* sounds = add(T::systemSounds, VOLUME_MIN, c.systemVolume, [last = std::make_shared<int>(c.systemSounds ? c.systemVolume : -1)](int v, bool done) {
        if (!done || v == *last) return;
        *last = v;
        configUpdate([v](Config& x) {
            x.systemVolume = v;
            x.systemSounds = true;
        });
        sys::playSample(v);
    });
    if (!c.systemSounds) setText(sounds, tr(T::off));
    const int voice = sys::volume();
    add(T::voice, VOLUME_MIN, voice, [last = std::make_shared<int>(voice)](int v, bool done) {
        if (!done || v == *last) return;
        *last = v;
        sys::setVolume(v);
        sys::playSample(v);
    });
    add(T::fullBrightness, BRIGHT_MIN, c.bright, [](int v, bool done) {
        sys::setPreviewBrightness(done ? -1 : v);
        if (done) configUpdate([v](Config& x) { x.bright = v; });
    });
}

void Overlay::buildKeys()
{
    keys_ = box(mask_, 0, H, W, KEYS_HEIGHT, 0);
    lv_obj_set_style_bg_opa(keys_, LV_OPA_TRANSP, 0);
    auto key = [this](int x, int y, int w, int h, const lv_image_dsc_t* image, int iconY, std::function<void()> action) {
        lv_obj_t* b = button(keys_, x, y, w, h, DIM, 10, std::move(action));
        lv_obj_set_style_border_width(b, 2, 0);
        lv_obj_set_style_border_color(b, lv_color_hex(BG), 0);
        lv_obj_align(icon(b, image, BG), LV_ALIGN_TOP_MID, 0, iconY);
    };
    // Only the upper corners are round, the lower ones are outside the screen
    auto add = [&key](int x, int w, const lv_image_dsc_t* image, int iconY, std::function<void()> action) {
        key(x, 0, w, KEYS_HEIGHT + 12, image, iconY, std::move(action));
    };
    int x = KEY_GAP;
    if (home_) {
        add(x, HOUSE_WIDTH, &e_icon_house, 4, [this]() { target_ = &home_; });
        x += HOUSE_WIDTH + KEY_GAP;
    }
    add(x, KEY_WIDTH, &e_icon_gear, 11, [this]() { target_ = &settings_; });

    auto head = [&add](int place, const lv_image_dsc_t* image, std::function<void()> action) {
        add(W - (3 - place) * (KEY_WIDTH + KEY_GAP), KEY_WIDTH, image, 11, std::move(action));
    };
    head(0, &e_icon_head_up, [this]() { tilt(TILT_STEP); });
    head(1, &e_icon_head_reset, [this]() {
        const Config c = configGet();
        yaw_           = c.baseYaw;
        pitch_         = c.basePitch;
        moveHead();
    });
    head(2, &e_icon_head_down, [this]() { tilt(-TILT_STEP); });
}

// The servo limits it once more itself, also to the range before a blockage
void Overlay::tilt(int step)
{
    if (!movedAt_ || lv_tick_elaps(movedAt_) > TILT_MS) sys::headAngles(yaw_, pitch_);
    pitch_ = std::clamp(pitch_ + step, HEAD_PITCH_MIN, HEAD_PITCH_MAX);
    moveHead();
}

void Overlay::moveHead()
{
    movedAt_ = lv_tick_get() | 1;
    sys::headMove(yaw_, pitch_);
}

void Overlay::hide(bool animated)
{
    if (!mask_ || (animated && hiding_)) return;
    status_.reset();
    clock_ = unread_ = count_ = nullptr;
    if (animated) {
        // update() deletes the layer when both have moved out
        hiding_ = true;
        lv_obj_remove_flag(mask_, LV_OBJ_FLAG_CLICKABLE);
        slide(keys_, lv_obj_get_y(keys_), H);
        slide(bar_, lv_obj_get_y(bar_), -BAR_HEIGHT);
        shownAt_ = lv_tick_get();
        return;
    }
    lv_obj_delete(mask_);
    mask_ = bar_ = keys_ = nullptr;
    hiding_ = false;
}

void Overlay::refresh()
{
    refreshedAt_ = lv_tick_get();
    status_->update();
    setText(clock_, clockText(time(nullptr)).c_str());
    const int unread = notesUnread();
    setVisible(unread_, unread > 0);
    setText(count_, std::to_string(unread).c_str());
}

void Overlay::update(bool screenOff, bool holdNotes)
{
    if (!holdNotes || card_) updateNotes(screenOff);
    if (target_) {
        const auto action = *std::exchange(target_, nullptr);
        hide(false);
        if (action) action();
        return;
    }
    if (!mask_) return;
    // The bars stay as long as somebody holds a slider or a button
    lv_indev_t* indev = lv_indev_get_next(nullptr);
    if (!hiding_ && indev && lv_indev_get_state(indev) == LV_INDEV_STATE_PRESSED) shownAt_ = lv_tick_get();
    if (hiding_) {
        if (lv_tick_elaps(shownAt_) > SLIDE_MS + 60) hide(false);
    } else if (lv_tick_elaps(shownAt_) > SHOW_MS) {
        hide(true);
    } else if (lv_tick_elaps(refreshedAt_) > 500) {
        refresh();
    }
}

/* ---------------------------------- Pop-up ----------------------------------- */

void Overlay::updateNotes(bool screenOff)
{
    if (answer_ != Answer::None) {
        answer_ == Answer::Delete ? notesDelete(noteId_) : notesMarkRead(noteId_);
        closeNote();
    }
    const bool changed = notesGeneration() != generation_;
    if (changed || (!card_ && !waiting_.empty())) {
        generation_      = notesGeneration();
        const auto notes = notesGet();  // newest first
        auto unread      = [&notes](unsigned id) -> const Note* {
            for (const Note& n : notes) {
                if (n.id == id && n.unread) return &n;
            }
            return nullptr;
        };
        for (auto n = notes.rbegin(); n != notes.rend(); ++n) {
            if (n->id <= lastNote_) continue;
            lastNote_ = n->id;
            waiting_.push_back(n->id);
        }
        // Read elsewhere, for example read out by the AI assistant
        std::erase_if(waiting_, [&](unsigned id) { return !unread(id); });
        if (card_ && !unread(noteId_)) closeNote();
        if (!card_ && !waiting_.empty()) {
            const unsigned id = waiting_.front();
            waiting_.erase(waiting_.begin());
            openNote(*unread(id));
        }
        if (card_) setText(more_, waiting_.empty() ? "" : ("+" + std::to_string(waiting_.size())).c_str());
    }
    if (!card_) return;
    if (screenOff) noteAt_ = lv_tick_get();  // only count once somebody can see it
    if (lv_tick_elaps(noteAt_) <= NOTE_MS) return;
    // Without the app Messages there would be no place to read it later. A finished print stays lit until the printer
    // app is closed.
    if (!configGet().visible(APP_NOTES) && !notePrint_) notesMarkRead(noteId_);
    closeNote();
}

void Overlay::openNote(const Note& note)
{
    hide(false);
    noteId_ = note.id;
    notePrint_ = note.kind == NoteKind::PrintDone;
    noteAt_ = lv_tick_get();
    card_   = box(lv_layer_top(), 0, 0, W, H, BG);
    lv_obj_add_flag(card_, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t* bubble = box(card_, 8, 8, 304, 166, PRIMARY, 16);
    lv_obj_set_pos(icon(bubble, &e_icon_letter, WHITE), 14, 9);
    line(bubble, 40, 11, 200, &e_f12, WHITE, (std::string(tr(T::noteNew)) + ", " + arrivalText(note.time)).c_str());
    more_ = line(bubble, 244, 11, 46, &e_f12, WHITE, "", LV_TEXT_ALIGN_RIGHT);

    lv_obj_t* area = box(bubble, 0, 34, 304, 126, PRIMARY);
    lv_obj_set_style_bg_opa(area, LV_OPA_TRANSP, 0);  // otherwise the corners stick out of the round bubble
    lv_obj_add_flag(area, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(area, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_scroll_dir(area, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(area, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_style_width(area, 4, LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_color(area, lv_color_hex(WHITE), LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(area, LV_OPA_50, LV_PART_SCROLLBAR);
    lv_obj_add_event_cb(
        area, [](lv_event_t* e) { static_cast<Overlay*>(lv_event_get_user_data(e))->noteAt_ = lv_tick_get(); }, LV_EVENT_SCROLL,
        this);
    int y          = 0;
    auto paragraph = [&](const lv_font_t* font, const std::string& text) {
        if (text.empty()) return;
        lv_obj_t* l = labelAt(area, 14, y, font, WHITE, text.c_str());
        lv_obj_set_width(l, 276);
        lv_obj_update_layout(l);
        y += lv_obj_get_height(l) + 4;
    };
    if (!note.sender.empty()) paragraph(&e_f14, fromText(note.sender));
    paragraph(&e_f20, note.title);
    paragraph(&e_f16, note.text);

    textButton(card_, 8, 182, 148, 50, BUTTON, TEXT, &e_f16, tr(T::noteDelete), [this]() { answer_ = Answer::Delete; });
    textButton(card_, 164, 182, 148, 50, PRIMARY, WHITE, &e_f16, tr(T::okKey), [this]() { answer_ = Answer::Read; });
    if (onNote_) onNote_(&note);
}

void Overlay::closeNote()
{
    answer_ = Answer::None;
    if (!card_) return;
    lv_obj_delete(card_);
    card_ = more_ = nullptr;
    if (onNote_) onNote_(nullptr);
}
