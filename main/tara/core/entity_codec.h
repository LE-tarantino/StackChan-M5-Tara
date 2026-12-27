// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// Compact storage of the entity IDs. They only consist of lower-case letters, digits, dot and underscore, six bits per
// character are enough. The settings memory has only 16 KB and needs room for both versions when something changes.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

inline constexpr char ENTITY_CHARS[] = "\nabcdefghijklmnopqrstuvwxyz0123456789._";  // newline separates the IDs

inline bool validEntity(const std::string& id)
{
    const size_t dot = id.find('.');
    if (id.size() > 120 || dot == std::string::npos || dot == 0 || dot + 1 == id.size()) return false;
    return id.find_first_not_of(ENTITY_CHARS + 1) == std::string::npos;
}

inline std::string packEntities(const std::vector<std::string>& entities)
{
    static const std::string chars = ENTITY_CHARS;
    std::string out                = "\x01";  // version of the format
    uint32_t bits                  = 0;
    int count                      = 0;
    auto put                       = [&](char c) {
        bits = bits << 6 | chars.find(c);
        count += 6;
        while (count >= 8) out += static_cast<char>(bits >> (count -= 8));
    };
    for (const auto& id : entities) {
        for (char c : id) put(c);
        put('\n');
    }
    if (count > 0) out += static_cast<char>(bits << (8 - count));
    return out;
}

inline std::vector<std::string> unpackEntities(const std::string& packed)
{
    std::vector<std::string> entities;
    if (packed.empty() || packed[0] != 1) return entities;
    std::string id;
    uint32_t bits = 0;
    int count     = 0;
    for (size_t i = 1; i < packed.size(); i++) {
        bits = bits << 8 | static_cast<unsigned char>(packed[i]);
        count += 8;
        while (count >= 6) {
            const size_t c = bits >> (count -= 6) & 63;
            if (c >= sizeof(ENTITY_CHARS) - 1) return entities;
            if (c) {
                id += ENTITY_CHARS[c];
            } else {
                if (validEntity(id)) entities.push_back(id);
                id.clear();
            }
        }
    }
    return entities;
}
