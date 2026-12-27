// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// The faces of the AI assistant. Each one is made of what the avatar offers: six emotions, eye size, eyelids, viewing
// direction, mouth, and heart, blush or dizzy eyes on top. Without LVGL, so that it can be tested on a PC.
#pragma once
#include <span>
#include <string>
#include <stackchan/avatar/avatar/elements/emotion.h>
#include <string_view>

enum class FaceExtra { None, Heart, Blush, Dizzy };

struct Face {
    const char* name;  // also the name for the AI model
    stackchan::avatar::Emotion emotion;
    int size       = 0;   // of the eyes, -100 to 100
    int leftOpen   = -1;  // 0 to 100, -1: as the emotion has it
    int rightOpen  = -1;
    int lookX      = 0;  // -100 to 100
    int lookY      = 0;
    int mouthTurn  = 0;  // tenths of a degree
    int mouthOpen  = 0;  // 0 to 100, only while the assistant is not speaking
    FaceExtra extra = FaceExtra::None;
    int idleWeight = 0;  // how often it appears by itself while waiting, 0 = never
    int idleMs     = 0;  // how long it stays then
    bool forModel  = true;
};

std::span<const Face> faces();  // the first one is neutral
const Face* findFace(std::string_view name);

// Lower case, every separator a single space, also at the beginning and at the end. So words can be found as a whole.
std::string plainWords(std::string_view text);

// The face that goes with a sentence in one of the four languages, nullptr if nothing speaks for one
const Face* faceForText(std::string_view text);
