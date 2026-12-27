// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// The stock of the playback and the sound files of the firmware
#include "audio/level.h"
#include "audio/ogg.h"
#include "audio/playback.h"
#include "device/idle_timer.h"
#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <thread>

static int bad;
static void check(const std::string& name, bool ok)
{
    std::cout << (ok ? "ok     " : "FAILED ") << name << "\n";
    bad += !ok;
}
static void rest() { std::this_thread::sleep_for(std::chrono::milliseconds(50)); }

int main(int, char** args)
{
    std::atomic<int> silences{0};
    Playback p(2, [&] { silences++; });
    check("silent at first", p.silent());
    p.clear();
    check("nothing to report", silences == 0);
    p.add({.pcm = {1}});
    p.add({.pcm = {2}});
    std::atomic<int> result{-1};
    std::thread waiting([&] { result = p.add({.pcm = {3}}); });
    rest();
    check("waits while the stock is full", result == -1);
    check("in order", p.next().pcm[0] == 1);
    waiting.join();
    check("goes on afterwards", result == 1);
    p.played();
    check("there is more", silences == 0 && !p.silent());
    p.next();
    p.add({.pcm = {4}});
    waiting = std::thread([&] { result = p.add({.pcm = {5}}); });
    rest();
    p.clear();
    waiting.join();
    check("clearing releases and discards", result == 0 && p.cancelled() && !p.silent() && silences == 0);
    p.played();
    check("reported once", silences == 1 && p.silent());
    p.addNow({.volume = 30, .file = "x"});
    p.clear();
    check("discarded before it was played", silences == 2 && p.silent());

    int files = 0;
    for (const auto& entry : std::filesystem::directory_iterator(args[1])) {
        std::ifstream in(entry.path(), std::ios::binary);
        const std::string data(std::istreambuf_iterator<char>(in), {});
        const auto packets = oggPackets(data);
        bool ok = packets.size() > 3 && packets[0].starts_with("OpusHead") && packets[1].starts_with("OpusTags");
        ok      = ok && opusPreSkip(packets[0]) > 0 && opusPreSkip(packets[0]) < 5000;
        // Damaged files must not crash
        for (size_t cut = 0; cut < data.size(); cut += 97) oggPackets(std::string_view(data).substr(0, cut));
        check(entry.path().filename().string(), ok);
        files++;
    }
    check("all sounds", files == 7);

    std::string log;
    IdleTimer t;
    t.onSleep = [&](bool on) { log += on ? "s" : "w"; };
    t.onEnd   = [&] { log += "e"; };
    t.set(3, 5);
    for (int i = 0; i < 4; i++) t.tick(true);
    check("falls asleep", log == "s");
    t.wake();
    t.wake();
    for (int i = 0; i < 2; i++) t.tick(true);
    t.tick(false);
    check("wakes up once and starts again", log == "sw");
    for (int i = 0; i < 6; i++) t.tick(true);
    check("switches off", log == "swsee");
    t.tick(false);
    log.clear();
    t.set(3, 0);
    for (int i = 0; i < 100; i++) t.tick(true);
    check("never", log == "s");

    Level level;
    check("no sound", level.decibels() == -96 && level.clipped() == 0);
    const int16_t half[] = {16384, -16384}, full[] = {32767, -32768};
    level.add(half, 2);
    check("half the range is 6 dB less", std::abs(level.decibels() + 6) < 0.1 && level.clipped() == 0);
    level.add(full, 2);
    check("clipping", level.clipped() == 50 && level.decibels() < -1);
    std::cout << bad << " failed\n";
    return bad;
}
