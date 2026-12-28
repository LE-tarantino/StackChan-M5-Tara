// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// The AI assistant: brings conversation, connection, sound and display together.
#pragma once
#include "device/sounds.h"
#include <string_view>

namespace assistant {

[[noreturn]] void run();  // in the main task, only once the settings are readable

// From any task
bool running();  // run() was called
void tap(bool start);  // starts or ends the conversation, no effect if that has already happened
bool resting();  // started and nobody is talking
bool talking();  // during a conversation
void play(std::string_view sound, Sound kind, int volume = -1);  // see AssistantAudio::play

}  // namespace assistant
