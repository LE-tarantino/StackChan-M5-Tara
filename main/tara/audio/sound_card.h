// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// Loudspeaker (amplifier AW88298) and microphones (converter ES7210) of the CoreS3 on one I2S bus.
#pragma once
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <driver/i2c_master.h>
#include <esp_codec_dev.h>
#include <mutex>

class SoundCard {
public:
    static constexpr int RATE     = 24000;
    static constexpr int INPUTS   = 2;  // microphone and what the loudspeaker plays, alternating
    static constexpr int DELAY_MS = 60;  // what the DMA buffers hold in each direction

    explicit SoundCard(i2c_master_bus_handle_t i2c);

    void openOutput();
    void closeOutput();
    void write(const int16_t* pcm, size_t count);  // mono, blocks at the speed of the playback

    // Volume of the voice in percent. It is stored if permanent.
    void setVoiceVolume(int percent, bool permanent);
    int voiceVolume() const { return voiceVolume_; }
    // Only for what is played now, -1 = the volume of the voice
    void useVolume(int percent);

    // Opening takes more than a second. Only the task that reads may open and close.
    void openInput(float gainDb);
    void closeInput();
    bool inputOpen() const { return inputOpen_; }
    bool read(int16_t* frames, size_t count);  // count frames with INPUTS values each

private:
    esp_codec_dev_handle_t output_ = nullptr, input_ = nullptr;
    std::mutex opening_;  // both directions share the clock, so never open them at the same time
    std::atomic<bool> outputOpen_{false}, inputOpen_{false};
    std::atomic<int> voiceVolume_{70};
    int usedVolume_ = -1;  // what the amplifier is set to, only for the task that plays
};
