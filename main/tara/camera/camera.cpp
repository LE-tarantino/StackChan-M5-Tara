// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#include "camera.h"
#include "core/config.h"
#include "device/card.h"
#include "device/sounds.h"
#include "device/tone.h"
#include <algorithm>
#include <atomic>
#include <esp_camera.h>
#include <esp_heap_caps.h>
#include <esp_log.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/idf_additions.h>
#include <freertos/task.h>
#include <hal/board/config.h>
#include <hal/board/hal_bridge.h>
#include <hal/hal.h>
#include <jpeg_decoder.h>
#include <mutex>
#include <optional>
#include <utility>

#if !defined(CONFIG_CAMERA_CORE1) || CONFIG_CAMERA_DMA_BUFFER_SIZE_MAX > 16384
#error "The camera needs CONFIG_CAMERA_CORE1 and CONFIG_CAMERA_DMA_BUFFER_SIZE_MAX=16384. Set both in menuconfig, or delete sdkconfig and build again."
#endif

static const char* TAG = "Camera";

namespace camera {

static constexpr int QUALITY         = 88;  // of the JPEG files, 60 to 100 KB per photo
static constexpr size_t MAX_FILE     = 2 * 1024 * 1024;
static constexpr int REG_CLOCK       = 0x28, REG_TARGET = 0xD3;  // both on page 0 of the registers, where the driver stays
static constexpr int USUAL_TARGET    = 0x48, TARGET_STEP = 0x10;
static constexpr int64_t MEASURE_US  = 10'000'000;
static constexpr int MAX_RESTARTS    = 2;  // in a row, if the sensor delivers nothing

static TaskHandle_t task = nullptr;
static std::atomic<bool> wanted{false}, shotWanted{false};
static std::atomic<State> now{State::Off};
static std::atomic<Shot> lastShot{Shot::None};
static std::atomic<Head> gesture{Head::None};
static bool headConnected = false;

static std::mutex mutex;  // protects what follows
static uint16_t* views[2] = {};
static int shown          = 0;      // belongs to whoever called view(), the other one to the task
static bool viewReady     = false;
static bool findWanted = false, finding = false;
static std::vector<card::FileName> photos;
static std::optional<std::string> loadWanted, removeWanted;
static std::shared_ptr<const Photo> photo;

/* -------------------------------- Sensor -------------------------------- */

static bool start()
{
    for (uint16_t*& view : views) {
        // They are kept, there is enough of this memory and the display may still be reading
        if (!view) view = static_cast<uint16_t*>(heap_caps_malloc(VIEW_W * VIEW_H * sizeof(uint16_t), MALLOC_CAP_SPIRAM));
        if (!view) return false;
    }
    {
        // Nobody may have fetched the last picture before the camera was closed. No new one would come then.
        std::lock_guard<std::mutex> lock(mutex);
        viewReady = false;
    }
    ESP_LOGI(TAG, "Internal memory: %u free, %u in one piece", static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_DMA)),
             static_cast<unsigned>(heap_caps_get_largest_free_block(MALLOC_CAP_DMA)));
    hal_bridge::board_camera_reset(false);
    vTaskDelay(pdMS_TO_TICKS(50));

    camera_config_t config = {};
    config.pin_pwdn        = -1;
    config.pin_reset       = -1;  // at the port expander
    config.pin_xclk        = -1;  // the sensor has a crystal of its own
    config.xclk_freq_hz    = 20'000'000;
    config.pin_sccb_sda    = -1;  // uses the bus that is already running
    config.pin_sccb_scl    = -1;
    config.sccb_i2c_port   = I2C_NUM_1;
    config.pin_d0          = GPIO_NUM_39;
    config.pin_d1          = GPIO_NUM_40;
    config.pin_d2          = GPIO_NUM_41;
    config.pin_d3          = GPIO_NUM_42;
    config.pin_d4          = GPIO_NUM_15;
    config.pin_d5          = GPIO_NUM_16;
    config.pin_d6          = GPIO_NUM_48;
    config.pin_d7          = GPIO_NUM_47;
    config.pin_vsync       = GPIO_NUM_46;
    config.pin_href        = GPIO_NUM_38;
    config.pin_pclk        = GPIO_NUM_45;
    config.ledc_timer      = LEDC_TIMER_0;
    config.ledc_channel    = LEDC_CHANNEL_0;
    config.pixel_format    = PIXFORMAT_YUV422;
    config.frame_size      = FRAMESIZE_VGA;
    config.fb_count        = 2;
    config.fb_location     = CAMERA_FB_IN_PSRAM;
    config.grab_mode       = CAMERA_GRAB_LATEST;
    // Through 16 KB of internal memory. The external one is too slow for the sensor when others use it at the same time: bytes get
    // lost and the rest of the picture shifts. In that mode the driver also discards parts of the cache that belong to its neighbors.
    esp_camera_set_psram_mode(false);
    if (const esp_err_t err = esp_camera_init(&config); err != ESP_OK) {
        ESP_LOGE(TAG, "Does not start: %s", esp_err_to_name(err));
        hal_bridge::board_camera_reset(true);
        return false;
    }
    // Half the clock: 8 instead of 16 pictures per second. The display does not manage more, and the memory has time for others.
    sensor_t* sensor = esp_camera_sensor_get();
    sensor->set_reg(sensor, REG_CLOCK, 0x70, 0x10);
    ESP_LOGI(TAG, "Started, internal memory %u free", static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)));
    return true;
}

static void stop()
{
    esp_camera_deinit();
    hal_bridge::board_camera_reset(true);
    ESP_LOGI(TAG, "Stopped, free stack %u bytes", static_cast<unsigned>(uxTaskGetStackHighWaterMark(nullptr)));
}

static void setBrightness(int step)
{
    // The sensor adjusts exposure and gain until the picture is this bright on average
    sensor_t* sensor = esp_camera_sensor_get();
    sensor->set_reg(sensor, REG_TARGET, 0xFF, USUAL_TARGET + step * TARGET_STEP);
}

/* -------------------------------- Pictures ------------------------------- */

static void publish(const uint8_t* frame, int effect)
{
    uint16_t* target;
    {
        std::lock_guard<std::mutex> lock(mutex);
        viewReady = false;
        target    = views[1 - shown];
    }
    toView(frame, effect, target);
    std::lock_guard<std::mutex> lock(mutex);
    viewReady = true;
}

static bool store(const std::string& jpeg)
{
    const time_t seconds = time(nullptr);
    struct tm local;
    localtime_r(&seconds, &local);
    const bool known = local.tm_year + 1900 >= 2026;
    return card::run([&](bool ready) {
        if (!ready) return false;
        int number = 1;
        while (number < 9999 && card::exists(APP_CAMERA, photoName(local, known, number))) number++;
        const std::string name = photoName(local, known, number);
        const bool ok          = card::write(APP_CAMERA, name, jpeg);
        ESP_LOGI(TAG, "%s, %u bytes: %s", name.c_str(), static_cast<unsigned>(jpeg.size()), ok ? "stored" : "not stored");
        return ok;
    });
}

static bool takePhoto(camera_fb_t* frame, int effect)
{
    applyEffect(frame->buf, effect);
    publish(frame->buf, EFFECT_NORMAL);  // already contained
    std::string jpeg;
    jpeg.reserve(160 * 1024);
    const int64_t began = esp_timer_get_time();
    const bool ok       = fmt2jpg_cb(frame->buf, frame->len, PHOTO_W, PHOTO_H, PIXFORMAT_YUV422, QUALITY,
                                     [](void* out, size_t, const void* data, size_t size) -> size_t {
                                   if (data) static_cast<std::string*>(out)->append(static_cast<const char*>(data), size);
                                   return size;
                               },
                                     &jpeg);
    ESP_LOGI(TAG, "Encoded in %d ms", static_cast<int>((esp_timer_get_time() - began) / 1000));
    return ok && !jpeg.empty() && store(jpeg);
}

static void live()
{
    static int brightness = 0;
    static int64_t since  = 0;
    static int pictures   = 0;
    if (now != State::Live) {
        brightness = 0;
        pictures   = 0;
        since      = esp_timer_get_time();
    }
    const Config c = configGet();
    if (c.cameraBrightness != brightness) {
        brightness = c.cameraBrightness;
        setBrightness(brightness);
    }
    const bool shoot = shotWanted.exchange(false);
    if (!shoot) {
        std::lock_guard<std::mutex> lock(mutex);
        if (viewReady) return;  // the last one was not looked at yet
    }
    camera_fb_t* frame = esp_camera_fb_get();
    if (!frame || frame->len != PHOTO_BYTES) {
        ESP_LOGW(TAG, "No picture");
        if (frame) esp_camera_fb_return(frame);
        if (shoot) lastShot = Shot::Failed;
        if (!frame) now = State::Failed;
        return;
    }
    if (shoot) {
        tonePlay(shutterSound(), soundVolume(Sound::Shutter));
        lastShot = takePhoto(frame, c.cameraEffect) ? Shot::Stored : Shot::Failed;
    } else {
        publish(frame->buf, c.cameraEffect);
    }
    esp_camera_fb_return(frame);
    if (now != State::Live) ESP_LOGI(TAG, "First picture after %d ms", static_cast<int>((esp_timer_get_time() - since) / 1000));
    now = State::Live;
    pictures++;
    if (const int64_t passed = esp_timer_get_time() - since; passed >= MEASURE_US) {
        ESP_LOGI(TAG, "%.1f pictures per second", pictures * 1e6 / passed);
        since    = esp_timer_get_time();
        pictures = 0;
    }
}

/* --------------------------------- Photos -------------------------------- */

static void readList()
{
    std::vector<card::FileName> names;
    card::run([&](bool ready) {
        if (ready) names = card::files(APP_CAMERA, ".jpg");
        return ready;
    });
    std::sort(names.begin(), names.end());
    std::lock_guard<std::mutex> lock(mutex);
    photos  = std::move(names);
    finding = false;
}

// Large pictures from elsewhere are reduced as far as the decoder can
static std::shared_ptr<Photo> decode(const std::string& name)
{
    auto result  = std::make_shared<Photo>();
    result->name = name;
    std::string data;
    const bool ok = card::run([&](bool ready) { return ready && card::read(APP_CAMERA, name, data, MAX_FILE) == card::Result::Ok; });
    if (!ok || data.empty()) return result;
    esp_jpeg_image_cfg_t config = {};
    config.indata               = reinterpret_cast<uint8_t*>(data.data());
    config.indata_size          = data.size();
    config.out_format           = JPEG_IMAGE_FORMAT_RGB565;
    esp_jpeg_image_output_t size = {};
    if (esp_jpeg_get_image_info(&config, &size) != ESP_OK) return result;
    int scale = JPEG_IMAGE_SCALE_0;
    while (scale < JPEG_IMAGE_SCALE_1_8 && (size.width >> scale > VIEW_W || size.height >> scale > VIEW_H)) scale++;
    const int width = size.width >> scale, height = size.height >> scale;
    if (!width || !height || width > VIEW_W || height > VIEW_H) return result;
    result->pixels.resize(width * height);
    config.out_scale   = static_cast<esp_jpeg_image_scale_t>(scale);
    config.outbuf      = reinterpret_cast<uint8_t*>(result->pixels.data());
    config.outbuf_size = result->pixels.size() * sizeof(uint16_t);
    config.priv.read   = 0;
    if (esp_jpeg_decode(&config, &size) != ESP_OK) return result;
    result->width  = width;
    result->height = height;
    return result;
}

static void jobs()
{
    std::optional<std::string> toLoad, toRemove;
    bool list;
    {
        std::lock_guard<std::mutex> lock(mutex);
        toRemove = std::exchange(removeWanted, std::nullopt);
        toLoad   = std::exchange(loadWanted, std::nullopt);
        list     = std::exchange(findWanted, false);
    }
    if (toRemove) card::run([&](bool ready) { return ready && card::remove(APP_CAMERA, *toRemove); });
    if (list) readList();
    if (toLoad) {
        auto result = decode(*toLoad);
        std::lock_guard<std::mutex> lock(mutex);
        if (!loadWanted) photo = std::move(result);
    }
}

/* ---------------------------------- Task --------------------------------- */

static void cameraTask(void*)
{
    bool running = false;
    int restarts = 0;
    while (true) {
        ulTaskNotifyTake(pdTRUE, wanted && running ? pdMS_TO_TICKS(10) : portMAX_DELAY);
        jobs();
        if (wanted && !running && now == State::Starting) {
            running = start();
            if (!running) now = State::Failed;
        }
        if (running && now == State::Failed) {
            stop();
            running = false;
            if (wanted && restarts < MAX_RESTARTS) {
                restarts++;
                now = State::Starting;
                xTaskNotifyGive(task);
                continue;
            }
        }
        if (now == State::Live) restarts = 0;
        if (!wanted) {
            restarts = 0;
            if (running) stop();
            running = false;
            now     = State::Off;
            // It may have been opened again in between
            if (wanted) {
                now = State::Starting;
                xTaskNotifyGive(task);
            }
            continue;
        }
        if (running) live();
    }
}

void open()
{
    if (!task) {
        // It only reads the flash, therefore the stack may be in the external memory
        if (xTaskCreatePinnedToCoreWithCaps(cameraTask, "camera", 10 * 1024, nullptr, 2, &task, 1, MALLOC_CAP_SPIRAM) != pdPASS) {
            task = nullptr;
            now  = State::Failed;
            return;
        }
    }
    gesture  = Head::None;
    lastShot = Shot::None;
    if (!headConnected) {
        // Stays connected, because another task may be going through the list of connections at any time
        headConnected = true;
        GetHAL().onHeadPetGesture.connect([](HeadPetGesture g) {
            if (!wanted) return;
            if (g == HeadPetGesture::Tap) gesture = Head::Tap;
            if (g == HeadPetGesture::SwipeForward || g == HeadPetGesture::SwipeBackward) gesture = Head::Stroke;
        });
    }
    if (now != State::Live) now = State::Starting;
    wanted = true;
    xTaskNotifyGive(task);
}

void close()
{
    wanted = shotWanted = false;
    if (task) xTaskNotifyGive(task);
}

State state()
{
    return now;
}

const uint16_t* view()
{
    std::lock_guard<std::mutex> lock(mutex);
    if (!viewReady) return nullptr;
    viewReady = false;
    shown     = 1 - shown;
    return views[shown];
}

void shoot()
{
    if (now != State::Live || lastShot == Shot::Busy) return;
    lastShot   = Shot::Busy;
    shotWanted = true;
    xTaskNotifyGive(task);
}

Shot shot()
{
    const Shot result = lastShot;
    if (result == Shot::Stored || result == Shot::Failed) lastShot = Shot::None;
    return result;
}

Head head()
{
    return gesture.exchange(Head::None);
}

void find()
{
    if (!task) return;
    {
        std::lock_guard<std::mutex> lock(mutex);
        findWanted = finding = true;
    }
    xTaskNotifyGive(task);
}

bool found(std::vector<card::FileName>& names)
{
    std::lock_guard<std::mutex> lock(mutex);
    if (finding) return false;
    names = photos;
    return true;
}

void load(const std::string& name)
{
    if (!task) return;
    {
        std::lock_guard<std::mutex> lock(mutex);
        loadWanted = name;
        photo.reset();
    }
    xTaskNotifyGive(task);
}

std::shared_ptr<const Photo> loaded()
{
    std::lock_guard<std::mutex> lock(mutex);
    return photo;
}

void remove(const std::string& name)
{
    if (!task) return;
    {
        std::lock_guard<std::mutex> lock(mutex);
        removeWanted = name;
        findWanted = finding = true;
    }
    xTaskNotifyGive(task);
}

}  // namespace camera
