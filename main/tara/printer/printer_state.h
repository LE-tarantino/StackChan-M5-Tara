// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// Data shared by the network task and the user interface
#pragma once
#include <math.h>
#include <stdint.h>
#include <time.h>

#define THUMB_SIZE 110   // edge length of the preview in pixels
#define ZOOM_W 320       // large view: the whole display
#define ZOOM_H 240
#define MAX_NOZZLES 16      // more heads or spools are not shown
#define MAX_SPOOLS 16
#define MAX_VALUES 24       // fans, temperatures and other readings on all pages together
#define MAX_MACROS 8
#define MAX_PAGES 12

enum class Link : uint8_t { NotConfigured, WifiConnecting, PrinterConnecting, PrinterOffline, PrinterBusy, KlipperNotReady, Online };
enum class Job : uint8_t { Standby, Printing, Paused, Complete, Cancelled, Error };
enum class Command : uint8_t { Resume, StartFile, Pause, Cancel, LightOn, LightOff,
                               ReadRfid, LoadFilament, UnloadFilament, RunMacro };
enum class Feed : uint8_t { Unknown, Idle, Loading, Loaded, Unloading, Failed };

// How a reading is displayed
enum class Unit : uint8_t { Number, Degree, Fraction, Percent, Switch };   // Fraction: 0 to 1, shown in percent
// Readings that are known by their meaning get a translated name
enum class Role : uint8_t { None, Bed, Chamber, PartFan, ChamberFan };

struct Value {
  char name[24] = "";          // empty = named after the role
  Role role = Role::None;
  Unit unit = Unit::Number;
  float value = NAN;           // NAN = unknown
  float target = NAN;          // NAN = not a heater, 0 = heater is off
};

// The fields of a page have fixed places. A slot holds what is in the field: 0 = empty, otherwise
// - on the page of the job a JobItem, from FIRST_READING on the readings
// - on a page with heads 4 heads and below them 5 readings, both counted from 1
// - on the other pages 10 readings, 4 spools or 4 keys. Keys from FIRST_MACRO on are macros of the printer.
constexpr int HEAD_SLOTS = 4, READING_SLOTS = 5, JOB_SLOTS = 5, SPOOL_SLOTS = 4, KEY_SLOTS = 4;
enum class PageType : uint8_t { Job, Heads, Readings, Spools, Keys };
struct PageSpec {
  PageType type = PageType::Job;
  uint8_t slot[10] = {};
  uint8_t icon[KEY_SLOTS] = {};  // of the keys, from 1, see ui/choice_icons.h. 0 = the usual one
};
constexpr int PAGE_SLOTS[] = {JOB_SLOTS, HEAD_SLOTS + READING_SLOTS, 2 * READING_SLOTS, SPOOL_SLOTS, KEY_SLOTS};
enum class JobItem : uint8_t { None, Speed, Layer, Elapsed, Remaining, EndsAt };
constexpr int FIRST_READING = 6;
enum class Key : uint8_t { None, Light, Start, Pause, Stop };
constexpr int FIRST_MACRO = 5;

struct Macro {
  char object[64] = "";        // "gcode_macro PARK"
  char name[24] = "";
};

struct Filament {
  char name[24] = "";          // of the spool or lane, empty = numbered
  char vendor[24] = "";        // empty = unknown
  char type[16] = "";
  char subType[24] = "";
  uint32_t color = 0xFFFFFF, color2 = 0xFFFFFF;   // color2 only differs for multicolor filament
  bool hasColor = false;
  float weight = -1;           // remaining grams, -1 = unknown
  int spoolId = 0;             // in Spoolman, 0 = none
  bool exists = false;         // filament in the head or in the feeder
  int8_t feeder = -1;          // number of the feeder for the commands, -1 = none
  bool hasHead = false;        // the feeder belongs to a head
  bool canLoad = false;        // feeder has recognized filament and works automatically
  Feed feed = Feed::Unknown;
};

struct PrinterState {
  Link link = Link::NotConfigured;
  bool busy = false;           // printer is not answering at the moment, the values are older
  char linkInfo[96] = "";      // reason if Wi-Fi or printer cannot be reached
  Job job = Job::Standby;
  char filename[256] = "";     // path relative to "gcodes", empty = no job
  char lastFile[256] = "";     // last job from the history, for "Start"
  float progress = 0;          // 0..1
  int layer = -1, layers = -1; // -1 = unknown
  float totalDuration = 0;     // seconds since the start, including heating
  float printDuration = 0;     // seconds of printing only
  float filePositionZ = NAN;
  long remaining = -1;         // seconds, -1 = unknown
  uint32_t layout = 0;         // changes with what is shown
  bool ownPages = false;       // arranged by the user
  int pages = 0;
  PageSpec page[MAX_PAGES];
  int nozzles = 0;             // number of heads as reported by the printer
  char nozzleName[MAX_NOZZLES][24] = {};   // empty = numbered
  uint8_t nozzleNumber[MAX_NOZZLES] = {};  // from 1, as the printer counts them
  float nozzle[MAX_NOZZLES] = {};       // NAN = unknown
  float nozzleTarget[MAX_NOZZLES] = {};
  int activeNozzle = -1;
  float speed = NAN;           // of the print head in mm/s
  int values = 0;
  Value value[MAX_VALUES];
  int spools = 0;              // number of spools, 0 = the printer reports none
  Filament filament[MAX_SPOOLS];
  int macros = 0;
  Macro macro[MAX_MACROS];
  int activeSpool = -1;        // spool that is loaded, -1 = unknown
  bool silentMacros = false;   // the macros for changing the tool say nothing about spools
  bool canFeed = false;        // the printer loads, unloads and reads RFID tags on command
  char lightObject[64] = "";   // Klipper object of the light
  bool lightKnown = false, light = false;
  uint32_t thumbGeneration = 0; // increases with every new picture
  bool thumbValid = false;
  char notice[96] = "";         // short message for the display
  uint32_t noticeGeneration = 0;
};

// Slicer information about the current file
struct FileInfo {
  float estimatedTime = 0;
  float layerHeight = 0, firstLayerHeight = 0;
  int layerCount = 0;
  char thumbPath[384] = "";    // relative to "gcodes"
};

inline bool feedBusy(const PrinterState &s) {
  for (int i = 0; i < s.spools; i++) {
    if (s.filament[i].feed == Feed::Loading || s.filament[i].feed == Feed::Unloading) return true;
  }
  return false;
}
inline bool jobActive(const PrinterState &s) { return s.job == Job::Printing || s.job == Job::Paused; }
