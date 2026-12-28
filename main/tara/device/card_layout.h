// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#pragma once

#include <array>
#include <cstdint>
#include <cstring>

// The first sector of a memory card with one FAT32 partition, as Windows creates it: starting at 1 MB and with an identifier of the
// disk. FatFs starts at sector 63 and leaves the identifier empty.
namespace card {

using Sector = std::array<uint8_t, 512>;

inline constexpr uint32_t PARTITION_START = 2048;
inline constexpr uint32_t TABLE_REST      = 33;  // sectors of a GPT table, behind the first sector and at the end of the card
inline constexpr size_t DISK_ID = 440, FIRST_ENTRY = 446;

inline uint32_t number32(const uint8_t* p)
{
    return p[0] | p[1] << 8 | p[2] << 16 | static_cast<uint32_t>(p[3]) << 24;
}

inline void putNumber32(uint8_t* p, uint32_t value)
{
    for (int i = 0; i < 4; i++) p[i] = value >> (8 * i);
}

inline Sector partitionTable(uint32_t sectors, uint32_t id)
{
    Sector table = {};
    putNumber32(&table[DISK_ID], id ? id : 1);
    // Not bootable, type FAT32 with sector numbers, and the largest values where cylinders and heads used to be
    static constexpr uint8_t HEAD[8] = {0, 0xFE, 0xFF, 0xFF, 0x0C, 0xFE, 0xFF, 0xFF};
    std::memcpy(&table[FIRST_ENTRY], HEAD, sizeof(HEAD));
    putNumber32(&table[FIRST_ENTRY + 8], PARTITION_START);
    putNumber32(&table[FIRST_ENTRY + 12], sectors - PARTITION_START);
    table[510] = 0x55;
    table[511] = 0xAA;
    return table;
}

}  // namespace card
