// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// Short sounds in the menu. In the AI assistant the audio output belongs to the conversation.
#pragma once
#include <vector>

struct Tone {
    int hz, ms;
    int level = 9000;   // at most 32767
    bool bell = false;  // fades like a bell
};

// volume in percent, 0 = switched off, then nothing happens. false = something is still playing
bool tonePlay(std::vector<Tone> tones, int volume);
