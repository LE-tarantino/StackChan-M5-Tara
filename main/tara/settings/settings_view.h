// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// Settings: menus, lists, keyboard, QR page
#pragma once
#include "core/config.h"
#include "core/sys.h"
#include "core/texts.h"
#include "ui/keyboard.h"
#include "calibrate_view.h"
#include "phrase_view.h"
#include "ui/kit.h"
#include "ui/numpad.h"

enum class Page {
    Main, Apps, Interface, Connections, Sensors, System,
    Wifi, WifiName, WifiPassword, Bluetooth, Nfc,
    Camera, Proximity,
    Printer, PrinterAddress,
    Ai, AiModel, AiSearch, AiVoice, AiKey, AiLanguage, AiWake, AiMotion,
    Home, HomeKey,
    Notes,
    Display, Position, Language, Time, TimeZone, Clock, Sounds, Security, Phrase, PhraseAuto, Servos, Storage, Reset, Version, License,
    Qr,
};

class SettingsView {
public:
    // firstSetup: nothing is configured yet. Once the Wi-Fi is connected, the QR code for the browser follows.
    explicit SettingsView(lv_obj_t* parent, Page start = Page::Main, bool firstSetup = false);
    ~SettingsView();
    void update();
    void open(Page page);  // takes effect with the next update()

private:
    struct Row {
        enum Kind { Normal, Switch, Slider, Heading } kind = Normal;
        std::string label, value;
        bool selected = false, on = false;
        int number = 0, min = 0;
        std::function<void()> action;           // Normal, Switch
        std::function<void()> edit;             // Normal: a tap on the value opens the number pad
        std::function<void(int, bool)> slide;   // Slider: value, released
    };

    struct Entry {  // row of an area
        const char* name;
        std::string detail;
        Page page;
    };

    lv_obj_t *root_, *body_ = nullptr, *list_ = nullptr;
    kit::Dialog dialog_;
    kit::Toast toast_;
    kit::NumPad pad_;
    Page page_, next_, qrReturn_ = Page::Main;
    bool pending_ = true;
    uint32_t lastRefresh_ = 0;
    std::string shownRows_;

    // Wi-Fi
    std::string ssid_;
    bool connecting_ = false;
    bool firstSetup_ = false;
    std::unique_ptr<kit::Keyboard> keyboard_;
    std::unique_ptr<PhraseView> phrase_;
    bool phraseChanged_ = false;
    std::unique_ptr<CalibrateView> calibrate_;
    // Number pad
    std::string input_;
    lv_obj_t *inputLabel_ = nullptr, *keys_ = nullptr;
    // QR page
    unsigned setupSeen_ = 0, setupSaves_ = 0;
    uint32_t setupSince_ = 0;
    std::string setupUrl_;  // empty = the setup page is not running
    // Set the clock
    int clock_[5] = {};
    // Licenses
    int license_ = 0, licenseScroll_ = 0;
    // Base position
    int yaw_ = 0, pitch_ = 0;

    void build();
    void rebuild();  // at the same place of the list
    void buildMain();
    void buildMenu();
    void buildList();
    void buildLicense();
    void buildKeyboard();
    void buildKeypad();
    void buildQr();
    void showSetup();
    void buildClock();
    void buildPosition();
    void leave();
    void header(const char* title);
    std::vector<Row> rows();
    std::vector<Entry> entries() const;
    std::string title() const;
    const char* note() const;
    Page parentOf(Page page) const;
    static std::string signature(const std::vector<Row>& rows);
    static std::string signature(const std::vector<Entry>& entries);
    void addRow(const Row& row, int y, int height);
    void onKey();
    void confirmInput();
    void storageRows(std::vector<Row>& out);
    void useCardForNotes(bool on);
    void connectWifi(const std::string& ssid, const std::string& password);
    void openQr(Page from);
    void keyRows(std::vector<Row>& out, sys::Key key, const std::string& stored);
};
