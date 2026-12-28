// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#include "tone.h"
#include "audio/sound_card.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <esp_random.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <hal/board/hal_bridge.h>
#include <memory>

static std::atomic<bool> playing{false};

namespace {
struct Job {
    std::vector<Tone> tones;
    int volume;
};
}  // namespace

// A task of its own because the output blocks until everything has been played
static void playTask(void* param)
{
    {
        std::unique_ptr<Job> job(static_cast<Job*>(param));
        SoundCard& card = hal_bridge::board_get_sound_card();
        card.openOutput();
        card.useVolume(job->volume);
        constexpr int rate = SoundCard::RATE;
        std::vector<int16_t> chunk(rate / 50);
        for (const Tone& t : job->tones) {
            const int total = rate / 1000 * t.ms;
            float low = 0, band = 0;  // state of the filter for noise
            const float cut = 2 * sinf(3.1415927f * t.hz / rate);
            for (int done = 0; done < total;) {
                for (size_t i = 0; i < chunk.size(); i++, done++) {
                    // Fade in and out softly, otherwise it clicks
                    const int edge = std::min(done, total - done);
                    float level    = t.level * std::clamp(edge / (rate * (t.noise ? 0.0005f : 0.01f)), 0.0f, 1.0f);
                    if (t.bell) level *= expf(-3.0f * done / total);
                    if (t.noise) {
                        low += cut * band;
                        const float white = static_cast<int32_t>(esp_random()) / 2147483648.0f;
                        band += cut * (white - low - 0.7f * band);
                        chunk[i] = static_cast<int16_t>(std::clamp(level * band, -32767.0f, 32767.0f));
                        continue;
                    }
                    chunk[i] = t.hz ? static_cast<int16_t>(level * sinf(6.2831853f * t.hz * (done % rate) / rate)) : 0;
                }
                card.write(chunk.data(), chunk.size());
            }
        }
        std::fill(chunk.begin(), chunk.end(), 0);
        for (int i = 0; i < 8; i++) card.write(chunk.data(), chunk.size());
        card.closeOutput();
    }
    playing = false;
    vTaskDelete(nullptr);
}

std::vector<Tone> shutterSound()
{
    return {{.hz = 2600, .ms = 18, .level = 26000, .bell = true, .noise = true},
            {.hz = 900, .ms = 22, .level = 20000, .bell = true, .noise = true},
            {.hz = 0, .ms = 45},
            {.hz = 1900, .ms = 16, .level = 24000, .bell = true, .noise = true},
            {.hz = 700, .ms = 45, .level = 18000, .bell = true, .noise = true}};
}

bool tonePlay(std::vector<Tone> tones, int volume)
{
    if (volume <= 0) return true;
    if (playing.exchange(true)) return false;
    auto* param = new Job{std::move(tones), volume};
    if (xTaskCreate(playTask, "ton", 4096, param, 3, nullptr) == pdPASS) return true;
    delete param;
    playing = false;
    return false;
}
