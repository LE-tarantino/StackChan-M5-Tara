// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#include "notes/notes.cpp"
#include "notes/notes_store.cpp"
#include <map>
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

// Imitation of the encrypted storage and the card. "Encrypted" means: begins with the data key.
static std::map<std::string, std::string> device, sd;
static std::string dataKey = "key1";
static bool opened = true, cardIn = false, cardFull = false, deviceFull = false;
namespace secrets {
State state()
{
    return opened ? State::Open : State::Locked;
}
Load load(const char* name, std::string& text, Area)
{
    if (!device.count(name)) return Load::Missing;
    text = device[name];
    return Load::Ok;
}
bool save(const char* name, const std::string& text, Area)
{
    if (deviceFull) return false;
    device[name] = text;
    return true;
}
bool erase(const char* name, Area)
{
    device.erase(name);
    return true;
}
std::string seal(const char* name, const std::string& text)
{
    return dataKey + name + text;
}
bool unseal(const char* name, const std::string& sealed, std::string& text)
{
    const std::string start = dataKey + name;
    if (sealed.rfind(start, 0)) return false;
    text = sealed.substr(start.size());
    return true;
}
std::string keyMark()
{
    return dataKey;
}
}  // namespace secrets
namespace card {
Result read(App, const std::string& name, std::string& data, size_t)
{
    if (!sd.count(name)) return Result::Missing;
    data = sd[name];
    return Result::Ok;
}
bool write(App, const std::string& name, const std::string& data)
{
    if (cardFull) return false;
    sd[name] = data;
    return true;
}
bool remove(App, const std::string& name)
{
    sd.erase(name);
    return true;
}
bool setAside(App, const std::string& name)
{
    sd[name + ".damaged1"] = sd[name];
    sd.erase(name);
    return true;
}
bool run(const std::function<bool(bool)>& work)
{
    return work(cardIn);
}
}  // namespace card
static bool syncNow()
{
    return notesStoreSync(cardIn);
}
// off = the power was gone, too. Otherwise the copy for the restart remains.
static void restart(bool off, bool useCard)
{
    if (off) kept = {};
    notes.clear();
    gone.clear();
    restored = onCard = false;
    places[0] = places[1] = {};
    inDevice = true;
    notesUseCard(useCard);
}
static std::string texts()
{
    std::string all;
    for (auto& n : notesGet()) all += std::string(n.text) + (n.unread ? "! " : " ");
    return all;
}
static void add(const char* text)
{
    static int64_t at = 1000;
    notesAdd({.time = at++, .text = text});
}
static unsigned idOf(const char* text)
{
    for (auto& n : notesGet())
        if (n.text == text) return n.id;
    return 0;
}

static void storageTest()
{
    restart(true, false);
    add("a");
    ck("stored in the device", syncNow() && device["messages"].find("\"a\"") != std::string::npos);
    restart(true, false);
    ck("empty until it is read", texts().empty() && syncNow() && texts() == "a! ");
    const unsigned old = idOf("a");
    add("b");
    ck("only new ones pop up", idOf("b") > old && old < 1000000 && idOf("b") >= 1000000);
    notesMarkRead(idOf("a"));
    syncNow();
    restart(true, false);
    syncNow();
    ck("read stays read", texts() == "b! a ");
    notesDelete(idOf("a"));
    restart(false, false);  // before it was stored
    syncNow();
    ck("deleted stays deleted after a restart", texts() == "b! ");
    syncNow();
    restart(true, false);
    syncNow();
    ck("and after switching off", texts() == "b! " && device["messages"].find("\"d\"") == std::string::npos);
    notesMarkAllRead();
    restart(false, false);
    syncNow();
    ck("read just before a restart", texts() == "b ");
    deviceFull = true;
    add("c");
    ck("storage full", !syncNow() && texts() == "c! b ");
    deviceFull = false;
    ck("stored later", syncNow() && device["messages"].find("\"c\"") != std::string::npos);

    // Onto the card, where there are already some
    sd["messages-key1.bin"] = secrets::seal("messages", R"({"n":[[5,"","alt",false,0,""]]})");
    sd["messages-key2.bin"] = "somebody else";
    cardIn = true;
    notesUseCard(true);
    ck("moved to the card, the others stay", syncNow() && texts() == "c! b alt " && !device.count("messages") && sd["messages-key2.bin"] == "somebody else");
    restart(true, true);
    cardIn = false;
    ck("without the card the list is empty", syncNow() && texts().empty());
    add("d");
    ck("a new one stays in the device meanwhile", syncNow() && device["messages"].find("\"d\"") != std::string::npos);
    restart(true, true);
    syncNow();
    ck("also when switched off", texts() == "d! ");
    cardIn = true;
    ck("everything is there with the card", syncNow() && texts() == "d! c! b alt " && !device.count("messages"));
    cardIn = false;
    notesCardGone();
    notesDelete(idOf("b"));
    notesMarkRead(idOf("c"));
    ck("deleted without the card", syncNow() && device.count("messages"));
    restart(true, true);
    syncNow();
    cardIn = true;
    ck("is also deleted on it", syncNow() && texts() == "d! c alt " && sd["messages-key1.bin"].find("\"b\"") == std::string::npos);
    cardFull = true;
    add("e");
    ck("card full, the device takes over", !syncNow() && device["messages"].find("\"e\"") != std::string::npos);
    restart(true, true);
    ck("nothing is lost", !syncNow() && texts() == "e! d! c alt ");
    cardFull = false;
    ck("until there is room", syncNow() && !device.count("messages"));

    notesStoreFlush();
    notesUseCard(false);
    ck("card switched off, the list is empty", syncNow() && texts().empty());
    ck("the messages stay on the card", sd["messages-key1.bin"].find("alt") != std::string::npos);
    add("f");
    syncNow();
    ck("the device is used again", device["messages"].find("\"f\"") != std::string::npos);
    notesUseCard(true);
    ck("and back", syncNow() && texts() == "f! e! d! c alt ");
    sd["messages-key1.bin"] = "rubbish";
    restart(true, true);
    ck("a damaged file is kept", syncNow() && texts().empty() && sd["messages-key1.bin.damaged1"] == "rubbish");
    add("g");
    syncNow();
    opened = false;
    ck("locked", !syncNow());
    opened = true;
    notesClear();
    notesStoreErase();
    ck("erase all data", !sd.count("messages-key1.bin") && syncNow() && !sd.count("messages-key1.bin") && sd.count("messages-key2.bin"));
    restart(true, false);
    device.clear();
    for (int i = 0; i < 130; i++) notesAdd({.time = 5000 + i, .text = std::to_string(i)});
    ck("the newest 100", syncNow());
    restart(true, false);
    syncNow();
    ck("also after switching off", notesGet().size() == 100 && notesGet()[0].text == "129" && notesGet()[99].text == "30");
    restart(true, false);
    device.clear();
    places[0].known = true;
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
    for (auto& n : v) order += std::string(n.text);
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
    for (int i = 0; i < 130; i++) notesAdd({.title = std::string(200, 't'), .text = std::string(900, 'z') + "\"\\"});
    ck("upper limit", notesGet().size() == NOTES_MAX && notesUnread() == NOTES_MAX);
    notesClear();
    notesAdd({.title = "Druck", .kind = NoteKind::PrintDone});
    for (int i = 0; i < 110; i++) notesAdd({.text = "m"});
    ck("the print stays",
       notesGet().size() == NOTES_MAX && notesUnread(NoteKind::PrintDone) == 1 && notesGet().back().title == "Druck");
    notesClear();
    notesAdd({.title = "Druck", .kind = NoteKind::PrintDone});
    for (int i = 0; i < 11; i++) notesAdd({.text = "m"});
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
    ck("read", notesUnread() == 29 && !notesGet()[0].unread);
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
    storageTest();
    std::cout << bad << " failed\n";
    return bad;
}
