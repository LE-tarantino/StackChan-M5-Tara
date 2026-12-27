// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#include "assistant_audio.h"
#include "net/stream.h"
#include "ogg.h"
#include <decoder/impl/esp_opus_dec.h>
#include <esp_log.h>
#include <esp_timer.h>

static const char* TAG = "Audio";

// Longer than a send may block before it is given up, so nothing said gets lost
static constexpr int STOCK_MS = 6000;
static_assert(STOCK_MS > Stream::WRITE_TIMEOUT_MS);
static constexpr size_t MAX_RECORDED = STOCK_MS / Microphone::BLOCK_MS;

void AssistantAudio::begin(SoundCard& card)
{
    card_ = &card;
    // The output stays open until the assistant ends. So the input, which opens later, never does so at the same moment.
    card_->openOutput();
    // Above the face and the servos, the playback cannot wait. Core 0 has Wi-Fi and the microphone. The Opus
    // decoder needs the large stack. It is in the PSRAM, because encryption and Wi-Fi depend on the internal memory.
    xTaskCreatePinnedToCoreWithCaps([](void* self) { static_cast<AssistantAudio*>(self)->playLoop(); }, "audio_play", 24576,
                                    this, 6, nullptr, 1, MALLOC_CAP_SPIRAM);
}

void AssistantAudio::beginMicrophone(srmodel_list_t* models)
{
    microphone_.onWakeWord = [this] { if (onWakeWord) onWakeWord(); };
    microphone_.onRecorded = [this](std::vector<int16_t> pcm) { keep(std::move(pcm)); };
    microphone_.begin(*card_, models);
}

void AssistantAudio::keep(std::vector<int16_t> pcm)
{
    unsigned dropped = 0;
    {
        std::lock_guard lock(mutex_);
        if (recorded_.size() >= MAX_RECORDED) {
            recorded_.pop_front();
            dropped = ++dropped_;
        }
        recorded_.push_back(std::move(pcm));
    }
    if (dropped % 16 == 1) ESP_LOGW(TAG, "The recording is not being sent, %u blocks dropped so far", dropped);
    if (onRecorded) onRecorded();
}

bool AssistantAudio::takeRecording(std::vector<int16_t>& pcm)
{
    std::lock_guard lock(mutex_);
    if (recorded_.empty()) return false;
    pcm = std::move(recorded_.front());
    recorded_.pop_front();
    return true;
}

void AssistantAudio::dropRecording()
{
    std::lock_guard lock(mutex_);
    recorded_.clear();
}

bool AssistantAudio::play(std::string_view file, Sound kind, int volume)
{
    if (volume < 0) volume = soundVolume(kind);
    if (volume == 0) return false;
    playback_.addNow({.volume = volume, .file = file});
    return true;
}

void AssistantAudio::playFile(std::string_view file)
{
    const std::vector<std::string> packets = oggPackets(file);
    if (packets.size() < 3) return;
    // Opus always works at 48 kHz inside and delivers the rate of the output directly
    esp_opus_dec_cfg_t config = {
        .sample_rate = SoundCard::RATE, .channel = 1, .frame_duration = ESP_OPUS_DEC_FRAME_DURATION_60_MS, .self_delimited = false};
    void* decoder = nullptr;
    if (esp_opus_dec_open(&config, sizeof(config), &decoder) != ESP_AUDIO_ERR_OK) {
        ESP_LOGE(TAG, "No memory for the sound");
        return;
    }
    std::vector<int16_t> pcm(SoundCard::RATE / 1000 * 60);
    size_t skip = opusPreSkip(packets[0]) / (48000 / SoundCard::RATE);
    for (size_t i = 2; i < packets.size() && !playback_.cancelled(); i++) {  // the first two are headers
        esp_audio_dec_in_raw_t in = {};
        in.buffer                 = reinterpret_cast<uint8_t*>(const_cast<char*>(packets[i].data()));
        in.len                    = packets[i].size();
        esp_audio_dec_out_frame_t out = {};
        out.buffer                    = reinterpret_cast<uint8_t*>(pcm.data());
        out.len                       = pcm.size() * sizeof(int16_t);
        esp_audio_dec_info_t info     = {};
        if (esp_opus_dec_decode(decoder, &in, &out, &info) != ESP_AUDIO_ERR_OK) break;
        const size_t count = out.decoded_size / sizeof(int16_t);
        const size_t from  = std::min(skip, count);
        card_->write(pcm.data() + from, count - from);
        skip -= from;
    }
    esp_opus_dec_close(decoder);
}

void AssistantAudio::playLoop()
{
    int volume       = -1;
    int64_t playedAt = 0;
    while (true) {
        const Playback::Block block = playback_.next();
        // Sounds have their own volume. What is still in the DMA buffer is played with the old one first.
        const int wanted = block.volume < 0 ? card_->voiceVolume() : block.volume;
        if (wanted != volume) {
            if (esp_timer_get_time() - playedAt < SoundCard::DELAY_MS * 1000) vTaskDelay(pdMS_TO_TICKS(SoundCard::DELAY_MS));
            card_->useVolume(wanted);
            volume = wanted;
        }
        if (block.file.empty()) {
            card_->write(block.pcm.data(), block.pcm.size());
        } else {
            playFile(block.file);
        }
        playedAt = esp_timer_get_time();
        playback_.played();
    }
}
