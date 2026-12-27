// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// Connection to the printer (Moonraker) in tasks of its own. It is only queried while the printer app is open.
#pragma once
#include "printer_state.h"

void moonrakerBegin();
void moonrakerWatch(bool on);  // printer app opened or closed
// Queries the printer once, without the task for it. For the AI assistant, blocks for a few seconds
bool moonrakerFetch(PrinterState& out);
void moonrakerReconfigure();  // address changed
// Copies the current state. If there is a new picture, it is copied to thumb and zoom (may be null).
void moonrakerGet(PrinterState& out, uint16_t* thumb = nullptr, uint16_t* zoom = nullptr);
void moonrakerSend(Command cmd, const char* filename = nullptr, int tool = 0);
