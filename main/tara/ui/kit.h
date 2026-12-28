// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// Building blocks of the user interface. Pure LVGL, so that the views can be drawn on a PC, too. All calls need the
// LVGL lock.
#pragma once
#include <functional>
#include <lvgl.h>
#include <memory>
#include <string>
#include <vector>

extern "C" {
LV_FONT_DECLARE(e_f12)
LV_FONT_DECLARE(e_f14)
LV_FONT_DECLARE(e_f16)
LV_FONT_DECLARE(e_f20)
LV_FONT_DECLARE(e_f24)
LV_FONT_DECLARE(e_n30)
LV_FONT_DECLARE(e_n44)
extern const lv_image_dsc_t e_icon_ai, e_icon_printer, e_icon_home, e_icon_notes, e_icon_camera, e_icon_settings;
extern const lv_image_dsc_t e_icon_light, e_icon_play, e_icon_pause, e_icon_stop, e_icon_cube, e_icon_house, e_icon_letter;
extern const lv_image_dsc_t e_icon_up, e_icon_down, e_icon_left, e_icon_right;
extern const lv_image_dsc_t e_choice_huge[], e_choice_large[], e_choice_small[];  // 57, 38 and 26 pixels, see choice_icons.h
extern const lv_image_dsc_t e_icon_back, e_icon_photos, e_icon_adjust, e_icon_gear, e_icon_refresh, e_icon_hourglass, e_icon_head_up, e_icon_head_down, e_icon_head_reset;
}

namespace kit {

constexpr int W = 320, H = 240;

// Colors of the chosen design. setDark() applies to everything that is built afterwards.
struct Palette {
    uint32_t bg, text, soft, dim, faint, dot, card, button, button2, blue, orange, green, play, red, yellow;
    uint32_t accent, selected;
};
void setDark(bool on);
bool dark();
const Palette& colors();

// Short names that always return the color of the current design
struct Shade {
    uint32_t Palette::*field;
    operator uint32_t() const { return colors().*field; }
};
constexpr Shade BG{&Palette::bg}, TEXT{&Palette::text}, SOFT{&Palette::soft}, DIM{&Palette::dim}, FAINT{&Palette::faint},
    DOT{&Palette::dot}, CARD{&Palette::card}, BUTTON{&Palette::button}, BUTTON2{&Palette::button2}, BLUE{&Palette::blue},
    ORANGE{&Palette::orange}, GREEN{&Palette::green}, PLAY{&Palette::play}, RED{&Palette::red}, YELLOW{&Palette::yellow},
    ACCENT{&Palette::accent}, SELECTED{&Palette::selected};
// Colored surfaces with white text, the same in both designs. PRIMARY also shows what is switched on.
constexpr uint32_t PRIMARY = 0x615B9E, WHITE = 0xFFFFFF, INK = 0x0B1015;

// Symbols in e_f14/e_f16/e_f24
#define SYM_CHECK "\xEF\x80\x8C"
#define SYM_NEXT "\xEF\x81\x94"
#define SYM_DELETE "\xEF\x95\x9A"
#define SYM_SHIFT "\xEF\x81\xA2"
#define SYM_BOLT "\xEF\x83\xA7"
#define SYM_WARN "\xEF\x81\xB1"      // only e_f24
#define SYM_WIFI "\xEF\x87\xAB"      // only e_f24
#define SYM_WAIT "\xEF\x89\x94"      // only e_f24

lv_obj_t* box(lv_obj_t* parent, int x, int y, int w, int h, uint32_t color, int radius = 0);
lv_obj_t* label(lv_obj_t* parent, const lv_font_t* font, uint32_t color, const char* text);
lv_obj_t* labelAt(lv_obj_t* parent, int x, int y, const lv_font_t* font, uint32_t color, const char* text);
// Single line with a fixed width, text that is too long ends with "..."
lv_obj_t* line(lv_obj_t* parent, int x, int y, int w, const lv_font_t* font, uint32_t color, const char* text,
               lv_text_align_t align = LV_TEXT_ALIGN_LEFT);
lv_obj_t* icon(lv_obj_t* parent, const lv_image_dsc_t* image, uint32_t color);
// Clicks and repeats only count while the finger is on the object. Whoever slides off and lets go has changed their mind.
void onEvent(lv_obj_t* obj, lv_event_code_t code, std::function<void()> action);
lv_obj_t* button(lv_obj_t* parent, int x, int y, int w, int h, uint32_t color, int radius, std::function<void()> action);
lv_obj_t* textButton(lv_obj_t* parent, int x, int y, int w, int h, uint32_t color, uint32_t textColor,
                     const lv_font_t* font, const char* text, std::function<void()> action);

// Head of a page: small heading, optionally with the back arrow in front. The content begins below.
constexpr int HEADER = 28, HEADER_BACK = 36;
void header(lv_obj_t* parent, const char* title, std::function<void()> back = nullptr);
lv_obj_t* backButton(lv_obj_t* parent, int x, int y, int w, int h, std::function<void()> action);
// Area from y to the lower edge that scrolls vertically and shows a scroll bar then
lv_obj_t* scrollArea(lv_obj_t* parent, int y, int padBottom = 12);
// Row of a menu across the full width: name, a note below, optionally the arrow at the right
constexpr int MENU_ROW = 46, MENU_STEP = 51;
struct MenuRow {
    lv_obj_t *box, *name, *detail, *next;  // next: the arrow or nullptr
};
MenuRow menuRow(lv_obj_t* parent, int y, int height, uint32_t color, const char* name, const char* detail, bool next);
// slide(value, released). When released, the value comes even without a change.
lv_obj_t* slider(lv_obj_t* parent, int x, int y, int w, int min, int value, std::function<void(int, bool)> slide);

// Only redraw after a real change
void setText(lv_obj_t* label, const char* text);
void setTextColor(lv_obj_t* obj, uint32_t color);
void setBgColor(lv_obj_t* obj, uint32_t color);
void setVisible(lv_obj_t* obj, bool on);
void setEnabled(lv_obj_t* obj, bool on);

// Pages side by side with dots. Swiping goes round in circles.
class Pager {
public:
    Pager(lv_obj_t* parent, int count, uint32_t dotOn, uint32_t dotOff, int dotY);
    lv_obj_t* page(int i) const { return pages_[i]; }
    int current() const;
    void show(int i);
    void update();

private:
    lv_obj_t* scroller_;
    std::vector<lv_obj_t*> pages_, dots_;
    std::vector<int> slot_;
    int shownDot_ = -1;
    int target_   = 0;       // place where the swipe ends
    bool dragging_ = false, moving_ = false;
    int start_ = 0, low_ = 0, high_ = 0;  // scroll position when touched and its limits until released
    int slots() const { return pages_.size() == 2 ? 3 : pages_.size(); }
    int visibleSlot() const;
    void place();
    void onScroll(lv_event_t* e);
};

// Battery and Wi-Fi at the right of a bar at the upper edge
class StatusBar {
public:
    StatusBar(lv_obj_t* parent, uint32_t color, uint32_t faint);
    void update();

private:
    lv_obj_t *bars_[4], *percent_, *fill_, *bolt_;
    uint32_t color_, faint_;
    int shownBars_ = -1, shownPercent_ = -1;
    bool shownCharging_ = false;
};

// Question across the whole screen with "No" and a second answer. It stays until the caller deletes it.
lv_obj_t* question(lv_obj_t* parent, const char* title, const char* text, const char* yes, uint32_t color,
                   std::function<void()> onNo, std::function<void()> onYes);

// Question across the whole screen
class Dialog {
public:
    void open(lv_obj_t* parent, const char* title, const char* text, const char* yes, uint32_t color,
              std::function<void()> action);
    void close();
    bool isOpen() const { return panel_ != nullptr; }

private:
    lv_obj_t* panel_ = nullptr;
};

class Toast {
public:
    void show(lv_obj_t* parent, const char* text);
    void update();
    void close();

private:
    lv_obj_t* label_ = nullptr;
    uint32_t until_ = 0;
};

}  // namespace kit
