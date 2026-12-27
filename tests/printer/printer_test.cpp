// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// Recognition, choice of the user and evaluation for different printers. The answers in samples/ are made up. Their shape
// follows the documentation of Klipper, Moonraker, Happy Hare, AFC and Spoolman, the names of the objects common
// configurations.
#include "printer/moonraker_parse.h"
#include "printer/printer_layout.h"
#include <cstdio>
#include <fstream>
#include <memory>
#include <sstream>

static int failed = 0;
static void check(const std::string& what, bool ok)
{
    printf("%s %s\n", ok ? "ok    " : "FAILED", what.c_str());
    failed += !ok;
}

static std::string plain(const std::string& text)
{
    return text;
}

struct Sample {
    JsonDocument doc;
    std::vector<std::string> objects;
    PrinterLayout layout;
    std::unique_ptr<PrinterState> state = std::make_unique<PrinterState>();
    bool complete = false;

    Sample(const std::string& folder, const std::string& name, const std::string& choice = "")
    {
        std::ifstream file(folder + "/" + name + ".json");
        deserializeJson(doc, file);
        const std::string list = text("objects");
        complete               = parseObjects(list.data(), list.size(), objects);
        layout                 = detectLayout(objects);
        applyChoice(choice, layout);
        const std::string status = text("status");
        complete &= parseStatus(status.data(), status.size(), layout, *state);
        check("== " + name + (choice.empty() ? "" : ", own choice"), complete);
    }
    std::string text(const char* part)
    {
        std::string out;
        serializeJson(doc[part], out);
        return out;
    }
    // Everything the app displays has to be in the query, too
    bool asks(const std::string& part) { return statusQuery(layout, plain).find(part) != std::string::npos; }
    std::string readings()
    {
        std::ostringstream out;
        for (int i = 0; i < state->values; i++) {
            const Value& v = state->value[i];
            out << (i ? " " : "") << (v.role == Role::None ? v.name : "#" + std::to_string(static_cast<int>(v.role))) << "="
                << v.value;
        }
        return out.str();
    }
};

static std::string choice(const char* json, bool& ok)
{
    JsonDocument doc;
    deserializeJson(doc, json);
    std::string out;
    ok = validChoice(doc.as<JsonVariantConst>(), out);
    return out;
}

static void recognition(const std::string& folder)
{
    {
        Sample s(folder, "minimal");
        check("bed and fan, nothing that does not exist", s.readings() == "#1=60.2 #3=0" && std::isnan(s.state->speed) && s.state->nozzles == 1);
        check("no light, no layers", !s.state->lightKnown && s.state->layers == -1 && s.layout.light.empty());
        check("without macros Spoolman is asked", s.layout.source == SpoolSource::Spoolman && wantsActiveSpool(s.layout, *s.state));
    }
    {
        Sample s(folder, "enclosed");
        check("chamber and case fan by their names", s.readings() == "#1=60.2 #2=44.7 #3=0.4 #4=0.6" && s.state->speed > 182);
        check("the light of the case, not the one of the print head",
              s.layout.light == "neopixel case_light" && s.state->lightKnown && s.state->light);
        check("the bed is heating, a sensor never is", s.state->value[0].target == 60 && std::isnan(s.state->value[1].target));
        check("progress of the slicer", std::abs(s.state->progress - 0.31f) < 0.001f && s.state->job == Job::Printing);
        check("query", s.asks("heater_bed=target,temperature") && s.asks("neopixel case_light=color_data") &&
                           s.asks("motion_report=live_velocity") && !s.asks("raspberry"));
    }
    {
        Sample s(folder, "named_fans");
        check("freely named fans", s.readings() == "#1=60.2 #2=48 #3=1 #4=0.7 auxiliary cooling fan=0.3");
        check("heated chamber", s.state->value[1].target == 50);
        check("light on an output", s.layout.light == "output_pin caselight" && s.state->light);
        check("progress of the file without a slicer value", s.state->progress == 0.25f && s.state->job == Job::Paused);
    }
    {
        Sample s(folder, "toolchanger");
        PrinterState& p = *s.state;
        check("five heads, the second is active", p.nozzles == 5 && p.activeNozzle == 1 && p.activeSpool == 1);
        check("spools of the macros", p.spools == 5 && !strcmp(p.filament[2].name, "T2") && p.filament[1].spoolId == 7 &&
                                          p.filament[2].spoolId == 8 && p.filament[0].exists && !p.filament[4].exists);
        check("no commands for the feeder", !p.canFeed);
        SpoolBook book;
        book.apply(s.layout, p);
        check("asks for the first spool", book.missing(p) == 7 && spoolRequest(7).find("/v1/spool/7\"") != std::string::npos);
        const std::string answer =
            R"({"result":{"response":{"id":7,"filament":{"name":"Reactor Red","vendor":{"name":"Fusion"},"material":"PLA","color_hex":"BD0B0B"},"remaining_weight":950.4},"error":null}})";
        Filament f;
        check("answer of Spoolman", parseSpool(answer.data(), answer.size(), f) && f.color == 0xBD0B0B && f.weight > 950);
        book.store(7, true, f);
        book.apply(s.layout, p);
        check("completed", !strcmp(p.filament[1].type, "PLA") && !strcmp(p.filament[1].vendor, "Fusion") &&
                               p.filament[1].hasColor && p.filament[1].color == 0xBD0B0B && p.filament[1].weight > 950);
        for (int i = 0; i < 3; i++) book.store(8, false, {});
        check("gives up after three attempts", book.missing(p) == 9);
        const std::string gone = R"({"result":{"response":null,"error":{"status_code":404,"message":"No spool"}}})";
        check("deleted spool", !parseSpool(gone.data(), gone.size(), f));
        const std::string two = R"({"result":{"filament":{"material":"PLA","multi_color_hexes":"FF0000,00FF00,0000FF"}}})";
        check("several colors, older Moonraker",
              parseSpool(two.data(), two.size(), f) && f.color == 0xFF0000 && f.color2 == 0x00FF00 && f.weight < 0);
    }
    {
        Sample s(folder, "happy_hare");
        PrinterState& p = *s.state;
        check("six gates, the third is loaded", s.layout.source == SpoolSource::HappyHare && p.spools == 6 && p.activeSpool == 2);
        check("colors as hex and by name", p.filament[0].color == 0xFFFFFF && p.filament[1].color == 0x00AA00 &&
                                               p.filament[2].hasColor && p.filament[2].color == 0x0000FF);
        check("empty, unknown with and without material",
              !p.filament[3].exists && p.filament[4].exists && !p.filament[4].hasColor && !p.filament[5].exists);
        check("weight unknown", p.filament[0].weight == -1 && p.filament[0].spoolId == 3 && p.filament[1].spoolId == 0);
    }
    {
        Sample s(folder, "afc");
        PrinterState& p = *s.state;
        check("four lanes", s.layout.source == SpoolSource::Afc && p.spools == 4 && p.activeSpool == 1 &&
                                !strcmp(p.filament[1].name, "lane2") && p.filament[1].color == 0xFDD835);
        check("empty lane and weight", !p.filament[2].exists && p.filament[2].weight == -1 && p.filament[0].weight > 812);
    }
    {
        // Active spool of Moonraker
        Sample s(folder, "minimal");
        SpoolBook book;
        const std::string answer = R"({"result":{"spool_id":4}})", none = R"({"result":{"spool_id":null}})";
        check("active spool", parseActiveSpool(answer.data(), answer.size(), book.active) && book.active == 4);
        book.activeKnown = true;
        book.apply(s.layout, *s.state);
        check("shown as the only one", s.state->spools == 1 && s.state->filament[0].exists && book.missing(*s.state) == 4);
        check("no active spool", parseActiveSpool(none.data(), none.size(), book.active) && book.active == 0);
        const std::string error = R"({"error":{"code":404,"message":"Not Found"}})";
        check("without Spoolman", !parseActiveSpool(error.data(), error.size(), book.active));
    }
}

// The Snapmaker U1 is the printer the app was made for
static void snapmaker()
{
    const PrinterLayout l = detectLayout({"toolhead", "led other_light", "fan_generic e1_fan", "extruder",
        "extruder1", "extruder2", "extruder3", "heater_bed", "fan", "temperature_sensor cavity",
        "fan_generic exhaust", "fan_generic cavity_fan", "led cavity_led", "print_task_config", "mmu", "filament_feed left",
        "filament_feed right"});
    PrinterLayout guess = guessLayout();
    check("== Snapmaker U1", l.heads.size() == 4 && l.source == SpoolSource::U1 && l.spoolObjects.size() == 2);
    check("the same as without the list of objects", guess.guessed && guess.id() == l.id());
    check("chamber, case fan and light", l.readings[1].object == "temperature_sensor cavity" && l.readings.size() == 4 &&
                                             l.readings[3].object == "fan_generic cavity_fan" && l.light == "led cavity_led");
    const PrinterLayout heated = detectLayout({"print_task_config", "temperature_sensor cavity", "heater_generic cavity"});
    check("a heater of the chamber comes before the sensor", heated.readings.at(0).object == "heater_generic cavity");
    const std::string q = statusQuery(l, plain);
    check("query", q.find("&filament_feed left&filament_feed right") != std::string::npos && q.find("filament_exist") != std::string::npos);
}

// "j12345 h1.../1" -> the type and the slots of every page
static std::string pages(const PrinterState& s)
{
    std::string out;
    for (int i = 0; i < s.pages; i++) {
        const int kind = static_cast<int>(s.page[i].type);
        out += (i ? " " : "") + std::string(1, "jhrfa"[kind]);
        for (int k = 0; k < PAGE_SLOTS[kind]; k++) out += (k ? "," : "") + std::to_string(s.page[i].slot[k]);
    }
    return out;
}

static void automaticPages()
{
    auto state       = std::make_unique<PrinterState>();
    PrinterState& s  = *state;
    s.nozzles = 5, s.values = 4, s.spools = 5;
    arrangePages(s);
    check("== automatic pages", pages(s) == "j1,2,3,4,5 h1,2,3,4,1,2,3,4,0 h5,0,0,0,1,2,3,4,0 f1,2,3,4 f5,0,0,0 a1,2,3,4");
    s.nozzles = 1, s.values = 7, s.spools = 0;
    arrangePages(s);
    check("more readings than one row", pages(s) == "j1,2,3,4,5 h1,0,0,0,1,2,3,4,5 r6,7,0,0,0,0,0,0,0,0 a1,2,3,4");
    s.nozzles = s.values = 0;
    arrangePages(s);
    check("nothing known", pages(s) == "j1,2,3,4,5 r0,0,0,0,0,0,0,0,0,0 a1,2,3,4");
    s.nozzles = s.spools = 16, s.values = MAX_VALUES;
    arrangePages(s);
    check("everything fits", s.pages <= MAX_PAGES && s.page[s.pages - 1].type == PageType::Keys);
}

static void ownPages(const std::string& folder)
{
    bool ok;
    std::string c = choice(
        R"({"p":[["a","stop","",["gcode_macro PARK","Park"],"gcode_macro CLEAN_NOZZLE"],
          ["j",["bme280 enclosure","humidity","p","Humidity"],"end","",["heater_bed","temperature","t",""],"speed"],
          ["h",["extruder","Left"],"","heater_generic dryer","",["fan_generic nevermore_fan","rpm","n",""],["filament_switch_sensor runout","filament_detected","b","Filament"]],
          ["r","",["toolhead","position.2","n","Z"],["heater_bed","temperature","t",""],["temperature_sensor gone","temperature","t","Gone"],"",""],
          ["f",["Spool","print_stats|state","","","filament_switch_sensor runout|filament_detected",0]]],
          "l":"output_pin enabled_pin"})",
        ok);
    check("== own pages", ok && c == R"({"p":[["a","stop","",["gcode_macro PARK","Park"],"gcode_macro CLEAN_NOZZLE"],["j",["bme280 enclosure","humidity","p","Humidity"],"end","",["heater_bed","temperature","t"],"speed"],["h",["extruder","Left"],"","heater_generic dryer","",["fan_generic nevermore_fan","rpm","n"],["filament_switch_sensor runout","filament_detected","b","Filament"]],["r","",["toolhead","position.2","n","Z"],2,["temperature_sensor gone","temperature","t","Gone"]],["f",["Spool","print_stats|state","","","filament_switch_sensor runout|filament_detected"]]],"l":"output_pin enabled_pin"})");
    bool again;
    check("the stored form is valid and stays the same", choice(c.c_str(), again) == c && again);
    Sample s(folder, "enclosed", c);
    PrinterState& p = *s.state;
    check("own order of the pages and fields", pages(p) == "a4,0,5,6 j6,5,0,7,1 h1,0,2,0,3,4,0,0,0 r0,5,2,6,0,0,0,0,0,0 f1,0,0,0");
    check("readings of all pages", s.readings() == "Humidity=18.3 #1=60.2 rpm=4100 Filament=1 Z=5.2 Gone=nan");
    check("names of the heads", !strcmp(p.nozzleName[0], "Left") && p.nozzle[0] > 245 && !strcmp(p.nozzleName[1], "dryer") && p.activeNozzle == 0);
    check("macros", p.macros == 2 && !strcmp(p.macro[0].name, "Park") && !strcmp(p.macro[1].name, "CLEAN NOZZLE") &&
                        !strcmp(p.macro[1].object, "gcode_macro CLEAN_NOZZLE"));
    check("own spool", p.spools == 1 && p.filament[0].exists && !strcmp(p.filament[0].type, "printing") && !p.filament[0].hasColor);
    check("own light", !strcmp(p.lightObject, "output_pin enabled_pin") && p.light);
    check("query", s.asks("toolhead=extruder,position") && s.asks("bme280 enclosure=humidity") &&
                       s.asks("filament_switch_sensor runout=filament_detected") && !s.asks("PARK"));
    const uint32_t before = p.layout;
    // Icons of the keys
    c = choice(R"({"p":[["a",["light","x",3],["gcode_macro PARK","",12],["gcode_macro CLEAN_NOZZLE","Clean",68],["stop","",0]]]})", ok);
    check("keys with icons", ok && c == R"({"p":[["a",["light","",3],["gcode_macro PARK","",12],["gcode_macro CLEAN_NOZZLE","Clean",68],"stop"]]})" &&
                                 choice(c.c_str(), again) == c && again);
    Sample icons(folder, "enclosed", c);
    const PageSpec& keys = icons.state->page[0];
    check("icons reach the state", pages(*icons.state) == "a1,5,6,4" && keys.icon[0] == 3 && keys.icon[1] == 12 && keys.icon[2] == 68 && !keys.icon[3] &&
                                       !strcmp(icons.state->macro[0].name, "PARK") && !strcmp(icons.state->macro[1].name, "Clean"));
    c = choice(R"({"l":""})", ok);
    Sample part(folder, "enclosed", c);
    check("only the light is chosen", part.state->values == 4 && !part.state->ownPages && !part.state->lightKnown &&
                                          pages(*part.state) == "j1,2,3,4,5 h1,0,0,0,1,2,3,4,0 a1,2,3,4" && part.state->layout != before);
    c = choice(R"({"p":[["h"]]})", ok);
    Sample empty(folder, "enclosed", c);
    check("a page without anything", ok && empty.state->nozzles == 0 && empty.state->values == 0 && empty.state->pages == 1);

    // Recognized spools in another order, one with a value of its own
    c = choice(R"({"p":[["f",3,["Mine","print_stats|state","","","",1],["","","","","",2],9]]})", ok);
    check("spools with only a number are short", ok && c == R"({"p":[["f",3,["Mine","print_stats|state","","","",1],2,9]]})");
    Sample hare(folder, "happy_hare", c);
    PrinterState& h = *hare.state;
    check("own order of the recognized spools", h.spools == 4 && h.activeSpool == 0 && h.filament[0].color == 0x0000FF && !strcmp(h.filament[1].name, "Mine") &&
                                      h.filament[1].color == 0xFFFFFF && h.filament[1].spoolId == 3 && h.filament[2].color == 0x00AA00 && !h.filament[3].exists);
    Sample spoolman(folder, "minimal", choice(R"({"p":[["f",1]]})", ok));
    SpoolBook book;
    book.active = 4, book.activeKnown = true;
    check("the active spool of Spoolman on an own page", wantsActiveSpool(spoolman.layout, *spoolman.state));
    book.apply(spoolman.layout, *spoolman.state);
    check("shown there", spoolman.state->spools == 1 && spoolman.state->filament[0].exists && book.missing(*spoolman.state) == 4);

    check("no choice", choice("{}", ok).empty() && ok && choice(R"({"p":[]})", ok).empty() && ok);
    check("a choice of 1.13 is not taken over", choice(R"({"v":[["fan","speed","f",""]]})", ok).empty() && ok);
    check("name cut between characters", choice(R"({"p":[["h",["extruder","ääääääääääääääää"]]]})", ok) == R"({"p":[["h",["extruder","äääääääääää"]]]})" && ok);
    for (const char* bad : {R"({"p":[["h",["","x"]]]})", R"({"p":[["r",["fan","speed","x",""]]]})", R"({"p":[["r",["fan","sp eed","f",""]]]})",
                            R"({"l":"led a\nM112"})", R"({"l":"led a\"b"})", R"({"p":[["f",["","nobar","","",""]]]})",
                            R"({"p":[["r",["fan",5,"f",""]]]})", R"({"p":[["x"]]})", R"({"p":[["a","light","start","pause","stop","light"]]})",
                            R"({"p":[["a","reboot"]]})", R"({"p":[["a",["light","",69]]]})", R"({"p":[["a",["light","",-1]]]})", R"({"p":[["a",["reboot","",1]]]})",
                             R"({"p":[["a","gcode_macro A\nM112"]]})", R"({"p":[["a","extruder"]]})", R"({"p":[["r",1]]})",
                            R"({"p":[["f",17]]})", R"({"p":[["f",-1]]})", R"({"p":[["j","fast"]]})", R"({"p":[5]})"}) {
        choice(bad, ok);
        check(std::string("refused: ") + bad, !ok);
    }
    std::string many = R"({"p":[["j"])";
    for (int i = 0; i < MAX_PAGES; i++) many += R"(,["a"])";
    choice((many + "]}").c_str(), ok);
    check("too many pages refused", !ok);
    many = R"({"p":[["r")";
    for (int i = 0; i < 10; i++) many += R"(,["a_rather_long_object with_some_name)" + std::to_string(i) + R"(","an_attribute.with.a.path_that_never_ends_at_all","n","Some name of it"])";
    choice((many + "]]}").c_str(), ok);
    const bool one = ok;
    many += R"(],["r")";
    for (int i = 10; i < 20; i++) many += R"(,["a_rather_long_object with_some_name)" + std::to_string(i) + R"(","an_attribute.with.a.path_that_never_ends_at_all","n","Some name of it"])";
    choice((many + "]]}").c_str(), ok);
    check("too long for the memory refused", one && !ok);
    PrinterLayout l;
    applyChoice("broken", l);
    applyChoice(R"({"p":[["h",[]],["r",["fan","speed"],99],["f",[]],[],["a","x"]]})", l);
    check("broken storage does no harm", l.pages.size() == 5);

    // 16 heads and spools, each page with the same five readings, must fit into the memory
    many = R"({"p":[["j","speed","layer","elapsed","left","end"])";
    for (int i = 0; i < 16; i += 4) {
        many += ",[\"h\"";
        for (int k = i; k < i + 4; k++) many += ",\"extruder" + (k ? std::to_string(k) : "") + "\"";
        for (int k = 0; k < 5; k++) many += R"(,["temperature_sensor sensor_)" + std::to_string(k) + R"(","temperature","t","Sensor"])";
        many += "]";
    }
    for (int i = 0; i < 16; i += 4) {
        many += ",[\"f\"";
        for (int k = i; k < i + 4; k++) many += "," + std::to_string(k + 1);
        many += "]";
    }
    c = choice((many + R"(,["a","light","start","pause","stop"]]})").c_str(), ok);
    check("16 heads and spools fit", ok && c.size() < MAX_CHOICE);
    printf("       %u characters\n", static_cast<unsigned>(c.size()));
    PrinterLayout big;
    applyChoice(c, big);
    check("the same readings only once", big.readings.size() == 5 && big.heads.size() == 16 && big.pages.size() == 10);
}

int main(int argc, char** argv)
{
    recognition(argv[1]);
    snapmaker();
    automaticPages();
    ownPages(argv[1]);
    std::vector<std::string> objects;
    const std::string starting = R"({"result":{"objects":["webhooks"]}})";
    check("incomplete object list", !parseObjects(starting.data(), starting.size(), objects));
    check("broken object list", !parseObjects("x", 1, objects));
    printf("%d failed\n", failed);
    return failed;
}
