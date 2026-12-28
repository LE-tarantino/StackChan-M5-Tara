/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */
#include "stackchan_display.h"
#include "config.h"
#include <core/texts.h>
#include <esp_log.h>
#include <esp_err.h>
#include <esp_lvgl_port.h>
#include <vector>
#include <src/misc/cache/lv_cache.h>
#include <lvgl.h>
#include <stackchan/stackchan.h>
#include <ai/assistant.h>
#include <core/config.h>
#include <core/stored.h>
#include <device/head.h>
#include <device/leds.h>
#include <hal/hal.h>
#include <ui/kit.h>

using namespace stackchan;
using namespace stackchan::avatar;

#define TAG "StackChanAvatarDisplay"

StackChanAvatarDisplay::StackChanAvatarDisplay(esp_lcd_panel_io_handle_t io, esp_lcd_panel_handle_t panel)
{
    kit::setDark(stored::text("display", "theme", "dark") != "light");

    // The panel shows noise after switching on, so it gets the background before the light goes on. High byte first.
    const std::vector<uint16_t> line(DISPLAY_WIDTH, __builtin_bswap16(lv_color_to_u16(lv_color_hex(kit::BG))));
    for (int y = 0; y < DISPLAY_HEIGHT; y++) {
        esp_lcd_panel_draw_bitmap(panel, 0, y, DISPLAY_WIDTH, y + 1, line.data());
    }
    ESP_ERROR_CHECK_WITHOUT_ABORT(esp_lcd_panel_disp_on_off(panel, true));

    lv_init();
    lv_image_cache_resize(2 * 1024 * 1024, true);  // in the PSRAM
    lvgl_port_cfg_t task = ESP_LVGL_PORT_INIT_CONFIG();
    task.task_priority   = 3;
    task.task_affinity   = 1;  // core 0 has Wi-Fi
    ESP_ERROR_CHECK(lvgl_port_init(&task));

    lvgl_port_display_cfg_t config = {};
    config.io_handle               = io;
    config.panel_handle            = panel;
    config.hres                    = DISPLAY_WIDTH;
    config.vres                    = DISPLAY_HEIGHT;
    config.buffer_size             = DISPLAY_WIDTH * 20;
    config.color_format            = LV_COLOR_FORMAT_RGB565;
    config.flags.buff_dma          = true;
    config.flags.swap_bytes        = true;
    display_                       = lvgl_port_add_disp(&config);
    if (!display_) {
        ESP_LOGE(TAG, "No memory for the display");
        return;
    }

    lvgl_port_lock(0);
    lv_obj_set_style_bg_color(lv_screen_active(), lv_color_hex(kit::BG), 0);
    // Not when changing between the menu and the assistant
    if (GetHAL().getWarmRebootTarget() < 0 && stored::number("warm_boot", "start_ai", 0) == 0) {
        GetHAL().bootLogo = std::make_unique<BootLogo>();
    }
    lvgl_port_unlock();
}

lv_display_t* StackChanAvatarDisplay::lvglDisplay()
{
    return display_;
}

static void tapped(const char* where)
{
    const bool resting = assistant::resting();
    if (!resting && !assistant::talking()) {
        ESP_LOGI(TAG, "Tap on the %s ignored: the assistant is still starting", where);
        return;
    }
    // One tap may be reported twice, and an impatient second one must not start a new conversation. Ending has to work
    // soon after the start.
    static uint32_t last = 0;
    const uint32_t now   = GetHAL().millis();
    if (last != 0 && now - last < (resting ? 2000 : 500)) {
        ESP_LOGI(TAG, "Tap on the %s ignored: %u ms after the last one", where, unsigned(now - last));
        return;
    }
    last = now;
    ESP_LOGI(TAG, "Tap on the %s %s the conversation%s", where, resting ? "starts" : "ends",
             GetStackChan().motion().isMoving() ? ", the head is moving" : "");
    assistant::tap(resting);
}

// The settings decide whether the head or the display switches the microphone
static void onHeadTap()
{
    lv_display_trigger_activity(nullptr);  // counts like a touch: wakes the display and confirms a red light
    if (configGet().micSwitch == MIC_BY_HEAD) tapped("head");
}

static void onDisplayTouch(lv_event_t* event)
{
    static lv_point_t start = {};
    lv_point_t point        = {};
    lv_indev_get_point(lv_event_get_indev(event), &point);
    if (lv_event_get_code(event) == LV_EVENT_PRESSED) {
        start = point;
        return;
    }
    // Swiping opens the bars
    constexpr int MOVED = 20;
    if (abs(point.x - start.x) > MOVED || abs(point.y - start.y) > MOVED) return;
    if (configGet().micSwitch == MIC_BY_DISPLAY) tapped("display");
}

void StackChanAvatarDisplay::createFace()
{
    LvglLockGuard lock;
    auto& stackchan = GetStackChan();
    auto avatar     = std::make_unique<DefaultAvatar>();
    avatar->init(lv_screen_active());

    stackchan.attachAvatar(std::move(avatar));
    stackchan.addModifier(std::make_unique<BreathModifier>());
    blink_modifier_id_ = stackchan.addModifier(std::make_unique<BlinkModifier>());
    head_pet_modifier_id_ = stackchan.addModifier(std::make_unique<HeadPetModifier>(onHeadTap));
    stackchan.addModifier(std::make_unique<ImuEventModifier>());

    user_bubble_ = std::make_unique<UserBubble>(lv_screen_active());

    stackchan.avatar().mouth().setVisible(false);
    busy_face_ = std::make_unique<BusyFace>(lv_screen_active(), tr(T::startingAi), true);

    lv_obj_t* glass = lv_obj_create(lv_screen_active());  // over the whole face, invisible
    lv_obj_remove_style_all(glass);
    lv_obj_set_size(glass, LV_PCT(100), LV_PCT(100));
    lv_obj_add_flag(glass, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(glass, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(glass, onDisplayTouch, LV_EVENT_PRESSED, nullptr);
    lv_obj_add_event_cb(glass, onDisplayTouch, LV_EVENT_SHORT_CLICKED, nullptr);
}

void StackChanAvatarDisplay::StartIdle()
{
    if (idle_expression_modifier_id_ >= 0) {
        return;
    }
    ESP_LOGI(TAG, "Start idle motion");
    auto& stackchan = GetStackChan();
    // Pause between two head movements in milliseconds, per level of the setting
    static constexpr uint32_t PAUSES[IDLE_LEVELS][2] = {{0, 0}, {15000, 30000}, {4000, 8000}, {2000, 4000}};
    const auto& pause                                = PAUSES[configGet().idleMotion];
    if (pause[0] > 0) {
        idle_motion_modifier_id_ = stackchan.addModifier(std::make_unique<IdleMotionModifier>(pause[0], pause[1]));
    }
    // The eyes keep moving at every level
    idle_expression_modifier_id_ = stackchan.addModifier(
        std::make_unique<IdleExpressionModifier>([this](const Face& face) { ShowFace(face); }));
}

// The mouth comes back instead of the hourglass
void StackChanAvatarDisplay::EndStart()
{
    if (!busy_face_) {
        return;
    }
    busy_face_.reset();
    GetStackChan().avatar().mouth().setVisible(true);
}

void StackChanAvatarDisplay::StopIdle()
{
    auto& stackchan = GetStackChan();
    for (int* id : {&idle_motion_modifier_id_, &idle_expression_modifier_id_}) {
        if (*id >= 0) {
            stackchan.removeModifier(*id);
            *id = -1;
        }
    }
}

void StackChanAvatarDisplay::setSleeping(bool sleeping)
{
    LvglLockGuard lock;
    if (sleeping == is_sleeping_ || !GetStackChan().hasAvatar()) {
        return;
    }
    is_sleeping_ = sleeping;
    auto& avatar = GetStackChan().avatar();
    if (sleeping) {
        StopIdle();
        ShowFace(*findFace("tired"));
        avatar.setSpeech("Zzz…");
        GetStackChan().motion().pitchServo().moveWithSpeed(0, 80);
        return;
    }
    avatar.clearSpeech();
    ShowFace(faces().front());
    if (is_resting_) {
        StartIdle();
    }
}

void StackChanAvatarDisplay::showFace(const std::string& name)
{
    LvglLockGuard lock;
    const Face* face = findFace(name);
    if (!face) {
        ESP_LOGW(TAG, "Unknown face: %s", name.c_str());
        face = &faces().front();
    }
    ShowFace(*face);
}

void StackChanAvatarDisplay::ShowFace(const Face& face)
{
    auto& stackchan = GetStackChan();
    face_player_.show(stackchan.avatar(), face, speaking_modifier_id_ < 0);

    // Resync blink modifier base eye weights
    auto blink_modifier = static_cast<BlinkModifier*>(stackchan.getModifier(blink_modifier_id_));
    if (blink_modifier) {
        blink_modifier->resyncEyeWeights();
    }
}

void StackChanAvatarDisplay::showAnswer(const std::string& text)
{
    LvglLockGuard lock;
    GetStackChan().avatar().setSpeech(text);
}

void StackChanAvatarDisplay::showQuestion(const std::string& text)
{
    LvglLockGuard lock;
    user_bubble_->show(text.c_str());
}

void StackChanAvatarDisplay::clearText()
{
    LvglLockGuard lock;
    GetStackChan().avatar().clearSpeech();
    user_bubble_->hide();
}

void StackChanAvatarDisplay::setFont(const lv_font_t* font)
{
    LvglLockGuard lock;
    GetStackChan().avatar().setSpeechTextFont(const_cast<lv_font_t*>(font));
    user_bubble_->setFont(font);
}

void StackChanAvatarDisplay::SetSpeaking(bool speaking)
{
    auto& stackchan = GetStackChan();
    user_bubble_->setAnswering(speaking);
    if (speaking == (speaking_modifier_id_ >= 0)) {
        return;
    }
    if (speaking) {
        speaking_modifier_id_ = stackchan.addModifier(std::make_unique<SpeakingModifier>(0, 180, false));
    } else {
        stackchan.removeModifier(speaking_modifier_id_);
        stackchan.avatar().mouth().setWeight(0);
        speaking_modifier_id_ = -1;
    }
}

void StackChanAvatarDisplay::show(Conversation::Face face)
{
    LvglLockGuard lock;
    auto& stackchan = GetStackChan();
    EndStart();
    if (is_sleeping_) {
        is_sleeping_ = false;
        stackchan.avatar().clearSpeech();
    }
    SetSpeaking(face == Conversation::Face::Speaking);
    is_resting_ = face == Conversation::Face::Resting;
    is_resting_ ? StartIdle() : StopIdle();
    // The wake word also works while an error is shown
    leds::wake(is_resting_ || face == Conversation::Face::Error);

    switch (face) {
        case Conversation::Face::Listening:
            // Whoever speaks to the assistant looks it in the face
            if (configGet().goesToBase(APP_AI) && !stackchan.motion().isModifyLocked()) {
                headToBase();
            }
            if (auto pet = static_cast<HeadPetModifier*>(stackchan.getModifier(head_pet_modifier_id_))) {
                const Config config = configGet();
                pet->setRestoreAngles(config.baseYaw, config.basePitch);
            }
            [[fallthrough]];
        case Conversation::Face::Resting:
        case Conversation::Face::Error: ShowFace(faces().front()); break;
        case Conversation::Face::Speaking: break;  // follows with the first word
    }
}
