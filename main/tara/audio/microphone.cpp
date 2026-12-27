// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#include "microphone.h"
#include "core/config.h"
#include "level.h"
#include "resampler.h"
#include <esp_heap_caps.h>
#include <esp_log.h>
#include <esp_vadn_models.h>
#include <esp_wn_models.h>

static const char* TAG = "Microphone";

// What was heard while waiting for the wake word. Without it nobody can tell whether the word was too quiet, too noisy or
// just not recognized.
static constexpr int REPORT_FROM_MS = 300, REPORT_AFTER_MS = 600, REPORT_LATEST_MS = 10000;

static constexpr int LINGER_MS = 15000;  // switching on again takes more than a second

bool Microphone::analyses(uint32_t state) const
{
    const MicMode mode = modeOf(state);
    return mode == MicMode::Record || (mode == MicMode::WakeWord && hasWakeWord_);
}

bool Microphone::createFrontEnd(srmodel_list_t* models)
{
    const Config settings = configGet();
    // The assets partition holds one model per wake word, the settings decide which one listens
    char* wakeNet = nullptr;
    if (models && settings.wakeWord != WAKE_OFF) wakeNet = esp_srmodel_filter(models, ESP_WN_PREFIX, WAKE_MODELS[settings.wakeWord]);
    // The conversation still works by touch
    if (!wakeNet && settings.wakeWord != WAKE_OFF) ESP_LOGE(TAG, "No model for the wake word, was the assets partition written?");

    afe_config_t* config = afe_config_init("MR", models, AFE_TYPE_FD, AFE_MODE_LOW_COST);
    if (!config) return false;
    config->aec_init         = true;
    config->aec_mode         = AEC_MODE_FD_LOW_COST;
    config->aec_nlp_level    = AEC_NLP_LEVEL_VERYAGGR;
    config->ns_init          = false;
    config->agc_init         = false;
    config->vad_init         = true;
    config->vad_mode         = VAD_MODE_0;
    config->vad_min_noise_ms = 100;
    if (char* vad = models ? esp_srmodel_filter(models, ESP_VADN_PREFIX, nullptr) : nullptr) config->vad_model_name = vad;
    config->wakenet_init         = wakeNet != nullptr;
    config->wakenet_model_name   = wakeNet;
    config->wakenet_model_name_2 = nullptr;
    config->memory_alloc_mode    = AFE_MEMORY_ALLOC_MORE_PSRAM;

    afe_  = esp_afe_handle_from_config(config);
    data_ = afe_ ? afe_->create_from_config(config) : nullptr;
    afe_config_free(config);
    if (!data_) return false;

    if (wakeNet) {
        if (const float threshold = WAKE_THRESHOLDS[settings.wakeLevel]; threshold > 0) afe_->set_wakenet_threshold(data_, 1, threshold);
        afe_->disable_wakenet(data_);
        hasWakeWord_ = true;
    }
    // Never needed so far: while something is played, the microphone rests. Together with Wi-Fi the cancellation takes
    // all of core 0.
    afe_->disable_aec(data_);
    return true;
}

bool Microphone::begin(SoundCard& card, srmodel_list_t* models)
{
    if (reader_) return true;
    card_ = &card;
    gain_ = MIC_GAINS[configGet().micLevel];
    if (!createFrontEnd(models)) {
        ESP_LOGE(TAG, "The audio front end did not start");
        return false;
    }

    // Reading feeds the front end, which calculates in that call. It has core 0, together with Wi-Fi. The recognition of
    // the wake word runs on core 1. Its stack is in the PSRAM, the internal memory is short.
    static StaticTask_t fetcherTask;
    constexpr size_t STACK = 4096;
    auto* stack            = static_cast<StackType_t*>(heap_caps_malloc(STACK, MALLOC_CAP_SPIRAM));
    if (!stack) return false;
    fetcher_ = xTaskCreateStaticPinnedToCore([](void* self) { static_cast<Microphone*>(self)->fetchLoop(); }, "mic_fetch", STACK,
                                             this, 3, stack, &fetcherTask, 1);
    return xTaskCreatePinnedToCore([](void* self) { static_cast<Microphone*>(self)->readLoop(); }, "mic_read", 6144, this, 8,
                                   &reader_, 0) == pdPASS;
}

void Microphone::set(MicMode mode)
{
    uint32_t old = wanted_;
    do {
        if (modeOf(old) == mode) return;
    } while (!wanted_.compare_exchange_weak(old, following(old, mode)));
    if (fetcher_) xTaskNotifyGive(fetcher_);
    if (reader_) xTaskNotifyGive(reader_);
}

void Microphone::readLoop()
{
    constexpr int FRAMES = SoundCard::RATE / 100;  // 10 ms
    std::vector<int16_t> raw(FRAMES * SoundCard::INPUTS), feed;
    Resampler resampler(SoundCard::RATE, RATE, SoundCard::INPUTS);
    const size_t portion = afe_->get_feed_chunksize(data_) * SoundCard::INPUTS;
    uint32_t seen        = 0;

    while (true) {
        const uint32_t wanted = wanted_;
        if (!analyses(wanted) && !analyses(applied_)) {
            if (modeOf(wanted) == MicMode::Ready) {
                card_->openInput(gain_);
                ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
            } else if (!card_->inputOpen()) {
                ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
            } else if (!ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(LINGER_MS)) && wanted_ == wanted) {
                card_->closeInput();
            }
            continue;
        }

        card_->openInput(gain_);
        if (wanted != seen) {
            seen = wanted;
            // What the microphone still heard of the sound before is overwritten in the meantime
            if (modeOf(wanted) == MicMode::Record) vTaskDelay(pdMS_TO_TICKS(2 * SoundCard::DELAY_MS));
            resampler.reset();
            feed.clear();
        }
        if (!card_->read(raw.data(), FRAMES)) {
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }
        resampler.run(raw.data(), FRAMES, feed);
        size_t at = 0;
        for (; feed.size() - at >= portion; at += portion) {
            std::lock_guard lock(feeding_);
            if (analyses(applied_)) afe_->feed(data_, feed.data() + at);
        }
        feed.erase(feed.begin(), feed.begin() + at);
    }
}

void Microphone::apply(uint32_t state)
{
    std::lock_guard lock(feeding_);
    afe_->reset_buffer(data_);
    if (hasWakeWord_) {
        if (modeOf(state) == MicMode::WakeWord) {
            afe_->enable_wakenet(data_);
        } else {
            afe_->disable_wakenet(data_);
        }
    }
    applied_ = state;
}

void Microphone::fetchLoop()
{
    constexpr size_t BLOCK = RATE / 1000 * BLOCK_MS;
    std::vector<int16_t> block;
    int heardMs = 0, quietMs = 0;
    float free = 1;
    Level level;  // of what was heard, without the pauses

    while (true) {
        const uint32_t state = wanted_;
        if (state != applied_) {
            block.clear();
            heardMs = 0;
            apply(state);
        }
        if (!analyses(state)) {
            ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
            continue;
        }
        const afe_fetch_result_t* result = afe_->fetch_with_delay(data_, portMAX_DELAY);
        if (state != wanted_) continue;  // belongs to the time before
        if (!result || result->ret_value == ESP_FAIL) {
            vTaskDelay(1);
            continue;
        }

        if (modeOf(state) == MicMode::WakeWord) {
            uint32_t expected   = state;
            const size_t samples = result->data_size / sizeof(int16_t);
            if (result->wakeup_state == WAKENET_DETECTED && wanted_.compare_exchange_strong(expected, following(state, MicMode::Ready))) {
                ESP_LOGI(TAG, "Wake word, %.0f dB, %.1f %% clipped", level.decibels(), level.clipped());
                heardMs = 0;
                if (onWakeWord) onWakeWord();
                continue;
            }
            const int ms = static_cast<int>(samples) * 1000 / RATE;
            if (result->vad_state == VAD_SPEECH) {
                if (!heardMs) level = {}, free = 1;
                if (result->data) level.add(result->data, samples);
                heardMs += ms;
                quietMs = 0;
            } else {
                quietMs += ms;
            }
            free = std::min(free, result->ringbuff_free_pct);
            if (heardMs && (quietMs >= REPORT_AFTER_MS || heardMs >= REPORT_LATEST_MS)) {
                if (heardMs >= REPORT_FROM_MS) {
                    ESP_LOGI(TAG, "Heard %d ms, %.0f dB, %.1f %% clipped, no wake word (buffer %.0f %% free)", heardMs, level.decibels(),
                             level.clipped(), free * 100);
                }
                heardMs = 0;
            }
            continue;
        }
        const int16_t* pcm = result->data;
        for (size_t left = result->data_size / sizeof(int16_t); left;) {
            if (block.capacity() < BLOCK) block.reserve(BLOCK);
            const size_t part = std::min(left, BLOCK - block.size());
            block.insert(block.end(), pcm, pcm + part);
            pcm += part;
            left -= part;
            if (block.size() == BLOCK) {
                if (onRecorded) onRecorded(std::move(block));
                block = {};
            }
        }
    }
}
