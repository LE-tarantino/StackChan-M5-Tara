// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// Distinguishes a busy printer and short dropouts from a real failure. Without dependencies on Arduino.
#pragma once
#include <stdint.h>

// What can still be heard of the printer after a failed query
enum class Contact : uint8_t {
  None,       // no connection
  Connected,  // there is a connection but no answer: very busy
  Answered,   // Moonraker answers, only Klipper takes longer
};

struct LinkMonitor {
  static const uint32_t OFFLINE_MS = 30000;   // without any connection
  static const uint32_t SILENT_MS = 120000;   // connection, but never an answer
  static const uint32_t BUSY_MS = 10000;      // from then on "busy" is shown
  static const uint32_t KLIPPER_MS = 10000;   // how long Klipper may be away
  static const int MIN_FAILURES = 3;
  uint32_t data = 0;      // last complete status answer
  uint32_t answer = 0;    // last answer of Moonraker
  uint32_t contact = 0;   // last successful connection
  int failures = 0;       // failed attempts without a connection in a row

  void alive(uint32_t now) { data = answer = contact = now; failures = 0; }
  // true = the printer counts as unreachable
  bool failed(uint32_t now, Contact c) {
    if (c == Contact::Answered) answer = now;
    if (c != Contact::None) { contact = now; failures = 0; }
    else failures++;
    return (failures >= MIN_FAILURES && now - contact >= OFFLINE_MS) || now - answer >= SILENT_MS;
  }
  bool busy(uint32_t now) const { return now - data >= BUSY_MS; }
  bool klipperGone(uint32_t now) const { return now - data >= KLIPPER_MS; }
};
