// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// The sequence of a conversation, with a stage that only writes down what it is told
#include "ai/conversation.h"
#include <iostream>

static int bad;

struct Stage : Conversation::Stage {
    std::string log;
    bool open = false, quiet = true, sounds = true;
    void add(const std::string& what) { log += (log.empty() ? "" : " ") + what; }
    void openChat() override { open = true, add("open"); }
    void closeChat() override { open = false, add("close"); }
    bool chatOpen() override { return open; }
    void beginUserTurn() override { add("turn"); }
    void hear(Conversation::Ear e) override { add(e == Conversation::Ear::Closed ? "deaf" : e == Conversation::Ear::WakeWord ? "wake" : "record"); }
    bool play(Conversation::Cue c) override
    {
        static const char* const NAMES[] = {"ding:start", "ding:listen", "ding:rest", "ding:error"};
        if (!sounds) return false;
        add(NAMES[static_cast<int>(c)]);
        quiet = false;
        return true;
    }
    void hush() override { quiet = true, add("hush"); }
    bool silent() override { return quiet; }
    void show(Conversation::Face f) override { add(std::string("face:") + "rlse"[static_cast<int>(f)]); }
    void showText(const std::string& t) override { add("text:" + t); }
    void alarm(bool on) override { add(on ? "red" : "normal"); }
    void awake(bool on) override { add(on ? "awake" : "asleep"); }
};

static Stage stage;
static void expect(const char* name, const std::string& expected)
{
    const bool ok = stage.log == expected;
    std::cout << (ok ? "ok     " : "FAILED ") << name << "\n";
    if (!ok) std::cout << "  " << stage.log << "\n  expected " << expected << "\n", bad++;
    stage.log.clear();
}

int main()
{
    Conversation c(stage);
    c.tap();
    c.wakeWord();
    expect("nothing happens before the start", "");
    c.started();
    expect("start", "asleep face:r text: wake ding:start");
    c.tap();
    expect("a tap begins", "normal awake open face:l text: deaf hush ding:listen");
    c.silence();
    expect("a late report does not open the microphone", "");
    stage.quiet = true;
    c.silence();
    expect("the microphone opens after the sound", "turn record");
    c.chatConfirmed();
    expect("confirmed", "normal");
    c.answerBegins();
    expect("answer", "deaf hush face:s");
    c.wakeWord();
    expect("the wake word is ignored during a conversation", "");
    stage.quiet = false;
    c.answerEnds();
    expect("the rest is still playing", "");
    stage.quiet = true;
    c.silence();
    expect("listens again", "face:l turn record");
    c.answerBegins();
    stage.log.clear();
    c.tap();
    expect("a tap during the answer ends it", "hush close hush asleep face:r text: ding:rest wake");
    c.answerBegins();
    c.answerEnds();
    c.chatClosed();
    expect("late reports", "");

    stage.sounds = false;
    c.wakeWord();
    expect("without sounds the microphone opens immediately", "normal awake open face:l text: deaf hush turn record");
    stage.sounds = true;
    c.chatClosed();
    expect("closed from outside", "asleep face:r text: ding:rest wake");

    c.tick(1000);
    c.tap();
    stage.log.clear();
    c.tick(3000);
    expect("waits for the sound", "");
    c.tick(4100);
    expect("but not for ever", "hush turn record");
    c.failed("no credit");
    expect("an error stays visible", "red asleep wake face:e text:no credit ding:error");
    c.chatClosed();
    expect("also when the connection closes", "");
    c.wakeWord();
    expect("the wake word works after an error", "normal awake open face:l text: deaf hush ding:listen");
    c.networkLost();
    expect("Wi-Fi gone", "red hush close hush asleep face:r text: ding:rest wake");
    c.networkLost();
    expect("gone at rest", "red");
    std::cout << bad << " failed\n";
    return bad;
}
