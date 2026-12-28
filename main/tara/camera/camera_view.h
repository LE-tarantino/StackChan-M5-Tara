// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// App "Camera": live view with countdown and adjustments, and the photos on the memory card
#pragma once
#include "camera.h"
#include "core/texts.h"
#include "ui/head_tilt.h"
#include "ui/kit.h"

class CameraView {
public:
    CameraView(lv_obj_t* parent, std::function<void()> onSettings);
    ~CameraView();
    void update(bool screenOff);

private:
    enum class Mode { Message, Live, Photos } mode_ = Mode::Message;
    lv_obj_t* root_;
    std::function<void()> onSettings_;
    kit::Toast toast_;
    kit::Dialog dialog_;
    T message_          = T::loading;
    card::State card_   = card::State::Unknown;
    uint32_t checkedAt_ = 0;
    bool open_ = false, wantPhotos_ = false, wantLive_ = false;

    // Live view
    lv_image_dsc_t picture_ = {};
    lv_obj_t *live_ = nullptr, *hint_ = nullptr, *panel_ = nullptr, *gear_ = nullptr, *circle_ = nullptr, *flash_ = nullptr;
    lv_obj_t *number_ = nullptr, *keys_[2] = {}, *headKeys_ = nullptr;
    HeadTilt tilt_;
    lv_point_t pressedAt_ = {};
    uint32_t openedAt_ = 0, firesAt_ = 0, flashAt_ = 0;
    bool counting_ = false, saving_ = false;
    bool panelWanted_ = false, panelChanged_ = false;

    // Photos
    std::vector<card::FileName> photos_;
    size_t at_ = 0;  // the one shown
    int wantStep_ = 0;
    bool finding_ = false, loading_ = false;
    std::shared_ptr<const camera::Photo> photo_;
    lv_image_dsc_t photoImage_ = {};
    lv_obj_t *image_ = nullptr, *caption_ = nullptr, *note_ = nullptr, *delete_ = nullptr;

    void clear();
    void showMessage(T text);
    void showLive();
    void updateLive();
    void onTap();
    void shoot();
    void countDown(bool on);
    void buildPanel();
    void showPhotos();
    void updatePhotos();
    void showPhoto(size_t index);
    lv_obj_t* roundKey(lv_obj_t* parent, int x, int y, const lv_image_dsc_t* image, std::function<void()> action);
};
