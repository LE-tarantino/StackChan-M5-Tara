// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#include "notes/notes.cpp"
#include <iostream>
#include <cassert>
static int bad;
static void ck(const char* n, bool o)
{
    std::cout << (o ? "ok " : "FAILED ") << n << "\n";
    bad += !o;
}
static std::vector<Note> p(const std::string& b, bool* ok = nullptr)
{
    std::vector<Note> v;
    bool r = parseNotes(b, v);
    if (ok) *ok = r;
    return v;
}
int main()
{
    bool ok;
    auto v = p("Hallo\nWelt", &ok);
    ck("text", ok && v.size() == 1);
    v = p(R"({"title":"T","message":"M","id":7})");
    ck("object", v.size() == 1 && v[0].title == "T");
    v = p("{\n \"title\": \"T\",\n \"message\": {\"a\":1}, \"text\":\"x\"\n}", &ok);
    ck("object over several lines", ok && v.size() == 1 && v[0].text == "x");
    v = p(R"([{"title":"A"},"B",3,{"x":1}])", &ok);
    ck("list", ok && v.size() == 2);
    p("[]", &ok);
    ck("empty list", !ok);
    p("", &ok);
    ck("empty", !ok);
    p("<html>", &ok);
    ck("HTML refused", !ok);
    p("{kaputt", &ok);
    ck("broken", !ok);
    v = p(R"({"sender":"Waschmaschine","title":"Fertig","message":"M"})", &ok);
    ck("sender", ok && v[0].sender == "Waschmaschine" && v[0].title == "Fertig" && v[0].text == "M");
    p(R"({"sender":"Waschmaschine"})", &ok);
    ck("a sender alone is no message", !ok);
    v = p(R"([{"message":"0"},{"sender":"Ölheizung","message":"1"},{"sender":"b","message":"2"},{"sender":"ölheizung","message":"3"},)"
          R"({"sender":"A","message":"4"},{"sender":"B","message":"5"},{"message":"6"}])");
    notesSortBySender(v);
    std::string order;
    for (auto& n : v) order += n.text;
    ck("sorted by sender, otherwise as before", order == "4251306" && sameSender(v[3], v[4]) && !sameSender(v[0], v[1]));
    p(R"({"x":1})", &ok);
    ck("without content", !ok);
    ck("umlaut at the limit", [&] {
        std::string s;
        for (int i = 0; i < 300; i++) s += "ü";
        auto c = clean(s, 80);
        return c.size() <= 80 && c.size() > 70 && (c.size() - 3) % 2 == 0;
    }());
    ck("control characters", clean(" a\x01\n\tb ", 80) == "a b");
    ck("empty message", !notesAdd({}));
    ck("the same one twice", notesAdd({.text = "y"}) && notesAdd({.text = "y"}) && notesGet().size() == 2);
    for (int i = 0; i < 30; i++) notesAdd({.title = std::string(200, 't'), .text = std::string(900, 'z') + "\"\\"});
    ck("upper limit", notesGet().size() == NOTES_MAX && notesUnread() == 12);
    notesClear();
    notesAdd({.title = "Druck", .kind = NoteKind::PrintDone});
    for (int i = 0; i < 14; i++) notesAdd({.text = "m"});
    ck("the print stays",
       notesGet().size() == 12 && notesUnread(NoteKind::PrintDone) == 1 && notesGet().back().title == "Druck");
    notes.clear();
    restored = false;
    ck("print after a reboot", notesUnread(NoteKind::PrintDone) == 1 && notesUnread(NoteKind::Message) == 11);
    notesPrintSeen();
    ck("printer app left", notesUnread(NoteKind::PrintDone) == 0 && notesUnread() == 12);
    notesDelete(notesGet().back().id);
    ck("print gone", notesUnread(NoteKind::PrintDone) == 0);
    notesClear();
    for (int i = 0; i < 30; i++) notesAdd({.title = std::string(200, 't'), .text = std::string(900, 'z') + "\"\\"});
    notesClear();
    ck("no tone without a message", !notesToneDue());
    notesAdd({.text = "r", .tone = false});
    notesAdd({.title = "D", .kind = NoteKind::PrintDone});
    ck("reminder and print without a tone", !notesToneDue());
    notesAdd({.text = "m"});
    ck("tone", notesToneDue() && notesToneDue());
    notesToneDone();
    ck("only once", !notesToneDue());
    notesAdd({.text = "m"});
    for (auto& n : notesGet()) notesMarkRead(n.id);
    ck("read, no tone", !notesToneDue());
    for (int i = 0; i < 30; i++) notesAdd({.title = std::string(200, 't'), .text = std::string(900, 'z') + "\"\\", .sender = std::string(90, 's')});
    auto id = notesGet()[0].id;
    notesMarkRead(id);
    ck("read", notesUnread() == 11 && !notesGet()[0].unread);
    notes.clear();
    restored = false;
    auto g   = notesGet();
    std::cout << g.size() << " after a reboot, " << kept.size << " bytes\n";
    ck("reboot", g.size() >= 5 && !g[0].unread && g[0].title.size() == 80 && g[0].sender.size() == NOTE_SENDER_MAX);
    kept.data[5] ^= 1;
    notes.clear();
    restored = false;
    ck("damaged", notesGet().empty());
    notesAdd({.text = "a"});
    notesDelete(notesGet()[0].id);
    ck("erased", notesGet().empty());
    notesClear();
    std::cout << bad << " failed\n";
    return bad;
}
