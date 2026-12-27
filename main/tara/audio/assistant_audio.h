// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// Everything the AI assistant hears and says.
#pragma once
#include "device/sounds.h"
#include "microphone.h"
#include "playback.h"
#include <deque>
#include <functional>
#include <mutex>
#include <string_view>
#include <vector>

class AssistantAudio {
public:
    // Set these before begin(). They are called in other tasks and must return quickly.
    std::function<void()> onSilent;      // everything has been played
    std::function<void()> onRecorded;    // takeRecording() has something
    std::function<void()> onWakeWord;

    void begin(SoundCard& card);                 // the output, for sounds and the voice
    void beginMicrophone(srmodel_list_t* models);  // later, when the models are loaded

    void listen(MicMode mode) { microphone_.set(mode); }
    // The oldest block that has not been sent yet, 16 kHz. false = nothing there
    bool takeRecording(std::vector<int16_t>& pcm);
    void dropRecording();

    // 24 kHz. Waits while there is enough in stock
    void say(std::vector<int16_t> pcm) { playback_.add({std::move(pcm)}); }
    // A sound from assets/assets.h. false = this kind of sound is switched off. volume in percent, -1 = as configured
    bool play(std::string_view file, Sound kind = Sound::System, int volume = -1);
    void hush() { playback_.clear(); }
    bool silent() const { return playback_.silent(); }

private:
    SoundCard* card_ = nullptr;
    // 1.3 seconds in blocks of 60 ms
    Playback playback_{22, [this] { if (onSilent) onSilent(); }};
    Microphone microphone_;
    std::mutex mutex_;
    std::deque<std::vector<int16_t>> recorded_;
    unsigned dropped_ = 0;

    void keep(std::vector<int16_t> pcm);
    void playFile(std::string_view file);
    [[noreturn]] void playLoop();
};
