// SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// The chips of the CoreS3: power (AXP2101), port expander (AW9523), touch (FT6336) and display (ILI9342). The values of
// the registers, the start sequence of the ILI9342E and how to recognize it come from M5Stack.
#include "config.h"
#include "hal_bridge.h"
#include "stackchan_display.h"
#include <ai/assistant.h>
#include <algorithm>
#include <audio/sound_card.h>
#include <atomic>
#include <core/stored.h>
#include <device/device.h>
#include <device/i2c_registers.h>
#include <device/idle_timer.h>
#include <driver/spi_master.h>
#include <esp_lcd_ili9341.h>
#include <esp_lcd_panel_io.h>
#include <esp_lcd_panel_ops.h>
#include <esp_log.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <mutex>
#include <optional>

static const char* TAG = "Board";

namespace {

class Power {
public:
    struct Reading {
        bool external;  // cable plugged in, also when the battery is full
        bool charging;
    };

    explicit Power(i2c_master_bus_handle_t bus) : chip_(bus, 0x34)
    {
        chip_.write(0x97, 28);          // BLDO2
        chip_.write(0x69, 0b00110101);  // charging LED
        chip_.write(0x30, 0b00111111);  // all measurements
        chip_.write(0x90, 0xBF);        // which outputs are on
        chip_.write(0x94, 28);          // ALDO3 and ALDO4: 3.3 V
        chip_.write(0x95, 28);
        chip_.write(0x27, 0x00);        // times of the power button
        chip_.change(0x62, 0x1F, 14);   // charge current 700 mA
        light(0);
    }

    void light(int percent)
    {
        std::lock_guard<std::mutex> lock(outputs_);
        // DLDO1 supplies the backlight. Below 2.5 V it is dark.
        if (percent > 0) chip_.write(0x99, 20 + std::min(percent, 100) * 8 / 100);
        chip_.change(0x90, 0x80, percent > 0 ? 0x80 : 0);
    }

    // ALDO4 supplies the memory card
    void card(bool on)
    {
        std::lock_guard<std::mutex> lock(outputs_);
        chip_.change(0x90, 0x08, on ? 0x08 : 0);
    }

    void off() { chip_.change(0x10, 0x01, 0x01); }

    std::optional<Reading> read() const
    {
        uint8_t status = 0;
        if (chip_.read(0x01, &status, 1) != ESP_OK) return std::nullopt;
        const int current = status >> 5 & 3;  // 0 = none, 1 = into the battery, 2 = out of it
        if (current == 3) return std::nullopt;
        const bool full = (status & 7) == 4;
        return Reading{.external = current != 2 || full, .charging = current == 1};
    }

    std::optional<int> level() const
    {
        uint8_t percent = 0;
        if (chip_.read(0xA4, &percent, 1) != ESP_OK || percent > 100) return std::nullopt;
        return percent;
    }

private:
    I2cRegisters chip_;
    std::mutex outputs_;  // several tasks switch outputs in the same register
};

// Among other things, it holds the reset lines of display, touch, amplifier and camera
class Ports {
public:
    explicit Ports(i2c_master_bus_handle_t bus) : chip_(bus, 0x58)
    {
        static constexpr uint8_t START[][2] = {
            {0x02, 0b00000111}, {0x03, 0b10001111},  // levels
            {0x04, 0b00011000}, {0x05, 0b00001100},  // directions
            {0x11, 0b00010000},                      // port 0 push-pull
            {0x12, 0xFF},       {0x13, 0xFF},        // no LED mode
        };
        for (const auto& [reg, value] : START) chip_.write(reg, value);
        vTaskDelay(pdMS_TO_TICKS(50));
    }

    void resetDisplay()
    {
        chip_.write(0x03, 0b10000000);
        vTaskDelay(pdMS_TO_TICKS(20));
        resetCamera(true);
        vTaskDelay(pdMS_TO_TICKS(10));
    }

    // The camera is only out of reset while it is used
    void resetCamera(bool on) { chip_.write(0x03, on ? 0b10000010 : 0b10000011); }

private:
    I2cRegisters chip_;
};

class Touch {
public:
    explicit Touch(i2c_master_bus_handle_t bus) : chip_(bus, 0x38) {}

    // Newer devices have another display. It can only be told from the firmware of the touch chip.
    bool hasNewDisplay() const
    {
        for (int attempt = 0; attempt < 5; attempt++) {
            uint8_t info[6] = {};  // 0 = chip, 3 = firmware, 5 = manufacturer
            if (chip_.write(0x00, 0x00) && chip_.read(0xA3, info, sizeof(info)) == ESP_OK && info[0] && info[5]) {
                ESP_LOGI(TAG, "Touch chip %02X, firmware %02X, manufacturer %02X", info[0], info[3], info[5]);
                return info[3] == 0x12 && info[5] == 0x11;
            }
            vTaskDelay(pdMS_TO_TICKS(20));
        }
        ESP_LOGW(TAG, "The touch chip does not answer, assuming the older display");
        return false;
    }

    // After an error the last touch remains until the next reading
    void poll()
    {
        uint8_t data[5];
        const esp_err_t err = chip_.read(0x02, data, sizeof(data));
        if (err != ESP_OK) {
            if (failures_++ % 50 == 0) ESP_LOGW(TAG, "Touch: %s", esp_err_to_name(err));
            return;
        }
        failures_ = 0;
        hal_bridge::set_touch_point(data[0] & 0x0F, (data[1] & 0x0F) << 8 | data[2], (data[3] & 0x0F) << 8 | data[4]);
    }

private:
    I2cRegisters chip_;
    unsigned failures_ = 0;
};

i2c_master_bus_handle_t openI2c()
{
    i2c_master_bus_config_t config      = {};
    config.i2c_port                     = I2C_NUM_1;
    config.sda_io_num                   = AUDIO_CODEC_I2C_SDA_PIN;
    config.scl_io_num                   = AUDIO_CODEC_I2C_SCL_PIN;
    config.clk_source                   = I2C_CLK_SRC_DEFAULT;
    config.glitch_ignore_cnt            = 7;
    config.flags.enable_internal_pullup = true;
    i2c_master_bus_handle_t bus;
    ESP_ERROR_CHECK(i2c_new_master_bus(&config, &bus));
    return bus;
}

void startNewDisplay(esp_lcd_panel_io_handle_t io)
{
    struct Command {
        uint8_t code;
        std::initializer_list<uint8_t> data;
        int waitMs = 0;
    };
    const Command commands[] = {
        {0xDD, {0x01}},
        {0x3A, {0x55}},
        {0x21, {}},
        {0x36, {0x08}},
        {0xD5, {0x00}},
        {0xB1, {0x22}},
        {0xC8, {0x38}},
        {0xCB, {0x1C}},
        {0xC9, {0x1A}},
        {0xCA, {0x1A}},
        {0xB7, {0x5A, 0x41, 0x11, 0x19}},
        {0xE4, {0x04, 0x08, 0x11, 0x06, 0x12, 0x07, 0x3A, 0x76, 0x47, 0x07, 0x0F, 0x0A, 0x11, 0x19, 0x05}},
        {0xE5, {0x02, 0x03, 0x07, 0x06, 0x12, 0x07, 0x36, 0x5F, 0x48, 0x06, 0x10, 0x0C, 0x16, 0x14, 0x09}},
        {0x11, {}, 120},
        {0x29, {}, 120},
    };
    for (const Command& c : commands) {
        ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(io, c.code, c.data.size() ? c.data.begin() : nullptr, c.data.size()));
        if (c.waitMs) vTaskDelay(pdMS_TO_TICKS(c.waitMs));
    }
}

StackChanAvatarDisplay* openDisplay(Ports& ports, const Touch& touch)
{
    spi_bus_config_t bus = {};
    bus.mosi_io_num      = GPIO_NUM_37;
    // Also the data/command line of the display. Its driver only drives the pin during its own transfers, and while the
    // card is addressed it has the bus to itself.
    bus.miso_io_num      = GPIO_NUM_35;
    bus.sclk_io_num      = GPIO_NUM_36;
    bus.quadwp_io_num    = GPIO_NUM_NC;
    bus.quadhd_io_num    = GPIO_NUM_NC;
    bus.max_transfer_sz  = DISPLAY_WIDTH * DISPLAY_HEIGHT * sizeof(uint16_t);
    ESP_ERROR_CHECK(spi_bus_initialize(SPI3_HOST, &bus, SPI_DMA_CH_AUTO));

    esp_lcd_panel_io_spi_config_t wires = {};
    wires.cs_gpio_num                   = GPIO_NUM_3;
    wires.dc_gpio_num                   = GPIO_NUM_35;
    wires.spi_mode                      = 2;
    wires.pclk_hz                       = 40 * 1000 * 1000;
    wires.trans_queue_depth             = 10;
    wires.lcd_cmd_bits                  = 8;
    wires.lcd_param_bits                = 8;
    esp_lcd_panel_io_handle_t io;
    ESP_ERROR_CHECK(esp_lcd_new_panel_io_spi(SPI3_HOST, &wires, &io));
    gpio_pullup_en(GPIO_NUM_35);  // for the memory card

    esp_lcd_panel_dev_config_t config = {};
    config.reset_gpio_num             = GPIO_NUM_NC;
    config.rgb_ele_order              = LCD_RGB_ELEMENT_ORDER_BGR;
    config.bits_per_pixel             = 16;
    esp_lcd_panel_handle_t panel;
    ESP_ERROR_CHECK(esp_lcd_new_panel_ili9341(io, &config, &panel));

    esp_lcd_panel_reset(panel);
    ports.resetDisplay();
    esp_lcd_panel_init(panel);
    if (touch.hasNewDisplay()) startNewDisplay(io);
    esp_lcd_panel_invert_color(panel, true);
    esp_lcd_panel_swap_xy(panel, false);
    esp_lcd_panel_mirror(panel, false, false);
    return new StackChanAvatarDisplay(io, panel);
}

class Board {
public:
    const i2c_master_bus_handle_t i2c = openI2c();
    Power power{i2c};
    Ports ports{i2c};
    Touch touch{i2c};
    StackChanAvatarDisplay* const display = openDisplay(ports, touch);
    IdleTimer idle;
    std::atomic<int> batteryLevel{100};
    std::atomic<bool> charging{false}, onBattery{false};

    Board()
    {
        static constexpr int SLEEP_AFTER = 300;
        idle.set(SLEEP_AFTER, std::max<int>(0, stored::number("xiaozhi", "idle_sec", 600)));
        idle.onSleep = [this](bool asleep) { display->setSleeping(asleep); };
        idle.onEnd   = [this] { power.off(); };
        readPower();

        esp_timer_create_args_t timer = {};
        timer.callback                = [](void* self) { static_cast<Board*>(self)->poll(); };
        timer.arg                     = this;
        timer.name                    = "board";
        timer.skip_unhandled_events   = true;
        esp_timer_handle_t handle;
        ESP_ERROR_CHECK(esp_timer_create(&timer, &handle));
        ESP_ERROR_CHECK(esp_timer_start_periodic(handle, POLL_MS * 1000));

        power.light(std::max<int>(10, stored::number("display", "brightness", 75)));
    }

private:
    static constexpr int POLL_MS = 20;
    const bool offOnCable_       = stored::flag("xiaozhi", "ext_pwr", false);
    int polls_                   = 0;
    bool counting_               = false;

    void poll()
    {
        touch.poll();
        if (++polls_ < 1000 / POLL_MS) return;
        polls_ = 0;
        readPower();
        idle.tick(counting_ && assistant::resting());
    }

    // If something cannot be read, the last value stays
    void readPower()
    {
        const auto now     = power.read();
        const auto percent = power.level();
        if (percent) batteryLevel = *percent;
        if (!now) return;
        charging  = now->charging;
        onBattery = !now->external;
        counting_ = onBattery || offOnCable_;
    }
};

Board* board = nullptr;

}  // namespace

namespace hal_bridge {

void board_init()
{
    board = new Board;
}

void board_card_power(bool on)
{
    board->power.card(on);
}

void board_camera_reset(bool on)
{
    board->ports.resetCamera(on);
}

i2c_master_bus_handle_t board_get_i2c_bus()
{
    return board->i2c;
}

StackChanAvatarDisplay& board_get_display()
{
    return *board->display;
}

// Created when it is needed for the first time, because the audio clock runs from then on
SoundCard& board_get_sound_card()
{
    static SoundCard card(board->i2c);
    return card;
}

int board_get_battery_level()
{
    return board->batteryLevel;
}

bool board_is_battery_charging()
{
    return board->charging;
}

bool board_is_on_battery()
{
    return board->onBattery;
}

void board_set_backlight_brightness(uint8_t brightness, bool permanent)
{
    board->power.light(brightness);
    if (permanent) stored::setNumber("display", "brightness", brightness);
}

void board_set_awake(bool awake)
{
    if (awake) board->idle.wake();
    // The connection to the AI also stays open while nobody talks. Waking up for every beacon delays it a little, that is
    // only worth it on battery.
    wlanSaveEnergy(!awake && board->onBattery);
}

void board_power_off()
{
    board->power.off();
}

}  // namespace hal_bridge
