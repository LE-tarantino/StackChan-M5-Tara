// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// The tools of the AI: description for the model and check of what it sends
#include "ai/tools.h"
#include <iostream>

static int bad;
static void check(const char* name, bool ok)
{
    std::cout << (ok ? "ok     " : "FAILED ") << name << "\n";
    bad += !ok;
}

int main()
{
    tools::add({.name        = "move",
                .description = "x",
                .parameters  = {{"yaw", ToolParameter::Number, {}, -128, 128},
                                {"speed", ToolParameter::Number, 150, 100, 1000},
                                {"text", ToolParameter::Text, "hi"},
                                {"on", ToolParameter::Switch, false}}});
    tools::add({.name = "other"});
    const Tool* move = tools::find("move");
    check("found", tools::all().size() == 2 && move && move->name == "move" && !tools::find("mov"));

    JsonDocument doc;
    tools::describe(*move, doc.to<JsonObject>());
    std::string text;
    serializeJson(doc, text);
    check("described", text == R"({"type":"object","properties":{"yaw":{"type":"integer","minimum":-128,"maximum":128},)"
                               R"("speed":{"type":"integer","minimum":100,"maximum":1000,"default":150},"text":{"type":"string","default":"hi"},)"
                               R"("on":{"type":"boolean","default":false}},"required":["yaw"]})");
    auto run = [&](const char* json) {
        JsonDocument in, out;
        deserializeJson(in, json);
        const std::string error = tools::check(*move, in.as<JsonObjectConst>(), out.to<JsonObject>());
        std::string s;
        serializeJson(out, s);
        return error.empty() ? s : error;
    };
    check("usual values", run(R"({"yaw":30.0,"extra":1})") == R"({"yaw":30,"speed":150,"text":"hi","on":false})");
    check("given values", run(R"({"yaw":-128,"speed":1000,"text":"a","on":true})") == R"({"yaw":-128,"speed":1000,"text":"a","on":true})");
    check("missing", run("{}") == "Missing argument: yaw");
    check("too large", run(R"({"yaw":129})") == "yaw must be between -128 and 128" && run(R"({"yaw":1e30})").find("between") != std::string::npos);
    check("wrong type", run(R"({"yaw":"5"})").starts_with("Wrong type") && run(R"({"yaw":1,"on":1})").starts_with("Wrong type"));
    std::cout << bad << " failed\n";
    return bad;
}
