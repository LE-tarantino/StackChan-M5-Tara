// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#include "picture.h"
#include <algorithm>
#include <cstdio>

// Colors of sepia. They stay the same everywhere, only the brightness comes from the picture.
static constexpr int GRAY = 128, SEPIA_U = 114, SEPIA_V = 142;

static uint8_t byte(int value)
{
    return static_cast<uint8_t>(std::clamp(value, 0, 255));
}

// Brightness reaches from 16 to 235, colors lie around 128
static uint8_t invertLight(int y)
{
    return byte(251 - y);
}

static uint8_t invertColor(int c)
{
    return byte(256 - c);
}

void applyEffect(uint8_t* frame, int effect)
{
    if (effect == EFFECT_NORMAL) return;
    const uint8_t u = effect == EFFECT_SEPIA ? SEPIA_U : GRAY, v = effect == EFFECT_SEPIA ? SEPIA_V : GRAY;
    for (uint8_t *p = frame, *end = frame + PHOTO_BYTES; p < end; p += 4) {
        if (effect == EFFECT_NEGATIVE) {
            p[0] = invertLight(p[0]);
            p[1] = invertColor(p[1]);
            p[2] = invertLight(p[2]);
            p[3] = invertColor(p[3]);
        } else {
            p[1] = u;
            p[3] = v;
        }
    }
}

// The same calculation as in the JPEG encoder (BT.601), in 1/256
void toView(const uint8_t* frame, int effect, uint16_t* view)
{
    static constexpr size_t LINE = PHOTO_W * 2;
    for (int row = 0; row < VIEW_H; row++) {
        const uint8_t *a = frame + 2 * row * LINE, *b = a + LINE;
        uint16_t* target = view + (row + 1) * VIEW_W;
        for (int column = 0; column < VIEW_W; column++, a += 4, b += 4) {
            int y = (a[0] + a[2] + b[0] + b[2] + 2) >> 2, u = a[1], v = a[3];
            switch (effect) {
                case EFFECT_MONO: u = v = GRAY; break;
                case EFFECT_SEPIA:
                    u = SEPIA_U;
                    v = SEPIA_V;
                    break;
                case EFFECT_NEGATIVE:
                    y = invertLight(y);
                    u = invertColor(u);
                    v = invertColor(v);
                    break;
                default: break;
            }
            u -= 128;
            v -= 128;
            const int light = 298 * (y - 16) + 128;
            const int r = std::clamp((light + 409 * v) >> 8, 0, 255), g = std::clamp((light - 100 * u - 208 * v) >> 8, 0, 255),
                      blue = std::clamp((light + 516 * u) >> 8, 0, 255);
            *--target = static_cast<uint16_t>((r & 0xF8) << 8 | (g & 0xFC) << 3 | blue >> 3);
        }
    }
}

std::string photoName(const struct tm& t, bool known, int number)
{
    char name[48];
    if (!known) {
        snprintf(name, sizeof(name), "0000_%04d.jpg", number);
        return name;
    }
    const int length = snprintf(name, sizeof(name), "%04d-%02d-%02d_%02d-%02d-%02d", t.tm_year + 1900, t.tm_mon + 1, t.tm_mday, t.tm_hour, t.tm_min, t.tm_sec);
    if (number > 1) {
        snprintf(name + length, sizeof(name) - length, "_%d.jpg", number);
    } else {
        snprintf(name + length, sizeof(name) - length, ".jpg");
    }
    return name;
}

std::string photoCaption(const std::string& name)
{
    int year, month, day, hour, minute, second;
    if (sscanf(name.c_str(), "%4d-%2d-%2d_%2d-%2d-%2d", &year, &month, &day, &hour, &minute, &second) == 6) {
        char text[80];
        snprintf(text, sizeof(text), "%02d.%02d.%04d %02d:%02d", day, month, year, hour, minute);
        return text;
    }
    return name.substr(0, name.rfind('.'));
}
