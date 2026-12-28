// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#include "camera_view.h"
#include "core/config.h"
#include "device/device.h"
#include <algorithm>
#include <utility>

using namespace kit;

// On top of a picture the colors are the same in both designs
static constexpr uint32_t BLACK = 0x000000;
static constexpr int STILL = 12;      // a tap moves by less than this
static constexpr uint32_t HINT_MS = 6000, FLASH_MS = 120, CHECK_MS = 500;
static constexpr T EFFECTS[EFFECT_COUNT] = {T::effectNormal, T::effectMono, T::effectSepia, T::effectNegative};

static lv_obj_t* veil(lv_obj_t* parent, int x, int y, int w, int h, int radius, lv_opa_t opacity = LV_OPA_60)
{
    lv_obj_t* b = box(parent, x, y, w, h, BLACK, radius);
    lv_obj_set_style_bg_opa(b, opacity, 0);
    return b;
}

static void describe(lv_image_dsc_t& image, const uint16_t* pixels, int width, int height)
{
    image.header.magic  = LV_IMAGE_HEADER_MAGIC;
    image.header.cf     = LV_COLOR_FORMAT_RGB565;
    image.header.w      = width;
    image.header.h      = height;
    image.header.stride = width * sizeof(uint16_t);
    image.data_size     = width * height * sizeof(uint16_t);
    image.data          = reinterpret_cast<const uint8_t*>(pixels);
}

CameraView::CameraView(lv_obj_t* parent, std::function<void()> onSettings) : onSettings_(std::move(onSettings))
{
    root_ = box(parent, 0, 0, W, H, BLACK);
    showMessage(T::loading);
    checkedAt_ = lv_tick_get() - CHECK_MS;
}

CameraView::~CameraView()
{
    toast_.close();
    lv_obj_delete(root_);
    if (open_) camera::close();
}

lv_obj_t* CameraView::roundKey(lv_obj_t* parent, int x, int y, const lv_image_dsc_t* image, std::function<void()> action)
{
    lv_obj_t* b = button(parent, x, y, 46, 46, BLACK, 23, std::move(action));
    lv_obj_set_style_bg_opa(b, LV_OPA_60, 0);
    lv_obj_center(icon(b, image, WHITE));
    return b;
}

void CameraView::clear()
{
    dialog_.close();
    lv_obj_clean(root_);
    live_ = hint_ = panel_ = gear_ = circle_ = flash_ = number_ = headKeys_ = keys_[0] = keys_[1] = nullptr;
    image_ = caption_ = note_ = delete_ = nullptr;
    counting_ = panelWanted_ = panelChanged_ = false;
}

void CameraView::showMessage(T text)
{
    clear();
    mode_       = Mode::Message;
    message_    = text;
    lv_obj_t* l = label(root_, &e_f16, WHITE, tr(text));
    lv_obj_set_width(l, 280);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_center(l);
}

/* ------------------------------- Live view -------------------------------- */

void CameraView::showLive()
{
    clear();
    mode_      = Mode::Live;
    wantLive_  = false;
    openedAt_  = lv_tick_get();
    const Config c = configGet();

    live_ = lv_image_create(root_);
    lv_obj_set_pos(live_, 0, 0);
    if (picture_.data) lv_image_set_src(live_, &picture_);
    // The whole surface is the trigger, the keys lie above
    lv_obj_t* surface = box(root_, 0, 0, W, H, BLACK);
    lv_obj_set_style_bg_opa(surface, LV_OPA_TRANSP, 0);
    lv_obj_add_flag(surface, LV_OBJ_FLAG_CLICKABLE);
    onEvent(surface, LV_EVENT_PRESSED, [this]() { lv_indev_get_point(lv_indev_active(), &pressedAt_); });
    onEvent(surface, LV_EVENT_SHORT_CLICKED, [this]() {
        lv_point_t p;
        lv_indev_get_point(lv_indev_active(), &p);
        if (LV_ABS(p.x - pressedAt_.x) < STILL && LV_ABS(p.y - pressedAt_.y) < STILL) onTap();
    });

    char text[160];
    lv_snprintf(text, sizeof(text), "%s: %s\n%d s: %s", tr(T::cameraShoot), tr(c.cameraShoot == SHOOT_BY_DISPLAY ? T::tapDisplay : T::tapHead),
                c.cameraDelay, tr(c.cameraTimer == TIMER_BY_DISPLAY ? T::tapDisplay : T::strokeHead));
    hint_ = veil(root_, 8, 176, 250, 40, 10);
    labelAt(hint_, 10, 5, &e_f12, WHITE, text);

    keys_[0] = roundKey(root_, 266, 26, &e_icon_adjust, [this]() {
        panelWanted_  = !panel_;
        panelChanged_ = true;
    });
    // A tap between them or just beside them must not take a photo
    headKeys_ = box(root_, 0, 18, 66, 112, BLACK);
    lv_obj_set_style_bg_opa(headKeys_, LV_OPA_TRANSP, 0);
    lv_obj_add_flag(headKeys_, LV_OBJ_FLAG_CLICKABLE);
    roundKey(headKeys_, 8, 8, &e_icon_head_up, [this]() { tilt_.by(HeadTilt::STEP); });
    roundKey(headKeys_, 8, 60, &e_icon_head_down, [this]() { tilt_.by(-HeadTilt::STEP); });
    keys_[1] = roundKey(root_, 266, 172, &e_icon_photos, [this]() { wantPhotos_ = true; });
}

void CameraView::shoot()
{
    if (saving_ || camera::state() != camera::State::Live) return;
    countDown(false);
    standbyWake();
    saving_  = true;
    camera::shoot();
    if (hint_) lv_obj_delete(hint_);
    hint_    = nullptr;
    flash_   = box(root_, 0, 0, W, H, WHITE);
    flashAt_ = lv_tick_get();
}

void CameraView::countDown(bool on)
{
    if (on == counting_ || (on && (saving_ || camera::state() != camera::State::Live))) return;
    counting_ = on;
    if (!on) {
        lv_obj_delete(circle_);
        circle_ = number_ = nullptr;
        return;
    }
    toast_.close();
    if (hint_) lv_obj_delete(hint_);
    hint_    = nullptr;
    firesAt_ = lv_tick_get() + configGet().cameraDelay * 1000;
    circle_  = box(root_, 0, 0, W, H, BLACK);
    lv_obj_set_style_bg_opa(circle_, LV_OPA_TRANSP, 0);
    lv_obj_remove_flag(circle_, LV_OBJ_FLAG_CLICKABLE);  // the surface below takes the tap
    veil(circle_, 105, 55, 110, 110, 55);
    number_ = line(circle_, 105, 86, 110, &e_n44, WHITE, "", LV_TEXT_ALIGN_CENTER);
    lv_obj_t* below = veil(circle_, 70, 176, 180, 26, 10);
    line(below, 0, 5, 180, &e_f12, WHITE, tr(T::tapCancels), LV_TEXT_ALIGN_CENTER);
}

void CameraView::onTap()
{
    if (panel_) {
        panelWanted_  = false;
        panelChanged_ = true;
        return;
    }
    if (counting_) return countDown(false);
    const Config c = configGet();
    if (c.cameraShoot == SHOOT_BY_DISPLAY) {
        shoot();
    } else if (c.cameraTimer == TIMER_BY_DISPLAY) {
        countDown(true);
    }
}

// Effect and brightness at the lower edge, the picture above shows them right away
void CameraView::buildPanel()
{
    if (panel_) lv_obj_delete(panel_);
    if (gear_) lv_obj_delete(gear_);
    panel_ = gear_ = nullptr;
    if (!panelWanted_) return;
    if (hint_) lv_obj_delete(hint_);
    hint_          = nullptr;
    const Config c = configGet();
    gear_          = roundKey(root_, 8, 26, &e_icon_gear, onSettings_);
    panel_         = veil(root_, 0, 124, W, 116, 0, LV_OPA_70);
    lv_obj_add_flag(panel_, LV_OBJ_FLAG_CLICKABLE);  // a tap beside the keys does nothing
    for (int i = 0; i < EFFECT_COUNT; i++) {
        lv_obj_t* b = button(panel_, 6 + i * 78, 6, 74, 40, i == c.cameraEffect ? PRIMARY : 0x3A3F47, 10, [this, i]() {
            configUpdate([i](Config& x) { x.cameraEffect = i; });
            panelChanged_ = true;
        });
        lv_obj_t* l = label(b, &e_f12, WHITE, tr(EFFECTS[i]));
        lv_obj_set_width(l, 70);
        lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_center(l);
    }
    line(panel_, 12, 61, 120, &e_f14, WHITE, tr(T::fullBrightness));
    auto step = [&](int x, const char* sign, int by) {
        const bool possible = LV_ABS(c.cameraBrightness + by) <= CAMERA_BRIGHTNESS;
        textButton(panel_, x, 51, 56, 38, 0x3A3F47, possible ? WHITE : 0x7A808A, &e_f20, sign, [this, by]() {
            configUpdate([by](Config& x) { x.cameraBrightness = std::clamp(x.cameraBrightness + by, -CAMERA_BRIGHTNESS, CAMERA_BRIGHTNESS); });
            panelChanged_ = true;
        });
    };
    step(140, "-", -1);
    line(panel_, 198, 60, 58, &e_f16, WHITE, ((c.cameraBrightness > 0 ? "+" : "") + std::to_string(c.cameraBrightness)).c_str(), LV_TEXT_ALIGN_CENTER);
    step(258, "+", 1);
}

void CameraView::updateLive()
{
    const uint32_t now = lv_tick_get();
    if (const uint16_t* pixels = camera::view()) {
        describe(picture_, pixels, VIEW_W, VIEW_H);
        lv_image_set_src(live_, &picture_);
        lv_obj_invalidate(live_);
    }
    if (hint_ && now - openedAt_ >= HINT_MS) {
        lv_obj_delete(hint_);
        hint_ = nullptr;
    }
    if (flash_ && now - flashAt_ >= FLASH_MS) {
        lv_obj_delete(flash_);
        flash_ = nullptr;
    }
    if (panelChanged_) {
        panelChanged_ = false;
        buildPanel();
    }
    if (saving_) {
        const camera::Shot shot = camera::shot();
        if (shot != camera::Shot::Busy) {
            saving_ = false;
            toast_.show(lv_layer_top(), tr(shot == camera::Shot::Stored ? T::photoStored : T::photoNotStored));
        }
    }
    const camera::Head head = camera::head();
    if (head != camera::Head::None && !saving_) {
        standbyWake();
        const Config c = configGet();
        if (counting_) {
            countDown(false);
        } else if (head == camera::Head::Tap && c.cameraShoot == SHOOT_BY_HEAD) {
            shoot();
        } else if (head == camera::Head::Stroke && c.cameraTimer == TIMER_BY_STROKE) {
            countDown(true);
        }
    }
    if (counting_) {
        standbyWake();
        const int32_t left = static_cast<int32_t>(firesAt_ - now);
        if (left <= 0) {
            shoot();
            if (counting_) countDown(false);
        } else {
            setText(number_, std::to_string((left + 999) / 1000).c_str());
        }
    }
    // While counting down and storing, the keys would only be in the way
    for (lv_obj_t* key : keys_) setVisible(key, !counting_ && !saving_ && !(panel_ && key == keys_[1]));
    setVisible(headKeys_, !counting_ && !saving_ && !panel_);
}

/* --------------------------------- Photos --------------------------------- */

void CameraView::showPhotos()
{
    clear();
    toast_.close();
    mode_       = Mode::Photos;
    wantPhotos_ = false;
    photo_.reset();
    photos_.clear();
    loading_ = false;
    finding_ = true;
    at_      = SIZE_MAX;  // the newest one
    camera::find();

    image_ = lv_image_create(root_);
    note_  = label(root_, &e_f16, WHITE, tr(T::loading));
    lv_obj_center(note_);
    lv_obj_t* surface = box(root_, 0, 0, W, H, BLACK);
    lv_obj_set_style_bg_opa(surface, LV_OPA_TRANSP, 0);
    lv_obj_add_flag(surface, LV_OBJ_FLAG_CLICKABLE);
    onEvent(surface, LV_EVENT_PRESSED, [this]() { lv_indev_get_point(lv_indev_active(), &pressedAt_); });
    onEvent(surface, LV_EVENT_RELEASED, [this]() {
        lv_point_t p;
        lv_indev_get_point(lv_indev_active(), &p);
        const int way = p.x - pressedAt_.x;
        if (LV_ABS(way) < 50 || LV_ABS(way) <= LV_ABS(p.y - pressedAt_.y) || photos_.empty()) return;
        if (way < 0 && at_ + 1 < photos_.size()) showPhoto(at_ + 1);
        if (way > 0 && at_ > 0) showPhoto(at_ - 1);
    });

    lv_obj_t* bar = veil(root_, 0, 0, W, 38, 0);
    lv_obj_set_ext_click_area(roundKey(bar, 2, -4, &e_icon_back, [this]() { wantLive_ = true; }), 4);
    caption_ = line(bar, 52, 11, 180, &e_f14, WHITE, "", LV_TEXT_ALIGN_CENTER);
    delete_  = textButton(bar, 236, 4, 80, 30, 0xC62828, WHITE, &e_f14, tr(T::noteDelete), [this]() {
        if (photos_.empty() || finding_) return;
        dialog_.open(root_, tr(T::askPhotoDelete), tr(T::askPhotoDeleteHint), tr(T::yesDelete), 0xC62828, [this]() {
            camera::remove(photos_[at_].text);
            finding_ = true;
        });
    });
    lv_obj_set_ext_click_area(delete_, 4);
    setVisible(delete_, false);
}

void CameraView::showPhoto(size_t index)
{
    at_      = index;
    loading_ = true;
    camera::load(photos_[index].text);
    setText(caption_, (std::to_string(index + 1) + "/" + std::to_string(photos_.size()) + "  " + photoCaption(photos_[index].text)).c_str());
    // Built again, so that there are only keys that lead somewhere
    for (lv_obj_t*& key : keys_) {
        if (key) lv_obj_delete(key);
        key = nullptr;
    }
    if (index > 0) keys_[0] = roundKey(root_, 4, 97, &e_icon_left, [this]() { wantStep_ = -1; });
    if (index + 1 < photos_.size()) keys_[1] = roundKey(root_, 270, 97, &e_icon_right, [this]() { wantStep_ = 1; });
}

void CameraView::updatePhotos()
{
    if (finding_ && camera::found(photos_)) {
        finding_ = false;
        setVisible(delete_, !photos_.empty());
        if (photos_.empty()) {
            for (lv_obj_t*& key : keys_) {
                if (key) lv_obj_delete(key);
                key = nullptr;
            }
            photo_.reset();
            lv_image_set_src(image_, nullptr);
            setText(caption_, "");
            setText(note_, tr(T::photosNone));
            setVisible(note_, true);
        } else {
            showPhoto(LV_MIN(at_, photos_.size() - 1));
        }
    }
    if (const int step = std::exchange(wantStep_, 0); step && !photos_.empty() && !finding_) {
        const size_t target = at_ + step;
        if (target < photos_.size()) showPhoto(target);
    }
    if (!loading_) return;
    auto photo = camera::loaded();
    if (!photo) return;
    loading_ = false;
    photo_   = std::move(photo);
    const bool ok = photo_->width > 0;
    if (ok) {
        describe(photoImage_, photo_->pixels.data(), photo_->width, photo_->height);
        lv_image_set_src(image_, &photoImage_);
        lv_obj_center(image_);
        lv_obj_invalidate(image_);
    } else {
        lv_image_set_src(image_, nullptr);
    }
    setText(note_, tr(T::photoUnreadable));
    lv_obj_center(note_);
    setVisible(note_, !ok);
}

/* --------------------------------------------------------------------------- */

void CameraView::update(bool screenOff)
{
    toast_.update();
    const uint32_t now = lv_tick_get();
    if (now - checkedAt_ < CHECK_MS && !open_) return;
    // Without a screen nobody needs the picture, and the camera takes a lot of current
    const card::State card = now - checkedAt_ >= CHECK_MS ? card::info().state : card_;
    if (now - checkedAt_ >= CHECK_MS) checkedAt_ = now;
    card_                  = card;
    const bool usable      = card == card::State::Ready && !screenOff;
    if (!usable) {
        if (open_ && !saving_) {
            camera::close();
            open_ = false;
        }
        const T text = card == card::State::Unknown || card == card::State::Ready ? T::loading : T::cameraNeedsCard;
        if (!open_ && (mode_ != Mode::Message || message_ != text)) showMessage(text);
        if (!open_) return;
    }
    if (!open_) {
        camera::open();
        open_   = true;
        saving_ = false;
    }
    const camera::State state = camera::state();
    if (state == camera::State::Failed && mode_ != Mode::Photos) {
        saving_ = false;
        if (mode_ != Mode::Message || message_ != T::cameraBroken) showMessage(T::cameraBroken);
        return;
    }
    if (wantPhotos_) showPhotos();
    if (mode_ == Mode::Message || wantLive_) {
        if (state != camera::State::Live && !wantLive_) return;
        photo_.reset();
        showLive();
    }
    mode_ == Mode::Live ? updateLive() : updatePhotos();
}
