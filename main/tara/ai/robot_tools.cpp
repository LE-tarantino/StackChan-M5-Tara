// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#include "core/config.h"
#include "core/sys.h"
#include "reminders.h"
#include "tools.h"
#include <cmath>
#include <hal/hal.h>
#include <stackchan/stackchan.h>

using P = ToolParameter;

static std::string toJson(const JsonDocument& doc)
{
    std::string text;
    serializeJson(doc, text);
    return text;
}

static std::string deviceStatus(JsonObjectConst)
{
    const Config c = configGet();
    const int rssi = sys::wifiRssi();
    JsonDocument doc;
    doc["volume_percent"]     = sys::volume();
    doc["brightness_percent"] = c.bright;
    doc["design"]             = c.dark ? "dark" : "light";
    doc["battery"]["percent"]  = sys::batteryPercent();
    doc["battery"]["charging"] = sys::batteryCharging();
    doc["wifi_signal"]        = rssi == 0 ? "not connected" : rssi >= -60 ? "strong" : rssi >= -70 ? "medium" : "weak";
    return toJson(doc);
}

// In degrees, everything inside counts tenths
static std::string headAngles(JsonObjectConst)
{
    int yaw, pitch;
    sys::headAngles(yaw, pitch);
    JsonDocument doc;
    doc["yaw"]   = yaw / 10;
    doc["pitch"] = pitch / 10;
    return toJson(doc);
}

static constexpr int UNCHANGED = -9999;

static std::string turnHead(JsonObjectConst p)
{
    const int yaw = p["yaw"], pitch = p["pitch"], speed = p["speed"];
    if (!sys::headCalibrated()) return "Your head cannot move yet. The user has to calibrate the servos first: Settings, System, Servos.";
    LvglLockGuard lock;
    auto& motion = GetStackChan().motion();
    if (yaw != UNCHANGED) motion.yawServo().moveWithSpeed(yaw * 10, speed);
    if (pitch != UNCHANGED) motion.pitchServo().moveWithSpeed(pitch * 10, speed);
    return "Done.";
}

static std::string createReminder(JsonObjectConst p)
{
    std::string text = p["message"];
    if (text.empty()) text = "Time's up!";
    return "Created, id " + std::to_string(reminderCreate(p["duration_seconds"], text, p["repeat"]));
}

static std::string listReminders(JsonObjectConst)
{
    JsonDocument doc;
    doc.to<JsonArray>();
    for (const Reminder& r : remindersGet()) {
        JsonObject one          = doc.add<JsonObject>();
        one["id"]               = r.id;
        one["duration_seconds"] = r.seconds;
        one["message"]          = r.text;
        one["repeat"]           = r.repeat;
    }
    return toJson(doc);
}

void robotToolsAdd()
{
    tools::add({.name        = "get_device_status",
                .description = "Your own state: volume, brightness of the display, battery and Wi-Fi. Call it before you change the "
                               "volume or the brightness relative to the current value.",
                .run         = deviceStatus});
    tools::add({.name        = "set_volume",
                .description = "Set the volume of your voice in percent.",
                .parameters  = {{"volume", P::Number, {}, 0, 100}},
                .run         = [](JsonObjectConst p) {
                    sys::setVolume(p["volume"]);
                    return std::string("Done.");
                }});
    tools::add({.name        = "set_brightness",
                .description = "Set the brightness of your display in percent.",
                .parameters  = {{"brightness", P::Number, {}, BRIGHT_MIN, 100}},
                .run         = [](JsonObjectConst p) {
                    const int percent = p["brightness"];
                    configUpdate([percent](Config& c) { c.bright = percent; });
                    return std::string("Done.");
                }});
    tools::add({.name        = "get_head_angles",
                .description = "Where your head points, in degrees. Straight ahead is yaw 0 and pitch 5.",
                .run         = headAngles});
    tools::add({.name        = "set_head_angles",
                .description = "Turn your head. Angles are in degrees. yaw: -128 is your far left, 128 your far right. pitch: 5 is "
                               "straight ahead, 85 is up. Stay within 45 degrees, further only if the user asks for it. speed: "
                               "100 to 1000, 150 looks natural. Leave out what should stay as it is.",
                .parameters  = {{"yaw", P::Number, UNCHANGED, UNCHANGED, 128},
                                {"pitch", P::Number, UNCHANGED, UNCHANGED, 85},
                                {"speed", P::Number, 150, 100, 1000}},
                .run         = turnHead});
    tools::add({.name        = "create_reminder",
                .description = "Create a reminder or a timer. message is shown when the time is up. repeat: starts again every time.",
                .parameters  = {{"duration_seconds", P::Number, 60, 1, 86400},
                                {"message", P::Text, "Time's up!"},
                                {"repeat", P::Switch, false}},
                .run         = createReminder,
                .changes     = true});
    tools::add({.name = "get_reminders", .description = "The reminders that are still running.", .run = listReminders});
    tools::add({.name        = "stop_reminder",
                .description = "Stop a reminder. The id comes from get_reminders.",
                .parameters  = {{"id", P::Number}},
                .run         = [](JsonObjectConst p) {
                    reminderStop(p["id"]);
                    return std::string("Done.");
                }});
}
