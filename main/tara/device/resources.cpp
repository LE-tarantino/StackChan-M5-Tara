// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#include "resources.h"
#include <cstring>
#include <esp_log.h>
#include <esp_partition.h>
#include <esp_rom_crc.h>

static const char* TAG = "resources";

namespace {
// The layout of tools/pack_resources.py, little endian. The entries follow the header.
struct Header {
    char magic[8];
    uint32_t count;
    uint32_t size;  // of everything behind the header
    uint32_t crc;   // of that
};
struct Entry {
    char name[24];
    uint32_t start;  // from the beginning of the partition
    uint32_t size;
};
}  // namespace

static constexpr char MAGIC[8] = {'T', 'A', 'R', 'A', 'R', 'E', 'S', '1'};

static const uint8_t* map()
{
    const esp_partition_t* partition = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, "assets");
    Header header;
    if (!partition || esp_partition_read(partition, 0, &header, sizeof(header)) != ESP_OK) return nullptr;
    if (memcmp(header.magic, MAGIC, sizeof(MAGIC)) != 0 || header.size > partition->size - sizeof(header) ||
        header.count > header.size / sizeof(Entry)) {
        ESP_LOGE(TAG, "The partition does not belong to this firmware, please flash all of it");
        return nullptr;
    }
    const void* start = nullptr;
    esp_partition_mmap_handle_t handle;
    const esp_err_t err =
        esp_partition_mmap(partition, 0, sizeof(header) + header.size, ESP_PARTITION_MMAP_DATA, &start, &handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Not readable: %s", esp_err_to_name(err));
        return nullptr;
    }
    const auto* bytes = static_cast<const uint8_t*>(start);
    if (esp_rom_crc32_le(0, bytes + sizeof(header), header.size) != header.crc) {
        ESP_LOGE(TAG, "The partition is damaged, please flash it again");
        esp_partition_munmap(handle);
        return nullptr;
    }
    return bytes;
}

std::optional<std::span<const uint8_t>> resources::find(const char* name)
{
    static const uint8_t* const start = map();
    if (!start) return {};
    const auto* header = reinterpret_cast<const Header*>(start);
    const auto* entry  = reinterpret_cast<const Entry*>(header + 1);
    const uint32_t end = sizeof(Header) + header->size;
    for (uint32_t i = 0; i < header->count; i++, entry++) {
        if (strncmp(entry->name, name, sizeof(entry->name)) == 0 && entry->start <= end && entry->size <= end - entry->start) {
            return std::span(start + entry->start, entry->size);
        }
    }
    ESP_LOGE(TAG, "%s is missing", name);
    return {};
}
