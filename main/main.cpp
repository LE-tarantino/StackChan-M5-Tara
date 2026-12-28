/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 * SPDX-FileCopyrightText: 2026 LE-Tarantino
 *
 * SPDX-License-Identifier: MIT
 */
// Start: either the menu with printer, Home Assistant and settings or the AI assistant. There is always a reboot in
// between, so that the assistant has memory and Wi-Fi to itself.
#include <atomic>
#include <camera/camera_view.h>
#include <core/config.h>
#include <core/secrets.h>
#include <core/stored.h>
#include <core/texts.h>
#include <device/card.h>
#include <device/device.h>
#include <device/head.h>
#include <device/leds.h>
#include <device/note_effects.h>
#include <device/wlan_store.h>
#include <esp_log.h>
#include <esp_system.h>
#include <hal/hal.h>
#include <home/home_client.h>
#include <home/home_view.h>
#include <mooncake_log.h>
#include <notes/notes.h>
#include <notes/notes_view.h>
#include <printer/moonraker.h>
#include <printer/printer_view.h>
#include <settings/calibrate_view.h>
#include <settings/settings_view.h>
#include <smooth_ui_toolkit.hpp>
#include <stackchan/stackchan.h>
#include <ui/busy_face.h>
#include <ui/menu_view.h>
#include <ui/overlay.h>
#include <uitk/short_namespace.hpp>
#include <utility>

using namespace smooth_ui_toolkit;

// Order as in the menu and in enum App
enum class Screen { Ai, Printer, Home, Notes, Camera, Settings, Menu };  // begins like App

static int appOf(Screen screen)
{
    return screen < Screen::Settings ? static_cast<int>(screen) : -1;
}

static constexpr const char* AI_FLAG = "start_ai";

static bool consumeAiRequest()
{
    const bool requested = stored::number("warm_boot", AI_FLAG, 0) != 0;
    // Delete it right away: if the assistant crashes, the menu comes back
    if (requested) stored::setNumber("warm_boot", AI_FLAG, 0);
    return requested;
}

// Before the restart and after it until the real face appears, which takes over at the same place
static void coverAi(lv_obj_t* parent)
{
    lv_obj_t* cover = kit::box(parent, 0, 0, kit::W, kit::H, kit::BG);
    BusyFace::eyes(cover);
    static std::unique_ptr<BusyFace> busy;  // stays behind the real face until the next restart
    busy = std::make_unique<BusyFace>(cover, tr(T::startingAi), false);
}

static void restartIntoAi()
{
    coverAi(lv_layer_top());
    lv_refr_now(nullptr);
    leds::off();
    stored::setNumber("warm_boot", AI_FLAG, 1);
    GetHAL().reboot();
}

static void runMenu(bool wifiSetup, bool firstSetup)
{
    std::unique_ptr<MenuView> menu;
    std::unique_ptr<PrinterView> printer;
    std::unique_ptr<HomeView> home;
    std::unique_ptr<NotesView> notes;
    std::unique_ptr<CameraView> camera;
    std::unique_ptr<SettingsView> settings;
    std::unique_ptr<Overlay> overlay;

    const int warmTarget    = GetHAL().getWarmRebootTarget();
    const bool openSettings = warmTarget == Hal::WARM_SETTINGS;
    int tile                = std::clamp(warmTarget, 0, static_cast<int>(APP_COUNT));
    if (warmTarget >= 0) GetHAL().clearWarmRebootRequest();

    // Views only change here in the loop, never in a key event of the old view
    std::atomic<Screen> next = wifiSetup || openSettings ? Screen::Settings : Screen::Menu;
    Page page                = wifiSetup ? Page::Wifi : Page::Main;
    bool noteLeds           = false;  // read when the menu opens
    bool changed             = true;
    Screen shown             = Screen::Menu;

    auto toMenu     = [&next]() { next = Screen::Menu; };
    auto toSettings = [&next, &page](Page target) {
        return [&next, &page, target]() {
            page = target;
            next = Screen::Settings;
        };
    };

    auto openMenu = [&]() {
        menu = std::make_unique<MenuView>(lv_screen_active(), tile, [&next](int i) { next = static_cast<Screen>(i); });
    };

    while (true) {
        GetHAL().feedTheDog();
        GetHAL().updateHeapStatusLog();

        LvglLockGuard lock;
        GetHAL().bootLogo.reset();
        if (changed || next != shown) {
            changed = false;
            if (menu) tile = menu->current();
            menu.reset();
            if (printer) {
                notesPrintSeen();
                if (!configGet().visible(APP_NOTES)) notesMarkAllRead();
            }
            printer.reset();
            home.reset();
            notes.reset();
            camera.reset();
            settings.reset();
            Screen target = next;
            if (target == Screen::Ai) {
                if (!configGet().openaiKey.empty()) restartIntoAi();
                target = Screen::Settings;
                page   = Page::Ai;
                next   = target;
            }
            shown            = target;
            moonrakerWatch(target == Screen::Printer);
            lv_obj_t* parent = lv_screen_active();
            switch (target) {
                case Screen::Printer:
                    printer = std::make_unique<PrinterView>(parent, toSettings(Page::Printer));
                    break;
                case Screen::Home:
                    home = std::make_unique<HomeView>(parent, toSettings(Page::Home));
                    break;
                case Screen::Notes:
                    notes = std::make_unique<NotesView>(parent, toSettings(Page::Notes));
                    break;
                case Screen::Camera:
                    camera = std::make_unique<CameraView>(parent, toSettings(Page::Camera));
                    break;
                case Screen::Settings:
                    settings = std::make_unique<SettingsView>(parent, page, std::exchange(firstSetup, false));
                    page     = Page::Main;
                    break;
                default:
                    openMenu();
                    if (configGet().baseInMenu) headToBase();
                    noteLeds = configGet().noteLeds;
                    break;
            }
            if (const int app = appOf(target); app >= 0 && configGet().goesToBase(static_cast<App>(app))) headToBase();
            if (!overlay) overlay = std::make_unique<Overlay>(noteEffects);
            overlay->setTargets(target == Screen::Menu ? std::function<void()>() : toMenu, [&]() {
                // From a subpage of the settings back to their start
                settings ? settings->open(Page::Main) : toSettings(Page::Main)();
            });
        }
        if (menu && next == Screen::Menu && menu->outdated()) {
            tile = menu->current();
            menu.reset();
            openMenu();
        }
        if (menu) menu->update();
        if (printer) printer->update();
        if (home) home->update();
        if (notes) notes->update();
        if (camera) camera->update(standbyOff());
        if (settings) settings->update();
        overlay->update(standbyOff(), printDoneFace());
        reactionsUpdate(printer != nullptr);
        leds::unread(menu && noteLeds && notesUnread() > 0);
        batteryUpdate(false);
        noteToneUpdate(false);
        leds::update();
        standbyUpdate(appOf(shown));
    }
}

// A new device first asks for the language and then has the servos calibrated. Until then the head stays still.
// Whoever puts it off is asked again the next time the device is switched on.
static void firstSteps()
{
    // Not after every restart from the assistant, that would be a nuisance
    const bool language  = stored::number("tara", "lang", -1) < 0;
    const bool calibrate = !GetHAL().servoCalibrated() && esp_reset_reason() != ESP_RST_SW;
    std::unique_ptr<LanguageView> choice;
    std::unique_ptr<CalibrateView> view;
    bool chosen = !language, done = !calibrate;
    if (chosen && done) return;
    leds::wake(true);
    while (!chosen || !done) {
        GetHAL().feedTheDog();
        LvglLockGuard lock;
        GetHAL().bootLogo.reset();
        if (!chosen && !choice) {
            choice = std::make_unique<LanguageView>(lv_screen_active(), [&chosen](int i) {
                setLanguage(i);
                // configUpdate() would not write the default. The encrypted storage is still closed.
                stored::setNumber("tara", "lang", i);
                configLoad();
                chosen = true;
            });
        }
        if (chosen) choice.reset();
        if (chosen && !done && !view) {
            view = std::make_unique<CalibrateView>(lv_screen_active(), CalibrateView::Mode::First, [&done](bool) { done = true; });
        }
        if (view) view->update();
        GetStackChan().update();
        batteryUpdate(false);
        leds::update();
        standbyUpdate(-1);
    }
    leds::wake(false);
    LvglLockGuard lock;
    choice.reset();
    view.reset();
}

// Set or enter the phrase. Only returns once the encrypted storage is open.
static void unlock()
{
    using Mode = PhraseView::Mode;
    std::unique_ptr<PhraseView> view;
    bool done = false;
    leds::wake(true);
    while (!done) {
        GetHAL().feedTheDog();
        LvglLockGuard lock;
        GetHAL().bootLogo.reset();
        if (!view) {
            view = std::make_unique<PhraseView>(lv_screen_active(),
                                                secrets::state() == secrets::State::New ? Mode::Create : Mode::Unlock,
                                                [&done](bool) { done = true; });
        }
        view->update();
        GetStackChan().update();
        batteryUpdate(false);
        leds::update();
        standbyUpdate(-1);
    }
    leds::wake(false);
    LvglLockGuard lock;
    view.reset();
}

static bool crashed()
{
    switch (esp_reset_reason()) {
        case ESP_RST_PANIC:
        case ESP_RST_INT_WDT:
        case ESP_RST_TASK_WDT:
        case ESP_RST_WDT:
        case ESP_RST_BROWNOUT: return true;
        default: return false;
    }
}

extern "C" void app_main(void)
{
    mclog::set_level(mclog::level_info);
    mclog::set_time_format(mclog::time_format_unix_milliseconds);

    GetHAL().init();

    ui_hal::on_delay([](uint32_t ms) { GetHAL().delay(ms); });
    ui_hal::on_get_tick([]() { return GetHAL().millis(); });

    // The lines of a crash itself are often lost, because the USB connection ends with it
    ESP_LOGI("Start", "Reason of the last restart: %d%s", static_cast<int>(esp_reset_reason()), crashed() ? ", an error" : "");
    if (crashed()) leds::error();

    configLoad();  // only what the lock screen needs at first
    setLanguage(configGet().language);
    kit::setDark(configGet().dark);
    const bool startAi = consumeAiRequest();
    // After a reboot the head is always in the base position. If the voltage had collapsed, the servos stay quiet.
    if (esp_reset_reason() != ESP_RST_BROWNOUT) {
        LvglLockGuard lock;
        headToBase();
    }

    secrets::begin();
    firstSteps();
    if (secrets::state() != secrets::State::Open) unlock();
    configLoad();
    wlanStoreBegin();

    if (startAi) {
        {
            LvglLockGuard lock;
            GetHAL().bootLogo.reset();
            coverAi(lv_screen_active());
        }
        GetHAL().startAssistant();  // does not return
    }

    const bool wifiSetup = GetHAL().consumeWifiSetupRequest();

    card::begin();
    wlanBegin();
    moonrakerBegin();
    homeBegin();
    notesBegin();
    const Config c     = configGet();
    const bool nothing = !wlanHasSavedNetwork() && c.openaiKey.empty() && c.printerHost.empty() && c.haUrl.empty();
    runMenu(wifiSetup || !wlanHasSavedNetwork(), nothing);
}
