// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#include "assistant.h"
#include "reminders.h"
#include "core/texts.h"
#include "device/device.h"
#include "notes/notes.h"
#include <assets/assets.h>
#include <hal/hal.h>
#include <mutex>

static std::mutex mutex;  // protects list and nextId
static std::vector<Reminder> list;
static int nextId = 1;

int reminderCreate(uint32_t seconds, const std::string& text, bool repeat)
{
    std::lock_guard<std::mutex> lock(mutex);
    list.push_back({nextId, seconds, text, repeat, GetHAL().millis()});
    return nextId++;
}

void reminderStop(int id)
{
    std::lock_guard<std::mutex> lock(mutex);
    std::erase_if(list, [id](const Reminder& r) { return r.id == id; });
}

std::vector<Reminder> remindersGet()
{
    std::lock_guard<std::mutex> lock(mutex);
    return list;
}

void remindersUpdate()
{
    std::vector<std::string> due;
    {
        std::lock_guard<std::mutex> lock(mutex);
        const uint32_t now = GetHAL().millis();
        std::erase_if(list, [&](Reminder& r) {
            if (now - r.setAt < r.seconds * 1000) return false;
            due.push_back(r.text);
            r.setAt = now;
            return !r.repeat;
        });
    }
    if (due.empty()) return;
    for (const std::string& text : due) notesAdd({.title = tr(T::reminder), .text = text, .tone = false});
    {
        LvglLockGuard lock;
        standbyWake();
    }
    assistant::play(OGG_REMINDER, Sound::System);
}
