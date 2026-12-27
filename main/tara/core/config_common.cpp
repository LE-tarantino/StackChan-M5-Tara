// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#include "config.h"
#include <cctype>
#include <algorithm>

bool validTimeServers(std::string& servers)
{
    std::string tidy, name;
    int count = 0;
    for (const char c : servers + ",") {
        if (c == ',') {
            if (name.size() > 64 || (!name.empty() && ++count > TIME_SERVER_COUNT)) return false;
            if (!name.empty()) tidy += (tidy.empty() ? "" : ",") + name;
            name.clear();
        } else if (isalnum(static_cast<unsigned char>(c)) || c == '.' || c == '-' || c == '_') {
            name += c;
        } else if (c != ' ') {
            return false;
        }
    }
    servers = tidy.empty() ? TIME_SERVERS : tidy;
    return true;
}

bool setHomeAddress(Config& c, const std::string& url)
{
    if (c.haUrl == url) return false;
    c.haUrl            = url;
    const bool dropped = !c.haToken.empty();
    c.haToken.clear();
    return dropped;
}

bool setPrinterAddress(Config& c, const std::string& host, int port)
{
    if (c.printerHost == host && c.printerPort == port) return false;
    c.printerHost      = host;
    c.printerPort      = port;
    const bool dropped = !c.printerKey.empty();
    c.printerKey.clear();
    return dropped;
}

const int DIM_STEPS[STEP_COUNT] = {10, 30, 60, 120, 300, 600, WAIT_NEVER};
const int OFF_STEPS[STEP_COUNT] = {60, 120, 300, 600, 1800, 3600, WAIT_NEVER};

int nextStep(const int* steps, int seconds)
{
    if (seconds == WAIT_NEVER) return steps[0];
    return *std::find_if(steps, steps + STEP_COUNT - 1, [seconds](int s) { return s > seconds; });
}

int validWait(const int* steps, int stored)
{
    if (stored >= 0 && stored < STEP_COUNT) return steps[stored];
    return stored < 0 ? WAIT_NEVER : std::clamp(stored, WAIT_MIN, WAIT_MAX);
}

// Models for the Realtime API, price per million tokens of spoken input and output. Only models for which OpenAI names
// no end yet are listed (as of December 25, 2026). gpt-realtime and gpt-realtime-mini end on January 20, 2027,
// gpt-realtime-2 on June 1, 2027: https://developers.openai.com/api/docs/deprecations
const std::vector<AiModel> OPENAI_MODELS = {
    {"gpt-realtime-2.1-mini", "$10/$20"},
    {"gpt-realtime-2.1", "$32/$64"},
    {"gpt-realtime-1.5", "$32/$64"},
};
// Price per million tokens of text, plus 1 cent per search. All of them support web_search and the reasoning effort
// "low".
const std::vector<AiModel> SEARCH_MODELS = {
    {"gpt-6-luna", "$0.10/$0.50"},
    {"gpt-6.1-terra", "$1/$5"},
    {"gpt-6.2-sol", "$2/$10"},
    {"gpt-6.3-astra", "$8/$40"},
};

void validModels(Config& c)
{
    auto known = [](const std::vector<AiModel>& models, const std::string& id) {
        return std::any_of(models.begin(), models.end(), [&id](const AiModel& m) { return id == m.id; });
    };
    if (c.openaiModel == "gpt-realtime-2" || c.openaiModel == "gpt-realtime") c.openaiModel = "gpt-realtime-2.1";
    if (!known(OPENAI_MODELS, c.openaiModel)) c.openaiModel = Config().openaiModel;
    if (!c.openaiSearch.empty() && !known(SEARCH_MODELS, c.openaiSearch)) c.openaiSearch = Config().openaiSearch;
}
const std::vector<const char*> OPENAI_VOICES = {"marin", "cedar", "alloy", "ash",   "ballad",
                                                "coral", "echo",  "sage",  "shimmer", "verse"};
