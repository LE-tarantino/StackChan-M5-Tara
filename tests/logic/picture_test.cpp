// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#include "camera/picture.h"
#include <cstdio>
#include <cstdlib>
#include <vector>

static void check(bool ok, const char* what)
{
    printf("%s %s\n", ok ? "ok  " : "FAILED", what);
    if (!ok) exit(1);
}

int main()
{
    struct tm t = {};
    t.tm_year = 126, t.tm_mon = 11, t.tm_mday = 28, t.tm_hour = 1, t.tm_min = 40, t.tm_sec = 9;
    check(photoName(t, true, 1) == "2026-12-28_01-40-09.jpg", "name");
    check(photoName(t, true, 2) == "2026-12-28_01-40-09_2.jpg", "second one of the same second");
    check(photoName(t, true, 1) < photoName(t, true, 2), "in the order they were taken");
    check(photoName(t, false, 7) == "0000_0007.jpg", "without a clock");
    check(photoCaption("2026-12-28_01-40-09_2.jpg") == "28.12.2026 01:40", "caption");
    check(photoCaption("0000_0007.jpg") == "0000_0007" && photoCaption("Urlaub.jpg") == "Urlaub", "caption without a time");

    std::vector<uint8_t> frame(PHOTO_BYTES);
    std::vector<uint16_t> view(VIEW_W * VIEW_H);
    auto fill = [&](int y, int u, int v) {
        for (size_t i = 0; i < frame.size(); i += 4) frame[i] = frame[i + 2] = y, frame[i + 1] = u, frame[i + 3] = v;
    };
    auto shown = [&](int effect) {
        toView(frame.data(), effect, view.data());
        return view.back();
    };
    fill(16, 128, 128);
    for (int row = 0; row < PHOTO_H; row++) {
        for (int x = 0; x < 8; x += 2) frame[row * PHOTO_W * 2 + x] = 235;  // the first 4 pixels
    }
    toView(frame.data(), EFFECT_NORMAL, view.data());
    check(view[VIEW_W - 1] == 0xFFFF && view[VIEW_W - 2] == 0xFFFF && view[VIEW_W - 3] == 0 && view[0] == 0 && view.back() == 0xFFFF, "mirrored");
    fill(235, 128, 128);
    check(shown(EFFECT_NORMAL) == 0xFFFF && shown(EFFECT_NEGATIVE) == 0, "white and its negative");
    fill(16, 128, 128);
    check(shown(EFFECT_NORMAL) == 0 && shown(EFFECT_NEGATIVE) == 0xFFFF, "black and its negative");
    fill(81, 90, 240);  // pure red
    const uint16_t red = shown(EFFECT_NORMAL), gray = shown(EFFECT_MONO), sepia = shown(EFFECT_SEPIA), negative = shown(EFFECT_NEGATIVE);
    check(red >> 11 > 28 && (red >> 5 & 63) < 4 && (red & 31) < 2, "red");
    check(abs((gray >> 11) - (gray & 31)) <= 1, "without colors");
    check(sepia >> 11 > (sepia >> 6 & 31) && (sepia >> 6 & 31) > (sepia & 31), "brown");
    check(negative >> 11 < 4 && (negative & 31) > 26, "red turns to cyan");
    // The stored picture gets the same effect as the live view
    for (int effect = 0; effect < EFFECT_COUNT; effect++) {
        fill(81, 90, 240);
        const uint16_t before = shown(effect);
        applyEffect(frame.data(), effect);
        check(shown(EFFECT_NORMAL) == before, "photo like the live view");
    }
    return 0;
}
