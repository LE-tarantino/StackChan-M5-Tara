// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#include "card.h"
#include "card_layout.h"
#include "notes/notes.h"
#include "notes/notes_store.h"
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <driver/sdspi_host.h>
#include <esp_heap_caps.h>
#include <esp_log.h>
#include <esp_random.h>
#include <esp_system.h>
#include <esp_timer.h>
#include <esp_vfs_fat.h>
#include <ff.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>
#include <hal/board/hal_bridge.h>
#include <memory>
#include <mutex>
#include <sdmmc_cmd.h>
#include <string_view>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#include <utility>
// Needs the types of ff.h
#include <diskio_sdmmc.h>

static const char* TAG = "Card";

namespace card {

static constexpr const char* ROOT = "/sd";
static constexpr const char* HOME = "/sd/StackChan";
// In the order of enum App. Folders on the card do not change with the language.
static constexpr const char* FOLDERS[APP_COUNT] = {"AI Assistant", "Printer", "Home Assistant", "Messages", "Camera"};

static constexpr int LOOP_MS = 1000;
static constexpr int64_t SEARCH_US = 5'000'000, CHECK_US = 3'000'000, RETRY_US = 15'000'000, INTEREST_US = 10'000'000;
static constexpr int MAX_DEPTH = 4;
static constexpr size_t MAX_FOLDERS = 200;
static constexpr int MAX_LEVELS = 10, MAX_ENTRIES = 20000;  // that count for the sizes of the folders
static constexpr int64_t MAX_SCAN_US = 6'000'000;

static TaskHandle_t task          = nullptr;
static SemaphoreHandle_t finished = nullptr;
static sdmmc_card_t* mounted      = nullptr;  // only in the task
static std::mutex mutex;                   // protects what follows
static Info current;
static const std::function<bool(bool)>* waiting = nullptr;
static bool jobResult                           = false;
static bool formatWanted = false, ending = false;
static std::atomic<int64_t> askedAt = -INTEREST_US;

/* ------------------------------- Mounting ------------------------------- */

static void setState(State state)
{
    std::lock_guard<std::mutex> lock(mutex);
    current.state = state;
    if (state != State::Ready) current.total = current.used = 0;
}

static State stateNow()
{
    std::lock_guard<std::mutex> lock(mutex);
    return current.state;
}

static void measure()
{
    uint64_t total = 0, free = 0;
    if (esp_vfs_fat_info(ROOT, &total, &free) != ESP_OK) return;
    std::lock_guard<std::mutex> lock(mutex);
    current.total = total;
    current.used  = total - free;
}

// The driver sets up the pin again for each attempt and warns about it every time. Without a card that never ends.
class QuietPins {
public:
    QuietPins() { esp_log_level_set("gpio", ESP_LOG_ERROR); }
    ~QuietPins() { esp_log_level_set("gpio", before_); }

private:
    const esp_log_level_t before_ = esp_log_level_get("gpio");
};

static esp_err_t mount(bool format)
{
    const QuietPins quiet;
    static bool first = true;
    if (first) {
        // After a restart without a power failure the card is still in the middle of something
        first = false;
        hal_bridge::board_card_power(false);
        vTaskDelay(pdMS_TO_TICKS(100));
        hal_bridge::board_card_power(true);
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    sdmmc_host_t host = SDSPI_HOST_DEFAULT();
    host.slot         = SPI3_HOST;  // shared with the display
    host.max_freq_khz = 10000;
    sdspi_device_config_t device = SDSPI_DEVICE_CONFIG_DEFAULT();
    device.host_id               = SPI3_HOST;
    device.gpio_cs               = GPIO_NUM_4;
    esp_vfs_fat_mount_config_t config = {};
    config.format_if_mount_failed     = format;
    config.max_files                  = 3;
    config.allocation_unit_size       = 32 * 1024;
    return esp_vfs_fat_sdspi_mount(ROOT, &host, &device, &config, &mounted);
}

static void unmount()
{
    const QuietPins quiet;
    if (mounted) esp_vfs_fat_sdcard_unmount(ROOT, mounted);
    mounted = nullptr;
}

using DmaSector = std::unique_ptr<Sector, decltype(&heap_caps_free)>;

static DmaSector dmaSector()
{
    return {static_cast<Sector*>(heap_caps_calloc(1, sizeof(Sector), MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL)), heap_caps_free};
}

// What another computer sees first. Helps when it cannot read the card although this device can.
static void logLayout()
{
    const DmaSector sector = dmaSector();
    if (!sector || sdmmc_read_sectors(mounted, sector->data(), 0, 1) != ESP_OK) return;
    const uint8_t* entry = sector->data() + FIRST_ENTRY;
    ESP_LOGI(TAG, "Partition: type %02x, start %lu, sectors %lu of %lu, id %08lx", entry[4], static_cast<unsigned long>(number32(entry + 8)),
             static_cast<unsigned long>(number32(entry + 12)), static_cast<unsigned long>(mounted->csd.capacity),
             static_cast<unsigned long>(number32(sector->data() + DISK_ID)));
}

static void ready()
{
    ESP_LOGI(TAG, "Card with %llu MB", static_cast<unsigned long long>(mounted->csd.capacity) * mounted->csd.sector_size >> 20);
    logLayout();
    measure();
    setState(State::Ready);
}

static void search()
{
    const esp_err_t err = mount(false);
    if (err == ESP_OK) return ready();
    mounted = nullptr;
    // ESP_FAIL: the card answers, but there is no file system
    setState(err == ESP_FAIL ? State::Unreadable : State::None);
}

static void lost()
{
    ESP_LOGW(TAG, "Card taken out");
    unmount();
    notesCardGone();
    setState(State::None);
}

static bool makeFolder(const std::string& path)
{
    struct stat found;
    return stat(path.c_str(), &found) == 0 ? S_ISDIR(found.st_mode) : mkdir(path.c_str(), 0775) == 0;
}

// Needs a mounted card, which is empty afterwards
static esp_err_t formatMounted()
{
    esp_vfs_fat_mount_config_t config = {};
    config.max_files                  = 3;
    config.allocation_unit_size       = 32 * 1024;
    const uint32_t sectors            = mounted->csd.capacity;
    const DmaSector sector            = dmaSector();
    if (!sector) return ESP_ERR_NO_MEM;
    // Remains of an earlier partition table could be taken for the valid one
    for (uint32_t i = 1; i <= TABLE_REST; i++) {
        for (const uint32_t at : {i, sectors - i}) {
            if (const esp_err_t err = sdmmc_write_sectors(mounted, sector->data(), at, 1); err != ESP_OK) return err;
        }
    }
    *sector = partitionTable(sectors, esp_random());
    if (const esp_err_t err = sdmmc_write_sectors(mounted, sector->data(), 0, 1); err != ESP_OK) return err;
    // FatFs keeps this table only if it is told which partition to use. Otherwise it writes one of its own.
    BYTE& partition     = VolToPart[ff_diskio_get_pdrv_card(mounted)].pt;
    partition           = 1;
    const esp_err_t err = esp_vfs_fat_sdcard_format_cfg(ROOT, mounted, &config);
    partition           = 0;
    return err;
}

static void formatNow()
{
    ESP_LOGI(TAG, "Formatting");
    setState(State::Formatting);
    // An unreadable card is first formatted by mounting it. This also works if it was only put in now.
    esp_err_t err = mounted ? ESP_OK : mount(true);
    if (err == ESP_OK) {
        err = formatMounted();
    } else {
        mounted = nullptr;
    }
    bool ok = err == ESP_OK && makeFolder(HOME);
    for (const char* folder : FOLDERS) ok = ok && makeFolder(std::string(HOME) + "/" + folder);
    ESP_LOGI(TAG, "Formatting: %s", ok ? "done" : esp_err_to_name(err));
    {
        std::lock_guard<std::mutex> lock(mutex);
        current.formatFailed = !ok;
    }
    if (ok) {
        if (notesOnCard()) notesClear();  // they were on it
        return ready();
    }
    unmount();
    notesCardGone();
    search();
}

/* --------------------------------- Files -------------------------------- */

static std::string pathOf(App app, const std::string& name)
{
    return std::string(HOME) + "/" + FOLDERS[app] + "/" + name;
}

static bool exists(const std::string& path)
{
    struct stat found;
    return stat(path.c_str(), &found) == 0;
}

// The new version of a file until it takes the place of the old one
static std::string fresh(const std::string& path)
{
    return path + ".new";
}

Result read(App app, const std::string& name, std::string& data, size_t limit)
{
    data.clear();
    std::string path = pathOf(app, name);
    if (!exists(path)) {
        // The power failed between deleting the old version and renaming the new one
        path = fresh(path);
        if (!exists(path)) return sdmmc_get_status(mounted) == ESP_OK ? Result::Missing : Result::Failed;
    }
    FILE* file = fopen(path.c_str(), "rb");
    if (!file) return Result::Failed;
    char part[512];
    size_t count;
    while (data.size() <= limit && (count = fread(part, 1, sizeof(part), file)) > 0) data.append(part, count);
    const bool ok = !ferror(file) && data.size() <= limit;
    fclose(file);
    return ok ? Result::Ok : Result::Failed;
}

bool write(App app, const std::string& name, const std::string& data)
{
    const std::string path = pathOf(app, name), temporary = fresh(path);
    if (!makeFolder(HOME) || !makeFolder(std::string(HOME) + "/" + FOLDERS[app])) return false;
    // The last one was interrupted before renaming, then the new version is the only one
    if (!exists(path) && exists(temporary) && rename(temporary.c_str(), path.c_str()) != 0) return false;
    FILE* file = fopen(temporary.c_str(), "wb");
    if (!file) return false;
    bool ok = fwrite(data.data(), 1, data.size(), file) == data.size() && fflush(file) == 0 && fsync(fileno(file)) == 0;
    ok      = fclose(file) == 0 && ok;
    if (!ok) {
        unlink(temporary.c_str());
        return false;
    }
    if (exists(path) && unlink(path.c_str()) != 0) return false;
    return rename(temporary.c_str(), path.c_str()) == 0;
}

bool remove(App app, const std::string& name)
{
    const std::string path = pathOf(app, name);
    bool ok                = true;
    for (const std::string& each : {fresh(path), path}) ok = (!exists(each) || unlink(each.c_str()) == 0) && ok;
    return ok;
}

bool exists(App app, const std::string& name)
{
    return exists(pathOf(app, name));
}

std::vector<FileName> files(App app, const char* ending)
{
    std::vector<FileName> names;
    DIR* dir = opendir((std::string(HOME) + "/" + FOLDERS[app]).c_str());
    if (!dir) return names;
    const size_t length = strlen(ending);
    while (dirent* entry = readdir(dir)) {
        const size_t size = strlen(entry->d_name);
        if (entry->d_type == DT_DIR || entry->d_name[0] == '.' || size <= length || size >= sizeof(FileName::text) || strcasecmp(entry->d_name + size - length, ending) != 0) continue;
        FileName& name = names.emplace_back();
        memcpy(name.text, entry->d_name, size + 1);
        if (names.size() >= MAX_FILES) break;
    }
    closedir(dir);
    return names;
}

bool setAside(App app, const std::string& name)
{
    std::string path = pathOf(app, name);
    if (!exists(path)) path = fresh(path);
    for (int i = 1; i < 100; i++) {
        const std::string target = pathOf(app, name) + ".damaged" + std::to_string(i);
        if (!exists(target)) return rename(path.c_str(), target.c_str()) == 0;
    }
    return false;
}

namespace {
struct Scan {
    std::string home;  // folder of all apps, with / at the end
    int64_t began;
    int entries = 0;
    bool more   = false;
};
}  // namespace

// Reads the folder and all below it, adds them to the list down to MAX_DEPTH and returns the sum. Closes every folder before the
// next level, so that few are open and little stack is needed. Directly with FATFS, which reports the sizes along with the names.
static Folder walk(const std::string& path, int depth, std::vector<Folder>& out, Scan& scan)
{
    Folder sum;
    std::vector<std::string> names;
    auto dir   = std::make_unique<FF_DIR>();
    auto entry = std::make_unique<FILINFO>();
    if (f_opendir(dir.get(), path.c_str()) == FR_OK) {
        while (f_readdir(dir.get(), entry.get()) == FR_OK && entry->fname[0]) {
            if (++scan.entries > MAX_ENTRIES || esp_timer_get_time() - scan.began > MAX_SCAN_US) {
                sum.partial = true;
                break;
            }
            const std::string_view name = entry->fname;
            if (entry->fattrib & AM_DIR) {
                names.emplace_back(name);
            } else {
                sum.files++;
                sum.bytes += entry->fsize;
                if (name.size() > 4 && strcasecmp(name.data() + name.size() - 4, ".jpg") == 0) sum.photos++;
            }
        }
        f_closedir(dir.get());
    }
    dir.reset();
    entry.reset();
    std::sort(names.begin(), names.end());
    for (const std::string& name : names) {
        const std::string below = path + "/" + name;
        const bool listed       = depth < MAX_DEPTH && out.size() < MAX_FOLDERS;
        const size_t at         = out.size();
        if (listed) out.push_back({.name = name, .depth = depth});
        if (depth < MAX_DEPTH && !listed) scan.more = true;
        if (depth + 1 >= MAX_LEVELS) {
            sum.partial = true;
            continue;
        }
        const Folder part = walk(below, depth + 1, out, scan);
        if (listed) {
            Folder& folder = out[at];
            folder.files   = part.files;
            folder.photos  = part.photos;
            folder.bytes   = part.bytes;
            folder.partial = part.partial;
            for (int app = 0; app < APP_COUNT; app++) {
                if (below == scan.home + FOLDERS[app]) folder.app = app;
            }
        }
        sum.files += part.files;
        sum.photos += part.photos;
        sum.bytes += part.bytes;
        sum.partial |= part.partial;
    }
    return sum;
}

/* --------------------------------- Task --------------------------------- */

static bool interested()
{
    return esp_timer_get_time() - askedAt < INTEREST_US;
}

static void cardTask(void*)
{
    int64_t searchedAt = -SEARCH_US, checkedAt = 0, failedAt = -RETRY_US;
    size_t leastStack = SIZE_MAX;
    while (true) {
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(LOOP_MS));
        const std::function<bool(bool)>* job;
        bool format, last;
        {
            std::lock_guard<std::mutex> lock(mutex);
            job          = std::exchange(waiting, nullptr);
            format       = std::exchange(formatWanted, false);
            last         = ending;
        }
        if (format && !last) formatNow();
        const int64_t now = esp_timer_get_time();
        if (mounted && now - checkedAt >= CHECK_US) {
            checkedAt = now;
            if (sdmmc_get_status(mounted) != ESP_OK) lost();
        } else if (!mounted && !last && (interested() || notesOnCard()) && now - searchedAt >= SEARCH_US) {
            search();
            checkedAt = searchedAt = esp_timer_get_time();
        }
        if (job) {
            const bool ok = (*job)(mounted != nullptr);
            std::lock_guard<std::mutex> lock(mutex);
            jobResult = ok;
            xSemaphoreGive(finished);
        }
        if (last) {
            unmount();
            xSemaphoreGive(finished);
            vTaskSuspend(nullptr);  // the device restarts or switches off
        }
        if (now - failedAt >= RETRY_US && !notesStoreSync(mounted != nullptr)) {
            failedAt = now;
            // Perhaps it was taken out meanwhile, and there is no need to wait then
            if (mounted && sdmmc_get_status(mounted) != ESP_OK) {
                lost();
                failedAt = now - RETRY_US;
            }
        }
        if (mounted && interested()) measure();
        if (const size_t stack = uxTaskGetStackHighWaterMark(nullptr); stack < leastStack) {
            leastStack = stack;
            ESP_LOGI(TAG, "Free stack: %u bytes", static_cast<unsigned>(stack));
        }
    }
}

void begin()
{
    // Without a card, every search would write several errors to the log
    for (const char* tag : {"sdmmc_common", "sdmmc_sd", "sdmmc_init", "sdmmc_cmd", "sdspi_host", "sdspi_transaction", "vfs_fat_sdmmc"}) {
        esp_log_level_set(tag, ESP_LOG_NONE);
    }
    finished = xSemaphoreCreateBinary();
    // Internal stack, because it writes to the flash
    if (!finished || xTaskCreate(cardTask, "card", 6144, nullptr, 1, &task) != pdPASS) {
        ESP_LOGE(TAG, "Not enough memory");
        task = nullptr;
        return;
    }
    esp_register_shutdown_handler(end);
}

bool run(const std::function<bool(bool)>& work)
{
    static std::mutex one;
    std::lock_guard<std::mutex> only(one);
    {
        std::lock_guard<std::mutex> lock(mutex);
        if (!task || ending || current.state == State::Formatting) return false;
        waiting = &work;
    }
    xTaskNotifyGive(task);
    if (xSemaphoreTake(finished, pdMS_TO_TICKS(8000)) != pdTRUE) {
        {
            std::lock_guard<std::mutex> lock(mutex);
            if (waiting) {
                waiting = nullptr;
                return false;
            }
        }
        // It has already begun. The functions of the card give up by themselves.
        xSemaphoreTake(finished, portMAX_DELAY);
    }
    std::lock_guard<std::mutex> lock(mutex);
    return jobResult;
}

void end()
{
    if (!task || xTaskGetCurrentTaskHandle() == task) return;
    // Interrupted formatting leaves a useless card
    for (int i = 0; i < 600 && stateNow() == State::Formatting; i++) vTaskDelay(pdMS_TO_TICKS(100));
    notesStoreFlush();
    {
        std::lock_guard<std::mutex> lock(mutex);
        if (std::exchange(ending, true)) return;
    }
    xTaskNotifyGive(task);
    xSemaphoreTake(finished, pdMS_TO_TICKS(3000));
}

Info info()
{
    const bool first = !interested();
    askedAt          = esp_timer_get_time();
    if (first && task) xTaskNotifyGive(task);
    std::lock_guard<std::mutex> lock(mutex);
    return current;
}

void format()
{
    if (!task) return;
    {
        std::lock_guard<std::mutex> lock(mutex);
        if (current.state == State::Formatting) return;
        formatWanted         = true;
        current.state        = State::Formatting;
        current.formatFailed = false;
    }
    xTaskNotifyGive(task);
}

bool folders(std::vector<Folder>& out, bool& more)
{
    out.clear();
    more    = false;
    askedAt = esp_timer_get_time();
    return run([&](bool ready) {
        if (!ready) return false;
        const std::string drive = std::to_string(ff_diskio_get_pdrv_card(mounted)) + ":";
        Scan scan{.home = drive + (HOME + strlen(ROOT)) + "/", .began = esp_timer_get_time()};
        walk(drive, 0, out, scan);
        more = scan.more;
        return true;
    });
}

}  // namespace card
