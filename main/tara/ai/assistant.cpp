// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#include "assistant.h"
#include "audio/assistant_audio.h"
#include "chatgpt.h"
#include "conversation.h"
#include "device/device.h"
#include "device/leds.h"
#include "device/resources.h"
#include "notes/notes.h"
#include "tools.h"
#include <assets/assets.h>
#include <cbin_font.h>
#include <deque>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>
#include <esp_log.h>
#include <esp_timer.h>
#include <hal/board/hal_bridge.h>
#include <hal/board/stackchan_display.h>
#include <hal/hal.h>

static const char* TAG = "assistant";

static constexpr uint32_t WIFI_LIMIT_MS = 60000;

namespace {

class Assistant : Conversation::Stage, public ChatGpt::Listener {
public:
    [[noreturn]] void run();

    void inMainTask(std::function<void()> job) override
    {
        {
            std::lock_guard lock(mutex_);
            jobs_.push_back(std::move(job));
        }
        xSemaphoreGive(wake_);
    }
    void tap(bool start)
    {
        inMainTask([this, start] {
            // A slow connection may have held up this task. A second tap from that time must not end what the first began.
            if (start != resting()) {
                ESP_LOGI(TAG, "Late tap ignored");
                return;
            }
            conversation_.tap();
        });
    }
    bool resting() const { return conversation_.state() == Conversation::State::Resting; }
    bool talking() const
    {
        const State state = conversation_.state();
        return state == State::Listening || state == State::Speaking;
    }
    void play(std::string_view sound, Sound kind, int volume) { audio_.play(sound, kind, volume); }

private:
    using State = Conversation::State;

    std::mutex mutex_;
    std::deque<std::function<void()>> jobs_;
    SemaphoreHandle_t wake_ = xSemaphoreCreateBinary();

    StackChanAvatarDisplay& display_ = hal_bridge::board_get_display();
    AssistantAudio audio_;
    std::unique_ptr<ChatGpt> chat_;
    Conversation conversation_{*this};
    std::atomic<bool> sending_{false};  // sendRecording is already in jobs_
    bool loading_ = false;  // or already loaded

    void runJobs();
    void onWifi(bool connected);
    void load();
    void sendRecording();

    // Conversation::Stage
    void openChat() override { chat_->open(); }
    void closeChat() override { chat_->close(); }
    bool chatOpen() override { return chat_->isOpen(); }
    void beginUserTurn() override
    {
        audio_.dropRecording();
        chat_->listen();
    }
    void hear(Conversation::Ear ear) override
    {
        using enum Conversation::Ear;
        audio_.listen(ear == Closed ? MicMode::Ready : ear == WakeWord ? MicMode::WakeWord : MicMode::Record);
    }
    bool play(Conversation::Cue cue) override
    {
        using enum Conversation::Cue;
        return audio_.play(cue == Started ? OGG_READY : cue == Listening ? OGG_LISTENING : cue == Resting ? OGG_RESTING : OGG_ERROR);
    }
    void hush() override { audio_.hush(); }
    bool silent() override { return audio_.silent(); }
    void show(Conversation::Face face) override { display_.show(face); }
    void showText(const std::string& text) override { text.empty() ? display_.clearText() : display_.showAnswer(text); }
    void alarm(bool on) override { on ? leds::error() : leds::clearError(); }
    void awake(bool on) override { hal_bridge::board_set_awake(on); }

    // ChatGpt::Listener, in other tasks
    void onChatConfirmed() override
    {
        inMainTask([this] { conversation_.chatConfirmed(); });
    }
    void onChatClosed() override
    {
        inMainTask([this] {
            if (!chat_->isOpen()) conversation_.chatClosed();  // otherwise the next conversation has already begun
        });
    }
    void onChatFailed(const std::string& message) override
    {
        ESP_LOGW(TAG, "%s", message.c_str());
        inMainTask([this, message] { conversation_.failed(message); });
    }
    void onAnswerBegins() override;
    void onAnswer(std::vector<int16_t> pcm) override
    {
        if (conversation_.state() == State::Speaking) audio_.say(std::move(pcm));
    }
    void onAnswerEnds() override
    {
        inMainTask([this] { conversation_.answerEnds(); });
    }
    void onUserText(const std::string& text) override
    {
        ESP_LOGI(TAG, ">> %s", text.c_str());
        duringConversation([this, text] { display_.showQuestion(text); });
    }
    void onAnswerText(const std::string& text) override
    {
        ESP_LOGI(TAG, "<< %s", text.c_str());
        duringConversation([this, text] { display_.showAnswer(text); });
    }
    void onFace(const std::string& name) override
    {
        duringConversation([this, name] { display_.showFace(name); });
    }
    // What still arrives after hanging up is no longer shown
    void duringConversation(std::function<void()> job)
    {
        inMainTask([this, job = std::move(job)] {
            if (conversation_.state() == State::Listening || conversation_.state() == State::Speaking) job();
        });
    }
};

// Waits until the main task has switched, because that empties the playback. What was played before would be lost.
void Assistant::onAnswerBegins()
{
    // Belongs to both sides, in case the main task is late
    const std::shared_ptr<std::remove_pointer_t<SemaphoreHandle_t>> done(
        xSemaphoreCreateBinary(), [](SemaphoreHandle_t s) { if (s) vSemaphoreDelete(s); });
    if (!done) return;
    inMainTask([this, done] {
        conversation_.answerBegins();
        xSemaphoreGive(done.get());
    });
    xSemaphoreTake(done.get(), pdMS_TO_TICKS(3000));
}

void Assistant::sendRecording()
{
    sending_ = false;
    std::vector<int16_t> pcm;
    // Also after an error: ChatGpt keeps what was said and sends it again over the next connection
    while (audio_.takeRecording(pcm)) chat_->send(pcm);
}

void Assistant::onWifi(bool connected)
{
    if (!connected) return conversation_.networkLost();
    if (loading_) return;
    loading_ = true;
    // Checking and loading takes a second in which the hourglass should turn
    xTaskCreate([](void* self) {
        static_cast<Assistant*>(self)->load();
        vTaskDelete(nullptr);
    }, "assistant_load", 8192, this, 2, nullptr);
}

void Assistant::load()
{
    if (const auto font = resources::find(resources::TEXT_FONT)) {
        if (const lv_font_t* f = cbin_font_create(const_cast<uint8_t*>(font->data()))) display_.setFont(f);
    }
    const auto models = resources::find(resources::WAKE_WORDS);
    audio_.beginMicrophone(models ? srmodel_load(models->data()) : nullptr);
    // The main task only uses it after started()
    chat_ = std::make_unique<ChatGpt>(*this);
    chat_->start();
    notesBegin();
    inMainTask([this] { conversation_.started(); });
}

void Assistant::runJobs()
{
    while (true) {
        std::function<void()> job;
        {
            std::lock_guard lock(mutex_);
            if (jobs_.empty()) return;
            job = std::move(jobs_.front());
            jobs_.pop_front();
        }
        job();
    }
}

void Assistant::run()
{
    display_.createFace();
    audio_.onSilent = [this] { inMainTask([this] { conversation_.silence(); }); };
    audio_.onWakeWord = [this] { inMainTask([this] { conversation_.wakeWord(); }); };
    audio_.onRecorded = [this] {
        if (!sending_.exchange(true)) inMainTask([this] { sendRecording(); });
    };
    audio_.begin(hal_bridge::board_get_sound_card());
    robotToolsAdd();
    externalToolsAdd();

    if (!wlanHasSavedNetwork()) GetHAL().requestWifiSetup();
    wlanBegin([this](bool connected) { inMainTask([this, connected] { onWifi(connected); }); });

    // Above everything that calculates. The jobs are short, and the recording must not wait.
    vTaskPrioritySet(nullptr, 10);
    const uint32_t start = GetHAL().millis();
    while (true) {
        xSemaphoreTake(wake_, pdMS_TO_TICKS(1000));
        runJobs();
        const uint32_t now = GetHAL().millis();
        conversation_.tick(now);
        GetHAL().updateHeapStatusLog();
        if (!loading_ && now - start > WIFI_LIMIT_MS) {
            ESP_LOGW(TAG, "No Wi-Fi, opening the settings");
            GetHAL().requestWifiSetup();
        }
    }
}

std::atomic<Assistant*> instance{nullptr};

}  // namespace

void assistant::run()
{
    auto* a  = new Assistant;
    instance = a;
    a->run();
}

bool assistant::running()
{
    return instance != nullptr;
}

void assistant::tap(bool start)
{
    if (Assistant* a = instance) a->tap(start);
}

bool assistant::resting()
{
    const Assistant* a = instance;
    return a && a->resting();
}

bool assistant::talking()
{
    const Assistant* a = instance;
    return a && a->talking();
}

void assistant::play(std::string_view sound, Sound kind, int volume)
{
    if (Assistant* a = instance) a->play(sound, kind, volume);
}
