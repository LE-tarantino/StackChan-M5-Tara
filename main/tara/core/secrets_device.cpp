// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#include "secrets.h"
#include "pbkdf2.h"
#include <algorithm>
#include <atomic>
#include <bootloader_random.h>
#include <cstring>
#include <esp_attr.h>
#include <esp_log.h>
#include <esp_random.h>
#include <esp_system.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <mutex>
#include <nvs.h>
#include <nvs_flash.h>
#include <psa/crypto.h>

static const char* TAG = "tara-secrets";

static constexpr const char* KEY_SPACE = "tara-key";
static constexpr const char* DATA_SPACE = "tara-safe";
static constexpr const char* APPS       = "apps";  // partition
static constexpr const char* MARK       = "mark";  // which data key the entries in it belong to

// Layout of an encrypted entry: version (1 byte), nonce (12 bytes), text, tag (16 bytes)
static constexpr uint8_t VERSION = 1;
static constexpr size_t NONCE = 12, TAG_SIZE = 16, OVERHEAD = 1 + NONCE + TAG_SIZE;
static constexpr psa_algorithm_t GCM = PSA_ALG_GCM;

// The wrapped data key as it is stored in NVS
struct __attribute__((packed)) Wrap {
    uint8_t version;
    uint32_t rounds;
    char salt[16];
    char sealed[OVERHEAD + 32];
};

static constexpr uint32_t TARGET_MS = 3000, MIN_ROUNDS = 20000, MAX_ROUNDS = 2000000;

static std::mutex mutex;  // protects everything below
static Digest dataKey;
static psa_key_id_t dataKeyId = PSA_KEY_ID_NULL;
static std::atomic<secrets::State> current{secrets::State::New};
static Digest pool;
static uint32_t poolCount = 0;

// Survives a reboot but not switching off. So changing between menu and AI assistant does not ask for the phrase
// again. It is only written for a deliberate reboot and deleted right after reading.
struct Handover {
    uint32_t magic;
    Digest key, check;
};
static RTC_NOINIT_ATTR Handover handover;
static constexpr uint32_t MAGIC = 0x54415241;

template <class T>
static void clear(T& value)
{
    volatile auto* bytes = reinterpret_cast<volatile uint8_t*>(&value);
    for (size_t i = 0; i < sizeof(T); i++) bytes[i] = 0;
}

static std::string_view view(const Digest& d)
{
    return {reinterpret_cast<const char*>(d.data()), d.size()};
}

/* ------------------------------ Random numbers ------------------------------- */

// Without Wi-Fi the random number generator of the chip has no good source. The noise of the analog converter
// therefore seeds it at the start, all later values are derived from that.
static void fillPool()
{
    bootloader_random_enable();
    esp_fill_random(pool.data(), pool.size());
    bootloader_random_disable();
}

static Digest randomBytes()
{
    std::string input(view(pool));
    uint32_t extra[9];
    esp_fill_random(extra, 32);
    extra[8] = poolCount++;
    input.append(reinterpret_cast<const char*>(extra), sizeof(extra));
    return sha256(input);
}

/* --------------------------------- Encryption --------------------------------- */

static psa_key_id_t importKey(const Digest& key)
{
    psa_key_attributes_t attributes = PSA_KEY_ATTRIBUTES_INIT;
    psa_set_key_type(&attributes, PSA_KEY_TYPE_AES);
    psa_set_key_bits(&attributes, 256);
    psa_set_key_algorithm(&attributes, GCM);
    psa_set_key_usage_flags(&attributes, PSA_KEY_USAGE_ENCRYPT | PSA_KEY_USAGE_DECRYPT);
    psa_key_id_t id = PSA_KEY_ID_NULL;
    if (psa_crypto_init() != PSA_SUCCESS || psa_import_key(&attributes, key.data(), key.size(), &id) != PSA_SUCCESS) {
        ESP_LOGE(TAG, "Schlüssel nicht übernommen");
        return PSA_KEY_ID_NULL;
    }
    return id;
}

// Empty = error
static std::string seal(psa_key_id_t key, std::string_view name, std::string_view text)
{
    std::string out(OVERHEAD + text.size(), '\0');
    auto* bytes        = reinterpret_cast<uint8_t*>(out.data());
    bytes[0]           = VERSION;
    const Digest nonce = randomBytes();
    memcpy(bytes + 1, nonce.data(), NONCE);
    size_t size = 0;
    if (psa_aead_encrypt(key, GCM, bytes + 1, NONCE, reinterpret_cast<const uint8_t*>(name.data()), name.size(),
                         reinterpret_cast<const uint8_t*>(text.data()), text.size(), bytes + 1 + NONCE,
                         text.size() + TAG_SIZE, &size) != PSA_SUCCESS ||
        size != text.size() + TAG_SIZE) {
        return {};
    }
    return out;
}

static bool unseal(psa_key_id_t key, std::string_view name, std::string_view sealed, std::string& text)
{
    if (sealed.size() < OVERHEAD || sealed[0] != VERSION) return false;
    const auto* bytes = reinterpret_cast<const uint8_t*>(sealed.data());
    std::string plain(sealed.size() - OVERHEAD + 1, '\0');  // + 1, so that the buffer is valid even for an empty text
    size_t size = 0;
    if (psa_aead_decrypt(key, GCM, bytes + 1, NONCE, reinterpret_cast<const uint8_t*>(name.data()), name.size(),
                         bytes + 1 + NONCE, sealed.size() - 1 - NONCE, reinterpret_cast<uint8_t*>(plain.data()),
                         plain.size(), &size) != PSA_SUCCESS) {
        return false;
    }
    plain.resize(size);
    text = std::move(plain);
    return true;
}

/* ------------------------------------ NVS ------------------------------------- */

static bool appsReady = false;  // protected by mutex

static esp_err_t openSpace(const char* space, nvs_open_mode_t mode, secrets::Area area, nvs_handle_t* nvs)
{
    if (area == secrets::Area::System) return nvs_open(space, mode, nvs);
    return appsReady ? nvs_open_from_partition(APPS, space, mode, nvs) : ESP_FAIL;
}

static bool readBlob(const char* space, const char* key, std::string& value, secrets::Area area = secrets::Area::System)
{
    nvs_handle_t nvs;
    if (openSpace(space, NVS_READONLY, area, &nvs) != ESP_OK) return false;
    size_t size = 0;
    bool ok     = nvs_get_blob(nvs, key, nullptr, &size) == ESP_OK && size > 0;
    if (ok) {
        value.assign(size, '\0');
        ok = nvs_get_blob(nvs, key, value.data(), &size) == ESP_OK;
    }
    nvs_close(nvs);
    return ok;
}

// value empty = delete. In the namespace of the keys the old value also disappears from the flash: otherwise a key
// wrapped with the old phrase or once stored openly could still be read out.
static bool writeBlob(const char* space, const char* key, std::string_view value, secrets::Area area = secrets::Area::System)
{
    nvs_handle_t nvs;
    if (openSpace(space, space == KEY_SPACE ? NVS_READWRITE_PURGE : NVS_READWRITE, area, &nvs) != ESP_OK) return false;
    esp_err_t err = value.empty() ? nvs_erase_key(nvs, key) : nvs_set_blob(nvs, key, value.data(), value.size());
    if (value.empty() && err == ESP_ERR_NVS_NOT_FOUND) err = ESP_OK;
    if (err == ESP_OK) err = nvs_commit(nvs);
    if (err != ESP_OK) ESP_LOGE(TAG, "%s nicht gespeichert: %s", key, esp_err_to_name(err));
    nvs_close(nvs);
    return err == ESP_OK;
}

// Empties the area of the apps
static bool clearApps()
{
    if (appsReady) nvs_flash_deinit_partition(APPS);
    appsReady = false;
    if (nvs_flash_erase_partition(APPS) != ESP_OK || nvs_flash_init_partition(APPS) != ESP_OK) return false;
    appsReady = true;
    return true;
}

static std::string markOf(const Digest& key)
{
    // Hashed with a prefix, so that it is not the beginning of the check value in the handover
    const Digest d = sha256("StackChan mark" + std::string(view(key)));
    char mark[9];
    snprintf(mark, sizeof(mark), "%02x%02x%02x%02x", d[0], d[1], d[2], d[3]);
    return mark;
}

// The area may still hold data of an earlier setup, for example if a new installation did not erase the whole flash, or
// anything at all if the partition is new
static void openApps(const Digest& key)
{
    if (!appsReady) {
        const esp_err_t err = nvs_flash_init_partition(APPS);
        if (err == ESP_ERR_NOT_FOUND) {
            ESP_LOGE(TAG, "The partition for the apps is missing, the partition table has to be flashed too");
            return;
        }
        appsReady = err == ESP_OK;
        if (!appsReady && !clearApps()) return;
    }
    const std::string mark = markOf(key);
    std::string found;
    if (readBlob(DATA_SPACE, MARK, found, secrets::Area::Apps) && found == mark) return;
    // Without the mark everything would be deleted again at the next start, so rather store nothing
    if (clearApps() && !writeBlob(DATA_SPACE, MARK, mark, secrets::Area::Apps)) appsReady = false;
}

/* ---------------------------------- Sequence ---------------------------------- */

static void breathe()
{
    vTaskDelay(1);  // otherwise the watchdog complains
}

static psa_key_id_t phraseKey(const std::string& phrase, const Wrap& wrap)
{
    Digest key            = pbkdf2(phrase, {wrap.salt, sizeof(wrap.salt)}, wrap.rounds, breathe);
    const psa_key_id_t id = importKey(key);
    clear(key);
    return id;
}

// As many rounds as this device manages in TARGET_MS
static uint32_t calibrate()
{
    static constexpr uint32_t SAMPLE = 2000;
    const int64_t start = esp_timer_get_time();
    pbkdf2("StackChan", "Tara", SAMPLE);
    const int64_t us = std::max<int64_t>(esp_timer_get_time() - start, 1);
    return std::clamp<int64_t>(int64_t{SAMPLE} * TARGET_MS * 1000 / us, MIN_ROUNDS, MAX_ROUNDS);
}

static bool saveWrap(const std::string& phrase, const Digest& key)
{
    Wrap wrap         = {.version = VERSION, .rounds = calibrate(), .salt = {}, .sealed = {}};
    const Digest salt = randomBytes();
    memcpy(wrap.salt, salt.data(), sizeof(wrap.salt));
    const psa_key_id_t id = phraseKey(phrase, wrap);
    if (id == PSA_KEY_ID_NULL) return false;
    const std::string sealed = seal(id, "wrap", view(key));
    psa_destroy_key(id);
    if (sealed.size() != sizeof(wrap.sealed)) return false;
    memcpy(wrap.sealed, sealed.data(), sealed.size());
    return writeBlob(KEY_SPACE, "wrap", {reinterpret_cast<const char*>(&wrap), sizeof(wrap)});
}

static bool readWrap(Wrap& wrap)
{
    std::string blob;
    if (!readBlob(KEY_SPACE, "wrap", blob) || blob.size() != sizeof(wrap) || blob[0] != VERSION) return false;
    memcpy(&wrap, blob.data(), sizeof(wrap));
    return wrap.rounds >= MIN_ROUNDS && wrap.rounds <= MAX_ROUNDS;
}

static bool openWrap(const std::string& phrase, Digest& key)
{
    Wrap wrap;
    if (!readWrap(wrap)) return false;
    const psa_key_id_t id = phraseKey(phrase, wrap);
    if (id == PSA_KEY_ID_NULL) return false;
    std::string plain;
    const bool ok = unseal(id, "wrap", {wrap.sealed, sizeof(wrap.sealed)}, plain) && plain.size() == key.size();
    psa_destroy_key(id);
    if (ok) memcpy(key.data(), plain.data(), key.size());
    std::fill(plain.begin(), plain.end(), '\0');
    return ok;
}

// mutex must be locked
static bool use(const Digest& key)
{
    const psa_key_id_t id = importKey(key);
    if (id == PSA_KEY_ID_NULL) return false;
    if (dataKeyId != PSA_KEY_ID_NULL) psa_destroy_key(dataKeyId);
    dataKeyId = id;
    dataKey   = key;
    openApps(key);
    current = secrets::State::Open;
    return true;
}

static void onRestart()
{
    if (current != secrets::State::Open) return;
    handover.key   = dataKey;
    handover.check = sha256(view(dataKey));
    handover.magic = MAGIC;
}

namespace secrets {

void begin()
{
    fillPool();
    std::lock_guard<std::mutex> lock(mutex);
    const Handover handed = handover;
    clear(handover);
    esp_register_shutdown_handler(onRestart);

    Wrap wrap;
    if (!readWrap(wrap)) return;  // New
    current = State::Locked;
    if (esp_reset_reason() == ESP_RST_SW && handed.magic == MAGIC && handed.check == sha256(view(handed.key))) {
        use(handed.key);
        return;
    }
    Digest key;
    if (std::string raw; readBlob(KEY_SPACE, "auto", raw) && raw.size() == key.size()) {
        memcpy(key.data(), raw.data(), key.size());
        use(key);
    }
}

State state()
{
    return current;
}

bool create(const std::string& phrase, bool ask)
{
    std::lock_guard<std::mutex> lock(mutex);
    if (current != State::New || phrase.size() < MIN_PHRASE || phrase.size() > MAX_PHRASE) return false;
    wipe(DATA_SPACE);  // remains without a matching key
    const Digest key = randomBytes();
    // The open key first: if it is interrupted in between, there is no phrase yet and everything starts over
    return writeBlob(KEY_SPACE, "auto", ask ? std::string_view() : view(key)) && saveWrap(phrase, key) && use(key);
}

bool unlock(const std::string& phrase)
{
    std::lock_guard<std::mutex> lock(mutex);
    Digest key;
    return openWrap(phrase, key) && use(key);
}

bool changePhrase(const std::string& old, const std::string& phrase)
{
    std::lock_guard<std::mutex> lock(mutex);
    if (phrase.size() < MIN_PHRASE || phrase.size() > MAX_PHRASE) return false;
    Digest key;
    return openWrap(old, key) && saveWrap(phrase, key);
}

bool asks()
{
    std::string raw;
    return !readBlob(KEY_SPACE, "auto", raw);
}

bool askAlways()
{
    std::lock_guard<std::mutex> lock(mutex);
    return current == State::Open && writeBlob(KEY_SPACE, "auto", {});
}

bool askNever(const std::string& phrase)
{
    std::lock_guard<std::mutex> lock(mutex);
    Digest key;
    if (current != State::Open || !openWrap(phrase, key)) return false;
    const bool ok = writeBlob(KEY_SPACE, "auto", view(key));
    clear(key);
    return ok;
}

bool reset()
{
    std::lock_guard<std::mutex> lock(mutex);
    wipe(KEY_SPACE);
    wipe(DATA_SPACE);
    if (appsReady) clearApps();
    if (dataKeyId != PSA_KEY_ID_NULL) psa_destroy_key(dataKeyId);
    dataKeyId = PSA_KEY_ID_NULL;
    clear(dataKey);
    current = State::New;
    Wrap wrap;
    return !readWrap(wrap);
}

Load load(const char* name, std::string& text, Area area)
{
    std::lock_guard<std::mutex> lock(mutex);
    std::string sealed;
    if (!readBlob(DATA_SPACE, name, sealed, area)) return Load::Missing;
    if (current == State::Open && ::unseal(dataKeyId, name, sealed, text)) return Load::Ok;
    ESP_LOGE(TAG, "%s lässt sich nicht entschlüsseln", name);
    return Load::Unreadable;
}

bool save(const char* name, const std::string& text, Area area)
{
    std::lock_guard<std::mutex> lock(mutex);
    if (current != State::Open) return false;
    const std::string sealed = ::seal(dataKeyId, name, text);
    return !sealed.empty() && writeBlob(DATA_SPACE, name, sealed, area);
}

bool erase(const char* name, Area area)
{
    std::lock_guard<std::mutex> lock(mutex);
    return current == State::Open && writeBlob(DATA_SPACE, name, {}, area);
}

bool stored(const char* name, Area area)
{
    std::lock_guard<std::mutex> lock(mutex);
    std::string sealed;
    return readBlob(DATA_SPACE, name, sealed, area);
}

size_t size(const char* name, Area area)
{
    std::lock_guard<std::mutex> lock(mutex);
    nvs_handle_t nvs;
    if (openSpace(DATA_SPACE, NVS_READONLY, area, &nvs) != ESP_OK) return 0;
    size_t bytes = 0;
    if (nvs_get_blob(nvs, name, nullptr, &bytes) != ESP_OK) bytes = 0;
    nvs_close(nvs);
    return bytes;
}

bool appsUsable()
{
    std::lock_guard<std::mutex> lock(mutex);
    return current == State::Open && appsReady;
}

std::string seal(const char* name, const std::string& text)
{
    std::lock_guard<std::mutex> lock(mutex);
    return current == State::Open ? ::seal(dataKeyId, name, text) : std::string();
}

bool unseal(const char* name, const std::string& sealed, std::string& text)
{
    std::lock_guard<std::mutex> lock(mutex);
    return current == State::Open && ::unseal(dataKeyId, name, sealed, text);
}

std::string keyMark()
{
    std::lock_guard<std::mutex> lock(mutex);
    return current == State::Open ? markOf(dataKey) : std::string();
}

void wipe(const char* space)
{
    nvs_handle_t nvs;
    if (nvs_open(space, NVS_READONLY, &nvs) != ESP_OK) return;  // does not exist, do not create it either
    nvs_close(nvs);
    if (nvs_open(space, NVS_READWRITE_PURGE, &nvs) != ESP_OK) return;
    nvs_erase_all(nvs);
    nvs_purge_all(nvs);
    nvs_commit(nvs);
    nvs_close(nvs);
}

void wipe(const char* space, const char* const* keys, size_t count)
{
    nvs_handle_t nvs;
    if (nvs_open(space, NVS_READONLY, &nvs) != ESP_OK) return;
    bool found = false;
    for (size_t i = 0; i < count; i++) found |= nvs_find_key(nvs, keys[i], nullptr) == ESP_OK;
    nvs_close(nvs);
    if (!found || nvs_open(space, NVS_READWRITE_PURGE, &nvs) != ESP_OK) return;
    for (size_t i = 0; i < count; i++) nvs_erase_key(nvs, keys[i]);
    nvs_purge_all(nvs);  // values overwritten earlier, too
    nvs_commit(nvs);
    nvs_close(nvs);
}

}  // namespace secrets
