// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// Puts a face on the avatar. All calls with the LVGL lock.
#pragma once
#include "faces.h"
#include <stackchan/avatar/avatar.h>

class FacePlayer {
public:
    // moveMouth: false while speaking, the mouth then follows the voice
    void show(stackchan::avatar::Avatar& avatar, const Face& face, bool moveMouth);

private:
    int extra_ = -1;  // heart, blush or dizzy eyes
};
