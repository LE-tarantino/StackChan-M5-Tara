// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// Setup page for a phone or PC in the same Wi-Fi. It only runs while the QR code is visible and requires the six-digit
// code from the address. It never gives out stored keys, at most their last four characters.
#include "core/big_json.h"
#include "core/config.h"
#include "core/entity_codec.h"
#include "core/secrets.h"
#include "core/sys.h"
#include "core/texts.h"
#include "core/timezones.h"
#include "device/card.h"
#include "home/home_client.h"
#include "home/home_pages.h"
#include "net/http.h"
#include "net/http_body.h"
#include "notes/notes.h"
#include "printer/moonraker_parse.h"
#include "printer/printer_layout.h"
#include "setup_settings.h"
#include <ArduinoJson.h>
#include <algorithm>
#include <atomic>
#include <cstring>
#include <ctime>
#include <esp_heap_caps.h>
#include <esp_http_server.h>
#include <esp_log.h>
#include <esp_random.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>

static const char* TAG = "tara-setup";

extern const char pageStart[] asm("_binary_setup_page_html_start");
extern const char pageEnd[] asm("_binary_setup_page_html_end");

static constexpr size_t MAX_BODY    = 40 * 1024;
static constexpr size_t MAX_STATES  = 3 * 1024 * 1024;  // large installations deliver more than a megabyte
static constexpr size_t MAX_KEY     = 512;
static constexpr int MAX_WRONG_CODE = 20;

static std::atomic<unsigned> generation{0}, saves{0};
static httpd_handle_t server;
static std::string code;
static std::atomic<int> wrongCodes{0};
static SemaphoreHandle_t stopped;  // taken while a server is running or still being stopped

static void replaceOnce(std::string& text, const char* mark, const std::string& value)
{
    if (size_t at = text.find(mark); at != std::string::npos) text.replace(at, strlen(mark), value);
}

static esp_err_t sendJson(httpd_req_t* req, const std::string& text)
{
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, text.data(), text.size());
}

static esp_err_t sendError(httpd_req_t* req, const char* reason)
{
    httpd_resp_set_status(req, "400 Bad Request");
    return sendJson(req, std::string("{\"error\":\"") + reason + "\"}");
}

// Checks the code and returns the rest of the path
static bool authorized(httpd_req_t* req, std::string& path)
{
    const std::string uri = req->uri;
    const std::string own = "/" + code;
    if (wrongCodes < MAX_WRONG_CODE && uri.compare(0, own.size(), own) == 0 &&
        (uri.size() == own.size() || uri[own.size()] == '/')) {
        path = uri.substr(own.size());
        return true;
    }
    // Browsers ask for an icon on their own, that does not count as a guess
    if (uri != "/favicon.ico") wrongCodes++;
    httpd_resp_send_err(req, HTTPD_404_NOT_FOUND, "404");
    return false;
}

static void keyHint(JsonObject keys, const char* name, const std::string& value)
{
    if (value.empty()) {
        keys[name] = nullptr;
    } else {
        keys[name] = value.size() > 12 ? value.substr(value.size() - 4) : std::string();
    }
}

// Where messages are sent to. The device generated this key itself, the senders need it in plain text.
static void addNotify(const Config& c, JsonDocument& doc)
{
    if (!c.receivesNotes()) return;
    doc["notify"]     = "http://" + sys::wifiIp() + ":" + std::to_string(NOTE_PORT) + "/notify";
    doc["notify_key"] = c.noteKey;
}

// What the clock of the device shows
static void addClock(JsonObject out)
{
    char text[16];
    const time_t now = time(nullptr);
    struct tm t;
    localtime_r(&now, &t);
    strftime(text, sizeof(text), "%Y-%m-%d", &t);
    out["day"] = text;
    strftime(text, sizeof(text), "%H:%M", &t);
    out["time"] = text;
}

static esp_err_t sendPage(httpd_req_t* req)
{
    const Config c = configGet();
    JsonDocument doc;
    doc["ha_url"]  = c.haUrl;
    doc["printer"] = c.printerHost.empty() ? std::string() : c.printerHost + ":" + std::to_string(c.printerPort);
    doc["max"]     = HA_MAX_DEVICES;
    addNotify(c, doc);
    describeSettings(c, doc.as<JsonObject>());
    doc["set"]["volume"] = std::clamp(sys::volume(), VOLUME_MIN, 100);
    doc["set"]["zone"]   = zoneName(sys::timezoneRule());
    addClock(doc["set"]);
    JsonObject device    = doc["device"].to<JsonObject>();
    device["wifi"]       = sys::wifiSsid();
    device["rssi"]       = sys::wifiRssi();
    device["ip"]         = sys::wifiIp();
    device["asks"]       = sys::phraseAsks();
    device["version"]    = sys::version();
    // Without a choice of the user the page only knows that everything is recognized
    if (!c.printerChoice.empty()) doc["layout"] = serialized(c.printerChoice);
    std::vector<HomeEntity> known;  // with rooms as soon as the connection is up
    unsigned seen = 0;
    homeGet(known, seen);
    JsonArray rooms = doc["rooms"].to<JsonArray>(), list = doc["devices"].to<JsonArray>();
    const HomeEntity* last = nullptr;
    std::vector<int> place(c.haDevices.size());  // in the list for the page, by number of the device
    for (const HomeEntity& e : known) {
        if (!e.room.empty() && (!last || last->room != e.room)) {
            JsonArray room = rooms.add<JsonArray>();
            room.add(e.room);
            room.add(e.floor);
        }
        last           = &e;
        JsonArray item = list.add<JsonArray>();
        item.add(e.entity);
        item.add(e.name);
        if (!e.room.empty()) item.add(rooms.size() - 1);
        if (e.number > 0 && e.number <= static_cast<int>(place.size())) place[e.number - 1] = list.size();
    }
    // Only just changed, the connection does not know the new choice yet
    if (known.size() != c.haDevices.size()) {
        rooms.clear();
        list.clear();
        for (size_t i = 0; i < c.haDevices.size(); i++) {
            list.add<JsonArray>().add(c.haDevices[i]);
            place[i] = i + 1;
        }
    }
    JsonDocument stored;
    std::string pages;
    if (!c.haPages.empty() && !deserializeJson(stored, c.haPages) &&
        renumberHomePages(stored.as<JsonVariantConst>(), place, pages) && !pages.empty()) {
        doc["home"] = serialized(pages);
    }
    JsonObject keys = doc["keys"].to<JsonObject>();
    keyHint(keys, "ha_token", c.haToken);
    keyHint(keys, "openai", c.openaiKey);
    keyHint(keys, "printer_key", c.printerKey);
    std::string json;
    serializeJson(doc, json);
    // A device name must not end the script element
    for (size_t at = 0; (at = json.find('<', at)) != std::string::npos;) json.replace(at, 1, "\\u003c");

    std::string page(pageStart, strnlen(pageStart, pageEnd - pageStart));
    static const char* const LANG[LANGUAGE_COUNT] = {"de", "en", "fr", "es", "pt-PT", "pt-BR"};
    replaceOnce(page, "{{lang}}", LANG[c.language]);
    replaceOnce(page, "{{data}}", json);
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    httpd_resp_set_hdr(req, "Referrer-Policy", "no-referrer");
    httpd_resp_set_hdr(req, "X-Frame-Options", "DENY");
    return httpd_resp_send(req, page.data(), page.size());
}

static std::string trimmed(const char* text)
{
    std::string s = text ? text : "";
    while (!s.empty() && isspace(static_cast<unsigned char>(s.back()))) s.pop_back();
    size_t start = 0;
    while (start < s.size() && isspace(static_cast<unsigned char>(s[start]))) start++;
    return s.substr(start);
}

// Only characters that are allowed in a header line
static bool validKey(const std::string& key)
{
    for (unsigned char c : key) {
        if (c <= ' ' || c > '~') return false;
    }
    return key.size() <= MAX_KEY;
}

static bool validHost(const std::string& host)
{
    if (host.empty() || host.size() > 200) return false;
    for (unsigned char c : host) {
        if (!isalnum(c) && c != '.' && c != '-' && c != '_') return false;
    }
    return true;
}

// Splits "name:1234", without a port the variable port stays unchanged
static bool splitPort(std::string& host, int& port)
{
    const size_t colon = host.find(':');
    if (colon == std::string::npos) return validHost(host);
    const std::string digits = host.substr(colon + 1);
    if (digits.empty() || digits.size() > 5 || digits.find_first_not_of("0123456789") != std::string::npos) return false;
    port = atoi(digits.c_str());
    host.resize(colon);
    return validHost(host) && port >= 1 && port <= 65535;
}

// Adds http:// and the usual port, paths are dropped
static bool normalizeHaUrl(std::string& url)
{
    if (url.empty()) return true;
    std::string scheme = "http://";
    if (const size_t at = url.find("://"); at != std::string::npos) {
        scheme = url.substr(0, at + 3);
        url    = url.substr(at + 3);
        for (char& c : scheme) c = tolower(static_cast<unsigned char>(c));
        if (scheme != "http://" && scheme != "https://") return false;
    }
    url      = url.substr(0, url.find('/'));
    int port = scheme == "https://" ? 443 : 8123;
    if (!splitPort(url, port)) return false;
    url = scheme + url + (scheme == "https://" && port == 443 ? "" : ":" + std::to_string(port));
    return true;
}

// Settings that are not part of Config
struct DeviceChanges {
    int volume       = 0;        // 0 = unchanged
    const char* zone = nullptr;  // rule
    time_t clock     = 0;
    std::string day, time;  // entered by hand, in the time zone of the device
};

static bool readDeviceChanges(JsonObjectConst set, DeviceChanges& out)
{
    if (!set["volume"].isNull()) {
        out.volume = set["volume"] | 0;
        if (out.volume < VOLUME_MIN || out.volume > 100) return false;
    }
    if (!set["zone"].isNull() && !(out.zone = zoneRule(set["zone"] | ""))) return false;
    if (!set["clock"].isNull()) {
        out.clock = set["clock"] | static_cast<int64_t>(0);
        if (out.clock < 1767225600 || out.clock >= 4102444800) return false;  // 2026 to 2099 as on the device
    }
    out.day  = set["day"] | "";
    out.time = set["time"] | "";
    struct tm unused;
    if (!readClock(out.day, out.time, unused)) return false;
    return true;
}

static void applyDeviceChanges(const DeviceChanges& d)
{
    if (d.volume) sys::setVolume(d.volume);
    if (d.zone) sys::setTimezone(d.zone);
    if (d.clock) {
        struct tm t;
        localtime_r(&d.clock, &t);
        sys::setClock(t.tm_year + 1900, t.tm_mon + 1, t.tm_mday, t.tm_hour, t.tm_min, t.tm_sec);
    } else if (!d.day.empty() || !d.time.empty()) {
        const time_t now = time(nullptr);
        struct tm t;
        localtime_r(&now, &t);
        readClock(d.day, d.time, t);
        sys::setClock(t.tm_year + 1900, t.tm_mon + 1, t.tm_mday, t.tm_hour, t.tm_min, t.tm_sec);
    }
}

static esp_err_t save(httpd_req_t* req)
{
    if (req->content_len == 0 || req->content_len > MAX_BODY) return sendError(req, "store");
    std::string body(req->content_len, '\0');
    if (!receiveBody(req, body)) return ESP_FAIL;
    JsonDocument doc;
    if (deserializeJson(doc, body)) return sendError(req, "store");

    std::string haUrl   = trimmed(doc["ha_url"]);
    std::string printer = trimmed(doc["printer"]);
    int printerPort     = 7125;
    if (!normalizeHaUrl(haUrl)) return sendError(req, "url");
    if (printer.compare(0, 7, "http://") == 0) printer = printer.substr(7);
    while (!printer.empty() && printer.back() == '/') printer.pop_back();
    if (!printer.empty() && !splitPort(printer, printerPort)) return sendError(req, "printer");
    const std::string haToken = trimmed(doc["ha_token"]), openai = trimmed(doc["openai"]),
                      printerKey = trimmed(doc["printer_key"]);
    for (const auto* key : {&haToken, &openai, &printerKey}) {
        if (!validKey(*key)) return sendError(req, "key");
    }
    std::vector<std::string> devices;
    std::vector<int> number;  // of every device that was sent, 0 = not taken
    for (JsonVariantConst item : doc["devices"].as<JsonArrayConst>()) {
        const std::string id = item | "";
        const bool taken = validEntity(id) && devices.size() < HA_MAX_DEVICES;
        if (taken) devices.push_back(id);
        number.push_back(taken ? devices.size() : 0);
    }
    std::string homeChoice;
    if (!renumberHomePages(doc["home"], number, homeChoice)) return sendError(req, "home");

    // Missing as long as the values of the printer were not loaded, then the choice stays
    std::string choice;
    if (!doc["layout"].isNull() && !validChoice(doc["layout"], choice)) return sendError(req, "layout");

    const JsonObjectConst set = doc["set"];
    const Config before       = configGet();
    Config checked            = before;
    DeviceChanges device;
    if (!applySettings(set, checked) || !readDeviceChanges(set, device)) return sendError(req, "settings");
    if (checked.noteOnCard && !before.noteOnCard && card::info().state != card::State::Ready) return sendError(req, "card");
    if (checked.visible(APP_CAMERA) && !before.visible(APP_CAMERA) && card::info().state != card::State::Ready) return sendError(req, "camera");
    auto erase = [&doc](const char* key) {
        for (JsonVariantConst item : doc["erase"].as<JsonArrayConst>()) {
            if (item == key) return true;
        }
        return false;
    };

    bool homeDropped = false, printerDropped = false;
    const bool ok = configUpdate([&](Config& c) {
        applySettings(set, c);
        if (c.noteReceive && c.noteKey.empty()) c.noteKey = noteKeyCreate();
        c.haDevices    = devices;
        c.haPages      = homeChoice;
        homeDropped    = setHomeAddress(c, haUrl) && haToken.empty();
        printerDropped = setPrinterAddress(c, printer, printerPort) && printerKey.empty();
        if (!doc["layout"].isNull()) c.printerChoice = choice;
        if (erase("ha_token")) c.haToken.clear();
        if (erase("openai")) c.openaiKey.clear();
        if (erase("printer_key")) c.printerKey.clear();
        // Empty key fields mean: nothing changed
        if (!haToken.empty()) c.haToken = haToken;
        if (!openai.empty()) c.openaiKey = openai;
        if (!printerKey.empty()) c.printerKey = printerKey;
    });
    const Config after = configGet();
    if (before.ntp != after.ntp || before.timeServers != after.timeServers) sys::applyNtp();
    // What is still unread would otherwise stay lit
    if (!after.visible(APP_NOTES)) notesMarkAllRead();
    applyDeviceChanges(device);
    saves++;
    if (!ok) return sendError(req, "store");
    JsonDocument result;
    result["ok"]      = true;
    JsonArray dropped = result["dropped"].to<JsonArray>();
    if (homeDropped) dropped.add("ha_token");
    if (printerDropped) dropped.add("printer_key");
    addNotify(after, result);
    addClock(result.as<JsonObject>());
    std::string text;
    serializeJson(result, text);
    const esp_err_t err = sendJson(req, text);
    // Closes the QR page on the device, but not while a key is still missing
    if ((doc["final"] | false) && !homeDropped && !printerDropped) generation++;
    return err;
}

static esp_err_t entities(httpd_req_t* req)
{
    const Config c = configGet();
    if (c.haUrl.empty() || c.haToken.empty()) return sendError(req, "ha_config");
    // The list is still useful without rooms
    JsonDocument areas(bigJson());
    if (homeRender(c, areasRequest(1), areas, 8000) != HomeReply::Ok) areas.clear();
    HttpClient http;
    HttpReply reply = http.request("GET", c.haUrl + "/api/states", {{"Authorization", "Bearer " + c.haToken}}, {}, 15000,
                                   false, MAX_STATES);
    if (reply.status == 401 || reply.status == 403) return sendError(req, "ha_auth");
    if (reply.status == HttpReply::BROKEN) return sendError(req, "ha_data");
    if (!reply.ok()) return sendError(req, "ha_net");
    const std::string list = deviceChoice(areas.as<JsonVariantConst>(), std::move(reply.body));
    ESP_LOGI(TAG, "Geräteliste: %u Byte, intern frei %u, kleinster Wert %u", static_cast<unsigned>(list.size()),
             static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)),
             static_cast<unsigned>(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL)));
    return list.empty() ? sendError(req, "ha_data") : sendJson(req, list);
}

// Everything the printer reports, and what of it is recognized
static esp_err_t printerValues(httpd_req_t* req)
{
    const Config c = configGet();
    if (c.printerHost.empty()) return sendError(req, "pr_config");
    const std::string base = "http://" + c.printerHost + ":" + std::to_string(c.printerPort);
    HttpHeaders headers    = {{"Content-Type", "application/json"}};
    if (!c.printerKey.empty()) headers.emplace_back("X-Api-Key", c.printerKey);
    HttpClient http;
    HttpReply reply = http.request("GET", base + "/printer/objects/list", headers, {}, 10000, true);
    if (reply.status == 401) return sendError(req, "pr_auth");
    std::vector<std::string> objects;
    if (!reply.ok() || !parseObjects(reply.body.data(), reply.body.size(), objects)) return sendError(req, "pr_net");
    const PrinterLayout layout = detectLayout(objects);

    // Without spools of its own the printer may at least know Spoolman
    bool spoolman = false;
    if (layout.source == SpoolSource::Spoolman || layout.source == SpoolSource::Macros) {
        int active;
        reply    = http.request("GET", base + "/server/spoolman/spool_id", headers, {}, 5000, true);
        spoolman = reply.ok() && parseActiveSpool(reply.body.data(), reply.body.size(), active);
    }

    // Large and of no use here
    static const char* const SKIP[] = {"configfile", "gcode", "bed_mesh", "exclude_object", "stepper_enable", "query_endstops",
                                       "webhooks"};
    JsonDocument doc(bigJson());
    JsonObject wanted = doc["objects"].to<JsonObject>();
    for (const std::string& o : objects) {
        if (std::none_of(std::begin(SKIP), std::end(SKIP), [&](const char* s) { return o == s; })) wanted[o] = nullptr;
    }
    std::string body;
    serializeJson(doc, body);
    reply = http.request("POST", base + "/printer/objects/query", headers, body, 15000, false, MAX_STATES);
    if (reply.status == HttpReply::BROKEN) return sendError(req, "pr_data");
    if (!reply.ok() || reply.body.empty() || reply.body[0] != '{') return sendError(req, "pr_net");

    // The answer can be large, therefore it is passed on as it is
    doc.clear();
    describeLayout(layout, doc.to<JsonObject>());
    if (spoolman) doc["spoolman"] = true;
    std::string head;
    serializeJson(doc, head);
    head = "{\"auto\":" + head + ",\"reply\":";
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    esp_err_t err = httpd_resp_send_chunk(req, head.data(), head.size());
    if (err == ESP_OK) err = httpd_resp_send_chunk(req, reply.body.data(), reply.body.size());
    if (err == ESP_OK) err = httpd_resp_send_chunk(req, "}", 1);
    if (err == ESP_OK) err = httpd_resp_send_chunk(req, nullptr, 0);
    return err;
}

static void addSpace(JsonArray out, uint64_t total, uint64_t used)
{
    out.add(total);
    out.add(used);
}

// What an app keeps in the device: name of the unit on the page, number and bytes
static void addContent(JsonArray out, App app, const char* unit, size_t count, std::initializer_list<const char*> entries)
{
    size_t bytes = 0;
    for (const char* entry : entries) bytes += secrets::size(entry, secrets::Area::Apps);
    JsonArray item = out.add<JsonArray>();
    item.add(static_cast<int>(app));
    item.add(unit);
    item.add(count);
    item.add(bytes);
}

static esp_err_t storage(httpd_req_t* req)
{
    static const char* const STATES[] = {"unknown", "none", "unreadable", "ready", "formatting"};
    JsonDocument doc;
    if (const sys::Space apps = sys::appsSpace(); apps.total) {
        addSpace(doc["apps"].to<JsonArray>(), apps.total, apps.used);
        const Config c    = configGet();
        JsonArray content = doc["content"].to<JsonArray>();
        addContent(content, APP_HOME, "devices", c.haDevices.size(), {"home"});
        addContent(content, APP_PRINTER, "printers", c.printerHost.empty() ? 0 : 1, {"printer"});
        addContent(content, APP_CAMERA, "", 0, {"camera"});  // only its settings
        addContent(content, APP_NOTES, "notes", notesOnCard() && notesKnown(NotesPlace::Card) ? 0 : notesGet().size(), {"notes", "messages"});
    }
    const card::Info info = card::info();
    doc["card"]           = STATES[static_cast<int>(info.state)];
    if (info.state == card::State::Ready) addSpace(doc["space"].to<JsonArray>(), info.total, info.used);
    if (info.formatFailed) doc["failed"] = true;
    std::string text;
    serializeJson(doc, text);
    return sendJson(req, text);
}

static esp_err_t folders(httpd_req_t* req)
{
    std::vector<card::Folder> found;
    bool more = false;
    if (!card::folders(found, more)) return sendError(req, "folders");
    JsonDocument doc(bigJson());
    JsonArray list = doc["list"].to<JsonArray>();
    for (const card::Folder& f : found) {
        JsonArray item = list.add<JsonArray>();
        item.add(f.name);
        item.add(f.depth);
        const bool notes = f.app == APP_NOTES && notesOnCard() && notesKnown(NotesPlace::Card);  // all in one file
        item.add(notes ? "notes" : f.app == APP_CAMERA ? "photos" : "files");
        item.add(notes ? notesGet().size() : f.app == APP_CAMERA ? f.photos : f.files);
        item.add(f.bytes);
        if (f.partial) item.add(true);
    }
    if (more) doc["more"] = true;
    std::string text;
    serializeJson(doc, text);
    return sendJson(req, text);
}

static esp_err_t onGet(httpd_req_t* req)
{
    std::string path;
    if (!authorized(req, path)) return ESP_OK;
    if (path == "/entities") return entities(req);
    if (path == "/storage") return storage(req);
    if (path == "/storage/folders") return folders(req);
    return path == "/printer" ? printerValues(req) : sendPage(req);
}

static esp_err_t onPost(httpd_req_t* req)
{
    std::string path;
    if (!authorized(req, path)) return ESP_OK;
    if (path == "/storage/format") {
        card::format();
        return storage(req);
    }
    return save(req);
}

namespace sys {

std::string setupStart()
{
    const std::string ip = wifiIp();
    if (ip.empty()) return "";
    if (!stopped) {
        stopped = xSemaphoreCreateBinary();
        xSemaphoreGive(stopped);
    }
    // A server that was just stopped may still be waiting for Home Assistant
    if (xSemaphoreTake(stopped, pdMS_TO_TICKS(500)) != pdTRUE) return "";

    code.clear();
    for (int i = 0; i < 6; i++) code += static_cast<char>('0' + esp_random() % 10);
    wrongCodes = 0;

    httpd_config_t config   = HTTPD_DEFAULT_CONFIG();
    config.stack_size       = 10 * 1024;  // Home Assistant may run over HTTPS
    config.uri_match_fn     = httpd_uri_match_wildcard;
    config.lru_purge_enable = true;
    config.ctrl_port        = 32769;
    if (httpd_start(&server, &config) != ESP_OK) {
        ESP_LOGE(TAG, "Server startet nicht");
        server = nullptr;
        xSemaphoreGive(stopped);
        return "";
    }
    const httpd_uri_t get  = {.uri = "/*", .method = HTTP_GET, .handler = onGet, .user_ctx = nullptr};
    const httpd_uri_t post = {.uri = "/*", .method = HTTP_POST, .handler = onPost, .user_ctx = nullptr};
    httpd_register_uri_handler(server, &get);
    httpd_register_uri_handler(server, &post);
    return "http://" + ip + "/" + code;
}

void setupStop()
{
    if (!server) return;
    httpd_handle_t old = server;
    server             = nullptr;
    // httpd_stop waits for running requests, that must not stop the user interface
    auto stop = [](void* param) {
        httpd_stop(param);
        xSemaphoreGive(stopped);
        vTaskDelete(nullptr);
    };
    if (xTaskCreate(stop, "setup-stop", 3072, old, 2, nullptr) != pdPASS) {
        httpd_stop(old);
        xSemaphoreGive(stopped);
    }
}

unsigned setupGeneration()
{
    return generation;
}

unsigned setupSaves()
{
    return saves;
}

}  // namespace sys
