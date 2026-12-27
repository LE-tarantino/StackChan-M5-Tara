// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// How loud a sound plays. The voice of the AI assistant has a volume of its own in the audio output.
#pragma once
#include "core/config.h"

enum class Sound {
    System,   // all signal tones except the message tone
    Message,
};

// In percent, 0 = switched off
inline int soundVolume(Sound sound)
{
    const Config c = configGet();
    if (sound == Sound::Message) return c.noteTone ? c.noteVolume : 0;
    return c.systemSounds ? c.systemVolume : 0;
}
