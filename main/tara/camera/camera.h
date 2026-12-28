// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// The camera (GC0308) and its photos on the memory card. Everything takes place in one task of its own, all functions return
// immediately.
#pragma once
#include "device/card.h"
#include "picture.h"
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace camera {

enum class State { Off, Starting, Live, Failed };

void open();   // switches the sensor on
void close();
State state();

// The newest picture of the live view, VIEW_W x VIEW_H. It stays valid until the next call that returns one. nullptr = there is
// no new one.
const uint16_t* view();

// Takes a photo with the settings of the moment and stores it. While it is being stored the live view shows this photo.
void shoot();
enum class Shot { None, Busy, Stored, Failed };
Shot shot();  // Stored and Failed are reported once

// What happened on the top of the head since the last call
enum class Head { None, Tap, Stroke };
Head head();

// Photos, oldest first
struct Photo {
    std::string name;
    int width = 0, height = 0;     // 0 = cannot be read
    std::vector<uint16_t> pixels;  // RGB565, at most as large as the display
};
void find();  // reads the list again
// false = still reading
bool found(std::vector<card::FileName>& names);
void load(const std::string& name);
std::shared_ptr<const Photo> loaded();  // nullptr = still loading
void remove(const std::string& name);   // afterwards the list is read again

}  // namespace camera
