// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#include "ai/assistant.h"
#include "note_effects.h"
#include "core/config.h"
#include "device.h"
#include "head.h"
#include "leds.h"
#include "sounds.h"
#include "tone.h"
#include <assets/assets.h>
#include <stackchan/stackchan.h>

void noteEffects(const Note* note)
{
    static bool holding = false;  // keep the head still in the AI assistant while the message is visible
    if (!note) {
        if (notesUnread(NoteKind::Message) == 0) leds::message(false);
        if (holding) GetStackChan().motion().setModifyLock(false);
        holding = false;
        return;
    }
    const Config c = configGet();
    if (c.noteLeds && note->kind == NoteKind::Message) leds::message(true);  // a finished print is lit in green
    standbyWake();
    if (c.noteMove) {
        headToBase();
        GetStackChan().motion().setModifyLock(true);
        holding = true;
    }
}

static const std::vector<Tone> MESSAGE_TONE = {{1319, 500, 2500, true}};

void noteToneUpdate(bool inAi)
{
    if (!notesToneDue()) return;
    if (const int volume = soundVolume(Sound::Message)) {
        if (inAi) {
            // Not into a conversation, but right after it
            if (!assistant::resting()) return;
            assistant::play(OGG_MESSAGE, Sound::Message);
        } else if (!tonePlay(MESSAGE_TONE, volume)) {
            return;
        }
    }
    notesToneDone();
}
