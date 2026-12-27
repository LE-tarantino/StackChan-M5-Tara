// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#include "moonraker_parse.h"
#include <ArduinoJson.h>
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

static void copyText(char *dst, size_t size, const char *src) {
  strncpy(dst, src ? src : "", size - 1);
  dst[size - 1] = 0;
}

static Job parseJob(const char *state) {
  if (!strcmp(state, "printing")) return Job::Printing;
  if (!strcmp(state, "paused")) return Job::Paused;
  if (!strcmp(state, "complete")) return Job::Complete;
  if (!strcmp(state, "cancelled")) return Job::Cancelled;
  if (!strcmp(state, "error")) return Job::Error;
  return Job::Standby;
}

// Some printers write "NONE" for unknown information
static void copyFilamentText(char *dst, size_t size, const char *src) {
  copyText(dst, size, src && strcmp(src, "NONE") ? src : "");
}

static Feed parseFeed(const char *state, const char *error) {
  if (!state) return Feed::Unknown;
  size_t n = strlen(state);
  bool finished = n >= 7 && !strcmp(state + n - 7, "_finish");
  if ((n >= 5 && !strcmp(state + n - 5, "_fail")) || strcmp(error, "ok")) return Feed::Failed;
  if (!strncmp(state, "load_", 5)) return finished ? Feed::Loaded : Feed::Loading;
  if (!strncmp(state, "unload_", 7) && strcmp(state, "unload_finish")) return Feed::Unloading;
  if (!strncmp(state, "preload_", 8) && !finished) return Feed::Loading;
  return Feed::Idle;
}

// "#RRGGBB", "RRGGBB" or "RRGGBBAA"
static bool parseColor(const char *text, uint32_t &color) {
  if (!text) return false;
  if (*text == '#') text++;
  size_t digits = 0;
  while (isxdigit((unsigned char)text[digits])) digits++;
  if (text[digits] || (digits != 6 && digits != 8)) return false;
  uint32_t value = strtoul(text, nullptr, 16);
  color = digits == 8 ? value >> 8 : value;
  return true;
}

static void setColor(Filament &f, const char *text) {
  f.hasColor = parseColor(text, f.color);
  f.color2 = f.color;
}

static int spoolId(JsonVariantConst v) {
  int id = v.is<const char *>() ? atoi(v) : v | 0;   // macros may hold it as text
  return id > 0 ? id : 0;
}

/* --------------------------- Sources of the filaments --------------------------- */

static void parseU1(JsonObjectConst st, const PrinterLayout &layout, PrinterState &s) {
  JsonObjectConst cfg = st["print_task_config"];
  size_t n = cfg["filament_type"].size();
  if (cfg["filament_exist"].size() > n) n = cfg["filament_exist"].size();
  s.spools = n < MAX_SPOOLS ? n : MAX_SPOOLS;
  s.canFeed = true;
  // Without the heads of the printer there is nothing to load into. The user may show fewer of them.
  const int heads = layout.guessed ? s.nozzles : layout.extruders;
  const char *active = st["toolhead"]["extruder"] | "";
  if (!strncmp(active, "extruder", 8) && atoi(active + 8) < s.spools) s.activeSpool = atoi(active + 8);
  for (int i = 0; i < s.spools; i++) {
    Filament &f = s.filament[i];
    copyFilamentText(f.vendor, sizeof(f.vendor), cfg["filament_vendor"][i] | "");
    copyFilamentText(f.type, sizeof(f.type), cfg["filament_type"][i] | "");
    copyFilamentText(f.subType, sizeof(f.subType), cfg["filament_sub_type"][i] | "");
    f.exists = cfg["filament_exist"][i] | false;
    f.hasColor = true;
    f.color = strtoul(cfg["filament_color_rgba"][i] | "FFFFFFFF", nullptr, 16) >> 8;   // RRGGBBAA
    const char *second = cfg["filament_color_multi"][i]["colors"][1] | (const char *)nullptr;
    f.color2 = second ? strtoul(second, nullptr, 16) & 0xFFFFFF : f.color;

    f.feeder = i;
    f.hasHead = i < heads;
    char key[24];
    snprintf(key, sizeof(key), "extruder%d", i);
    JsonObjectConst feeder;
    for (const std::string &o : layout.spoolObjects) {
      if (feeder.isNull()) feeder = st[o][key];
    }
    f.feed = parseFeed(feeder["channel_state"] | (const char *)nullptr, feeder["channel_error"] | "ok");
    f.canLoad = (feeder["module_exist"] | false) && (feeder["filament_detected"] | false) &&
                !(feeder["disable_auto"] | false);
  }
}

static void parseHappyHare(JsonObjectConst st, PrinterState &s) {
  JsonObjectConst mmu = st["mmu"];
  int n = mmu["num_gates"] | (int)mmu["gate_status"].size();
  s.spools = n < 0 ? 0 : n < MAX_SPOOLS ? n : MAX_SPOOLS;
  int gate = mmu["gate"] | -1;
  const char *action = mmu["action"] | "";
  if (!strcmp(mmu["filament"] | "", "Loaded")) s.activeSpool = gate;
  for (int i = 0; i < s.spools; i++) {
    Filament &f = s.filament[i];
    snprintf(f.name, sizeof(f.name), "Gate %d", i);
    copyText(f.type, sizeof(f.type), mmu["gate_material"][i] | "");
    copyText(f.subType, sizeof(f.subType), mmu["gate_filament_name"][i] | "");
    copyText(f.vendor, sizeof(f.vendor), mmu["gate_vendor"][i] | "");
    setColor(f, mmu["gate_color"][i] | (const char *)nullptr);
    JsonArrayConst rgb = mmu["gate_color_rgb"][i];   // also there if the color is given by name
    if (!f.hasColor && rgb.size() == 3 && (mmu["gate_color"][i] | "")[0]) {
      f.color = 0;
      for (JsonVariantConst part : rgb) f.color = f.color << 8 | (uint32_t)lroundf(fminf(fmaxf(part | 0.0f, 0), 1) * 255);
      f.color2 = f.color;
      f.hasColor = true;
    }
    f.spoolId = spoolId(mmu["gate_spool_id"][i]);
    f.weight = mmu["gate_remaining_weight"][i] | -1.0f;
    int status = mmu["gate_status"][i] | -1;   // -1 unknown, 0 empty, 1 and 2 there
    f.exists = status > 0 || (status < 0 && (f.type[0] || f.spoolId));
    if (i == gate && !strncmp(action, "Loading", 7)) f.feed = Feed::Loading;
    if (i == gate && !strncmp(action, "Unloading", 9)) f.feed = Feed::Unloading;
  }
}

static void parseAfc(JsonObjectConst st, const PrinterLayout &layout, PrinterState &s) {
  for (const std::string &o : layout.spoolObjects) {
    if (s.spools >= MAX_SPOOLS) break;
    JsonObjectConst lane = st[o];
    Filament &f = s.filament[s.spools];
    copyText(f.name, sizeof(f.name), o.c_str() + o.find(' ') + 1);
    copyText(f.type, sizeof(f.type), lane["material"] | "");
    copyText(f.subType, sizeof(f.subType), lane["filament_name"] | "");
    copyText(f.vendor, sizeof(f.vendor), lane["spool_vendor"] | "");
    setColor(f, lane["color"] | (const char *)nullptr);
    f.spoolId = spoolId(lane["spool_id"]);
    f.exists = (lane["prep"] | false) || (lane["load"] | false);
    float weight = lane["weight"] | 0.0f;
    if (weight > 0) f.weight = weight;
    if (lane["tool_loaded"] | false) s.activeSpool = s.spools;
    s.spools++;
  }
}

static void parseMacros(JsonObjectConst st, const PrinterLayout &layout, PrinterState &s) {
  bool any = false;
  for (const std::string &o : layout.spoolObjects) {
    JsonObjectConst macro = st[o];
    if (!macro["spool_id"].isUnbound() || !macro["color"].isUnbound() || !macro["colour"].isUnbound()) any = true;
  }
  s.silentMacros = !any;
  if (!any) return;   // macros for changing the tool that say nothing about spools
  for (const std::string &o : layout.spoolObjects) {
    if (s.spools >= MAX_SPOOLS) break;
    JsonObjectConst macro = st[o];
    Filament &f = s.filament[s.spools];
    copyText(f.name, sizeof(f.name), o.c_str() + o.find(' ') + 1);
    setColor(f, macro["color"] | (macro["colour"] | (const char *)nullptr));
    f.spoolId = spoolId(macro["spool_id"]);
    f.exists = f.spoolId || f.hasColor;
    if (macro["active"].is<bool>() ? macro["active"].as<bool>() : (macro["active"] | 0) == 1) s.activeSpool = s.spools;
    s.spools++;
  }
  if (s.activeSpool < 0 && s.spools == s.nozzles) s.activeSpool = s.activeNozzle;
}

static JsonVariantConst chosen(JsonObjectConst st, const std::string &source) {
  size_t bar = source.find('|');
  if (bar == std::string::npos) return JsonVariantConst();
  return valueAt(st[source.substr(0, bar)], source.substr(bar + 1));
}

static bool truthy(JsonVariantConst v) {
  if (v.is<bool>()) return v;
  if (v.is<const char *>()) return *v.as<const char *>() != 0;
  return (v | 0.0f) != 0;
}

// Puts the recognized spools into the order of the user and replaces what was chosen by hand
static void arrangeSpools(JsonObjectConst st, const PrinterLayout &layout, PrinterState &s) {
  const std::vector<Filament> known(s.filament, s.filament + s.spools);
  const int active = s.activeSpool;
  bool automatic = false;
  for (Filament &f : s.filament) f = Filament();
  s.spools = 0;
  s.activeSpool = -1;
  s.canFeed = false;
  for (const PrinterLayout::Spool &wanted : layout.spools) {
    if (s.spools >= MAX_SPOOLS) break;
    Filament &f = s.filament[s.spools];
    const int number = wanted.automatic - 1;
    const bool there = number >= 0 && number < (int)known.size();
    automatic |= number >= 0;
    if (there) {
      f = known[number];
      if (number == active) s.activeSpool = s.spools;
      if (f.feeder >= 0) s.canFeed = true;
    }
    if (!wanted.name.empty()) copyText(f.name, sizeof(f.name), wanted.name.c_str());
    if (!wanted.type.empty()) copyFilamentText(f.type, sizeof(f.type), chosen(st, wanted.type) | "");
    if (!wanted.vendor.empty()) copyFilamentText(f.vendor, sizeof(f.vendor), chosen(st, wanted.vendor) | "");
    if (!wanted.color.empty()) setColor(f, chosen(st, wanted.color) | (const char *)nullptr);
    if (!wanted.present.empty()) {
      f.exists = truthy(chosen(st, wanted.present));
    } else if (number < 0) {
      f.exists = f.type[0] || f.hasColor;
    }
    s.spools++;
  }
  if (!automatic && s.spools == s.nozzles) s.activeSpool = s.activeNozzle;
}

/* ------------------------------------ Status ------------------------------------ */

static float reading(JsonVariantConst v) {
  if (v.is<bool>()) return v.as<bool>() ? 1 : 0;
  return v | NAN;
}

static void parseLight(JsonObjectConst st, const PrinterLayout &layout, PrinterState &s) {
  copyText(s.lightObject, sizeof(s.lightObject), layout.light.c_str());
  s.light = false;
  s.lightKnown = false;
  if (layout.light.empty()) return;
  JsonObjectConst light = st[layout.light];
  if (!light["value"].isNull()) {   // output_pin
    s.lightKnown = true;
    s.light = (light["value"] | 0.0f) > 0;
    return;
  }
  JsonArrayConst color = light["color_data"][0];
  s.lightKnown = !color.isNull();
  for (JsonVariantConst c : color) {
    if ((c | 0.0f) > 0.0f) s.light = true;
  }
}

static void fill(Value &v, const PrinterLayout::Reading &r, JsonObjectConst st) {
  v = Value();
  copyText(v.name, sizeof(v.name), r.name.c_str());
  v.role = r.role;
  v.unit = r.unit;
  JsonVariantConst object = st[r.object];
  v.value = reading(valueAt(object, r.path));
  // The target of a fan is not a heater being on
  if (r.path == "temperature" && (r.object.compare(0, 6, "heater") == 0 || r.object.compare(0, 8, "extruder") == 0)) {
    v.target = object["target"] | NAN;
  }
}

bool parseStatus(const char *json, size_t len, const PrinterLayout &layout, PrinterState &s) {
  JsonDocument doc;
  if (deserializeJson(doc, json, len)) return false;
  JsonObjectConst st = doc["result"]["status"];
  if (st.isNull()) return false;

  const char *klippy = st["webhooks"]["state"] | "ready";
  s.link = strcmp(klippy, "ready") ? Link::KlipperNotReady : Link::Online;

  JsonObjectConst ps = st["print_stats"];
  s.job = parseJob(ps["state"] | "standby");
  const char *file = ps["filename"] | "";
  copyText(s.filename, sizeof(s.filename), file[0] == '/' ? file + 1 : file);
  s.totalDuration = ps["total_duration"] | 0.0f;
  s.printDuration = ps["print_duration"] | 0.0f;
  s.layer = ps["info"]["current_layer"] | -1;
  s.layers = ps["info"]["total_layer"] | -1;
  s.filePositionZ = st["gcode_move"]["gcode_position"][2] | NAN;
  s.progress = st["display_status"]["progress"] | (st["virtual_sdcard"]["progress"] | 0.0f);

  s.layout = layout.id();
  const char *active = st["toolhead"]["extruder"] | "";
  s.activeNozzle = -1;
  s.nozzles = 0;
  for (const PrinterLayout::Named &head : layout.heads) {
    JsonObjectConst heater = st[head.object];
    if (s.nozzles >= MAX_NOZZLES || (layout.guessed && heater["temperature"].isNull())) break;
    copyText(s.nozzleName[s.nozzles], sizeof(s.nozzleName[0]), head.name.c_str());
    s.nozzle[s.nozzles] = heater["temperature"] | NAN;
    s.nozzleTarget[s.nozzles] = heater["target"] | 0.0f;
    if (head.object == active) s.activeNozzle = s.nozzles;
    const bool numbered = head.object.compare(0, 8, "extruder") == 0;
    s.nozzleNumber[s.nozzles] = (numbered ? atoi(head.object.c_str() + 8) : s.nozzles) + 1;
    s.nozzles++;
  }

  s.speed = st["motion_report"]["live_velocity"] | NAN;
  s.values = 0;
  for (const PrinterLayout::Reading &r : layout.readings) {
    if (s.values >= MAX_VALUES) break;
    fill(s.value[s.values++], r, st);
  }
  s.macros = 0;
  for (const PrinterLayout::Named &m : layout.macros) {
    if (s.macros >= MAX_MACROS) break;
    copyText(s.macro[s.macros].object, sizeof(Macro::object), m.object.c_str());
    copyText(s.macro[s.macros++].name, sizeof(Macro::name), m.name.c_str());
  }

  for (Filament &f : s.filament) f = Filament();
  s.spools = 0;
  s.activeSpool = -1;
  s.canFeed = false;
  s.silentMacros = false;
  switch (layout.source) {
    case SpoolSource::U1: parseU1(st, layout, s); break;
    case SpoolSource::HappyHare: parseHappyHare(st, s); break;
    case SpoolSource::Afc: parseAfc(st, layout, s); break;
    case SpoolSource::Macros: parseMacros(st, layout, s); break;
    case SpoolSource::Spoolman:
    case SpoolSource::None: break;
  }
  s.ownPages = layout.own();
  if (s.ownPages) {
    arrangeSpools(st, layout, s);
    s.pages = 0;
    for (const PageSpec &p : layout.pages) if (s.pages < MAX_PAGES) s.page[s.pages++] = p;
  } else {
    arrangePages(s);
  }
  parseLight(st, layout, s);
  return true;
}

/* ----------------------------------- Spoolman ----------------------------------- */

bool wantsActiveSpool(const PrinterLayout &layout, const PrinterState &s) {
  if (layout.source == SpoolSource::Spoolman) return true;
  return layout.source == SpoolSource::Macros && s.silentMacros;
}

static void setActiveSpool(PrinterState &s, int at, int id) {
  Filament &f = s.filament[at];
  if (!f.name[0]) copyText(f.name, sizeof(f.name), "Spoolman");
  f.spoolId = id;
  f.exists = id > 0;
  if (id > 0) s.activeSpool = at;
}

void SpoolBook::apply(const PrinterLayout &layout, PrinterState &s) const {
  if (wantsActiveSpool(layout, s) && activeKnown) {
    if (!layout.own()) {
      s.spools = 1;
      s.filament[0] = Filament();
      setActiveSpool(s, 0, active);
      arrangePages(s);
    }
    for (int i = 0; layout.own() && i < s.spools; i++) {
      if (layout.spools[i].automatic == 1) setActiveSpool(s, i, active);
    }
  }
  for (int i = 0; i < s.spools; i++) {
    Filament &f = s.filament[i];
    for (const Entry &e : entries) {
      if (!f.spoolId || e.id != f.spoolId || !e.loaded) continue;
      if (!f.type[0]) copyText(f.type, sizeof(f.type), e.data.type);
      if (!f.vendor[0]) copyText(f.vendor, sizeof(f.vendor), e.data.vendor);
      if (!f.subType[0]) copyText(f.subType, sizeof(f.subType), e.data.subType);
      if (f.weight < 0) f.weight = e.data.weight;
      // The color in a macro often is only a leftover
      if (e.data.hasColor && (!f.hasColor || layout.source == SpoolSource::Macros)) {
        f.color = e.data.color;
        f.color2 = e.data.color2;
        f.hasColor = true;
      }
    }
  }
}

int SpoolBook::missing(const PrinterState &s) const {
  static const int MAX_TRIES = 3;
  for (int i = 0; i < s.spools; i++) {
    int id = s.filament[i].spoolId;
    if (!id) continue;
    bool done = false;
    for (const Entry &e : entries) done |= e.id == id && (e.loaded || e.tries >= MAX_TRIES);
    if (!done) return id;
  }
  return 0;
}

void SpoolBook::store(int id, bool ok, const Filament &data) {
  Entry *entry = nullptr;
  for (Entry &e : entries) if (e.id == id) entry = &e;
  if (!entry) {
    if (entries.size() >= 2 * MAX_SPOOLS) entries.erase(entries.begin());
    entry = &entries.emplace_back();
    entry->id = id;
  }
  entry->tries++;
  entry->loaded = ok;
  entry->data = data;
}

bool parseActiveSpool(const char *json, size_t len, int &id) {
  JsonDocument doc;
  if (deserializeJson(doc, json, len) || !doc["result"].is<JsonObject>()) return false;
  id = spoolId(doc["result"]["spool_id"]);
  return true;
}

std::string spoolRequest(int id) {
  return "{\"request_method\":\"GET\",\"path\":\"/v1/spool/" + std::to_string(id) + "\",\"use_v2_response\":true}";
}

bool parseSpool(const char *json, size_t len, Filament &out) {
  JsonDocument doc;
  if (deserializeJson(doc, json, len)) return false;
  JsonObjectConst spool = doc["result"]["response"];
  if (spool.isNull()) spool = doc["result"];   // older versions of Moonraker
  JsonObjectConst filament = spool["filament"];
  if (filament.isNull()) return false;
  out = Filament();
  copyText(out.type, sizeof(out.type), filament["material"] | "");
  copyText(out.subType, sizeof(out.subType), filament["name"] | "");
  copyText(out.vendor, sizeof(out.vendor), filament["vendor"]["name"] | "");
  out.weight = spool["remaining_weight"] | -1.0f;
  setColor(out, filament["color_hex"] | (const char *)nullptr);
  // Several colors: "FF0000,00FF00"
  std::string colors = filament["multi_color_hexes"] | "";
  size_t comma = colors.find(',');
  if (comma != std::string::npos) {
    std::string second = colors.substr(comma + 1);
    second.resize(second.find(',') == std::string::npos ? second.size() : second.find(','));
    if (parseColor(colors.substr(0, comma).c_str(), out.color) && parseColor(second.c_str(), out.color2)) out.hasColor = true;
  }
  return true;
}

bool parseMetadata(const char *json, size_t len, const char *filename, FileInfo &info) {
  JsonDocument filter;
  JsonObject f = filter["result"].to<JsonObject>();
  f["estimated_time"] = f["layer_height"] = f["first_layer_height"] = f["layer_count"] = true;
  f["thumbnails"] = true;
  JsonDocument doc;
  if (deserializeJson(doc, json, len, DeserializationOption::Filter(filter))) return false;
  JsonObjectConst r = doc["result"];
  if (r.isNull()) return false;

  info = FileInfo();
  info.estimatedTime = r["estimated_time"] | 0.0f;
  info.layerHeight = r["layer_height"] | 0.0f;
  info.firstLayerHeight = r["first_layer_height"] | 0.0f;
  info.layerCount = r["layer_count"] | 0;

  // Smallest picture that is good enough for the large view, otherwise the largest one
  int best = 0;
  const char *path = nullptr;
  for (JsonObjectConst t : r["thumbnails"].as<JsonArrayConst>()) {
    int w = t["width"] | 0;
    const char *p = t["relative_path"] | (const char *)nullptr;
    if (!p || w <= 0) continue;
    bool better = best < ZOOM_H ? w > best : (w >= ZOOM_H && w < best);
    if (better) { best = w; path = p; }
  }
  if (path) {
    // Standard Moonraker: relative to the folder of the file. Some versions store everything in
    // <gcodes>/.thumbs/<folder>/ and return the path relative to <gcodes>.
    const char *slash = strrchr(filename, '/');
    size_t dirLen = slash ? (size_t)(slash - filename) : 0;
    bool fromRoot = !dirLen || (!strncmp(path, ".thumbs/", 8) &&
                                !strncmp(path + 8, filename, dirLen) && path[8 + dirLen] == '/');
    size_t used = 0;
    if (!fromRoot && dirLen + 2 < sizeof(info.thumbPath)) {
      memcpy(info.thumbPath, filename, dirLen + 1);
      used = dirLen + 1;
    }
    copyText(info.thumbPath + used, sizeof(info.thumbPath) - used, path);
  }
  return true;
}

bool parseLastJob(const char *json, size_t len, char *out, size_t outSize) {
  JsonDocument doc;
  if (deserializeJson(doc, json, len)) return false;
  JsonObjectConst job = doc["result"]["jobs"][0];
  bool usable = !job.isNull() && (job["exists"] | false);
  copyText(out, outSize, usable ? (job["filename"] | "") : "");
  return true;
}

void applyFileInfo(PrinterState &s, const FileInfo &info) {
  if (!s.filename[0]) {
    s.layer = s.layers = -1;
    s.remaining = -1;
    return;
  }
  // If the slicer does not report layers with SET_PRINT_STATS_INFO, derive them from the height
  if (s.layers <= 0 && info.layerCount > 0) s.layers = info.layerCount;
  if (s.layer < 0 && s.layers > 0 && info.layerHeight > 0 && s.printDuration > 0 && !isnan(s.filePositionZ)) {
    int n = (int)ceilf((s.filePositionZ - info.firstLayerHeight) / info.layerHeight - 0.01f) + 1;
    s.layer = n < 0 ? 0 : (n > s.layers ? s.layers : n);
  }

  s.remaining = -1;
  if (!jobActive(s)) return;
  // First the estimate of the slicer, after that (or without it) extrapolate from the progress
  float left = info.estimatedTime > 0 ? info.estimatedTime - s.printDuration : -1;
  if (left < 60 && s.progress > 0.02f && s.printDuration > 0) {
    left = s.printDuration / s.progress - s.printDuration;
  }
  if (left >= 0) s.remaining = lroundf(left);
}
