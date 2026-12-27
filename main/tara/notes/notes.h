// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// Messages to the StackChan: a small list in memory that survives the change between menu and AI assistant, but not
// switching off. They come through the own Wi-Fi (POST /notify, for example from Home Assistant) or as a reminder from
// the assistant.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

enum class NoteKind : uint8_t { Message, PrintDone };

struct Note {
    unsigned id = 0;  // assigned by the list
    int64_t time = 0;
    std::string title, text;
    std::string sender;  // optional
    bool unread = true;
    NoteKind kind = NoteKind::Message;
    bool tone = true;  // false: the sender makes a sound itself
};

constexpr size_t NOTES_MAX = 12, NOTE_TITLE_MAX = 80, NOTE_TEXT_MAX = 400, NOTE_SENDER_MAX = 40;  // bytes

// Reads JSON (an object or a list) or plain text. false = nothing useful. Title: title. Text: message, text or body.
// Sender: sender, on its own it is not a message.
bool parseNotes(const std::string& body, std::vector<Note>& out);

bool notesAdd(Note note);  // false = empty
std::vector<Note> notesGet();  // newest first
// By name without regard to case, messages without a sender last. Otherwise the order stays.
void notesSortBySender(std::vector<Note>& notes);
bool sameSender(const Note& a, const Note& b);
int notesUnread();
int notesUnread(NoteKind kind);
unsigned notesGeneration();  // increases with every change
void notesMarkRead(unsigned id);
void notesMarkAllRead();
void notesPrintSeen();  // a finished print is an ordinary message from now on
void notesDelete(unsigned id);
void notesClear();

// A new message has not had a sound yet. If it is read before, there will be none.
bool notesToneDue();
void notesToneDone();

/* --------------------------------- Receiving ---------------------------------- */

constexpr int NOTE_PORT = 8080;

void notesBegin();  // starts the task, the network must be set up
std::string noteKeyCreate();
