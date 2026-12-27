// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// State shared by the Home Assistant connection and the user interface
#pragma once
#include <string>
#include <vector>

enum class HomeLink { NotConfigured, NoDevices, Connecting, Offline, AuthFailed, Online };

struct HomeEntity {
    std::string entity;
    std::string name;
    std::string state;  // empty = nothing received yet
    std::string unit;
    std::string deviceClass;
    int brightness = -1;  // percent, -1 = off or not known
    bool dimmable  = false;
    std::string room;   // area in Home Assistant, empty = none
    std::string floor;  // floor of the area, empty = none
    int number = 0;     // place in Config::haDevices, counted from 1

    std::string domain() const { return entity.substr(0, entity.find('.')); }
};

// What a tap does
enum class HomeAction { None, Toggle, Run };
inline HomeAction homeAction(const HomeEntity& e)
{
    const std::string d = e.domain();
    for (const char* t : {"light", "switch", "input_boolean", "fan", "cover", "media_player", "humidifier", "automation"})
        if (d == t) return HomeAction::Toggle;
    for (const char* t : {"scene", "script", "button", "input_button"})
        if (d == t) return HomeAction::Run;
    return HomeAction::None;
}
// A gate should not open because of an accidental touch
inline bool homeNeedsConfirm(const HomeEntity& e)
{
    return e.domain() == "cover" && (e.deviceClass == "garage" || e.deviceClass == "gate" || e.deviceClass == "door");
}
// The AI may misunderstand something that was said. What opens doors or starts sequences whose effect nobody sees
// beforehand therefore needs a touch. Only with shutters and the like it is clear that it is not a gate.
inline bool homeNeedsTouchByVoice(const HomeEntity& e)
{
    const std::string d = e.domain();
    if (d == "cover") {
        for (const char* harmless : {"awning", "blind", "curtain", "shade", "shutter"})
            if (e.deviceClass == harmless) return false;
        return true;
    }
    return homeAction(e) == HomeAction::Run || d == "automation";
}
inline bool homeIsOn(const HomeEntity& e)
{
    return e.state == "on" || e.state == "open" || e.state == "opening" || e.state == "playing";
}
