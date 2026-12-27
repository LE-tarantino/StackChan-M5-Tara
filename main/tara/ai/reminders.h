// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// Reminders created by the AI assistant. They are valid as long as it runs and appear as a message.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

struct Reminder {
    int id           = 0;
    uint32_t seconds = 0;
    std::string text;
    bool repeat    = false;
    uint32_t setAt = 0;  // milliseconds
};

int reminderCreate(uint32_t seconds, const std::string& text, bool repeat);
void reminderStop(int id);
std::vector<Reminder> remindersGet();
void remindersUpdate();  // call regularly, without the LVGL lock
