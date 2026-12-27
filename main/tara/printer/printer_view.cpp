// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#include "printer_view.h"
#include "core/clock.h"
#include "core/config.h"
#include "moonraker.h"
#include "thumbnail.h"
#include <src/misc/cache/instance/lv_image_cache.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
#ifdef ESP_PLATFORM
#include <esp_heap_caps.h>
static void* imageAlloc(size_t n) { return heap_caps_calloc(1, n, MALLOC_CAP_SPIRAM); }
#else
#include <cstdlib>
static void* imageAlloc(size_t n) { return calloc(1, n); }
#endif

using namespace kit;

static void duration(char* out, size_t size, long sec)
{
    if (sec < 0) {
        snprintf(out, size, "--");
    } else if (sec < 3600) {
        snprintf(out, size, "%ld min", (sec + 30) / 60);
    } else {
        snprintf(out, size, "%ld:%02ld h", sec / 3600, sec / 60 % 60);
    }
}

static void number(lv_obj_t* l, float v, const char* unit, float factor = 1)
{
    char text[24];
    if (std::isnan(v)) {
        snprintf(text, sizeof(text), "--");
    } else {
        snprintf(text, sizeof(text), "%ld%s", lroundf(v * factor), unit);
    }
    setText(l, text);
}

// Names like "Bambu Lab" and "Chamber" only fit into a narrow tile when set tightly
static void setNarrow(lv_obj_t* l, const char* text)
{
    lv_point_t size;
    lv_text_get_size(&size, text, &e_f12, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    const int space = size.x > lv_obj_get_style_width(l, LV_PART_MAIN) ? -1 : 0;
    if (lv_obj_get_style_text_letter_space(l, LV_PART_MAIN) != space) lv_obj_set_style_text_letter_space(l, space, 0);
    setText(l, text);
}

// The largest font in which the text fits on one line
static void setFitting(lv_obj_t* l, const char* text)
{
    const lv_font_t* font = &e_f12;
    for (const lv_font_t* f : {&e_f16, &e_f14}) {
        lv_point_t size;
        lv_text_get_size(&size, text, f, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
        if (size.x > lv_obj_get_style_width(l, LV_PART_MAIN)) continue;
        font = f;
        break;
    }
    if (lv_obj_get_style_text_font(l, LV_PART_MAIN) != font) lv_obj_set_style_text_font(l, font, 0);
    setText(l, text);
}

// File name without folder and extension
static std::string prettyName(const char* path)
{
    const char* base = strrchr(path, '/');
    std::string name = base ? base + 1 : path;
    for (const char* ext : {".gcode", ".gco", ".g"}) {
        size_t n = strlen(ext);
        if (name.size() > n && !name.compare(name.size() - n, n, ext)) {
            name.resize(name.size() - n);
            break;
        }
    }
    return name;
}

static void imageDescriptor(lv_image_dsc_t& d, int w, int h, uint16_t* pixels)
{
    d.header.magic  = LV_IMAGE_HEADER_MAGIC;
    d.header.cf     = LV_COLOR_FORMAT_RGB565;
    d.header.w      = w;
    d.header.h      = h;
    d.header.stride = w * 2;
    d.data_size     = w * h * 2;
    d.data          = reinterpret_cast<const uint8_t*>(pixels);
}

PrinterView::PrinterView(lv_obj_t* parent, std::function<void()> onSettings)
{
    thumb_ = static_cast<uint16_t*>(imageAlloc(THUMB_SIZE * THUMB_SIZE * 2));
    zoom_  = static_cast<uint16_t*>(imageAlloc(ZOOM_W * ZOOM_H * 2));
    imageDescriptor(thumbDsc_, THUMB_SIZE, THUMB_SIZE, thumb_);
    imageDescriptor(zoomDsc_, ZOOM_W, ZOOM_H, zoom_);
    moonrakerGet(st_);
    shownNotice_         = st_.noticeGeneration;  // do not repeat old messages
    st_.thumbGeneration  = ~0u;                   // take the picture along with the first query

    root_    = box(parent, 0, 0, W, H, BG);
    content_ = box(root_, 0, 0, W, H, BG);
    buildPages();

    offline_  = box(root_, 0, 0, W, H, BG);
    offTitle_ = label(offline_, &e_f24, ORANGE, SYM_WARN);
    lv_obj_align(offTitle_, LV_ALIGN_TOP_MID, 0, 52);
    offText_ = label(offline_, &e_f16, TEXT, "");
    lv_obj_set_width(offText_, 300);
    lv_obj_set_style_text_align(offText_, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(offText_, LV_ALIGN_TOP_MID, 0, 88);
    offButton_ = textButton(offline_, 60, 168, 200, 44, BUTTON, TEXT, &e_f14, tr(T::openSettings), std::move(onSettings));

    update();
}

PrinterView::~PrinterView()
{
    toast_.close();
    lv_obj_delete(root_);
    lv_image_cache_drop(&thumbDsc_);
    lv_image_cache_drop(&zoomDsc_);
    free(thumb_);
    free(zoom_);
}

void PrinterView::ask(Command cmd, const char* title, const char* text, const char* yes, uint32_t color,
                      const char* file, int tool, T started)
{
    dialogCmd_       = cmd;
    std::string copy = file;
    dialog_.open(root_, title, text, yes, color, [this, cmd, copy, tool, started]() {
        moonrakerSend(cmd, copy.c_str(), tool);
        toast_.show(root_, tr(started));
    });
}

/* ---------------------------------- Pages ---------------------------------- */

// Spreads the tiles of a row over the full width, empty fields leave no gap
struct Row {
    int count, width, gap;
    Row(int n, int space) : count(n), width(n ? (304 - space * (n - 1)) / n : 0), gap(space) {}
    int x(int i) const { return 8 + i * (width + gap); }
};

static int filled(const uint8_t* slot, int count)
{
    return count - std::count(slot, slot + count, 0);
}

void PrinterView::buildPages()
{
    // The page that is open stays open. If there are fewer of its kind, the last one of them is shown. If there are no
    // more filaments, the readings are.
    const bool reopen = pager_ != nullptr;
    const int before  = pager_ ? pager_->current() : 0;
    PageType kind    = pager_ ? pages_[before].type : PageType::Job;
    int number       = pager_ ? std::count_if(pages_.begin(), pages_.begin() + before, [&](const PageSpec& p) { return p.type == kind; }) : 0;

    lv_obj_clean(content_);
    nozzles_ = st_.nozzles;
    spools_  = st_.spools;
    layout_  = st_.layout;
    canFeed_ = st_.canFeed;
    pages_.assign(st_.page, st_.page + st_.pages);
    if (pages_.empty()) pages_.emplace_back();  // nothing is known yet
    widgets_.assign(pages_.size(), {});
    pager_ = std::make_unique<Pager>(content_, pages_.size(), TEXT, DOT, 217);
    for (size_t i = 0; i < pages_.size(); i++) {
        lv_obj_t* p = pager_->page(i);
        switch (pages_[i].type) {
            case PageType::Job: buildJob(p, i); break;
            case PageType::Heads:
            case PageType::Readings: buildValues(p, i); break;
            case PageType::Spools: buildFilaments(p, i); break;
            case PageType::Keys: buildKeys(p, i); break;
        }
    }
    shownThumb_ = ~0u;  // the picture belongs into the new page

    auto exists = [&](PageType t) { return std::any_of(pages_.begin(), pages_.end(), [&](const PageSpec& p) { return p.type == t; }); };
    if (kind == PageType::Spools && !exists(kind)) {
        kind   = PageType::Heads;
        number = MAX_PAGES;
    }
    int open = 0;
    for (size_t i = 0; reopen && i < pages_.size(); i++) {
        if (pages_[i].type != kind || number < 0) continue;
        open = i;
        number--;
    }
    if (open) pager_->show(open);
}

void PrinterView::openZoom()
{
    if (!st_.thumbValid) return;
    lv_obj_t* z = button(root_, 0, 0, W, H, BG, 0, nullptr);
    lv_obj_set_style_opa(z, LV_OPA_COVER, LV_STATE_PRESSED);
    lv_obj_t* image = lv_image_create(z);
    lv_image_set_src(image, &zoomDsc_);
    onEvent(z, LV_EVENT_CLICKED, [z]() { lv_obj_delete_async(z); });
}

static const char* valueName(const Value& v)
{
    if (v.name[0]) return v.name;
    switch (v.role) {
        case Role::Bed: return tr(T::bed);
        case Role::Chamber: return tr(T::chamber);
        case Role::PartFan: return tr(T::partFan);
        case Role::ChamberFan: return tr(T::chamberFan);
        case Role::None: break;
    }
    return "";
}

static void showValue(lv_obj_t* l, const Value& v)
{
    char text[24];
    switch (v.unit) {
        case Unit::Degree: return number(l, v.value, "°");
        case Unit::Fraction: return number(l, v.value, "%", 100);
        case Unit::Percent: return number(l, v.value, "%");
        case Unit::Switch: return setText(l, std::isnan(v.value) ? "--" : tr(v.value != 0 ? T::on : T::off));
        case Unit::Number: break;
    }
    // Small values such as a flow or a pressure need a decimal place
    if (std::fabs(v.value) < 10 && std::fabs(v.value - std::round(v.value)) >= 0.05f) {
        snprintf(text, sizeof(text), "%.1f", v.value);
        return setText(l, text);
    }
    number(l, v.value, "");
}

static const char* jobItemName(JobItem item)
{
    switch (item) {
        case JobItem::Speed: return tr(T::speed);
        case JobItem::Layer: return tr(T::layer);
        case JobItem::Elapsed: return tr(T::elapsed);
        case JobItem::Remaining: return tr(T::remaining);
        case JobItem::EndsAt: return tr(T::endsAt);
        case JobItem::None: break;
    }
    return "";
}

void PrinterView::buildJob(lv_obj_t* p, int index)
{
    JobPage& page = widgets_[index].job;
    page.name = labelAt(p, 8, 8, &e_f16, TEXT, "");
    lv_obj_set_width(page.name, 304);
    lv_label_set_long_mode(page.name, LV_LABEL_LONG_MODE_SCROLL_CIRCULAR);

    lv_obj_t* card = button(p, 8, 33, THUMB_SIZE + 2, THUMB_SIZE + 2, CARD, 10, [this]() { openZoom(); });
    page.thumbIcon     = icon(card, &e_icon_cube, FAINT);
    lv_obj_center(page.thumbIcon);
    page.thumbImage = lv_image_create(card);
    lv_obj_center(page.thumbImage);
    lv_obj_add_flag(page.thumbImage, LV_OBJ_FLAG_HIDDEN);

    page.state   = line(p, 130, 42, 182, &e_f20, TEXT, "");
    page.percent = labelAt(p, 130, 66, &e_n44, TEXT, "");
    page.bar = lv_bar_create(p);
    lv_obj_remove_style_all(page.bar);
    lv_obj_set_pos(page.bar, 130, 124);
    lv_obj_set_size(page.bar, 182, 8);
    lv_obj_set_style_radius(page.bar, 4, 0);
    lv_obj_set_style_radius(page.bar, 4, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(page.bar, lv_color_hex(BUTTON2), 0);
    lv_obj_set_style_bg_opa(page.bar, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_opa(page.bar, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_bar_set_range(page.bar, 0, 1000);

    for (int i = 0; i < JOB_SLOTS; i++) {
        const uint8_t slot = pages_[index].slot[i];
        if (!slot) continue;
        if (i == 0) {  // next to the percentage
            page.value[i]   = line(p, 252, 77, 60, &e_f16, TEXT, "", LV_TEXT_ALIGN_RIGHT);
            page.caption[i] = line(p, 252, 98, 60, &e_f12, DIM, "", LV_TEXT_ALIGN_RIGHT);
        } else {
            lv_obj_t* b     = box(p, 8 + (i - 1) * 77, 154, 73, 54, CARD, 10);
            page.caption[i] = line(b, 2, 7, 69, &e_f12, DIM, "", LV_TEXT_ALIGN_CENTER);
            page.value[i]   = line(b, 1, 27, 71, &e_f14, TEXT, "--", LV_TEXT_ALIGN_CENTER);
        }
        const bool unit = i == 0 && slot == static_cast<int>(JobItem::Speed);
        setNarrow(page.caption[i], unit                    ? "mm/s"
                                   : slot >= FIRST_READING ? valueName(st_.value[slot - FIRST_READING])
                                                           : jobItemName(static_cast<JobItem>(slot)));
    }
}

void PrinterView::buildValues(lv_obj_t* p, int index)
{
    ValuePage& page     = widgets_[index].values;
    const bool heads    = pages_[index].type == PageType::Heads;
    const uint8_t* slot = pages_[index].slot;
    const Row row(heads ? filled(slot, HEAD_SLOTS) : 0, 4);
    line(p, 8, 6, 304, &e_f12, DIM, tr(heads ? T::valuesTitle : T::readingsTitle));
    if (!filled(slot, sizeof(PageSpec::slot))) {
        line(p, 8, 100, 304, &e_f16, DIM, tr(T::noValues), LV_TEXT_ALIGN_CENTER);
        return;
    }
    char text[40];
    for (int i = 0, at = 0; heads && i < HEAD_SLOTS; i++) {
        if (!slot[i]) continue;
        const int n = slot[i] - 1, w = row.width - 4;
        lv_obj_t* b = box(p, row.x(at++), 28, row.width, 89, CARD, 10);
        lv_obj_set_style_border_width(b, 2, 0);
        lv_obj_set_style_border_color(b, lv_color_hex(CARD), 0);
        if (st_.nozzleName[n][0]) {
            snprintf(text, sizeof(text), "%s", st_.nozzleName[n]);
        } else {
            snprintf(text, sizeof(text), tr(T::nozzle), st_.nozzleNumber[n]);
        }
        line(b, 0, 4, w, &e_f12, DIM, text, LV_TEXT_ALIGN_CENTER);
        page.nozzle[i] = {b, line(b, 0, 24, w, &e_n30, TEXT, "--", LV_TEXT_ALIGN_CENTER)};
        page.target[i] = line(b, 0, 65, w, &e_f12, DIM, "", LV_TEXT_ALIGN_CENTER);
    }
    // Below heads one row, otherwise two
    int y = row.count ? 125 : 28;
    for (int first = heads ? HEAD_SLOTS : 0; first < PAGE_SLOTS[static_cast<int>(pages_[index].type)]; first += READING_SLOTS) {
        const Row tiles(filled(slot + first, READING_SLOTS), 3);
        for (int i = 0, at = 0; i < READING_SLOTS; i++) {
            if (!slot[first + i]) continue;
            const int k = heads ? i : first + i, w = tiles.width;
            Tile& t     = page.reading[k];
            t.box       = box(p, tiles.x(at++), y, w, row.count ? 80 : 86, CARD, 10);
            t.value     = line(t.box, 0, 17, w, &e_f16, TEXT, "--", LV_TEXT_ALIGN_CENTER);
            lv_obj_t* caption = line(t.box, 1, 46, w - 2, &e_f12, DIM, "", LV_TEXT_ALIGN_CENTER);
            page.goal[k]      = line(t.box, 1, 61, w - 2, &e_f12, DIM, "", LV_TEXT_ALIGN_CENTER);
            setNarrow(caption, valueName(st_.value[slot[first + i] - 1]));
        }
        if (tiles.count) y += 90;
    }
}

void PrinterView::buildFilaments(lv_obj_t* p, int index)
{
    SpoolPage& page     = widgets_[index].spools;
    const uint8_t* slot = pages_[index].slot;
    const Row row(filled(slot, SPOOL_SLOTS), 4);
    page.selected = -1;
    bool feeds    = false;
    for (int i = 0; i < SPOOL_SLOTS; i++) {
        if (!slot[i]) continue;
        const bool fed = st_.filament[slot[i] - 1].feeder >= 0;
        if (page.selected < 0 || (fed && !feeds)) page.selected = slot[i] - 1;
        feeds |= fed;
    }
    line(p, 8, 6, 304, &e_f12, DIM, tr(T::filaments));
    if (!row.count) line(p, 8, 100, 304, &e_f16, DIM, tr(T::noValues), LV_TEXT_ALIGN_CENTER);
    char text[40];
    for (int i = 0, at = 0; i < SPOOL_SLOTS; i++) {
        if (!slot[i]) continue;
        const int n = slot[i] - 1;
        // Without the buttons there is more room for the spools
        const int more = feeds ? 0 : 1;
        lv_obj_t* b = button(p, row.x(at++), 28, row.width, feeds ? 122 : 176, CARD, 10, [this, index, n]() {
            widgets_[index].spools.selected = n;
            widgets_[index].spools.byUser   = true;
            updateFilaments(pages_[index], widgets_[index].spools);
        });
        auto& s     = page.spool[i];
        const int w = row.width - 4;
        s.box       = b;
        lv_obj_set_style_border_width(b, 2, 0);
        // If every head has a spool of its own, the nozzle is the more familiar information
        if (st_.filament[n].name[0]) {
            snprintf(text, sizeof(text), "%s", st_.filament[n].name);
        } else {
            const int feeder = st_.filament[n].feeder;
            snprintf(text, sizeof(text), tr(spools_ == nozzles_ ? T::nozzle : T::spool), (feeder < 0 ? n : feeder) + 1);
        }
        if (!feeds) lv_obj_remove_flag(b, LV_OBJ_FLAG_CLICKABLE);
        line(b, 0, 4, w, &e_f12, DIM, text, LV_TEXT_ALIGN_CENTER);
        // The light edge makes black filament visible, too
        s.swatch = box(b, 5, 22, w - 10, 26 + 24 * more, 0xFFFFFF, 7);
        lv_obj_set_style_border_width(s.swatch, 1, 0);
        lv_obj_set_style_border_color(s.swatch, lv_color_hex(DIM), 0);
        s.swatchText = line(s.swatch, 0, 4 + 12 * more, w - 12, &e_f12, DIM, tr(T::empty), LV_TEXT_ALIGN_CENTER);
        s.type       = line(b, 1, 53 + 26 * more, w - 2, &e_f16, TEXT, "", LV_TEXT_ALIGN_CENTER);
        s.sub        = line(b, 1, 76 + 28 * more, w - 2, &e_f12, DIM, "", LV_TEXT_ALIGN_CENTER);
        s.vendor     = line(b, 0, 96 + 29 * more, w, &e_f12, DIM, "", LV_TEXT_ALIGN_CENTER);
        s.weight     = more ? line(b, 0, 147, w, &e_f12, DIM, "", LV_TEXT_ALIGN_CENTER) : nullptr;
    }
    if (!feeds) return;
    auto feed = [this, index](bool load) {
        const Filament& f = st_.filament[widgets_[index].spools.selected];
        char title[64], hint[180];
        snprintf(title, sizeof(title), tr(load ? T::askLoad : T::askUnload), f.feeder + 1);
        snprintf(hint, sizeof(hint), "%s %s %s\n%s", f.vendor, f.type, f.subType, tr(T::feedHint));
        ask(load ? Command::LoadFilament : Command::UnloadFilament, title, hint, tr(load ? T::yesLoad : T::yesUnload),
            0x1565C0, "", f.feeder, load ? T::msgLoading : T::msgUnloading);
    };
    page.load   = textButton(p, 8, 158, 99, 46, BUTTON, TEXT, &e_f14, tr(T::load), [feed]() { feed(true); });
    page.unload = textButton(p, 111, 158, 99, 46, BUTTON, TEXT, &e_f14, tr(T::unload), [feed]() { feed(false); });
    page.rfid   = textButton(p, 214, 158, 98, 46, BUTTON, TEXT, &e_f14, "RFID", [this]() {
        moonrakerSend(Command::ReadRfid);
        toast_.show(root_, tr(T::msgRfid));
    });
    lv_obj_align(lv_obj_get_child(page.rfid, 0), LV_ALIGN_CENTER, -11, 0);
    lv_obj_align(icon(page.rfid, &e_icon_refresh, TEXT), LV_ALIGN_CENTER, 19, 0);
}

void PrinterView::press(uint8_t slot)
{
    if (slot >= FIRST_MACRO) {
        const int n = slot - FIRST_MACRO;
        ask(Command::RunMacro, tr(T::askMacro), st_.macro[n].name, tr(T::yesMacro), 0x1565C0, "", n, T::msgMacro);
        return;
    }
    switch (static_cast<Key>(slot)) {
        case Key::Light: moonrakerSend(st_.light ? Command::LightOff : Command::LightOn); break;
        case Key::Start:
            if (st_.job == Job::Paused) {
                moonrakerSend(Command::Resume);
                toast_.show(root_, tr(T::msgResuming));
            } else {
                const std::string text = prettyName(st_.lastFile) + "\n" + tr(T::bedClear);
                ask(Command::StartFile, tr(T::askStart), text.c_str(), tr(T::yesStart), 0x2E7D32, st_.lastFile, 0,
                    T::msgStarting);
            }
            break;
        case Key::Pause:
            moonrakerSend(Command::Pause);
            toast_.show(root_, tr(T::msgPausing));
            break;
        case Key::Stop:
            ask(Command::Cancel, tr(T::askStop), prettyName(st_.filename).c_str(), tr(T::yesStop), 0xC62828, "", 0,
                T::msgStopping);
            break;
        case Key::None: break;
    }
}

void PrinterView::buildKeys(lv_obj_t* p, int index)
{
    static const struct {
        const lv_image_dsc_t* image;
        uint32_t color;
        T text;
    } KEYS[] = {{}, {&e_icon_light, YELLOW, T::lightOn}, {&e_icon_play, PLAY, T::start}, {&e_icon_pause, ORANGE, T::pause},
                {&e_icon_stop, RED, T::stop}};
    KeyPage& page = widgets_[index].keys;
    line(p, 8, 6, 304, &e_f12, DIM, tr(T::control));
    if (!filled(pages_[index].slot, KEY_SLOTS)) line(p, 8, 100, 304, &e_f16, DIM, tr(T::noValues), LV_TEXT_ALIGN_CENTER);
    for (int i = 0; i < KEY_SLOTS; i++) {
        const uint8_t slot = pages_[index].slot[i];
        if (!slot) continue;
        const bool macro = slot >= FIRST_MACRO;
        const int chosen = pages_[index].icon[i];
        const auto image = chosen ? &e_choice_large[chosen - 1] : KEYS[macro ? 0 : slot].image;
        lv_obj_t* b      = button(p, 8 + (i % 2) * 156, 28 + (i / 2) * 91, 148, 85, BUTTON2, 13, [this, slot]() { press(slot); });
        page.button[i]   = b;
        page.icon[i]     = image ? icon(b, image, macro ? ACCENT : KEYS[slot].color) : label(b, &e_f16, ACCENT, SYM_BOLT);
        lv_obj_align(page.icon[i], LV_ALIGN_TOP_MID, 0, image ? 9 : 20);
        page.text[i] = line(b, 4, 54, 140, &e_f16, TEXT, macro ? st_.macro[slot - FIRST_MACRO].name : tr(KEYS[slot].text),
                            LV_TEXT_ALIGN_CENTER);
    }
}

/* -------------------------------- Updating --------------------------------- */

void PrinterView::updateJob(const PageSpec& spec, JobPage& page)
{
    if (st_.thumbGeneration != shownThumb_) {
        setVisible(page.thumbImage, st_.thumbValid);
        setVisible(page.thumbIcon, !st_.thumbValid);
        if (st_.thumbValid) {
            lv_image_set_src(page.thumbImage, &thumbDsc_);
            lv_obj_invalidate(page.thumbImage);
        }
    }
    const char* file = st_.filename[0] ? st_.filename : st_.lastFile;
    std::string name = file[0] ? prettyName(file) : tr(T::noJob);
    setText(page.name, name.c_str());

    T text         = T::ready;
    uint32_t color = DIM;
    switch (st_.job) {
        case Job::Printing:
            // Before the first layer the printer heats and calibrates
            text  = st_.printDuration > 0 ? T::printing : T::preparing;
            color = BLUE;
            break;
        case Job::Paused: text = T::paused; color = ORANGE; break;
        case Job::Complete: text = T::complete; color = GREEN; break;
        case Job::Cancelled: text = T::cancelled; break;
        case Job::Error: text = T::error; color = RED; break;
        case Job::Standby: break;
    }
    if (st_.busy) {
        text  = T::busy;
        color = YELLOW;
    }
    setText(page.state, tr(text));
    setTextColor(page.state, color);

    const bool job       = st_.filename[0] != 0;
    const float progress = st_.job == Job::Complete ? 1 : st_.progress;
    char value[48];
    snprintf(value, sizeof(value), "%d%%", st_.job == Job::Complete ? 100 : LV_MIN(99, static_cast<int>(lroundf(progress * 100))));
    setText(page.percent, job ? value : "");
    setVisible(page.bar, job);
    for (int i = 0; i < JOB_SLOTS; i++) {
        if (page.value[i]) updateJobField(spec.slot[i], i == 0, page.value[i], page.caption[i]);
    }
    lv_bar_set_value(page.bar, lroundf(progress * 1000), LV_ANIM_OFF);
    if (!lv_color_eq(lv_obj_get_style_bg_color(page.bar, LV_PART_INDICATOR), lv_color_hex(color))) {
        lv_obj_set_style_bg_color(page.bar, lv_color_hex(color), LV_PART_INDICATOR);
    }
}

void PrinterView::updateJobField(uint8_t slot, bool first, lv_obj_t* label, lv_obj_t* caption)
{
    char value[24] = "--";
    if (slot >= FIRST_READING) {
        const Value& v = st_.value[slot - FIRST_READING];
        showValue(label, v);
        setTextColor(label, v.target > 0 ? ORANGE : TEXT);
        if (first) setFitting(label, std::string(lv_label_get_text(label)).c_str());
        return;
    }
    switch (static_cast<JobItem>(slot)) {
        case JobItem::Speed: {
            // Only while the head is at work, otherwise it is always 0
            const bool moving = jobActive(st_) && !std::isnan(st_.speed);
            if (moving) snprintf(value, sizeof(value), first ? "%ld" : "%ld mm/s", lroundf(st_.speed));
            if (first) {
                setVisible(label, moving);
                setVisible(caption, moving);
            }
            break;
        }
        case JobItem::Layer: {
            const int layer = st_.job == Job::Complete ? st_.layers : st_.layer;
            if (st_.layers > 0 && layer >= 0) {
                snprintf(value, sizeof(value), "%d/%d", layer, st_.layers);
            } else if (st_.layers > 0) {
                snprintf(value, sizeof(value), "--/%d", st_.layers);
            }
            break;
        }
        case JobItem::Elapsed: duration(value, sizeof(value), st_.filename[0] ? lroundf(st_.totalDuration) : -1); break;
        case JobItem::Remaining: duration(value, sizeof(value), st_.remaining); break;
        case JobItem::EndsAt: {
            const time_t now = time(nullptr);
            if (st_.job == Job::Printing && st_.remaining >= 0 && now > 1700000000) {
                snprintf(value, sizeof(value), "%s", clockText(now + st_.remaining).c_str());
            }
            break;
        }
        case JobItem::None: break;
    }
    if (first) {
        setFitting(label, value);
    } else {
        setText(label, value);
    }
}

void PrinterView::updateValues(const PageSpec& spec, ValuePage& page)
{
    char text[40];
    const int heads = spec.type == PageType::Heads ? HEAD_SLOTS : 0;
    for (int i = 0; i < heads; i++) {
        if (!page.nozzle[i].box) continue;
        const int n        = spec.slot[i] - 1;
        const bool heating = st_.nozzleTarget[n] > 0;
        number(page.nozzle[i].value, st_.nozzle[n], "°");
        setTextColor(page.nozzle[i].value, heating ? ORANGE : TEXT);
        if (heating) {
            snprintf(text, sizeof(text), tr(T::target), lroundf(st_.nozzleTarget[n]));
        } else {
            snprintf(text, sizeof(text), "%s", tr(T::off));
        }
        setText(page.target[i], text);
        lv_obj_set_style_border_color(page.nozzle[i].box, lv_color_hex(n == st_.activeNozzle ? BLUE : CARD), 0);
    }
    for (int i = heads; i < PAGE_SLOTS[static_cast<int>(spec.type)]; i++) {
        const int k = i - heads;
        if (!page.reading[k].box) continue;
        const Value& v     = st_.value[spec.slot[i] - 1];
        const bool heating = v.target > 0;
        showValue(page.reading[k].value, v);
        setTextColor(page.reading[k].value, heating ? ORANGE : TEXT);
        if (heating) {
            snprintf(text, sizeof(text), "%ld°", lroundf(v.target));
        } else {
            snprintf(text, sizeof(text), "%s", std::isnan(v.target) ? "" : tr(T::off));
        }
        setText(page.goal[k], text);
    }
}

void PrinterView::updateFilaments(const PageSpec& spec, SpoolPage& page)
{
    const bool here = st_.activeSpool >= 0 && std::count(spec.slot, spec.slot + SPOOL_SLOTS, st_.activeSpool + 1);
    if (!page.load || (!page.byUser && here)) page.selected = st_.activeSpool;
    for (int i = 0; i < SPOOL_SLOTS; i++) {
        if (!spec.slot[i]) continue;
        const int n       = spec.slot[i] - 1;
        const Filament& f = st_.filament[n];
        auto& s           = page.spool[i];
        lv_obj_set_style_border_color(s.box, lv_color_hex(n == page.selected ? BLUE : CARD), 0);
        setBgColor(s.swatch, f.exists && f.hasColor ? f.color : CARD);
        const bool two = f.exists && f.hasColor && f.color2 != f.color;
        if (two) lv_obj_set_style_bg_grad_color(s.swatch, lv_color_hex(f.color2), 0);
        lv_obj_set_style_bg_grad_dir(s.swatch, two ? LV_GRAD_DIR_HOR : LV_GRAD_DIR_NONE, 0);
        setVisible(s.swatchText, !f.exists || !f.hasColor);
        setText(s.swatchText, f.exists ? "?" : tr(T::empty));
        setText(s.type, f.exists ? (f.type[0] ? f.type : "?") : "--");
        const char* sub = f.exists ? f.subType : "";
        uint32_t color  = DIM;
        if (f.feed == Feed::Loading || f.feed == Feed::Unloading) {
            sub   = tr(f.feed == Feed::Loading ? T::loading : T::unloading);
            color = BLUE;
        } else if (f.feed == Feed::Failed) {
            sub   = tr(T::error);
            color = RED;
        }
        setText(s.sub, sub);
        setTextColor(s.sub, color);
        setNarrow(s.vendor, !f.exists ? "" : f.vendor[0] ? f.vendor : page.load ? tr(T::unknown) : "");
        if (s.weight) {
            char grams[24] = "";
            if (f.exists && f.weight >= 0) snprintf(grams, sizeof(grams), "%ld g", lroundf(f.weight));
            setText(s.weight, grams);
        }
    }
    if (!page.load) return;
    const Filament& f = st_.filament[page.selected];
    const bool ready  = st_.link == Link::Online && !jobActive(st_) && !feedBusy(st_);
    setEnabled(page.rfid, ready);
    setEnabled(page.load, ready && f.hasHead && f.canLoad && f.feed != Feed::Loaded);
    setEnabled(page.unload, ready && f.hasHead && f.exists);
}

void PrinterView::updateKeys(const PageSpec& spec, KeyPage& page)
{
    const bool online = st_.link == Link::Online, idle = !jobActive(st_);
    for (int i = 0; i < KEY_SLOTS; i++) {
        lv_obj_t* b = page.button[i];
        if (!b) continue;
        if (spec.slot[i] >= FIRST_MACRO) {
            // During a print a macro could move the head into the part
            setEnabled(b, online && st_.job != Job::Printing);
            continue;
        }
        switch (static_cast<Key>(spec.slot[i])) {
            case Key::Light:
                setEnabled(b, online && st_.lightKnown);
                lv_obj_set_style_image_recolor(page.icon[i], lv_color_hex(st_.light ? YELLOW : DIM), 0);
                setText(page.text[i], tr(st_.light ? T::lightOn : T::lightOff));
                break;
            case Key::Start:
                setEnabled(b, online && (st_.job == Job::Paused || (idle && st_.lastFile[0] && !feedBusy(st_))));
                break;
            case Key::Pause: setEnabled(b, online && st_.job == Job::Printing); break;
            case Key::Stop: setEnabled(b, online && !idle); break;
            case Key::None: break;
        }
    }
}

// Closes the question if it no longer matches the state
void PrinterView::checkDialog()
{
    const bool online = st_.link == Link::Online, idle = !jobActive(st_), cancel = dialogCmd_ == Command::Cancel;
    const bool fits = dialogCmd_ == Command::RunMacro ? st_.job != Job::Printing : idle != cancel && (cancel || !feedBusy(st_));
    if (dialog_.isOpen() && (!online || !fits)) dialog_.close();
}

void PrinterView::updateOffline()
{
    const bool online = st_.link == Link::Online;
    setVisible(offline_, !online);
    setVisible(content_, online);
    if (online) return;
    const Config c     = configGet();
    const std::string address = c.printerHost + ":" + std::to_string(c.printerPort);
    const char* symbol = SYM_WARN;
    std::string text;
    switch (st_.link) {
        case Link::NotConfigured: text = tr(T::noPrinterSet); break;
        case Link::WifiConnecting:
            symbol = SYM_WIFI;
            text   = std::string(tr(T::connectWifi)) + "\n" + st_.linkInfo;
            break;
        case Link::PrinterConnecting:
            symbol = SYM_WAIT;
            text   = std::string(tr(T::connectPrinter)) + "\n" + address;
            break;
        case Link::PrinterOffline: text = std::string(tr(T::printerOffline)) + "\n" + address + "\n" + st_.linkInfo; break;
        case Link::PrinterBusy:
            symbol = SYM_WAIT;
            text   = std::string(tr(T::printerBusy)) + "\n" + tr(T::waiting);
            break;
        case Link::KlipperNotReady: text = std::string(tr(T::klipperNotReady)) + "\n" + tr(T::checkPrinter); break;
        case Link::Online: break;
    }
    setText(offTitle_, symbol);
    setText(offText_, text.c_str());
    setVisible(offButton_, st_.link == Link::NotConfigured || st_.link == Link::PrinterOffline ||
                               st_.link == Link::WifiConnecting);
}

void PrinterView::update()
{
    pager_->update();
    toast_.update();
    if (lastRefresh_ && lv_tick_elaps(lastRefresh_) < 250) return;
    lastRefresh_ = lv_tick_get() | 1;
    moonrakerGet(st_, thumb_, zoom_);
    // Without a connection the information is missing, then the pages stay as they are
    if (st_.link == Link::Online && (st_.nozzles != nozzles_ || st_.spools != spools_ || st_.layout != layout_ || st_.canFeed != canFeed_)) {
        dialog_.close();
        buildPages();
    }
    if (st_.thumbGeneration != shownThumb_ && st_.thumbValid) {
        lv_image_cache_drop(&thumbDsc_);
        lv_image_cache_drop(&zoomDsc_);
    }
    for (size_t i = 0; i < pages_.size(); i++) {
        switch (pages_[i].type) {
            case PageType::Job: updateJob(pages_[i], widgets_[i].job); break;
            case PageType::Heads:
            case PageType::Readings: updateValues(pages_[i], widgets_[i].values); break;
            case PageType::Spools: updateFilaments(pages_[i], widgets_[i].spools); break;
            case PageType::Keys: updateKeys(pages_[i], widgets_[i].keys); break;
        }
    }
    shownThumb_ = st_.thumbGeneration;
    checkDialog();
    updateOffline();
    if (st_.noticeGeneration != shownNotice_) {
        shownNotice_ = st_.noticeGeneration;
        toast_.show(root_, st_.notice);
    }
}
