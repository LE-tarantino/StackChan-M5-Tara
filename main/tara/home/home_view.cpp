// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#include "home_view.h"
#include "core/config.h"
#include "core/texts.h"
#include "home_client.h"
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <utility>

using namespace kit;

static std::string stateText(const HomeEntity& e)
{
    const std::string &s = e.state, domain = e.domain(), &c = e.deviceClass;
    if (s.empty()) return "...";
    if (s == "unavailable" || s == "unknown") {
        // The state of scenes and buttons is only the time they were last triggered
        if (s == "unavailable" || homeAction(e) != HomeAction::Run) return tr(T::unavailable);
    }
    if (homeAction(e) == HomeAction::Run) return tr(s == "on" ? T::on : T::run);
    if (domain == "binary_sensor") {
        const bool on = s == "on";
        if (c == "door" || c == "window" || c == "opening" || c == "garage_door") return tr(on ? T::openState : T::closedState);
        if (c == "lock") return tr(on ? T::unlocked : T::locked);
        if (c == "motion" || c == "occupancy" || c == "presence" || c == "smoke" || c == "moisture" || c == "gas") {
            return tr(on ? T::detected : T::clear);
        }
        return tr(on ? T::on : T::stateOff);
    }
    if (s == "on" && e.brightness >= 0) return std::to_string(e.brightness) + " %";
    if (s == "on" || s == "playing") return tr(T::on);
    if (s == "off" || s == "idle" || s == "standby") return tr(T::stateOff);
    if (s == "open" || s == "opening") return tr(T::openState);
    if (s == "closed" || s == "closing") return tr(T::closedState);
    if (s == "locked") return tr(T::locked);
    if (s == "unlocked") return tr(T::unlocked);
    // Numbers with at most one decimal place, with a comma except in English
    char* end;
    const double v = strtod(s.c_str(), &end);
    std::string text = s;
    if (*end == 0) {
        char buffer[32];
        snprintf(buffer, sizeof(buffer), s.find('.') == std::string::npos ? "%.0f" : "%.1f", v);
        text = buffer;
        size_t dot = text.find('.');
        if (dot != std::string::npos && currentLanguage() != 1) text[dot] = ',';
    }
    return e.unit.empty() ? text : text + " " + e.unit;
}

// How a tile of a certain size looks. The name takes the first font in which it fits on one line, otherwise several lines
// in the last one. An icon of the user is above the texts or on the left.
struct TileStyle {
    std::array<const lv_font_t*, 3> name;
    int lines;
    const lv_font_t* detail;
    const lv_image_dsc_t* icons;
    int icon;  // pixels
    bool above;
};
static const TileStyle STYLES[] = {
    {{&e_f16, &e_f14, &e_f14}, 2, &e_f12, e_choice_small, 26, false},   // six on a page
    {{&e_f20, &e_f16, &e_f14}, 2, &e_f14, e_choice_small, 26, true},    // a quarter
    {{&e_f24, &e_f20, &e_f16}, 2, &e_f16, e_choice_large, 38, false},   // full width, half the height
    {{&e_f24, &e_f20, &e_f16}, 3, &e_f20, e_choice_huge, 57, true},    // full height
};

static int styleOf(const HomeCell& cell)
{
    return cell.h < 80 ? 0 : cell.h > 100 ? 3 : cell.w > 200 ? 2 : 1;
}

HomeView::HomeView(lv_obj_t* parent, std::function<void()> onSettings)
{
    root_          = box(parent, 0, 0, W, H, BG);
    content_       = box(root_, 0, 0, W, H, BG);
    message_       = box(root_, 0, 0, W, H, BG);
    messageText_   = label(message_, &e_f16, TEXT, "");
    messageButton_ = textButton(message_, 60, 150, 200, 48, BUTTON, TEXT, &e_f14, tr(T::openSettings), std::move(onSettings));
    lv_obj_set_width(messageText_, 290);
    lv_obj_set_style_text_align(messageText_, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(messageText_, LV_ALIGN_TOP_MID, 0, 80);
    update();
}

HomeView::~HomeView()
{
    lv_obj_delete(root_);
}

void HomeView::findRooms()
{
    rooms_.clear();
    for (size_t i = 0; i < entities_.size(); i++) {
        const HomeEntity& e = entities_[i];
        if (rooms_.empty() || rooms_.back().name != e.room) rooms_.push_back({e.room, e.floor, i, 0});
        rooms_.back().count++;
    }
}

void HomeView::buildPages()
{
    const int before = pager_ ? pager_->current() : 0;
    lv_obj_clean(content_);
    tiles_.clear();
    listPage_ = nullptr;
    const std::vector<HomePage> pages = homePages(choice_, entities_);
    pager_ = std::make_unique<Pager>(content_, pages.size(), TEXT, DOT, 217);
    for (size_t i = 0; i < pages.size(); i++) {
        if (pages[i].list) {
            listPage_ = pager_->page(i);
        } else {
            buildTiles(pager_->page(i), pages[i]);
        }
    }
    if (before > 0 && before < static_cast<int>(pages.size())) pager_->show(before);
}

void HomeView::buildTiles(lv_obj_t* parent, const HomePage& page)
{
    const T usual = !page.noRoom ? T::favorites : rooms_.size() > 1 ? T::noRoom : T::appHome;
    header(parent, page.title.empty() ? tr(usual) : page.title.c_str());
    const HomeLayout& layout = HOME_LAYOUTS[page.layout];
    for (int k = 0; k < layout.tiles; k++) {
        if (page.tile[k] < 0) continue;
        const size_t index     = page.tile[k];
        const HomeCell& cell   = layout.cell[k];
        const int size         = styleOf(cell);
        const TileStyle& style = STYLES[size];
        lv_obj_t* b            = button(parent, cell.x, cell.y, cell.w, cell.h, BUTTON2, 12, nullptr);
        onEvent(b, LV_EVENT_SHORT_CLICKED, [this, index]() { tap(entities_[index]); });
        lv_obj_set_flex_flow(b, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(b, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        Tile tile{b, label(b, style.name[0], TEXT, ""), label(b, style.detail, SOFT, ""), index, page.caption[k]};
        tile.width = cell.w - 8;
        tile.size  = size;
        if (page.icon[k]) {
            tile.icon = icon(b, &style.icons[page.icon[k] - 1], ACCENT);
            if (style.above) {
                lv_obj_move_to_index(tile.icon, 0);
            } else {
                // The texts get the rest
                const int left = style.icon + 10;
                tile.width     = cell.w - left - 8;
                lv_obj_set_style_pad_left(b, left, 0);
                lv_obj_set_style_pad_right(b, 4, 0);
                lv_obj_add_flag(tile.icon, LV_OBJ_FLAG_IGNORE_LAYOUT);
                lv_obj_align(tile.icon, LV_ALIGN_LEFT_MID, 8 - left, 0);
            }
        }
        for (lv_obj_t* text : {tile.name, tile.detail}) {
            lv_obj_set_width(text, tile.width);
            lv_label_set_long_mode(text, LV_LABEL_LONG_DOT);
            lv_obj_set_style_text_align(text, LV_TEXT_ALIGN_CENTER, 0);
        }
        lv_obj_set_height(tile.detail, lv_font_get_line_height(style.detail));
        onEvent(b, LV_EVENT_LONG_PRESSED, [this, index, caption = tile.caption]() {
            if (entities_[index].dimmable) openDimmer(index, caption.empty() ? entities_[index].name : caption);
        });
        tiles_.push_back(tile);
    }
}

void HomeView::open(int room)
{
    if (room_ < 0 && list_) overviewScroll_ = lv_obj_get_scroll_y(list_);
    room_ = room;
    confirm_.clear();
    build(room < 0 ? overviewScroll_ : 0);
    refresh();
}

void HomeView::build(int scroll)
{
    rows_.clear();
    list_ = nullptr;
    if (!listPage_ || rooms_.empty()) return;
    lv_obj_clean(listPage_);
    room_ < 0 ? buildRooms() : buildDevices();
    lv_obj_update_layout(list_);
    lv_obj_scroll_to_y(list_, scroll, LV_ANIM_OFF);
}

// The dots of the pages stay free
lv_obj_t* HomeView::listArea(int y)
{
    lv_obj_t* area = scrollArea(listPage_, y);
    if (lv_obj_get_child_count(lv_obj_get_parent(listPage_)) > 1) lv_obj_set_height(area, 210 - y);
    return area;
}

// refresh() fills in name and state
lv_obj_t* HomeView::addRow(int y, bool next)
{
    rows_.push_back(menuRow(list_, y, MENU_ROW, BUTTON2, "", "", next));
    return rows_.back().box;
}

// All rooms one below the other, above each floor its name
void HomeView::buildRooms()
{
    header(listPage_, tr(T::allRooms));
    list_ = listArea(HEADER);
    int y = 0;
    for (size_t i = 0; i < rooms_.size(); i++) {
        if ((i == 0 || rooms_[i].floor != rooms_[i - 1].floor) && !rooms_[i].floor.empty()) {
            y += i ? 8 : 0;
            line(list_, 12, y, 292, &e_f14, TEXT, rooms_[i].floor.c_str());
            y += 23;
        }
        // Only rebuild after the event, otherwise the pressed button deletes itself
        onEvent(addRow(y, true), LV_EVENT_SHORT_CLICKED, [this, i]() { wantedRoom_ = i; });
        y += MENU_STEP;
    }
}

void HomeView::buildDevices()
{
    const Room& room  = rooms_[room_];
    const bool chosen = rooms_.size() > 1;
    const char* title = !room.name.empty() ? room.name.c_str() : tr(chosen ? T::noRoom : T::appHome);
    header(listPage_, title, chosen ? [this]() { wantedRoom_ = -1; } : std::function<void()>());
    list_ = listArea(chosen ? HEADER_BACK : HEADER);
    for (size_t i = 0; i < room.count; i++) {
        const size_t index = room.first + i;
        lv_obj_t* b        = addRow(i * MENU_STEP, false);
        onEvent(b, LV_EVENT_SHORT_CLICKED, [this, index]() { tap(entities_[index]); });
        onEvent(b, LV_EVENT_LONG_PRESSED, [this, index]() {
            if (entities_[index].dimmable) openDimmer(index, entities_[index].name);
        });
    }
}

void HomeView::tap(const HomeEntity& e)
{
    if (homeAction(e) == HomeAction::None) return;
    const bool ask = homeNeedsConfirm(e) && confirm_ != e.entity;
    confirm_       = ask ? e.entity : "";
    confirmSince_  = lv_tick_get();
    if (!ask) homeTap(e.entity);
    refresh();
}

// For example "2 on · 21.4 °C"
std::string HomeView::roomState(const Room& room) const
{
    int toggles = 0, on = 0;
    std::string temperature;
    for (size_t i = room.first; i < room.first + room.count; i++) {
        const HomeEntity& e = entities_[i];
        if (homeAction(e) == HomeAction::Toggle && e.domain() != "automation") {
            toggles++;
            on += homeIsOn(e);
        } else if (temperature.empty() && e.deviceClass == "temperature") {
            temperature = stateText(e);
        }
    }
    std::string text;
    if (toggles) {
        char count[40];
        snprintf(count, sizeof(count), tr(T::roomOn), on);
        text = on ? count : tr(T::roomOff);
    }
    if (!temperature.empty()) text += (text.empty() ? "" : " · ") + temperature;
    if (!text.empty()) return text;
    const HomeEntity& first = entities_[room.first];
    return homeAction(first) == HomeAction::Run ? first.name : stateText(first);
}

static const std::string& nameOf(const HomeEntity& e)
{
    return e.name.empty() ? e.entity : e.name;
}

void HomeView::paint(const HomeEntity& e, const std::string& title, lv_obj_t* box, lv_obj_t* name, lv_obj_t* detail)
{
    const bool sensor = homeAction(e) == HomeAction::None, on = !sensor && homeIsOn(e);
    setText(name, title.c_str());
    setText(detail, e.entity == confirm_ ? tr(T::tapAgain) : stateText(e).c_str());
    setBgColor(box, on ? PRIMARY : sensor ? CARD : BUTTON2);
    setTextColor(name, on ? WHITE : TEXT);
    setTextColor(detail, on ? WHITE : SOFT);
}

void HomeView::refresh()
{
    for (const Tile& tile : tiles_) {
        const HomeEntity& e = entities_[tile.index];
        // A long name takes several smaller lines
        const std::string& name = tile.caption.empty() ? nameOf(e) : tile.caption;
        if (name != lv_label_get_text(tile.name)) {
            const TileStyle& style = STYLES[tile.size];
            auto sizeIn            = [&](const lv_font_t* font, int width) {
                lv_point_t size;
                lv_text_get_size(&size, name.c_str(), font, 0, 0, width, LV_TEXT_FLAG_NONE);
                return size;
            };
            const lv_font_t* font = style.name.back();
            for (const lv_font_t* larger : style.name) {
                if (sizeIn(larger, LV_COORD_MAX).x > tile.width) continue;
                font = larger;
                break;
            }
            lv_obj_set_style_text_font(tile.name, font, 0);
            lv_obj_set_height(tile.name, std::min<int>(sizeIn(font, tile.width).y, lv_font_get_line_height(font) * style.lines));
        }
        paint(e, name, tile.box, tile.name, tile.detail);
        if (tile.icon) {
            const bool on = homeAction(e) != HomeAction::None && homeIsOn(e);
            lv_obj_set_style_image_recolor(tile.icon, lv_color_hex(on ? WHITE : ACCENT), 0);
        }
    }
    for (size_t i = 0; i < rows_.size(); i++) {
        if (room_ < 0) {
            const Room& room = rooms_[i];
            const bool on = std::any_of(entities_.begin() + room.first, entities_.begin() + room.first + room.count, [](const HomeEntity& e) {
                return homeAction(e) == HomeAction::Toggle && e.domain() != "automation" && homeIsOn(e);
            });
            setText(rows_[i].name, room.name.empty() ? tr(T::noRoom) : room.name.c_str());
            setText(rows_[i].detail, roomState(room).c_str());
            setBgColor(rows_[i].box, on ? PRIMARY : BUTTON2);
            setTextColor(rows_[i].name, on ? WHITE : TEXT);
            setTextColor(rows_[i].detail, on ? WHITE : SOFT);
            setTextColor(rows_[i].next, on ? WHITE : ACCENT);
        } else {
            const HomeEntity& e = entities_[rooms_[room_].first + i];
            paint(e, nameOf(e), rows_[i].box, rows_[i].name, rows_[i].detail);
        }
    }
}

void HomeView::openDimmer(size_t index, const std::string& title)
{
    dimEntity_  = entities_[index].entity;
    dimPercent_ = entities_[index].brightness > 0 ? entities_[index].brightness : 1;
    dimPending_ = false;
    dimmer_     = box(root_, 0, 0, W, H, BG);
    lv_obj_add_flag(dimmer_, LV_OBJ_FLAG_CLICKABLE);
    header(dimmer_, title.c_str(), [this]() {
        if (dimPending_) sendDim();
        lv_obj_delete_async(dimmer_);
        dimmer_ = nullptr;
    });
    lv_obj_t* value = button(dimmer_, 85, 66, 150, 58, CARD, 12, nullptr);
    dimValue_       = line(value, 0, 6, 150, &e_n44, TEXT, "", LV_TEXT_ALIGN_CENTER);
    lv_obj_t* s = lv_slider_create(dimmer_);
    lv_obj_remove_style_all(s);
    lv_obj_set_pos(s, 32, 150);
    lv_obj_set_size(s, 256, 22);
    lv_obj_set_ext_click_area(s, 14);
    lv_slider_set_range(s, 1, 100);
    lv_slider_set_value(s, dimPercent_, LV_ANIM_OFF);
    for (auto part : {LV_PART_MAIN, LV_PART_INDICATOR, LV_PART_KNOB}) {
        lv_obj_set_style_radius(s, 14, part);
        lv_obj_set_style_bg_opa(s, LV_OPA_COVER, part);
        lv_obj_set_style_bg_color(s, lv_color_hex(part == LV_PART_MAIN ? BUTTON : part == LV_PART_KNOB ? TEXT : PRIMARY), part);
    }
    lv_obj_set_style_pad_all(s, 4, LV_PART_KNOB);
    auto show = [this]() {
        char text[12];
        snprintf(text, sizeof(text), "%d%%", dimPercent_);
        setText(dimValue_, text);
    };
    show();
    onEvent(value, LV_EVENT_CLICKED, [this, s, show, name = entities_[index].name]() {
        pad_.open(root_, {.caption = name, .value = dimPercent_, .min = 1, .max = 100}, [this, s, show](int v) {
            dimPercent_ = v;
            lv_slider_set_value(s, v, LV_ANIM_OFF);
            show();
            sendDim();
        });
    });
    onEvent(s, LV_EVENT_VALUE_CHANGED, [this, s, show]() {
        dimPercent_ = lv_slider_get_value(s);
        dimPending_ = true;
        show();
    });
}

void HomeView::sendDim()
{
    dimPending_ = false;
    dimSent_    = lv_tick_get();
    homeDim(dimEntity_, dimPercent_);
}

void HomeView::update()
{
    if (wantedRoom_ != NONE) open(std::exchange(wantedRoom_, NONE));
    if (!confirm_.empty() && lv_tick_elaps(confirmSince_) > 3000) {
        confirm_.clear();
        refresh();
    }
    pad_.update();
    if (pager_) pager_->update();
    // Send at most three times per second while dragging
    if (dimmer_ && dimPending_ && lv_tick_elaps(dimSent_) > 300) sendDim();
    if (lastRefresh_ && lv_tick_elaps(lastRefresh_) < 200) return;
    lastRefresh_ = lv_tick_get() | 1;

    std::vector<HomeEntity> fresh;
    const unsigned before = generation_;
    link_                 = homeGet(fresh, generation_);
    if (generation_ != before) {
        std::string choice = configGet().haPages;
        bool same = pager_ && fresh.size() == entities_.size() && choice == choice_;
        for (size_t i = 0; same && i < fresh.size(); i++) {
            same = fresh[i].entity == entities_[i].entity && fresh[i].room == entities_[i].room;
        }
        const std::string openRoom = room_ >= 0 ? rooms_[room_].name : "";
        const bool chosen          = room_ >= 0 && rooms_.size() > 1;
        const int scroll           = list_ ? lv_obj_get_scroll_y(list_) : 0;
        entities_                  = std::move(fresh);
        choice_                    = std::move(choice);
        if (!same) {
            pad_.close();
            if (dimmer_) lv_obj_delete(dimmer_);
            dimmer_     = nullptr;
            wantedRoom_ = NONE;
            findRooms();
            buildPages();
            // Stay in the open room if it still exists. With just one room the overview is unnecessary.
            int next = rooms_.size() == 1 ? 0 : -1;
            for (size_t i = 0; chosen && i < rooms_.size(); i++) {
                if (rooms_[i].name == openRoom) next = i;
            }
            const bool stayed = (next < 0) == (room_ < 0);
            room_             = next;
            build(stayed ? scroll : 0);
        }
        refresh();
    }
    const bool online = link_ == HomeLink::Online;
    setVisible(message_, !online);
    setVisible(content_, online);
    if (!online) {
        const T text = link_ == HomeLink::NotConfigured ? T::noHomeSet
                       : link_ == HomeLink::NoDevices   ? T::noDevices
                       : link_ == HomeLink::Connecting  ? T::connecting
                       : link_ == HomeLink::AuthFailed  ? T::homeAuth
                                                        : T::homeOffline;
        setText(messageText_, tr(text));
        setVisible(messageButton_, link_ != HomeLink::Connecting);
        if (dimmer_) {
            lv_obj_delete(dimmer_);
            dimmer_ = nullptr;
        }
    }
}
