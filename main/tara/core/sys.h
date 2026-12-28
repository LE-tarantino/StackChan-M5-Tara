// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// What the views need from the device. Implemented in sys_device.cpp, replaced by tests/ui on a PC.
#pragma once
#include <functional>
#include <string>
#include <vector>

namespace sys {

int wifiRssi();  // dBm, 0 = not connected
// Close to the router Wi-Fi transmits with less power, further away with full power again. At full power sending has
// stalled there again and again while receiving went on, and it needs more current.
void wifiFitTransmit();
void wifiFullTransmit();  // for the rest of the run, when sending stalls in spite of good reception
void wifiProbe();  // writes to the log whether the router answers. Returns immediately.
int batteryPercent();
bool batteryCharging();

// Wi-Fi
enum class WifiState { Off, Connecting, Connected, Failed };
struct WifiNet {
    std::string ssid;
    int rssi;
    bool open;
};
WifiState wifiState();
std::string wifiSsid();   // connected or requested network
std::string wifiIp();
std::string wifiError();  // reason after Failed, may be empty
void wifiScan();
bool wifiScanning();
std::vector<WifiNet> wifiNetworks(unsigned& generation);  // strongest first
bool wifiKnown(const std::string& ssid);
void wifiConnect(const std::string& ssid, const std::string& password);
void wifiConnectKnown(const std::string& ssid);

// Setup page in the Wi-Fi. Returns the address for the QR code, empty after an error
std::string setupStart();
void setupStop();
unsigned setupGeneration();  // increases when the page is finished
unsigned setupSaves();       // increases with every saving, also in between

// Test a key (runs in the background)
enum class KeyState { Idle, Testing, Valid, Invalid, NoConnection };
enum class Key { OpenAi, Home };
void keyTest(Key key);
KeyState keyState(Key key);

// Phrase for the encrypted storage (secrets.h). The first four run in the background for a few seconds.
enum class PhraseJob { Idle, Running, Done, Failed };
void phraseCreate(const std::string& phrase, bool ask);
void phraseUnlock(const std::string& phrase);
void phraseChange(const std::string& old, const std::string& phrase);
void phraseAskNever(const std::string& phrase);  // unlock automatically from now on
PhraseJob phraseJob();
bool phraseAsks();  // is it asked for when switched on?
bool phraseAskAlways();
bool eraseSecrets();  // deletes all encrypted data, reboot afterwards

int volume();
void setVolume(int percent);
void playSample(int volume);  // short sound for adjusting a volume
void setPreviewBrightness(int percent);  // -1 = back to normal

// Head in tenths of a degree: positive yaw = to the left as seen by the viewer, positive pitch = up
void headAngles(int& yaw, int& pitch);
void headMove(int yaw, int pitch);
// Zero positions of the motors in raw values (hal/servo_zero.h). Until they are known the head does not move.
bool headCalibrated();
void headFree(bool on);  // motors off, to turn the head by hand. Movements are ignored meanwhile.
bool headRead(int& yaw, int& pitch);  // false = a motor does not answer
bool headStoreZero(int yaw, int pitch);

std::string timezoneRule();
void setTimezone(const char* rule);
void setClock(int year, int month, int day, int hour, int minute, int second = 0);
void applyNtp();

// Area of the flash for the apps
struct Space {
    size_t total = 0, used = 0;  // bytes, 0 = not available
};
Space appsSpace();

void restart();
void powerOff();
const char* version();

}  // namespace sys
