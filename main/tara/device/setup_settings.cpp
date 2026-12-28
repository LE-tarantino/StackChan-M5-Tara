// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#include "setup_settings.h"
#include "camera/picture.h"
#include "core/texts.h"
#include "core/timezones.h"
#include <algorithm>
#include <climits>
#include <cstdio>
#include <cstring>

namespace {
struct Switch {
    const char* name;
    bool Config::*field;
};
constexpr Switch SWITCHES[] = {
    {"reactions", &Config::reactions}, {"receive", &Config::noteReceive},
    {"by_sender", &Config::noteBySender},  {"tone", &Config::noteTone},             {"leds", &Config::noteLeds},
    {"on_card", &Config::noteOnCard},      {"cam_sound", &Config::cameraSound},
    {"move", &Config::noteMove},             {"dark", &Config::dark},
    {"base_menu", &Config::baseInMenu},    {"ntp", &Config::ntp},                   {"sounds", &Config::systemSounds},
};

struct Number {
    const char* name;
    int Config::*field;
    int min, max;
    int factor = 1;  // one step on the page in units of the field
};
constexpr Number NUMBERS[] = {
    {"mic", &Config::micLevel, 0, MIC_LEVELS - 1},
    {"mic_by", &Config::micSwitch, 0, MIC_SWITCHES - 1},
    {"listen", &Config::aiListen, LISTEN_MIN, LISTEN_MAX},
    {"spoken", &Config::aiLanguage, -1, LANGUAGE_COUNT - 1},
    {"wake", &Config::wakeWord, 0, WAKE_COUNT - 1},
    {"wake_level", &Config::wakeLevel, 0, WAKE_LEVELS - 1},
    {"idle", &Config::idleMotion, 0, IDLE_LEVELS - 1},
    {"note_volume", &Config::noteVolume, VOLUME_MIN, 100},
    {"bright", &Config::bright, BRIGHT_MIN, 100},
    {"dim", &Config::dim, BRIGHT_MIN, 100},
    // The servo counts up to the left, people see right as positive
    {"turn", &Config::baseYaw, -HEAD_YAW_MAX / 10, HEAD_YAW_MAX / 10, -10},
    {"tilt", &Config::basePitch, HEAD_PITCH_MIN / 10, HEAD_PITCH_MAX / 10, 10},
    {"language", &Config::language, 0, LANGUAGE_COUNT - 1},
    {"sound_volume", &Config::systemVolume, VOLUME_MIN, 100},
    {"cam_by", &Config::cameraShoot, 0, SHOOT_BY_DISPLAY},
    {"cam_timer", &Config::cameraTimer, 0, TIMER_BY_DISPLAY},
    {"cam_delay", &Config::cameraDelay, CAMERA_DELAY_MIN, CAMERA_DELAY_MAX},
    {"cam_effect", &Config::cameraEffect, 0, EFFECT_COUNT - 1},
    {"cam_light", &Config::cameraBrightness, -CAMERA_BRIGHTNESS, CAMERA_BRIGHTNESS},
    {"hidden", &Config::hiddenApps, 0, (1 << APP_COUNT) - 1},
    {"no_dim", &Config::noDim, 0, (1 << APP_COUNT) - 1},
    {"no_off", &Config::noOff, 0, (1 << APP_COUNT) - 1},
    {"to_base", &Config::toBase, 0, (1 << APP_COUNT) - 1},
};

struct Wait {
    const char* name;
    int Config::*field;
};
constexpr Wait WAITS[] = {
    {"dim_after", &Config::dimAfter},
    {"off_after", &Config::offAfter},
};

// The test of the page reads this list, too
#define LABELS(X)                                                                                                      \
    X(apps) X(interface_) X(power) X(display) X(language) X(timeOfDay) X(systemSounds) X(showApp) X(wifi)        \
    X(security) X(version) X(appAi) X(appPrinter) X(appHome) X(notes) X(model) X(modelNote) X(webSearch) X(searchNote) \
    X(voice) X(voiceVolume) X(volume) X(micLevel) X(aiListen) X(spoken) X(wakeWord) X(wakeOff) X(wakeLevel)            \
    X(wakeNote) X(levelLow) X(levelMedium) X(levelHigh) X(idleMotion) X(idleNever) X(idleLittle) X(idleMedium)         \
    X(idleMuch) X(dimAfter) X(offAfter) X(whenIdle) X(dimIdle) X(offIdle) X(idleNote) X(reactions) X(never) X(off) X(notesReceive) X(notesTone)   \
    X(notesLeds) X(notesMove) X(noteByTime) X(noteBySender) X(darkMode) X(fullBrightness) X(dimmed)       \
    X(basePosition) X(baseInMenu) X(turn) X(tilt) X(fromInternetShort) X(timeServer) X(timeZone) X(soundsNote) X(hiddenNote)     \
    X(networkName) X(address) X(strong) X(medium) X(weak) X(phraseWhen) X(phraseAsk) X(phraseAuto) X(securityNote)     \
    X(numberRange) X(micSwitch) X(headTop) X(connections) X(bluetooth) X(nfc) X(sensors) X(camera) X(proximity) X(comingNote) X(coming) \
    X(storage) X(spaceApps) X(memoryCard) X(spaceTotal) X(spaceUsed) X(spaceFree) X(cardNone) X(cardUnreadable) X(cardFormatting)     \
    X(cardFormat) X(askFormat) X(askFormatHint) X(yesFormat) X(formatFailed) X(storageNote) X(notesOnCard) X(notesCardNote)          \
    X(notesCardNeeded) X(askCardOffHint) X(searching) X(cameraNeedsCard) X(cameraShoot) X(cameraTimer) X(tapHead) X(strokeHead) X(tapDisplay)              \
    X(cameraDelay) X(cameraSound) X(cameraEffect) X(effectNormal) X(effectMono) X(effectSepia) X(effectNegative) X(cameraNote)

bool listed(const std::vector<AiModel>& models, const std::string& id)
{
    return std::any_of(models.begin(), models.end(), [&id](const AiModel& m) { return id == m.id; });
}

void addModels(JsonArray out, const std::vector<AiModel>& models)
{
    for (const AiModel& m : models) {
        JsonArray item = out.add<JsonArray>();
        item.add(m.id);
        item.add(m.note);
    }
}
}  // namespace

void describeSettings(const Config& c, JsonObject doc)
{
    JsonObject values  = doc["set"].to<JsonObject>();
    values["model"]    = c.openaiModel;
    values["search"]   = c.openaiSearch;
    values["voice"]    = c.openaiVoice;
    values["servers"]  = c.timeServers;
    doc["servers"]     = TIME_SERVERS;  // the usual ones
    for (const Switch& s : SWITCHES) values[s.name] = c.*s.field;
    for (const Number& n : NUMBERS) values[n.name] = c.*n.field / n.factor;
    for (const Wait& w : WAITS) values[w.name] = c.*w.field;

    addModels(doc["models"].to<JsonArray>(), OPENAI_MODELS);
    addModels(doc["searches"].to<JsonArray>(), SEARCH_MODELS);
    JsonArray voices = doc["voices"].to<JsonArray>(), languages = doc["languages"].to<JsonArray>(),
              zones = doc["zones"].to<JsonArray>(), dim = doc["dim_steps"].to<JsonArray>(),
              off = doc["off_steps"].to<JsonArray>();
    for (const char* voice : OPENAI_VOICES) voices.add(voice);
    for (const char* name : LANGUAGE_NAMES) languages.add(name);
    for (const TimeZone& z : TIME_ZONES) zones.add(z.name);
    for (int s : DIM_STEPS) dim.add(s);
    for (int s : OFF_STEPS) off.add(s);

    // Right after saving, the display may still use the language before
    JsonObject labels = doc["labels"].to<JsonObject>();
#define X(name) labels[#name] = tr(T::name, c.language);
    LABELS(X)
#undef X
}

bool readClock(const std::string& day, const std::string& time, struct tm& t)
{
    int year, month, date, hour, minute;
    char rest;
    if (!day.empty()) {
        if (day.size() != 10 || sscanf(day.c_str(), "%4d-%2d-%2d%c", &year, &month, &date, &rest) != 3) return false;
        static constexpr int DAYS[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
        if (year < 2026 || year > 2099 || month < 1 || month > 12 || date < 1) return false;
        if (date > DAYS[month - 1] + (month == 2 && year % 4 == 0)) return false;
        t.tm_year = year - 1900;
        t.tm_mon  = month - 1;
        t.tm_mday = date;
    }
    if (!time.empty()) {
        if (time.size() != 5 || sscanf(time.c_str(), "%2d:%2d%c", &hour, &minute, &rest) != 2) return false;
        if (hour < 0 || hour > 23 || minute < 0 || minute > 59) return false;
        t.tm_hour = hour;
        t.tm_min  = minute;
        t.tm_sec  = 0;
    }
    return true;
}

bool applySettings(JsonObjectConst changes, Config& c)
{
    for (const Switch& s : SWITCHES) {
        const JsonVariantConst v = changes[s.name];
        if (v.isNull()) continue;
        if (!v.is<bool>()) return false;
        c.*s.field = v.as<bool>();
    }
    for (const Number& n : NUMBERS) {
        const JsonVariantConst v = changes[n.name];
        if (v.isNull()) continue;
        const int value = v | INT_MIN;
        if (!v.is<int>() || value < n.min || value > n.max) return false;
        c.*n.field = value * n.factor;
    }
    for (const Wait& w : WAITS) {
        const JsonVariantConst v = changes[w.name];
        if (v.isNull()) continue;
        const int value = v | INT_MIN;
        if (!v.is<int>() || (value != WAIT_NEVER && (value < WAIT_MIN || value > WAIT_MAX))) return false;
        c.*w.field = value;
    }
    const std::string model = changes["model"] | c.openaiModel, search = changes["search"] | c.openaiSearch,
                      voice = changes["voice"] | c.openaiVoice;
    if (!listed(OPENAI_MODELS, model) || (!search.empty() && !listed(SEARCH_MODELS, search))) return false;
    if (std::none_of(OPENAI_VOICES.begin(), OPENAI_VOICES.end(), [&](const char* v) { return voice == v; })) return false;
    std::string servers = changes["servers"] | c.timeServers;
    if (!validTimeServers(servers)) return false;
    c.timeServers  = servers;
    c.openaiModel  = model;
    c.openaiSearch = search;
    c.openaiVoice  = voice;
    return true;
}
