// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// secrets, config and wlan_store against an imitation of NVS
#include "core/config.h"
#include "core/entity_codec.h"
#include "core/pbkdf2.h"
#include "core/secrets.h"
#include "device/wlan_store.h"
#include "idf.h"
#include <cstdio>
#include <cstdlib>
#include <unistd.h>
#include <sys/wait.h>
void moonrakerReconfigure()
{
}
void homeReconfigure()
{
}
int errors = 0;
namespace leds {
void error(uint32_t)
{
    errors++;
}
}  // namespace leds
static int bad = 0;
static void check(const char* n, bool ok)
{
    printf("%s %s\n", ok ? "ok    " : "FAILED", n);
    bad += !ok;
}
static bool plain(const std::string& t)
{
    for (auto& [k, v] : nvsData)
        if (v.find(t) != std::string::npos || k.find(t) != std::string::npos) return true;
    return false;
}
static std::string hex(const Digest& d)
{
    std::string s;
    char b[3];
    for (auto c : d) {
        sprintf(b, "%02x", c);
        s += b;
    }
    return s;
}
static void str(const char* k, const char* v)
{
    nvsData[k] = std::string(v) + '\0';
}
static void i32(const char* k, int32_t v)
{
    nvsData[k] = std::string((char*)&v, 4);
}
using namespace secrets;
int main(int argc, char** argv)
{
    // for check_hashes.py
    if (argc == 5) {
        printf("%s\n", hex(pbkdf2(argv[2], argv[3], atoi(argv[4]))).c_str());
        return 0;
    }
    if (argc == 3) {
        printf("%s\n", hex(sha256(argv[2])).c_str());
        return 0;
    }
    // Data of version 1.0
    str("tara/pr_host", "192.168.1.55");
    i32("tara/pr_port", 7126);
    str("tara/ha_url", "http://ha.example:8123");
    str("tara/ha_devices", "[[\"light.geheimflur\",\"Flur\"]]");
    str("tara/oa_voice", "cedar");
    nvsData["tara/oa_key"] = "altversiegelt";
    i32("tara/dim", 33);
    str("wifi/ssid", "Heimnetz");
    str("wifi/password", "wlangeheim");
    nvsData["wifi/channel"] = "\6";
    str("wifi/ssid1", "Zweit");
    str("wifi/password1", "zweitgeheim");
    i32("wifi/sleep", 1);
    str("mqtt/password", "mq");
    str("nvs.net80211/sta.ssid", "Heimnetz");
    i32("servo/zero_pos_1", 460);
    configLoad();
    check("before the phrase: open values are there, protected ones are not",
          configGet().dim == 33 && configGet().printerHost.empty());
    begin();
    check("new", state() == State::New);
    check("save nothing without a phrase", !save("x", "y") && !configUpdate([](Config& c) {
              c.openaiKey = "sk-geheim";
              c.dim       = 40;
          }) && configGet().openaiKey.empty() &&
                                               configGet().dim == 40 && !plain("sk-geheim") && errors == 1);
    check("too short", !create("kurz", true) && state() == State::New);
    nvsFail = 1;
    check("NVS full while creating", !create("Mein Phrase 1", true) && state() == State::New);
    nvsFail = 0;
    check("create", create("Mein Phrase 1", true) && state() == State::Open && asks());
    nvsFail = 1;
    errors  = 0;
    configLoad();
    wlanStoreBegin();
    check("after a storage error the old data stays", errors == 2 && plain("192.168.1.55") && plain("wlangeheim"));
    nvsFail = 0;
    configLoad();
    wlanStoreBegin();
    Config c = configGet();
    check("old data taken over", c.printerHost == "192.168.1.55" && c.printerPort == 7126 &&
                                     c.haUrl == "http://ha.example:8123" &&
                                     c.haDevices == std::vector<std::string>{"light.geheimflur"} &&
                                     c.openaiVoice == "cedar" && c.openaiKey.empty() && c.dim == 40);
    check("Wi-Fi networks taken over", wlanSaved().size() == 2 && wlanSaved()[0].password == "wlangeheim");
    bool leak = false;
    for (auto t : {"192.168", "ha.example", "geheim", "Heimnetz", "Zweit", "altversiegelt", "mqtt", "cedar"})
        if (plain(t)) {
            leak = true;
            printf("  in the open: %s\n", t);
        }
    check("nothing left in the open", !leak);
    check("foreign entries untouched",
          nvsData.count("servo/zero_pos_1") && nvsData.count("wifi/sleep") && nvsData.count("tara/dim"));
    {
        auto snap = nvsData;
        i32("tara/base_yaw", 99999);
        i32("tara/base_pitch", -5);
        i32("tara/note_poll", 3);
        configLoad();
        check("base position limited", configGet().baseYaw <= 1280 && configGet().basePitch >= 50);
        nvsData = snap;
        configLoad();
    }
    {
        auto snap = nvsData;
        configLoad();
        check("the assistant neither dims nor turns off by default", !configGet().dims(APP_AI) && !configGet().turnsOff(APP_AI) && configGet().dims(APP_NOTES));
        i32("tara/ai_dim", 90);
        i32("tara/ai_off", -1);
        configLoad();
        check("a time of the assistant from 1.19.0 becomes its switch", configGet().dims(APP_AI) && !configGet().turnsOff(APP_AI));
        i32("tara/no_dim", 1);
        configLoad();
        check("then the switch counts", !configGet().dims(APP_AI));
        nvsData = snap;
        configLoad();
    }
    check("save the messages", configUpdate([](Config& c) {
                                   c.noteKey     = "nk-geheim";
                                   c.noteTone    = false;
                                   c.noteBySender = true;
                                   c.noteMove    = true;
                                   c.baseYaw     = -300;
                                   c.basePitch   = 420;
                                   c.baseInMenu  = true;
                                   c.noDim       = 1 << APP_HOME;
                                   c.noOff       = 0;
                                   c.toBase      = 1 << APP_PRINTER;
                                   c.noteReceive = true;
                                   c.aiLanguage  = 3;
                                   c.wakeWord    = 2;
                                   c.idleMotion  = 0;
                                   c.aiListen    = 12;
                                   c.micSwitch   = MIC_BY_DISPLAY;
                               }) &&
                                   !plain("geheim"));
    configLoad();
    check("messages after a reboot",
          configGet().noteKey == "nk-geheim" && !configGet().noteTone && configGet().noteBySender &&
              configGet().noteLeds && configGet().noteMove && configGet().baseYaw == -300 &&
              configGet().basePitch == 420 && configGet().baseInMenu && configGet().noDim == 1 << APP_HOME && configGet().dims(APP_AI) &&
              configGet().noOff == 0 && configGet().toBase == 1 << APP_PRINTER && configGet().goesToBase(APP_NOTES) && !nvsData.count("tara/note_poll") && configGet().noteReceive &&
              configGet().aiLanguage == 3 && configGet().wakeWord == 2 && configGet().idleMotion == 0 &&
              configGet().aiListen == 12 && configGet().micSwitch == MIC_BY_DISPLAY);
    {
        nvsFail = 1;
        check("storage full, receiving stays as it was", !configUpdate([](Config& c) {
                  c.noteKey     = "neu";
                  c.noteReceive = false;
              }) && configGet().noteKey == "nk-geheim" && configGet().noteReceive);
        nvsFail = 0;
        configLoad();
    }
    check("save", configUpdate([](Config& c) {
                      c.openaiKey  = "sk-geheim";
                      c.haToken    = "ha-geheim";
                      c.printerKey = "pr-geheim";
                      c.printerChoice = R"({"l":"led geheim"})";
                      c.dark       = false;
                  }) &&
                      !plain("geheim"));
    {
        auto old = nvsData["tara-safe/wifi"];
        wlanRemember("Drittnetz", "drittgeheim");
        usleep(200000);
        check("save a Wi-Fi network", nvsData["tara-safe/wifi"] != old && !plain("dritt") && !plain("Dritt"));
        check("the chosen one comes first", wlanSaved().size() == 3 && wlanSaved()[0].ssid == "Drittnetz");
        for (int i = 0; i < 12; i++) wlanRemember("Netz" + std::to_string(i), "x");
        wlanRemember("Netz5", "neu");
        check("at most ten, none twice", wlanSaved().size() == 10 && wlanSaved()[0] == SavedNetwork{"Netz5", "neu"} &&
                                             wlanSaved()[1].ssid == "Netz11" && wlanSaved()[9].ssid == "Netz2");
        usleep(200000);
    }
    auto before = nvsData;
    save("t", "gleich");
    auto a = nvsData["tara-safe/t"];
    save("t", "gleich");
    check("different every time", a != nvsData["tara-safe/t"]);
    std::string t          = "alt";
    nvsData["tara-safe/u"] = a;
    check("swapped entry refused", load("u", t) == Load::Unreadable && t == "alt");
    a[20] ^= 1;
    nvsData["tara-safe/t"] = a;
    check("changed entry refused", load("t", t) == Load::Unreadable);
    check("missing", load("nix", t) == Load::Missing);
    nvsData = before;
    {
        std::vector<std::string> many;
        for (int i = 0; i < 200; i++) many.push_back("binary_sensor.fenster_" + std::to_string(i * 7919) + "_xyz");
        bool same = true;
        for (size_t n = 0; n <= many.size(); n++) {
            std::vector<std::string> p(many.begin(), many.begin() + n);
            same &= unpackEntities(packEntities(p)) == p;
        }
        check("pack the devices", same);
        check("broken storage", unpackEntities("").empty() && unpackEntities("\x02zz").empty() &&
                                    unpackEntities(std::string("\x01\xff\xff\xff\xff", 5)).empty());
        check("IDs", validEntity("light.a_1") && !validEntity("light.A") && !validEntity("light.") &&
                         !validEntity(".x") && !validEntity("light") && !validEntity("light.a\n"));
        check("many devices",
              configUpdate([&](Config& c) { c.haDevices = many; }) && configGet().haDevices.size() == HA_MAX_DEVICES);
        configLoad();
        check("devices after a reboot",
              configGet().haDevices.size() == HA_MAX_DEVICES && configGet().haDevices[71] == many[71]);
        configUpdate([&](Config& c) { c.haDevices = {"light.x"}; });
        configLoad();
        check("fewer devices", configGet().haDevices == std::vector<std::string>{"light.x"});
        configUpdate([&](Config& c) { c.haDevices = many; });
        {
            auto a = nvsData;
            configUpdate([&](Config& c) { std::swap(c.haDevices[30], c.haDevices[31]); });
            int d = 0;
            for (auto& [k, v] : nvsData) d += a[k] != v;
            check("only one part rewritten", d == 1);
        }
        auto snap = nvsData;
        nvsFail   = 1;
        check("storage full keeps the devices", !configUpdate([](Config& c) {
                  c.haDevices.clear();
                  c.printerHost = "x";
              }) && configGet().haDevices.size() == HA_MAX_DEVICES &&
                                                    configGet().printerHost != "x");
        nvsFail = 0;
        nvsData = snap;
        configLoad();
        check("pages for Home Assistant", configUpdate([](Config& c) { c.haPages = R"([["geheim",1,72],0])"; }) && !plain("geheim"));
        nvsFail = 1;
        check("storage full keeps devices and pages together", !configUpdate([](Config& c) {
                  c.haDevices.pop_back();
                  c.haPages = "[0]";
              }) && configGet().haDevices.size() == HA_MAX_DEVICES && configGet().haPages == R"([["geheim",1,72],0])");
        nvsFail = 0;
        configLoad();
        check("pages after a reboot", configGet().haPages == R"([["geheim",1,72],0])");
        nvsData = snap;
        configLoad();
        // Version 1.2: devices in the settings
        std::string t2;
        load("config", t2);
        check("devices no longer in config", t2.find("ha_devices") == std::string::npos);
        t2.insert(1, "\"ha_devices\":\"[[\\\"light.alt\\\",\\\"Alt\\\"],[\\\"switch.b\\\",\\\"\\\"]]\",");
        save("config", t2);
        for (int i = 0; i < 4; i++) nvsData.erase("tara-safe/devices" + std::to_string(i));
        auto v12 = nvsData;
        configLoad();
        check("taken over from 1.2", configGet().haDevices == std::vector<std::string>{"light.alt", "switch.b"} &&
                                         nvsData.count("tara-safe/devices0") && !nvsData.count("tara-safe/devices1"));
        configUpdate([](Config& c) { c.printerPort = 99; });
        configLoad();
        check("stays after another change", configGet().haDevices.size() == 2 && configGet().printerPort == 99);
        nvsData = v12;
        nvsFail = 1;
        configLoad();
        nvsFail = 0;
        check("taken over only later",
              configGet().haDevices.size() == 2 && configUpdate([](Config& c) { c.printerPort = 98; }));
        configLoad();
        check("nothing lost", configGet().haDevices.size() == 2 && configGet().printerPort == 98);
        nvsData = before;
        configLoad();
    }
    // Reboots in processes of their own, so that static values are fresh
    auto child = [&](const char* n, auto f) {
        fflush(stdout);
        if (!fork()) {
            exit(f() ? 0 : 1);
        }
        int s;
        wait(&s);
        check(n, s == 0);
    };
    (void)child;
    // unlock
    check("wrong phrase", !unlock("Mein Phrase 2"));
    check("right phrase", unlock("Mein Phrase 1"));
    configLoad();
    check("choice for the printer", configGet().printerChoice == R"({"l":"led geheim"})");
    check("readable afterwards", configGet().openaiKey == "sk-geheim" && !configGet().dark);
    std::string wrap = nvsData["tara-key/wrap"];
    uint32_t rounds;
    memcpy(&rounds, wrap.data() + 1, 4);
    printf("  %u rounds\n", rounds);
    check("change the phrase", !changePhrase("falsch falsch", "Neue Phrase 7") && nvsData["tara-key/wrap"] == wrap &&
                                   changePhrase("Mein Phrase 1", "Neue Phrase 7") &&
                                   nvsData["tara-key/wrap"].substr(5, 16) != wrap.substr(5, 16));
    check("the old one is no longer valid", !unlock("Mein Phrase 1") && unlock("Neue Phrase 7"));
    configLoad();
    check("data stays", configGet().haToken == "ha-geheim");
    // Handover during a reboot
    shutdownHandler();
    resetReason = ESP_RST_SW;
    begin();
    check("reboot without a question", state() == State::Open);
    begin();
    check("the handover is only valid once", state() == State::Locked);
    check("saves nothing while locked", !save("x", "y") && !askAlways());
    check("reads nothing while locked", load("config", t) == Load::Unreadable);
    unlock("Neue Phrase 7");
    shutdownHandler();
    resetReason = ESP_RST_POWERON;
    begin();
    check("locked after switching on", state() == State::Locked);
    unlock("Neue Phrase 7");
    check("automatic on", !askNever("falsch falsch") && asks() && askNever("Neue Phrase 7") && !asks());
    begin();
    configLoad();
    check("unlocks itself", state() == State::Open && configGet().openaiKey == "sk-geheim");
    check("ask again", askAlways() && !nvsData.count("tara-key/auto"));
    begin();
    check("locked", state() == State::Locked);
    check("erase everything", reset() && state() == State::New);
    configLoad();
    check("empty", configGet().openaiKey.empty() && !nvsData.count("tara-safe/config") && configGet().dim == 40);
    check("create anew, automatic", create("Dritte Phrase", false) && !asks());
    begin();
    check("open", state() == State::Open);
    printf("%d failed\n", bad);
    return bad;
}
