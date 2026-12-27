// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

// Decode a PNG preview and store it as RGB565
#pragma once
#include <stddef.h>
#include <stdint.h>

// Whole picture in THUMB_SIZE x THUMB_SIZE
// dark: dark background, then dark objects get a light outline, otherwise light objects a dark one
bool decodeThumbnail(const uint8_t *png, size_t len, uint16_t *out, uint32_t backgroundRgb, bool dark);
// Only the object, as large as possible in ZOOM_W x ZOOM_H
bool decodeZoom(const uint8_t *png, size_t len, uint16_t *out, uint32_t backgroundRgb, bool dark);
