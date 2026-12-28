// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// Settings of the application. Access only through configGet()/configUpdate(), both are thread-safe.
#pragma once
#include <functional>
#include <memory>
#include <string>
#include <vector>

// Every device takes up scarce internal memory several times, here, in the connection and in the view
constexpr size_t HA_MAX_DEVICES = 100;

// Wake word, recognized by WakeNet
enum WakeChoice { WAKE_COMPUTER, WAKE_STACKCHAN, WAKE_OFF, WAKE_COUNT };
// Required certainty at low, medium and high sensitivity
constexpr int WAKE_LEVELS                    = 3;
constexpr float WAKE_THRESHOLDS[WAKE_LEVELS] = {0, 0.5f, 0.4f};  // 0 = default of the model, about 0.65. ESP-SR allows 0.4 to 0.9999
// part of the name as in main/CMakeLists.txt
constexpr const char* WAKE_MODELS[]          = {"computer", "histackchan"};
enum MicSwitch { MIC_BY_HEAD, MIC_BY_DISPLAY, MIC_SWITCHES };

// Gain of the microphone in dB at low, medium and high sensitivity
constexpr int MIC_LEVELS              = 3;
constexpr float MIC_GAINS[MIC_LEVELS] = {24, 30, 36};
constexpr int VOLUME_MIN              = 10;  // nothing can be heard below this, there are switches for turning it off
constexpr int IDLE_LEVELS                    = 4;
// Seconds until dimming and switching off. STEP_COUNT suggestions can be tapped through, every value in between is
// allowed.
constexpr int STEP_COUNT = 7, WAIT_MIN = 10, WAIT_MAX = 99 * 60 + 59, WAIT_NEVER = -1;
constexpr int BRIGHT_MIN = 5;
constexpr int LISTEN_MIN = 3, LISTEN_MAX = 120;  // how long the AI assistant waits for speech

// Range of the head in tenths of a degree
constexpr int HEAD_YAW_MAX = 1280, HEAD_PITCH_MIN = 50, HEAD_PITCH_MAX = 850;
// Straight ahead and slightly up, default for the base position
constexpr int HEAD_RESET_YAW = 0, HEAD_RESET_PITCH = 100;

// The numbers are stored in the settings, therefore new apps are added at the end
enum App { APP_AI, APP_PRINTER, APP_HOME, APP_NOTES, APP_CAMERA, APP_COUNT };
// Order in the main menu and in all lists. The settings follow, they cannot be hidden.
constexpr App APP_ORDER[APP_COUNT] = {APP_AI, APP_HOME, APP_PRINTER, APP_CAMERA, APP_NOTES};

// What takes a photo at once and what after the delay. The display can only have one of them.
enum CameraShoot { SHOOT_BY_HEAD, SHOOT_BY_DISPLAY, SHOOT_CHOICES };
enum CameraTimer { TIMER_BY_STROKE, TIMER_BY_DISPLAY, TIMER_CHOICES };
constexpr int CAMERA_DELAY_MIN = 1, CAMERA_DELAY_MAX = 30;  // seconds
constexpr int CAMERA_BRIGHTNESS = 2;                         // steps in both directions

constexpr int TIME_SERVER_COUNT          = 3;  // as CONFIG_LWIP_SNTP_MAX_SERVERS
constexpr const char* TIME_SERVERS       = "pool.ntp.org,time.google.com,de.pool.ntp.org";

// IDs of the devices of Home Assistant. Settings are copied all the time, the copies share the list.
class DeviceIds {
public:
    using List = std::vector<std::string>;
    DeviceIds() = default;
    DeviceIds(List list) : list_(list.empty() ? nullptr : std::make_shared<const List>(std::move(list))) {}
    operator const List&() const { return list(); }
    const List& list() const
    {
        static const List none;
        return list_ ? *list_ : none;
    }
    size_t size() const { return list().size(); }
    bool empty() const { return !list_; }
    const std::string& operator[](size_t i) const { return list()[i]; }
    List::const_iterator begin() const { return list().begin(); }
    List::const_iterator end() const { return list().end(); }
    bool operator==(const DeviceIds& other) const { return list_ == other.list_ || list() == other.list(); }

private:
    std::shared_ptr<const List> list_;
};

struct Config {
    int language = 0;
    int hiddenApps = 1 << APP_CAMERA;  // one bit per app. The camera needs a memory card.

    // Display
    int bright    = 75;  // 5..100
    int dim       = 20;  // dimmed
    bool dark      = true;  // dark or light design
    bool ntp       = true;
    std::string timeServers = TIME_SERVERS;  // in the order in which they are asked, separated by commas
    bool reactions = true;

    // All signal tones except the message tone
    bool systemSounds = true;
    int systemVolume  = 70;

    // Base position of the head in tenths of a degree
    int baseYaw     = HEAD_RESET_YAW;
    int basePitch   = HEAD_RESET_PITCH;
    bool baseInMenu = false;  // always go there in the main menu

    // When nobody touches the display. Every app decides whether that applies to it, one bit per App.
    int dimAfter = 60;  // seconds or WAIT_NEVER
    int offAfter = 300;
    int noDim    = 1 << APP_AI;
    int noOff    = 1 << APP_AI;
    // The head goes to the base position when the app opens, in the AI assistant when the microphone opens, with the
    // printer also when a print starts, pauses, ends or fails. The messages have noteMove instead.
    int toBase = 1 << APP_AI;

    // Printer
    std::string printerHost;
    int printerPort = 7125;
    std::string printerKey;  // only needed if Moonraker requires a login
    std::string printerChoice;  // what is shown instead of the recognized objects, see printer_layout.h

    // Home Assistant
    std::string haUrl;  // http://homeassistant.local:8123
    std::string haToken;
    DeviceIds haDevices;  // IDs like light.office, name and room come from Home Assistant
    std::string haPages;                 // pages of the user, see home_pages.h, empty = suggested

    // ChatGPT
    std::string openaiModel = "gpt-realtime-2.1-mini";
    std::string openaiSearch = "gpt-6-luna";  // searches the web, empty = off
    std::string openaiVoice = "marin";
    std::string openaiKey;
    int aiLanguage = -1;  // spoken language, -1 = like the menus
    int wakeWord   = WAKE_COMPUTER;
    int wakeLevel  = 1;  // index in WAKE_THRESHOLDS
    int micLevel   = 1;  // index in MIC_GAINS
    int micSwitch  = MIC_BY_HEAD;  // what starts and ends the conversation
    int aiListen   = 5;  // seconds: if nobody speaks for this long, the conversation ends
    int idleMotion = 2;  // head movement at rest: 0 never, 1 little, 2 medium, 3 much

    // Messages to the StackChan
    bool noteReceive = false;  // receiving in the own Wi-Fi
    std::string noteKey;       // identifies the sender, generated when switched on for the first time
    bool noteBySender = false;  // order of the list, otherwise by time
    bool noteTone = true;      // quiet tone
    int noteVolume = 70;       // independent of the system sounds
    bool noteLeds = true;      // LEDs are lit, in the main menu they pulsate
    bool noteOnCard = false;   // the messages are kept on the memory card
    bool noteMove = false;     // head to the base position, when one arrives and when the app opens

    // Camera
    int cameraShoot      = SHOOT_BY_DISPLAY;
    int cameraTimer      = TIMER_BY_STROKE;
    int cameraDelay      = 10;    // seconds
    bool cameraSound     = true;  // of the shutter
    int cameraEffect     = 0;     // CameraEffect
    int cameraBrightness = 0;     // -CAMERA_BRIGHTNESS to CAMERA_BRIGHTNESS

    bool dims(int app) const { return app < 0 || !(noDim & 1 << app); }  // -1 = no app, the menus
    bool turnsOff(int app) const { return app < 0 || !(noOff & 1 << app); }
    bool goesToBase(App app) const { return app == APP_NOTES ? noteMove : toBase & 1 << app; }
    bool visible(App app) const { return !(hiddenApps & 1 << app); }
    bool receivesNotes() const { return noteReceive && visible(APP_NOTES); }
    int spokenLanguage() const { return aiLanguage < 0 ? language : aiLanguage; }
};

// An access key is only valid for the address it was entered for. If the address changes, the key is deleted,
// otherwise it would go to a foreign device. true = a key was deleted.
bool setHomeAddress(Config& c, const std::string& url);
bool setPrinterAddress(Config& c, const std::string& host, int port);

// Removes spaces and gaps, nothing left means the usual servers. false: too many or not an address.
bool validTimeServers(std::string& servers);

extern const int DIM_STEPS[STEP_COUNT];  // ascending, WAIT_NEVER at the end
extern const int OFF_STEPS[STEP_COUNT];
int nextStep(const int* steps, int seconds);  // next suggestion, starts over after "never"
// Up to 1.8 the number of the suggestion was stored (0 to 6). There are no such short times, so this is unambiguous.
int validWait(const int* steps, int stored);

struct AiModel {
    const char* id;
    const char* note;  // short note behind the name, may be empty
};
extern const std::vector<AiModel> OPENAI_MODELS;  // speaking and hearing
extern const std::vector<AiModel> SEARCH_MODELS;  // searching the web, text
void validModels(Config& c);                      // replaces models that no longer exist here
extern const std::vector<const char*> OPENAI_VOICES;

Config configGet();
// Changes the settings and saves what has changed. false = saving failed.
// Printer, Home Assistant, messages and ChatGPT are only stored encrypted, see secrets.h. As long as the phrase is missing, the
// defaults apply for them and configUpdate accepts no new values.
bool configUpdate(const std::function<void(Config&)>& change);
void configLoad();  // call once more after unlocking
