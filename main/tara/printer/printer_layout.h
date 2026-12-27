// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// Which objects of Klipper the printer app shows. Klipper only fixes the names of a few objects, the others are chosen by
// whoever wrote the configuration of the printer. The usual ones are recognized, everything else can be chosen on the
// setup page. Without dependencies on ESP-IDF.
#pragma once
#include "printer_state.h"
#include <ArduinoJson.h>
#include <string>
#include <vector>

// Where the information about the filaments comes from
enum class SpoolSource : uint8_t {
    None,
    U1,         // print_task_config and filament_feed of the Snapmaker U1
    HappyHare,  // mmu
    Afc,        // AFC_stepper or AFC_lane, one per lane
    Macros,     // variables spool_id and color of the macros T0, T1 ..., as in Mainsail and Fluidd
    Spoolman,   // only the spool that is active in Moonraker
};

struct PrinterLayout {
    struct Named {
        std::string object, name;
        bool operator==(const Named&) const = default;
    };
    struct Reading {
        std::string object, path;  // path: attribute, deeper levels separated by dots: color_data.0.3
        Unit unit = Unit::Number;
        std::string name;
        Role role = Role::None;
        bool operator==(const Reading&) const = default;
    };
    struct Spool {
        // "object|path". Empty: what the recognized spool with the number "automatic" says, if there is one
        std::string name, type, color, vendor, present;
        int automatic = 0;  // from 1
        bool operator==(const Spool&) const = default;
    };
    // Everything that is on any of the pages
    std::vector<Named> heads, macros;
    std::vector<Reading> readings;
    std::vector<Spool> spools;    // only for own pages
    std::vector<PageSpec> pages;  // chosen by the user, empty = as many as the printer needs, see arrangePages()
    SpoolSource source = SpoolSource::None;
    std::vector<std::string> spoolObjects;  // feeders, lanes or macros
    int extruders = 0;                      // heads of the printer, no matter which ones are shown
    std::string light;
    bool guessed = false;  // the printer did not tell its objects
    std::string choice;    // what was applied

    bool own() const { return !pages.empty(); }
    uint32_t id() const;  // differs between two different layouts
};

// List of all Klipper objects. false if the answer is useless or the list is still incomplete (Klipper is just starting)
bool parseObjects(const char* json, size_t len, std::vector<std::string>& objects);
PrinterLayout detectLayout(const std::vector<std::string>& objects);
PrinterLayout guessLayout();  // for printers that do not give out the list

// The choice of the user as compact JSON: {"p": pages, "l": light}, both only if they are not left to the recognition.
// A page is a list: its type, then what is in its fields. "" = empty, empty fields at the end are left out.
//   "j" job: "speed", "layer", "elapsed", "left", "end" or a reading
//   "h" 4 heads "extruder1" or ["extruder1", name], then 5 readings
//   "r" 10 readings [object, path, unit, name]. A number stands for a reading that was already there, counted from 1.
//   "f" 4 spools [name, type, color, vendor, present, number of the recognized spool] or only this number
//   "a" 4 keys "light", "start", "pause", "stop" or a macro "gcode_macro PARK" or ["gcode_macro PARK", name].
//       With an icon of ui/choice_icons.h: ["light", "", icon] or ["gcode_macro PARK", name, icon]
constexpr size_t MAX_CHOICE = 1400;
// Takes over the choice from the setup page. false if it is invalid or too long
bool validChoice(JsonVariantConst in, std::string& out);
void applyChoice(const std::string& choice, PrinterLayout& layout);
// What was recognized: "h" heads, "v" readings [object, path, unit, name, role], "source", "l"
void describeLayout(const PrinterLayout& layout, JsonObject out);
// Without a choice: job, heads with the readings below them, filaments, keys. At most four heads or spools per page.
void arrangePages(PrinterState& s);

// Path of the status query. encode: makes a name fit for an address
std::string statusQuery(const PrinterLayout& layout, std::string (*encode)(const std::string&));
// Value at "a.0.b" inside an object
JsonVariantConst valueAt(JsonVariantConst object, const std::string& path);
