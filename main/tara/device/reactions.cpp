// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// While the printer app is open, the robot shows what the printer is doing: progress on the LEDs, face and sound at
// the end, for a pause and for an error. That a message is waiting or that there is an error is shown by the LEDs even
// with reactions switched off. A finished print becomes a message, the LEDs stay green until it is confirmed or the
// printer app is left.
#include "core/config.h"
#include "core/texts.h"
#include "core/sys.h"
#include "device.h"
#include "head.h"
#include "leds.h"
#include "notes/notes.h"
#include "printer/moonraker.h"
#include "sounds.h"
#include "tone.h"
#include "ui/kit.h"
#include <cmath>
#include <cstring>
#include <hal/hal.h>
#include <stackchan/stackchan.h>

using namespace stackchan;

namespace {

constexpr int HEAD_UP      = 450;  // tenths of a degree
constexpr uint32_t SHOW_MS = 30000, SHOW_DONE_MS = 6000;  // then the message follows

lv_obj_t* panel  = nullptr;
uint32_t since   = 0;
bool dismiss     = false;
bool headUp      = false;
int yaw = 0, pitch = 0;  // posture before lifting

void closeFace()
{
    if (headUp) headTo(yaw, pitch);
    headUp  = false;
    dismiss = false;
    if (!panel) return;
    GetStackChan().resetAvatar();
    lv_obj_delete(panel);
    panel = nullptr;
}

void openFace(avatar::Emotion emotion, T text)
{
    closeFace();
    panel = kit::box(lv_layer_top(), 0, 0, kit::W, kit::H, kit::BG);
    lv_obj_add_flag(panel, LV_OBJ_FLAG_CLICKABLE);
    kit::onEvent(panel, LV_EVENT_CLICKED, []() { dismiss = true; });
    auto face = std::make_unique<avatar::DefaultAvatar>();
    face->init(panel, &e_f16);
    face->setEmotion(emotion);
    face->setSpeech(tr(text));
    // Touches should reach the panel
    lv_obj_tree_walk(
        panel,
        [](lv_obj_t* obj, void*) {
            if (obj != panel) lv_obj_remove_flag(obj, LV_OBJ_FLAG_CLICKABLE);
            return LV_OBJ_TREE_WALK_NEXT;
        },
        nullptr);
    GetStackChan().attachAvatar(std::move(face));
    since = lv_tick_get();
    standbyWake();
}

void show(Job job)
{
    if (job == Job::Complete) {
        openFace(avatar::Emotion::Happy, T::alertDone);
        // Afterwards the head goes back
        const Config c = configGet();
        if (c.goesToBase(APP_PRINTER)) {
            yaw   = c.baseYaw;
            pitch = c.basePitch;
        } else {
            sys::headAngles(yaw, pitch);
        }
        headTo(yaw, HEAD_UP);
        headUp = true;
        tonePlay({{880, 120}, {0, 40}, {1175, 120}, {0, 40}, {1568, 260}}, soundVolume(Sound::System));
    } else if (job == Job::Paused) {
        openFace(avatar::Emotion::Doubt, T::alertPaused);
    } else if (job == Job::Error) {
        openFace(avatar::Emotion::Sad, T::alertError);
        tonePlay({{440, 250}, {0, 100}, {330, 400}}, soundVolume(Sound::System));
    }
}

void announceDone(const PrinterState& st)
{
    const char* slash = strrchr(st.filename, '/');
    std::string name  = slash ? slash + 1 : st.filename;
    if (name.ends_with(".gcode")) name.resize(name.size() - 6);
    notesAdd({.title = tr(T::alertDone), .text = name, .kind = NoteKind::PrintDone});
}

}  // namespace

bool printDoneFace()
{
    return panel && headUp;
}

void reactionsUpdate(bool printerOpen)
{
    static uint32_t last = 0;
    static bool known    = false;
    static Job before    = Job::Standby;
    static PrinterState st;  // large, therefore not on the stack

    GetStackChan().update();
    if (panel && (dismiss || lv_tick_elaps(since) > (headUp ? SHOW_DONE_MS : SHOW_MS))) closeFace();
    static bool paused = false;
    leds::print(notesUnread(NoteKind::PrintDone) > 0, paused);
    if (printerOpen) {
        if (lv_tick_elaps(last) < 500) return;
        last = lv_tick_get();
        moonrakerGet(st);
    }
    if (!printerOpen || st.link == Link::NotConfigured) {
        closeFace();
        leds::progress(0);
        known  = false;
        paused = false;
        return;
    }
    const bool active = st.link == Link::Online && jobActive(st);
    const bool react = configGet().reactions;
    if (!react) closeFace();
    if (st.link != Link::Online) return;

    leds::progress(react && active ? std::clamp(static_cast<int>(lroundf(st.progress * leds::COUNT)), 1, leds::COUNT) : 0);
    paused = st.job == Job::Paused;
    // The first state after opening is not worth a message
    if (known && st.job != before) {
        closeFace();
        if (st.job != Job::Standby && configGet().goesToBase(APP_PRINTER)) headToBase();
        if (st.job == Job::Complete) announceDone(st);
        if (st.job == Job::Error) leds::error(leds::UNTIL_TOUCH);
        if (react) show(st.job);
    }
    before = st.job;
    known  = true;
}
