// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// Port of moonraker.cpp from U1_Display (Arduino) to ESP-IDF
#include "moonraker.h"
#include "core/config.h"
#include "core/sys.h"
#include "core/texts.h"
#include "device/leds.h"
#include "link_monitor.h"
#include "moonraker_parse.h"
#include "net/http.h"
#include "thumbnail.h"
#include "ui/kit.h"
#include <ArduinoJson.h>
#include <atomic>
#include <cstring>
#include <esp_heap_caps.h>
#include <esp_log.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>
#include <mutex>

static const char* TAG = "tara-drucker";

struct Request {
    Command cmd;
    int tool;  // from 0, only for filament commands
    char filename[256];
};

static constexpr uint32_t POLL_MS           = 1000;
static constexpr int STATUS_TIMEOUT_MS      = 10000;  // Moonraker only answers when Klipper has time for it
static constexpr size_t MAX_THUMB_BYTES     = 1024 * 1024;
static constexpr size_t THUMB_BYTES         = THUMB_SIZE * THUMB_SIZE * sizeof(uint16_t);
static constexpr size_t ZOOM_BYTES          = ZOOM_W * ZOOM_H * sizeof(uint16_t);

static std::mutex mutex;
static PrinterState shared;                  // protected by mutex
static uint16_t *sharedThumb, *sharedZoom;   // protected by mutex
static uint16_t *workThumb, *workZoom;       // only in the query task
static QueueHandle_t requests;
static TaskHandle_t pollTask;
static std::atomic<uint32_t> generation{0};
static std::atomic<bool> watching{false};
static std::atomic<uint32_t> visit{0};  // increases with every opening and closing of the printer app
static HttpClient pollHttp;

static uint32_t now()
{
    return esp_timer_get_time() / 1000;
}

template <size_t N>
static void copy(char (&dst)[N], const char* src)
{
    strlcpy(dst, src, N);
}

static std::string baseUrl(const Config& c)
{
    return "http://" + c.printerHost + ":" + std::to_string(c.printerPort);
}

static HttpHeaders headers(const Config& c)
{
    HttpHeaders h;
    if (!c.printerKey.empty()) h.emplace_back("X-Api-Key", c.printerKey);
    return h;
}

static void notice(const char* text, bool error = true)
{
    if (error) leds::error(15000);
    std::lock_guard<std::mutex> lock(mutex);
    copy(shared.notice, text);
    shared.noticeGeneration++;
}

// Every change is logged, so that a connection problem can be understood from outside
static void logLink(Link from, Link to, const char* info)
{
    static const char* const names[] = {"nicht eingerichtet", "wartet auf WLAN", "verbindet", "offline",
                                        "Klipper nicht bereit", "beschäftigt", "online"};
    if (from != to) ESP_LOGI(TAG, "%s -> %s %s", names[static_cast<int>(from)], names[static_cast<int>(to)], info);
}

static void setLink(Link link, const char* info = "")
{
    std::lock_guard<std::mutex> lock(mutex);
    // The last answer may still come when the printer app is already closed
    if (!watching && link != Link::NotConfigured && link != Link::WifiConnecting) return;
    if (link != shared.link && (link == Link::PrinterOffline || link == Link::KlipperNotReady)) leds::error();
    logLink(shared.link, link, info);
    shared.link = link;
    shared.busy = false;
    copy(shared.linkInfo, info);
}

// The last values stay. If there are none yet, a separate note appears.
static void setBusy()
{
    std::lock_guard<std::mutex> lock(mutex);
    if (shared.link == Link::Online) {
        shared.busy = true;
    } else {
        shared.link = Link::PrinterBusy;
    }
}

// Asks Moonraker itself without involving Klipper: is the printer still alive?
static Contact probe(const Config& c)
{
    HttpClient http;
    int status = http.request("GET", baseUrl(c) + "/server/info", headers(c), {}, 4000).status;
    if (status > 0) return Contact::Answered;
    return status == HttpReply::TIMEOUT ? Contact::Connected : Contact::None;
}

// Loads the PNG of the current file and stores it as a finished picture
static bool loadThumbnail(const Config& c, const char* path, bool dark)
{
    HttpClient http;
    HttpReply r = http.request("GET", baseUrl(c) + "/server/files/gcodes/" + urlEncodePath(path), headers(c), {}, 5000,
                               false, MAX_THUMB_BYTES);
    if (r.status != 200) return false;
    const auto* png = reinterpret_cast<const uint8_t*>(r.body.data());
    return decodeThumbnail(png, r.body.size(), workThumb, kit::CARD, dark) &&
           decodeZoom(png, r.body.size(), workZoom, kit::BG, dark);
}

static void publishThumbnail(bool valid)
{
    std::lock_guard<std::mutex> lock(mutex);
    if (valid) {
        memcpy(sharedThumb, workThumb, THUMB_BYTES);
        memcpy(sharedZoom, workZoom, ZOOM_BYTES);
    }
    shared.thumbValid = valid;
    shared.thumbGeneration++;
}

// The light of the Snapmaker U1 only has a white channel. For others all channels are set, missing ones are ignored.
static std::string lightScript(const std::string& object, bool on)
{
    const std::string name = object.substr(object.find(' ') + 1), value = on ? "1" : "0";
    if (object.starts_with("output_pin ")) return "SET_PIN PIN=" + name + " VALUE=" + value;
    if (name == "cavity_led") return "SET_LED LED=" + name + " WHITE=" + value + " SYNC=0";
    return "SET_LED LED=" + name + " RED=" + value + " GREEN=" + value + " BLUE=" + value + " WHITE=" + value + " SYNC=0";
}

static void runCommand(const Request& rq, const PrinterState& s)
{
    if (sys::wifiRssi() == 0) {
        notice(tr(T::msgNoWifi));
        return;
    }
    // The state may have changed since the key was pressed
    const bool filament =
        rq.cmd == Command::ReadRfid || rq.cmd == Command::LoadFilament || rq.cmd == Command::UnloadFilament;
    if (filament && !s.canFeed) return;
    if (filament && (jobActive(s) || feedBusy(s))) {
        notice(tr(T::msgWorking), false);
        return;
    }

    std::string path = "/printer/gcode/script", body = "{}";
    char script[128];
    JsonDocument doc;
    switch (rq.cmd) {
        case Command::Resume: path = "/printer/print/resume"; break;
        case Command::Pause: path = "/printer/print/pause"; break;
        case Command::Cancel: path = "/printer/print/cancel"; break;
        case Command::StartFile:
            path            = "/printer/print/start";
            doc["filename"] = rq.filename;
            break;
        case Command::LightOn:
        case Command::LightOff: doc["script"] = lightScript(s.lightObject, rq.cmd == Command::LightOn); break;
        case Command::ReadRfid:
            body.clear();
            for (int i = 0; i < s.spools; i++) {
                if (s.filament[i].feeder < 0) continue;
                body += (body.empty() ? "" : "\n") + ("FILAMENT_DT_UPDATE CHANNEL=" + std::to_string(s.filament[i].feeder));
            }
            doc["script"] = body;
            break;
        case Command::LoadFilament:
        case Command::UnloadFilament:
            snprintf(script, sizeof(script), "AUTO_FEEDING EXTRUDER=%d %s=1", rq.tool,
                     rq.cmd == Command::LoadFilament ? "LOAD" : "UNLOAD");
            doc["script"] = script;
            break;
        case Command::RunMacro: {
            // By number, the name comes from the stored choice
            if (rq.tool < 0 || rq.tool >= s.macros) return;
            const char* space = strchr(s.macro[rq.tool].object, ' ');
            if (!space) return;
            doc["script"] = space + 1;
            break;
        }
    }
    if (!doc.isNull()) {
        body.clear();
        serializeJson(doc, body);
    }

    Config c      = configGet();
    HttpHeaders h = headers(c);
    h.emplace_back("Content-Type", "application/json");
    HttpClient http;
    HttpReply r = http.request("POST", baseUrl(c) + path, h, body, 4000);
    // If there was no connection, nothing was sent and a second attempt is safe
    if (r.status == HttpReply::NO_CONNECTION) r = http.request("POST", baseUrl(c) + path, h, body, 4000);
    if (r.status == HttpReply::TIMEOUT) {
        // Moonraker only answers when Klipper is done. The command is running nevertheless.
        notice(tr(T::msgSentBusy), false);
    } else if (r.status == HttpReply::NO_CONNECTION) {
        notice(tr(T::msgNotSent));
    } else if (r.status < 0) {
        notice(tr(T::msgNoReply));
    } else {
        JsonDocument reply;
        deserializeJson(reply, r.body);
        const char* error = reply["error"]["message"] | static_cast<const char*>(nullptr);
        // The start command of some printers reports errors with HTTP 200 in the result
        if (!error && reply["result"].is<JsonObject>() && reply["result"]["state"] == "error") {
            error = reply["result"]["message"] | tr(T::msgPrinterError);
        }
        if (error) {
            notice(error);
        } else if (r.status != 200) {
            notice(tr(r.status == 401 ? T::msgApiKey : T::msgRejected));
        }
    }
}

// A task of its own, so that keys work immediately even while the status query is waiting
static void commandTask(void*)
{
    static Request rq;
    static PrinterState s;
    while (true) {
        if (xQueueReceive(requests, &rq, portMAX_DELAY) != pdTRUE) continue;
        moonrakerGet(s);
        runCommand(rq, s);
        xTaskNotifyGive(pollTask);  // query the new state right away
    }
}

// Builds the status query from the object list of the printer. While Klipper is starting, the list is incomplete: then
// the query is only used once and "complete" stays false.
static bool prepareQuery(const Config& c, const HttpReply& r, PrinterLayout& layout, std::string& query, bool& complete)
{
    std::vector<std::string> objects;
    if (r.status != 200) {
        // The printer answers, but not to this question: ask for the usual objects, it leaves out what is missing
        if (r.status < 0 || r.status == 401 || r.status == 503) return false;
        layout   = guessLayout();
        complete = false;
    } else {
        complete = parseObjects(r.body.data(), r.body.size(), objects);
        layout   = detectLayout(objects);
    }
    applyChoice(c.printerChoice, layout);
    query = statusQuery(layout, urlEncodePath);
    return true;
}

// Asks Spoolman through Moonraker for one more spool. false if there is nothing left to ask
static bool loadSpool(HttpClient& http, const Config& c, SpoolBook& book, const PrinterState& s, int timeoutMs)
{
    const int id = book.missing(s);
    if (!id) return false;
    HttpHeaders h = headers(c);
    h.emplace_back("Content-Type", "application/json");
    Filament data;
    const HttpReply r = http.request("POST", baseUrl(c) + "/server/spoolman/proxy", h, spoolRequest(id), timeoutMs, true);
    book.store(id, r.ok() && parseSpool(r.body.data(), r.body.size(), data), data);
    return true;
}

static void loadActiveSpool(HttpClient& http, const Config& c, SpoolBook& book, int timeoutMs)
{
    const HttpReply r = http.request("GET", baseUrl(c) + "/server/spoolman/spool_id", headers(c), {}, timeoutMs, true);
    book.activeKnown  = r.ok() && parseActiveSpool(r.body.data(), r.body.size(), book.active);
}

static void networkTask(void*)
{
    static PrinterState s;
    static FileInfo info;
    static char infoFile[256] = "?";
    bool dark       = kit::dark();  // design the picture was computed for
    bool infoLoaded = true, historyLoaded = false, thumbLoaded = true, wasOnline = false;
    LinkMonitor monitor;
    int infoTries = 0, historyTries = 0;
    uint32_t lastTry = 0, lastHistory = 0;
    uint32_t lastWifiOk = 0;
    uint32_t seen       = ~generation.load();
    uint32_t visited    = visit;
    PrinterLayout layout;    // what is shown of this printer
    SpoolBook book;
    uint32_t lastActive = 0;
    bool askActive      = true;  // Moonraker knows Spoolman
    std::string query;       // status query matching the layout
    bool queryValid = false;
    Config c;

    // Hands the state that was read to the display. false if it is no longer valid.
    auto publish = [&]() {
        std::lock_guard<std::mutex> lock(mutex);
        if (seen != generation || visited != visit) return false;
        // Keep fields that do not come from the status query
        s.thumbGeneration  = shared.thumbGeneration;
        s.thumbValid       = shared.thumbValid;
        s.noticeGeneration = shared.noticeGeneration;
        memcpy(s.notice, shared.notice, sizeof(s.notice));
        logLink(shared.link, s.link, "");
        shared      = s;
        shared.busy = false;
        return true;
    };

    while (true) {
        // Waits until the next query, goes on immediately after a command or when the printer app opens
        ulTaskNotifyTake(pdTRUE, watching ? pdMS_TO_TICKS(POLL_MS) : portMAX_DELAY);

        if (seen != generation) {  // address changed: start over
            seen = generation;
            c    = configGet();
            pollHttp.close();
            monitor.alive(now());
            queryValid    = false;
            wasOnline     = false;
            historyLoaded = false;
            book          = SpoolBook();
            askActive     = true;
            strcpy(infoFile, "?");
            {
                std::lock_guard<std::mutex> lock(mutex);
                const PrinterState old  = shared;
                shared                  = PrinterState();
                shared.noticeGeneration = old.noticeGeneration;
                shared.thumbGeneration  = old.thumbGeneration + 1;
            }
            setLink(c.printerHost.empty() ? Link::NotConfigured : Link::WifiConnecting);
        }
        if (c.printerHost.empty()) continue;
        if (visited != visit) {
            visited = visit;
            monitor.alive(now());
            queryValid = false;
            wasOnline  = false;
            book       = SpoolBook();  // the weights change
            askActive  = true;
        }
        if (!watching) {
            pollHttp.close();
            continue;
        }

        if (sys::wifiRssi() == 0) {
            // Do not show short interruptions of the Wi-Fi
            if (!wasOnline || now() - lastWifiOk >= 10000) setLink(Link::WifiConnecting, sys::wifiError().c_str());
            monitor.alive(now());  // the time only starts once Wi-Fi is up
            continue;
        }
        lastWifiOk = now();
        if (!wasOnline) {
            std::lock_guard<std::mutex> lock(mutex);
            if (shared.link == Link::WifiConnecting) {
                shared.link        = Link::PrinterConnecting;
                shared.linkInfo[0] = 0;
            }
        }

        const HttpHeaders h = headers(c);
        auto get            = [&](const std::string& path) {
            return pollHttp.request("GET", baseUrl(c) + path, h, {}, STATUS_TIMEOUT_MS, true);
        };
        HttpReply r;
        bool asked = queryValid;
        if (!asked) {
            r     = get("/printer/objects/list");
            asked = prepareQuery(c, r, layout, query, queryValid);
        }
        if (asked) r = get(query);
        if (visited != visit) continue;
        if (r.status != 200 || !parseStatus(r.body.data(), r.body.size(), layout, s)) {
            // After a restart the printer may be equipped differently. If it is only busy, everything stays the same.
            if (r.status != HttpReply::TIMEOUT) queryValid = false;
            if (r.status == 503) {  // Moonraker is running, but Klipper is not
                monitor.failed(now(), Contact::Answered);
                if (!wasOnline || monitor.klipperGone(now())) setLink(Link::KlipperNotReady);
                continue;
            }
            const int status = r.status;
            if (status > 0) pollHttp.close();
            Contact contact = status > 0 ? Contact::Answered : probe(c);
            if (seen != generation || visited != visit) continue;  // was still meant for the old address
            const T reason = status == 401                       ? T::msgApiKey
                             : contact == Contact::None      ? T::noConnection
                             : contact == Contact::Connected ? T::noReply
                                                             : T::printerBusy;
            const int rssi = sys::wifiRssi();
            ESP_LOGW(TAG, "%s: %d, %u Bytes, %s, WLAN %d dBm", asked ? "Statusabfrage" : "Objektliste", status,
                     static_cast<unsigned>(r.body.size()), tr(reason), rssi);
            const bool failed = monitor.failed(now(), contact);
            // There are no values that could stay when connecting for the first time: report earlier
            if (failed || status == 401 || (!wasOnline && monitor.failures >= 2)) {
                char cause[72], text[96];
                snprintf(cause, sizeof(cause), tr(T::errorCode), tr(reason), status);
                snprintf(text, sizeof(text), tr(T::wifiSignal), cause, rssi);
                setLink(Link::PrinterOffline, text);
            } else if (contact != Contact::None && monitor.busy(now())) {
                setBusy();
            }
            continue;
        }
        if (s.link != Link::Online) queryValid = false;
        monitor.alive(now());
        wasOnline = true;

        // New file: load slicer information and picture (try several times after errors)
        if (strcmp(infoFile, s.filename)) {
            copy(infoFile, s.filename);
            info       = FileInfo();
            infoLoaded = thumbLoaded = !s.filename[0];
            infoTries                = 0;
            lastTry                  = now() - 5000;
            historyLoaded            = false;
            historyTries             = 0;
            publishThumbnail(false);
        }
        if (dark != kit::dark()) {  // background and outline no longer match
            dark        = kit::dark();
            thumbLoaded = !s.filename[0];
            infoTries   = 0;
            lastTry     = now() - 5000;
            publishThumbnail(false);
        }
        if (s.filename[0]) copy(s.lastFile, s.filename);
        applyFileInfo(s, info);
        const bool wantsActive = wantsActiveSpool(layout, s);
        book.apply(layout, s);
        // Show the values first: file information, picture and history may take longer or be missing
        if (!publish()) continue;

        bool more = false;
        if ((!infoLoaded || !thumbLoaded) && infoTries < 20 && now() - lastTry >= (infoTries < 5 ? 5000u : 60000u)) {
            lastTry = now();
            infoTries++;
            if (!infoLoaded) {
                r          = get("/server/files/metadata?filename=" + urlEncodePath(s.filename));
                infoLoaded = r.status == 200 && parseMetadata(r.body.data(), r.body.size(), s.filename, info);
                more       = infoLoaded;
            }
            if (infoLoaded && !thumbLoaded) {
                thumbLoaded = !info.thumbPath[0] || loadThumbnail(c, info.thumbPath, dark);
                if (thumbLoaded && info.thumbPath[0]) publishThumbnail(true);
            }
        }

        // Without a current file "Start" begins the last job from the history
        if (!s.filename[0] && !historyLoaded && historyTries < 20 &&
            (!historyTries || now() - lastHistory >= (historyTries < 5 ? 5000u : 60000u))) {
            lastHistory = now();
            historyTries++;
            r             = get("/server/history/list?limit=1&order=desc");
            historyLoaded = r.status == 200 && parseLastJob(r.body.data(), r.body.size(), s.lastFile, sizeof(s.lastFile));
            more |= historyLoaded;
        }
        if (wantsActive && askActive && (!book.activeKnown || now() - lastActive >= 10000)) {
            lastActive = now();
            loadActiveSpool(pollHttp, c, book, STATUS_TIMEOUT_MS);
            askActive = book.activeKnown;  // without Spoolman it stays at one question
        } else if (loadSpool(pollHttp, c, book, s, STATUS_TIMEOUT_MS)) {
            book.apply(layout, s);
            more = true;
        }
        if (more) {
            applyFileInfo(s, info);
            publish();
        }
    }
}

bool moonrakerFetch(PrinterState& out)
{
    const Config c      = configGet();
    const HttpHeaders h = headers(c);
    HttpClient http;
    PrinterLayout layout;
    std::string query;
    bool complete = false;
    HttpReply r   = http.request("GET", baseUrl(c) + "/printer/objects/list", h, {}, 4000, true);
    if (!prepareQuery(c, r, layout, query, complete)) return false;
    r = http.request("GET", baseUrl(c) + query, h, {}, 4000, true);
    if (!r.ok() || !parseStatus(r.body.data(), r.body.size(), layout, out)) return false;
    SpoolBook book;
    if (wantsActiveSpool(layout, out)) loadActiveSpool(http, c, book, 2000);
    book.apply(layout, out);
    // The assistant is waiting for the answer
    for (const uint32_t start = now(); now() - start < 3000 && loadSpool(http, c, book, out, 1500);) {}
    book.apply(layout, out);
    if (out.filename[0]) {
        FileInfo info;
        r = http.request("GET", baseUrl(c) + "/server/files/metadata?filename=" + urlEncodePath(out.filename), h, {}, 3000);
        if (r.ok()) parseMetadata(r.body.data(), r.body.size(), out.filename, info);
        applyFileInfo(out, info);
    }
    return true;
}

void moonrakerBegin()
{
    if (requests) return;
    auto psram  = [](size_t n) { return static_cast<uint16_t*>(heap_caps_malloc(n, MALLOC_CAP_SPIRAM)); };
    sharedThumb = psram(THUMB_BYTES);
    workThumb   = psram(THUMB_BYTES);
    sharedZoom  = psram(ZOOM_BYTES);
    workZoom    = psram(ZOOM_BYTES);
    requests    = xQueueCreate(4, sizeof(Request));
    if (!sharedThumb || !workThumb || !sharedZoom || !workZoom || !requests) {
        ESP_LOGE(TAG, "zu wenig Speicher");
        return;
    }
    xTaskCreatePinnedToCoreWithCaps(networkTask, "drucker", 12 * 1024, nullptr, 1, &pollTask, 0, MALLOC_CAP_SPIRAM);
    xTaskCreatePinnedToCoreWithCaps(commandTask, "druckbefehl", 10 * 1024, nullptr, 1, nullptr, 0, MALLOC_CAP_SPIRAM);
    xTaskNotifyGive(pollTask);  // reads the address, so that the printer app knows immediately whether there is one
}

void moonrakerWatch(bool on)
{
    {
        std::lock_guard<std::mutex> lock(mutex);
        if (watching == on) return;
        watching = on;
        visit++;
        // Do not show old values until the printer has answered
        if (shared.link != Link::NotConfigured) shared.link = Link::PrinterConnecting;
        shared.busy = false;
    }
    if (pollTask) xTaskNotifyGive(pollTask);
}

void moonrakerReconfigure()
{
    generation++;
    if (pollTask) xTaskNotifyGive(pollTask);
}

void moonrakerGet(PrinterState& out, uint16_t* thumb, uint16_t* zoom)
{
    std::lock_guard<std::mutex> lock(mutex);
    if (thumb && zoom && shared.thumbValid && shared.thumbGeneration != out.thumbGeneration) {
        memcpy(thumb, sharedThumb, THUMB_BYTES);
        memcpy(zoom, sharedZoom, ZOOM_BYTES);
    }
    out = shared;
}

void moonrakerSend(Command cmd, const char* filename, int tool)
{
    static Request rq;
    static std::mutex sendMutex;
    std::lock_guard<std::mutex> lock(sendMutex);
    rq.cmd  = cmd;
    rq.tool = tool;
    copy(rq.filename, filename ? filename : "");
    if (!requests || xQueueSend(requests, &rq, 0) != pdTRUE) notice(tr(T::msgWait), false);
}
