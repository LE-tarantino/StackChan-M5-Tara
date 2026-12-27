// SPDX-FileCopyrightText: 2026 LE-Tarantino
// SPDX-License-Identifier: MIT

#include "thumbnail.h"
#include "printer_state.h"
#include "u1_lodepng.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#ifdef ESP_PLATFORM
#include <esp_heap_caps.h>
void *lodepng_malloc(size_t size) { return heap_caps_malloc(size, MALLOC_CAP_SPIRAM); }
void *lodepng_realloc(void *ptr, size_t size) { return heap_caps_realloc(ptr, size, MALLOC_CAP_SPIRAM); }
void lodepng_free(void *ptr) { heap_caps_free(ptr); }
#else
void *lodepng_malloc(size_t size) { return malloc(size); }
void *lodepng_realloc(void *ptr, size_t size) { return realloc(ptr, size); }
void lodepng_free(void *ptr) { free(ptr); }
#endif

static uint16_t to565(uint32_t r, uint32_t g, uint32_t b) {
  return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
}

// Outline around objects that would not stand out from the background: light around dark objects on a dark ground,
// dark around light objects on a light ground
static const uint32_t OUTLINE_ON_DARK = 0xD5DBE2, OUTLINE_ON_LIGHT = 0x4A5563;
static const float OUTLINE_WIDTH = 2.2f;     // pixels
static const int OUTLINE_REACH = 3;          // margin the outline needs at most
static const uint32_t DARK_LUMA = 80;        // 0..255, a pixel counts as dark below this
static const uint32_t LIGHT_LUMA = 185;      // a pixel counts as light above this
static const uint32_t FAINT_PERCENT = 35;    // from this share on the whole object counts as dark or light

struct Rect { unsigned x, y, w, h; };

// Scales the section src with a margin of "inset" pixels to dst (RGBA, W x H). true = object needs an outline
static bool scaleTo(const uint8_t *px, unsigned stride, Rect src, uint8_t *dst, int W, int H, int inset, bool dark) {
  const int maxW = W - 2 * inset, maxH = H - 2 * inset;
  // Keep the aspect ratio
  bool wide = (uint64_t)src.w * maxH >= (uint64_t)src.h * maxW;
  int dw = wide ? maxW : (int)(maxH * src.w / src.h);
  int dh = wide ? (int)(maxW * src.h / src.w) : maxH;
  if (dw < 1) dw = 1;
  if (dh < 1) dh = 1;
  const int ox = (W - dw) / 2, oy = (H - dh) / 2;
  const bool enlarge = (unsigned)dw > src.w || (unsigned)dh > src.h;
  uint32_t faint = 0, solid = 0;

  memset(dst, 0, (size_t)W * H * 4);
  for (int y = 0; y < dh; y++) {
    for (int x = 0; x < dw; x++) {
      uint32_t r = 0, g = 0, b = 0, a = 0, n = 0;
      auto add = [&](unsigned sx, unsigned sy, uint32_t weight) {
        const uint8_t *p = px + 4 * ((src.y + sy) * stride + src.x + sx);
        uint32_t wa = weight * p[3];
        r += p[0] * wa; g += p[1] * wa; b += p[2] * wa; a += wa; n += weight;
      };
      if (enlarge) {
        // Bilinear, weights in 1/16
        int fx = (int)((2 * x + 1) * src.w * 8 / dw) - 8, fy = (int)((2 * y + 1) * src.h * 8 / dh) - 8;
        if (fx < 0) fx = 0;
        if (fy < 0) fy = 0;
        unsigned x0 = fx >> 4, y0 = fy >> 4, wx = fx & 15, wy = fy & 15;
        unsigned x1 = x0 + 1 < src.w ? x0 + 1 : x0, y1 = y0 + 1 < src.h ? y0 + 1 : y0;
        add(x0, y0, (16 - wx) * (16 - wy));
        add(x1, y0, wx * (16 - wy));
        add(x0, y1, (16 - wx) * wy);
        add(x1, y1, wx * wy);
      } else {
        // Mean of the source pixels
        unsigned x0 = x * src.w / dw, x1 = (x + 1) * src.w / dw;
        unsigned y0 = y * src.h / dh, y1 = (y + 1) * src.h / dh;
        if (x1 <= x0) x1 = x0 + 1;
        if (y1 <= y0) y1 = y0 + 1;
        for (unsigned sy = y0; sy < y1; sy++) for (unsigned sx = x0; sx < x1; sx++) add(sx, sy, 1);
      }
      if (!a) continue;
      uint8_t *q = dst + 4 * ((oy + y) * W + ox + x);
      q[0] = r / a; q[1] = g / a; q[2] = b / a; q[3] = a / n;
      if (q[3] > 127) {
        solid++;
        const uint32_t luma = (q[0] * 77 + q[1] * 150 + q[2] * 29) >> 8;
        if (dark ? luma < DARK_LUMA : luma > LIGHT_LUMA) faint++;
      }
    }
  }
  return solid && faint * 100 >= solid * FAINT_PERCENT;
}

// Smallest section that contains all visible pixels
static Rect visibleArea(const uint8_t *px, unsigned w, unsigned h) {
  unsigned x0 = w, y0 = h, x1 = 0, y1 = 0;
  for (unsigned y = 0; y < h; y++) {
    for (unsigned x = 0; x < w; x++) {
      if (px[4 * (y * w + x) + 3] < 16) continue;
      if (x < x0) x0 = x;
      if (x > x1) x1 = x;
      if (y < y0) y0 = y;
      y1 = y;
    }
  }
  if (x0 > x1) return {0, 0, w, h};
  return {x0, y0, x1 - x0 + 1, y1 - y0 + 1};
}

static uint32_t mix(uint32_t from, uint32_t to, uint32_t alpha) {
  return (from * (255 - alpha) + to * alpha + 127) / 255;
}

static bool decode(const uint8_t *png, size_t len, uint16_t *out, int W, int H, bool crop, uint32_t bg, bool dark) {
  unsigned w = 0, h = 0;
  LodePNGState st;
  lodepng_state_init(&st);
  unsigned err = lodepng_inspect(&w, &h, &st, png, len);
  lodepng_state_cleanup(&st);
  if (err || !w || !h || w > 1024 || h > 1024) return false;

  uint8_t *px = nullptr;
  uint8_t *img = (uint8_t *)lodepng_malloc((size_t)W * H * 4);
  if (!img || lodepng_decode32(&px, &w, &h, png, len)) {
    lodepng_free(px);
    lodepng_free(img);
    return false;
  }
  const Rect src = crop ? visibleArea(px, w, h) : Rect{0, 0, w, h};
  const bool outline = scaleTo(px, w, src, img, W, H, 0, dark);
  if (outline) scaleTo(px, w, src, img, W, H, OUTLINE_REACH, dark);   // leave room for the outline
  lodepng_free(px);

  // Opacity of the outline depending on the distance to the object
  const int R = OUTLINE_REACH, D = 2 * R + 1;
  uint8_t weight[D * D];
  for (int j = -R; j <= R; j++) {
    for (int i = -R; i <= R; i++) {
      float f = OUTLINE_WIDTH + 0.5f - sqrtf(i * i + j * j);
      weight[(j + R) * D + i + R] = f <= 0 ? 0 : (f >= 1 ? 255 : (uint8_t)(f * 255));
    }
  }

  const uint32_t outlineRgb = dark ? OUTLINE_ON_DARK : OUTLINE_ON_LIGHT;
  for (int y = 0; y < H; y++) {
    for (int x = 0; x < W; x++) {
      const uint8_t *q = img + 4 * (y * W + x);
      uint32_t cover = 0;
      if (outline && q[3] < 255) {
        for (int j = -R; j <= R; j++) {
          if (y + j < 0 || y + j >= H) continue;
          for (int i = -R; i <= R; i++) {
            if (x + i < 0 || x + i >= W) continue;
            uint32_t c = weight[(j + R) * D + i + R] * q[4 * (j * W + i) + 3] / 255;
            if (c > cover) cover = c;
          }
        }
      }
      uint32_t c[3];
      for (int k = 0; k < 3; k++) {
        int shift = 16 - 8 * k;
        uint32_t back = mix((bg >> shift) & 255, (outlineRgb >> shift) & 255, cover);
        c[k] = mix(back, q[k], q[3]);
      }
      out[y * W + x] = to565(c[0], c[1], c[2]);
    }
  }
  lodepng_free(img);
  return true;
}

bool decodeThumbnail(const uint8_t *png, size_t len, uint16_t *out, uint32_t bg, bool dark) {
  return decode(png, len, out, THUMB_SIZE, THUMB_SIZE, false, bg, dark);
}

bool decodeZoom(const uint8_t *png, size_t len, uint16_t *out, uint32_t bg, bool dark) {
  return decode(png, len, out, ZOOM_W, ZOOM_H, true, bg, dark);
}
