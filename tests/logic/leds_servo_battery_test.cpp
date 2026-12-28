// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// Colors of the LEDs, battery warning and protection of the servos
#include "device/card_layout.h"
#include "leds_logic.h"
#include "servo_guard.h"
#include "servo_zero.h"
#include <cstdio>
static int bad;
static void ck(const char* n, bool o)
{
    printf("%s %s\n", o ? "ok    " : "FAILED", n);
    bad += !o;
}
int main()
{
    LedState s;
    auto p = [&](uint32_t n, uint32_t t = 0) { return ledPicture(s, n, t, 12).color; };
    ck("off", p(5000) == 0);
    s.progress = 5;
    ck("progress", ledPicture(s, 5000, 0, 12) == LedPicture{LED_WHITE, 5});
    s.wake = true;
    ck("waking yellow", p(5000) == LED_YELLOW);
    s.recordedAt = 5000;
    ck("microphone green", p(5200) == LED_GREEN);
    ck("microphone off", p(5300) == LED_YELLOW);
    s.playedAt = 5000;
    ck("speaker before microphone", p(5200) == LED_BLUE);
    s.errorAt = 5000;
    s.errorMs = 60000;
    ck("error before everything", p(5200) == LED_RED);
    ck("an old touch does not count", p(5500, 5300) == LED_RED);
    ck("a touch clears the error", p(8000, 7000) == LED_YELLOW);
    ck("the error expires", p(65000) == LED_YELLOW);
    s.errorMs = 0;
    ck("error until a touch", p(900000) == LED_RED);
    s           = {};
    s.messageAt = 1000;
    ck("message violet", p(500000) == LED_VIOLET);
    s.wake = true;
    ck("message before wake word", p(500000) == LED_VIOLET);
    ck("message read", p(500000, 400000) == LED_YELLOW);
    s.recordedAt = 500000;
    ck("microphone before message", p(500100) == LED_GREEN);
    s             = {};
    s.printPaused = true;
    s.progress    = 4;
    ck("pause yellow, also after a touch", p(9000, 8000) == LED_YELLOW);
    s.printDone = true;
    s.messageAt = 1000;
    ck("finished stays green", p(900000, 800000) == LED_GREEN && p(1500) == LED_GREEN);
    s.wake      = true;
    s.messageAt = 0;
    ck("wake word before finished", p(9000) == LED_YELLOW);
    s.wake       = false;
    s.recordedAt = 9000;
    ck("microphone", p(9100) == LED_GREEN);
    s.errorAt = 9000;
    s.errorMs = 0;
    ck("error before finished", p(9100) == LED_RED);
    s           = {};
    s.unread    = true;
    s.messageAt = 100;
    s.progress  = 3;
    {
        uint32_t lo = ~0u, hi = 0;
        int ch     = 0;
        uint32_t b = 0;
        for (uint32_t t = 5000; t < 9800; t += 50) {
            auto c     = p(t, 4000);
            uint32_t v = c & 255;
            lo         = v < lo ? v : lo;
            hi         = v > hi ? v : hi;
            ch += c != b;
            b = c;
            if ((c >> 16) >= v) lo = 0;
        }
        printf("  pulse %u..%u, %d changes in 4.8 s\n", lo, hi, ch);
        ck("pulsates, never off", lo == 16 && hi == 96 && ch <= 42);
    }
    s.printPaused = true;
    ck("pause before pulse", p(9000) == LED_YELLOW);
    s.printDone = true;
    ck("finished before pulse", p(9000) == LED_GREEN);
    s           = {};
    s.battery   = BatteryAlert::Low;
    s.printDone = s.unread = s.wake = true;
    {
        bool ok = true;
        for (uint32_t t = 5000; t < 9800; t += 50) {
            auto c = p(t);
            ok &= (c >> 16) >= 16 && (c >> 8 & 255) > 0 && (c >> 16) > 2 * (c >> 8 & 255) && !(c & 255);
        }
        ck("battery orange before the rest", ok);
    }
    s.battery = BatteryAlert::Critical;
    {
        bool ok = true;
        for (uint32_t t = 5000; t < 9800; t += 50) {
            auto c = p(t);
            ok &= (c >> 16) >= 16 && !(c & 0xffff);
        }
        ck("battery red", ok);
    }
    s.recordedAt = 5000;
    ck("microphone before battery", p(5100) == LED_GREEN);
    s.playedAt = 5000;
    ck("sound before battery", p(5100) == LED_BLUE);
    {
        BatteryWatch w;
        using A = BatteryAlert;
        ck("20 is still fine", w.update(20, true) == A::None);
        ck("19 orange", w.update(19, true) == A::Low && !w.toneDue(1));
        ck("fluctuates", w.update(21, true) == A::Low && w.update(22, true) == A::None);
        ck("10 orange", w.update(10, true) == A::Low);
        ck("9 red and tone", w.update(9, true) == A::Critical && w.toneDue(1));
        w.toned(1);
        ck("every 2 minutes", !w.toneDue(120000) && w.toneDue(120001));
        ck("cable", w.update(5, false) == A::None && !w.toneDue(999999));
        ck("off again, no permanent tone", w.update(5, true) == A::Critical && !w.toneDue(5000));
        BatteryWatch v;
        ck("cable connected at the start", v.update(3, false) == A::None);
    }
    s          = {};
    s.playedAt = 0xFFFFFF00u;
    ck("counter overflow", p(20) == LED_BLUE);
    {
        using namespace servo_zero;
        ck("zero positions of the factory", known(471, 633, NONE));
        ck("nothing stored", !known(-1, -1, NONE) && !known(-1, 633, NONE) && !known(471, -1, DONE) && !known(471, 1001, DONE));
        ck("typical values written after erasing the flash", !known(YAW, PITCH, NONE));
        ck("typical values from a calibration", known(YAW, PITCH, DONE));
        ck("interrupted calibration", !known(471, 633, HALF));
        ck("usual position", usual(471, 633) && usual(YAW - 48, PITCH + 48) && !usual(YAW, PITCH + 49) && !usual(YAW - 49, PITCH));
        // The display faces up instead of forward: 80 to 90 degrees off, whichever way the raw values count
        ck("display facing up is unusual", !usual(YAW, PITCH + 256) && !usual(YAW, PITCH - 256) && !usual(YAW, PITCH + 288) && !usual(YAW, PITCH - 288));
    }
    using V  = ServoGuard::Verdict;
    auto run = [](int conf, auto f, int n) {
        ServoGuard g(conf);
        for (int i = 0; i < n; i++)
            if (g.check(i * 50, 700, f(i)) != V::Ok) return i * 50;
        return -1;
    };
    ck("normal movement",
       run(2, [](int i) { return ServoSample{500 + i * 8 < 700 ? 500 + i * 8 : 700, 200, 300, 35}; }, 100) == -1);
    int a = run(2, [](int) { return ServoSample{600, 400, 300, 35}; }, 100);
    printf("  blockage after %d ms\n", a);
    ck("blockage with current", a >= 0 && a <= 200);
    int b = run(4, [](int) { return ServoSample{600, 400, 300, 35}; }, 100);
    printf("  rotation after %d ms\n", b);
    ck("rotation needs more", b > a && b <= 300);
    int c = run(2, [](int) { return ServoSample{600, 60, 50, 35}; }, 100);
    ck("stands still without current", c >= 1500 && c <= 1600);
    ck("holding close to the target", run(2, [](int) { return ServoSample{695, 500, 800, 35}; }, 100) == -1);
    ck("inrush current", run(
                             2,
                             [](int i) {
                                 return ServoSample{
                                     500 + (i > 1 ? (i - 1) * 8 : 0) < 700 ? 500 + (i > 1 ? (i - 1) * 8 : 0) : 700,
                                     i < 2 ? 600 : 200, 300, 35};
                             },
                             60) == -1);
    ServoGuard g(2);
    ck("hot", g.check(0, 500, {500, 0, 0, 65}) == V::Hot);
    ck("stays hot", g.check(50, 500, {500, 0, 0, 56}) == V::Hot);
    ck("cooled down", g.check(100, 500, {500, 0, 0, 54}) == V::Ok);

    const card::Sector table = card::partitionTable(104960000, 0);
    ck("card: identifier never empty", card::number32(&table[440]) != 0);
    ck("card: type FAT32", table[450] == 0x0C && table[466] == 0 && table[510] == 0x55 && table[511] == 0xAA);
    ck("card: from 1 MB to the end", card::number32(&table[454]) == 2048 && card::number32(&table[458]) == 104960000 - 2048);
    printf("%d failed\n", bad);
    return bad;
}
