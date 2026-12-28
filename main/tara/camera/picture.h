// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// What the camera delivers: brightness and color (YUV 4:2:2, bytes Y U Y V), 640 x 480. The effects are calculated here
// and not in the sensor, so that the live view and the photo look the same and sepia is possible. Without hardware, so that
// it can be tested on a PC.
#pragma once
#include <cstddef>
#include <cstdint>
#include <ctime>
#include <string>

constexpr int PHOTO_W = 640, PHOTO_H = 480;
constexpr size_t PHOTO_BYTES = PHOTO_W * PHOTO_H * 2;
constexpr int VIEW_W = PHOTO_W / 2, VIEW_H = PHOTO_H / 2;

// The order is stored in the settings
enum CameraEffect { EFFECT_NORMAL, EFFECT_MONO, EFFECT_SEPIA, EFFECT_NEGATIVE, EFFECT_COUNT };

void applyEffect(uint8_t* frame, int effect);  // changes the picture itself
// Half the size in both directions for the display, RGB565. Mirrored, because the camera looks at whoever is in front of the display.
void toView(const uint8_t* frame, int effect, uint16_t* view);

// File name of a photo, number > 1 if there is already one from the same second. Without a clock the names begin with 0000,
// so that they come before all others when sorted.
std::string photoName(const struct tm& time, bool known, int number);
// "28.12.2026 01:40" or, if the name says nothing about the time, the name without its ending
std::string photoCaption(const std::string& name);
