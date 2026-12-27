// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// Evaluation of the answers of Moonraker. Without dependencies on Arduino.
#pragma once
#include <stddef.h>
#include <string>
#include <vector>
#include "printer_layout.h"
#include "printer_state.h"

bool parseStatus(const char *json, size_t len, const PrinterLayout &layout, PrinterState &s);
bool parseMetadata(const char *json, size_t len, const char *filename, FileInfo &info);
bool parseLastJob(const char *json, size_t len, char *out, size_t outSize);
void applyFileInfo(PrinterState &s, const FileInfo &info);

// What Spoolman knows about the spools of the printer, asked for through Moonraker
struct SpoolBook {
  struct Entry {
    int id = 0, tries = 0;
    bool loaded = false;
    Filament data;
  };
  std::vector<Entry> entries;
  int active = 0;              // spool that is active in Moonraker, 0 = none
  bool activeKnown = false;

  // Completes the filaments. If the printer itself reports none, the active spool is shown.
  void apply(const PrinterLayout &layout, PrinterState &s) const;
  int missing(const PrinterState &s) const;   // ID to ask for next, 0 = everything is there
  void store(int id, bool ok, const Filament &data);
};
// "Spoolman only" also applies if the macros of the printer say nothing about spools
bool wantsActiveSpool(const PrinterLayout &layout, const PrinterState &s);
bool parseActiveSpool(const char *json, size_t len, int &id);
bool parseSpool(const char *json, size_t len, Filament &out);
std::string spoolRequest(int id);              // body for /server/spoolman/proxy
