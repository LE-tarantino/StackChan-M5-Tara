// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// The microphone with the audio front end of Espressif (ESP-SR): it recognizes the wake word and records what is said.
//
// Two tasks: one reads the sound card and feeds the front end, the other fetches the result. A new mode is only a wish at
// first. The fetching task carries it out between two results, because the front end must not be switched while it is
// working. Until then the reading task goes on feeding, otherwise the other one would wait for a result forever.
#pragma once
#include "sound_card.h"
#include <atomic>
#include <esp_afe_sr_models.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <functional>
#include <model_path.h>
#include <mutex>
#include <vector>

enum class MicMode {
    Off,  // goes on running for a few seconds, in case the next conversation follows
    Ready,  // switched on, nobody listens
    WakeWord,
    Record,
};

class Microphone {
public:
    static constexpr int RATE     = 16000;  // of the recording
    static constexpr int BLOCK_MS = 60;

    // Both are called in the fetching task. After the wake word the mode is Ready.
    std::function<void()> onWakeWord;
    std::function<void(std::vector<int16_t>)> onRecorded;

    bool begin(SoundCard& card, srmodel_list_t* models);
    void set(MicMode mode);

private:
    SoundCard* card_ = nullptr;
    const esp_afe_sr_iface_t* afe_ = nullptr;
    esp_afe_sr_data_t* data_ = nullptr;
    bool hasWakeWord_ = false;
    float gain_ = 0;
    std::mutex feeding_;  // the front end must not be reset while it is fed
    TaskHandle_t reader_ = nullptr, fetcher_ = nullptr;

    // Mode in the lower two bits, above them a number that rises with every change. So a mode that was left and entered
    // again counts as new, and nothing recorded before gets through.
    std::atomic<uint32_t> wanted_{0}, applied_{0};
    static MicMode modeOf(uint32_t state) { return static_cast<MicMode>(state & 3); }
    static uint32_t following(uint32_t state, MicMode mode) { return ((state >> 2) + 1) << 2 | static_cast<uint32_t>(mode); }
    bool analyses(uint32_t state) const;

    bool createFrontEnd(srmodel_list_t* models);
    void apply(uint32_t state);
    [[noreturn]] void readLoop();
    [[noreturn]] void fetchLoop();
};
