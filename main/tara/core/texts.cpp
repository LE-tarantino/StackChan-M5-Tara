// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#include "texts.h"
#include <atomic>

const char* const LANGUAGE_NAMES[LANGUAGE_COUNT] = {"Deutsch", "English", "Français", "Español", "Português (PT)", "Português (BR)"};

static const char* const TEXTS[][LANGUAGE_COUNT] = {
#define X(name, de, en, fr, es, pt, br) {de, en, fr, es, pt, br},
#include "texts.def"
#undef X
};

static std::atomic<int> language{0};

const char* tr(T id)
{
    return TEXTS[static_cast<int>(id)][language.load()];
}

const char* tr(T id, int index)
{
    return TEXTS[static_cast<int>(id)][index >= 0 && index < LANGUAGE_COUNT ? index : 0];
}

void setLanguage(int index)
{
    language = index >= 0 && index < LANGUAGE_COUNT ? index : 0;
}

int currentLanguage()
{
    return language.load();
}
