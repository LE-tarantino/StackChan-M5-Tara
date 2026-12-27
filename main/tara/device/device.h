// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// Parts that depend on the device
#pragma once
#include <functional>

// Connects to the strongest known network in the background and keeps the connection. onChange: it is up or gone, called
// in the task of Wi-Fi.
void wlanBegin(std::function<void(bool connected)> onChange = {});
bool wlanHasSavedNetwork();         // after wlanStoreBegin()
void wlanSaveEnergy(bool on);       // sleep between two beacons of the router

// Dim and switch off the screen. Call from the main loop with the LVGL lock.
void standbyUpdate(int app);  // app: App or -1
void standbyUpdateAi(bool busy);  // AI assistant. busy: it is listening or speaking
void standbyWake();
bool standbyOff();

// Warns of a weak battery without a cable: below 20 % with the LEDs, below 10 % also with a quiet tone every two
// minutes
void batteryUpdate(bool inAi);

// Quiet tone for a new message, if switched on
void noteToneUpdate(bool inAi);

// Head, LEDs and sound for the print job while the printer app is open. Call from the main loop with the LVGL lock.
void reactionsUpdate(bool printerOpen);
bool printDoneFace();  // the face for the finished print is visible, the message follows
