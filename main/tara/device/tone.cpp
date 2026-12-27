// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#include "tone.h"
#include "audio/sound_card.h"
#include <algorithm>
#include <atomic>
#include <cmath>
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
            for (int done = 0; done < total;) {
                for (size_t i = 0; i < chunk.size(); i++, done++) {
                    // Fade in and out softly, otherwise it clicks
                    const int edge = std::min(done, total - done);
                    float level    = t.level * std::clamp(edge / (rate * 0.01f), 0.0f, 1.0f);
                    if (t.bell) level *= expf(-3.0f * done / total);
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
