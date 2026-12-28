// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#include "settings_view.h"
#include "licenses.h"
#include "camera/picture.h"
#include "core/clock.h"
#include "core/size_text.h"
#include "core/timezones.h"
#include "device/card.h"
#include "notes/notes.h"
#ifdef ESP_PLATFORM
#include <lwip/sockets.h>
#else
#include <arpa/inet.h>
#endif
#include <algorithm>
#include <cstring>
#include <ctime>
#include <utility>

using namespace kit;

// A value that can be tapped and then entered as a number has a surface of its own
static lv_obj_t* valueButton(lv_obj_t* parent, int right, int y, int minWidth, const lv_font_t* font, const char* text,
                             std::function<void()> action)
{
    lv_point_t size;
    lv_text_get_size(&size, text, font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    const int width = LV_MAX(minWidth, size.x + 14);
    lv_obj_t* b     = textButton(parent, right - width, y, width, 32, BUTTON, TEXT, font, text, std::move(action));
    lv_obj_set_ext_click_area(b, 4);
    return lv_obj_get_child(b, 0);
}

// Only the last four characters of keys are shown
static std::string maskedKey(const std::string& key)
{
    if (key.empty()) return tr(T::keyMissing);
    return "•••• " + (key.size() > 12 ? key.substr(key.size() - 4) : std::string());
}

static constexpr T LEVEL_NAMES[WAKE_LEVELS]      = {T::levelLow, T::levelMedium, T::levelHigh};
static constexpr T IDLE_NAMES[IDLE_LEVELS]       = {T::idleNever, T::idleLittle, T::idleMedium, T::idleMuch};

static constexpr T EFFECT_NAMES[EFFECT_COUNT] = {T::effectNormal, T::effectMono, T::effectSepia, T::effectNegative};

static std::string wakeName(int word)
{
    return word == WAKE_COMPUTER ? "Computer" : word == WAKE_STACKCHAN ? "Hi StackChan" : tr(T::wakeOff);
}

// The app a page belongs to, -1 = none
static int appOf(Page page)
{
    return page == Page::Ai ? APP_AI : page == Page::Printer ? APP_PRINTER : page == Page::Home ? APP_HOME : page == Page::Notes ? APP_NOTES : page == Page::Camera ? APP_CAMERA : -1;
}

SettingsView::SettingsView(lv_obj_t* parent, Page start, bool firstSetup) : page_(start), next_(start), firstSetup_(firstSetup)
{
    root_ = box(parent, 0, 0, W, H, BG);
    update();
}

SettingsView::~SettingsView()
{
    leave();
    toast_.close();
    lv_obj_delete(root_);
}

void SettingsView::open(Page page)
{
    // Without zero positions the head would not follow
    next_    = page == Page::Position && !sys::headCalibrated() ? Page::Servos : page;
    pending_ = true;
}

void SettingsView::leave()
{
    if (page_ == Page::Qr) {
        sys::setupStop();
        setupUrl_.clear();
    }
    if (page_ == Page::Display) sys::setPreviewBrightness(-1);
}

Page SettingsView::parentOf(Page page) const
{
    switch (page) {
        case Page::WifiName:
        case Page::WifiPassword: return Page::Wifi;
        case Page::PrinterAddress: return Page::Printer;
        case Page::AiModel:
        case Page::AiSearch:
        case Page::AiVoice:
        case Page::AiKey:
        case Page::AiLanguage:
        case Page::AiWake:
        case Page::AiMotion: return Page::Ai;
        case Page::Position: return Page::Display;
        case Page::HomeKey: return Page::Home;
        case Page::TimeZone:
        case Page::Clock: return Page::Time;
        case Page::Phrase:
        case Page::PhraseAuto: return Page::Security;
        case Page::License: return Page::Version;
        case Page::Qr: return qrReturn_;
        case Page::Ai:
        case Page::Printer:
        case Page::Home:
        case Page::Notes:
        case Page::Camera: return Page::Apps;
        case Page::Display:
        case Page::Language:
        case Page::Sounds:
        case Page::Time: return Page::Interface;
        case Page::Wifi:
        case Page::Bluetooth:
        case Page::Nfc: return Page::Connections;
        case Page::Proximity: return Page::Sensors;
        case Page::Security:
        case Page::Servos:
        case Page::Storage:
        case Page::Reset:
        case Page::Version: return Page::System;
        default: return Page::Main;
    }
}

/* -------------------------------- Structure -------------------------------- */

void SettingsView::build()
{
    dialog_.close();
    pad_.close();
    phrase_.reset();
    calibrate_.reset();
    lv_obj_clean(root_);  // before the keyboard, whose keys still point to its texts
    keyboard_.reset();
    setBgColor(root_, BG);  // the design may have changed
    list_ = inputLabel_ = keys_ = nullptr;
    shownRows_.clear();
    body_ = root_;
    switch (page_) {
        case Page::Main: buildMain(); break;
        case Page::Apps:
        case Page::Interface:
        case Page::Connections:
        case Page::Sensors:
        case Page::System:
            licenseScroll_ = 0;
            buildMenu();
            break;
        case Page::License: buildLicense(); break;
        case Page::WifiName:
        case Page::WifiPassword: buildKeyboard(); return;  // the keyboard needs all the room
        case Page::PrinterAddress: buildKeypad(); return;
        case Page::Qr: buildQr(); break;
        case Page::Clock: buildClock(); break;
        case Page::Position: buildPosition(); break;
        case Page::Phrase:
        case Page::PhraseAuto:
            phrase_ = std::make_unique<PhraseView>(root_, page_ == Page::Phrase ? PhraseView::Mode::Change : PhraseView::Mode::Auto, [this](bool changed) {
                phraseChanged_ = changed;
                open(Page::Security);
            });
            return;
        case Page::Servos:
            calibrate_ = std::make_unique<CalibrateView>(root_, CalibrateView::Mode::Settings, [this](bool) { open(Page::System); });
            return;
        default: buildList(); break;
    }
}

// The areas, below each what it contains
void SettingsView::buildMain()
{
    kit::header(root_, tr(T::settings));
    const struct {
        T name;
        Page page;
        std::initializer_list<T> content;
    } areas[] = {
        {T::apps, Page::Apps, {T::appAi, T::appHome, T::printMonitor, T::camera, T::notes}},
        {T::interface_, Page::Interface, {T::display, T::language, T::timeOfDay, T::systemSounds}},
        {T::connections, Page::Connections, {T::wifi, T::bluetooth, T::nfc}},
        {T::sensors, Page::Sensors, {T::proximity}},
        {T::power, Page::System, {T::security, T::storage, T::reset, T::version}},
    };
    list_ = scrollArea(root_, HEADER, 5);
    shownRows_.clear();
    int y = 0;
    for (const auto& area : areas) {
        std::string content;
        for (T name : area.content) content += (content.empty() ? "" : ", ") + std::string(tr(name));
        const MenuRow row = menuRow(list_, y, MENU_ROW, CARD, tr(area.name), content.c_str(), true);
        onEvent(row.box, LV_EVENT_CLICKED, [this, page = area.page]() { open(page); });
        y += MENU_STEP;
    }
}

// Then it is not in the main menu either, although it is switched on
static bool cameraLacksCard()
{
    const card::State state = card::info().state;
    return state != card::State::Ready && state != card::State::Unknown;
}

std::vector<SettingsView::Entry> SettingsView::entries() const
{
    const Config c = configGet();
    if (page_ == Page::Apps) {
        std::vector<Entry> apps = {
            {tr(T::appAi), std::string("ChatGPT") + (c.openaiKey.empty() ? std::string(": ") + tr(T::keyMissing) : ""), Page::Ai},
            {tr(T::appHome), c.haToken.empty() ? tr(T::notConfigured) : std::to_string(c.haDevices.size()) + " " + tr(T::devices), Page::Home},
            {tr(T::printMonitor), c.printerHost.empty() ? tr(T::notConfigured) : c.printerHost, Page::Printer},
            {tr(T::camera), tr(cameraLacksCard() ? T::notesCardNeeded : EFFECT_NAMES[c.cameraEffect]), Page::Camera},
            {tr(T::notes), tr(c.noteReceive ? T::on : T::off), Page::Notes},
        };
        for (Entry& e : apps) {
            if (!c.visible(static_cast<App>(appOf(e.page)))) e.detail = tr(T::hidden);
        }
        return apps;
    }
    if (page_ == Page::Interface) {
        return {
            {tr(T::display), std::string(tr(T::fullBrightness)) + " " + std::to_string(c.bright) + "%", Page::Display},
            {tr(T::language), LANGUAGE_NAMES[c.language], Page::Language},
            {tr(T::timeOfDay), tr(c.ntp ? T::internetTime : T::manual), Page::Time},
            {tr(T::systemSounds), std::string(tr(c.systemSounds ? T::on : T::off)) + (c.systemSounds ? ", " + std::to_string(c.systemVolume) + "%" : ""), Page::Sounds},
        };
    }
    if (page_ == Page::Connections) {
        const auto wifi = sys::wifiState();
        return {
            {tr(T::wifi),
             wifi == sys::WifiState::Connected ? sys::wifiSsid() : wifi == sys::WifiState::Connecting ? tr(T::connecting) : tr(T::noWifi),
             Page::Wifi},
            {tr(T::bluetooth), tr(T::coming), Page::Bluetooth},
            {tr(T::nfc), tr(T::coming), Page::Nfc},
        };
    }
    if (page_ == Page::Sensors) {
        return {{tr(T::proximity), tr(T::coming), Page::Proximity}};
    }
    if (page_ == Page::System) {
        return {
            {tr(T::security), tr(sys::phraseAsks() ? T::phraseAsk : T::phraseAuto), Page::Security},
            {tr(T::storage), tr(T::storageDetails), Page::Storage},
            {tr(T::reset), tr(T::resetDetails), Page::Reset},
            {tr(T::servos), tr(sys::headCalibrated() ? T::servosDetails : T::servosMissing), Page::Servos},
            {tr(T::version), sys::version(), Page::Version},
            {tr(T::setupTitle), tr(T::setupAll), Page::Qr},
        };
    }
    return {};
}

std::string SettingsView::signature(const std::vector<Entry>& entries)
{
    std::string s;
    for (const Entry& e : entries) s += e.detail + "\n";
    return s;
}

void SettingsView::buildMenu()
{
    header(title().c_str());
    const std::vector<Entry> all = entries();
    shownRows_                   = signature(all);
    list_                        = scrollArea(root_, HEADER_BACK, 5);
    for (size_t i = 0; i < all.size(); i++) {
        const MenuRow row = menuRow(list_, i * MENU_STEP, MENU_ROW, CARD, all[i].name, all[i].detail.c_str(), true);
        onEvent(row.box, LV_EVENT_CLICKED, [this, page = all[i].page]() { page == Page::Qr ? openQr(page_) : open(page); });
    }
}

void SettingsView::header(const char* title)
{
    kit::header(root_, title, [this]() { open(parentOf(page_)); });
}

std::string SettingsView::title() const
{
    switch (page_) {
        case Page::Apps: return tr(T::apps);
        case Page::Interface: return tr(T::interface_);
        case Page::Connections: return tr(T::connections);
        case Page::Bluetooth: return tr(T::bluetooth);
        case Page::Nfc: return tr(T::nfc);
        case Page::Sensors: return tr(T::sensors);
        case Page::Camera: return tr(T::camera);
        case Page::Proximity: return tr(T::proximity);
        case Page::System: return tr(T::power);
        case Page::Wifi: return tr(T::chooseWifi);
        case Page::Printer: return tr(T::printMonitor);
        case Page::Ai: return tr(T::appAi);
        case Page::AiModel: return tr(T::model);
        case Page::AiSearch: return tr(T::webSearch);
        case Page::AiVoice: return tr(T::voice);
        case Page::AiKey: return tr(T::openaiKey);
        case Page::AiLanguage: return tr(T::spoken);
        case Page::AiWake: return tr(T::wakeWord);
        case Page::AiMotion: return tr(T::idleMotion);
        case Page::Notes: return tr(T::notes);
        case Page::Home: return tr(T::appHome);
        case Page::HomeKey: return std::string(tr(T::appHome)) + ": " + tr(T::key);
        case Page::Display: return tr(T::display);
        case Page::Position: return tr(T::basePosition);
        case Page::Language: return tr(T::language);
        case Page::Time: return tr(T::timeOfDay);
        case Page::TimeZone: return tr(T::timeZone);
        case Page::Clock: return tr(T::setClock);
        case Page::Sounds: return tr(T::systemSounds);
        case Page::Security: return tr(T::security);
        case Page::Servos: return tr(T::servos);
        case Page::Storage: return tr(T::storage);
        case Page::Reset: return tr(T::reset);
        case Page::Version: return tr(T::version);
        case Page::License: return LICENSES[license_].name;
        case Page::Qr: return tr(T::setupTitle);
        default: return "";
    }
}

const char* SettingsView::note() const
{
    if (const int app = appOf(page_); app >= 0 && !configGet().visible(static_cast<App>(app))) return tr(app == APP_CAMERA ? T::cameraNeedsCard : T::hiddenNote);
    switch (page_) {
        case Page::Bluetooth:
        case Page::Nfc:
        case Page::Proximity: return tr(T::comingNote);
        case Page::Camera: return tr(cameraLacksCard() ? T::cameraNeedsCard : T::cameraNote);
        case Page::Printer: return tr(T::printerNote);
        case Page::AiModel: return tr(T::modelNote);
        case Page::AiSearch: return tr(T::searchNote);
        case Page::AiKey:
        case Page::HomeKey: return tr(T::keySealed);
        case Page::Home: return tr(T::homeNote);
        case Page::AiWake: return tr(T::wakeNote);
        case Page::Sounds: return tr(T::soundsNote);
        case Page::Display: return tr(T::idleNote);
        case Page::Storage: return tr(T::storageNote);
        case Page::Notes: return configGet().receivesNotes() && configGet().noteOnCard ? tr(T::notesCardNote) : "";
        case Page::Security: return tr(T::securityNote);
        default: return "";
    }
}

std::string SettingsView::signature(const std::vector<Row>& rows)
{
    std::string s;
    for (const Row& r : rows) {
        s += r.label + "\t" + r.value + (r.selected ? "x" : "") + (r.on ? "1" : "0") + "\n";
    }
    return s;
}

void SettingsView::buildList()
{
    header(title().c_str());
    list_ = scrollArea(root_, HEADER_BACK, 24);
    const std::vector<Row> all = rows();
    shownRows_                 = signature(all) + note();
    int y                      = 0;
    for (const Row& row : all) {
        addRow(row, y, 40);
        y += 45;
    }
    if (page_ == Page::TimeZone) {
        // Show the chosen time zone right away
        for (size_t i = 0; i < all.size(); i++) {
            if (all[i].selected) lv_obj_scroll_to_y(list_, LV_MAX(0, static_cast<int>(i) * 45 - 45), LV_ANIM_OFF);
        }
    }
    if (page_ == Page::Version) {
        // From a license back to the same place
        lv_obj_update_layout(list_);
        lv_obj_scroll_to_y(list_, licenseScroll_, LV_ANIM_OFF);
    }
    if (note()[0]) {
        lv_obj_t* n = labelAt(list_, 14, y + 2, &e_f12, TEXT, note());
        lv_obj_set_width(n, 292);
    }
}

void SettingsView::buildLicense()
{
    const License& license = LICENSES[license_];
    header(license.name);
    list_ = scrollArea(root_, HEADER_BACK, 24);
    lv_obj_set_flex_flow(list_, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_left(list_, 14, 0);
    lv_obj_set_style_pad_right(list_, 14, 0);
    lv_obj_set_style_pad_row(list_, 14, 0);
    auto block = [this](const lv_font_t* font, const char* text) {
        lv_obj_t* l = labelAt(list_, 0, 0, font, TEXT, "");
        lv_label_set_text_static(l, text);  // is in flash
        lv_obj_set_width(l, 292);
    };
    block(&e_f14, license.kind);
    if (license.notice[0]) block(&e_f12, license.notice);
    for (const char* const* text = license.text; *text; text++) block(&e_f12, *text);
}

void SettingsView::addRow(const Row& row, int y, int height)
{
    if (row.kind == Row::Heading) {
        line(list_, 14, y + 18, 292, &e_f14, TEXT, row.label.c_str());
        return;
    }
    if (row.kind == Row::Slider) {
        lv_obj_t* b = box(list_, 8, y, 304, height, CARD, 10);
        if (row.label.find('\n') == std::string::npos) {
            line(b, 12, 11, 104, &e_f14, TEXT, row.label.c_str());
        } else {
            labelAt(b, 12, 5, &e_f12, TEXT, row.label.c_str());
        }
        auto value   = std::make_shared<lv_obj_t*>();
        lv_obj_t* s  = slider(b, 126, 13, 108, row.min, row.number, [value, slide = row.slide](int v, bool done) {
            setText(*value, (std::to_string(v) + "%").c_str());
            slide(v, done);
        });
        lv_obj_set_ext_click_area(s, 13);
        // Created after the slider, so that a tap on the number does not hit the slider
        *value = valueButton(b, 300, 4, 50, &e_f14, "100%", [this, row, s]() {
            std::string name = row.label;
            std::replace(name.begin(), name.end(), '\n', ' ');
            pad_.open(root_, {.caption = name, .value = static_cast<int>(lv_slider_get_value(s)), .min = row.min, .max = 100},
                      [this, slide = row.slide](int v) {
                          slide(v, true);
                          rebuild();
                      });
        });
        setText(*value, row.value.c_str());
        return;
    }
    lv_obj_t* b = button(list_, 8, y, 304, height, row.selected ? SELECTED : CARD, 10, row.action);
    if (!row.action) {
        lv_obj_remove_flag(b, LV_OBJ_FLAG_CLICKABLE);
    }
    if (row.kind == Row::Switch) {
        line(b, 12, 11, 236, &e_f14, TEXT, row.label.c_str());
        lv_obj_t* track = box(b, 254, 9, 42, 22, row.on ? PRIMARY : 0x8B93A7, 11);
        box(track, row.on ? 23 : 3, 3, 16, 16, WHITE, 8);
        return;
    }
    lv_obj_t* k = labelAt(b, 12, 11, &e_f14, TEXT, row.label.c_str());
    lv_obj_update_layout(k);
    // The label gets what it needs, but at most two thirds
    const bool plain = row.value.empty();
    const int width  = LV_MIN(lv_obj_get_width(k), plain ? 280 : row.value == SYM_NEXT ? 250 : 190);
    lv_obj_set_size(k, width, lv_font_get_line_height(&e_f14));
    lv_label_set_long_mode(k, LV_LABEL_LONG_MODE_DOTS);
    if (row.edit) {
        valueButton(b, 300, 4, 56, &e_f14, row.value.c_str(), row.edit);
        return;
    }
    if (!plain) line(b, 12 + width + 8, 11, 304 - width - 32, &e_f14, ACCENT, row.value.c_str(), LV_TEXT_ALIGN_RIGHT);
}

/* ---------------------------------- Lists ---------------------------------- */

void SettingsView::keyRows(std::vector<Row>& out, sys::Key key, const std::string& stored)
{
    out.push_back({.label = tr(T::keyStored), .value = maskedKey(stored)});
    const Page back = page_;
    if (!stored.empty()) {
        const auto state   = sys::keyState(key);
        const char* result = state == sys::KeyState::Testing        ? tr(T::keyTesting)
                             : state == sys::KeyState::Valid        ? tr(T::keyValid)
                             : state == sys::KeyState::Invalid      ? tr(T::keyInvalid)
                             : state == sys::KeyState::NoConnection ? tr(T::keyNoNet)
                                                                    : SYM_NEXT;
        out.push_back({.label = tr(T::keyTest), .value = result, .action = [key]() { sys::keyTest(key); }});
    }
    out.push_back({.label = tr(T::keyEnter), .value = SYM_NEXT, .action = [this, back]() { openQr(back); }});
    if (!stored.empty()) {
        out.push_back({.label = tr(T::keyDelete), .action = [this, key]() {
                           dialog_.open(root_, tr(T::askDelete), tr(T::askDeleteHint), tr(T::yesDelete), 0xC62828, [key]() {
                               configUpdate([key](Config& c) {
                                   (key == sys::Key::OpenAi ? c.openaiKey : c.haToken).clear();
                               });
                           });
                       }});
    }
}

std::vector<SettingsView::Row> SettingsView::rows()
{
    std::vector<Row> r;
    const Config c = configGet();
    auto link      = [&](T label, std::string value, Page target) {
        r.push_back({.label = tr(label), .value = (value.empty() ? "" : value + " ") + SYM_NEXT, .action = [this, target]() { open(target); }});
    };
    auto pick = [&](const char* label, bool on, std::function<void(Config&)> change, Page back) {
        r.push_back({.label = label, .value = on ? SYM_CHECK : "", .selected = on, .action = [this, change, back]() {
                         configUpdate(change);
                         open(back);
                     }});
    };
    // A tap on the row goes one step further, a tap on the time opens the number pad
    auto step = [&](T label, const int* steps, int value, int Config::*field) {
        r.push_back({.label = tr(label), .value = durationText(value), .action = [field, steps]() {
                         configUpdate([field, steps](Config& x) { x.*field = nextStep(steps, x.*field); });
                     },
                     .edit = [this, label, field, value]() {
                         pad_.open(root_, {.caption = tr(label), .value = value, .min = WAIT_MIN, .max = WAIT_MAX, .time = true, .never = WAIT_NEVER},
                                   [field](int v) { configUpdate([field, v](Config& x) { x.*field = v; }); });
                     }});
    };
    auto toggle = [&](T label, bool on, bool Config::*field) {
        r.push_back({.kind = Row::Switch, .label = tr(label), .on = on,
                     .action = [field]() { configUpdate([field](Config& x) { x.*field = !(x.*field); }); }});
    };
    // When released, a sound plays at the new volume
    auto volume = [&](T label, int value, std::function<void(int)> set) {
        r.push_back({.kind = Row::Slider, .label = tr(label), .value = std::to_string(value) + "%", .number = value,
                     .min = VOLUME_MIN, .slide = [set, last = std::make_shared<int>(value)](int v, bool done) {
                         if (!done || v == *last) return;
                         *last = v;
                         set(v);
                         sys::playSample(v);
                     }});
    };
    // What every app has in the same way
    auto idle = [&](App app) {
        auto bit = [&](T label, bool on, int Config::*field) {
            r.push_back({.kind = Row::Switch, .label = tr(label), .on = on,
                         .action = [app, field]() { configUpdate([app, field](Config& x) { x.*field ^= 1 << app; }); }});
        };
        r.push_back({.kind = Row::Heading, .label = tr(T::whenIdle)});
        bit(T::dimIdle, c.dims(app), &Config::noDim);
        bit(T::offIdle, c.turnsOff(app), &Config::noOff);
        if (app == APP_NOTES) {
            toggle(T::notesMove, c.noteMove, &Config::noteMove);
        } else {
            bit(T::notesMove, c.goesToBase(app), &Config::toBase);
        }
    };
    // Everything else only shows while the app does
    if (page_ == Page::Camera) card::info();  // so that it is found before the switch is tapped
    if (const int app = appOf(page_); app >= 0) {
        const bool shown = c.visible(static_cast<App>(app));
        r.push_back({.kind = Row::Switch, .label = tr(T::showApp), .on = shown, .action = [this, app, shown]() {
                         if (app == APP_CAMERA && !shown && card::info().state != card::State::Ready) return toast_.show(lv_layer_top(), tr(T::cameraNeedsCard));
                         configUpdate([app](Config& x) { x.hiddenApps ^= 1 << app; });
                         // What is still unread would otherwise stay lit
                         if (!configGet().visible(APP_NOTES)) notesMarkAllRead();
                     }});
        if (!shown) return r;
    }
    switch (page_) {
        case Page::Sounds:
            toggle(T::systemSounds, c.systemSounds, &Config::systemSounds);
            if (c.systemSounds) volume(T::volume, c.systemVolume, [](int v) { configUpdate([v](Config& x) { x.systemVolume = v; }); });
            break;
        case Page::Wifi: {
            const auto state = sys::wifiState();
            const std::string current = sys::wifiSsid();
            unsigned generation;
            const auto nets = sys::wifiNetworks(generation);
            bool listed     = false;
            auto stateText  = [&]() -> std::string {
                return state == sys::WifiState::Connected    ? tr(T::connected)
                       : state == sys::WifiState::Connecting ? tr(T::connecting)
                                                             : tr(T::wifiFailed);
            };
            for (const auto& n : nets) {
                const bool active = state != sys::WifiState::Off && n.ssid == current;
                listed |= active;
                const char* strength = tr(n.rssi >= -60 ? T::strong : n.rssi >= -73 ? T::medium : T::weak);
                const bool open_net  = n.open;
                const std::string name = n.ssid;
                r.push_back({.label = name,
                             .value = active ? stateText() : open_net ? std::string(tr(T::open)) + ", " + strength : strength,
                             .selected = active && state == sys::WifiState::Connected,
                             .action = [this, name, open_net]() {
                                 if (sys::wifiState() == sys::WifiState::Connected && sys::wifiSsid() == name) return;
                                 if (open_net) {
                                     connectWifi(name, "");
                                 } else if (sys::wifiKnown(name) && !(sys::wifiState() == sys::WifiState::Failed && sys::wifiSsid() == name)) {
                                     sys::wifiConnectKnown(name);
                                     connecting_ = true;
                                 } else {
                                     ssid_ = name;
                                     open(Page::WifiPassword);
                                 }
                             }});
            }
            if (!listed && state != sys::WifiState::Off && !current.empty()) {
                r.insert(r.begin(), {.label = current, .value = stateText(), .selected = state == sys::WifiState::Connected});
            }
            r.push_back({.label = tr(sys::wifiScanning() ? T::searching : T::search), .value = "",
                         .action = []() { sys::wifiScan(); }});
            r.push_back({.label = tr(T::otherNetwork), .value = SYM_NEXT, .action = [this]() { open(Page::WifiName); }});
            break;
        }
        case Page::Printer:
            r.push_back({.label = tr(T::address), .value = (c.printerHost.empty() ? std::string(tr(T::notConfigured)) : c.printerHost + ":" + std::to_string(c.printerPort)) + " " SYM_NEXT,
                         .action = [this]() {
                             const Config now = configGet();
                             input_ = now.printerHost;
                             if (now.printerPort != 7125) input_ += ":" + std::to_string(now.printerPort);
                             // Host names cannot be changed with the number pad
                             if (input_.find_first_not_of("0123456789.:") != std::string::npos) input_.clear();
                             open(Page::PrinterAddress);
                         }});
            toggle(T::reactions, c.reactions, &Config::reactions);
            r.push_back({.label = tr(T::setupTitle), .value = SYM_NEXT, .action = [this]() { openQr(Page::Printer); }});
            idle(APP_PRINTER);
            break;
        case Page::Ai:
            link(T::model, c.openaiModel, Page::AiModel);
            link(T::webSearch, c.openaiSearch.empty() ? tr(T::off) : c.openaiSearch, Page::AiSearch);
            link(T::voice, c.openaiVoice, Page::AiVoice);
            volume(T::voiceVolume, sys::volume(), [](int v) { sys::setVolume(v); });
            r.push_back({.label = tr(T::micSwitch), .value = tr(c.micSwitch == MIC_BY_HEAD ? T::headTop : T::display), .action = []() {
                             configUpdate([](Config& x) { x.micSwitch = (x.micSwitch + 1) % MIC_SWITCHES; });
                         }});
            r.push_back({.label = tr(T::micLevel), .value = tr(LEVEL_NAMES[c.micLevel]), .action = []() {
                             configUpdate([](Config& x) { x.micLevel = (x.micLevel + 1) % MIC_LEVELS; });
                         }});
            r.push_back({.label = tr(T::aiListen), .value = durationText(c.aiListen), .edit = [this, listen = c.aiListen]() {
                             pad_.open(root_, {.caption = tr(T::aiListen), .value = listen, .min = LISTEN_MIN, .max = LISTEN_MAX, .unit = " s"},
                                       [](int v) { configUpdate([v](Config& x) { x.aiListen = v; }); });
                         }});
            link(T::spoken, LANGUAGE_NAMES[c.spokenLanguage()], Page::AiLanguage);
            link(T::wakeWord, wakeName(c.wakeWord), Page::AiWake);
            link(T::openaiKey, maskedKey(c.openaiKey), Page::AiKey);
            idle(APP_AI);
            link(T::idleMotion, tr(IDLE_NAMES[c.idleMotion]), Page::AiMotion);
            break;
        case Page::AiModel:
            for (const AiModel& m : OPENAI_MODELS) {
                pick(m.id, c.openaiModel == m.id, [m](Config& x) { x.openaiModel = m.id; }, Page::Ai);
                r.back().value = std::string(m.note) + (r.back().selected ? " " SYM_CHECK : "");
            }
            break;
        case Page::AiSearch:
            pick(tr(T::off), c.openaiSearch.empty(), [](Config& x) { x.openaiSearch.clear(); }, Page::Ai);
            for (const AiModel& m : SEARCH_MODELS) {
                pick(m.id, c.openaiSearch == m.id, [m](Config& x) { x.openaiSearch = m.id; }, Page::Ai);
                r.back().value = std::string(m.note) + (r.back().selected ? " " SYM_CHECK : "");
            }
            break;
        case Page::AiVoice:
            for (const char* v : OPENAI_VOICES) {
                pick(v, c.openaiVoice == v, [v](Config& x) { x.openaiVoice = v; }, Page::Ai);
            }
            break;
        case Page::AiLanguage:
            for (int i = 0; i < LANGUAGE_COUNT; i++) {
                pick(LANGUAGE_NAMES[i], i == c.spokenLanguage(), [i](Config& x) { x.aiLanguage = i; }, Page::Ai);
            }
            break;
        case Page::AiWake:
            for (int i = 0; i < WAKE_COUNT; i++) {
                pick(wakeName(i).c_str(), i == c.wakeWord, [i](Config& x) { x.wakeWord = i; }, Page::AiWake);
            }
            if (c.wakeWord != WAKE_OFF) {
                r.push_back({.label = tr(T::wakeLevel), .value = tr(LEVEL_NAMES[c.wakeLevel]), .action = []() {
                                 configUpdate([](Config& x) { x.wakeLevel = (x.wakeLevel + 1) % WAKE_LEVELS; });
                             }});
            }
            break;
        case Page::AiMotion:
            for (int i = 0; i < IDLE_LEVELS; i++) {
                pick(tr(IDLE_NAMES[i]), i == c.idleMotion, [i](Config& x) { x.idleMotion = i; }, Page::Ai);
            }
            break;
        case Page::Notes:
            r.push_back({.kind = Row::Switch, .label = tr(T::notesReceive), .on = c.noteReceive, .action = []() {
                             configUpdate([](Config& x) {
                                 x.noteReceive = !x.noteReceive;
                                 if (x.noteKey.empty()) x.noteKey = noteKeyCreate();
                             });
                         }});
            if (!c.receivesNotes()) break;  // the rest means nothing then
            toggle(T::notesTone, c.noteTone, &Config::noteTone);
            if (c.noteTone) volume(T::volume, c.noteVolume, [](int v) { configUpdate([v](Config& x) { x.noteVolume = v; }); });
            toggle(T::notesLeds, c.noteLeds, &Config::noteLeds);
            card::info();  // so that it is found before the switch is tapped
            r.push_back({.kind = Row::Switch, .label = tr(T::notesOnCard), .on = c.noteOnCard, .action = [this, on = !c.noteOnCard]() { useCardForNotes(on); }});
            idle(APP_NOTES);
            break;
        case Page::Camera:
            r.push_back({.label = tr(T::cameraShoot), .value = tr(c.cameraShoot == SHOOT_BY_DISPLAY ? T::tapDisplay : T::tapHead), .action = []() {
                             configUpdate([](Config& x) {
                                 x.cameraShoot = x.cameraShoot == SHOOT_BY_HEAD ? SHOOT_BY_DISPLAY : SHOOT_BY_HEAD;
                                 if (x.cameraShoot == SHOOT_BY_DISPLAY) x.cameraTimer = TIMER_BY_STROKE;  // the display is taken
                             });
                         }});
            r.push_back({.label = tr(T::cameraTimer), .value = tr(c.cameraTimer == TIMER_BY_DISPLAY ? T::tapDisplay : T::strokeHead)});
            if (c.cameraShoot == SHOOT_BY_HEAD) {
                r.back().action = []() {
                    configUpdate([](Config& x) { x.cameraTimer = x.cameraTimer == TIMER_BY_STROKE ? TIMER_BY_DISPLAY : TIMER_BY_STROKE; });
                };
            }
            r.push_back({.label = tr(T::cameraDelay), .value = durationText(c.cameraDelay), .edit = [this, delay = c.cameraDelay]() {
                             pad_.open(root_, {.caption = tr(T::cameraDelay), .value = delay, .min = CAMERA_DELAY_MIN, .max = CAMERA_DELAY_MAX, .unit = " s"},
                                       [](int v) { configUpdate([v](Config& x) { x.cameraDelay = v; }); });
                         }});
            toggle(T::cameraSound, c.cameraSound, &Config::cameraSound);
            r.push_back({.label = tr(T::cameraEffect), .value = tr(EFFECT_NAMES[c.cameraEffect]), .action = []() {
                             configUpdate([](Config& x) { x.cameraEffect = (x.cameraEffect + 1) % EFFECT_COUNT; });
                         }});
            r.push_back({.label = tr(T::fullBrightness), .value = (c.cameraBrightness > 0 ? "+" : "") + std::to_string(c.cameraBrightness), .action = []() {
                             configUpdate([](Config& x) { x.cameraBrightness = x.cameraBrightness >= CAMERA_BRIGHTNESS ? -CAMERA_BRIGHTNESS : x.cameraBrightness + 1; });
                         }});
            idle(APP_CAMERA);
            break;
        case Page::AiKey: keyRows(r, sys::Key::OpenAi, c.openaiKey); break;
        case Page::HomeKey: keyRows(r, sys::Key::Home, c.haToken); break;
        case Page::Home: {
            char count[40];
            lv_snprintf(count, sizeof(count), tr(T::devicesCount), static_cast<int>(c.haDevices.size()));
            r.push_back({.label = tr(T::address), .value = (c.haUrl.empty() ? std::string(tr(T::notConfigured)) : c.haUrl.substr(c.haUrl.find("//") == std::string::npos ? 0 : c.haUrl.find("//") + 2)) + " " SYM_NEXT,
                         .action = [this]() { openQr(Page::Home); }});
            link(T::key, maskedKey(c.haToken), Page::HomeKey);
            r.push_back({.label = tr(T::devices), .value = std::string(count) + " " SYM_NEXT, .action = [this]() { openQr(Page::Home); }});
            idle(APP_HOME);
            break;
        }
        case Page::Display: {
            r.push_back({.kind = Row::Switch, .label = tr(T::darkMode), .on = c.dark, .action = [this, dark = !c.dark]() {
                             configUpdate([dark](Config& x) { x.dark = dark; });
                             setDark(dark);
                             open(Page::Display);
                         }});
            auto slider = [&](T label, int value, int Config::*field) {
                r.push_back({.kind = Row::Slider, .label = tr(label), .value = std::to_string(value) + "%", .number = value,
                             .min = BRIGHT_MIN, .slide = [field](int v, bool done) {
                                 sys::setPreviewBrightness(done ? -1 : v);
                                 if (done) configUpdate([field, v](Config& x) { x.*field = v; });
                             }});
            };
            slider(T::fullBrightness, c.bright, &Config::bright);
            slider(T::dimmed, c.dim, &Config::dim);
            step(T::dimAfter, DIM_STEPS, c.dimAfter, &Config::dimAfter);
            step(T::offAfter, OFF_STEPS, c.offAfter, &Config::offAfter);
            link(T::basePosition, "", Page::Position);
            toggle(T::baseInMenu, c.baseInMenu, &Config::baseInMenu);
            break;
        }
        case Page::Language:
            for (int i = 0; i < LANGUAGE_COUNT; i++) {
                pick(LANGUAGE_NAMES[i], i == c.language, [i](Config& x) {
                    x.language = i;
                    setLanguage(i);
                }, Page::Interface);
            }
            break;
        case Page::Time: {
            const time_t now = time(nullptr);
            r.push_back({.label = tr(T::timeOfDay), .value = dateText(now) + " " + clockText(now)});
            r.push_back({.kind = Row::Switch, .label = tr(T::fromInternetShort), .on = c.ntp, .action = []() {
                             configUpdate([](Config& x) { x.ntp = !x.ntp; });
                             sys::applyNtp();
                         }});
            // Host names cannot be entered here, the page in the browser has the fields
            if (c.ntp) {
                r.push_back({.label = tr(T::timeServer), .value = c.timeServers.substr(0, c.timeServers.find(',')) + " " SYM_NEXT,
                             .action = [this]() { openQr(Page::Time); }});
            }
            link(T::timeZone, zoneName(sys::timezoneRule()), Page::TimeZone);
            if (!c.ntp) {
                r.push_back({.label = tr(T::setClock), .value = SYM_NEXT, .action = [this]() {
                                 const time_t n = time(nullptr);
                                 struct tm s;
                                 localtime_r(&n, &s);
                                 clock_[0] = s.tm_mday;
                                 clock_[1] = s.tm_mon + 1;
                                 clock_[2] = LV_MAX(2026, s.tm_year + 1900);
                                 clock_[3] = s.tm_hour;
                                 clock_[4] = s.tm_min;
                                 open(Page::Clock);
                             }});
            }
            break;
        }
        case Page::TimeZone: {
            const char* current = zoneName(sys::timezoneRule());
            for (const TimeZone& z : TIME_ZONES) {
                const bool on = !strcmp(z.name, current);
                r.push_back({.label = z.name, .value = on ? SYM_CHECK : "", .selected = on, .action = [this, &z]() {
                                 sys::setTimezone(z.rule);
                                 open(Page::Time);
                             }});
            }
            break;
        }
        case Page::Security:
            r.push_back({.kind = Row::Switch, .label = tr(T::phraseAsk), .on = sys::phraseAsks(),
                         .action = [this]() { sys::phraseAsks() ? open(Page::PhraseAuto) : static_cast<void>(sys::phraseAskAlways()); }});
            link(T::phraseChange, "", Page::Phrase);
            break;
        case Page::Storage: storageRows(r); break;
        case Page::Reset:
            r.push_back({.label = tr(T::powerOff), .value = SYM_NEXT, .action = [this]() {
                             dialog_.open(root_, tr(T::askPowerOff), tr(T::powerOffHint), tr(T::yesPowerOff), 0xC62828, []() { sys::powerOff(); });
                         }});
            r.push_back({.label = tr(T::restart), .value = SYM_NEXT, .action = [this]() {
                             dialog_.open(root_, tr(T::askRestart), tr(T::restartHint), tr(T::yesRestart), 0x1565C0, []() { sys::restart(); });
                         }});
            r.push_back({.label = tr(T::eraseAll), .value = SYM_NEXT, .action = [this]() {
                             dialog_.open(root_, tr(T::askErase), tr(T::askEraseHint), tr(T::yesDelete), 0xC62828, []() {
                                 sys::eraseSecrets();
                                 sys::restart();
                             });
                         }});
            break;
        case Page::Version:
            r.push_back({.label = "StackChan M5 Tara", .value = sys::version()});
            r.push_back({.kind = Row::Heading, .label = tr(T::components)});
            for (int i = 0; i < LICENSE_COUNT; i++) {
                const License& license = LICENSES[i];
                r.push_back({.label  = std::string(license.name) + (license.version[0] ? " " : "") + license.version,
                             .value  = license.kind,
                             .action = [this, i]() {
                                 license_       = i;
                                 licenseScroll_ = lv_obj_get_scroll_y(list_);
                                 open(Page::License);
                             }});
            }
            break;
        default: break;
    }
    return r;
}

void SettingsView::storageRows(std::vector<Row>& out)
{
    const bool comma = configGet().language != 1;  // all but English
    auto space       = [&](uint64_t total, uint64_t used) {
        out.push_back({.label = tr(T::spaceTotal), .value = sizeText(total, comma)});
        out.push_back({.label = tr(T::spaceUsed), .value = sizeText(used, comma)});
        out.push_back({.label = tr(T::spaceFree), .value = sizeText(total - used, comma)});
    };
    if (const sys::Space apps = sys::appsSpace(); apps.total) {
        out.push_back({.kind = Row::Heading, .label = tr(T::spaceApps)});
        space(apps.total, apps.used);
    }
    out.push_back({.kind = Row::Heading, .label = tr(T::memoryCard)});
    const card::Info info = card::info();
    switch (info.state) {
        case card::State::Unknown: out.push_back({.label = tr(T::searching)}); return;
        case card::State::None: out.push_back({.label = tr(T::cardNone)}); break;
        case card::State::Unreadable: out.push_back({.label = tr(T::cardUnreadable)}); break;
        case card::State::Formatting: out.push_back({.label = tr(T::cardFormatting)}); return;
        case card::State::Ready: space(info.total, info.used); break;
    }
    if (info.formatFailed) out.push_back({.label = tr(T::formatFailed)});
    if (info.state == card::State::None) return;
    out.push_back({.label = tr(T::cardFormat), .value = SYM_NEXT, .action = [this]() {
                       dialog_.open(root_, tr(T::askFormat), tr(T::askFormatHint), tr(T::yesFormat), 0xC62828, []() { card::format(); });
                   }});
}

void SettingsView::useCardForNotes(bool on)
{
    auto change = [on]() { configUpdate([on](Config& c) { c.noteOnCard = on; }); };
    if (!on) return dialog_.open(root_, tr(T::askCardOff), tr(T::askCardOffHint), tr(T::yesCardOff), 0xC62828, change);
    if (card::info().state != card::State::Ready) return toast_.show(lv_layer_top(), tr(T::notesCardNeeded));
    change();
}

void SettingsView::connectWifi(const std::string& ssid, const std::string& password)
{
    ssid_       = ssid;
    connecting_ = true;
    sys::wifiConnect(ssid, password);
}

/* -------------------------------- Keyboard --------------------------------- */

void SettingsView::buildKeyboard()
{
    char caption[80];
    const bool name = page_ == Page::WifiName;
    if (name) {
        lv_snprintf(caption, sizeof(caption), "%s", tr(T::networkName));
    } else {
        lv_snprintf(caption, sizeof(caption), tr(T::passwordFor), ssid_.c_str());
    }
    // Names have at most 32 bytes, passwords 64
    keyboard_ = std::make_unique<Keyboard>(
        root_, Keyboard::Options{caption, nullptr, tr(name ? T::okKey : T::connectKey), name ? 32u : 64u},
        [this]() { open(Page::Wifi); },
        [this, name](const std::string& text) {
            if (name) {
                if (text.empty()) return toast_.show(lv_layer_top(), tr(T::nameMissing));
                ssid_ = text;
                return open(Page::WifiPassword);
            }
            if (!text.empty() && text.size() < 8) return toast_.show(lv_layer_top(), tr(T::passwordShort));
            connectWifi(ssid_, text);
            open(Page::Wifi);
        });
}

void SettingsView::buildKeypad()
{
    backButton(root_, 4, 4, 46, 44, [this]() { open(Page::Printer); });
    lv_obj_t* field = box(root_, 54, 4, 262, 44, CARD, 8);
    line(field, 10, 4, 244, &e_f12, TEXT, tr(T::printerAddress));
    inputLabel_ = line(field, 10, 20, 244, &e_f16, TEXT, "");
    keys_       = keyMatrix(root_, 4, 52, 312, 184, &e_f20);
    static const char* pad[] = {"1", "2", "3", SYM_DELETE, "\n", "4", "5", "6", ".", "\n", "7", "8", "9", ":", "\n", "0", nullptr, ""};
    static lv_buttonmatrix_ctrl_t padCtrl[14];
    pad[16] = tr(T::okKey);
    for (auto& p : padCtrl) p = static_cast<lv_buttonmatrix_ctrl_t>(1 | LV_BUTTONMATRIX_CTRL_CLICK_TRIG);
    padCtrl[13] = static_cast<lv_buttonmatrix_ctrl_t>(3 | LV_BUTTONMATRIX_CTRL_CLICK_TRIG | LV_BUTTONMATRIX_CTRL_CHECKED | LV_BUTTONMATRIX_CTRL_NO_REPEAT);
    lv_buttonmatrix_set_map(keys_, pad);
    lv_buttonmatrix_set_ctrl_map(keys_, padCtrl);
    // Only e_f16 has the delete symbol
    static lv_font_t withSymbol = e_f20;
    withSymbol.fallback         = &e_f16;
    lv_obj_set_style_text_font(keys_, &withSymbol, LV_PART_ITEMS);
    onKeys(keys_, [this]() { onKey(); });
    showTyped(inputLabel_, input_, 40);
}

void SettingsView::onKey()
{
    const uint32_t id = lv_buttonmatrix_get_selected_button(keys_);
    const char* key   = id == LV_BUTTONMATRIX_BUTTON_NONE ? nullptr : lv_buttonmatrix_get_button_text(keys_, id);
    if (!key) return;
    if (!strcmp(key, tr(T::okKey))) return confirmInput();
    if (!strcmp(key, SYM_DELETE)) {
        eraseLast(input_);
    } else if (input_.size() < 32) {
        input_ += key;
    }
    showTyped(inputLabel_, input_, 40);
}

void SettingsView::confirmInput()
{
    // Address of the printer, optionally with a port
    std::string host = input_;
    int port         = 7125;
    size_t colon     = host.find(':');
    if (colon != std::string::npos) {
        port = atoi(host.c_str() + colon + 1);
        host.resize(colon);
    }
    struct in_addr parsed;
    const bool valid = inet_pton(AF_INET, host.c_str(), &parsed) == 1 && port > 0 && port < 65536;
    if (!valid && !input_.empty()) return toast_.show(lv_layer_top(), tr(T::ipInvalid));
    bool dropped = false;
    configUpdate([&](Config& c) { dropped = setPrinterAddress(c, valid ? host : "", port); });
    if (dropped) toast_.show(lv_layer_top(), tr(T::keyDropped));
    open(Page::Printer);
}

/* ------------------------------ QR and clock ------------------------------ */

void SettingsView::openQr(Page from)
{
    if (sys::wifiState() != sys::WifiState::Connected) return toast_.show(lv_layer_top(), tr(T::setupNeedsWifi));
    qrReturn_ = from;
    open(Page::Qr);
}

void SettingsView::buildQr()
{
    header(tr(T::setupTitle));
    if (setupUrl_.empty()) {  // otherwise only the language or the design has changed
        setupUrl_        = sys::setupStart();
        setupSeen_       = sys::setupGeneration();
        setupSaves_      = sys::setupSaves();
        setupSince_      = lv_tick_get();
        const Config now = configGet();
        yaw_             = now.baseYaw;
        pitch_           = now.basePitch;
    }
    const std::string& url = setupUrl_;
    if (url.empty()) {
        lv_obj_t* l = labelAt(root_, 20, 90, &e_f16, TEXT, tr(T::setupNeedsWifi));
        lv_obj_set_width(l, 280);
        return;
    }
    lv_obj_t* frame = box(root_, 8, 46, 152, 152, 0xFFFFFF, 10);
    lv_obj_t* qr    = lv_qrcode_create(frame);
    lv_qrcode_set_size(qr, 136);
    lv_qrcode_set_dark_color(qr, lv_color_hex(0x000000));
    lv_qrcode_set_light_color(qr, lv_color_hex(0xFFFFFF));
    lv_qrcode_update(qr, url.c_str(), url.size());
    lv_obj_center(qr);
    lv_obj_t* l = labelAt(root_, 170, 50, &e_f14, TEXT, tr(T::setupScan));
    lv_obj_set_width(l, 144);
    lv_obj_t* t = labelAt(root_, 170, 160, &e_f12, ACCENT, tr(T::setupTime));
    lv_obj_set_width(t, 144);
    line(root_, 8, 203, 304, &e_f12, TEXT, url.c_str(), LV_TEXT_ALIGN_CENTER);
}

// What was changed on the setup page and can be seen right away
void SettingsView::showSetup()
{
    const Config c = configGet();
    if (c.baseYaw != yaw_ || c.basePitch != pitch_) {
        yaw_   = c.baseYaw;
        pitch_ = c.basePitch;
        sys::headMove(yaw_, pitch_);
    }
    if (c.language == currentLanguage() && c.dark == dark()) return;
    setLanguage(c.language);
    setDark(c.dark);
    build();
}

void SettingsView::buildPosition()
{
    header(tr(T::basePosition));
    sys::headAngles(yaw_, pitch_);
    // The servo counts up to the left, the display shows right as positive
    lv_obj_t* values[2];
    auto show = std::make_shared<std::function<void()>>();
    for (int i = 0; i < 2; i++) {
        const T name = i == 0 ? T::turn : T::tilt;
        lv_obj_t* b  = button(root_, 212, 48 + i * 60, 100, 55, BUTTON, 10, [this, show, name, turn = i == 0]() {
            const int limit = HEAD_YAW_MAX / 10;
            pad_.open(root_, {.caption = tr(name), .value = turn ? -yaw_ / 10 : pitch_ / 10,
                              .min = turn ? -limit : HEAD_PITCH_MIN / 10, .max = turn ? limit : HEAD_PITCH_MAX / 10, .unit = "°"},
                      [this, show, turn](int v) {
                          (turn ? yaw_ : pitch_) = turn ? -v * 10 : v * 10;
                          sys::headMove(yaw_, pitch_);
                          (*show)();
                      });
        });
        line(b, 0, 6, 100, &e_f12, TEXT, tr(name), LV_TEXT_ALIGN_CENTER);
        values[i] = line(b, 0, 25, 100, &e_f20, TEXT, "", LV_TEXT_ALIGN_CENTER);
    }
    *show = [this, turn = values[0], tilt = values[1]]() {
        setText(turn, (std::to_string(-yaw_ / 10) + "°").c_str());
        setText(tilt, (std::to_string(pitch_ / 10) + "°").c_str());
    };
    (*show)();
    const struct {
        int x, y, yaw, pitch;
        const lv_image_dsc_t* image;
    } arrows[] = {{75, 48, 0, 1, &e_icon_up}, {8, 107, 1, 0, &e_icon_left}, {142, 107, -1, 0, &e_icon_right}, {75, 166, 0, -1, &e_icon_down}};
    for (const auto& a : arrows) {
        lv_obj_t* b = button(root_, a.x, a.y, 62, 56, BUTTON, 12, nullptr);
        lv_obj_center(icon(b, a.image, TEXT));
        // Short tap: 5 degrees, holding: continuously in small steps
        auto move = [this, show, yaw = a.yaw, pitch = a.pitch](int way) {
            yaw_   = LV_CLAMP(-HEAD_YAW_MAX, yaw_ + yaw * way, HEAD_YAW_MAX);
            pitch_ = LV_CLAMP(HEAD_PITCH_MIN, pitch_ + pitch * way, HEAD_PITCH_MAX);
            sys::headMove(yaw_, pitch_);
            (*show)();
        };
        onEvent(b, LV_EVENT_SHORT_CLICKED, [move]() { move(50); });
        onEvent(b, LV_EVENT_LONG_PRESSED_REPEAT, [move]() { move(20); });
    }
    textButton(root_, 75, 107, 62, 56, CARD, TEXT, &e_f14, tr(T::reset), [this, show]() {
        yaw_   = HEAD_RESET_YAW;
        pitch_ = HEAD_RESET_PITCH;
        sys::headMove(yaw_, pitch_);
        (*show)();
    });
    textButton(root_, 212, 168, 100, 54, PRIMARY, WHITE, &e_f14, tr(T::save), [this]() {
        const bool ok = configUpdate([this](Config& c) {
            c.baseYaw   = yaw_;
            c.basePitch = pitch_;
        });
        toast_.show(lv_layer_top(), tr(ok ? T::msgSaved : T::phraseFailed));
    });
}

void SettingsView::buildClock()
{
    header(tr(T::setClock));
    const T names[5] = {T::day, T::month, T::year, T::hour, T::minute};
    const int low[5] = {1, 1, 2026, 0, 0}, high[5] = {31, 12, 2099, 23, 59};
    for (int i = 0; i < 5; i++) {
        const int col = i % 3, row = i / 3;
        lv_obj_t* b = box(root_, 8 + col * 103, 44 + row * 90, 98, 85, CARD, 10);
        line(b, 0, 4, 98, &e_f12, TEXT, tr(names[i]), LV_TEXT_ALIGN_CENTER);
        lv_obj_t* v = line(b, 0, 20, 98, &e_f16, TEXT, std::to_string(clock_[i]).c_str(), LV_TEXT_ALIGN_CENTER);
        for (int dir : {-1, 1}) {
            lv_obj_t* k = textButton(b, dir < 0 ? 5 : 51, 42, 42, 38, BUTTON, TEXT, &e_f20, dir < 0 ? "–" : "+", nullptr);
            auto change = [this, i, dir, v, lo = low[i], hi = high[i]]() {
                clock_[i] = clock_[i] + dir > hi ? lo : clock_[i] + dir < lo ? hi : clock_[i] + dir;
                setText(v, std::to_string(clock_[i]).c_str());
            };
            onEvent(k, LV_EVENT_SHORT_CLICKED, change);
            onEvent(k, LV_EVENT_LONG_PRESSED_REPEAT, change);
        }
    }
    textButton(root_, 214, 134, 98, 85, PRIMARY, WHITE, &e_f16, tr(T::okKey), [this]() {
        struct tm t = {};
        t.tm_mday   = clock_[0];
        t.tm_mon    = clock_[1] - 1;
        t.tm_year   = clock_[2] - 1900;
        t.tm_hour   = clock_[3];
        t.tm_min    = clock_[4];
        t.tm_isdst  = -1;
        mktime(&t);
        if (t.tm_mday != clock_[0]) return toast_.show(lv_layer_top(), tr(T::dateInvalid));
        sys::setClock(clock_[2], clock_[1], clock_[0], clock_[3], clock_[4]);
        open(Page::Time);
    });
}

/* -------------------------------- Updating --------------------------------- */

void SettingsView::update()
{
    if (pending_) {
        pending_ = false;
        leave();
        page_ = next_;
        if (page_ == Page::Wifi) sys::wifiScan();
        build();
        lastRefresh_ = lv_tick_get();
    }
    if (phrase_) phrase_->update();
    if (calibrate_) calibrate_->update();
    pad_.update();
    toast_.update();
    if (phraseChanged_) {
        phraseChanged_ = false;
        toast_.show(lv_layer_top(), tr(T::msgSaved));
    }
    if (lv_tick_elaps(lastRefresh_) < 400) return;
    lastRefresh_ = lv_tick_get();

    if (connecting_ && sys::wifiState() == sys::WifiState::Failed) {
        connecting_       = false;
        std::string text  = tr(T::wifiFailed);
        const auto reason = sys::wifiError();
        if (!reason.empty()) text += ": " + reason;
        toast_.show(lv_layer_top(), text.c_str());
    } else if (connecting_ && sys::wifiState() == sys::WifiState::Connected) {
        connecting_ = false;
        if (std::exchange(firstSetup_, false)) {
            openQr(Page::Main);  // the rest of a new device is easier in the browser. A note would cover the code.
        } else {
            char text[80];
            lv_snprintf(text, sizeof(text), tr(T::connectedTo), sys::wifiSsid().c_str());
            toast_.show(lv_layer_top(), text);
        }
    }

    if (page_ == Page::Qr) {
        const bool saved = sys::setupGeneration() != setupSeen_;
        if (const unsigned saves = sys::setupSaves(); saves != setupSaves_) {
            setupSaves_ = saves;
            setupSince_ = lv_tick_get();  // somebody is still working on the page
            showSetup();
        }
        if (saved || lv_tick_elaps(setupSince_) > 10 * 60 * 1000) open(qrReturn_);
        if (saved) {
            // Show the note on the target page
            update();
            toast_.show(lv_layer_top(), tr(T::msgSaved));
        }
        return;
    }
    if (page_ == Page::Apps || page_ == Page::Interface || page_ == Page::Connections || page_ == Page::Sensors || page_ == Page::System) {
        if (signature(entries()) != shownRows_) open(page_);
        return;
    }
    // Rebuild lists when values have changed, but not under the finger
    if (list_ && !dialog_.isOpen() && !pad_.isOpen() && !lv_obj_is_scrolling(list_)) {
        lv_indev_t* touch = lv_indev_active() ? lv_indev_active() : lv_indev_get_next(nullptr);
        if (touch && lv_indev_get_state(touch) == LV_INDEV_STATE_PRESSED) return;
        if (signature(rows()) + note() != shownRows_) rebuild();
    }
}

void SettingsView::rebuild()
{
    const int scroll = lv_obj_get_scroll_y(list_);
    build();
    lv_obj_update_layout(list_);
    lv_obj_scroll_to_y(list_, scroll, LV_ANIM_OFF);
}
