// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#include "menu_view.h"
#include "core/config.h"
#include "core/texts.h"
#include "device/card.h"
#include "notes/notes.h"

using namespace kit;

static constexpr uint32_t CHECK_MS = 1000;

// Without a memory card the camera has no place for its photos
static bool cameraUsable(const Config& c)
{
    return c.visible(APP_CAMERA) && card::info().state == card::State::Ready;
}

MenuView::MenuView(lv_obj_t* parent, int start, std::function<void(int)> onOpen)
{
    static const struct {
        T name;
        uint32_t color;
        const lv_image_dsc_t* icon;
    } tiles[] = {  // in the order of enum App
        {T::appAi, 0x33CC99, &e_icon_ai},
        {T::appPrinter, 0xF4A354, &e_icon_printer},
        {T::appHome, 0x60A5FA, &e_icon_home},
        {T::notes, 0xA79FF2, &e_icon_notes},
        {T::camera, 0xF28CB1, &e_icon_camera},
        {T::settings, 0xB3B3B3, &e_icon_settings},
    };
    const Config c = configGet();
    size_t first   = 0;
    camera_        = cameraUsable(c);
    checkedAt_     = lv_tick_get();
    for (const App app : APP_ORDER) {
        if (app == start) first = apps_.size();
        if (app == APP_CAMERA ? camera_ : c.visible(app)) apps_.push_back(app);
    }
    if (start >= APP_COUNT) first = apps_.size();
    apps_.push_back(APP_COUNT);
    root_  = box(parent, 0, 0, W, H, BG);
    pager_ = std::make_unique<Pager>(root_, apps_.size(), dark() ? TEXT : INK, dark() ? DOT : 0x5B6066, 216);
    for (size_t page = 0; page < apps_.size(); page++) {
        const int i = apps_[page];
        lv_obj_t* p = pager_->page(page);
        lv_obj_set_style_bg_opa(p, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(p, lv_color_hex(dark() ? BG : tiles[i].color), 0);
        lv_obj_add_flag(p, LV_OBJ_FLAG_CLICKABLE);
        onEvent(p, LV_EVENT_CLICKED, [onOpen, i]() { onOpen(i); });
        lv_obj_align(label(p, &e_f24, dark() ? TEXT : INK, tr(tiles[i].name)), LV_ALIGN_TOP_MID, 0, 20);
        lv_obj_align(icon(p, tiles[i].icon, dark() ? tiles[i].color : INK), LV_ALIGN_TOP_MID, 0, 72);
        if (i != APP_NOTES) continue;
        unread_ = box(p, 202, 62, 34, 34, PRIMARY, 17);
        count_  = line(unread_, 0, 7, 34, &e_f16, WHITE, "", LV_TEXT_ALIGN_CENTER);
        lv_obj_add_flag(unread_, LV_OBJ_FLAG_HIDDEN);
    }
    pager_->show(first);
}

void MenuView::update()
{
    pager_->update();
    if (!unread_) return;
    const int unread = notesUnread();
    if (unread == shownUnread_) return;
    shownUnread_ = unread;
    setVisible(unread_, unread > 0);
    setText(count_, std::to_string(unread).c_str());
}

bool MenuView::outdated()
{
    // Not under the finger
    if (lv_tick_get() - checkedAt_ < CHECK_MS || lv_indev_get_scroll_obj(lv_indev_get_next(nullptr))) return false;
    checkedAt_ = lv_tick_get();
    return cameraUsable(configGet()) != camera_;
}

MenuView::~MenuView()
{
    lv_obj_delete(root_);
}
