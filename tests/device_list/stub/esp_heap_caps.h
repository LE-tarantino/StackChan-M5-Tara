// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#pragma once
#include <cstddef>
#define MALLOC_CAP_SPIRAM 1
void* heap_caps_malloc(size_t, int);
void heap_caps_free(void*);
void* heap_caps_realloc(void*, size_t, int);
