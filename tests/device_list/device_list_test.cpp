// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// The selection list of the setup page with thousands of devices: right content, and little internal memory.
// This is where the device once ran out of internal memory, because every short text was a block of its own there.
#include "home/home_areas.h"
#include "core/big_json.h"
#include <algorithm>
#include <cstring>
#include <iostream>
#include <string>
#include <vector>

extern "C" {
void* __libc_malloc(size_t);
void __libc_free(void*);
}

// Like ESP-IDF: blocks of up to 512 bytes are internal (rounded to 4, plus 8 bytes for their management), whatever is
// explicitly in PSRAM does not count.
static long inside, peak;

struct Head {
    size_t size;
    long external;
};

static long cost(size_t size)
{
    return static_cast<long>((size + 3) / 4 * 4 + 8);
}

static void* take(size_t size, bool external)
{
    auto* head = static_cast<Head*>(__libc_malloc(size + sizeof(Head)));
    *head      = {size, external || size > 512};
    if (!head->external) {
        inside += cost(size);
        peak = std::max(peak, inside);
    }
    return head + 1;
}

static void give(void* p)
{
    if (!p) return;
    auto* head = static_cast<Head*>(p) - 1;
    if (!head->external) inside -= cost(head->size);
    __libc_free(head);
}

void* operator new(size_t size)
{
    return take(size, false);
}
void operator delete(void* p) noexcept
{
    give(p);
}
void operator delete(void* p, size_t) noexcept
{
    give(p);
}
void* heap_caps_malloc(size_t size, int)
{
    return take(size, true);
}
void heap_caps_free(void* p)
{
    give(p);
}
void* heap_caps_realloc(void* p, size_t size, int)
{
    void* fresh = take(size, true);
    if (p) memcpy(fresh, p, std::min(size, (static_cast<Head*>(p) - 1)->size));
    give(p);
    return fresh;
}

static int failed;

static void check(bool ok, const char* what)
{
    std::cout << (ok ? "ok     " : "FAILED ") << what << "\n";
    failed += !ok;
}

static void house(int count)
{
    static const char* const DOMAINS[] = {"light", "sensor", "binary_sensor", "update", "switch", "cover", "number"};
    JsonDocument areas, states;
    std::vector<JsonArray> visible, hidden;
    for (int i = 0; i < 15; i++) {
        JsonArray room = areas.add<JsonArray>();
        room.add(i < 8 ? "Ground floor" : "");
        room.add("Room " + std::to_string(i));
        visible.push_back(room.add<JsonArray>());
        hidden.push_back(room.add<JsonArray>());
    }
    int expected = 0;
    for (int i = 0; i < count; i++) {
        const std::string id = std::string(DOMAINS[i % 7]) + ".example_device_with_a_name_" + std::to_string(i);
        JsonObject state     = states.add<JsonObject>();
        state["entity_id"]   = id;
        state["state"]       = "on";
        state["attributes"]["friendly_name"] = "Example \"device\" number " + std::to_string(i);

        const bool hide = i % 5 && i % 11 == 0;
        if (i % 5) (hide ? hidden : visible)[i % 15].add(id);
        expected += !hide && i % 7 != 3 && i % 7 != 6;  // "update" and "number" are of no use here
    }
    std::string areasText, statesText;
    serializeJson(areas, areasText);
    serializeJson(states, statesText);
    areas.clear();
    states.clear();

    const long before = inside;
    peak              = inside;
    std::string list;
    {
        JsonDocument answer(bigJson());
        deserializeJson(answer, areasText);
        list = deviceChoice(answer.as<JsonVariantConst>(), std::move(statesText));
    }
    const long used = peak - before;
    std::cout << count << " devices, at most " << used / 1024 << " KB internal\n";

    JsonDocument result;
    check(!deserializeJson(result, list) && result["rooms"].size() == 15, "valid list with all rooms");
    check(static_cast<int>(result["devices"].size()) == expected, "useful and visible devices only");
    const JsonVariantConst second = result["devices"][1];
    check(second[0] == "sensor.example_device_with_a_name_1" && second[1] == "Example \"device\" number 1" &&
              second[2] == 1,
          "ID, name and room");
    check(used < 24 * 1024, "little internal memory");
}

int main()
{
    for (int count : {300, 1000, 4000}) house(count);
    const auto choice = [](const char* states) { return deviceChoice(JsonDocument().as<JsonVariantConst>(), states); };
    check(choice(R"([{"entity_id":"light.a"}])") == R"({"rooms":[],"devices":[["light.a","light.a"]]})",
          "without rooms");
    check(choice("[]") == R"({"rooms":[],"devices":[]})", "empty");
    check(choice(R"([{"entity)").empty(), "cut off");
    check(choice("{}").empty(), "not a list");
    std::cout << failed << " failed\n";
    return failed;
}
