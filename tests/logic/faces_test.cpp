// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#include <ai/faces.h>
#include <iostream>
#include <set>
#include <string>

static int bad;
static void ck(const std::string& name, bool ok)
{
    std::cout << (ok ? "ok " : "FAILED ") << name << "\n";
    bad += !ok;
}

static void text(const char* sentence, const char* expected)
{
    const Face* face        = faceForText(sentence);
    const std::string found = face ? face->name : "";
    ck(std::string(sentence) + " -> " + (found.empty() ? "nothing" : found), found == expected);
}

int main()
{
    std::set<std::string> names;
    int idle = 0, model = 0;
    for (const Face& f : faces()) {
        names.insert(f.name);
        idle += f.idleWeight > 0;
        model += f.forModel;
        ck(std::string(f.name) + ": values within the limits, shown long enough",
           f.size >= -100 && f.size <= 100 && f.leftOpen <= 100 && f.rightOpen <= 100 && f.mouthOpen <= 100 &&
               (f.idleWeight == 0 || f.idleMs >= 500));
    }
    ck("every name once", names.size() == faces().size());
    ck("the first one is neutral", std::string(faces().front().name) == "neutral" && faces().front().idleWeight == 0);
    ck("plenty to choose from", idle >= 10 && model >= 12);
    // Names that the application uses itself
    ck("known to the application", findFace("thinking") && findFace("curious") && findFace("tired") && !findFace("robot_2"));

    text("Vielen Dank, das war's.", "happy");
    text("Leider ist das Tor noch offen, danke.", "sad");
    text("ÜBERRASCHUNG", "surprised");
    text("Das weiß ich nicht.", "doubtful");
    text("Ich bin müde", "tired");
    text("Erzähl mir einen Witz", "laughing");
    text("Du bist süß!", "shy");
    text("I'm sorry, the printer is offline.", "sad");
    text("I’m sorry", "sad");
    text("Je t’aime", "loving");
    text("C'est génial !", "happy");
    text("¡Hola!", "happy");
    text("Er sagte: „Danke“", "happy");
    text("Lo siento, no puedo.", "sad");
    text("Olá! Tudo bem?", "happy");
    text("Obrigado, está perfeito.", "happy");
    text("Infelizmente não consigo.", "sad");
    text("Eu não sei.", "doubtful");
    text("Er druckt gerade noch.", "");
    text("Sadler's Wells", "");
    text("The Holland trip", "");
    text("", "");
    std::cout << (bad ? "failed\n" : "all good\n");
    return bad != 0;
}
