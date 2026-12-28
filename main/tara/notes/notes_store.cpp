// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#include "notes_store.h"
#include "core/secrets.h"
#include "device/card.h"
#include "notes.h"

using secrets::Area;

static constexpr const char* NAME = "messages";  // entry in the device, and part of the authenticated data on the card

static bool inDevice = true;  // there may be a copy, only in the task

static std::string fileName()
{
    return "messages-" + secrets::keyMark() + ".bin";
}

static bool syncDevice()
{
    if (!notesKnown(NotesPlace::Device)) {
        std::string text;
        secrets::load(NAME, text, Area::Apps);  // damaged = nothing
        notesRead(NotesPlace::Device, text);
    }
    std::string text;
    unsigned version;
    if (!notesPending(NotesPlace::Device, text, version)) return true;
    if (!secrets::save(NAME, text, Area::Apps)) return false;
    inDevice = true;
    notesSaved(NotesPlace::Device, version);
    return true;
}

static bool syncCard()
{
    const std::string file = fileName();
    if (!notesKnown(NotesPlace::Card)) {
        std::string sealed, text;
        const card::Result result = card::read(APP_NOTES, file, sealed);
        if (result == card::Result::Failed) return false;
        // The mark fits, so the file is damaged. It is not overwritten, somebody may still want to rescue it.
        if (result == card::Result::Ok && !secrets::unseal(NAME, sealed, text) && !card::setAside(APP_NOTES, file)) return false;
        notesRead(NotesPlace::Card, text);
    }
    std::string text;
    unsigned version;
    if (notesPending(NotesPlace::Card, text, version)) {
        const std::string sealed = secrets::seal(NAME, text);
        if (sealed.empty() || !card::write(APP_NOTES, file, sealed)) return false;
        notesSaved(NotesPlace::Card, version);
    }
    // Moved, not copied
    if (inDevice) {
        if (!secrets::erase(NAME, Area::Apps)) return false;
        inDevice = false;
        notesRemoved(NotesPlace::Device);
    }
    return true;
}

bool notesStoreSync(bool cardReady)
{
    if (secrets::state() != secrets::State::Open) return false;
    // What is in the device is read first in any case, it may come from a time without the card
    if (!notesOnCard() || !cardReady || !notesKnown(NotesPlace::Device)) {
        const bool ok = syncDevice();
        if (!notesOnCard() || !cardReady) return ok;
    }
    if (syncCard()) return true;
    syncDevice();  // the card is full or write-protected
    return false;
}

void notesStoreFlush()
{
    card::run(notesStoreSync);
}

void notesStoreErase()
{
    card::run([](bool ready) {
        notesStoreSync(ready);  // otherwise what is waiting would create the file again
        return !ready || card::remove(APP_NOTES, fileName());
    });
}
