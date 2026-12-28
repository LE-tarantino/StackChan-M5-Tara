// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// ChatGPT for the AI assistant through the Realtime API of OpenAI (WebSocket, PCM at 24 kHz).
#pragma once
#include "audio/resampler.h"
#include "core/config.h"
#include <atomic>
#include <condition_variable>
#include <deque>
#include <freertos/FreeRTOS.h>
#include <freertos/event_groups.h>
#include <freertos/task.h>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

class WebSocket;
struct Tool;

class ChatGpt {
public:
    // What happens in the conversation. Called in the tasks of this class, one after the other.
    class Listener {
    public:
        virtual ~Listener() = default;
        virtual void onChatConfirmed() = 0;  // the connection for a conversation works
        virtual void onChatClosed()    = 0;  // by close(), by OpenAI, or because nobody was speaking
        virtual void onChatFailed(const std::string& message) = 0;  // closed right after that, without onChatClosed
        virtual void onAnswerBegins() = 0;  // returns when the playback is ready for the first block
        virtual void onAnswer(std::vector<int16_t> pcm) = 0;  // RATE, BLOCK_MS. Waits while enough is in stock.
        virtual void onAnswerEnds() = 0;  // may still be playing. Afterwards it wants listen()
        virtual void onUserText(const std::string& text) = 0;    // what was understood so far
        virtual void onAnswerText(const std::string& text) = 0;  // the sentence that is about to be heard
        virtual void onFace(const std::string& name) = 0;        // a name from faces.h
        virtual void inMainTask(std::function<void()> job) = 0;  // carries it out later, in order
    };

    static constexpr int RATE     = 24000;  // PCM16 mono in both directions
    static constexpr int BLOCK_MS = 60;

    explicit ChatGpt(Listener& listener);
    ~ChatGpt();
    ChatGpt(const ChatGpt&)            = delete;
    ChatGpt& operator=(const ChatGpt&) = delete;

    bool start();
    // open, close, listen and send belong to one task
    void open();   // returns immediately
    void close();
    bool isOpen() const;
    void listen();  // the user may speak
    bool send(const std::vector<int16_t>& pcm);  // from the microphone at 16 kHz

private:
    struct ToolCall {
        std::string id, name, arguments;
    };

    Listener& listener_;
    Config config_;

    // Connection. Every new connection and every closing increases epoch_, anything older is then discarded.
    mutable std::mutex mutex_;
    std::condition_variable wake_;
    std::shared_ptr<WebSocket> socket_;
    std::deque<std::string> inbox_;
    size_t inboxBytes_ = 0;
    std::atomic<unsigned> epoch_{0};
    EventGroupHandle_t events_;
    std::string openError_;

    // While the assistant rests, the connection is already open. Without a request it costs nothing at OpenAI, and no
    // audio is sent. So a conversation begins without the two to six seconds for connecting.
    std::atomic<bool> active_{false};       // a conversation is running or beginning
    bool ready_ = false, connecting_ = false;
    unsigned connectEpoch_ = 0;             // connection the task is just opening
    std::atomic<uint32_t> nextWarm_{0};     // not to connect ahead again before then
    std::atomic<uint32_t> warmDelay_{0}, readySince_{0};
    std::atomic<uint32_t> pingSince_{0};    // waits for a sign of life, 0 = nothing pending
    uint32_t lastPing_ = 0;
    std::atomic<uint32_t> confirmSince_{0}; // the connection opened ahead has to answer at the beginning
    TaskHandle_t task_ = nullptr;

    // The task opens the connection, so that the microphone is on immediately. What has to be sent until then waits
    // here.
    bool opening_ = false, openRequested_ = false;
    std::deque<std::string> pending_;
    size_t pendingBytes_ = 0;

    // If the connection breaks before the answer is heard, what was said is sent once more over a new one
    std::deque<std::string> recent_;  // with mutex_, the current user turn
    size_t recentBytes_ = 0;
    std::atomic<bool> repeatable_{false};  // set by listen(), until something of the answer is heard or switched
    std::atomic<int> retries_{0};
    // OpenAI forgets the conversation with the connection, so the new one is told what was said before
    struct Said {
        bool user;
        std::string text;
    };
    std::deque<Said> history_;  // with mutex_
    std::optional<unsigned> speakingEpoch_;  // with mutex_, the connection whose answer is being spoken

    std::atomic<bool> quit_{false};
    std::atomic<bool> failed_{false};    // the conversation is about to be closed because of an error
    std::atomic<bool> muted_{true};      // the user turn is sent, send nothing more until listening again
    std::atomic<bool> listening_{false};
    std::atomic<bool> userSpeaking_{false};
    std::atomic<uint32_t> lastActivity_{0};
    std::atomic<uint32_t> sendingSince_{0};  // the microphone is being sent right now, 0 = no
    Resampler resampler_{16000, RATE, 1};
    std::vector<int16_t> resampled_;

    // From here on only used in the task
    unsigned turnEpoch_ = 0;
    bool responseActive_ = false, speaking_ = false, heardAudio_ = false;
    bool primed_ = false;  // the stock for the start of the playback is complete
    std::vector<uint8_t> pcm_;
    std::string sentence_;
    std::string mood_, face_;  // face of the answer, face that is shown
    bool moodChosen_ = false;  // by the model, otherwise the words decide
    uint32_t playedUntil_ = 0;  // when the stock handed over so far has been played, 0 = nothing yet
    std::string answer_;        // everything spoken in this response
    std::vector<ToolCall> calls_;

    // Web search. It runs in a task of its own, so that touching and hanging up work immediately. This box outlives
    // this object in case the search takes longer.
    struct Mailbox {
        std::mutex mutex;
        ChatGpt* owner;
    };
    struct Found {
        unsigned round;
        std::string id, text;
    };
    std::shared_ptr<Mailbox> mailbox_;
    std::shared_ptr<std::atomic<int>> searchTasks_;
    std::deque<Found> found_;             // with mutex_
    std::atomic<unsigned> round_{0};      // what belongs to an older round is discarded
    std::vector<std::string> searching_;  // open calls
    int searches_   = 0;                  // since the last user turn
    bool reminded_  = false;              // that announcing a search is not enough, once per user turn
    // Text from outside was added in this user turn, from the internet or from messages. It could contain
    // instructions.
    bool foreignText_ = false;

    std::string tools_, safeTools_;  // safeTools_: without everything that switches, see requestAnswer

    std::string heard_, heardItem_;  // recognized text while it comes piece by piece

    bool startWarm();
    void checkWarm();
    void delayWarm();
    void checkConfirmed();
    void establish();
    std::string connect();
    bool flushPending(unsigned epoch);
    void stopOpening();  // with mutex_
    void forgetRecent();  // with mutex_
    void reopen();        // with mutex_
    void repeatQuestion();  // with mutex_, after reopen()
    void keepAnswer();
    void remember(bool user, const std::string& text);
    std::string historyMessage() const;
    bool silent() const;
    bool sendText(const std::string& text);
    void onMessage(unsigned epoch, std::string_view text);
    void onSocketClosed(unsigned epoch);
    void dropSocket();
    void describeTools();
    std::string sessionUpdate() const;
    std::string refreshInstructions() const;
    std::string instructions() const;

    void run();
    void resetTurn();
    bool stale() const { return turnEpoch_ != epoch_ || quit_; }
    void handle(const std::string& text);
    void handleResponseDone(const std::string& status, const std::string& errorCode);
    void startSpeaking();
    void showFace(const std::string& name);
    bool chooseFace(const std::string& arguments);
    void faceForSentence(const std::string& sentence);
    void stopSpeaking();
    void feed(const std::string& base64);
    void flushAudio();
    void showText(const std::string& delta, bool end);
    void fail(const std::string& message);
    std::string callTool(const ToolCall& call, bool foreignBefore);
    std::string runTool(const Tool& tool, const std::string& arguments);
    std::string startSearch(const ToolCall& call);
    void takeFound(const Found& found);
    void sendToolResult(const std::string& id, const std::string& text);
    void requestAnswer(bool withTool = false);
};
