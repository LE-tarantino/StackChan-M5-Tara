// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// The sounds from assets/sfx, Ogg Opus. They are in the firmware itself, see EMBED_FILES in main/CMakeLists.txt.
#pragma once
#include <string_view>

#define EMBEDDED_SOUND(NAME, FILE)                                \
    extern const char FILE##_start[] asm("_binary_" #FILE "_start"); \
    extern const char FILE##_end[] asm("_binary_" #FILE "_end");     \
    inline const std::string_view NAME{FILE##_start, static_cast<size_t>(FILE##_end - FILE##_start)};

EMBEDDED_SOUND(OGG_LISTENING, listening_ogg)          // the microphone opens
EMBEDDED_SOUND(OGG_RESTING, resting_ogg)              // the conversation is over
EMBEDDED_SOUND(OGG_READY, ready_ogg)                  // the assistant has started
EMBEDDED_SOUND(OGG_ERROR, error_ogg)
EMBEDDED_SOUND(OGG_MESSAGE, message_ogg)
EMBEDDED_SOUND(OGG_REMINDER, reminder_ogg)
EMBEDDED_SOUND(OGG_PLING, pling_ogg)                  // the battery is low

#undef EMBEDDED_SOUND
