/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once
#include <ai/conversation.h>
#include <ai/face_player.h>
#include <ui/busy_face.h>
#include <ui/user_bubble.h>
#include <esp_lcd_panel_io.h>
#include <esp_lcd_panel_ops.h>
#include <memory>
#include <string>

// The screen with LVGL and, in the AI assistant, the face
class StackChanAvatarDisplay {
public:
    StackChanAvatarDisplay(esp_lcd_panel_io_handle_t io, esp_lcd_panel_handle_t panel);
    StackChanAvatarDisplay(const StackChanAvatarDisplay&)            = delete;
    StackChanAvatarDisplay& operator=(const StackChanAvatarDisplay&) = delete;

    lv_display_t* lvglDisplay();

    // Only in the AI assistant. Everything takes the LVGL lock itself.
    void createFace();  // before everything that follows, with an hourglass until the first show()
    void show(Conversation::Face face);
    void showFace(const std::string& name);  // see ai/faces.h
    void showAnswer(const std::string& text);
    void showQuestion(const std::string& text);
    void clearText();
    void setFont(const lv_font_t* font);  // for both texts
    void setSleeping(bool sleeping);

private:
    lv_display_t* display_              = nullptr;
    int speaking_modifier_id_           = -1;
    int idle_motion_modifier_id_        = -1;
    int idle_expression_modifier_id_    = -1;
    int blink_modifier_id_              = -1;
    int head_pet_modifier_id_           = -1;
    FacePlayer face_player_;
    bool is_sleeping_ = false;
    bool is_resting_  = false;
    std::unique_ptr<UserBubble> user_bubble_;
    std::unique_ptr<BusyFace> busy_face_;  // until the assistant is ready for the first time

    // With the lock
    void EndStart();
    void ShowFace(const Face& face);
    void SetSpeaking(bool speaking);
    void StartIdle();
    void StopIdle();
};
