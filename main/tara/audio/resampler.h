// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// Converts the sample rate piece by piece, with the converter of Espressif.
#pragma once
#include <cstdint>
#include <esp_ae_rate_cvt.h>
#include <vector>

class Resampler {
public:
    Resampler(int from, int to, int channels) : channels_(channels)
    {
        esp_ae_rate_cvt_cfg_t config = {
            .src_rate        = static_cast<uint32_t>(from),
            .dest_rate       = static_cast<uint32_t>(to),
            .channel         = static_cast<uint8_t>(channels),
            .bits_per_sample = 16,
            .complexity      = 2,
            .perf_type       = ESP_AE_RATE_CVT_PERF_TYPE_SPEED,
        };
        if (esp_ae_rate_cvt_open(&config, &handle_) != ESP_AE_ERR_OK) handle_ = nullptr;
    }
    ~Resampler()
    {
        if (handle_) esp_ae_rate_cvt_close(handle_);
    }
    Resampler(const Resampler&)            = delete;
    Resampler& operator=(const Resampler&) = delete;

    // Appends to out. frames: values per channel
    void run(const int16_t* in, size_t frames, std::vector<int16_t>& out)
    {
        uint32_t count = 0;
        if (!handle_ || esp_ae_rate_cvt_get_max_out_sample_num(handle_, frames, &count) != ESP_AE_ERR_OK) return;
        const size_t before = out.size();
        out.resize(before + static_cast<size_t>(count) * channels_);
        if (esp_ae_rate_cvt_process(handle_, const_cast<int16_t*>(in), frames, out.data() + before, &count) != ESP_AE_ERR_OK) {
            count = 0;
        }
        out.resize(before + static_cast<size_t>(count) * channels_);
    }

    void reset()
    {
        if (handle_) esp_ae_rate_cvt_reset(handle_);
    }

private:
    const int channels_;
    void* handle_ = nullptr;
};
