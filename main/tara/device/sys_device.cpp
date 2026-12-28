// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// Battery, key test, sound, clock and reboot for the views
#include "ai/assistant.h"
#include "core/config.h"
#include "core/secrets.h"
#include "card.h"
#include "core/sys.h"
#include "leds.h"
#include "net/http.h"
#include "notes/notes.h"
#include "notes/notes_store.h"
#include "tone.h"
#include <assets/assets.h>
#include <atomic>
#include <ctime>
#include <esp_sntp.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <hal/board/hal_bridge.h>
#include <hal/hal.h>
#include <mutex>
#include <nvs.h>
#include <sys/time.h>

namespace sys {

int batteryPercent()
{
    return GetHAL().getBatteryLevel();
}

bool batteryCharging()
{
    return GetHAL().isBatteryCharging();
}

/* ------------------------------- Testing keys -------------------------------- */

static std::mutex keyMutex;
static struct {
    KeyState state = KeyState::Idle;
    std::string tested;  // the result is only valid for this key
} keys[2];

static std::string storedKey(const Config& c, Key key)
{
    return key == Key::OpenAi ? c.openaiKey : c.haToken;
}

static void keyTask(void* param)
{
    const Key key = static_cast<Key>(reinterpret_cast<intptr_t>(param));
    {
        const Config c           = configGet();
        const std::string secret = storedKey(c, key);
        HttpClient http;
        HttpReply reply;
        if (key == Key::OpenAi) {
            reply = http.request("GET", "https://api.openai.com/v1/models", {{"Authorization", "Bearer " + secret}});
        } else {
            reply = http.request("GET", c.haUrl + "/api/", {{"Authorization", "Bearer " + secret}});
        }
        // 403 means: the key is known but must not read the list of models
        const KeyState result = reply.ok() || (reply.status == 403 && key == Key::OpenAi) ? KeyState::Valid
                                : reply.status == 401 || reply.status == 403              ? KeyState::Invalid
                                                                                          : KeyState::NoConnection;
        if (result != KeyState::Valid) leds::error();
        std::lock_guard<std::mutex> lock(keyMutex);
        keys[static_cast<int>(key)] = {result, secret};
    }
    vTaskDelete(nullptr);
}

void keyTest(Key key)
{
    {
        std::lock_guard<std::mutex> lock(keyMutex);
        auto& k = keys[static_cast<int>(key)];
        if (k.state == KeyState::Testing) return;
        k = {KeyState::Testing, storedKey(configGet(), key)};
    }
    if (xTaskCreate(keyTask, "key", 8192, reinterpret_cast<void*>(static_cast<intptr_t>(key)), 2, nullptr) != pdPASS) {
        std::lock_guard<std::mutex> lock(keyMutex);
        keys[static_cast<int>(key)].state = KeyState::Idle;
    }
}

KeyState keyState(Key key)
{
    const std::string stored = storedKey(configGet(), key);
    std::lock_guard<std::mutex> lock(keyMutex);
    const auto& k = keys[static_cast<int>(key)];
    return k.state == KeyState::Testing || k.tested == stored ? k.state : KeyState::Idle;
}

/* ---------------------------------- Phrase ---------------------------------- */

static std::atomic<PhraseJob> phraseState{PhraseJob::Idle};

// Computing takes seconds, the user interface should go on meanwhile
static bool phraseStart(std::function<bool()> work)
{
    if (phraseState == PhraseJob::Running) return false;
    phraseState = PhraseJob::Running;
    auto* param = new std::function<bool()>(std::move(work));
    auto task   = [](void* p) {
        auto* job     = static_cast<std::function<bool()>*>(p);
        const bool ok = (*job)();
        delete job;
        if (!ok) leds::error(10000);
        phraseState = ok ? PhraseJob::Done : PhraseJob::Failed;
        vTaskDelete(nullptr);
    };
    // Writes to NVS, so the stack has to be in internal memory
    if (xTaskCreate(task, "phrase", 8192, param, 1, nullptr) == pdPASS) return true;
    delete param;
    phraseState = PhraseJob::Failed;
    return false;
}

void phraseCreate(const std::string& phrase, bool ask)
{
    phraseStart([phrase, ask]() { return secrets::create(phrase, ask); });
}

void phraseUnlock(const std::string& phrase)
{
    phraseStart([phrase]() { return secrets::unlock(phrase); });
}

void phraseChange(const std::string& old, const std::string& phrase)
{
    phraseStart([old, phrase]() { return secrets::changePhrase(old, phrase); });
}

void phraseAskNever(const std::string& phrase)
{
    phraseStart([phrase]() { return secrets::askNever(phrase); });
}

PhraseJob phraseJob()
{
    return phraseState;
}

bool phraseAsks()
{
    return secrets::asks();
}

bool phraseAskAlways()
{
    const bool ok = secrets::askAlways();
    if (!ok) leds::error();
    return ok;
}

bool eraseSecrets()
{
    notesClear();
    notesStoreErase();
    const bool ok = secrets::reset();
    if (!ok) leds::error();
    return ok;
}

/* ------------------------------- Sound, clock ------------------------------- */

int volume()
{
    return GetHAL().getSpeakerVolume();
}

void setVolume(int percent)
{
    GetHAL().setSpeakerVolume(percent, true);
}

void playSample(int volume)
{
    // In the AI assistant the audio output belongs to it. There is no sample during a conversation.
    if (!assistant::running()) {
        tonePlay({{1319, 500, 2500, true}}, volume);
    } else if (assistant::resting()) {
        assistant::play(OGG_MESSAGE, Sound::System, volume);
    }
}

std::string timezoneRule()
{
    return GetHAL().getTimezone();
}

void setTimezone(const char* rule)
{
    GetHAL().setTimezone(rule);
}

void setClock(int year, int month, int day, int hour, int minute, int second)
{
    struct tm t = {};
    t.tm_year   = year - 1900;
    t.tm_mon    = month - 1;
    t.tm_mday   = day;
    t.tm_hour   = hour;
    t.tm_min    = minute;
    t.tm_sec    = second;
    t.tm_isdst  = -1;
    timeval now = {.tv_sec = mktime(&t), .tv_usec = 0};
    settimeofday(&now, nullptr);
    GetHAL().syncSystemTimeToRtc();
}

void applyNtp()
{
    if (esp_sntp_enabled()) esp_sntp_stop();
    const Config c = configGet();
    if (c.ntp && wifiState() == WifiState::Connected) GetHAL().startSntp(c.timeServers);
}

/* ---------------------------------- System ---------------------------------- */

Space appsSpace()
{
    nvs_stats_t stats;
    if (!secrets::appsUsable() || nvs_get_stats("apps", &stats) != ESP_OK) return {};
    constexpr size_t ENTRY = 32;
    return {.total = stats.total_entries * ENTRY, .used = (stats.total_entries - stats.available_entries) * ENTRY};
}

void restart()
{
    leds::off();
    GetHAL().reboot();
}

void powerOff()
{
    leds::off();
    card::end();
    hal_bridge::board_power_off();
}

const char* version()
{
    return FIRMWARE_VERSION;
}

}  // namespace sys
