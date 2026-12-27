// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// Receiving in the own Wi-Fi (POST /notify), off by default
#include "core/config.h"
#include "net/http_body.h"
#include "notes.h"
#include <esp_heap_caps.h>
#include <esp_http_server.h>
#include <esp_log.h>
#include <esp_netif.h>
#include <esp_random.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/idf_additions.h>
#include <freertos/task.h>

static const char* TAG = "tara-notes";

static constexpr size_t MAX_BODY       = 4 * 1024;
static constexpr int MAX_WRONG_KEYS    = 10;
static constexpr uint32_t LOCK_MS      = 60000;  // how long further keys are not checked after too many wrong ones
static constexpr size_t KEY_SIZE       = 24;

static TaskHandle_t task;
static httpd_handle_t server;  // only in the task

static uint32_t now()
{
    return esp_timer_get_time() / 1000;
}

std::string noteKeyCreate()
{
    // Without characters that are easily confused
    static const char CHARS[] = "abcdefghijkmnpqrstuvwxyz23456789";  // 32 characters
    std::string key;
    for (size_t i = 0; i < KEY_SIZE; i++) key += CHARS[esp_random() % 32];
    return key;
}

/* -------------------------------- Receiving --------------------------------- */

// The run time does not reveal how many characters are right
static bool sameKey(const std::string& a, const std::string& b)
{
    if (a.size() != b.size()) return false;
    unsigned char differs = 0;
    for (size_t i = 0; i < a.size(); i++) differs |= a[i] ^ b[i];
    return differs == 0;
}

static esp_err_t answer(httpd_req_t* req, const char* status, const char* text)
{
    httpd_resp_set_status(req, status);
    httpd_resp_set_type(req, "application/json");
    // The rest of a refused message is not read any more
    if (status[0] != '2') httpd_resp_set_hdr(req, "Connection", "close");
    httpd_resp_sendstr(req, text);
    return status[0] == '2' ? ESP_OK : ESP_FAIL;
}

static esp_err_t onNotify(httpd_req_t* req)
{
    static int wrong          = 0;  // only in the task of the server
    static uint32_t lastWrong = 0;
    const std::string expected = "Bearer " + configGet().noteKey;
    char given[64]             = "";
    httpd_req_get_hdr_value_str(req, "Authorization", given, sizeof(given));
    if (expected.size() <= 7 || !sameKey(given, expected)) {
        // The block only affects wrong keys. Otherwise anybody in the Wi-Fi could stop receiving for everyone else.
        if (now() - lastWrong > LOCK_MS) wrong = 0;
        if (wrong >= MAX_WRONG_KEYS) return answer(req, "429 Too Many Requests", "{\"error\":\"locked\"}");
        wrong++;
        lastWrong = now();
        return answer(req, "401 Unauthorized", "{\"error\":\"key\"}");
    }
    if (req->content_len == 0 || req->content_len > MAX_BODY) return answer(req, "413 Content Too Large", "{\"error\":\"size\"}");
    std::string body(req->content_len, '\0');
    if (!receiveBody(req, body)) return ESP_FAIL;
    std::vector<Note> found;
    if (!parseNotes(body, found) || found.empty()) return answer(req, "400 Bad Request", "{\"error\":\"content\"}");
    for (Note& n : found) notesAdd(std::move(n));
    return answer(req, "200 OK", "{\"ok\":true}");
}

static void serve(bool on)
{
    if (on == (server != nullptr)) return;
    if (!on) {
        httpd_stop(server);
        server = nullptr;
        return;
    }
    httpd_config_t config   = HTTPD_DEFAULT_CONFIG();
    config.server_port      = NOTE_PORT;
    config.ctrl_port        = 32770;  // the setup page uses 32769
    config.stack_size       = 6 * 1024;
    config.task_caps        = MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT;  // no access to the flash
    config.task_priority    = 2;
    config.max_open_sockets = 2;
    config.max_uri_handlers = 1;
    config.lru_purge_enable = true;
    if (httpd_start(&server, &config) != ESP_OK) {
        ESP_LOGE(TAG, "Empfang startet nicht");
        server = nullptr;
        return;
    }
    const httpd_uri_t post = {.uri = "/notify", .method = HTTP_POST, .handler = onNotify, .user_ctx = nullptr};
    httpd_register_uri_handler(server, &post);
    ESP_LOGI(TAG, "Empfang auf Port %d", NOTE_PORT);
}

/* ----------------------------------- Task ------------------------------------ */

static bool online()
{
    esp_netif_t* netif = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    esp_netif_ip_info_t info;
    return netif && esp_netif_get_ip_info(netif, &info) == ESP_OK && info.ip.addr != 0;
}

static void notesTask(void*)
{
    while (true) {
        const Config c = configGet();
        serve(c.receivesNotes() && !c.noteKey.empty() && online());
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

void notesBegin()
{
    if (task) return;
    xTaskCreatePinnedToCoreWithCaps(notesTask, "notes", 6 * 1024, nullptr, 1, &task, 0, MALLOC_CAP_SPIRAM);
}
