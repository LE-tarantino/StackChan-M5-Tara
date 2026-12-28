// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// The microSD card. Every app has a folder of its own on it. All access happens in one task, which also stores the
// messages. The card may be taken out at any time.
#pragma once
#include "core/config.h"
#include <cstdint>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

namespace card {

// Unknown = not looked yet, Unreadable = no FAT file system on it
enum class State { Unknown, None, Unreadable, Ready, Formatting };

struct Info {
    State state       = State::Unknown;
    bool formatFailed = false;        // the last try, until the next one
    uint64_t total = 0, used = 0;     // bytes, only in Ready
};

void begin();  // starts the task. Not in the AI assistant, which needs the memory.
void end();    // stores what is waiting and closes the card, before restarting and switching off

Info info();  // returns immediately. Whoever asks is interested, so a new card is found within a few seconds.
void format();  // erases everything on the card and creates the folders of the apps, runs in the background

struct Folder {
    std::string name;
    int depth = 0;      // 0 = in the root directory
    int app   = -1;     // the folder of this app
    uint32_t files = 0, photos = 0;  // with those in the folders below it
    uint64_t bytes = 0;
    bool partial   = false;  // there was too much to count everything
};
// Every folder is followed by those in it. false = no card. more = there are further ones that are not listed.
bool folders(std::vector<Folder>& out, bool& more);

// Runs work in the task of the card and waits for it. ready = there is a card that can be used. false = work failed, or
// the task does not run or is busy for too long.
bool run(const std::function<bool(bool ready)>& work);

// Files in the folder of an app, only from the task of the card, see run()
enum class Result { Ok, Missing, Failed };
Result read(App app, const std::string& name, std::string& data, size_t limit = SIZE_MAX);  // larger ones fail
// The old content stays until the new one is complete, also when the power fails in between
bool write(App app, const std::string& name, const std::string& data);
bool remove(App app, const std::string& name);
bool exists(App app, const std::string& name);
// All in one block of memory, because many short texts would take up the scarce internal memory
struct FileName {
    char text[40];
    bool operator<(const FileName& other) const { return strcmp(text, other.text) < 0; }
};
std::vector<FileName> files(App app, const char* ending);  // at most MAX_FILES, in no particular order, no longer names
constexpr size_t MAX_FILES = 2000;
bool setAside(App app, const std::string& name);  // renames a damaged file, so that it is not overwritten

}  // namespace card
