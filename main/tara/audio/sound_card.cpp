// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#include "sound_card.h"
#include "core/stored.h"
#include "device/leds.h"
#include <algorithm>
#include <array>
#include <driver/gpio.h>
#include <driver/i2s_std.h>
#include <driver/i2s_tdm.h>
#include <esp_codec_dev_defaults.h>
#include <esp_log.h>
#include <hal/board/config.h>

static const char* TAG = "SoundCard";

static constexpr int DMA_FRAMES = 240;  // 10 ms
static_assert(6 * DMA_FRAMES * 1000 / SoundCard::RATE == SoundCard::DELAY_MS);

SoundCard::SoundCard(i2c_master_bus_handle_t i2c)
{
    const int saved = stored::number("audio", "output_volume", voiceVolume_);
    voiceVolume_    = saved > 0 ? saved : 10;

    // The amplifier takes plain stereo. The converter sends four slots per frame: two microphones, the signal of the
    // amplifier and an empty one.
    i2s_chan_config_t channels   = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    channels.dma_frame_num       = DMA_FRAMES;
    channels.auto_clear_after_cb = true;  // silence instead of a repetition if nothing comes in time
    i2s_chan_handle_t tx, rx;
    ESP_ERROR_CHECK(i2s_new_channel(&channels, &tx, &rx));

    i2s_std_config_t out = {
        .clk_cfg  = I2S_STD_CLK_DEFAULT_CONFIG(RATE),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {.mclk = AUDIO_I2S_GPIO_MCLK,
                     .bclk = AUDIO_I2S_GPIO_BCLK,
                     .ws   = AUDIO_I2S_GPIO_WS,
                     .dout = AUDIO_I2S_GPIO_DOUT,
                     .din  = I2S_GPIO_UNUSED,
                     .invert_flags = {}},
    };
    const auto slots = static_cast<i2s_tdm_slot_mask_t>(I2S_TDM_SLOT0 | I2S_TDM_SLOT1 | I2S_TDM_SLOT2 | I2S_TDM_SLOT3);
    i2s_tdm_config_t in = {
        .clk_cfg  = I2S_TDM_CLK_DEFAULT_CONFIG(RATE),
        .slot_cfg = I2S_TDM_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO, slots),
        .gpio_cfg = {.mclk = AUDIO_I2S_GPIO_MCLK,
                     .bclk = AUDIO_I2S_GPIO_BCLK,
                     .ws   = AUDIO_I2S_GPIO_WS,
                     .dout = I2S_GPIO_UNUSED,
                     .din  = AUDIO_I2S_GPIO_DIN,
                     .invert_flags = {}},
    };
    ESP_ERROR_CHECK(i2s_channel_init_std_mode(tx, &out));
    ESP_ERROR_CHECK(i2s_channel_init_tdm_mode(rx, &in));
    // At the usual strength the clock edges disturb the Wi-Fi reception so much that hardly a packet gets through. MCLK
    // runs from here on, also while the channels are stopped.
    for (gpio_num_t pin : {AUDIO_I2S_GPIO_MCLK, AUDIO_I2S_GPIO_BCLK, AUDIO_I2S_GPIO_WS, AUDIO_I2S_GPIO_DOUT}) {
        ESP_ERROR_CHECK_WITHOUT_ABORT(gpio_set_drive_capability(pin, GPIO_DRIVE_CAP_0));
    }
    ESP_ERROR_CHECK(i2s_channel_enable(tx));
    ESP_ERROR_CHECK(i2s_channel_enable(rx));

    audio_codec_i2s_cfg_t bus = {.port = I2S_NUM_0, .rx_handle = rx, .tx_handle = tx};
    const auto* data          = audio_codec_new_i2s_data(&bus);
    audio_codec_i2c_cfg_t at  = {.port = I2C_NUM_1, .addr = AUDIO_CODEC_AW88298_ADDR, .bus_handle = i2c};

    aw88298_codec_cfg_t amplifier          = {};
    amplifier.ctrl_if                      = audio_codec_new_i2c_ctrl(&at);
    amplifier.gpio_if                      = audio_codec_new_gpio();
    amplifier.reset_pin                    = GPIO_NUM_NC;
    amplifier.hw_gain.pa_voltage           = 5.0f;
    amplifier.hw_gain.codec_dac_voltage    = 3.3f;
    amplifier.hw_gain.pa_gain              = 1;
    esp_codec_dev_cfg_t device             = {
                    .dev_type = ESP_CODEC_DEV_TYPE_OUT, .codec_if = aw88298_codec_new(&amplifier), .data_if = data};
    output_ = esp_codec_dev_new(&device);

    at.addr                        = AUDIO_CODEC_ES7210_ADDR;
    es7210_codec_cfg_t converter   = {};
    converter.ctrl_if              = audio_codec_new_i2c_ctrl(&at);
    converter.mic_selected         = ES7210_SEL_MIC1 | ES7210_SEL_MIC2 | ES7210_SEL_MIC3;
    device                         = {.dev_type = ESP_CODEC_DEV_TYPE_IN, .codec_if = es7210_codec_new(&converter), .data_if = data};
    input_                         = esp_codec_dev_new(&device);
    if (!output_ || !input_) ESP_LOGE(TAG, "Amplifier or microphones do not answer");
}

void SoundCard::openOutput()
{
    if (outputOpen_) return;
    std::lock_guard lock(opening_);
    // One 32-bit value per frame, so that a frame is as long as the four 16-bit slots of the input
    esp_codec_dev_sample_info_t format = {};
    format.bits_per_sample             = 32;
    format.channel                     = 1;
    format.sample_rate                 = RATE;
    if (ESP_ERROR_CHECK_WITHOUT_ABORT(esp_codec_dev_open(output_, &format)) != ESP_OK) return;
    outputOpen_ = true;
    usedVolume_ = -1;
    useVolume(-1);
}

void SoundCard::closeOutput()
{
    if (!outputOpen_.exchange(false)) return;
    std::lock_guard lock(opening_);
    ESP_ERROR_CHECK_WITHOUT_ABORT(esp_codec_dev_close(output_));
}

void SoundCard::write(const int16_t* pcm, size_t count)
{
    if (!outputOpen_) return;
    leds::playing();
    std::array<int32_t, DMA_FRAMES> wide;
    while (count) {
        const size_t part = std::min(count, wide.size());
        std::transform(pcm, pcm + part, wide.begin(), [](int16_t v) { return v * 65536; });
        if (ESP_ERROR_CHECK_WITHOUT_ABORT(esp_codec_dev_write(output_, wide.data(), part * sizeof(wide[0]))) != ESP_OK) return;
        pcm += part;
        count -= part;
    }
}

void SoundCard::setVoiceVolume(int percent, bool permanent)
{
    voiceVolume_ = percent;
    if (permanent) stored::setNumber("audio", "output_volume", percent);
}

void SoundCard::useVolume(int percent)
{
    const int wanted = percent < 0 ? voiceVolume_.load() : percent;
    if (wanted == usedVolume_) return;
    usedVolume_ = wanted;
    // The I2C bus is shared and a write to the amplifier can get lost. The driver only logs that and returns no error,
    // so the same value is written twice.
    for (int i = 0; i < 2; i++) ESP_ERROR_CHECK_WITHOUT_ABORT(esp_codec_dev_set_out_vol(output_, wanted));
}

void SoundCard::openInput(float gainDb)
{
    if (inputOpen_) return;
    std::lock_guard lock(opening_);
    esp_codec_dev_sample_info_t format = {};
    format.bits_per_sample             = 16;
    format.channel                     = 4;
    format.channel_mask                = ESP_CODEC_DEV_MAKE_CHANNEL_MASK(0) | ESP_CODEC_DEV_MAKE_CHANNEL_MASK(1);
    format.sample_rate                 = RATE;
    if (ESP_ERROR_CHECK_WITHOUT_ABORT(esp_codec_dev_open(input_, &format)) != ESP_OK) return;
    ESP_ERROR_CHECK_WITHOUT_ABORT(esp_codec_dev_set_in_channel_gain(input_, ESP_CODEC_DEV_MAKE_CHANNEL_MASK(0), gainDb));
    inputOpen_ = true;
}

void SoundCard::closeInput()
{
    if (!inputOpen_.exchange(false)) return;
    std::lock_guard lock(opening_);
    ESP_ERROR_CHECK_WITHOUT_ABORT(esp_codec_dev_close(input_));
}

bool SoundCard::read(int16_t* frames, size_t count)
{
    return inputOpen_ && esp_codec_dev_read(input_, frames, count * INPUTS * sizeof(int16_t)) == ESP_CODEC_DEV_OK;
}
