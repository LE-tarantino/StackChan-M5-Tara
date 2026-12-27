// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// The sequence of a conversation: who may speak when, and what is seen and heard meanwhile. It only decides, everything
// else happens through Stage. So it runs in tests on a PC, too. All calls in the same task.
#pragma once
#include <atomic>
#include <cstdint>
#include <string>

class Conversation {
public:
    enum class State {
        Starting,
        Resting,    // waits for the wake word or a tap
        Listening,
        Speaking,
    };
    enum class Face { Resting, Listening, Speaking, Error };  // what the display shows
    enum class Cue { Started, Listening, Resting, Error };    // sounds
    enum class Ear { Closed, WakeWord, Recording };

    class Stage {
    public:
        virtual ~Stage() = default;
        // Connection to the AI. Opening returns immediately, what is said until then is not lost.
        virtual void openChat()       = 0;
        virtual void closeChat()      = 0;
        virtual bool chatOpen()       = 0;
        virtual void beginUserTurn()  = 0;
        // Sound
        virtual void hear(Ear ear)    = 0;
        virtual bool play(Cue cue)    = 0;  // false: this sound is switched off
        virtual void hush()           = 0;
        virtual bool silent()         = 0;
        // Display and LEDs
        virtual void show(Face face)  = 0;
        virtual void showText(const std::string& text) = 0;  // empty: also clears what was said before
        virtual void alarm(bool on)   = 0;
        // Full power for Wi-Fi during a conversation
        virtual void awake(bool on)   = 0;
    };

    explicit Conversation(Stage& stage) : stage_(stage) {}

    State state() const { return state_; }  // from any task

    void started();         // everything is loaded, from now on it reacts
    void tap();             // on the head or the display: starts and ends the conversation
    void wakeWord();
    void answerBegins();
    void answerEnds();
    void silence();         // everything has been played
    void chatConfirmed();   // the connection works
    void chatClosed();      // not by us
    void failed(const std::string& message);
    void networkLost();
    void tick(uint32_t now);  // milliseconds, about every second

private:
    static constexpr uint32_t CUE_LIMIT_MS = 3000;

    Stage& stage_;
    std::atomic<State> state_{State::Starting};
    bool waiting_    = false;  // the microphone opens as soon as everything has been played
    bool afterCue_   = false;  // it was only a sound, that takes less than a second
    uint32_t now_ = 0, waitingSince_ = 0;
    std::string error_;        // stays visible until the next conversation

    void begin();
    void listen(bool announce);
    void openEar();
    void rest(bool afterConversation);
    void hangUp();
};
