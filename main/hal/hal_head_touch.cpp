/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */
#include "hal.h"
#include "drivers/Si12T/Si12T.h"
#include "board/hal_bridge.h"
#include <mooncake_log.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

static const std::string_view _tag = "HAL-HeadTouch";

static void _head_touch_update_task(void* param)
{
    mclog::tagInfo(_tag, "start update task");

    si12t_handle_t si12t = (si12t_handle_t)param;
    uint8_t touch_result = 0;
    uint8_t strength[3]  = {};

    HeadGestureRecognizer recognizer;
    unsigned failures = 0;
    // Several weak touches in a row mean that the sensor has a wrong idea of the untouched head
    constexpr int WEAK_MAX             = 3;
    constexpr uint32_t WEAK_WITHIN_MS  = 10000;
    int weak                           = 0;
    uint32_t weakSince                 = 0;

    vTaskDelay(pdMS_TO_TICKS(200));

    while (1) {
        // Read data
        const esp_err_t err = si12t_read_touch_result(si12t, &touch_result);
        if (err != ESP_OK) {
            // Says nothing about the touch, so it must not count as another reading of the old value
            if (failures++ % 50 == 0) mclog::tagWarn(_tag, "reading failed: {}, {} so far", esp_err_to_name(err), failures);
            vTaskDelay(pdMS_TO_TICKS(HeadGestureRecognizer::PERIOD_MS));
            continue;
        }
        si12t_parse_touch_result_to(touch_result, strength);

        // Update and fire event
        const uint32_t now           = GetHAL().millis();
        const HeadPetGesture gesture = recognizer.update(strength, now);
        if (gesture == HeadPetGesture::Tap || gesture == HeadPetGesture::Release) {
            const auto& peak = recognizer.peak();
            const char* kind = gesture == HeadPetGesture::Tap ? "tap" : recognizer.stroked() ? "stroke" : recognizer.firm() ? "no tap" : "too weak";
            mclog::tagInfo(_tag, "{}, front {}, middle {}, back {}, {} ms", kind, peak[0], peak[1], peak[2],
                           recognizer.duration());
            if (recognizer.firm()) {
                weak = 0;
            } else {
                if (!weak || now - weakSince > WEAK_WITHIN_MS) weak = 0, weakSince = now;
                // Only here, where nothing is reported: a hand on the head would become part of the reference
                if (++weak >= WEAK_MAX) {
                    weak = 0;
                    mclog::tagInfo(_tag, "new reference: {}", esp_err_to_name(si12t_reset_reference(si12t)));
                }
            }
        }
        if (gesture != HeadPetGesture::None) {
            GetHAL().onHeadPetGesture.emit(gesture);
        }

        vTaskDelay(pdMS_TO_TICKS(HeadGestureRecognizer::PERIOD_MS));
    }
}

void Hal::head_touch_init()
{
    mclog::tagInfo(_tag, "init");

    auto i2c_bus = hal_bridge::board_get_i2c_bus();

    si12t_config_t si12t_cfg = {
        .i2c_bus  = i2c_bus,
        .dev_addr = SI12T_GND_ADDRESS,
    };
    static si12t_handle_t si12t;
    si12t_init(&si12t_cfg, &si12t);
    si12t_setup(si12t, SI12T_TYPE_LOW, SI12T_SENSITIVITY_LEVEL_3);

    xTaskCreatePinnedToCoreWithCaps(_head_touch_update_task, "headtouch", 1024 * 6, si12t, 2, NULL, 1,
                                    MALLOC_CAP_SPIRAM);
}
