/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */
#include "hal.h"
#include <esp_heap_caps.h>
#include <esp_rom_sys.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <memory>
#include <mooncake_log.h>
#include "board/config.h"
#include <driver/gpio.h>
#include <nvs_flash.h>

static std::unique_ptr<Hal> _hal_instance;
static const std::string_view _tag = "HAL";

Hal& GetHAL()
{
    if (!_hal_instance) {
        mclog::tagInfo(_tag, "creating hal instance");
        _hal_instance = std::make_unique<Hal>();
    }
    return *_hal_instance.get();
}

// Tells who did not get memory. It may be called from anywhere, also from an interrupt, so it only uses the ROM.
static void onAllocFailed(size_t size, uint32_t caps, const char* function)
{
    static uint32_t last = 0;
    const uint32_t now   = xTaskGetTickCountFromISR();
    if (last != 0 && now - last < pdMS_TO_TICKS(200)) return;
    last = now;
    esp_rom_printf("No memory: %u bytes, caps 0x%x, %s, %u for DMA free, %u in one piece\n", static_cast<unsigned>(size),
                   static_cast<unsigned>(caps), function, static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_DMA)),
                   static_cast<unsigned>(heap_caps_get_largest_free_block(MALLOC_CAP_DMA)));
}

void Hal::init()
{
    mclog::tagInfo(_tag, "init");
    heap_caps_register_failed_alloc_callback(onAllocFailed);

    // A software restart leaves the pins as they are. After the assistant the audio clock would go on
    // and disturb the Wi-Fi of the menu. The assistant sets them up again.
    for (gpio_num_t pin : {AUDIO_I2S_GPIO_MCLK, AUDIO_I2S_GPIO_BCLK, AUDIO_I2S_GPIO_WS, AUDIO_I2S_GPIO_DOUT}) {
        gpio_reset_pin(pin);
    }

    // Initialize NVS
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    board_init();
    head_touch_init();
    io_expander_init();
    rtc_init();
    imu_init();
    servo_init();
    lvgl_init();
}

/* -------------------------------------------------------------------------- */
/*                                   System                                   */
/* -------------------------------------------------------------------------- */
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <esp_system.h>
#include <esp_timer.h>

void Hal::delay(std::uint32_t ms)
{
    vTaskDelay(pdMS_TO_TICKS(ms));
}

std::uint32_t Hal::millis()
{
    return esp_timer_get_time() / 1000;
}

void Hal::feedTheDog()
{
    vTaskDelay(1);
}

void Hal::reboot()
{
    esp_restart();
}

void Hal::updateHeapStatusLog()
{
    static uint32_t last_log_tick = 0;
    if (millis() - last_log_tick < 10000) {
        return;
    }
    last_log_tick = millis();
    mclog::tagInfo(_tag, "free internal memory: {}, lowest: {}, largest block: {}",
                   heap_caps_get_free_size(MALLOC_CAP_INTERNAL), heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL),
                   heap_caps_get_largest_free_block(MALLOC_CAP_DMA));
}

/* -------------------------------------------------------------------------- */
/*                                   Assistant                                  */
/* -------------------------------------------------------------------------- */
#include "board/hal_bridge.h"
#include <stackchan/stackchan.h>
#include <ai/assistant.h>
#include <ai/reminders.h>
#include <audio/sound_card.h>
#include <core/stored.h>
#include <device/device.h>
#include <device/leds.h>
#include <device/note_effects.h>
#include <ui/overlay.h>

void Hal::board_init()
{
    mclog::tagInfo(_tag, "assistant board init");

    hal_bridge::board_init();
}

static void _stackchan_update_task(void* param)
{
    std::unique_ptr<Overlay> overlay;

    while (1) {
        // Less often during a conversation, the audio needs the time
        vTaskDelay(pdMS_TO_TICKS(assistant::resting() || (overlay && overlay->active()) ? 20 : 120));
        remindersUpdate();
        batteryUpdate(true);
        noteToneUpdate(true);

        LvglLockGuard lock;
        GetStackChan().update();
        leds::update();
        if (!overlay) {
            overlay = std::make_unique<Overlay>(noteEffects);
            overlay->setTargets([]() { GetHAL().requestWarmReboot(0); },
                                []() { GetHAL().requestWarmReboot(Hal::WARM_SETTINGS); });
        }
        overlay->update(standbyOff());
        standbyUpdateAi(!assistant::resting());
    }
}

void Hal::startAssistant()
{
    mclog::tagInfo(_tag, "start assistant");

    auto& motion = GetStackChan().motion();
    motion.setAutoAngleSyncEnabled(true);
    motion.setAutoTorqueReleaseEnabled(true);

    // Start stackchan update task
    xTaskCreatePinnedToCore(_stackchan_update_task, "stackchan", 6144, NULL, 3, NULL, 1);

    assistant::run();
}

uint8_t Hal::getBatteryLevel()
{
    return hal_bridge::board_get_battery_level();
}

bool Hal::isBatteryCharging()
{
    return hal_bridge::board_is_battery_charging();
}

/* -------------------------------------------------------------------------- */
/*                                   Display                                  */
/* -------------------------------------------------------------------------- */
#include "board/hal_bridge.h"

void Hal::lvglLock()
{
    hal_bridge::disply_lvgl_lock();
}

void Hal::lvglUnlock()
{
    hal_bridge::disply_lvgl_unlock();
}

void Hal::setBackLightBrightness(uint8_t brightness, bool permanent)
{
    hal_bridge::board_set_backlight_brightness(brightness, permanent);
}

void Hal::setSpeakerVolume(uint8_t volume, bool permanent)
{
    // In the menu the sound card stays off, its clock would only disturb the Wi-Fi
    if (assistant::running()) {
        hal_bridge::board_get_sound_card().setVoiceVolume(volume, permanent);
    } else if (permanent) {
        stored::setNumber("audio", "output_volume", volume);
    }
}

uint8_t Hal::getSpeakerVolume()
{
    if (assistant::running()) return hal_bridge::board_get_sound_card().voiceVolume();
    const int volume = stored::number("audio", "output_volume", 70);
    return volume > 0 ? volume : 10;
}

/* -------------------------------------------------------------------------- */
/*                                    Lvgl                                    */
/* -------------------------------------------------------------------------- */
#include "board/hal_bridge.h"
#include <stackchan/stackchan.h>

static void lvgl_read_cb(lv_indev_t* indev, lv_indev_data_t* data)
{
    hal_bridge::lock();
    auto& bridge_data = hal_bridge::get_data();

    // mclog::tagInfo(_tag, "touchpoint: {}, x: {}, y: {}", bridge_data.touchPoint.num, bridge_data.touchPoint.x,
    //                bridge_data.touchPoint.y);

    static bool swallow = false;
    if (bridge_data.touchPoint.num == 0) {
        swallow     = false;
        data->state = LV_INDEV_STATE_RELEASED;
    } else if (swallow || bridge_data.touchWakesOnly) {
        // Ignore this touch until the finger is lifted, it only wakes the screen
        swallow     = true;
        data->state = LV_INDEV_STATE_RELEASED;
        lv_display_trigger_activity(nullptr);
    } else {
        data->state   = LV_INDEV_STATE_PRESSED;
        data->point.x = bridge_data.touchPoint.x;
        data->point.y = bridge_data.touchPoint.y;
    }

    hal_bridge::unlock();
}

void Hal::lvgl_init()
{
    mclog::tagInfo(_tag, "lvgl init");

    hal_bridge::disply_lvgl_lock();

    mclog::tagInfo(_tag, "create lvgl touchpad indev");
    lvTouchpad = lv_indev_create();
    lv_indev_set_type(lvTouchpad, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(lvTouchpad, lvgl_read_cb);
    lv_indev_set_group(lvTouchpad, lv_group_get_default());
    lv_indev_set_display(lvTouchpad, hal_bridge::display_get_lvgl_display());

    hal_bridge::disply_lvgl_unlock();
}

/* -------------------------------------------------------------------------- */
/*                                 Warm Reboot                                */
/* -------------------------------------------------------------------------- */

static constexpr const char* _warm_boot_nvs_ns  = "warm_boot";
static constexpr const char* _warm_boot_nvs_key = "app_index";

void Hal::requestWarmReboot(int appIndex)
{
    mclog::tagInfo(_tag, "warm reboot request to app index: {}", appIndex);

    stored::setNumber(_warm_boot_nvs_ns, _warm_boot_nvs_key, appIndex);

    delay(100);
    esp_restart();
}

int Hal::getWarmRebootTarget()
{
    return stored::number(_warm_boot_nvs_ns, _warm_boot_nvs_key, -1);
}

void Hal::clearWarmRebootRequest()
{
    mclog::tagInfo(_tag, "clear warm reboot request");

    stored::setNumber(_warm_boot_nvs_ns, _warm_boot_nvs_key, -1);
}
