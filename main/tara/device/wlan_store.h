// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// Saved Wi-Fi networks, encrypted in the storage of secrets.h. Used by the menu and the AI assistant.
#pragma once
#include <string>
#include <vector>

struct SavedNetwork {
    std::string ssid, password;
    bool operator==(const SavedNetwork&) const = default;
};

// After unlocking and before everything else here. Takes over networks that an earlier firmware stored openly
// and deletes them there.
void wlanStoreBegin();

std::vector<SavedNetwork> wlanSaved();  // the one chosen last comes first
// Puts the network first, whether it is new or not. If there are too many, the last one goes.
void wlanRemember(const std::string& ssid, const std::string& password);
