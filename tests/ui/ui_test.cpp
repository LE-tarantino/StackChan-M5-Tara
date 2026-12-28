// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// Draws the views on a PC and plays touches back. Every view is also saved as a picture in out/.
// Usage: ui_test <picture.png> <language 0-3> <dark 0|1>
#include "device/card.h"
#include "core/config.h"
#include "core/sys.h"
#include "core/texts.h"
#include "home/home_client.h"
#include "home/home_view.h"
#include "home/home_areas.h"
#include "home/home_pages.h"
#include "printer/moonraker.h"
#include "printer/moonraker_parse.h"
#include "printer/printer_view.h"
#include "printer/thumbnail.h"
#include "settings/settings_view.h"
#include "camera/camera_view.h"
#include "ui/menu_view.h"
#include "ui/user_bubble.h"
#include "notes/notes.h"
#include "notes/notes_view.h"
#include "ui/overlay.h"
#include "ui/busy_face.h"
std::string noteKeyCreate()
{
    return "newkey";
}
#include <cstring>
#include <fstream>
#include <iostream>
#include <utility>

static uint32_t tick = 1000;
static uint16_t fb[320 * 240];
static lv_point_t finger;
static bool pressed;
static Config cfg;
static PrinterState pst;
// The objects in the answer are the ones the printer has
static bool parseStatus(const char* json, size_t len, PrinterState& s)
{
    JsonDocument doc;
    if (deserializeJson(doc, json, len)) return false;
    std::vector<std::string> objects;
    for (JsonPairConst o : doc["result"]["status"].as<JsonObjectConst>()) objects.push_back(o.key().c_str());
    return parseStatus(json, len, detectLayout(objects), s);
}
// One of the printers in tests/printer/samples
static std::string samples;
static void loadSample(const std::string& name, const std::string& choice = "")
{
    std::ifstream file(samples + "/" + name + ".json");
    JsonDocument doc;
    deserializeJson(doc, file);
    std::vector<std::string> objects;
    for (JsonVariantConst o : doc["objects"]["result"]["objects"].as<JsonArrayConst>()) objects.push_back(o);
    PrinterLayout layout = detectLayout(objects);
    applyChoice(choice, layout);
    std::string status;
    serializeJson(doc["status"], status);
    parseStatus(status.data(), status.size(), layout, pst);
}
static std::string log_;

Config configGet()
{
    return cfg;
}
bool configUpdate(const std::function<void(Config&)>& f)
{
    f(cfg);
    return true;
}
namespace sys {
WifiState ws = WifiState::Connected;
unsigned gen = 1, saves = 0;
int wifiRssi()
{
    return ws == WifiState::Connected ? -60 : 0;
}
int batteryPercent()
{
    return 82;
}
bool batteryCharging()
{
    return false;
}
WifiState wifiState()
{
    return ws;
}
std::string ssid = "Heimnetz";
std::string wifiSsid()
{
    return ssid;
}
std::string wifiIp()
{
    return "192.168.1.77";
}
std::string wifiError()
{
    return tr(T::wrongPassword);
}
void wifiScan()
{
}
bool wifiScanning()
{
    return false;
}
std::vector<WifiNet> wifiNetworks(unsigned& g)
{
    g = 1;
    return {{"Heimnetz", -50, false}, {"Werkstatt mit einem sehr langen Namen", -68, false}, {"Gast", -80, true}};
}
bool wifiKnown(const std::string& s)
{
    return s == "Heimnetz";
}
void wifiConnect(const std::string& s, const std::string& p)
{
    log_ += "wifi " + s + "/" + p + "\n";
    ssid = s;
    ws   = WifiState::Connecting;
}
void wifiConnectKnown(const std::string& s)
{
    log_ += "known " + s + "\n";
}
std::string setupStart()
{
    return "http://192.168.1.77/?k=8F3K2Q";
}
void setupStop()
{
    log_ += "setupStop\n";
}
unsigned setupGeneration()
{
    return gen;
}
unsigned setupSaves()
{
    return saves;
}
void keyTest(Key)
{
}
KeyState keyState(Key)
{
    return KeyState::Valid;
}
int vol = 60;
int volume()
{
    return vol;
}
void setVolume(int v)
{
    vol = v;
    log_ += "vol\n";
}
void playSample(int v)
{
    log_ += "sample " + std::to_string(v) + "\n";
}
void setPreviewBrightness(int)
{
}
int hy = 137, hp = 263;
void headAngles(int& y, int& p)
{
    y = hy;
    p = hp;
}
void headMove(int y, int p)
{
    hy = y;
    hp = p;
}
bool calibrated = true, headLoose = false, servosAnswer = true;
int rawYaw = 455, rawPitch = 612, zeroYaw = 0, zeroPitch = 0;
bool headCalibrated()
{
    return calibrated;
}
void headFree(bool on)
{
    headLoose = on;
}
bool headRead(int& y, int& p)
{
    y = rawYaw;
    p = rawPitch;
    return servosAnswer;
}
bool headStoreZero(int y, int p)
{
    zeroYaw    = y;
    zeroPitch  = p;
    calibrated = true;
    return true;
}
std::string timezoneRule()
{
    return "CET-1CEST,M3.5.0,M10.5.0/3";
}
void setTimezone(const char* r)
{
    log_ += std::string("tz ") + r + "\n";
}
void setClock(int, int, int, int, int, int)
{
}
void applyNtp()
{
}
Space appsSpace()
{
    return {.total = 258048, .used = 21504};
}
void restart()
{
    log_ += "restart\n";
}
void powerOff()
{
}
const char* version()
{
    return "1.2.0";
}
PhraseJob job = PhraseJob::Idle;
bool asks     = true;
void phraseCreate(const std::string& p, bool a)
{
    log_ += "create " + p + (a ? " ask" : " auto") + "\n";
    job = PhraseJob::Running;
}
void phraseUnlock(const std::string& p)
{
    log_ += "unlock " + p + "\n";
    job = PhraseJob::Running;
}
void phraseChange(const std::string& o, const std::string& p)
{
    log_ += "change " + o + "/" + p + "\n";
    job = PhraseJob::Running;
}
PhraseJob phraseJob()
{
    return job;
}
bool phraseAsks()
{
    return asks;
}
bool phraseAskAlways()
{
    asks = true;
    return true;
}
void phraseAskNever(const std::string& p)
{
    log_ += "never " + p + "\n";
    job = PhraseJob::Running;
}
bool eraseSecrets()
{
    log_ += "erase\n";
    return true;
}
}  // namespace sys

namespace card {
Info now = {.state = State::None};
Info info()
{
    return now;
}
void format()
{
    log_ += "format\n";
    now.state = State::Formatting;
}
}  // namespace card

void standbyWake()
{
}

namespace camera {
static State now     = State::Off;
static Shot result   = Shot::None;
static Head touched  = Head::None;
static bool fresh, listing;
static std::vector<card::FileName> stored;
static std::string wanted;
static uint16_t live[VIEW_W * VIEW_H];
// Something like a landscape
static void paint(uint16_t* out, int w, int h, int hue)
{
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            const int hill = h / 2 + (x * 7 / w % 3) * h / 12;
            out[y * w + x] = y < hill ? lv_color_to_u16(lv_color_make(120 + hue, 170 + y * 60 / h, 240)) : lv_color_to_u16(lv_color_make(60, 130 + hue - y * 60 / h, 50));
        }
    }
}
void open()
{
    log_ += "camera on\n";
    now   = State::Live;
    fresh = true;
    paint(live, VIEW_W, VIEW_H, 0);
}
void close()
{
    log_ += "camera off\n";
    now = State::Off;
}
State state()
{
    return now;
}
const uint16_t* view()
{
    return std::exchange(fresh, false) ? live : nullptr;
}
void shoot()
{
    log_ += "shoot\n";
    result = Shot::Busy;
}
Shot shot()
{
    return result == Shot::Busy ? result : std::exchange(result, Shot::None);
}
Head head()
{
    return std::exchange(touched, Head::None);
}
void find()
{
    listing = true;
}
bool found(std::vector<card::FileName>& names)
{
    if (!std::exchange(listing, false)) return false;
    names = stored;
    return true;
}
void load(const std::string& name)
{
    wanted = name;
}
std::shared_ptr<const Photo> loaded()
{
    if (wanted.empty()) return nullptr;
    auto p  = std::make_shared<Photo>();
    p->name = std::exchange(wanted, "");
    if (p->name.starts_with("0000")) return p;
    p->width = 320, p->height = 240;
    p->pixels.resize(320 * 240);
    paint(p->pixels.data(), 320, 240, 60);
    return p;
}
void remove(const std::string& name)
{
    log_ += "remove " + name + "\n";
    std::erase_if(stored, [&](const card::FileName& f) { return name == f.text; });
    listing = true;
}
}  // namespace camera

static std::vector<uint8_t> png;
void moonrakerGet(PrinterState& out, uint16_t* t, uint16_t* z)
{
    if (t && !png.empty()) {
        pst.thumbValid = decodeThumbnail(png.data(), png.size(), t, kit::CARD, kit::dark()) &&
                         decodeZoom(png.data(), png.size(), z, kit::BG, kit::dark());
        pst.thumbGeneration = 1;
    }
    out = pst;
}
void moonrakerSend(Command c, const char* f, int tool)
{
    log_ += "cmd " + std::to_string((int)c) + " " + (f ? f : "") + " " + std::to_string(tool) + "\n";
}
static std::vector<HomeEntity> ents;
static unsigned entGen = 1;
static HomeLink hl     = HomeLink::Online;
HomeLink homeGet(std::vector<HomeEntity>& o, unsigned& g)
{
    if (g != entGen) {
        o = ents;
        g = entGen;
    }
    return hl;
}
static HomeEntity& ent(const std::string& id)
{
    for (auto& e : ents)
        if (e.entity == id) return e;
    abort();
}
void homeTap(const std::string& id)
{
    log_ += "tap " + id + "\n";
    ent(id).state = homeIsOn(ent(id)) ? "off" : "on";
    entGen++;
}
void homeDim(const std::string& id, int p)
{
    log_ += "dim " + id + " " + std::to_string(p) + "\n";
    ent(id).brightness = p;
    entGen++;
}

static std::function<void()> step;
static void run(int ms)
{
    for (int i = 0; i < ms; i += 10) {
        tick += 10;
        lv_timer_handler();
        if (step) step();
    }
}
static void shot(const char* name)
{
    run(700);
    lv_refr_now(nullptr);
    std::ofstream f(std::string("out/") + name + ".ppm", std::ios::binary);
    f << "P6 320 240 255\n";
    for (uint16_t c : fb) {
        char p[3] = {(char)((c >> 11) * 255 / 31), (char)((c >> 5 & 63) * 255 / 63), (char)((c & 31) * 255 / 31)};
        f.write(p, 3);
    }
}
static void tap(int x, int y, int ms = 80)
{
    finger  = {x, y};
    pressed = true;
    run(ms);
    pressed = false;
    run(150);
}
static void swipe(int x0, int y0, int x1, int y1)
{
    finger  = {x0, y0};
    pressed = true;
    run(40);
    for (int i = 0; i <= 10; i++) {
        finger  = {x0 + (x1 - x0) * i / 10, y0 + (y1 - y0) * i / 10};
        pressed = true;
        run(20);
    }
    pressed = false;
    run(600);
}
static void check(bool ok, const char* what)
{
    if (!ok) shot("FAILED");
    std::cout << (ok ? "ok   " : "FAILED ") << what << "\n";
    if (!ok && !getenv("KEEP_GOING")) exit(1);
}
static bool logged(const char* s)
{
    bool r = log_.find(s) != std::string::npos;
    log_.clear();
    return r;
}

int main(int argc, char** argv)
{
    samples = std::string(argv[1]).substr(0, std::string(argv[1]).rfind('/')) + "/../printer/samples";
    lv_init();
    lv_tick_set_cb([]() { return tick; });
    lv_display_t* d = lv_display_create(320, 240);
    lv_display_set_buffers(d, fb, nullptr, sizeof(fb), LV_DISPLAY_RENDER_MODE_DIRECT);
    lv_display_set_flush_cb(d, [](lv_display_t* d, const lv_area_t*, uint8_t*) { lv_display_flush_ready(d); });
    lv_indev_t* in = lv_indev_create();
    lv_indev_set_type(in, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(in, [](lv_indev_t*, lv_indev_data_t* o) {
        o->point = finger;
        o->state = pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
    });
    lv_obj_t* scr = lv_screen_active();
    if (argc > 1) {
        std::ifstream f(argv[1], std::ios::binary);
        png.assign(std::istreambuf_iterator<char>(f), {});
    }
    if (argc > 2) setLanguage(atoi(argv[2])), cfg.language = atoi(argv[2]);

    if (argc > 4) {  // only previews of the given pictures
        for (int i = 4; i < argc; i++)
            for (bool dark : {false, true}) {
                std::ifstream in(argv[i], std::ios::binary);
                std::string p((std::istreambuf_iterator<char>(in)), {});
                kit::setDark(dark);
                static uint16_t z[ZOOM_W * ZOOM_H];
                if (!decodeZoom((const uint8_t*)p.data(), p.size(), z, kit::BG, dark)) {
                    std::cout << "FAILED " << argv[i] << "\n";
                    return 1;
                }
                std::ofstream o("out/k" + std::to_string(i) + (dark ? "d" : "h") + ".ppm", std::ios::binary);
                o << "P6 " << ZOOM_W << " " << ZOOM_H << " 255\n";
                for (int k = 0; k < ZOOM_W * ZOOM_H; k++) {
                    uint16_t c = z[k];
                    o.put((c >> 11) * 255 / 31).put((c >> 5 & 63) * 255 / 63).put((c & 31) * 255 / 31);
                }
            }
        return 0;
    }
    if (argc > 3) cfg.dark = atoi(argv[3]), kit::setDark(cfg.dark);
    {  // Phrase
        using M  = PhraseView::Mode;
        int done = 0;
        auto q   = [](int n) {
            for (int i = 0; i < n; i++) tap(20, 75);
        };
        {
            PhraseView v(scr, M::Create, [&](bool ok) { done = ok ? 1 : 2; });
            step = [&]() { v.update(); };
            shot("phrase_intro");
            tap(160, 200);
            shot("phrase_new");
            q(3);
            tap(260, 215);
            check(log_.empty(), "phrase too short");
            shot("phrase_short");
            q(6);
            tap(260, 215);
            run(200);
            q(8);
            tap(260, 215);
            run(100);
            check(log_.empty(), "phrases differ");
            q(1);
            tap(260, 215);
            run(200);
            shot("phrase_when");
            tap(160, 100);
            check(logged("create qqqqqqqqq ask"), "phrase created");
            shot("phrase_wait");
            sys::job = sys::PhraseJob::Failed;
            run(200);
            shot("phrase_error");
            tap(160, 190);
            check(logged("create qqqqqqqqq auto"), "second try");
            sys::job = sys::PhraseJob::Done;
            run(200);
            check(done == 1, "phrase done");
            done = 0;
            step = nullptr;
        }
        {
            PhraseView v(scr, M::Unlock, [&](bool ok) { done = ok ? 1 : 2; });
            step = [&]() { v.update(); };
            shot("lock");
            q(2);
            tap(260, 215);
            check(logged("unlock qq"), "unlock");
            sys::job = sys::PhraseJob::Failed;
            run(300);
            shot("lock_wrong");
            tap(35, 25);
            run(200);
            shot("lock_forgot");
            tap(80, 190);
            check(log_.empty(), "No does not erase");
            tap(35, 25);
            run(100);
            tap(240, 190);
            run(200);
            check(logged("erase"), "erased");
            check(!done, "not done yet");
            step = nullptr;
        }
    }
    {  // Menu
        card::now      = {.state = card::State::Ready};
        cfg.hiddenApps = 0;
        int opened = -1;
        MenuView m(scr, 0, [&](int i) { opened = i; });
        step = [&]() { m.update(); };
        for (int i = 0; i < 6; i++) {
            shot(("menu" + std::to_string(i)).c_str());
            check(m.current() == (i < APP_COUNT ? APP_ORDER[i] : APP_COUNT), "menu page");
            swipe(250, 120, 60, 125);
        }
        check(m.current() == 0, "menu runs in a circle");
        check(opened == -1, "swiping opens nothing");
        swipe(60, 120, 250, 125);
        check(m.current() == 5, "menu backwards");
        tap(160, 120);
        check(opened == 5, "tapping opens");
        check(!m.outdated(), "the same card");
        card::now.state = card::State::None;
        run(1100);
        check(m.outdated(), "the card is gone");
        {
            MenuView without(scr, APP_CAMERA, [](int) {});
            step = [&]() { without.update(); };
            for (int app : {int(APP_NOTES), 5, 0, 2, 1, 3}) {
                check(without.current() == app, "no camera without a card");
                swipe(250, 120, 60, 125);
            }
            run(1100);
            check(!without.outdated(), "still no card");
            card::now.state = card::State::Ready;
            run(1100);
            check(without.outdated(), "the card is back");
        }
        step = nullptr;
    }
    // The first row of an app switches the app itself. Scrolls past it, so that the others are at the usual places.
    auto pastSwitch = [scr]() {
        run(300);
        std::function<bool(lv_obj_t*)> scroll = [&](lv_obj_t* o) {
            if (lv_obj_has_flag(o, LV_OBJ_FLAG_SCROLLABLE) && lv_obj_get_scroll_bottom(o) >= 45) {
                lv_obj_scroll_by(o, 0, -45, LV_ANIM_OFF);
                return true;
            }
            for (uint32_t i = 0; i < lv_obj_get_child_count(o); i++) {
                if (scroll(lv_obj_get_child(o, i))) return true;
            }
            return false;
        };
        check(scroll(scr), "past the switch");
    };
    {  // Visibility of the apps
        for (int lang = 0; lang < LANGUAGE_COUNT; lang++) {
            setLanguage(lang);
            SettingsView v(scr, Page::Interface);
            step = [&]() { v.update(); };
            run(200);
            shot(("visible_tiles" + std::to_string(lang)).c_str());
            v.open(Page::Home);
            run(300);
            tap(100, 64);
            run(300);
            check(!cfg.visible(APP_HOME), "app hidden");
            shot(("visible_off" + std::to_string(lang)).c_str());
            tap(100, 64);
            run(300);
            check(cfg.visible(APP_HOME), "app shown again");
            step = nullptr;
        }
        setLanguage(cfg.language);
        const bool rec  = cfg.noteReceive;
        cfg.noteReceive = true;
        {
            SettingsView v(scr, Page::Interface);
            step = [&]() { v.update(); };
            run(300);
            notesAdd({.title = "offen"});
            v.open(Page::Notes);
            run(300);
            tap(100, 64);
            run(300);
            check(!cfg.visible(APP_NOTES) && !cfg.receivesNotes() && cfg.noteReceive, "messages off, receiving off");
            check(notesUnread() == 0, "nothing stays unread");
            shot("visible_messages");
            v.open(Page::Apps);
            run(300);
            shot("visible_without");
            v.open(Page::Notes);
            run(300);
            tap(100, 64);
            run(300);
            check(cfg.receivesNotes(), "receiving on again");
            tap(40, 22);
            run(300);
            shot("visible_tile_3");
            step = nullptr;
        }
        auto walk = [&](int hidden, int start, std::vector<int> want) {
            cfg.hiddenApps = hidden;
            int opened     = -1;
            MenuView m(scr, start, [&](int i) { opened = i; });
            step = [&]() { m.update(); };
            run(100);
            const std::string name = "menu without " + std::to_string(hidden);
            for (int app : want) {
                check(m.current() == app, name.c_str());
                opened = -1;
                tap(160, 120);
                check(opened == app, (name + ", opens").c_str());
                swipe(250, 120, 60, 125);
            }
            shot(("visible_menu" + std::to_string(hidden)).c_str());
            step = nullptr;
        };
        {  // Two pages, the other way round, and back to the start when let go early
            cfg.hiddenApps = 7 | 1 << APP_CAMERA;
            MenuView m(scr, 3, [](int) {});
            step = [&]() { m.update(); };
            run(100);
            for (int app : {5, 3, 5}) {
                swipe(60, 120, 250, 125);
                check(m.current() == app, "two pages backwards");
            }
            swipe(160, 120, 130, 122);
            check(m.current() == 5, "two pages, swipe too short");
            swipe(250, 120, 60, 125);
            check(m.current() == 3, "two pages, forwards again");
            step = nullptr;
        }
        walk(1 << APP_NOTES, 3, {5, 0, 2, 1, 4, 5});
        walk(1 << APP_AI | 1 << APP_HOME | 1 << APP_CAMERA, 0, {1, 3, 5, 1});
        walk(23, 0, {3, 5, 3, 5});
        walk(31, 2, {5, 5});
        cfg.hiddenApps = 1 << APP_NOTES;
        {
            Overlay o([](const Note*) {});
            step = [&]() { o.update(false); };
            run(100);
            notesAdd({.title = "Erinnerung", .text = "Tee"});
            run(200);
            check(notesUnread() == 1, "reminder appears");
            run(61000);
            check(notesUnread() == 0, "not open afterwards");
            notesAdd({.title = "Druck", .kind = NoteKind::PrintDone});
            run(61500);
            check(notesUnread(NoteKind::PrintDone) == 1, "print stays lit");
            step = nullptr;
        }
        notesClear();
        cfg.hiddenApps  = 0;
        cfg.noteReceive = rec;
    }
    {  // Printer
        bool sets = false;
        PrinterView v(scr, [&]() { sets = true; });
        step = [&]() { v.update(); };
        shot("printer_empty");
        tap(160, 190);
        check(sets, "settings from the printer");
        cfg.printerHost = "192.168.1.100";
        pst.link        = Link::PrinterOffline;
        strcpy(pst.linkInfo, "keine Verbindung, WLAN -60 dBm");
        shot("printer_offline");
        const char* json =
            R"({"result":{"status":{"webhooks":{"state":"ready"},"print_stats":{"state":"printing","filename":"Test/Gehaeuse_Deckel_v3_lang_PLA.gcode","total_duration":9660,"print_duration":9000,"info":{"current_layer":142,"total_layer":310}},"display_status":{"progress":0.46},"toolhead":{"extruder":"extruder1"},"extruder":{"temperature":32,"target":0},"extruder1":{"temperature":220.3,"target":220},"extruder2":{"temperature":33,"target":0},"extruder3":{"temperature":34,"target":0},"heater_bed":{"temperature":60,"target":60},"temperature_sensor cavity":{"temperature":31},"motion_report":{"live_velocity":182},"fan":{"speed":0.8},"fan_generic cavity_fan":{"speed":0.3},"led cavity_led":{"color_data":[[0,0,0,1]]},"print_task_config":{"filament_vendor":["Snapmaker","Bambu Lab","NONE","X"],"filament_type":["PLA","PLA","PETG","TPU"],"filament_sub_type":["Matte","Basic","HF","95A"],"filament_color_rgba":["F4F4F4FF","1E7BE0FF","22262BFF","E8590CFF"],"filament_color_multi":[null,{"colors":["1E7BE0","E03131"]}],"filament_exist":[true,true,true,false]},"filament_feed left":{"extruder0":{"channel_state":"load_finish","channel_error":"ok","module_exist":true,"filament_detected":true,"disable_auto":false}}}}})";
        check(parseStatus(json, strlen(json), pst), "status answer");
        FileInfo info;
        info.estimatedTime = 20520;
        applyFileInfo(pst, info);
        shot("drucker0");
        tap(60, 90);
        shot("printer_zoom");
        tap(160, 120);
        swipe(250, 120, 60, 125);
        shot("drucker1");
        swipe(250, 120, 60, 125);
        shot("drucker2");
        tap(60, 180);
        check(log_.empty(), "loading is locked while printing");
        swipe(250, 60, 60, 65);
        shot("drucker3");
        tap(80, 60);
        check(logged("cmd 5"), "light off");
        tap(80, 160);
        check(logged("cmd 2"), "pause");
        shot("printer_toast");
        run(4000);
        tap(240, 160);
        shot("printer_dialog");
        check(log_.empty(), "Stop asks first");
        tap(80, 190);
        run(100);
        check(log_.empty(), "No does not stop");
        tap(240, 160);
        tap(240, 190);
        check(logged("cmd 3"), "Yes stops");
        tap(240, 160);
        pst.job = Job::Complete;
        strcpy(pst.lastFile, pst.filename);
        run(400);
        shot("printer_done3");
        swipe(250, 60, 60, 65);
        shot("printer_done");
        // Other numbers of heads and spools: the pages are rebuilt
        auto machine = [](int heads, int spools) {
            std::string j = R"({"result":{"status":{"print_stats":{"state":"standby"},"toolhead":{"extruder":")" +
                            std::string(heads > 5 ? "extruder5" : "extruder") +
                            R"("},"heater_bed":{"temperature":24,"target":0})";
            for (int i = 0; i < heads; i++)
                j += R"(,"extruder)" + (i ? std::to_string(i) : "") + R"(":{"temperature":)" + std::to_string(25 + i) +
                     R"(,"target":0})";
            auto list = [&](const char* key, auto value) {
                std::string l = std::string("\"") + key + "\":[";
                for (int i = 0; i < spools; i++) l += (i ? "," : "") + std::string(value(i));
                return l + "]";
            };
            if (spools)
                j += R"(,"print_task_config":{)" +
                     list("filament_type", [](int i) { return i % 2 ? "\"PETG\"" : "\"PLA\""; }) + "," +
                     list("filament_exist", [](int) { return "true"; }) + "," +
                     list("filament_color_rgba", [](int i) { return i % 3 ? "\"1E7BE0FF\"" : "\"E8590CFF\""; }) + "}";
            j +=
                R"(,"filament_feed left":{"extruder0":{"channel_state":"wait_insert","channel_error":"ok","module_exist":true,"filament_detected":true}},"filament_feed third":{"extruder5":{"channel_state":"load_finish","channel_error":"ok"}}}}})";
            check(parseStatus(j.c_str(), j.size(), pst), "status answer");
            check(pst.nozzles == std::min(heads, 16) && pst.spools == std::min(spools, 16),
                  "number of heads and spools");
            run(400);
        };
        auto left = []() { swipe(250, 60, 60, 65); };
        auto labels = [&]() {
            std::vector<lv_obj_t*> found;
            lv_obj_tree_walk(
                scr,
                [](lv_obj_t* o, void* u) {
                    if (lv_obj_check_type(o, &lv_label_class)) static_cast<std::vector<lv_obj_t*>*>(u)->push_back(o);
                    return LV_OBJ_TREE_WALK_NEXT;
                },
                &found);
            return found;
        };
        machine(6, 6);  // job, 2x readings, 2x filaments, control
        check(pst.activeNozzle == 5 && pst.filament[5].feed == Feed::Loaded, "sixth head and third feeder");
        left();
        shot("d6_readings1");
        left();
        shot("d6_readings2");
        left();
        shot("d6_spools1");
        log_.clear();
        tap(200, 80);
        tap(160, 180);
        tap(240, 190);
        check(logged("cmd 8  2"), "unload spool 3");
        run(4000);
        left();
        shot("d6_spools2");
        tap(160, 180);
        tap(240, 190);
        check(logged("cmd 8  5"), "second page unloads spool 6");
        run(4000);
        machine(6, 5);
        shot("d65_spools2");  // stays on the second page of the filaments
        machine(1, 0);
        shot("d1_readings");  // no filaments: back to the readings
        left();
        tap(80, 60);
        left();  // control, then job
        shot("d1_job");
        machine(1, 4);
        left();
        left();
        shot("d14_spools");
        log_.clear();
        tap(275, 80);
        tap(160, 180);
        tap(240, 190);
        check(logged("cmd 6"), "spool without a head of its own: no question, the tap hits RFID below");
        run(4000);
        machine(2, 2);
        shot("d2_spools");
        left();
        left();
        left();
        shot("d2_readings");
        machine(20, 20);
        left();
        left();
        left();
        shot("d16");
        machine(0, 0);
        shot("d0");
        pst.link = Link::KlipperNotReady;
        run(400);
        machine(4, 4);
        shot("d4");
        // Other printers than the Snapmaker U1
        std::unique_ptr<PrinterView> other;
        auto show = [&](const char* name, const std::string& choice, int swipes) {
            step = nullptr;
            other.reset();
            loadSample(name, choice);
            other = std::make_unique<PrinterView>(scr, []() {});
            step  = [&]() { other->update(); };
            run(400);
            for (int i = 0; i < swipes; i++) {
                left();
                shot((std::string("k_") + name + (choice.empty() ? "" : "_own") + std::to_string(i + 1)).c_str());
            }
        };
        show("minimal", "", 2);
        check(pst.spools == 0 && pst.values == 2, "minimal printer");
        show("enclosed", "", 1);
        // Pages of the user: keys first, a page only with readings, macros instead of two of the keys
        show("enclosed",
             R"({"p":[["a",["light","",3],["gcode_macro PARK_HEAD","",53],"","stop"],["j",["bme280 enclosure","humidity","p","Humidity"],"speed",["heater_bed","temperature","t"],"","end"],["r",["bme280 enclosure","humidity","p","Humidity"],["heater_bed","temperature","t"],1,1,1,"","","",2,1],["h","","extruder","","","","",1],["f"]]})",
             4);
        pst.job           = Job::Standby;
        for (int i = 0; i < 4; i++) swipe(60, 230, 250, 232);
        run(400);
        shot("k_enclosed_own0");
        log_.clear();
        tap(240, 70);
        check(log_.empty(), "a macro asks first");
        shot("k_macro");
        tap(240, 190);
        check(logged("cmd 9  0"), "macro");
        run(4000);
        pst.job = Job::Printing;
        run(400);
        log_.clear();
        tap(240, 70);
        tap(240, 190);
        check(!logged("cmd 9"), "no macro while printing");
        run(4000);
        show("named_fans", "", 2);
        log_.clear();
        tap(80, 60);
        check(logged("cmd 5"), "light of another printer");
        show("toolchanger", "", 4);
        show("happy_hare", "", 3);
        log_.clear();
        tap(80, 80);
        tap(160, 180);
        run(200);
        check(log_.empty(), "without commands for the feeder a tap does nothing");
        show("afc", "", 2);
        // From 1 to 16 heads and spools, each time with a heated chamber and the speed
        for (int n = 1; n <= 16; n++) {
            step = nullptr;
            other.reset();
            std::vector<std::string> objects = {"heater_bed", "heater_generic chamber", "motion_report", "fan"};
            std::string j = R"({"result":{"status":{"print_stats":{"state":"printing"},"heater_bed":{"temperature":60,"target":60},)"
                            R"("heater_generic chamber":{"temperature":48,"target":50},"motion_report":{"live_velocity":182.4},"fan":{"speed":1})";
            for (int i = 0; i < n; i++) {
                const std::string head = "extruder" + (i ? std::to_string(i) : ""), tool = "gcode_macro T" + std::to_string(i);
                objects.push_back(head);
                objects.push_back(tool);
                j += ",\"" + head + R"(":{"temperature":210,"target":210},")" + tool + R"(":{"color":"1E7BE0"})";
            }
            j += "}}}";
            check(parseStatus(j.data(), j.size(), detectLayout(objects), pst), "status answer");
            other = std::make_unique<PrinterView>(scr, []() {});
            step  = [&]() { other->update(); };
            run(400);
            int heads = 0, chambers = 0, speeds = 0;
            for (lv_obj_t* o : labels()) {
                const std::string t = lv_label_get_text(o);
                heads += t == "210°";
                chambers += t == "48°";
                speeds += t == "182";
            }
            const std::string name = std::to_string(n) + " heads and spools";
            check(pst.nozzles == n && pst.spools == n && heads == n, name.c_str());
            check(chambers == (n + 3) / 4 && speeds == 1, (name + ": chamber on every page of the heads, speed once").c_str());
            if (n == 1 || n == 16) {
                shot(("heads" + std::to_string(n) + "_job").c_str());
                for (int i = 0; i < (n + 3) / 4; i++) left();
                shot(("heads" + std::to_string(n) + "_last").c_str());
                left();
                shot(("heads" + std::to_string(n) + "_spools").c_str());
            }
        }
        step = nullptr;
    }
    {  // Home Assistant
        ents             = {{"light.buero", "Licht Büro", "on", "", "", 70, true},
                            {"light.flur", "Licht Flur", "off"},
                            {"switch.drucker", "Steckdose Drucker lang", "on"},
                            {"sensor.temp", "Temperatur Büro", "21.43", "°C"},
                            {"scene.abend", "Szene Feierabend", "2026-12-24T18:00:00"},
                            {"binary_sensor.k", "Fenster Küche", "on", "", "window"}};
        ents[1].dimmable = true;
        cfg.haPages      = "[0]";  // only the list
        HomeView v(scr, []() {});
        step = [&]() { v.update(); };
        shot("home0");
        tap(80, 152);
        check(logged("tap switch.drucker"), "switch a device");
        tap(240, 203);
        check(log_.empty(), "a sensor does not switch");
        tap(80, 50, 700);
        check(log_.empty(), "a long press does not switch");
        shot("home_dimmer");
        swipe(200, 160, 100, 160);
        check(logged("dim light.buero"), "dimmer sends");
        log_.clear();
        tap(160, 95);
        shot("home_number");
        tap(264, 121);
        tap(56, 167);
        tap(264, 213);
        run(500);
        check(logged("dim light.buero 67"), "dimmer as a number");
        shot("home_number2");
        tap(30, 17);
        run(200);
        check(log_.empty(), "the arrow closes the dimmer");
        swipe(160, 200, 160, 60);
        shot("home1");
        check(log_.empty(), "dragging does not switch");
        tap(80, 160);
        check(logged("tap scene.abend"), "scene further down");
        hl = HomeLink::AuthFailed;
        shot("home_auth");
        hl   = HomeLink::Online;
        step = nullptr;
    }
    {  // Home Assistant by room, sorted by the same code as on the device. An invented house.
        const char* rooms[][2] = {{"2. OG", "Flur OG"},
                                  {"2. OG", "Atelier"},
                                  {"2. OG", "Bad oben"},
                                  {"2. OG", "Büro"},
                                  {"2. OG", "Schlafzimmer"},
                                  {"1. OG", "Essen"},
                                  {"1. OG", "Küche"},
                                  {"1. OG", "Leseecke"},
                                  {"1. OG", "Balkon"},
                                  {"1. OG", "Wohnen"},
                                  {"Außenbereich", "Garten"},
                                  {"EG", "Eingang"},
                                  {"EG", "Flur"},
                                  {"EG", "Gästezimmer"},
                                  {"EG", "Garage"},
                                  {"EG", "Gästebad"},
                                  {"EG", "Haustechnik"},
                                  {"EG", "Waschküche"},
                                  {"EG", "Schlafzimmer im Dachgeschoss"}};
        JsonDocument d;
        ents  = {{"scene.abend", "Feierabend", "2026-12-24T18:00:00"}};
        int n = 0;
        for (auto& r : rooms) {
            JsonArray a = d.add<JsonArray>();
            a.add(r[0]);
            a.add(r[1]);
            JsonArray e = a.add<JsonArray>();
            a.add<JsonArray>();
            const std::string k = "light.r" + std::to_string(n);
            e.add(k);
            ents.push_back({k, "Licht " + std::string(r[1]), n % 4 ? "off" : "on"});
            if (n == 6)
                for (int i = 0; i < 5; i++) {
                    std::string x = "switch.k" + std::to_string(i);
                    e.add(x);
                    ents.push_back({x, "Schalter " + std::to_string(i), "off"});
                }
            if (n % 3 == 0) {
                std::string x = "sensor.t" + std::to_string(n);
                e.add(x);
                ents.push_back({x, "Temperatur", "21.43", "°C", "temperature"});
            }
            if (n == 14) {
                a[3].add("cover.tor");
                ents.push_back({"cover.tor", "Garagentor", "closed", "", "garage"});
            }
            n++;
        }
        std::string text;
        serializeJson(d, text);
        JsonDocument t;
        t.set(text);
        std::vector<HomeArea> areas;
        check(parseAreas(t.as<JsonVariantConst>(), areas) && areas.size() == 19, "read the rooms as text");
        applyAreas({}, ents);
        entGen++;
        HomeView v(scr, []() {});
        step = [&]() { v.update(); };
        shot("room_without");
        applyAreas(areas, ents);
        entGen++;
        check(ents[0].entity == "light.r0" && ents[0].floor == "2. OG" && ents.back().entity == "scene.abend" &&
                  ents.back().room.empty(),
              "sorted by rooms");
        shot("raum0");
        for (int i = 1; i < 7; i++) {
            swipe(160, 200, 160, 40);
            shot(("room" + std::to_string(i)).c_str());
        }
        check(log_.empty(), "dragging switches nothing");
        // view, content, pager, page, list
        auto roomList  = [&]() {
            lv_obj_t* page = lv_obj_get_child(lv_obj_get_child(lv_obj_get_child(lv_obj_get_child(scr, -1), 0), 0), 0);
            return lv_obj_get_child(page, -1);
        };
        lv_obj_t* list = roomList();
        auto to        = [&](int y) {
            lv_obj_scroll_to_y(list, y, LV_ANIM_OFF);
            run(100);
        };
        // 2. OG: 23 + 5 rows, 1. OG: Essen, Küche
        to(23 + 5 * 51 + 8 + 23);
        run(100);
        shot("room_before");
        tap(240, 28 + 51 + 20);
        check(log_.empty(), "opening a room switches nothing");
        shot("room_kitchen");
        tap(80, 60);
        check(logged("tap light.r6"), "switch a device in the room");
        shot("room_kitchen_switched");
        swipe(160, 200, 160, 60);
        shot("room_kitchen2");
        tap(40, 18);
        shot("room_back");
        check(lv_obj_get_scroll_y(roomList()) ==
                  23 + 5 * 51 + 8 + 23,
              "the overview is at the same place");
        list = roomList();
        to(23 + 5 * 51 + 31 + 5 * 51 + 31 + 51 + 31 + 3 * 51);
        shot("room_ground");
        tap(240, 50);
        shot("room_garage");
        tap(240, 110);
        check(log_.empty(), "the gate asks first");
        shot("room_gate");
        run(3500);
        tap(240, 110);
        check(log_.empty(), "the question expires");
        tap(240, 110);
        check(logged("tap cover.tor"), "gate after the second tap");
        tap(40, 18);
        run(300);

        // The same house with the suggested pages
        cfg.haPages.clear();
        entGen++;
        run(300);
        for (size_t i = 0; i < ents.size(); i++) ents[i].number = i + 1;
        auto pages = homePages("", ents);
        check(pages.size() == MAX_HOME_PAGES && pages.back().list && pages[0].title.empty() && pages[0].tile[0] == 0 &&
                  ents[pages[0].tile[1]].entity == "light.r1" && pages[1].title == "Flur OG" && pages[1].tile[2] == -1,
              "favorites, one page per room, list");
        shot("ha_favorites");
        tap(80, 56);
        check(logged("tap light.r0"), "a tile switches");
        ent("light.r1").dimmable = true;
        ent("light.r1").brightness = 40;
        ent("light.r1").state = "on";
        ent("light.r2").name = "Wandleuchte neben dem großen Spiegel";
        entGen++;
        shot("ha_favorites2");
        tap(240, 56, 700);
        check(log_.empty(), "a long press on a tile does not switch");
        shot("ha_dimmer");
        tap(30, 17);
        run(200);
        swipe(260, 120, 60, 120);
        shot("ha_room");
        check(log_.empty(), "swiping switches nothing");
        swipe(60, 120, 260, 120);
        swipe(60, 120, 260, 120);
        shot("ha_list");
        tap(100, 80);
        run(200);
        shot("ha_list_room");
        swipe(260, 120, 60, 120);
        check(log_.empty(), "swiping away from the list switches nothing");

        // Pages of the user: a gate, an empty place, a device that is gone
        const int gate = ent("cover.tor").number, scene = ent("scene.abend").number;
        cfg.haPages = "[[\"Mein Haus\"," + std::to_string(gate) + ",0," + std::to_string(scene) + ",99],[\"\",99],[\"\"," +
                      std::to_string(scene) + "],0,0]";
        entGen++;
        pages = homePages(cfg.haPages, ents);
        check(pages.size() == 3 && pages[0].title == "Mein Haus" && pages[0].tile[1] == -1 && pages[0].tile[3] == -1 &&
                  pages[1].noRoom && pages[2].list,
              "pages of the user");
        run(500);
        shot("ha_own");
        tap(80, 56);
        check(log_.empty(), "the gate asks on a tile, too");
        shot("ha_own_gate");
        tap(80, 56);
        check(logged("tap cover.tor"), "gate after the second tap on the tile");
        tap(80, 115);
        check(logged("tap scene.abend"), "scene on a tile");

        // Tiles with icons, off, on, a sensor and a long name
        auto with = [&](const char* id, int icon) { return "," + std::to_string(ent(id).number + icon * HOME_ICON); };
        cfg.haPages = "[[\"Icons\"" + with("light.r0", 1) + with("light.r1", 2) + with("light.r2", 3) + with("cover.tor", 26) +
                      with("scene.abend", 53) + with("light.r2", 0) + "]]";
        entGen++;
        pages = homePages(cfg.haPages, ents);
        check(pages[0].icon[0] == 1 && pages[0].icon[4] == 53 && pages[0].icon[5] == 0 && pages[0].tile[2] == pages[0].tile[5], "icons of the tiles");
        run(500);
        shot("ha_icons");

        // Captions of the user, short, long and on a page without an icon
        auto captioned = [&](const char* id, int icon, const char* text) {
            return ",[" + std::to_string(ent(id).number + icon * HOME_ICON) + ",\"" + text + "\"]";
        };
        cfg.haPages = "[[\"Namen\"" + captioned("light.r0", 1, "Leselampe") + captioned("light.r1", 0, "Lampe über dem Schreibtisch") +
                      with("light.r2", 3) + captioned("cover.tor", 26, "Einfahrt") + "]]";
        entGen++;
        pages = homePages(cfg.haPages, ents);
        check(pages[0].caption[0] == "Leselampe" && pages[0].icon[0] == 1 && pages[0].caption[2].empty() && pages[0].tile[3] >= 0,
              "captions of the tiles");
        run(500);
        shot("ha_captions");

        // Every layout: devices with and without icon, a long name, a sensor
        cfg.haPages = "[0";
        for (int layout = 1; layout < static_cast<int>(std::size(HOME_LAYOUTS)); layout++) {
            const std::string all[] = {with("light.r0", 1), captioned("light.r1", 2, "Lampe über dem großen Schreibtisch"), with("cover.tor", 26), with("light.r2", 0)};
            cfg.haPages += ",[[\"\"," + std::to_string(layout) + "]";
            for (int k = 0; k < HOME_LAYOUTS[layout].tiles; k++) cfg.haPages += all[k];
            cfg.haPages += "]";
        }
        cfg.haPages += "]";
        entGen++;
        pages = homePages(cfg.haPages, ents);
        check(pages.size() == std::size(HOME_LAYOUTS) && pages[1].layout == 1 && pages[1].tile[1] == -1 && pages[6].layout == 6 && pages[6].tile[3] >= 0,
              "layouts of the pages");
        run(500);
        for (int i = 0; i < 7; i++) swipe(60, 120, 260, 120);
        for (int layout = 1; layout < static_cast<int>(std::size(HOME_LAYOUTS)); layout++) {
            swipe(260, 120, 60, 120);
            shot(("ha_layout_" + std::to_string(layout)).c_str());
            log_.clear();
            for (int k = 0; k < HOME_LAYOUTS[layout].tiles; k++) {
                const HomeCell& c = HOME_LAYOUTS[layout].cell[k];
                tap(c.x + c.w - 12, c.y + c.h - 12);
                static const char* const TAPPED[] = {"tap light.r0", "tap light.r1", nullptr, "tap light.r2"};
                check(TAPPED[k] ? logged(TAPPED[k]) : log_.empty(), "a tile of the layout");
            }
            run(3500);
        }

        auto numbers = [](const char* in, const std::vector<int>& map, bool ok, const char* out) {
            JsonDocument doc;
            deserializeJson(doc, in);
            std::string text;
            return renumberHomePages(doc.as<JsonVariantConst>(), map, text) == ok && (!ok || text == out);
        };
        check(numbers(R"([["A",1,2,3,0],0,["",3]])", {5, 0, 7}, true, R"([["A",5,0,7],0,["",7]])"), "devices get new numbers");
        check(numbers(R"([["A",12001,5002,68003]])", {5, 0, 7}, true, R"([["A",12005,0,68007]])") && numbers(R"([["A",69001]])", {1}, false, ""),
              "the icon stays with its device");
        check(numbers(R"([["A",[1,"x \"y\""],[1002,"gone"],[2003,"z"],[1,""]]])", {5, 0, 7}, true, R"([["A",[5,"x \"y\""],0,[2007,"z"],5]])"),
              "the caption stays with its device");
        check(numbers(R"([[["A",4],1,2,3],[["B",0],1]])", {5, 0, 7}, true, R"([[["A",4],5,0,7],["B",5]])"), "the layout stays with its page");
        check(numbers(R"([[["A",1],1,1]])", {1}, false, "") && numbers(R"([[["A",7],1]])", {1}, false, "") &&
                  numbers(R"([[["A",-1],1]])", {1}, false, "") && numbers(R"([[["A"],1]])", {1}, false, "") &&
                  numbers(R"([[["A",1,1],1]])", {1}, false, "") && numbers(R"([[[1,1],1]])", {1}, false, "") &&
                  numbers(R"([[["A","1"],1]])", {1}, false, ""),
              "invalid layouts are refused");
        check(numbers(R"([["A",[1]]])", {1}, false, "") && numbers(R"([["A",[1,2]]])", {1}, false, "") &&
                  numbers(R"([["A",[1,"a\nb"]]])", {1}, false, "") && numbers(R"([["A",[9,"a"]]])", {1}, false, ""),
              "invalid captions are refused");
        check(numbers("[]", {}, true, "") && numbers("null", {}, true, "") && numbers("{}", {}, false, "") &&
                  numbers(R"([["A",2]])", {1}, false, "") && numbers(R"([["A",-1]])", {1}, false, "") &&
                  numbers(R"([[1,1]])", {1}, false, "") && numbers(R"([["A",0,0,0,0,0,0,1]])", {1}, false, "") &&
                  numbers(R"([["A\n"]])", {}, false, "") && numbers("[1]", {1}, false, "") &&
                  numbers("[0,0,0,0,0,0,0,0,0,0,0,0,0]", {}, false, ""),
              "invalid pages are refused");
        const auto few = homePages("", {ents.begin(), ents.begin() + 4});
        check(few.size() == 2 && few[0].tile[3] == 3 && few[1].list && homePages("", {}).size() == 1, "few devices fit on one page");
        cfg.haPages.clear();
        step = nullptr;
    }
    {  // Settings
        cfg.haToken = "eyJhbGciOiJIUzI1NiJ9.abcd91c2";
        cfg.haUrl   = "http://homeassistant.local:8123";
        cfg.haDevices = DeviceIds::List(8);
        SettingsView v(scr);
        step = [&]() { v.update(); };
        shot("set0");
        tap(100, 60);
        run(200);
        shot("settings_apps");
        tap(40, 20);
        run(200);
        tap(100, 130);
        run(200);
        shot("settings_interface");
        tap(40, 20);
        run(200);
        tap(100, 200);
        run(200);
        shot("settings_system");
        tap(230, 212);
        run(300);
        shot("settings_version");
        swipe(160, 200, 160, 90);
        shot("settings_version2");
        swipe(160, 200, 160, 90);
        run(800);
        tap(160, 140);
        run(400);
        shot("settings_license");
        for (int i = 0; i < 6; i++) swipe(160, 220, 160, 50);
        shot("settings_license2");
        tap(40, 20);
        run(400);
        shot("settings_version3");
        tap(40, 20);
        run(300);
        tap(80, 161);
        run(300);
        shot("settings_reset");
        tap(40, 20);
        run(300);
        shot("settings_system2");
        tap(40, 20);
        run(300);
        shot("settings_main");
        const std::pair<Page, const char*> pages[] = {
            {Page::Wifi, "settings_wifi"},       {Page::Printer, "settings_printer"},
            {Page::Ai, "settings_ai"},           {Page::Home, "settings_home"},
            {Page::Display, "settings_display"}, {Page::Language, "settings_language"},
            {Page::Time, "settings_time"},       {Page::TimeZone, "settings_zone"},
            {Page::Clock, "settings_clock"},     {Page::Security, "settings_security"},
            {Page::Phrase, "settings_phrase"},   {Page::Version, "settings_power"},
            {Page::Qr, "settings_qr"},           {Page::PrinterAddress, "settings_ip"},
            {Page::HomeKey, "settings_hakey"}};
        for (auto& [p, n] : pages) {
            v.open(p);
            shot(n);
        }
        cfg.openaiKey = "sk-proj-abcdefghijk7f3A";
        v.open(Page::Ai);
        shot("settings_ai_gpt");
        v.open(Page::AiModel);
        shot("settings_model");
        v.open(Page::AiSearch);
        shot("settings_search");
        tap(100, 64);
        run(200);
        check(cfg.openaiSearch.empty(), "search off");
        v.open(Page::AiSearch);
        run(300);
        tap(100, 154);
        run(200);
        check(cfg.openaiSearch == "gpt-6.1-terra", "search model");
        shot("settings_ai_search");
        cfg.openaiSearch = "gpt-6-luna";
        v.open(Page::AiLanguage);
        shot("settings_ai_language");
        tap(100, 64);
        run(200);
        check(cfg.aiLanguage == 0 && cfg.spokenLanguage() == 0, "spoken language");
        v.open(Page::AiWake);
        shot("settings_wake");
        tap(100, 199);
        check(cfg.wakeLevel == 2, "sensitivity");
        tap(100, 154);
        run(200);
        check(cfg.wakeWord == WAKE_OFF, "wake word off");
        shot("settings_wake_off");
        tap(100, 64);
        cfg.wakeLevel = 1;
        v.open(Page::AiMotion);
        shot("settings_idle");
        tap(100, 64);
        run(200);
        check(cfg.idleMotion == 0, "movement never");
        swipe(160, 200, 160, 90);
        shot("settings_ai_bottom");
        cfg.idleMotion = 2;
        v.open(Page::Notes);
        run(300);
        tap(100, 109);
        check(cfg.noteReceive && cfg.noteKey == "newkey", "receiving on");
        run(500);
        tap(100, 154);
        check(!cfg.noteTone, "tone off");
        run(500);
        tap(100, 199);  // the volume only shows with the tone
        check(!cfg.noteLeds, "LEDs off");
        run(500);
        swipe(160, 200, 160, 110);
        shot("settings_messages2");
        shot("settings_messages0");
        swipe(160, 200, 160, 90);
        shot("settings_messages1");
        cfg.noteMove = true;
        check(cfg.noteMove, "base position for a message");
        shot("settings_messages");
        cfg.noteReceive = cfg.noteTone = true;
        v.open(Page::Notes);
        pastSwitch();
        log_.clear();
        tap(140, 154);
        check(cfg.noteVolume < 30 && cfg.systemVolume == 70 && sys::vol == 60, "message tone quieter");
        check(logged("sample "), "sample");
        tap(210, 154);
        check(cfg.noteVolume > 60, "message tone louder");
        shot("settings_messages_tone");
        v.open(Page::Interface);
        run(300);
        shot("settings_interface2");
        tap(230, 212);
        run(300);
        shot("settings_sounds");
        tap(100, 64);
        check(!cfg.systemSounds, "system sounds off");
        run(500);
        shot("settings_sounds_off");
        tap(100, 64);
        run(500);
        log_.clear();
        tap(150, 109);
        check(cfg.systemVolume < 40 && sys::vol == 60, "system sounds quieter");
        tap(228, 109);
        int laut = cfg.systemVolume;
        check(laut > 80, "system sounds louder again");
        swipe(3, 109, 200, 109);
        check(cfg.systemVolume == laut, "a swipe from the edge changes nothing");
        cfg.systemSounds = true;
        v.open(Page::Interface);
        run(300);
        v.open(Page::Ai);
        pastSwitch();
        log_.clear();
        tap(150, 199);
        check(sys::vol < 40, "voice quieter");
        check(logged("vol\nsample"), "sample of the voice");
        v.open(Page::Ai);
        pastSwitch();
        swipe(160, 200, 160, 140);
        shot("settings_ai_mic");
        tap(60, 107);
        check(cfg.micLevel == 2, "microphone high");
        shot("settings_ai_voice");
        cfg.micLevel = 1;
        v.open(Page::Position);
        run(300);
        shot("settings_position");
        tap(170, 135);
        check(sys::hy == 87 && sys::hp == 263, "right");
        tap(39, 135);
        check(sys::hy == 137, "left");
        tap(106, 76);
        check(sys::hp == 313, "up");
        tap(106, 194);
        check(sys::hp == 263, "down");
        tap(106, 194, 6000);
        check(sys::hp == HEAD_PITCH_MIN, "lower limit");
        tap(106, 135);
        check(sys::hy == 0 && sys::hp == 100, "reset");
        check(cfg.baseYaw == 0 && cfg.basePitch == 100, "not saved yet");
        tap(170, 135);
        tap(262, 195);
        check(cfg.baseYaw == -50 && cfg.basePitch == 100, "saved");
        shot("settings_position2");
        run(3000);
        // Entering numbers
        auto z = [](const char* t) {
            for (; *t; t++) {
                int d = *t == '0' ? 10 : *t - '1';
                tap(d == 10 ? 160 : 56 + d % 3 * 104, d == 10 ? 213 : 75 + d / 3 * 46);
            }
        };
        auto zeit = [](const char* t) {
            for (; *t; t++) {
                if (*t == 'm')
                    tap(277, 121);
                else if (*t == 'n')
                    tap(277, 167);
                else {
                    int d = *t == '0' ? 10 : *t - '1';
                    tap(d == 10 ? 43 : 43 + d % 3 * 78, d == 10 ? 213 : 75 + d / 3 * 46);
                }
            }
        };
        v.open(Page::Ai);
        pastSwitch();
        tap(280, 199);
        shot("number_percent");
        z("101");
        check(sys::vol != 101, "not accepted");
        shot("number_101");
        z("5");
        tap(264, 213);
        run(200);
        shot("number_after");
        check(sys::vol <= 100 && sys::vol >= VOLUME_MIN, "allowed");
        v.open(Page::Ai);
        pastSwitch();
        tap(280, 199);
        z("42");
        tap(264, 213);
        run(200);
        check(sys::vol == 42, "42 percent");
        tap(280, 199);
        z("5");
        int v0 = sys::vol;
        tap(264, 213);
        run(200);
        check(sys::vol == v0, "too small: OK is locked");
        shot("number_small");
        tap(36, 26);
        run(200);
        check(sys::vol == v0, "back without a change");
        v.open(Page::Display);
        pastSwitch();
        tap(280, 154);
        run(100);
        shot("number_time");
        zeit("90");
        tap(200, 213);
        run(200);
        check(cfg.dimAfter == 90, "90 seconds");
        tap(280, 154);
        zeit("2m30");
        shot("number_time2");
        tap(200, 213);
        run(200);
        check(cfg.dimAfter == 150, "2 min 30 s");
        tap(280, 154);
        zeit("5");
        tap(200, 213);
        run(200);
        check(cfg.dimAfter == 150, "5 s is locked");
        tap(36, 26);
        run(200);
        tap(280, 154);
        zeit("n");
        tap(200, 213);
        run(200);
        check(cfg.dimAfter == WAIT_NEVER, "never");
        shot("number_never");
        cfg.dimAfter = 60;
        check(validWait(DIM_STEPS, 2) == 60 && validWait(OFF_STEPS, 6) == WAIT_NEVER &&
                  validWait(DIM_STEPS, 90) == 90 && validWait(DIM_STEPS, -1) == WAIT_NEVER &&
                  validWait(DIM_STEPS, 99999) == WAIT_MAX,
              "old values converted");
        v.open(Page::Position);
        run(300);
        shot("pos_readings");
        tap(262, 75);
        shot("number_rotation");
        tap(160, 75);
        tap(56, 75);
        tap(160, 213);
        tap(43, 213);
        run(100);
        shot("number_rotation2");
        tap(277, 213);
        run(300);
        check(sys::hy == 200 || sys::hy == 210 || sys::hy == 20,
              ("rotation as a number " + std::to_string(sys::hy)).c_str());
        shot("pos_readings2");
        v.open(Page::Printer);
        swipe(160, 200, 160, 90);
        shot("settings_printer_bottom");
        v.open(Page::Main);
        shot("settings_main_messages");
        // Wi-Fi with a password from the keyboard
        v.open(Page::Wifi);
        run(500);
        tap(100, 108);
        run(300);
        shot("keyboard");
        tap(20, 175);
        tap(20, 75);  // shift, Q
        for (int i = 0; i < 7; i++) tap(50, 75);
        shot("keyboard2");
        tap(40, 215);
        shot("keyboard3");
        tap(40, 215);
        shot("keyboard4");
        tap(260, 215);
        run(300);
        check(logged("wifi Werkstatt mit einem sehr langen Namen/Qwwwwwww"), "Wi-Fi password typed");
        shot("wifi_connecting");
        sys::ws = sys::WifiState::Failed;
        run(600);
        shot("wifi_error");
        sys::ws = sys::WifiState::Connected;
        v.open(Page::PrinterAddress);
        run(300);
        for (int i = 0; i < 20; i++) tap(280, 75);
        tap(40, 75);
        tap(40, 215);
        tap(280, 125);
        tap(40, 215);
        tap(280, 125);
        tap(40, 215);
        tap(280, 125);
        tap(120, 75);
        shot("ip2");
        tap(200, 215);
        run(200);
        check(cfg.printerHost == "10.0.0.2" && cfg.printerPort == 7125, ("Drucker-Adresse " + cfg.printerHost).c_str());
        v.open(Page::Display);
        run(300);
        {
            bool d = cfg.dark;
            tap(160, 64);
            run(300);
            shot("settings_design_other");
            check(cfg.dark != d && kit::dark() == cfg.dark, "switch the design");
            tap(160, 64);
            run(300);
            check(cfg.dark == d, "design back");
        }
        v.open(Page::Display);
        pastSwitch();
        int before = cfg.dimAfter;
        tap(60, 154);
        check(cfg.dimAfter == nextStep(DIM_STEPS, before), "next step");
        v.open(Page::Ai);
        pastSwitch();
        swipe(160, 200, 160, 60);
        shot("settings_ai_dim");
        tap(60, 80);
        check(cfg.dims(APP_AI), "dim the assistant");
        v.open(Page::Display);
        run(300);
        swipe(220, 110, 170, 110);
        check(cfg.bright < 75, "brightness slider");
        v.open(Page::AiKey);
        run(300);
        shot("settings_key");
        tap(100, 200);
        shot("settings_key_erase");
        tap(240, 190);
        check(cfg.openaiKey.empty(), "key deleted");
        v.open(Page::Qr);
        run(300);
        shot("settings_qr_saved_between");
        log_.clear();
        lv_tick_inc(9 * 60 * 1000);
        run(500);
        sys::saves++;
        run(500);
        lv_tick_inc(9 * 60 * 1000);
        run(500);
        check(!logged("setupStop"), "saving in between starts the 10 minutes again");
        const Config seen = cfg;
        const int nowIn   = currentLanguage();
        cfg.language      = (nowIn + 1) % LANGUAGE_COUNT;
        cfg.baseYaw       = 400;
        cfg.dark          = !cfg.dark;
        sys::saves++;
        run(500);
        check(currentLanguage() == cfg.language && kit::dark() == cfg.dark && sys::hy == 400 && !logged("setupStop"),
              "changes from the setup page show at once");
        cfg = seen;
        sys::saves++;
        run(500);
        setLanguage(nowIn);
        sys::gen++;
        run(500);
        check(logged("setupStop"), "QR page ends after saving");
        shot("settings_saved");
        v.open(Page::Security);
        run(300);
        tap(160, 64);
        run(300);
        shot("settings_phrase_auto");
        check(sys::asks, "switching the question off needs the phrase");
        for (int i = 0; i < 9; i++) tap(20, 75);
        tap(260, 215);
        run(200);
        check(logged("never qqqqqqqqq"), "question off with the phrase");
        sys::job  = sys::PhraseJob::Done;
        sys::asks = false;
        run(500);
        shot("settings_phrase_auto2");
        sys::job = sys::PhraseJob::Idle;
        run(300);
        tap(160, 64);
        check(sys::asks, "question on again");
        run(500);
        tap(160, 108);
        run(300);
        for (const char* what : {"old", "new", "again"}) {
            (void)what;
            for (int i = 0; i < 9; i++) tap(20, 75);
            tap(260, 215);
            run(200);
        }
        check(logged("change qqqqqqqqq/qqqqqqqqq"), "change the phrase");
        sys::job = sys::PhraseJob::Done;
        run(500);
        shot("settings_phrase_new");
        v.open(Page::Reset);
        run(300);
        tap(160, 155);
        run(200);
        shot("settings_erase");
        tap(240, 190);
        check(logged("erase\nrestart"), "erase everything");
        run(300);
        v.open(Page::Reset);
        run(300);
        tap(100, 109);
        tap(240, 190);
        check(logged("restart"), "reboot after the question");
        {  // Calibrating the servos
            sys::calibrated = false;
            v.open(Page::System);
            run(300);
            shot("settings_system_servos");
            v.open(Page::Position);
            run(300);
            check(sys::headLoose, "without zero positions the base position leads to the calibration, motors off");
            sys::servosAnswer = false;
            run(500);
            shot("servos_silent");
            tap(160, 204);
            check(!sys::calibrated, "no answer, nothing is stored");
            sys::servosAnswer = true;
            sys::rawPitch     = 700;
            run(500);
            tap(160, 204);
            shot("servos_far");
            check(!sys::calibrated, "far from the usual position: ask first");
            tap(80, 190);
            check(!sys::calibrated && sys::headLoose, "no: nothing is stored");
            tap(160, 204);
            tap(240, 190);
            check(sys::calibrated && sys::zeroYaw == 455 && sys::zeroPitch == 700, "yes: stored");
            check(!sys::headLoose && sys::hy == HEAD_RESET_YAW && sys::hp == HEAD_RESET_PITCH, "the head moves to the front");
            tap(80, 204);
            check(sys::headLoose, "again");
            sys::rawPitch = 612;
            run(400);
            tap(160, 204);
            check(sys::zeroPitch == 612 && !sys::headLoose, "usual position: stored without a question");
            tap(240, 204);
            run(300);
            shot("settings_system_servos2");
            v.open(Page::Servos);
            run(300);
            check(sys::headLoose, "open");
            v.open(Page::System);
            run(300);
            check(!sys::headLoose, "motors work again after leaving");
        }
        {
            int chosen = -1;
            LanguageView languages(lv_screen_active(), [&](int i) { chosen = i; });
            shot("first_language");
            tap(236, 139);
            check(chosen == 3, "language of a new device");
        }
        {  // Memory
            using card::State;
            v.open(Page::Storage);
            run(300);
            shot("storage_none");
            card::now = {.state = State::Unreadable, .formatFailed = true};
            run(500);
            swipe(160, 200, 160, 60);
            shot("storage_unreadable");
            card::now = {.state = State::Ready, .total = 31902400512ull, .used = 1503238553};
            v.open(Page::Storage);
            run(500);
            for (int i = 0; i < 3; i++) swipe(160, 210, 160, 60);
            shot("storage_ready");
            tap(160, 150);
            shot("storage_ask");
            tap(80, 190);
            check(card::now.state == State::Ready, "no");
            tap(160, 150);
            tap(240, 190);
            check(logged("format"), "format after the question");
            run(500);
            shot("storage_formatting");
            // The messages on the card
            card::now       = {.state = State::None};
            const Config was = cfg;
            cfg.noteReceive = cfg.noteTone = true;
            cfg.hiddenApps  = 0;
            v.open(Page::Notes);
            run(300);
            swipe(160, 200, 160, 170);
            shot("notes_card_missing");
            tap(270, 218);
            shot("notes_card_missing2");
            check(!cfg.noteOnCard, "not without a card");
            card::now = {.state = State::Ready, .total = 31902400512ull, .used = 0};
            run(2500);
            tap(270, 218);
            run(500);
            check(cfg.noteOnCard, "on");
            shot("notes_card_on");
            tap(270, 218);
            shot("notes_card_ask");
            tap(80, 190);
            check(cfg.noteOnCard, "stays on");
            tap(270, 218);
            tap(240, 190);
            check(!cfg.noteOnCard, "off after the question");
            run(500);
            cfg = was;
        }
        {  // Camera, switched on only with a card
            const Config was = cfg;
            check(cfg.cameraShoot == SHOOT_BY_DISPLAY && cfg.cameraTimer == TIMER_BY_STROKE, "usual triggers");
            cfg.cameraShoot  = SHOOT_BY_HEAD;
            cfg.hiddenApps   = 1 << APP_CAMERA;
            card::now        = {.state = card::State::None};
            v.open(Page::Camera);
            run(300);
            tap(270, 64);
            shot("camera_needs_card");
            check(!cfg.visible(APP_CAMERA), "no camera without a card");
            card::now = {.state = card::State::Ready, .total = 31902400512ull, .used = 0};
            run(4000);
            tap(270, 64);
            run(300);
            check(cfg.visible(APP_CAMERA), "camera on");
            shot("camera_settings");
            card::now.state = card::State::None;
            run(300);
            shot("camera_settings_no_card");
            v.open(Page::Apps);
            run(300);
            shot("camera_apps_no_card");
            card::now.state = card::State::Ready;
            v.open(Page::Camera);
            run(300);
            tap(100, 154);
            check(cfg.cameraTimer == TIMER_BY_DISPLAY, "timer by the display");
            tap(100, 109);
            check(cfg.cameraShoot == SHOOT_BY_DISPLAY && cfg.cameraTimer == TIMER_BY_STROKE, "only one of them can be the display");
            run(300);
            tap(100, 154);
            check(cfg.cameraTimer == TIMER_BY_STROKE, "the display stays with the photo");
            cfg = was;
        }
        {  // A new device continues in the browser
            sys::ws = sys::WifiState::Off;
            SettingsView first(lv_screen_active(), Page::Wifi, true);
            step = [&]() { first.update(); };
            run(500);
            tap(100, 60);
            sys::ws = sys::WifiState::Connected;
            run(1000);
            shot("first_browser");
            first.open(Page::Main);
            run(500);
            check(logged("setupStop"), "after the Wi-Fi comes the QR code");
            tap(100, 60);
            step = [&]() { v.update(); };
        }
        for (int lang = 0; lang < LANGUAGE_COUNT; lang++) {
            setLanguage(lang);
            for (const bool on : {true, false}) {
                card::now      = {.state = on ? card::State::Ready : card::State::Unreadable, .total = 31902400512ull, .used = 1503238553};
                cfg.noteOnCard = on;
                v.open(on ? Page::Notes : Page::Storage);
                run(500);
                for (int i = 0; i < 4; i++) swipe(160, 210, 160, 60);
                shot(((on ? "language_notes" : "language_storage") + std::to_string(lang)).c_str());
            }
            cfg.noteOnCard = false;
            {  // Camera
                const Config was = cfg;
                cfg.hiddenApps   = 0;
                card::now        = {.state = card::State::Ready, .total = 31902400512ull, .used = 0};
                v.open(Page::Camera);
                shot(("camera_settings" + std::to_string(lang)).c_str());
                swipe(160, 210, 160, 60);
                swipe(160, 210, 160, 60);
                swipe(160, 210, 160, 60);
                shot(("camera_settings_more" + std::to_string(lang)).c_str());
                bool settings    = false;
                camera::stored.clear();
                for (const char* n : {"0000_0001.jpg", "2026-12-27_18-02-11.jpg", "2026-12-28_09-15-40.jpg"}) lv_strcpy(camera::stored.emplace_back().text, n);
                log_.clear();
                {
                    CameraView view(lv_screen_active(), [&]() { settings = true; });
                    bool dark  = false;
                    step       = [&]() { view.update(dark); };
                    auto name  = [lang](const char* n) { return n + std::to_string(lang); };
                    run(600);
                    check(logged("camera on"), "camera starts");
                    shot(name("camera_live").c_str());
                    const int pitch = sys::hp;
                    tap(31, 49);
                    tap(31, 49);
                    check(sys::hp == pitch + 100, "raises the head");
                    tap(31, 101);
                    tap(31, 75);
                    check(sys::hp == pitch + 50 && log_.empty(), "lowers the head, without a photo");
                    cfg.cameraShoot = SHOOT_BY_HEAD;
                    tap(100, 100);
                    check(log_.empty(), "the display triggers nothing");
                    camera::touched = camera::Head::Tap;
                    run(50);
                    check(logged("shoot"), "a tap on the head");
                    camera::result = camera::Shot::Stored;
                    shot(name("camera_stored").c_str());
                    camera::touched = camera::Head::Stroke;
                    cfg.cameraDelay = 3;
                    run(600);
                    check(log_.empty(), "counting down");
                    shot(name("camera_count").c_str());
                    tap(100, 100);
                    run(4000);
                    check(log_.empty(), "a tap cancels");
                    camera::touched = camera::Head::Stroke;
                    run(3200);
                    check(logged("shoot"), "photo after the delay");
                    camera::result = camera::Shot::Failed;
                    shot(name("camera_failed").c_str());
                    run(3500);
                    cfg.cameraShoot = SHOOT_BY_DISPLAY;
                    tap(289, 49);
                    shot(name("camera_adjust").c_str());
                    tap(200, 150);
                    check(cfg.cameraEffect == EFFECT_SEPIA, "effect");
                    tap(286, 194);
                    tap(286, 194);
                    tap(286, 194);
                    check(cfg.cameraBrightness == 2, "brightness ends at 2");
                    shot(name("camera_adjusted").c_str());
                    tap(160, 60);
                    check(log_.empty(), "the first tap closes the adjustments");
                    tap(160, 200);
                    check(logged("shoot"), "photo by the display");
                    camera::result = camera::Shot::Stored;
                    run(200);
                    tap(289, 195);
                    shot(name("camera_photo").c_str());
                    swipe(60, 120, 250, 125);
                    swipe(60, 120, 250, 125);
                    shot(name("camera_unreadable").c_str());
                    tap(293, 120);
                    tap(276, 19);
                    shot(name("camera_delete").c_str());
                    tap(240, 190);
                    run(300);
                    check(logged("remove 2026-12-27_18-02-11.jpg"), "deletes the photo shown");
                    camera::stored.clear();
                    tap(25, 19);
                    run(100);
                    tap(289, 195);
                    shot(name("camera_none").c_str());
                    tap(25, 19);
                    run(100);
                    tap(289, 49);
                    tap(31, 49);
                    check(settings, "to the settings");
                    dark = true;
                    run(600);
                    check(logged("camera off"), "off with the screen");
                    dark = false;
                    run(600);
                    check(logged("camera on"), "on again");
                    card::now.state = card::State::None;
                    run(600);
                    check(logged("camera off"), "off without the card");
                    shot(name("camera_no_card").c_str());
                    step = nullptr;
                }
                cfg  = was;
                step = [&]() { v.update(); };
            }
            {
                bool later = false;
                CalibrateView first(lv_screen_active(), CalibrateView::Mode::First, [&](bool ok) { later = !ok; });
                step = [&]() { first.update(); };
                run(400);
                shot(("first_servos" + std::to_string(lang)).c_str());
                tap(60, 204);
                check(later, "later");
                sys::rawPitch = 700;
                tap(220, 204);
                shot(("first_servos_far" + std::to_string(lang)).c_str());
                tap(240, 190);
                shot(("first_servos_check" + std::to_string(lang)).c_str());
                sys::rawPitch = 612;
                step          = [&]() { v.update(); };
            }
            for (auto [p, n] : {std::pair{Page::Main, "main"},
                                {Page::Apps, "apps"},
                                {Page::Connections, "connections"}, {Page::Sensors, "sensors"}, {Page::Bluetooth, "bluetooth"}, {Page::Proximity, "proximity"},
                                {Page::System, "system"},
                                {Page::Sounds, "sounds"},
                                {Page::Ai, "ai"}}) {
                v.open(p);
                shot((std::string("language_") + n + std::to_string(lang)).c_str());
            }
            v.open(Page::Ai);
            run(300);
            swipe(160, 200, 160, 150);
            shot(("language_ai_more" + std::to_string(lang)).c_str());
            Overlay o([](const Note*) {});
            o.setTargets([]() {}, []() {});
            step = [&]() {
                v.update();
                o.update(false);
            };
            swipe(160, 3, 160, 90);
            shot(("language_bar" + std::to_string(lang)).c_str());
            step = [&]() { v.update(); };
        }
        setLanguage(cfg.language);
        step = nullptr;
    }
    {  // Pop-up, status bar and house
        std::string fx;
        bool off  = false;
        int homes = 0, opened = -1;
        cfg.noteReceive = false;
        auto layer      = []() { return lv_obj_get_child_count(lv_layer_top()); };
        notesAdd({.title = "alt", .text = "schon da"});
        Overlay o([&](bool open) { fx += open ? "+" : "-"; });
        {
            MenuView m(scr, 3, [&](int i) { opened = i; });
            step = [&]() {
                m.update();
                o.update(off);
            };
            run(500);
            check(fx.empty(), "an old message does not pop up");
            shot("menu_new");
            swipe(160, 3, 160, 90);
            check(opened == -1, "swiping opens no tile");
            check(layer() == 1, "bar is there");
            shot("bar_menu");
            tap(160, 120);
            run(400);
            check(opened == -1 && layer() == 0, "a tap only closes the bar");
            swipe(160, 3, 160, 90);
            run(5000);
            check(layer() == 0, "the bar goes on its own");
            swipe(160, 100, 160, 200);
            check(layer() == 0, "swiping from the middle does nothing");
            opened = -1;
            swipe(250, 235, 60, 232);
            check(m.current() == APP_COUNT && layer() == 0, "sideways at the edge turns the page");
            notesAdd({.title = "Waschmaschine", .text = "Die Wäsche ist fertig."});
            run(200);
            check(fx == "+", "pop-up");
            shot("popup");
            check(opened == -1, "nothing opened");
            swipe(160, 3, 160, 90);
            check(layer() == 1, "no bar above the pop-up");
            tap(240, 205);
            check(fx == "+-" && notesUnread() == 1 && notesGet().size() == 2, "OK means read");
            check(layer() == 0, "pop-up gone");
            fx.clear();
            off = true;
            notesAdd(
                {.title = "Drucker: Filament geht zur Neige, bitte bald nachlegen",
                 .text =
                     "Düse 2 hat noch etwa 12 Meter. Der Auftrag braucht laut Datei noch 18 Meter, er wird also vorher "
                     "anhalten. Bitte lege rechtzeitig eine neue Rolle PLA in Weiß ein. Danach geht es an derselben "
                     "Stelle weiter, ohne dass du etwas drücken musst. Diese Nachricht ist absichtlich lang."});
            notesAdd({.text = "Nur Text ohne Titel"});
            run(90000);
            check(fx == "+", "waits while the display is dark");
            off = false;
            shot("popup_long");
            swipe(160, 130, 160, 50);
            shot("popup_bottom");
            tap(80, 205);
            check(notesGet().size() == 3 && fx == "+-+", "deleted, the next one comes");
            shot("popup_text");
            run(61000);
            check(fx == "+-+-" && notesUnread() == 2, "stays unread when ignored");
            fx.clear();
            notesAdd({.title = tr(T::alertDone), .text = "Gehaeuse_Deckel_v3", .kind = NoteKind::PrintDone});
            step = [&]() {
                m.update();
                o.update(off, true);
            };
            run(500);
            check(fx.empty(), "waits for the face");
            step = [&]() {
                m.update();
                o.update(off);
            };
            run(100);
            shot("popup_print");
            check(fx == "+", "message about the print");
            run(61000);
            check(fx == "+-" && notesUnread(NoteKind::PrintDone) == 1, "stays unconfirmed");
            notesDelete(notesGet()[0].id);
            fx.clear();
            notesAdd({.title = "x"});
            run(100);
            notesMarkRead(notesGet()[0].id);
            run(100);
            check(fx == "+-", "read elsewhere");
            notesDelete(notesGet()[0].id);
            step = nullptr;
        }
        int sets = 0;
        o.setTargets([&]() { homes++; }, [&]() { sets++; });
        {
            PrinterView v(scr, []() {});
            step = [&]() {
                v.update();
                o.update(off);
            };
            swipe(160, 236, 160, 150);
            shot("bar_printer");
            tap(40, 215);
            run(100);
            check(homes == 1 && layer() == 0, "house");
            swipe(160, 3, 160, 90);
            run(100);
            tap(40, 215);
            run(100);
            check(homes == 2, "house from the top, too");
            swipe(160, 236, 160, 150);
            tap(103, 215);
            run(100);
            check(sets == 1 && homes == 2 && layer() == 0, "gear");
            sets = 0;
            // Head
            swipe(160, 236, 160, 150);
            sys::hy = 40;
            sys::hp = 300;
            tap(171, 215);
            check(sys::hp == 350 && sys::hy == 40, "head 5 degrees up");
            sys::hp = 310;
            tap(171, 215);
            check(sys::hp == 400, "the second press counts from the target");
            shot("bar_head");
            tap(289, 215);
            check(sys::hp == 350, "head down");
            tap(230, 215);
            check(sys::hy == cfg.baseYaw && sys::hp == cfg.basePitch, "head to the base position");
            for (int i = 0; i < 22; i++) tap(171, 215);
            check(sys::hp == HEAD_PITCH_MAX && layer() == 1, "at most 85 degrees, the bar stays");
            for (int i = 0; i < 22; i++) tap(289, 215);
            check(sys::hp == HEAD_PITCH_MIN, "at least 5 degrees");
            tap(230, 215);
            // Sliders
            cfg.systemSounds = true;
            cfg.systemVolume = 70;
            sys::vol         = 60;
            cfg.bright       = 75;
            log_.clear();
            run(5000);
            check(layer() == 0, "the bar goes on its own");
            swipe(160, 3, 160, 90);
            tap(130, 41);
            check(cfg.systemVolume < 40 && sys::vol == 60 && cfg.bright == 75, "system sounds");
            check(logged("sample "), "sample");
            tap(240, 69);
            check(sys::vol > 80 && cfg.bright == 75, "voice");
            check(logged("vol\nsample"), "sample of the voice");
            tap(200, 97);
            check(cfg.bright > 50 && cfg.bright < 75, "brightness");
            shot("bar_sliders");
            finger  = {150, 97};
            pressed = true;
            run(7000);
            check(layer() == 1, "stays while holding");
            pressed = false;
            run(5000);
            check(layer() == 0, "gone afterwards");
            cfg.systemSounds = false;
            swipe(160, 3, 160, 90);
            shot("bar_sounds_off");
            tap(200, 41);
            check(cfg.systemSounds, "the slider switches the system sounds on");
            tap(160, 130);
            run(500);
            cfg.bright = 75;
            step       = nullptr;
        }
        {
            NotesView v(scr, [&]() { sets = true; });
            step = [&]() {
                v.update();
                o.update(off);
            };
            shot("messages_list");
            swipe(160, 236, 160, 150);
            shot("bar_messages");
            tap(160, 130);
            run(500);
            tap(100, 65);
            shot("messages_read");
            check(notesUnread() == 1, "read");
            tap(40, 18);
            run(100);
            tap(100, 65);
            run(100);
            tap(260, 18);
            run(200);
            check(notesGet().size() == 2, "one deleted");
            shot("messages_list2");
            for (int i = 0; i < 28; i++) notesAdd({.title = "Nummer " + std::to_string(i), .text = "Text"});
            run(200);
            for (int i = 0; i < 30 && layer(); i++) tap(240, 205);
            check(notesGet().size() == 30, "many");
            shot("messages_many");
            for (int i = 0; i < 12; i++) swipe(160, 210, 160, 50);
            shot("messages_more");
            {
                const int before = lv_obj_get_child_count(lv_obj_get_child(lv_obj_get_child(lv_screen_active(), 0), -1));
                tap(160, 215);
                run(200);
                shot("messages_more_shown");
                check(lv_obj_get_child_count(lv_obj_get_child(lv_obj_get_child(lv_screen_active(), 0), -1)) == static_cast<unsigned>(before + 9), "the older ones on request");
            }
            tap(250, 18);
            shot("messages_all");
            tap(80, 190);
            check(notesGet().size() == 30, "No");
            tap(250, 18);
            run(100);
            tap(240, 190);
            run(300);
            check(notesGet().empty(), "all gone");
            // Sender and order
            notesAdd({.title = "Fertig", .text = "Die Wäsche kann heraus.", .sender = "Waschmaschine"});
            notesAdd({.text = "Es hat geklingelt.", .sender = "Haustür"});
            run(200);
            shot("popup_sender");
            tap(240, 205);
            tap(240, 205);
            notesAdd({.title = "Ohne Namen", .text = "Text"});
            notesAdd({.title = "Tür offen", .text = "Seit zehn Minuten.", .sender = "haustür"});
            notesAdd({.title = "Neu gestartet", .sender = "Router im Keller mit sehr langem Namen"});
            run(200);
            for (int i = 0; i < 4 && layer(); i++) tap(240, 205);
            run(200);
            shot("messages_time");
            tap(240, 50);
            run(200);
            check(cfg.noteBySender, "sorted by sender");
            shot("messages_sender");
            tap(100, 120);
            run(200);
            check(!layer(), "read below its heading");
            shot("messages_sender_read");
            tap(40, 18);
            run(200);
            swipe(160, 200, 160, 100);
            shot("messages_sender2");
            swipe(160, 100, 160, 220);
            tap(80, 50);
            run(200);
            check(!cfg.noteBySender, "sorted by time again");
            notesClear();
            run(200);
            shot("messages_off");
            tap(160, 170);
            check(sets, "to the settings");
            step = nullptr;
        }
        cfg.noteReceive = true;
        {
            NotesView v(scr, []() {});
            shot("messages_empty");
        }
        {  // The edge meets keyboard and sliders
            SettingsView v(scr);
            step = [&]() {
                v.update();
                o.update(off);
            };
            v.open(Page::Wifi);
            run(500);
            tap(100, 108);
            run(300);
            log_.clear();
            swipe(260, 230, 262, 150);
            check(log_.empty() && layer() == 1, "swiping presses no key");
            shot("bar_keyboard");
            tap(160, 130);
            run(500);
            v.open(Page::Sounds);
            run(500);
            swipe(160, 3, 160, 90);
            tap(240, 41);
            int lv = cfg.systemVolume;
            tap(160, 130);
            run(1000);
            shot("sliders_same");
            check(lv == cfg.systemVolume, "the page below the bar follows");
            v.open(Page::Position);
            run(400);
            shot("settings_position3");
            step = nullptr;
        }
    }
    {  // Buttons count when released on the button
        auto drag = [](int x0, int y0, int x1, int y1) {
            finger  = {x0, y0};
            pressed = true;
            run(60);
            finger = {x1, y1};
            run(100);
            shot("button_outside");
            pressed = false;
            run(200);
        };
        int n       = 0;
        lv_obj_t* b = kit::button(scr, 100, 100, 80, 40, kit::CARD, 8, [&]() { n++; });
        run(100);
        finger  = {140, 120};
        pressed = true;
        run(300);
        check(n == 0 && lv_obj_has_state(b, LV_STATE_PRESSED), "pressing alone triggers nothing");
        pressed = false;
        run(100);
        std::cout << "n=" << n << "\n";
        check(n == 1, "releasing triggers");
        finger  = {140, 120};
        pressed = true;
        run(60);
        finger = {250, 120};
        run(60);
        check(!lv_obj_has_state(b, LV_STATE_PRESSED), "not pressed next to the button");
        pressed = false;
        run(100);
        check(n == 1, "released next to it");
        drag(140, 120, 140, 200);
        check(n == 1, "pulled away downwards");
        drag(140, 120, 170, 130);
        check(n == 2, "moved on the button");
        lv_obj_delete(b);
        SettingsView v(scr);
        step = [&]() { v.update(); };
        v.open(Page::WifiName);
        run(500);
        shot("key_before");
        auto text = [&]() {
            std::string t;
            lv_obj_tree_walk(
                scr,
                [](lv_obj_t* o, void* u) {
                    if (lv_obj_check_type(o, &lv_label_class)) *static_cast<std::string*>(u) += lv_label_get_text(o);
                    return LV_OBJ_TREE_WALK_NEXT;
                },
                &t);
            return t;
        };
        const std::string before = text();
        finger                   = {50, 125};
        pressed                  = true;
        run(60);
        check(text() == before, "the key only counts when released");
        finger = {50, 30};
        run(60);
        pressed = false;
        run(100);
        check(text() == before, "pulled off the key");
        tap(50, 125);
        check(text() != before, "key released");
        step = nullptr;
    }
    {  // Start of the assistant
        lv_obj_t* cover = kit::box(scr, 0, 0, 320, 240, kit::BG);
        {
            BusyFace::eyes(cover);
            const auto running = lv_anim_count_running();
            {
                BusyFace still(cover, tr(T::startingAi), false);
                check(lv_anim_count_running() == running, "hourglass behind the face rests");
            }
            BusyFace f(cover, tr(T::startingAi), true);
            check(lv_anim_count_running() == running + 1, "hourglass turns");
            shot("ai_start1");
            run(550);
            lv_refr_now(nullptr);
            shot("ai_start2");
        }
        check(lv_obj_get_child_count(cover) == 2, "hourglass gone");
        check(lv_anim_count_running() == 0, "nothing keeps moving");
        lv_obj_delete(cover);
    }
    {  // Speech bubble
        lv_obj_t* face = kit::box(scr, 0, 0, 320, 240, 0);
        for (int x : {82, 222}) kit::box(face, x, 96, 16, 16, 0xFFFFFF, 8);
        kit::box(face, 115, 143, 90, 6, 0xFFFFFF);
        UserBubble b(scr);
        run(200);
        b.show("Wie spät ist es?");
        shot("bubble_short");
        b.show(
            "Mach bitte das Licht in der Küche an und sag mir, wie lange der Drucker noch für den Auftrag braucht, "
            "danach die Garage zu.");
        shot("bubble_long");
        lv_obj_t* p = lv_obj_get_child(scr, -1);
        run(2000);
        check(!lv_obj_has_flag(p, LV_OBJ_FLAG_HIDDEN), "bubble stays while thinking");
        b.setAnswering(true);
        run(200);
        check(lv_obj_has_flag(p, LV_OBJ_FLAG_HIDDEN), "gone when it answers");
        b.show("spät erkannt");
        run(1000);
        check(!lv_obj_has_flag(p, LV_OBJ_FLAG_HIDDEN), "late text can be read");
        run(1100);
        check(lv_obj_has_flag(p, LV_OBJ_FLAG_HIDDEN), "and then gone");
        b.setAnswering(false);
        b.show("");
        check(lv_obj_has_flag(p, LV_OBJ_FLAG_HIDDEN), "empty");
        lv_obj_delete(face);
    }
    std::cout << "done\n";
}
