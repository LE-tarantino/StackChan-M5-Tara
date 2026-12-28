// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#include <head_gesture.h>
#include <iostream>
#include <string>
#include <vector>

static int bad;

struct Reading {
    uint8_t strength[3];
    int times = 1;
};

// Plays readings and compares the gestures that follow, P T R F B
static void play(const std::string& name, const std::vector<Reading>& readings, const std::string& expected)
{
    HeadGestureRecognizer recognizer;
    uint32_t now = 1000;
    std::string found;
    auto step = [&](const uint8_t (&strength)[3]) {
        const auto g = recognizer.update(strength, now);
        if (g != HeadPetGesture::None) found += " PTRFB"[static_cast<int>(g)];
        now += HeadGestureRecognizer::PERIOD_MS;
    };
    for (const Reading& r : readings) {
        for (int i = 0; i < r.times; i++) step(r.strength);
    }
    for (int i = 0; i < 5; i++) step({0, 0, 0});
    const bool ok = found == expected;
    std::cout << (ok ? "ok " : "FAILED ") << name << ": " << found << "\n";
    bad += !ok;
}

int main()
{
    play("tap in front", {{{2, 0, 0}}, {{3, 0, 0}, 3}}, "PT");
    play("tap in the middle", {{{0, 3, 0}, 4}}, "PT");
    play("tap at the back", {{{0, 0, 3}, 3}}, "PT");
    play("tap between two areas", {{{1, 0, 0}}, {{2, 1, 0}}, {{3, 3, 0}, 3}}, "PT");
    play("tap with a weak contact", {{{0, 1, 0}, 2}, {{0, 0, 0}}, {{0, 3, 0}, 2}}, "PT");
    play("a very short tap", {{{0, 3, 0}, 2}}, "PT");
    play("two taps", {{{0, 3, 0}, 3}, {{0, 0, 0}, 4}, {{0, 3, 0}, 3}}, "PTPT");
    play("a single reading is a disturbance", {{{0, 1, 0}}}, "PR");
    play("a slow tap", {{{0, 3, 0}, 30}}, "PT");
    play("a resting hand", {{{2, 3, 2}, 60}}, "PR");
    play("stroke to the back", {{{3, 0, 0}, 3}, {{2, 2, 0}, 2}, {{0, 3, 0}, 3}, {{0, 0, 3}, 3}}, "PFR");
    play("stroke to the front", {{{0, 0, 3}, 3}, {{0, 3, 0}, 3}, {{3, 0, 0}, 3}}, "PBR");
    play("quick stroke", {{{3, 0, 0}}, {{0, 3, 0}}, {{0, 0, 3}}}, "PFR");
    play("stroke with a gap", {{{3, 0, 0}, 2}, {{0, 0, 0}}, {{0, 3, 0}, 2}}, "PFR");
    play("stroke with the whole hand", {{{3, 3, 0}, 4}, {{0, 3, 3}, 4}}, "PFR");
    // Touches that nobody made, as the device reported them
    play("weak and short", {{{1, 0, 0}, 2}}, "PR");
    play("weak between two areas", {{{1, 1, 0}}, {{1, 2, 0}}}, "PR");
    play("weak and long", {{{0, 1, 1}, 15}}, "PR");
    play("weak stroke", {{{2, 0, 0}, 10}, {{1, 2, 0}, 20}, {{0, 1, 1}, 20}, {{0, 0, 1}, 15}}, "PR");
    play("a stroke that begins weakly", {{{1, 0, 0}, 2}, {{3, 1, 0}, 3}, {{0, 3, 0}, 3}}, "PFR");
    std::cout << (bad ? "failed\n" : "all good\n");
    return bad != 0;
}
