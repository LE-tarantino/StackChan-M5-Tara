// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// Web search: a GPT model searches with the tool of OpenAI and answers as text, which the speech model reads out.
#pragma once
#include <string>

struct WebQuestion {
    std::string key, model, question, language;
};

// Blocks for up to 45 seconds. Always returns a text for the speech model, also after an error.
std::string webSearch(const WebQuestion& q);

// Turns [name](address) into the name only and shortens to at most limit bytes without cutting a character apart
std::string speakable(const std::string& text, size_t limit);
