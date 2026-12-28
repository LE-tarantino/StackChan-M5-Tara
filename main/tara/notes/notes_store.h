// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// Keeps the messages: encrypted with the data key in the area of the apps, or on the memory card as one file in the
// folder of the app. The name of the file contains a mark of the data key, so devices with other keys can use the same
// card without disturbing each other.
#pragma once

// From the task of the card. cardReady = there is one that can be used. false = it did not work, try again later.
bool notesStoreSync(bool cardReady);
void notesStoreFlush();  // waits until everything is stored
void notesStoreErase();  // deletes the file of this device on the card
