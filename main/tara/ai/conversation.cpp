// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#include "conversation.h"

void Conversation::started()
{
    if (state_ != State::Starting) return;
    rest(false);
    if (error_.empty()) stage_.play(Cue::Started);
}

void Conversation::tap()
{
    switch (state_) {
        case State::Starting: break;
        case State::Resting: begin(); break;
        case State::Listening:
        case State::Speaking: hangUp(); break;
    }
}

void Conversation::wakeWord()
{
    if (state_ == State::Resting) begin();
}

void Conversation::begin()
{
    error_.clear();
    stage_.alarm(false);
    stage_.awake(true);
    stage_.openChat();
    listen(true);
}

// announce: with the sound that means "speak now". Otherwise the end of the answer may still be playing.
void Conversation::listen(bool announce)
{
    state_    = State::Listening;
    waiting_  = false;
    afterCue_ = announce;
    if (announce) {
        stage_.show(Face::Listening);
        stage_.showText("");
        stage_.hear(Ear::Closed);  // it takes a moment to switch the microphone on
        stage_.hush();
        waiting_      = stage_.play(Cue::Listening);
        waitingSince_ = now_;
    } else {
        waiting_ = !stage_.silent();
    }
    if (!waiting_) openEar();
}

// Only when nothing is played any more. The assistant would hear itself.
void Conversation::openEar()
{
    waiting_ = false;
    if (!afterCue_) stage_.show(Face::Listening);  // the mouth moves until the last word
    stage_.beginUserTurn();
    stage_.hear(Ear::Recording);
}

void Conversation::silence()
{
    // The report may be from before the last sound
    if (state_ == State::Listening && waiting_ && stage_.silent()) openEar();
}

void Conversation::tick(uint32_t now)
{
    now_ = now;
    // Whatever happens to the sound, the microphone has to open
    if (state_ == State::Listening && waiting_ && afterCue_ && now - waitingSince_ > CUE_LIMIT_MS) {
        stage_.hush();
        openEar();
    }
}

void Conversation::answerBegins()
{
    // It may just have been ended
    if (state_ != State::Listening || !stage_.chatOpen()) return;
    state_   = State::Speaking;
    waiting_ = false;
    // The microphone rests. To listen through its own voice it would need the echo cancellation, which together with
    // Wi-Fi takes all of core 0.
    stage_.hear(Ear::Closed);
    stage_.hush();
    stage_.show(Face::Speaking);
}

void Conversation::answerEnds()
{
    if (state_ == State::Speaking) listen(false);
}

void Conversation::hangUp()
{
    state_ = State::Resting;  // first, so that nothing more of the answer gets into the playback
    stage_.hush();        // at once, closing may take a while in a bad Wi-Fi
    stage_.closeChat();
    stage_.hush();        // a piece may just have been on its way
    rest(true);
}

void Conversation::rest(bool afterConversation)
{
    state_   = State::Resting;
    waiting_ = false;
    stage_.awake(false);
    if (error_.empty()) {
        stage_.show(Face::Resting);
        stage_.showText("");
        if (afterConversation) stage_.play(Cue::Resting);
    }
    stage_.hear(Ear::WakeWord);
}

void Conversation::chatConfirmed()
{
    stage_.alarm(false);
}

void Conversation::chatClosed()
{
    if (state_ == State::Listening || state_ == State::Speaking) rest(true);
}

void Conversation::failed(const std::string& message)
{
    error_ = message;
    stage_.alarm(true);
    if (state_ != State::Starting) rest(false);
    stage_.show(Face::Error);
    stage_.showText(message);
    stage_.play(Cue::Error);
}

void Conversation::networkLost()
{
    stage_.alarm(true);
    if (state_ == State::Listening || state_ == State::Speaking) hangUp();
}
