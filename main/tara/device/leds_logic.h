// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// Which color the LEDs show. Without access to the device, so that it can be tested on a PC.
#pragma once
#include "battery_logic.h"
#include <cstdint>

struct LedState {
    // Times in milliseconds, 0 = never
    uint32_t errorAt = 0, errorMs = 0, playedAt = 0, recordedAt = 0, messageAt = 0;
    bool wake    = false;
    bool printDone = false, printPaused = false;
    bool unread    = false;  // unread messages are waiting in the main menu
    int progress = 0;
    BatteryAlert battery = BatteryAlert::None;
};

struct LedPicture {
    uint32_t color = 0;
    int count      = 0;  // this many LEDs are lit, the rest is off
    bool operator==(const LedPicture&) const = default;
};

constexpr uint32_t LED_RED = 0x3C0000, LED_GREEN = 0x003200, LED_BLUE = 0x00003C, LED_YELLOW = 0x321C00, LED_VIOLET = 0x200038,
                   LED_WHITE = 0x0C0C0C;

// Pulsating: slowly brighter and darker again, never completely off. The LEDs only know 32 levels per color, hence so
// few steps.
constexpr uint32_t LED_PULSE_MS = 2400, PULSE_VIOLET = 0x380060, PULSE_ORANGE = 0x702000, PULSE_RED = 0x700000;
constexpr int LED_PULSE_MIN = 2, LED_PULSE_MAX = 12;

inline uint32_t ledPulse(uint32_t peak, uint32_t now)
{
    constexpr int WAY  = LED_PULSE_MAX - LED_PULSE_MIN;
    const int step     = now % LED_PULSE_MS * 2 * WAY / LED_PULSE_MS;
    const uint32_t lit = LED_PULSE_MIN + (step <= WAY ? step : 2 * WAY - step);
    auto part          = [&](int shift) { return ((peak >> shift & 0xFF) * lit / LED_PULSE_MAX) << shift; };
    return part(16) | part(8) | part(0);
}

// How long playing and recording still count as on after the last piece
constexpr uint32_t LED_AUDIO_MS = 300;
// A touch shortly after the message was usually meant for something else
constexpr uint32_t LED_TOUCH_MS = 1000;

inline bool ledTouched(uint32_t since, uint32_t touchedAt)
{
    return static_cast<int32_t>(touchedAt - since) > static_cast<int32_t>(LED_TOUCH_MS);
}

// touchedAt: last touch of the display
inline LedPicture ledPicture(const LedState& s, uint32_t now, uint32_t touchedAt, int all)
{
    if (s.errorAt && !ledTouched(s.errorAt, touchedAt) && (s.errorMs == 0 || now - s.errorAt < s.errorMs)) return {LED_RED, all};
    if (s.playedAt && now - s.playedAt < LED_AUDIO_MS) return {LED_BLUE, all};
    if (s.recordedAt && now - s.recordedAt < LED_AUDIO_MS) return {LED_GREEN, all};
    if (s.battery != BatteryAlert::None) return {ledPulse(s.battery == BatteryAlert::Critical ? PULSE_RED : PULSE_ORANGE, now), all};
    // While it waits for the wake word or the phrase, green could be confused with the microphone
    if (s.printDone && !s.wake) return {LED_GREEN, all};
    if (s.messageAt && !s.unread && !ledTouched(s.messageAt, touchedAt)) return {LED_VIOLET, all};
    if (s.wake || s.printPaused) return {LED_YELLOW, all};
    if (s.unread) return {ledPulse(PULSE_VIOLET, now), all};
    if (s.progress > 0) return {LED_WHITE, s.progress};
    return {};
}
