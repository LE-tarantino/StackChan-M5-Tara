// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#include "notes.h"
#include "core/big_json.h"
#include <ArduinoJson.h>
#include <algorithm>
#include <cctype>
#include <cstring>
#include <ctime>
#include <mutex>
#ifdef ESP_PLATFORM
#include <esp_attr.h>
#else
#define RTC_NOINIT_ATTR
#endif

static std::mutex mutex;  // protects everything below
static std::vector<Note> notes;  // oldest first
// Messages from an earlier run get smaller numbers than those that arrive now, only the latter pop up
static unsigned oldId = 1, nextId = 1000000, generation = 1;
static bool restored = false;
static bool toneDue  = false;

static bool onCard = false;
struct Place {
    bool known       = false;  // read
    unsigned version = 0;      // generation that is stored there, 0 = none
};
static Place places[2];
// Hashes of what was deleted and may still be stored somewhere
static std::vector<uint32_t> gone;

// Copy of the newest ones in RTC memory. It survives a reboot and disappears when the power is off.
struct Kept {
    uint32_t magic, size, sum;
    char data[4096];
};
static RTC_NOINIT_ATTR Kept kept;
static constexpr uint32_t MAGIC = 0x4E4F5445;

static uint32_t hash(const char* data, size_t size)
{
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < size; i++) h = (h ^ static_cast<uint8_t>(data[i])) * 16777619u;
    return h;
}

/* --------------------------------- Reading ---------------------------------- */

// Shortens at a character boundary, merges white space and drops control characters
static std::string clean(const std::string& text, size_t max)
{
    std::string out;
    for (unsigned char c : text) {
        if (c <= ' ' || c == 0x7F) {
            if (!out.empty() && out.back() != ' ') out += ' ';
        } else {
            out += static_cast<char>(c);
        }
        if (out.size() > max + 4) break;
    }
    if (out.size() > max) {
        size_t cut = max - 3;
        while (cut > 0 && (static_cast<unsigned char>(out[cut]) & 0xC0) == 0x80) cut--;
        out.resize(cut);
        out += "...";
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}

static std::string asText(JsonVariantConst value)
{
    if (value.is<const char*>()) return value.as<const char*>();
    if (value.is<double>() || value.is<bool>()) return value.as<std::string>();
    return "";
}

static bool fromJson(JsonObjectConst o, std::vector<Note>& out)
{
    Note n;
    n.title  = asText(o["title"]);
    n.sender = asText(o["sender"]);
    for (const char* name : {"message", "text", "body"}) {
        if (n.text.empty()) n.text = asText(o[name]);
    }
    if (o["time"].is<int64_t>()) n.time = o["time"];
    if (n.title.empty() && n.text.empty()) return false;
    out.push_back(std::move(n));
    return true;
}

bool parseNotes(const std::string& body, std::vector<Note>& out)
{
    const size_t start = body.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) return false;
    if (body[start] != '{' && body[start] != '[') {
        if (body[start] == '<') return false;  // a website or XML
        out.push_back({.text = body});
        return true;
    }
    JsonDocument doc;
    if (deserializeJson(doc, body)) return false;
    if (doc.is<JsonObjectConst>()) return fromJson(doc.as<JsonObjectConst>(), out);
    bool ok = false;
    for (JsonVariantConst item : doc.as<JsonArrayConst>()) {
        if (item.is<const char*>()) {
            out.push_back({.text = item.as<const char*>()});
            ok = true;
        } else if (item.is<JsonObjectConst>()) {
            ok |= fromJson(item, out);
        }
    }
    return ok;
}

/* ----------------------------------- List ----------------------------------- */

static uint32_t identity(const Note& n)
{
    std::string all = std::to_string(n.time);
    for (const BigText* part : {&n.title, &n.text, &n.sender}) all.append(1, '\0').append(*part);
    return hash(all.data(), all.size());
}

static std::string toJson(const Note& note)
{
    JsonDocument doc(bigJson());
    JsonArray n = doc.to<JsonArray>();
    n.add(note.time);
    n.add(note.title.c_str());
    n.add(note.text.c_str());
    n.add(note.unread);
    n.add(static_cast<int>(note.kind));
    n.add(note.sender.c_str());
    std::string text;
    serializeJson(doc, text);
    return text;
}

static std::vector<Note> fromList(JsonArrayConst list)
{
    std::vector<Note> found;
    for (JsonArrayConst n : list) {
        found.push_back({.id = oldId++, .time = n[0], .title = n[1] | "", .text = n[2] | "", .sender = n[5] | "", .unread = n[3],
                         .kind = static_cast<NoteKind>(n[4] | 0)});
    }
    return found;
}

// All with mutex

// The newest messages that fit into max bytes, and what was deleted
static std::string listJson(size_t max, bool withGone)
{
    std::string end = "]";
    if (withGone && !gone.empty()) {
        end += ",\"d\":[";
        for (uint32_t h : gone) end += std::to_string(h) + ",";
        end.back() = ']';
    }
    end += "}";
    std::string list;
    for (auto n = notes.rbegin(); n != notes.rend(); ++n) {
        const std::string one = toJson(*n);
        if (6 + list.size() + one.size() + 1 + end.size() > max) break;
        list = list.empty() ? one : one + "," + list;
    }
    return "{\"n\":[" + list + end;
}

static void addGone(uint32_t h)
{
    if (std::find(gone.begin(), gone.end(), h) != gone.end()) return;
    gone.push_back(h);
    if (gone.size() > NOTES_MAX) gone.erase(gone.begin());
}

static void keepForRestart()
{
    const std::string text = listJson(sizeof(kept.data), true);
    memcpy(kept.data, text.data(), text.size());
    kept.size  = text.size();
    kept.sum   = hash(kept.data, kept.size);
    kept.magic = MAGIC;
}

static void keep()
{
    generation++;
    keepForRestart();
}

static void restore()
{
    if (restored) return;
    restored = true;
    if (kept.magic != MAGIC || kept.size > sizeof(kept.data) || kept.sum != hash(kept.data, kept.size)) return;
    JsonDocument doc(bigJson());
    if (deserializeJson(doc, static_cast<const char*>(kept.data), kept.size)) return;
    notes = fromList(doc["n"]);
    for (JsonVariantConst h : doc["d"].as<JsonArrayConst>()) addGone(h);
}

// Before a message is removed on purpose
static void forget(const Note& n)
{
    addGone(identity(n));
}

// The oldest ones give way, an unconfirmed finished print stays if possible
static void limit()
{
    while (notes.size() > NOTES_MAX) {
        auto old = std::find_if(notes.begin(), notes.end() - 1, [](const Note& n) { return !n.unread || n.kind != NoteKind::PrintDone; });
        notes.erase(old == notes.end() - 1 ? notes.begin() : old);
    }
}

bool notesAdd(Note note)
{
    note.title = clean(note.title, NOTE_TITLE_MAX);
    note.text  = clean(note.text, NOTE_TEXT_MAX);
    note.sender = clean(note.sender, NOTE_SENDER_MAX);
    if (note.title.empty() && note.text.empty()) return false;
    std::lock_guard<std::mutex> lock(mutex);
    restore();
    if (!note.time) note.time = ::time(nullptr);
    note.id = nextId++;
    if (note.tone && note.unread && note.kind == NoteKind::Message) toneDue = true;
    notes.push_back(std::move(note));
    limit();
    keep();
    return true;
}

std::vector<Note> notesGet()
{
    std::lock_guard<std::mutex> lock(mutex);
    restore();
    return {notes.rbegin(), notes.rend()};
}

// Large and small letters are the same, also for umlauts and accents (two bytes that begin with 0xC3)
static std::string folded(const std::string& name)
{
    std::string out;
    bool accent = false;
    for (unsigned char c : name) {
        if (accent && c >= 0x80 && c < 0x9F) c += 0x20;
        accent = c == 0xC3;
        out += static_cast<char>(c < 0x80 ? std::tolower(c) : c);
    }
    return out;
}

bool sameSender(const Note& a, const Note& b)
{
    return folded(a.sender) == folded(b.sender);
}

void notesSortBySender(std::vector<Note>& notes)
{
    std::stable_sort(notes.begin(), notes.end(), [](const Note& a, const Note& b) {
        if (a.sender.empty() || b.sender.empty()) return !a.sender.empty();
        return folded(a.sender) < folded(b.sender);
    });
}

int notesUnread()
{
    std::lock_guard<std::mutex> lock(mutex);
    restore();
    return std::count_if(notes.begin(), notes.end(), [](const Note& n) { return n.unread; });
}

int notesUnread(NoteKind kind)
{
    std::lock_guard<std::mutex> lock(mutex);
    restore();
    return std::count_if(notes.begin(), notes.end(), [kind](const Note& n) { return n.unread && n.kind == kind; });
}

bool notesToneDue()
{
    std::lock_guard<std::mutex> lock(mutex);
    toneDue = toneDue && std::any_of(notes.begin(), notes.end(), [](const Note& n) { return n.unread && n.kind == NoteKind::Message; });
    return toneDue;
}

void notesToneDone()
{
    std::lock_guard<std::mutex> lock(mutex);
    toneDue = false;
}

unsigned notesGeneration()
{
    std::lock_guard<std::mutex> lock(mutex);
    return generation;
}

void notesMarkRead(unsigned id)
{
    std::lock_guard<std::mutex> lock(mutex);
    for (Note& n : notes) {
        if (n.id != id || !n.unread) continue;
        n.unread = false;
        keep();
    }
}

void notesMarkAllRead()
{
    std::lock_guard<std::mutex> lock(mutex);
    restore();
    if (std::none_of(notes.begin(), notes.end(), [](const Note& n) { return n.unread; })) return;
    for (Note& n : notes) n.unread = false;
    keep();
}

void notesPrintSeen()
{
    std::lock_guard<std::mutex> lock(mutex);
    restore();
    bool found = false;
    for (Note& n : notes) {
        found |= n.kind == NoteKind::PrintDone;
        n.kind = NoteKind::Message;
    }
    if (found) keep();
}

void notesDelete(unsigned id)
{
    std::lock_guard<std::mutex> lock(mutex);
    const auto found = std::find_if(notes.begin(), notes.end(), [id](const Note& n) { return n.id == id; });
    if (found == notes.end()) return;
    forget(*found);
    notes.erase(found);
    keep();
}

void notesClear()
{
    std::lock_guard<std::mutex> lock(mutex);
    restore();
    if (notes.empty()) return;
    for (const Note& n : notes) forget(n);
    notes.clear();
    keep();
}

/* ---------------------------------- Storage ---------------------------------- */

static Place& at(NotesPlace place)
{
    return places[static_cast<int>(place)];
}

// Only a place that may be the only one needs to know what is still to be deleted elsewhere
static std::string stored(NotesPlace place)
{
    return listJson(SIZE_MAX, place == NotesPlace::Device && onCard);
}

static void upToDate(NotesPlace place)
{
    at(place).version = generation;
    if (gone.empty() || (onCard && place == NotesPlace::Device)) return;  // the card still has them
    gone.clear();
    keepForRestart();
}

bool notesOnCard()
{
    std::lock_guard<std::mutex> lock(mutex);
    return onCard;
}

void notesUseCard(bool on)
{
    std::lock_guard<std::mutex> lock(mutex);
    if (on == onCard) return;
    restore();
    onCard               = on;
    at(NotesPlace::Card) = {};
    if (on) return;
    notes.clear();
    gone.clear();
    // Whatever is in the device is replaced without reading it
    at(NotesPlace::Device) = {.known = true};
    keep();
}

bool notesKnown(NotesPlace place)
{
    std::lock_guard<std::mutex> lock(mutex);
    return at(place).known;
}

void notesCardGone()
{
    std::lock_guard<std::mutex> lock(mutex);
    at(NotesPlace::Card) = {};
}

void notesRead(NotesPlace place, const std::string& text)
{
    std::lock_guard<std::mutex> lock(mutex);
    if (at(place).known || (place == NotesPlace::Card && !onCard)) return;
    restore();
    JsonDocument doc(bigJson());
    std::vector<Note> added;
    if (!text.empty() && !deserializeJson(doc, text)) {
        added = fromList(doc["n"]);
        for (JsonVariantConst h : doc["d"].as<JsonArrayConst>()) addGone(h);
    }
    // What is in memory is newer: read, deleted, no longer a finished print
    std::vector<uint32_t> known = gone;
    for (const Note& n : notes) known.push_back(identity(n));
    std::erase_if(added, [&known](const Note& n) { return std::find(known.begin(), known.end(), identity(n)) != known.end(); });
    if (!added.empty()) {
        // Of the same second, the stored ones are older
        notes.insert(notes.begin(), std::make_move_iterator(added.begin()), std::make_move_iterator(added.end()));
        std::stable_sort(notes.begin(), notes.end(), [](const Note& a, const Note& b) { return a.time < b.time; });
        limit();
        keep();
    }
    at(place).known = true;
    if (stored(place) == text) upToDate(place);
}

bool notesPending(NotesPlace place, std::string& text, unsigned& version)
{
    std::lock_guard<std::mutex> lock(mutex);
    if (!at(place).known || at(place).version == generation || (place == NotesPlace::Card && !onCard)) return false;
    text    = stored(place);
    version = generation;
    return true;
}

void notesSaved(NotesPlace place, unsigned version)
{
    std::lock_guard<std::mutex> lock(mutex);
    if (!at(place).known) return;
    at(place).version = version;
    if (version == generation) upToDate(place);  // otherwise there is more to come
}

void notesRemoved(NotesPlace place)
{
    std::lock_guard<std::mutex> lock(mutex);
    at(place) = {.known = true};
}
