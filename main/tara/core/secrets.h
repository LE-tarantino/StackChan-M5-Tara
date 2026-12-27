// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// Encrypted storage of all access keys, passwords and user data in NVS.
//
// The data is encrypted with AES-256-GCM and a random data key. This key itself is only stored encrypted: its key is
// derived from the user's phrase, a random salt and many rounds of SHA-256 (PBKDF2-HMAC-SHA256). Phrase and hash are
// not stored anywhere, a wrong phrase is noticed by the authentication tag. A new phrase only encrypts the data key
// anew.
//
// Whoever chooses automatic unlocking additionally stores the data key openly in the device. The encryption then no
// longer protects against somebody who reads out the memory.
#pragma once
#include <string>

namespace secrets {

constexpr size_t MIN_PHRASE = 8, MAX_PHRASE = 64;

enum class State { New, Locked, Open };  // New = no phrase set yet

// Once after the start, before Wi-Fi
void begin();
State state();

// create, unlock, changePhrase and askNever compute for a few seconds. Only call them from a task with an internal
// stack (NVS).
bool create(const std::string& phrase, bool ask);
bool unlock(const std::string& phrase);
bool changePhrase(const std::string& old, const std::string& phrase);

bool asks();  // ask for the phrase when switched on
bool askAlways();                         // from now on ask when switched on
bool askNever(const std::string& phrase);  // stores the key openly, therefore only with the right phrase
bool reset();  // deletes the data key and everything encrypted with it

// Entries of the encrypted storage. name is part of the authenticated data, so entries cannot be swapped.
enum class Load { Ok, Missing, Unreadable };
Load load(const char* name, std::string& text);
bool save(const char* name, const std::string& text);

// Deletes entries of other NVS namespaces in such a way that they disappear from the flash, too
void wipe(const char* space);                                       // whole namespace
void wipe(const char* space, const char* const* keys, size_t count);

}  // namespace secrets
