// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// Texts of the user interface in six languages. Add new texts to texts.def.
#pragma once

enum class T {
#define X(name, de, en, fr, es, pt, br) name,
#include "texts.def"
#undef X
    count
};

constexpr int LANGUAGE_COUNT = 6;
extern const char* const LANGUAGE_NAMES[LANGUAGE_COUNT];

const char* tr(T id);
const char* tr(T id, int language);
void setLanguage(int index);
int currentLanguage();
