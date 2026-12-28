// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// The connection to ChatGPT against a server in the same process: sequence, interruptions, dropouts, web search,
// confirmations
#include "ai/chatgpt.h"
#include "ai/tools.h"
#include "core/texts.h"
#include "net/http.h"
#include <ArduinoJson.h>
#include "all.h"
using std::string;
static Config cfg;
Config configGet()
{
    return cfg;
}
void HttpClient::close()
{
}
static std::function<HttpReply(const string&, const string&, const HttpHeaders&)> web;
HttpReply HttpClient::request(const char* m, const string& u, const HttpHeaders& h, const string& b, int, bool, size_t)
{
    printf("   HTTP %s %s\n", m, u.c_str());
    return web(u, b, h);
}
#include "ai/web_search.h"
static std::vector<string> toolCalls;
static std::atomic<int> rssi{0};
namespace sys {
int wifiRssi()
{
    return rssi;
}
void wifiFitTransmit()
{
}
void wifiFullTransmit()
{
}
void wifiProbe()
{
}
}  // namespace sys
int notesUnread()
{
    return 0;
}
static string homeAnswer, homeAsked;
static void addTools()
{
    static const std::vector<ToolParameter> SWITCH = {{"entity", ToolParameter::Text}, {"action", ToolParameter::Text}};
    auto add = [](Tool t) {
        t.description = "x";
        t.run         = [name = t.name](JsonObjectConst) {
            toolCalls.push_back(name);
            return string(R"({"state":"printing"})");
        };
        tools::add(t);
    };
    add({.name = "set_head_angles"});
    add({.name = "get_device_status"});
    add({.name = "get_printer_status"});
    add({.name = "control_device", .parameters = SWITCH, .changes = true,
         .refuse = [](JsonObjectConst a, const Tool::Stop& stop) {
             homeAsked = string(a["entity"] | "") + "/" + (a["action"] | "");
             for (int i = 0; i < 10 && !stop(); i++) vTaskDelay(10);
             return homeAnswer;
         }});
    add({.name = "get_messages", .foreign = true});
    add({.name = "create_reminder", .changes = true});
}

enum State { Idle, Listening, Speaking };
// The main task of the assistant
static struct {
    std::atomic<int> st{Idle};
    std::mutex m;
    std::deque<std::function<void()>> q;
    void post(std::function<void()> f)
    {
        std::lock_guard l(m);
        q.push_back(std::move(f));
    }
    void pump(int ms)
    {
        auto e = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
        while (std::chrono::steady_clock::now() < e) {
            std::function<void()> f;
            {
                std::lock_guard l(m);
                if (!q.empty()) {
                    f = std::move(q.front());
                    q.pop_front();
                }
            }
            if (f)
                f();
            else
                vTaskDelay(2);
        }
    }
} app;
static std::vector<string> sent, seen;
static std::vector<JsonDocument> sentDocs;
static std::mutex sm;
static WebSocket* ws;
static std::atomic<int> frames, closed;
static int bad = 0;
static void check(const char* n, bool ok)
{
    printf("%s %s\n", ok ? "ok    " : "FAILED", n);
    if (!ok) bad++;
}
static void srv(const string& s)
{
    WebSocket::inflight++;
    WebSocket* w = WebSocket::cur;
    if (w) w->onText(s);
    WebSocket::inflight--;
}
static int count(const string& t)
{
    std::lock_guard l(sm);
    int n = 0;
    for (auto& s : sent) n += s == t;
    return n;
}
static int saw(const string& t)
{
    std::lock_guard l(sm);
    int n = 0;
    for (auto& s : seen) n += s.find(t) != string::npos;
    return n;
}
static void clear()
{
    std::lock_guard l(sm);
    sent.clear();
    sentDocs.clear();
    seen.clear();
    frames = 0;
    toolCalls.clear();
}
static JsonDocument last(const string& t)
{
    std::lock_guard l(sm);
    for (int i = sent.size() - 1; i >= 0; i--)
        if (sent[i] == t) return sentDocs[i];
    return {};
}
static string audio(int ms)
{
    string a;
    for (int i = 0; i < ms * 48 / 3; i++) a += "AAAA";
    return a;
}
static void delta(int ms, const char* item = "it1")
{
    srv(string("{\"type\":\"response.output_audio.delta\",\"item_id\":\"") + item + "\",\"delta\":\"" + audio(ms) +
        "\"}");
}
static ChatGpt* p = nullptr;
static struct : ChatGpt::Listener {
    void note(const string& s)
    {
        std::lock_guard l(sm);
        seen.push_back(s);
    }
    void onChatConfirmed() override
    {
        confirmed++;
    }
    void onChatClosed() override
    {
        closed++;
        app.post([] { app.st = Idle; });
    }
    void onChatFailed(const string& m) override
    {
        note("FAILED " + m);
        app.post([] { app.st = Idle; });
    }
    void onAnswerBegins() override
    {
        note("begins");
        app.post([] { app.st = Speaking; });
        for (int i = 0; i < 100 && app.st != Speaking; i++) vTaskDelay(1);
    }
    void onAnswer(std::vector<int16_t> pcm) override
    {
        if (app.st == Speaking && pcm.size() == 1440) frames++;
        vTaskDelay(2);
    }
    void onAnswerEnds() override
    {
        app.post([] {
            if (app.st != Speaking) return;
            app.st = Listening;
            p->listen();
        });
    }
    void onUserText(const string& t) override
    {
        note("user \"" + t + "\"");
    }
    void onAnswerText(const string& t) override
    {
        note("answer \"" + t + "\"");
    }
    void onFace(const string& name) override
    {
        note("face " + name);
    }
    void inMainTask(std::function<void()> job) override
    {
        app.post(std::move(job));
    }
    std::atomic<int> confirmed{0};
} listener;

int main()
{
    addTools();
    WebSocket::onConnect = [](WebSocket* w, const string&) {
        ws             = w;
        WebSocket::cur = w;
        std::thread([] {
            vTaskDelay(20);
            srv("{\"type\":\"session.created\",\"session\":{\"id\":\"s1\"}}");
        }).detach();
        return true;
    };
    WebSocket::onSend = [](WebSocket*, const string& s) {
        JsonDocument d;
        deserializeJson(d, s);
        string t = d["type"] | "";
        {
            std::lock_guard l(sm);
            sent.push_back(t);
            sentDocs.push_back(d);
        }
        if (t == "session.update") std::thread([] { srv("{\"type\":\"session.updated\"}"); }).detach();
    };
    auto make = [&] {
        p = new ChatGpt(listener);
        p->start();
    };
    auto mic = [&] { p->send(std::vector<int16_t>(960)); };
    auto ready = [&] {
        for (int i = 0; i < 200 && count("session.update") == 0 && saw("FAILED") == 0; i++) app.pump(10);
        app.pump(60);
        return p->isOpen();
    };
    auto begin = [&] {
        p->open();
        app.st = Listening;
        p->listen();
        return ready();
    };
    cfg.openaiKey = "oai";
    make();
    puts("== ChatGPT");
    check("connection", begin());
    {
        auto u = last("session.update");
        string s;
        serializeJson(u, s);
        printf("%s\n", s.c_str());
        check("tools including the face", u["session"]["tools"].size() == 8);
    }
    mic();
    check("audio sent at 24 kHz", string(last("input_audio_buffer.append")["audio"] | "").size() == 3840);
    clear();
    srv(R"({"type":"input_audio_buffer.committed"})");
    mic();
    check("silent after the user turn", count("input_audio_buffer.append") == 0);
    srv(R"({"type":"conversation.item.input_audio_transcription.completed","transcript":"Was macht der Drucker?"})");
    srv(R"({"type":"response.created"})");
    srv(R"({"type":"response.function_call_arguments.done","call_id":"c1","name":"get_printer_status","arguments":"{}"})");
    srv(R"({"type":"response.done","response":{"status":"completed"}})");
    app.pump(150);
    check("tool called and answered",
          toolCalls.size() == 1 && toolCalls[0] == "get_printer_status" &&
              last("conversation.item.create")["item"]["output"] == "{\"state\":\"printing\"}" &&
              count("response.create") == 1);
    check("question shown", saw("Was macht") == 1);
    srv(R"({"type":"response.created"})");
    delta(250);
    srv(R"({"type":"response.output_audio_transcript.delta","delta":"Er druckt gerade noch. Das dauert"})");
    delta(100);
    srv(R"({"type":"response.function_call_arguments.done","call_id":"c2","name":"show_emotion","arguments":"{\"emotion\":\"happy\"}"})");
    srv(R"({"type":"response.output_audio_transcript.delta","delta":" eine Stunde."})");
    srv(R"({"type":"response.done","response":{"status":"completed"}})");
    app.pump(300);
    for (auto& s : seen) printf("   > %s\n", s.c_str());
    check("6 packets, nothing lost", frames == 6);
    check("two sentences", saw("answer ") == 2);
    check("face without another answer", saw("happy") == 1 && count("response.create") == 1);
    check("listens again", app.st == Listening && count("input_audio_buffer.clear") == 1);
    clear();
    puts("== Faces");
    srv(R"({"type":"input_audio_buffer.committed"})");
    app.pump(50);
    check("thoughtful until the answer comes", saw("thinking") == 1);
    srv(R"({"type":"conversation.item.input_audio_transcription.completed","transcript":"Ich bin heute traurig."})");
    srv(R"({"type":"response.created"})");
    delta(120, "f1");
    app.pump(100);
    for (auto& s : seen) printf("   > %s\n", s.c_str());
    check("the question decides on the first face", saw("sad") == 2 && saw("happy") == 0);
    srv(R"({"type":"response.output_audio_transcript.delta","delta":"Das wird bestimmt wieder super! Magst du"})");
    srv(R"({"type":"response.output_audio_transcript.delta","delta":" erzählen, was los ist?"})");
    srv(R"({"type":"response.done","response":{"status":"completed"}})");
    app.pump(200);
    check("then every sentence", saw("happy") == 1 && saw("curious") == 1);
    clear();
    srv(R"({"type":"input_audio_buffer.committed"})");
    srv(R"({"type":"response.created"})");
    delta(120, "f2");
    srv(R"({"type":"response.function_call_arguments.done","call_id":"f","name":"show_emotion","arguments":"{\"emotion\":\"surprised\"}"})");
    app.pump(100);
    check("the face does not wait for the end of the answer", saw("surprised") == 1);
    srv(R"({"type":"response.output_audio_transcript.delta","delta":"Das ist super."})");
    srv(R"({"type":"response.done","response":{"status":"completed"}})");
    app.pump(200);
    check("the choice of the model counts more than the words", saw("happy") == 0 && saw("surprised") == 1 && count("response.create") == 0);
    clear();
    puts("== Congestion");
    srv(R"({"type":"response.created"})");
    std::thread t([] {
        for (int i = 0; i < 60; i++) delta(1000, "it4");
    });
    app.pump(100);
    p->close();
    t.join();
    app.pump(50);
    check("hanging up ends the congestion, reported exactly once", closed == 1 && app.st == Idle);
    clear();
    puts("== No credit left");
    begin();
    srv(R"({"type":"input_audio_buffer.committed"})");
    srv(R"({"type":"response.created"})");
    srv(R"({"type":"response.done","response":{"status":"failed","status_details":{"error":{"code":"insufficient_quota"}}}})");
    app.pump(100);
    for (auto& s : seen) printf("   > %s\n", s.c_str());
    check("reported and hung up", saw("FAILED") == 1 && !p->isOpen());
    clear();
    puts("== The conversation outlives a dropout");
    begin();
    srv(R"({"type":"input_audio_buffer.committed"})");
    srv(R"({"type":"response.created"})");
    delta(120, "h1");
    srv(R"({"type":"response.output_audio_transcript.delta","delta":"Beispielstadt "})");
    srv(R"({"type":"response.output_audio_transcript.delta","delta":"ist größer."})");
    // The text of the question comes after the answer
    srv(R"({"type":"conversation.item.input_audio_transcription.completed","transcript":"Welche Stadt ist größer?"})");
    srv(R"({"type":"response.done","response":{"status":"completed"}})");
    app.pump(300);
    mic();
    clear();
    ws->close();
    app.pump(300);
    {
        const JsonDocument sentItem = last("conversation.item.create");
        const auto item   = sentItem["item"];
        const string text = item["content"][0]["text"] | "";
        std::lock_guard l(sm);
        check("told right after the settings, before the speech", sent.size() == 3 && sent[0] == "session.update" &&
                                                                       sent[1] == "conversation.item.create" &&
                                                                       sent[2] == "input_audio_buffer.append");
        check("question and answer in their order", item["role"] == "user" && item["content"][0]["type"] == "input_text" &&
                  text.ends_with("\nUser: Welche Stadt ist größer?\nYou: Beispielstadt ist größer."));
    }
    p->close();
    app.pump(100);
    clear();
    begin();
    check("a new conversation knows nothing of it", count("conversation.item.create") == 0);
    p->close();
    app.pump(100);
    clear();
    puts("== Server disconnects");
    closed = 0;
    begin();
    for (int i = 0; i < 5; i++) mic();
    clear();
    srv(R"({"type":"input_audio_buffer.speech_started"})");
    ws->close();
    app.pump(300);
    {
        std::lock_guard l(sm);
        bool ok = sent.size() == 6 && sent[0] == "session.update";
        for (size_t i = 1; i < sent.size(); i++) ok &= sent[i] == "input_audio_buffer.append";
        check("reconnected while listening, speech sent once more", ok && closed == 0 && p->isOpen());
    }
    ws->close();
    app.pump(300);
    check("a second time, too", closed == 0 && p->isOpen());
    ws->close();
    app.pump(300);
    check("then it ends, reported once", closed == 1 && app.st == Idle);
    clear();
    closed = 0;
    begin();
    mic();
    srv(R"({"type":"input_audio_buffer.committed"})");
    srv(R"({"type":"conversation.item.input_audio_transcription.completed","transcript":"Wie spät ist es?"})");
    app.pump(50);
    clear();
    ws->close();
    app.pump(300);
    check("the question is asked again with a pause if the answer is missing",
          closed == 0 && p->isOpen() && count("input_audio_buffer.append") == 2 && count("conversation.item.create") == 0 &&
              string(last("input_audio_buffer.append")["audio"] | "").size() == 64000);
    srv(R"({"type":"input_audio_buffer.committed"})");
    srv(R"({"type":"response.created"})");
    delta(120, "r1");
    app.pump(100);
    clear();
    ws->close();
    app.pump(300);
    check("also if the answer has begun, but nothing was heard yet", closed == 0 && p->isOpen() && saw("FAILED") == 0 &&
                                                                         count("input_audio_buffer.append") == 2);
    srv(R"({"type":"input_audio_buffer.committed"})");
    srv(R"({"type":"response.created"})");
    delta(600, "r2");
    app.pump(100);
    check("then the answer is heard", frames > 0);
    clear();
    ws->close();
    app.pump(300);
    check("in the middle of the answer it ends with a message", saw("FAILED") == 1 && !p->isOpen() && app.st == Idle &&
                                                                    count("input_audio_buffer.append") == 0);
    clear();
    begin();
    mic();
    srv(R"({"type":"input_audio_buffer.committed"})");
    srv(R"({"type":"response.created"})");
    srv(R"({"type":"response.function_call_arguments.done","call_id":"s","name":"create_reminder","arguments":"{}"})");
    srv(R"({"type":"response.done","response":{"status":"completed"}})");
    app.pump(150);
    clear();
    ws->close();
    app.pump(300);
    check("nothing is switched twice", saw("FAILED") == 1 && count("input_audio_buffer.append") == 0 && !p->isOpen());
    clear();
    puts("== Wrong key");
    auto oc              = WebSocket::onConnect;
    WebSocket::onConnect = [](WebSocket*, const string&) { return false; };
    web                  = [](auto&, auto&, auto&) {
        HttpReply r;
        r.status = 401;
        return r;
    };
    begin();
    check("refuses", !p->isOpen() && saw("lehnt den") == 1 && app.st == Idle);
    puts("== Slow connection");
    static std::atomic<int> tries{0};
    WebSocket::onConnect = [oc](WebSocket* w, const string& u) {
        tries++;
        vTaskDelay(300);
        return oc(w, u);
    };
    clear();
    {
        int64_t t0 = esp_timer_get_time();
        p->open();
        app.st = Listening;
        p->listen();
        check("returns immediately", esp_timer_get_time() - t0 < 50000 && p->isOpen());
    }
    for (int i = 0; i < 30; i++) {
        mic();
        vTaskDelay(20);
    }
    app.pump(100);
    {
        std::lock_guard l(sm);
        printf("   %zu messages, first %s, %s\n", sent.size(), sent[0].c_str(), sent[1].c_str());
        bool order = sent.size() == 32 && sent[0] == "session.update" && sent[1] == "input_audio_buffer.clear";
        for (size_t i = 2; i < sent.size(); i++) order &= sent[i] == "input_audio_buffer.append";
        check("nothing lost, right order", order);
    }
    clear();
    closed = 0;
    tries  = 0;
    p->close();
    app.pump(20);
    check("hung up", closed == 1);
    closed = 0;
    p->open();
    p->listen();
    mic();
    vTaskDelay(50);
    p->close();
    app.pump(20);
    check("hanging up while connecting", closed == 1 && !p->isOpen() && app.st == Idle);
    app.pump(500);
    check("a late connection is discarded", sent.empty() && !p->isOpen() && closed == 1);
    clear();
    p->open();
    vTaskDelay(50);
    p->close();
    check("started anew while the old one is still running", begin() && count("session.update") == 1);
    clear();
    p->close();
    app.pump(20);
    auto os           = WebSocket::onSend;
    WebSocket::onSend = [os](WebSocket* w, const string& s) {
        if (s.find("session.update") != string::npos) {
            std::lock_guard l(sm);
            sent.push_back("session.update");
            std::thread([] { srv(R"({"type":"error","error":{"message":"bad voice"}})"); }).detach();
        } else
            os(w, s);
    };
    begin();
    check("refused settings reported", saw("bad voice") == 1 && !p->isOpen());
    WebSocket::onSend    = os;
    WebSocket::onConnect = oc;
    clear();
    check("works again afterwards", begin());
    srv(R"({"type":"conversation.item.input_audio_transcription.delta","item_id":"u1","delta":"Wie "})");
    srv(R"({"type":"conversation.item.input_audio_transcription.delta","item_id":"u1","delta":"spaet"})");
    srv(R"({"type":"conversation.item.input_audio_transcription.delta","item_id":"u2","delta":"Neu"})");
    app.pump(50);
    check("recognized text piece by piece", saw("\"Wie spaet\"") == 1 && saw("\"Neu\"") == 1);
    cfg.aiLanguage = 1;
    delete p;
    make();
    clear();
    begin();
    check("spoken language",
          string(last("session.update")["session"]["instructions"] | "").find("Answer in English") != string::npos &&
              last("session.update")["session"]["audio"]["input"]["transcription"]["languages"][0] == "en");
    delete p;
    cfg.aiLanguage = 5;
    make();
    clear();
    begin();
    check("Brazilian Portuguese is spoken as such, the transcription only knows Portuguese",
          string(last("session.update")["session"]["instructions"] | "").find("Answer in Brazilian Portuguese") != string::npos &&
              last("session.update")["session"]["audio"]["input"]["transcription"]["languages"][0] == "pt");
    cfg.aiLanguage = 1;
    delete p;
    app.pump(20);
    puts("== Connected ahead");
    static std::atomic<int> conns{0};
    WebSocket::onConnect = [oc](WebSocket* w, const string& u) {
        conns++;
        return oc(w, u);
    };
    rssi   = -50;
    closed = 0;
    make();
    clear();
    app.pump(250);
    check("waits a little", conns == 0);
    app.pump(2000);
    check("is up without counting as a conversation",
          conns == 1 && count("session.update") == 1 && !p->isOpen() && closed == 0);
    clear();
    {
        int64_t t0 = esp_timer_get_time();
        p->open();
        app.st = Listening;
        p->listen();
        mic();
        printf("   %lld us\n", (long long)(esp_timer_get_time() - t0));
        std::lock_guard l(sm);
        check("ready immediately", p->isOpen() && sent.size() == 3 && sent[0] == "session.update" &&
                                       sent[1] == "input_audio_buffer.clear" &&
                                       sent[2] == "input_audio_buffer.append" &&
                                       !string(sentDocs[0]["session"]["instructions"] | "").empty() &&
                                       sentDocs[0]["session"]["tools"].isNull());
    }
    srv(R"({"type":"input_audio_buffer.committed"})");
    srv(R"({"type":"response.created"})");
    delta(120, "w1");
    srv(R"({"type":"response.done","response":{"status":"completed"}})");
    app.pump(150);
    check("short answer played completely despite the stock", frames == 2 && app.st == Listening);
    p->close();
    app.pump(50);
    check("hung up", closed == 1 && !p->isOpen());
    app.pump(3000);
    check("the next one is up again", conns == 2 && closed == 1);
    ws->close();
    app.pump(100);
    check("a disconnect at rest stays silent", closed == 1 && saw("FAILED") == 0);
    app.pump(6000);
    check("connected again", conns == 3);
    rssi = 0;
    app.pump(1200);
    rssi = -50;
    app.pump(1500);
    check("new one after a Wi-Fi dropout", conns == 4);
    puts("== Conversation begins while connecting");
    p->open();
    p->close();
    app.pump(20);
    WebSocket::onConnect = [oc](WebSocket* w, const string& u) {
        conns++;
        vTaskDelay(600);
        return oc(w, u);
    };
    conns = 0;
    for (int i = 0; i < 400 && !conns; i++) app.pump(10);
    clear();
    p->open();
    app.st = Listening;
    p->listen();
    for (int i = 0; i < 20; i++) {
        mic();
        vTaskDelay(20);
    }
    app.pump(800);
    {
        std::lock_guard l(sm);
        bool ok =
            conns == 1 && sent.size() == 22 && sent[0] == "session.update" && sent[1] == "input_audio_buffer.clear";
        printf("   %d %zu\n", conns.load(), sent.size());
        check("the same connection, nothing lost", ok && p->isOpen());
    }
    WebSocket::onConnect = [oc](WebSocket* w, const string& u) {
        conns++;
        return oc(w, u);
    };
    p->close();
    app.pump(3000);
    puts("== Dead connection");
    conns = 0;
    clear();
    {
        auto os2          = WebSocket::onSend;
        WebSocket::onSend = [](WebSocket*, const string&) {};
        p->open();
        app.st = Listening;
        p->listen();
        app.pump(3000);
        WebSocket::onSend = os2;
        for (int i = 0; i < 100; i++) {
            mic();
            app.pump(20);
        }
        check("replaced, the conversation stays", conns == 1 && p->isOpen() &&
                                                      count("session.update") == 1 &&
                                                      count("input_audio_buffer.append") > 10 && closed == 3);
        printf("   %d closed %d\n", conns.load(), closed.load());
    }
    p->close();
    app.pump(20);
    puts("== Wrong key, ahead");
    WebSocket::onConnect = [](WebSocket*, const string&) {
        conns++;
        return false;
    };
    conns = 0;
    clear();
    app.pump(8000);
    check("silent and at growing intervals", conns == 2 && saw("FAILED") == 0);
    p->open();
    app.pump(100);
    check("reported in the conversation", saw("lehnt den") == 1 && !p->isOpen());
    WebSocket::onConnect = oc;
    delete p;
    app.pump(20);

    puts("== Web search");
    static std::atomic<int> asked{0}, wait_{100};
    static string body_;
    auto call = [](const char* id) {
        srv(string(
                R"({"type":"response.function_call_arguments.done","name":"look_up","arguments":"{\"question\":\"Wetter morgen in Beispielstadt?\"}","call_id":")") +
            id + "\"}");
    };
    web = [](const string& u, const string& b, const HttpHeaders&) {
        HttpReply r;
        if (u.find("/v1/responses") == string::npos) return r;
        body_ = b;
        asked++;
        for (int i = 0; i < wait_; i += 10) vTaskDelay(10);
        r.status = 200;
        r.body =
            R"({"status":"completed","error":null,"output":[{"type":"reasoning"},{"type":"web_search_call","status":"completed"},{"type":"message","phase":"commentary","content":[{"type":"output_text","text":"Moment"}]},{"type":"message","content":[{"type":"output_text","text":"Es wird **sonnig**, 5 Grad ([wetter.example](https://wetter.example/a?b=1)).","annotations":[]}]}]})";
        return r;
    };
    WebSocket::onConnect = oc;
    clear();
    make();
    begin();
    {
        JsonDocument d;
        auto run = [&](const char* id, bool talk) {
            clear();
            srv(R"({"type":"input_audio_buffer.committed"})");
            srv(R"({"type":"response.created"})");
            if (talk) delta(360, "s0");
            call(id);
            srv(R"({"type":"response.done","response":{"status":"completed"}})");
        };
        auto say = [&](const char* text) {
            srv(R"({"type":"response.created"})");
            delta(120, "a0");
            srv(string(R"({"type":"response.output_audio_transcript.delta","delta":")") + text + "\"}");
            srv(R"({"type":"response.done","response":{"status":"completed"}})");
            app.pump(200);
        };
        clear();
        srv(R"({"type":"input_audio_buffer.committed"})");
        say("Spannende Frage, ich schaue kurz nach.");
        check("only announced: asked to do it, the microphone stays off",
              count("response.create") == 1 && last("response.create")["response"]["tool_choice"] == "required" &&
                  count("input_audio_buffer.clear") == 0 && app.st == Speaking);
        say("Ich schaue jetzt wirklich nach.");
        check("only once", count("response.create") == 1 && app.st == Listening);
        clear();
        srv(R"({"type":"input_audio_buffer.committed"})");
        say("Beispielstadt ist größer.");
        check("an ordinary answer is not affected", count("response.create") == 0 && app.st == Listening);
        run("q1", false);
        app.pump(50);
        check("search is running, no answer yet", asked == 1 && count("response.create") == 0 &&
                                                      count("conversation.item.create") == 0 &&
                                                      saw("suche im Internet") + saw("Searching the") == 1);
        app.pump(200);
        deserializeJson(d, body_);
        string out = last("conversation.item.create")["item"]["output"] | "";
        printf("   %s\n   %s\n", body_.c_str(), out.c_str());
        check("result without address and preamble",
              out.find("Es wird sonnig, 5 Grad (wetter.example).") != string::npos &&
                  out.find("http") == string::npos && out.find("Moment") == string::npos);
        check("request", d["model"] == "gpt-6-luna" && d["store"] == false && d["tools"][0]["type"] == "web_search" &&
                             d["reasoning"]["effort"] == "low");
        {
            auto rc   = last("response.create");
            bool home = false, look = false;
            for (JsonVariant t : rc["response"]["tools"].as<JsonArray>()) {
                home |= t["name"] == "control_device";
                look |= t["name"] == "look_up";
            }
            check("no home control afterwards", count("response.create") == 1 && look && !home);
        }
        srv(R"({"type":"response.created"})");
        delta(600, "s1");
        srv(R"({"type":"response.done","response":{"status":"completed"}})");
        app.pump(300);
        check("answer spoken, listens", frames == 10 && app.st == Listening);
        run("q2", true);
        app.pump(150);
        check("announces it and keeps speaking", app.st == Speaking && frames == 6);
        app.pump(150);
        check("exactly one answer", count("response.create") == 1);
        srv(R"({"type":"response.created"})");
        delta(600, "s2");
        srv(R"({"type":"response.done","response":{"status":"completed"}})");
        app.pump(300);
        check("goes on speaking", frames == 16 && app.st == Listening);
        wait_ = 600;
        run("q4", false);
        app.pump(50);
        p->close();
        app.pump(30);
        wait_ = 50;
        clear();
        check("new conversation immediately", begin());
        app.pump(800);
        check("the old result does not interfere",
              count("conversation.item.create") == 0 && count("response.create") == 0);
        clear();
        srv(R"({"type":"input_audio_buffer.committed"})");
        srv(R"({"type":"response.created"})");
        call("a");
        call("b");
        srv(R"({"type":"response.done","response":{"status":"completed"}})");
        app.pump(300);
        check("two searches, one answer", count("conversation.item.create") == 2 && count("response.create") == 1);
        for (int i = 0; i < 2; i++) {
            srv(R"({"type":"response.created"})");
            call("c");
            srv(R"({"type":"response.done","response":{"status":"completed"}})");
            app.pump(200);
        }
        check("at most three per user turn",
              string(last("conversation.item.create")["item"]["output"] | "").find("No more") != string::npos &&
                  count("response.create") == 3);
        auto good = web;
        web       = [](auto&, auto&, auto&) {
            HttpReply r;
            r.status = 404;
            r.body   = R"({"error":{"message":"no","code":"model_not_found"}})";
            return r;
        };
        run("e", false);
        app.pump(100);
        check("error is explained",
              string(last("conversation.item.create")["item"]["output"] | "").find("no access") != string::npos);
        wait_ = 300;
        web   = good;
        run("z", false);
        app.pump(30);
        delete p;
        app.pump(500);
        check("end during the search", true);
        cfg.openaiSearch = "";
        make();
        clear();
        begin();
        check("switched off",
              last("session.update")["session"]["tools"].size() == 7 &&
                  string(last("session.update")["session"]["instructions"] | "").find("look_up") == string::npos);
        delete p;
        app.pump(20);
    }
    check("shortened at a character",
          speakable("aä", 2) == "a" && speakable("# T\nC# [x] (y) [n](http://a)", 99) == " T\nC# [x] (y) n");
    puts("== Touch confirmation and foreign text");
    cfg.openaiSearch = "gpt-6-luna";
    make();
    clear();
    begin();
    {
        auto use = [](const char* name, const char* args, const char* id) {
            JsonDocument d;
            d["type"]      = "response.function_call_arguments.done";
            d["name"]      = name;
            d["arguments"] = args;
            d["call_id"]   = id;
            string t;
            serializeJson(d, t);
            srv(t);
        };
        auto turn = [&](std::function<void()> calls, bool user = true) {
            clear();
            if (user) srv(R"({"type":"input_audio_buffer.committed"})");
            srv(R"({"type":"response.created"})");
            calls();
            srv(R"({"type":"response.done","response":{"status":"completed"}})");
            app.pump(400);
        };
        auto output  = [&] { return string(last("conversation.item.create")["item"]["output"] | ""); };
        auto offered = [&](const char* n) {
            auto d = last("response.create");
            if (d["response"]["tools"].isNull()) return true;
            for (JsonVariant t : d["response"]["tools"].as<JsonArray>())
                if (t["name"] == n) return true;
            return false;
        };
        const char* gate = R"({"entity":"cover.gate","action":"on"})";
        homeAnswer       = "The user declined";
        turn([&] { use("control_device", gate, "g1"); });
        check("declined, nothing runs",
              homeAsked == "cover.gate/on" && toolCalls.empty() && output() == "The user declined");
        homeAnswer = "";
        turn([&] { use("control_device", gate, "g2"); });
        check("confirmed, runs once", toolCalls.size() == 1 && toolCalls[0] == "control_device");
        homeAsked = "";
        turn([&] { use("get_messages", "{}", "m1"); });
        check("messages are read, no switching afterwards", toolCalls.size() == 1 && !offered("control_device") &&
                                                                !offered("create_reminder") &&
                                                                offered("get_printer_status"));
        turn(
            [&] {
                use("control_device", gate, "g3");
                use("create_reminder", "{}", "r1");
            },
            false);
        check("refused even if the model calls it",
              toolCalls.empty() && homeAsked == "" && output().find("Refused") == 0);
        turn([&] { use("control_device", gate, "g4"); });
        check("the next thing the user says may switch again", toolCalls.size() == 1 && offered("control_device"));
    }
    clear();
    closed       = 0;
    cfg.aiListen = 5;
    p->close();
    app.pump(20);
    delete p;
    make();
    begin();
    closed = 0;
    srv(R"({"type":"input_audio_buffer.committed"})");
    srv(R"({"type":"response.created"})");
    delta(120, "t1");
    srv(R"({"type":"response.done","response":{"status":"completed"}})");
    app.pump(200);
    {
        check("listens after the answer", app.st == Listening);
        int64_t t0 = esp_timer_get_time();
        app.pump(3500);
        check("still listening after 3.5 s", closed == 0);
        while (!closed && esp_timer_get_time() - t0 < 8000000) app.pump(20);
        double s = (esp_timer_get_time() - t0) / 1e6;
        printf("   ended after %.1f s\n", s);
        check("listening ends after about 5 s", closed == 1 && s > 4.5 && s < 6);
    }
    {  // The next answer begins just when the microphone is to open again
        app.st       = Idle;
        cfg.aiListen = 2;
        delete p;
        make();
        clear();
        begin();
        closed = 0;
        srv(R"({"type":"input_audio_buffer.committed"})");
        srv(R"({"type":"response.created"})");
        delta(600, "l1");
        for (int i = 0; i < 100 && !saw("begins"); i++) app.pump(10);
        p->listen();
        app.pump(4000);
        check("the time for listening does not run during an answer", closed == 0 && app.st == Speaking);
        srv(R"({"type":"response.done","response":{"status":"completed"}})");
        app.pump(1000);
        check("only after it", closed == 0 && app.st == Listening);
        app.pump(2500);
        check("then it ends the conversation", closed == 1 && app.st == Idle);
    }
    {  // The microphone does not get through: that is not silence
        auto normal    = WebSocket::onSend;
        app.st         = Idle;
        rssi           = -44;
        cfg.aiListen   = 2;
        delete p;
        make();
        clear();
        for (int i = 0; i < 300 && count("session.update") == 0; i++) app.pump(10);
        app.pump(100);
        check("connected ahead", count("session.update") == 1);
        std::atomic<bool> dead{true};
        WebSocket* silentOne = ws;
        WebSocket::onSend    = [&](WebSocket* w, const string& s) {
            if (!(dead && w == silentOne)) normal(w, s);
        };
        clear();
        closed = 0;
        p->open();
        app.st = Listening;
        p->listen();
        for (int i = 0; i < 35; i++) {
            mic();
            app.pump(100);
        }
        check("does not hang up while the connection is unconfirmed", closed == 0);
        for (int i = 0; i < 200 && count("session.update") == 0; i++) app.pump(10);
        app.pump(200);
        check("new connection with the recording so far",
              closed == 0 && count("session.update") == 1 && count("input_audio_buffer.append") >= 35);
        dead = false;
        // A single send that takes longer than the set time
        std::atomic<bool> slow{true};
        WebSocket::onSend = [&](WebSocket* w, const string& s) {
            if (slow.exchange(false)) vTaskDelay(3500);
            normal(w, s);
        };
        mic();
        app.pump(1000);
        check("does not hang up while sending stalls", closed == 0);
        app.pump(2500);
        check("but does afterwards", closed == 1);
        WebSocket::onSend = normal;
        rssi              = 0;
    }
    delete p;
    app.pump(20);
    {
        Config c;
        c.openaiModel  = "gpt-realtime-2";
        c.openaiSearch = "alt";
        validModels(c);
        check("discontinued models replaced", c.openaiModel == "gpt-realtime-2.1" && c.openaiSearch == "gpt-6-luna");
        c.openaiSearch = "";
        c.openaiModel  = "x";
        validModels(c);
        check("off stays off", c.openaiSearch.empty() && c.openaiModel == "gpt-realtime-2.1-mini");
    }

    printf("%d failed\n", bad);
    return bad;
}
