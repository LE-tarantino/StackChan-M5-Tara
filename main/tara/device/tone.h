// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// Short sounds in the menu. In the AI assistant the audio output belongs to the conversation.
#pragma once
#include <vector>

struct Tone {
    int hz, ms;
    int level = 9000;   // at most 32767
    bool bell = false;  // fades like a bell
    bool noise = false;  // a rushing sound around this pitch instead of a clear one
};

std::vector<Tone> shutterSound();  // a mirror that folds up and down again

// volume in percent, 0 = switched off, then nothing happens. false = something is still playing
bool tonePlay(std::vector<Tone> tones, int volume);
