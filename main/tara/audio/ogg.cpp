// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#include "ogg.h"
#include <cstdint>

std::vector<std::string> oggPackets(std::string_view file)
{
    constexpr size_t HEADER = 27;
    std::vector<std::string> packets;
    std::string open;  // a packet may go on in the next page
    while (file.size() >= HEADER && file.starts_with("OggS")) {
        const size_t segments = static_cast<uint8_t>(file[HEADER - 1]);
        if (file.size() < HEADER + segments) break;
        const std::string_view sizes = file.substr(HEADER, segments);
        file.remove_prefix(HEADER + segments);
        for (const char c : sizes) {
            const size_t size = static_cast<uint8_t>(c);
            if (file.size() < size) return packets;
            open += file.substr(0, size);
            file.remove_prefix(size);
            if (size == 255) continue;  // only a shorter segment ends the packet
            packets.push_back(std::move(open));
            open.clear();
        }
    }
    return packets;
}

int opusPreSkip(std::string_view head)
{
    if (head.size() < 19 || !head.starts_with("OpusHead")) return 0;
    return static_cast<uint8_t>(head[10]) | static_cast<uint8_t>(head[11]) << 8;
}
