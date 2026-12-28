// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#include "device/setup_settings.h"
#include <iostream>

static int bad;

static void check(bool ok, const std::string& what)
{
    std::cout << (ok ? "ok    " : "FAILED ") << what << "\n";
    bad += !ok;
}

static bool apply(const std::string& json, Config& c)
{
    JsonDocument doc;
    deserializeJson(doc, json);
    return applySettings(doc.as<JsonObjectConst>(), c);
}

int main()
{
    Config c;
    c.baseYaw = 200;
    JsonDocument doc;
    describeSettings(c, doc.to<JsonObject>());
    check(doc["set"]["turn"] == -20 && doc["set"]["tilt"] == 10 && doc["set"]["no_dim"] == 1, "values for the page");
    check(doc["labels"]["model"] == "Modell" && doc["models"].size() == OPENAI_MODELS.size(), "texts and choices");
    Config french;
    french.language = 2;
    JsonDocument other;
    describeSettings(french, other.to<JsonObject>());
    check(other["labels"]["language"] == "Langue", "texts in the stored language, even if the display still uses another");
    check(!doc["set"]["key"].is<const char*>() && !doc.overflowed(), "no keys");

    // What the page gets it may also send back
    Config same;
    check(applySettings(doc["set"], same) && same.baseYaw == 200 && same.basePitch == c.basePitch && same.openaiModel == c.openaiModel, "back again");
    check(apply("{}", same) && same.baseYaw == 200, "nothing changed");
    check(apply("null", same), "without settings");

    Config t;
    check(apply(R"({"servers":" ntp.example, ,192.0.2.1"})", t) && t.timeServers == "ntp.example,192.0.2.1", "time servers without gaps");
    check(apply(R"({"servers":" , "})", t) && t.timeServers == TIME_SERVERS, "without an entry the usual ones");
    for (const char* wrong : {R"({"servers":"a,b,c,d"})", R"({"servers":"a/b"})"}) check(!apply(wrong, t), std::string("rejected: ") + wrong);
    struct tm clock = {};
    check(readClock("2028-02-29", "23:59", clock) && clock.tm_year == 128 && clock.tm_mon == 1 && clock.tm_mday == 29 && clock.tm_min == 59, "date and time");
    clock.tm_hour = 7;
    check(readClock("2028-03-01", "", clock) && clock.tm_hour == 7 && clock.tm_mon == 2, "only the date");
    for (const char* day : {"2027-02-29", "2025-12-31", "2027-13-01", "2027-1-011", "2027-01-1x"}) check(!readClock(day, "", clock), std::string("no date: ") + day);
    for (const char* time : {"24:00", "12:60", "1:234", "-1:00"}) check(!readClock("", time, clock), std::string("no time: ") + time);

    Config n;
    check(apply(R"({"turn":128,"tilt":85,"dim_after":-1,"off_after":5999,"to_base":2,"search":"","dark":false,"hidden":8,"spoken":2})", n) &&
              n.baseYaw == -HEAD_YAW_MAX && n.basePitch == HEAD_PITCH_MAX && n.dimAfter == WAIT_NEVER && n.offAfter == WAIT_MAX && n.goesToBase(APP_PRINTER) && !n.goesToBase(APP_AI) &&
              n.openaiSearch.empty() && !n.dark && !n.visible(APP_NOTES) && n.spokenLanguage() == 2,
          "limits are allowed");
    for (const char* wrong : {R"({"tilt":4})", R"({"tilt":86})", R"({"turn":-129})", R"({"turn":"5"})", R"({"dark":1})", R"({"dim_after":3})",
                              R"({"dim_after":6000})", R"({"off_after":-2})", R"({"model":"x"})", R"({"model":""})", R"({"voice":"x"})",
                              R"({"search":"x"})", R"({"hidden":32})", R"({"language":6})", R"({"cam_delay":31})", R"({"cam_light":-3})", R"({"cam_effect":4})", R"({"cam_sound":1})", R"({"bright":0})", R"({"listen":1e99})", R"({"listen":4.5})"}) {
        Config x;
        check(!apply(wrong, x), std::string("rejected: ") + wrong);
    }
    std::cout << bad << " failed\n";
    return bad != 0;
}
