// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#include "faces.h"
#include <cctype>
#include <string>

using stackchan::avatar::Emotion;

static const Face FACES[] = {
    {.name = "neutral", .emotion = Emotion::Neutral},
    {.name = "happy", .emotion = Emotion::Happy, .size = 20, .idleWeight = 5, .idleMs = 3500},
    {.name = "laughing", .emotion = Emotion::Happy, .size = 50, .lookY = -20, .mouthOpen = 60, .idleWeight = 2, .idleMs = 1800},
    {.name = "loving", .emotion = Emotion::Happy, .size = 30, .extra = FaceExtra::Heart, .idleWeight = 1, .idleMs = 3000},
    {.name = "shy", .emotion = Emotion::Neutral, .leftOpen = 80, .rightOpen = 80, .lookX = -45, .lookY = 50, .mouthTurn = 25,
     .extra = FaceExtra::Blush, .idleWeight = 2, .idleMs = 3000},
    {.name = "winking", .emotion = Emotion::Neutral, .size = 15, .rightOpen = 25, .mouthTurn = -50, .idleWeight = 4, .idleMs = 700},
    {.name = "surprised", .emotion = Emotion::Neutral, .size = 90, .lookY = -30, .mouthOpen = 45, .idleWeight = 2, .idleMs = 1500},
    {.name = "curious", .emotion = Emotion::Neutral, .size = 55, .lookX = 50, .lookY = -30, .mouthTurn = 30, .idleWeight = 5, .idleMs = 3000},
    {.name = "thinking", .emotion = Emotion::Doubt, .size = 10, .lookX = -70, .lookY = -80, .mouthTurn = -20, .idleWeight = 4, .idleMs = 3500},
    {.name = "doubtful", .emotion = Emotion::Doubt, .leftOpen = 55, .rightOpen = 95, .mouthTurn = -60, .idleWeight = 3, .idleMs = 2500},
    {.name = "bored", .emotion = Emotion::Doubt, .leftOpen = 50, .rightOpen = 50, .lookX = 60, .lookY = 10, .idleWeight = 3, .idleMs = 3500},
    {.name = "sad", .emotion = Emotion::Sad, .lookY = 40, .idleWeight = 1, .idleMs = 2500},
    {.name = "worried", .emotion = Emotion::Sad, .size = 50, .lookY = -10, .mouthOpen = 15},
    {.name = "angry", .emotion = Emotion::Angry, .size = 25},
    {.name = "tired", .emotion = Emotion::Sleepy, .lookY = 40, .idleWeight = 3, .idleMs = 4000},
    {.name = "dizzy", .emotion = Emotion::Neutral, .mouthTurn = 40, .mouthOpen = 30, .extra = FaceExtra::Dizzy},
    // Only by itself while waiting
    {.name = "yawning", .emotion = Emotion::Sleepy, .leftOpen = 12, .rightOpen = 12, .lookY = -30, .mouthOpen = 90, .idleWeight = 2,
     .idleMs = 1800, .forModel = false},
};

std::span<const Face> faces()
{
    return FACES;
}

const Face* findFace(std::string_view name)
{
    for (const Face& face : FACES) {
        if (name == face.name) return &face;
    }
    return nullptr;
}

// Beginnings of words in German, English, French, Spanish and Portuguese, a space at the end stands for the end of the word. The
// first line that matches wins, so "leider" counts more than "danke".
static const struct {
    const char* face;
    const char* words[40];
} WORDS[] = {
    {"loving", {"ich liebe dich", "hab dich lieb", "i love you", "je t'aime", "te quiero", "te amo", "amo-te", "adoro-te"}},
    {"shy", {"du bist süß", "du bist niedlich", "you are cute", "you're cute", "tu es mignon", "tu es adorable", "eres adorable", "eres lind", "és fof", "você é fof", "és querid"}},
    {"laughing", {"haha", "hihi", "witz", "lustig", "joke", "funny", "blague", "drôle", "rigol", "chiste", "gracios", "jaja", "piada", "engraçad"}},
    {"angry", {"wütend", "blöd", "idiot", "angry", "furious", "stupid", "en colère", "furieu", "enfadad", "furios", "estúpid", "zangad"}},
    {"worried", {"vorsicht", "gefahr", "gefähr", "angst", "careful", "warning", "danger", "afraid", "peur ", "peligr", "cuidado", "miedo", "perig", "medo "}},
    {"sad", {"traurig", "leider", "tut mir leid", "einsam", "schade ", "sad ", "unfortunately", "i'm sorry", "i am sorry", "lonely", "triste",
             "malheureusement", "désolé", "lo siento", "lamentablemente", "por desgracia", "infelizmente", "lamento", "sinto muito", "sozinh"}},
    {"tired", {"müde", "gute nacht", "schlaf gut", "tired", "good night", "sleep well", "fatigué", "bonne nuit", "cansad", "buenas noches", "boa noite", "dorme bem"}},
    {"surprised", {"wow", "wahnsinn", "unglaublich", "überrasch", "incredib", "unbelievabl", "amazing", "surpris", "incroyabl", "increíbl",
                   "sorprend", "incríve", "inacreditáve", "surpreend", "uau "}},
    {"doubtful", {"vielleicht", "nicht sicher", "weiß ich nicht", "weiß nicht", "weiß es nicht", "maybe", "not sure", "don't know", "peut-être",
                  "je ne sais pas", "quizá", "no sé ", "no estoy segur", "talvez", "não sei", "não tenho a certeza", "não tenho certeza"}},
    {"happy", {"dank", "gern", "super", "toll", "prima", "klasse", "freut mich", "freue mich", "perfekt", "glückwunsch", "hallo", "guten morgen",
               "great", "thank", "glad", "happy", "perfect", "congrat", "hello", "good morning", "merci", "parfait", "génial", "félicit", "bonjour",
               "gracias", "genial", "feliz", "felic", "hola ", "obrigad", "perfeit", "parabéns", "bom dia", "olá "}},
};

std::string plainWords(std::string_view text)
{
    // Every separator becomes a space, so that words can be compared as a whole. Bytes from 0x80 belong to umlauts,
    // except for the curved apostrophe
    std::string plain = " ";
    for (size_t i = 0; i < text.size(); i++) {
        const unsigned char c = text[i];
        if (text.substr(i, 3) == "’") {
            plain += '\'';
            i += 2;
        } else if (text.substr(i, 2) == "Ü") {
            plain += "ü";
            i++;
        } else if (c == 0xC2 || text.substr(i, 2) == "\xE2\x80") {  // ¡ ¿ « » and curved quotation marks
            if (plain.back() != ' ') plain += ' ';
            i += c == 0xC2 ? 1 : 2;
        } else if (c >= 0x80 || std::isalnum(c) || c == '\'' || c == '-') {
            plain += static_cast<char>(std::tolower(c));
        } else if (plain.back() != ' ') {
            plain += ' ';
        }
    }
    if (plain.back() != ' ') plain += ' ';
    return plain;
}

const Face* faceForText(std::string_view text)
{
    const std::string plain = plainWords(text);
    for (const auto& line : WORDS) {
        for (const char* word : line.words) {
            if (!word) break;
            if (plain.find(std::string(" ") + word) != std::string::npos) return findFace(line.face);
        }
    }
    return nullptr;
}
