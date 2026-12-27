// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#include "notes.h"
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
static unsigned nextId = 1, generation = 1;
static bool restored = false;
static bool toneDue  = false;

// Copy in RTC memory. It survives a reboot and disappears when the power is off.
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

// All with mutex
static void keep()
{
    generation++;
    for (size_t skip = 0; skip <= notes.size(); skip++) {
        JsonDocument doc;
        JsonArray list = doc["n"].to<JsonArray>();
        for (size_t i = skip; i < notes.size(); i++) {
            JsonArray n = list.add<JsonArray>();
            n.add(notes[i].time);
            n.add(notes[i].title);
            n.add(notes[i].text);
            n.add(notes[i].unread);
            n.add(static_cast<int>(notes[i].kind));
            n.add(notes[i].sender);
        }
        if (measureJson(doc) >= sizeof(kept.data)) continue;  // then without the oldest one
        kept.size  = serializeJson(doc, kept.data, sizeof(kept.data));
        kept.sum   = hash(kept.data, kept.size);
        kept.magic = MAGIC;
        return;
    }
}

static void restore()
{
    if (restored) return;
    restored = true;
    if (kept.magic != MAGIC || kept.size > sizeof(kept.data) || kept.sum != hash(kept.data, kept.size)) return;
    JsonDocument doc;
    if (deserializeJson(doc, static_cast<const char*>(kept.data), kept.size)) return;
    for (JsonArrayConst n : doc["n"].as<JsonArrayConst>()) {
        notes.push_back({.id = nextId++, .time = n[0], .title = n[1] | "", .text = n[2] | "", .sender = n[5] | "", .unread = n[3],
                         .kind = static_cast<NoteKind>(n[4] | 0)});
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
    if (notes.size() > NOTES_MAX) {
        // The oldest one gives way, an unconfirmed finished print stays if possible
        auto old = std::find_if(notes.begin(), notes.end() - 1, [](const Note& n) { return !n.unread || n.kind != NoteKind::PrintDone; });
        notes.erase(old == notes.end() - 1 ? notes.begin() : old);
    }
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
    if (std::erase_if(notes, [id](const Note& n) { return n.id == id; })) keep();
}

void notesClear()
{
    std::lock_guard<std::mutex> lock(mutex);
    notes.clear();
    memset(&kept, 0, sizeof(kept));
    generation++;
}
