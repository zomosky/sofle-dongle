/*
 * Copyright (c) 2026 Sofle RGB v2.1 Improved — Sofle-Dongle v1 (FW 2.4)
 * SPDX-License-Identifier: MIT
 *
 * Shared 150x76 Native RGB565 Pixel-Art Stage Engine (scaled 2x nearest -> 300x152 px):
 *   - Zero LVGL heap OOM (static 22.8 KB BSS framebuffer reused across all 10 Page 1
 *     themes AND Page 2 SOFLE MAP's live 4-row split blueprint + dual OLED mirrors!)
 *   - 10 Page 1 Themes:
 *       0: MAC 1984    — System 1.0 Finder desktop, 6-color Apple, Happy Mac, Floppy, Trash
 *       1: HELLO 1984  — Iconic keynote cursive `hello.` + 6-color Apple rainbow
 *       2: TOASTERS    — 1989 Mac After Dark Flying Toasters + buttered toast
 *       3: BONGO v3    — Cozy desk Bongo Cat w/ 180-deg rotated ergonomic Sofle split!
 *       4: LUNA v2     — Shiba/Corgi pixel pup sprinting across dusk mountain parallax
 *       5: WALK v2     — Night city rooftop orange tabby chasing dangling golden fish
 *       6: EYES v2     — Layered neon cyber visor eyes w/ gaze, blush, blink & CAPS brow
 *       7: RAINBOW EQ  — 6-color Apple rainbow 16-band typing spectrum + phosphor scope
 *       8: MATRIX      — Full-color emerald/cyan digital rain + HEX keys HUD
 *       9: SYNTHWAVE   — 1984 Outrun striped sunset + scrolling 3D neon perspective grid
 *   - Page 2 SOFLE MAP (150x44 @ 2x = 300x88 px):
 *       6x4 individual staggered keycaps per half + curved thumb arcs + EC11 encoders +
 *       twin live vertical miniature OLED windows mirroring Sofle's active OLED theme +
 *       center Mini-Macintosh 128K RF hub w/ LED6 / USB rainbow indicator!
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <zephyr/sys/util.h>

#include <lvgl.h>
#include <sofle_features.h>
#include "sofle_vibe_companions.h"

#define STAGE_W  ((int32_t)SOFLE_ART_STAGE_W)
#define STAGE_H  ((int32_t)SOFLE_ART_STAGE_H)
#define SOFLE_H  ((int32_t)SOFLE_ART_SOFLE_H)
#define SPLASH_W ((int32_t)SOFLE_ART_SPLASH_W)
#define SPLASH_H ((int32_t)SOFLE_ART_SPLASH_H)
#define COMP_W   ((int32_t)SOFLE_ART_COMP_W)
#define COMP_H   ((int32_t)SOFLE_ART_COMP_H)

#define RGB565(r, g, b)                                                                            \
    ((uint16_t)((((uint16_t)(r) & 0xF8U) << 8) | (((uint16_t)(g) & 0xFCU) << 3) |                  \
                (((uint16_t)(b) & 0xF8U) >> 3)))

static uint16_t stage_fb[SOFLE_ART_SPLASH_W * SOFLE_ART_SPLASH_H];

static const lv_image_dsc_t stage_img_dsc = {
    .header = {
        .magic = LV_IMAGE_HEADER_MAGIC,
        .cf = LV_COLOR_FORMAT_RGB565,
        .flags = 0,
        .w = SOFLE_ART_STAGE_W,
        .h = SOFLE_ART_STAGE_H,
        .stride = SOFLE_ART_STAGE_W * 2U,
    },
    .data_size = SOFLE_ART_STAGE_W * SOFLE_ART_STAGE_H * 2U,
    .data = (const uint8_t *)stage_fb,
};

static const lv_image_dsc_t sofle_img_dsc = {
    .header = {
        .magic = LV_IMAGE_HEADER_MAGIC,
        .cf = LV_COLOR_FORMAT_RGB565,
        .flags = 0,
        .w = SOFLE_ART_STAGE_W,
        .h = SOFLE_ART_SOFLE_H,
        .stride = SOFLE_ART_STAGE_W * 2U,
    },
    .data_size = SOFLE_ART_STAGE_W * SOFLE_ART_SOFLE_H * 2U,
    .data = (const uint8_t *)stage_fb,
};

static const lv_image_dsc_t splash_img_dsc = {
    .header = {
        .magic = LV_IMAGE_HEADER_MAGIC,
        .cf = LV_COLOR_FORMAT_RGB565,
        .flags = 0,
        .w = SOFLE_ART_SPLASH_W,
        .h = SOFLE_ART_SPLASH_H,
        .stride = SOFLE_ART_SPLASH_W * 2U,
    },
    .data_size = sizeof(stage_fb),
    .data = (const uint8_t *)stage_fb,
};

static const lv_image_dsc_t comp_img_dsc = {
    .header = {
        .magic = LV_IMAGE_HEADER_MAGIC,
        .cf = LV_COLOR_FORMAT_RGB565,
        .flags = 0,
        .w = SOFLE_ART_COMP_W,
        .h = SOFLE_ART_COMP_H,
        .stride = SOFLE_ART_COMP_W * 2U,
    },
    .data_size = SOFLE_ART_COMP_W * SOFLE_ART_COMP_H * 2U,
    .data = (const uint8_t *)stage_fb,
};

static int32_t fb_w = STAGE_W;
static int32_t fb_clip_h = STAGE_H;

const lv_image_dsc_t *sofle_art_get_stage_dsc(void) {
    return &stage_img_dsc;
}

const lv_image_dsc_t *sofle_art_get_sofle_dsc(void) {
    return &sofle_img_dsc;
}

const lv_image_dsc_t *sofle_art_get_splash_dsc(void) {
    return &splash_img_dsc;
}

const lv_image_dsc_t *sofle_art_get_companion_dsc(void) {
    return &comp_img_dsc;
}

static const char *const theme_names[SOFLE_ART_THEME_COUNT] = {
    "MAC 1984",     "HELLO 1984",   "TOASTERS",     "BONGO CAT",    "LUNA DOG",
    "NIGHT WALK",   "CYBER EYES",   "APPLE EQ",     "MATRIX",       "SYNTHWAVE",
    "SONAR RADAR",  "AQUARIUM",     "STAR DUEL",    "STORM COAST",  "3D DNA HELIX",
    "3D HYPERCUBE", "3D SATURN",    "3D TERRAIN",   "3D TRENCH",    "3D HOLO DONUT",
    "3D WARP NCC",  "UNICORN RX-0",
};

static const char *const oled_names[SOFLE_OLED_PAGE_COUNT] = {
    "PET",  "WPM",  "DASH", "LUNA", "MTRX",  "RADR", "HELIX", "CUBE", "GRID",  "GLOBE",
    "EYES", "WALK", "FISH", "DUEL", "WAVE",  "STRM", "TOPO",  "TRNCH","DONUT", "WARP",
};

const char *sofle_art_theme_name(uint8_t theme) {
    return (theme < SOFLE_ART_THEME_COUNT) ? theme_names[theme] : "MAC 1984";
}

const char *sofle_art_oled_name(uint8_t kbd_page) {
    return (kbd_page < SOFLE_OLED_PAGE_COUNT) ? oled_names[kbd_page] : "PET";
}

/* ============================================================================
 * Fast Integer Pixel Primitives (zero libm / zero heap)
 * ============================================================================ */

static inline void px_clear_wh(uint16_t col, int32_t w, int32_t h) {
    fb_w = w;
    fb_clip_h = h;
    int32_t n = w * h;
    for (int32_t i = 0; i < n; i++) {
        stage_fb[i] = col;
    }
}

static inline void px_clear(uint16_t col, int32_t h) {
    px_clear_wh(col, STAGE_W, h);
}

static inline void px_set(int32_t x, int32_t y, uint16_t col) {
    if ((uint32_t)x < (uint32_t)fb_w && (uint32_t)y < (uint32_t)fb_clip_h) {
        stage_fb[y * fb_w + x] = col;
    }
}

static void px_rect(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t col) {
    if (w <= 0 || h <= 0) {
        return;
    }
    int32_t x0 = (x < 0) ? 0 : x;
    int32_t y0 = (y < 0) ? 0 : y;
    int32_t x1 = (x + w > fb_w) ? fb_w : (x + w);
    int32_t y1 = (y + h > fb_clip_h) ? fb_clip_h : (y + h);
    for (int32_t yy = y0; yy < y1; yy++) {
        uint16_t *row = &stage_fb[yy * fb_w];
        for (int32_t xx = x0; xx < x1; xx++) {
            row[xx] = col;
        }
    }
}

static inline void px_hline(int32_t x, int32_t y, int32_t w, uint16_t col) {
    px_rect(x, y, w, 1, col);
}

static inline void px_vline(int32_t x, int32_t y, int32_t h, uint16_t col) {
    px_rect(x, y, 1, h, col);
}

static void px_rect_outline(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t col) {
    if (w <= 0 || h <= 0) {
        return;
    }
    px_hline(x, y, w, col);
    px_hline(x, y + h - 1, w, col);
    px_vline(x, y, h, col);
    px_vline(x + w - 1, y, h, col);
}

static void px_rrect(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t col, int32_t r) {
    if (w <= 0 || h <= 0) {
        return;
    }
    int32_t r2 = r * r;
    for (int32_t yy = y; yy < y + h; yy++) {
        int32_t dy = 0;
        if (yy < y + r) {
            dy = (y + r) - yy;
        } else if (yy > y + h - 1 - r) {
            dy = yy - (y + h - 1 - r);
        }
        for (int32_t xx = x; xx < x + w; xx++) {
            int32_t dx = 0;
            if (xx < x + r) {
                dx = (x + r) - xx;
            } else if (xx > x + w - 1 - r) {
                dx = xx - (x + w - 1 - r);
            }
            if (dx * dx + dy * dy <= r2) {
                px_set(xx, yy, col);
            }
        }
    }
}

static void px_line(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint16_t col) {
    int32_t dx = (x1 >= x0) ? (x1 - x0) : (x0 - x1);
    int32_t dy = -((y1 >= y0) ? (y1 - y0) : (y0 - y1));
    int32_t sx = (x0 < x1) ? 1 : -1;
    int32_t sy = (y0 < y1) ? 1 : -1;
    int32_t err = dx + dy;
    for (;;) {
        px_set(x0, y0, col);
        if (x0 == x1 && y0 == y1) {
            break;
        }
        int32_t e2 = 2 * err;
        if (e2 >= dy) {
            err += dy;
            x0 += sx;
        }
        if (e2 <= dx) {
            err += dx;
            y0 += sy;
        }
    }
}

static void px_circle_fill(int32_t cx, int32_t cy, int32_t r, uint16_t col) {
    int32_t r2 = r * r;
    for (int32_t dy = -r; dy <= r; dy++) {
        for (int32_t dx = -r; dx <= r; dx++) {
            if (dx * dx + dy * dy <= r2) {
                px_set(cx + dx, cy + dy, col);
            }
        }
    }
}

static void px_dither_rect(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c0, uint16_t c1) {
    int32_t x0 = (x < 0) ? 0 : x;
    int32_t y0 = (y < 0) ? 0 : y;
    int32_t x1 = (x + w > fb_w) ? fb_w : (x + w);
    int32_t y1 = (y + h > fb_clip_h) ? fb_clip_h : (y + h);
    for (int32_t yy = y0; yy < y1; yy++) {
        uint16_t *row = &stage_fb[yy * fb_w];
        for (int32_t xx = x0; xx < x1; xx++) {
            row[xx] = (((xx + yy) & 1) == 0) ? c0 : c1;
        }
    }
}

static uint32_t isqrt32(uint32_t n) {
    uint32_t res = 0U;
    uint32_t bit = 1U << 14;
    while (bit > n) {
        bit >>= 2;
    }
    while (bit != 0U) {
        if (n >= res + bit) {
            n -= res + bit;
            res = (res >> 1) + bit;
        } else {
            res >>= 1;
        }
        bit >>= 2;
    }
    return res;
}

static const int8_t sin32_lut[32] = {
    0,  25,  49,  71,  90, 106, 117, 125, 127, 125, 117, 106,  90,  71,  49,  25,
    0, -25, -49, -71, -90,-106,-117,-125,-127,-125,-117,-106, -90, -71, -49, -25,
};

static inline int32_t iabs32(int32_t v) {
    return (v < 0) ? -v : v;
}

static inline uint16_t rgb565_lerp(uint16_t a, uint16_t b, int32_t t, int32_t tmax) {
    if (t <= 0) return a;
    if (t >= tmax) return b;
    int32_t ar = (int32_t)((a >> 11) & 0x1FU);
    int32_t ag = (int32_t)((a >> 5) & 0x3FU);
    int32_t ab = (int32_t)(a & 0x1FU);
    int32_t br = (int32_t)((b >> 11) & 0x1FU);
    int32_t bg = (int32_t)((b >> 5) & 0x3FU);
    int32_t bb = (int32_t)(b & 0x1FU);
    int32_t r = ar + ((br - ar) * t) / tmax;
    int32_t g = ag + ((bg - ag) * t) / tmax;
    int32_t bl = ab + ((bb - ab) * t) / tmax;
    return (uint16_t)(((uint16_t)r << 11) | ((uint16_t)g << 5) | (uint16_t)bl);
}

static inline void px_blend(int32_t x, int32_t y, uint16_t col, int32_t alpha8) {
    if ((uint32_t)x < (uint32_t)fb_w && (uint32_t)y < (uint32_t)fb_clip_h) {
        uint16_t dst = stage_fb[y * fb_w + x];
        stage_fb[y * fb_w + x] = rgb565_lerp(dst, col, alpha8, 8);
    }
}

static void px_vgrad_band(int32_t y0, int32_t y1, uint16_t c_top, uint16_t c_bot) {
    if (y0 < 0) y0 = 0;
    if (y1 > fb_clip_h) y1 = fb_clip_h;
    int32_t span = (y1 > y0 + 1) ? (y1 - y0 - 1) : 1;
    for (int32_t y = y0; y < y1; y++) {
        uint16_t c = rgb565_lerp(c_top, c_bot, y - y0, span);
        uint16_t *row = &stage_fb[y * fb_w];
        for (int32_t x = 0; x < fb_w; x++) {
            row[x] = c;
        }
    }
}

static void px_glow_disc(int32_t cx, int32_t cy, int32_t r, uint16_t col, int32_t max_a8) {
    int32_t r2 = r * r;
    if (r2 <= 0) return;
    for (int32_t dy = -r; dy <= r; dy++) {
        int32_t yy = cy + dy;
        if ((uint32_t)yy >= (uint32_t)fb_clip_h) continue;
        for (int32_t dx = -r; dx <= r; dx++) {
            int32_t xx = cx + dx;
            if ((uint32_t)xx >= (uint32_t)fb_w) continue;
            int32_t d2 = dx * dx + dy * dy;
            if (d2 <= r2) {
                int32_t a = (max_a8 * (r2 - d2)) / r2;
                if (a > 0) {
                    px_blend(xx, yy, col, a);
                }
            }
        }
    }
}

static void px_circle_ring(int32_t cx, int32_t cy, int32_t r, uint16_t col) {
    if (r <= 0) {
        px_set(cx, cy, col);
        return;
    }
    int32_t x = r, y = 0, err = 1 - r;
    while (x >= y) {
        px_set(cx + x, cy + y, col);
        px_set(cx + y, cy + x, col);
        px_set(cx - y, cy + x, col);
        px_set(cx - x, cy + y, col);
        px_set(cx - x, cy - y, col);
        px_set(cx - y, cy - x, col);
        px_set(cx + y, cy - x, col);
        px_set(cx + x, cy - y, col);
        y++;
        if (err < 0) {
            err += 2 * y + 1;
        } else {
            x--;
            err += 2 * (y - x) + 1;
        }
    }
}

static void px_blend_line(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint16_t col,
                          int32_t alpha8) {
    int32_t dx = (x1 >= x0) ? (x1 - x0) : (x0 - x1);
    int32_t dy = -((y1 >= y0) ? (y1 - y0) : (y0 - y1));
    int32_t sx = (x0 < x1) ? 1 : -1;
    int32_t sy = (y0 < y1) ? 1 : -1;
    int32_t err = dx + dy;
    for (;;) {
        px_blend(x0, y0, col, alpha8);
        if (x0 == x1 && y0 == y1) break;
        int32_t e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

/* Smooth 64-step sine lookup (-127..127) via linear interpolation of sin32_lut */
static inline int32_t egg_sin64(int32_t a64) {
    int32_t idx = (a64 & 63);
    int32_t base = idx >> 1;
    int32_t v0 = sin32_lut[base & 31];
    if ((idx & 1) == 0) return v0;
    int32_t v1 = sin32_lut[(base + 1) & 31];
    return (v0 + v1) / 2;
}

static inline int32_t egg_cos64(int32_t a64) {
    return egg_sin64(a64 + 16);
}

/* Linearly interpolated 256-step trig from egg_sin64 (0 B extra ROM!) */
static inline int32_t sin256(int32_t a) {
    int32_t u = a & 255;
    int32_t idx = u >> 2;
    int32_t frac = u & 3;
    int32_t v0 = egg_sin64(idx);
    int32_t v1 = egg_sin64(idx + 1);
    return v0 + (((v1 - v0) * frac) >> 2);
}

static inline int32_t cos256(int32_t a) {
    return sin256(a + 64);
}

/* Shared live key/modifier feedback query helpers (0 B RAM) */
static inline bool fx_is(const struct sofle_art_ctx *ctx, uint8_t kind) {
    return ctx->key_fx == kind;
}

static inline bool fx_recoil(const struct sofle_art_ctx *ctx) {
    return ctx->key_fx == SOFLE_ART_FX_BSPC || ctx->key_fx == SOFLE_ART_FX_ESC;
}

static inline int32_t fx_env(const struct sofle_art_ctx *ctx) {
    int32_t p = (int32_t)ctx->key_fx_prog;
    return (p < 15) ? (15 - p) : 0;
}

static inline bool mod_shift(const struct sofle_art_ctx *ctx) {
    return (ctx->mods_held & SOFLE_MOD_SHIFT) != 0U;
}

static inline uint16_t hex24_to_rgb565(uint32_t hex) {
    return RGB565((hex >> 16) & 0xFFU, (hex >> 8) & 0xFFU, hex & 0xFFU);
}

static void px_heart(int32_t x, int32_t y, uint16_t col) {
    px_set(x + 1, y, col);
    px_set(x + 3, y, col);
    px_hline(x, y + 1, 5, col);
    px_hline(x, y + 2, 5, col);
    px_hline(x + 1, y + 3, 3, col);
    px_set(x + 2, y + 4, col);
}

static void px_sparkle4(int32_t cx, int32_t cy, int32_t r, uint16_t col, uint16_t core) {
    if (r <= 0) {
        px_set(cx, cy, core);
        return;
    }
    for (int32_t d = 1; d <= r; d++) {
        int32_t al = 8 - ((d - 1) * 5) / MAX(1, r);
        px_blend(cx - d, cy, col, al);
        px_blend(cx + d, cy, col, al);
        px_blend(cx, cy - d, col, al);
        px_blend(cx, cy + d, col, al);
    }
    if (r >= 2) {
        px_blend(cx - 1, cy - 1, col, 5);
        px_blend(cx + 1, cy - 1, col, 5);
        px_blend(cx - 1, cy + 1, col, 5);
        px_blend(cx + 1, cy + 1, col, 5);
    }
    px_set(cx, cy, core);
}

static void px_poly_ring(int32_t cx, int32_t cy, int32_t rx, int32_t ry, int32_t sides,
                         int32_t phase256, uint16_t col, int32_t alpha8) {
    if (sides < 3 || rx <= 0 || ry <= 0) return;
    int32_t px0 = 0, py0 = 0, fx0 = 0, fy0 = 0;
    for (int32_t i = 0; i < sides; i++) {
        int32_t a = (phase256 + (i * 256) / sides) & 255;
        int32_t vx = cx + (cos256(a) * rx) / 127;
        int32_t vy = cy + (sin256(a) * ry) / 127;
        if (i == 0) {
            fx0 = vx;
            fy0 = vy;
        } else {
            px_blend_line(px0, py0, vx, vy, col, alpha8);
        }
        px0 = vx;
        py0 = vy;
    }
    px_blend_line(px0, py0, fx0, fy0, col, alpha8);
}

/* ============================================================================
 * Crisp 3x5 Retro Pixel Bitmap Font
 * ============================================================================ */

static void px_char3x5(int32_t ox, int32_t oy, char ch, uint16_t col) {
    static const uint8_t rows_tbl[][5] = {
        {2, 5, 7, 5, 5}, /* A */
        {6, 5, 6, 5, 6}, /* B */
        {3, 4, 4, 4, 3}, /* C */
        {6, 5, 5, 5, 6}, /* D */
        {7, 4, 6, 4, 7}, /* E */
        {7, 4, 6, 4, 4}, /* F */
        {3, 4, 5, 5, 3}, /* G */
        {5, 5, 7, 5, 5}, /* H */
        {7, 2, 2, 2, 7}, /* I */
        {1, 1, 1, 5, 2}, /* J */
        {5, 5, 6, 5, 5}, /* K */
        {4, 4, 4, 4, 7}, /* L */
        {5, 7, 7, 5, 5}, /* M */
        {6, 5, 5, 5, 5}, /* N */
        {2, 5, 5, 5, 2}, /* O */
        {6, 5, 6, 4, 4}, /* P */
        {2, 5, 5, 5, 3}, /* Q */
        {6, 5, 6, 5, 5}, /* R */
        {3, 4, 2, 1, 6}, /* S */
        {7, 2, 2, 2, 2}, /* T */
        {5, 5, 5, 5, 3}, /* U */
        {5, 5, 5, 5, 2}, /* V */
        {5, 5, 7, 7, 5}, /* W */
        {5, 5, 2, 5, 5}, /* X */
        {5, 5, 2, 2, 2}, /* Y */
        {7, 1, 2, 4, 7}, /* Z */
        {7, 5, 5, 5, 7}, /* 0 */
        {2, 6, 2, 2, 7}, /* 1 */
        {6, 1, 2, 4, 7}, /* 2 */
        {6, 1, 2, 1, 6}, /* 3 */
        {5, 5, 7, 1, 1}, /* 4 */
        {7, 4, 6, 1, 6}, /* 5 */
        {3, 4, 7, 5, 7}, /* 6 */
        {7, 1, 2, 2, 2}, /* 7 */
        {7, 5, 7, 5, 7}, /* 8 */
        {7, 5, 7, 1, 6}, /* 9 */
    };
    uint8_t r5[5] = {0, 0, 0, 0, 0};

    if (ch >= 'a' && ch <= 'z' && ch != 'x') {
        ch = (char)(ch - 'a' + 'A');
    }
    if (ch >= 'A' && ch <= 'Z') {
        memcpy(r5, rows_tbl[ch - 'A'], 5);
    } else if (ch >= '0' && ch <= '9') {
        memcpy(r5, rows_tbl[26 + (ch - '0')], 5);
    } else {
        switch (ch) {
        case ':': r5[1] = 2; r5[3] = 2; break;
        case '.': r5[4] = 2; break;
        case ',': r5[3] = 2; r5[4] = 4; break;
        case '!': r5[0] = 2; r5[1] = 2; r5[2] = 2; r5[4] = 2; break;
        case '-': r5[2] = 7; break;
        case '+': r5[1] = 2; r5[2] = 7; r5[3] = 2; break;
        case '/': r5[0] = 1; r5[1] = 1; r5[2] = 2; r5[3] = 4; r5[4] = 4; break;
        case '>': r5[0] = 4; r5[1] = 2; r5[2] = 1; r5[3] = 2; r5[4] = 4; break;
        case '<': r5[0] = 1; r5[1] = 2; r5[2] = 4; r5[3] = 2; r5[4] = 1; break;
        case '[': r5[0] = 6; r5[1] = 4; r5[2] = 4; r5[3] = 4; r5[4] = 6; break;
        case ']': r5[0] = 3; r5[1] = 1; r5[2] = 1; r5[3] = 1; r5[4] = 3; break;
        case '%': r5[0] = 4; r5[1] = 1; r5[2] = 2; r5[3] = 4; r5[4] = 1; break;
        case '|': r5[0] = 2; r5[1] = 2; r5[2] = 2; r5[3] = 2; r5[4] = 2; break;
        case 'x': r5[1] = 5; r5[2] = 2; r5[3] = 5; break;
        default: break;
        }
    }

    for (int32_t r = 0; r < 5; r++) {
        uint8_t bits = r5[r];
        if (bits & 4U) px_set(ox + 0, oy + r, col);
        if (bits & 2U) px_set(ox + 1, oy + r, col);
        if (bits & 1U) px_set(ox + 2, oy + r, col);
    }
}

static int32_t px_text(int32_t ox, int32_t oy, const char *s, uint16_t col) {
    int32_t x = ox;
    while (s && *s) {
        px_char3x5(x, oy, *s, col);
        x += 4;
        s++;
    }
    return x - ox;
}

static int32_t px_text_w(const char *s) {
    int32_t n = (int32_t)strlen(s);
    return (n > 0) ? (n * 4 - 1) : 0;
}

/* Sprite blitter using ASCII character -> RGB565 LUT (0xFFFF sentinel = transparent) */
#define PX_TRANSP 0x0001U /* Reserved key not used by any palette entry */

static void px_blit(int32_t ox, int32_t oy, const char *const *rows, int32_t n_rows,
                    const uint16_t *cmap, bool flip_x) {
    for (int32_t r = 0; r < n_rows; r++) {
        const char *row = rows[r];
        int32_t w = (int32_t)strlen(row);
        for (int32_t c = 0; c < w; c++) {
            uint8_t ch = (uint8_t)row[c];
            uint16_t col = cmap[ch];
            if (col != PX_TRANSP) {
                int32_t dx = flip_x ? (w - 1 - c) : c;
                px_set(ox + dx, oy + r, col);
            }
        }
    }
}

static void cmap_init(uint16_t cmap[128]) {
    for (int i = 0; i < 128; i++) {
        cmap[i] = PX_TRANSP;
    }
}

/* ============================================================================
 * Shared Hand-Crafted Pixel Sprites (1:1 matched to approved FW 2.4 mockup!)
 * ============================================================================ */

static const char *const SPR_APPLE_8X8[] = {
    "....GG..",
    "...GG...",
    ".GGGGG..",
    "YYYYYYY.",
    "OOOOOO..",
    "RRRRRR..",
    "PPPPPPP.",
    ".BB.BB..",
};

static const char *const SPR_HAPPY_MAC[] = {
    ".KKKKKKKKKKKKK.",
    "KWWWWWWWWWWWWWK",
    "KWKKKKKKKKKKKWK",
    "KWKPPPPPPPPPKWK",
    "KWKP.K...K.PKWK",
    "KWKP...K...PKWK",
    "KWKP.K...K.PKWK",
    "KWKP..KKK..PKWK",
    "KWKPPPPPPPPPKWK",
    "KWKKKKKKKKKKKWK",
    "KWWWWWWWWWWWWWK",
    "KWW.WWWWWKKKWWK",
    "KWWWWWWWWWWWWWK",
    ".KKKKKKKKKKKKK.",
    "..KSSSSSSSSSK..",
    "..KKKKKKKKKKK..",
};

static const char *const SPR_HAPPY_MAC_BLINK[] = {
    ".KKKKKKKKKKKKK.",
    "KWWWWWWWWWWWWWK",
    "KWKKKKKKKKKKKWK",
    "KWKPPPPPPPPPKWK",
    "KWKP.......PKWK",
    "KWKP.K.K.K.PKWK",
    "KWKP.K...K.PKWK",
    "KWKP..KKK..PKWK",
    "KWKPPPPPPPPPKWK",
    "KWKKKKKKKKKKKWK",
    "KWWWWWWWWWWWWWK",
    "KWW.WWWWWKKKWWK",
    "KWWWWWWWWWWWWWK",
    ".KKKKKKKKKKKKK.",
    "..KSSSSSSSSSK..",
    "..KKKKKKKKKKK..",
};

static const char *const SPR_FLOPPY[] = {
    "KKKKKKKKKKKK..",
    "KSSKPPPPPKSSK.",
    "KSSKPKPPPKSSSK",
    "KSSKPPPPPKSSSK",
    "KSSKKKKKKKSSSK",
    "KSSSSSSSSSSSSK",
    "KSSKKKKKKKKSSK",
    "KSSKWWWWWWKSSK",
    "KSSKWKKKKWKSSK",
    "KSSKWWWWWWKSSK",
    "KSSKWKKKWWKSSK",
    "KSSKWWWWWWKSSK",
    "KSSKKKKKKKKSSK",
    "KKKKKKKKKKKKKK",
};

static const char *const SPR_TRASH[] = {
    "....KKKK....",
    ".KKKKKKKKKK.",
    "KWWWWWWWWWWK",
    ".KKKKKKKKKK.",
    ".KWWKWWKWWK.",
    ".KWWKWWKWWK.",
    ".KWWKWWKWWK.",
    ".KWWKWWKWWK.",
    ".KWWKWWKWWK.",
    ".KWWKWWKWWK.",
    ".KWWKWWKWWK.",
    ".KWWKWWKWWK.",
    ".KWWWWWWWWK.",
    "..KKKKKKKK..",
};

static const char *const SPR_MAC_CURSOR[] = {
    "K.......",
    "KK......",
    "KWK.....",
    "KWWK....",
    "KWWWK...",
    "KWWWWK..",
    "KWWWWWK.",
    "KWWKKKK.",
    "KWKWK...",
    "KK.KWK..",
    "....KK..",
};

static const char *const SPR_HELLO_CURSIVE[] = {
    ".......###.......................................................................",
    "......####.......................................................................",
    ".....##..##............................###..........###..........................",
    ".....##..##...........................####.........####..........................",
    "....##...##..........................##..##.......##..##.........................",
    "....##..##...........................##..##.......##..##.........................",
    "...##..##...........................##..##.......##..##..........................",
    "...#####............................##.##........##.##...........................",
    "...###....####.........#####.......####.........####............######...........",
    "..###...###..##......###...##......###..........###...........###....##..........",
    "..##...##.....##....##......##....##...........##............##.......##.........",
    "..##..##......##....##.....###....##...........##............##.......##.........",
    ".##..##.......##....########.....##...........##............##.......##..........",
    ".##..##.......##....##...........##...........##............##.......##..........",
    ".##..##.......##....##......#....##...........##............##......##......###..",
    ".##..##.......##.....##....##.....##........#..##........#...##....##......####..",
    "##...##........###....######.......#########....#########.....######........###..",
};

static const char *const SPR_TOASTER_UP[] = {
    "....KKKK...............................",
    "...KWWWWK...........KKKK...............",
    "..KWWWWWWK.........KWWWWK..............",
    "..KWWWSSWWK.......KWWWWWWK.............",
    "...KWWWSSWWK.....KWWWSSWWK.............",
    "....KWWWWWWKK...KWWWWSSWWK.............",
    ".....KWWWWWWKKKKWWWWWWWWK..............",
    "......KKWWKKGGGGGGGGKKWWK..............",
    ".......KKGGLDDDDDDDDLGGK...............",
    "......KGGLLDDDDTTDDDDLLGGK.............",
    ".....KGGLWWDDDDTTDDDDWWLGGK............",
    ".....KGGLLWWWWWWWWWWWWLLGGK............",
    ".....KGLLLWWWWWWWWWWWWLLSGK............",
    ".....KGLLLWWLLLLLLLLWWLLSGK............",
    ".....KGLLLLLLLLLLLLLLLLSSKKK...........",
    ".....KGLLLLLLLLLLLLLLLLSSKAK...........",
    ".....KGLLSSSSLLLLLLSSSSSSKKK...........",
    ".....KGGSSSSSSSSSSSSSSSSSSK............",
    "......KGGGSSSSSSSSSSSSSSSK.............",
    ".......KKKKKKKKKKKKKKKKKK..............",
    "........KKK..........KKK...............",
};

static const char *const SPR_TOASTER_DN[] = {
    "...........KKKKKKKKKKKK...............",
    ".........KKGGGGGGGGGGGGKK.............",
    "........KGGLDDDDDDDDDDLGGK............",
    ".......KGGLLDDDDTTDDDDLLGGK...........",
    "......KGGLWWDDDDTTDDDDWWLGGK..........",
    "...KKKKGGLLWWWWWWWWWWWWLLGGKKKK.......",
    "..KWWWWKLLLWWWWWWWWWWWWLLSKWWWWK......",
    ".KWWWWWWKLLWWLLLLLLLLWWLSKWWWWWWK.....",
    "KWWWSSWWWKLLLLLLLLLLLLLLSKWWWSSWWK....",
    "KWWWWSSWWKLLLLLLLLLLLLLSKKWWWSSWWK....",
    ".KWWWWWWWKLLSSSSLLSSSSSSKAKWWWWWK.....",
    "..KWWWWWWKGGSSSSSSSSSSSSKKKWWWWK......",
    "...KKWWWKKKGGGSSSSSSSSSK..KKWWK.......",
    ".....KKKK..KKKKKKKKKKKK....KKK........",
    "............KKK....KKK................",
};

static const char *const SPR_TOAST[] = {
    "..KKKKKKKKKK..",
    ".KBBBBBBBBBBK.",
    "KBBTTTTTTTTBBK",
    "KBTTTTTTTTTTBK",
    "KBTTTYTTTYTTBK",
    ".KBTTYYYYTTBK.",
    ".KBTTYYYYTTBK.",
    ".KBTTYYYYTTBK.",
    ".KBTTTTTTTTBK.",
    ".KBTTTTTTTTBK.",
    ".KBTTTTTTTTBK.",
    ".KBBTTTTTTBBK.",
    "..KKKKKKKKKK..",
};

static const char *const SPR_BONGO_BODY[] = {
    "........KKKK.............KKKK...........",
    ".......KWWWWK...........KWWWWK..........",
    "......KWWPPWWK.........KWWPPWWK.........",
    ".....KWWPPPWWWK.......KWWWPPPWWK........",
    ".....KWWPPPWWWWKKKKKKKWWWWPPPWWK........",
    "....KWWWWWWWWWWWWWWWWWWWWWWWWWWWK.......",
    "....KWWWWWWWWWWWWWWWWWWWWWWWWWWWK.......",
    "...KWWWWWWWWWWWWWWWWWWWWWWWWWWWWWK......",
    "...KWWWWWWKKWWWWWWWWWWWWKKWWWWWWWK......",
    "...KWWWWWKEHKWWWWWWWWWWKEHKWWWWWWK......",
    "...KWWWWWKEEKWWWWWWWWWWKEEKWWWWWWK......",
    "..KWWWWWWWKKWWWWWWWWWWWWKKWWWWWWWWK.....",
    "..KWWPPPWWWWWWWWKWWKWWWWWWWWPPPWWWK.....",
    "..KWWPPPWWWWWWWWWKKWWWWWWWWWPPPWWWK.....",
    "..KWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWK.....",
    "..KSSWWWWWWWWWWWWWWWWWWWWWWWWWWWWWK.....",
    "..KSSWWWWWWWWWWWWWWWWWWWWWWWWWWWWWK.....",
    "..KSSWWWWWWWWWWWWWWWWWWWWWWWWWWWWWK.....",
    "..KSSWWWWWWWWWWWWWWWWWWWWWWWWWWWWWK.....",
    "..KSSWWWWWWWWWWWWWWWWWWWWWWWWWWWWWK.....",
    "..KSSWWWWWWWWWWWWWWWWWWWWWWWWWWWSSK.....",
    "..KSSSWWWWWWWWWWWWWWWWWWWWWWWWWSSSK.....",
    "..KSSSWWWWWWWWWWWWWWWWWWWWWWWWWSSSK.....",
    "...KSSSWWWWWWWWWWWWWWWWWWWWWWWSSSK......",
};

static const char *const SPR_BONGO_PAW_UP[] = {
    "....KKKK..",
    "...KWWWWK.",
    "..KWPPWWK.",
    ".KWWPPPWWK",
    ".KWWPPPWWK",
    ".KWWWWWWWK",
    "KKWWWWWWWK",
    "WWWWWWWWK.",
    "WWWWWWWK..",
    "WWWWWWK...",
};

static const char *const SPR_BONGO_PAW_SLAM[] = {
    "........KKKKWW",
    "......KKWWWWWW",
    "....KKWWWWWWWW",
    "..KKWWWWWWWWWW",
    ".KWWWWWWWWWWWK",
    "KWWWSWWWSWWWK.",
    "KWWWWWWWWWWK..",
    ".KKKKKKKKKK...",
};

static const char *const SPR_MUSIC_NOTE[] = {
    "....CCC",
    "....C.C",
    "....C..",
    "....C..",
    "..CCC..",
    ".CCCC..",
    ".CCCC..",
    "..CC...",
};

static const char *const SPR_LUNA_RUN1[] = {
    ".......................KKK....KKK......",
    "......................KOOOK..KOOOK.....",
    ".....................KOOPOKKKOPOOK.....",
    "....................KOOOOOOOOOOOOOK....",
    ".....KKKK..........KOOOEHOOOOOOOOOOK...",
    "....KOOOWK........KOOOOEEOOOWWWWWWWK...",
    "...KOOOWWWK.......KOOOOOOOOOWWWWWWKKK..",
    "...KOOWWWK.......KRRRRRRRROOWWWWWWKK...",
    "...KOOOOK..KKKKKKKRRRRRRRROOWWWWPPK....",
    "....KOOOOKKOOOOOOOKKKRRRRRWWWWWPPK.....",
    ".....KOOOOOOOOOOOOOOKKRRRRWWWWKK.......",
    ".....KOOOOOOOOOOOOOOOKKKRRWWKK.........",
    ".....KOOOOOOOOOOOOOOOWWWWWKK...........",
    ".....KOOOOOOWWWWWWWWWWWWWK.............",
    "....KWWWWWWWWWWWWWWWWWWWK..............",
    "...KWWWKWWKWWWWWWWWWWKWWWK.............",
    "..KWWWK..KKKKKKKKKKKK..KWWWK...........",
    ".KWWWK..................KWWWK..........",
    "..KKK....................KKK...........",
};

static const char *const SPR_LUNA_RUN2[] = {
    ".......................KKK....KKK......",
    "......................KOOOK..KOOOK.....",
    ".....................KOOPOKKKOPOOK.....",
    "....................KOOOOOOOOOOOOOK....",
    ".....KKKK..........KOOOEHOOOOOOOOOOK...",
    "....KOOOWK........KOOOOEEOOOWWWWWWWK...",
    "...KOOOWWWK.......KOOOOOOOOOWWWWWWKKK..",
    "...KOOWWWK.......KRRRRRRRROOWWWWWWKK...",
    "...KOOOOK..KKKKKKKRRRRRRRROOWWWWPPK....",
    "....KOOOOKKOOOOOOOKKKRRRRRWWWWWPPK.....",
    ".....KOOOOOOOOOOOOOOKKRRRRWWWWKK.......",
    ".....KOOOOOOOOOOOOOOOKKKRRWWKK.........",
    ".....KOOOOOOOOOOOOOOOWWWWWKK...........",
    ".....KOOOOOOWWWWWWWWWWWWWK.............",
    ".....KWWWWWWWWWWWWWWWWWWK..............",
    "......KWWWKWWWWWWWWKWWWK...............",
    ".......KWWWK.KKKK.KWWWK................",
    "........KWWK......KWWK.................",
    ".........KK........KK..................",
};

static const char *const SPR_TABBY_1[] = {
    "..KKKK...................KKK....KKK...",
    ".KOOOOK.................KOOPKKKKPOOK..",
    ".KOOOOK................KOOPOOOOOOPOOK.",
    "..KOOOOK..............KOOOOOOOOOOOOOOK",
    "...KOOOOK.............KOOODDDOOODDDOOK",
    "....KOOOOK..KKKKKKKKKKOOOEHOOOOOEHOOOK",
    ".....KOOOOKKOOODDDOOOOWWWOEEOOOPOEEWWK",
    "......KKOOOOOOODDDOOOOWWWWWWWPWWWWWWK.",
    ".......KOOODDDOOOOOOOOOWWWWWWWWWWWWK..",
    ".......KOOODDDOOOOOOOOOOWWWWWWWWWWK...",
    ".......KOOOOOOOOOOOOOOOOOWWWWWWWWK....",
    ".......KOOOOOOWWWWWWWWWWWWWWWWWWK.....",
    "........KWWWKWWWK..........KWWWKWWWK..",
    ".......KWWWK.KWWWK........KWWWK.KWWWK.",
    ".......KKKK...KKKK........KKKK...KKKK.",
};

static const char *const SPR_TABBY_2[] = {
    "...KKKK..................KKK....KKK...",
    "..KOOOOK................KOOPKKKKPOOK..",
    "..KOOOOK...............KOOPOOOOOOPOOK.",
    "...KOOOOK.............KOOOOOOOOOOOOOOK",
    "....KOOOOK............KOOODDDOOODDDOOK",
    "....KOOOOK..KKKKKKKKKKOOOEHOOOOOEHOOOK",
    ".....KOOOOKKOOODDDOOOOWWWOEEOOOPOEEWWK",
    "......KKOOOOOOODDDOOOOWWWWWWWPWWWWWWK.",
    ".......KOOODDDOOOOOOOOOWWWWWWWWWWWWK..",
    ".......KOOODDDOOOOOOOOOOWWWWWWWWWWK...",
    ".......KOOOOOOOOOOOOOOOOOWWWWWWWWK....",
    ".......KOOOOOOWWWWWWWWWWWWWWWWWWK.....",
    ".........KWWWKWWWK......KWWWKWWWK.....",
    "..........KWWWK.KWWK..KWWK.KWWWK......",
    "..........KKKK...KK....KK...KKKK......",
};

static const char *const SPR_FISH[] = {
    ".........KKKKKKK.....",
    ".......KKYYYYYYYKK...",
    "KKK...KYYYYYAAAEHYK..",
    "KYYKKKYYYYYYAAYYAAAK.",
    "KYYYYKAAAAAOAAAAAAAOK",
    "KYYKKKAAAAAOAAAAAAKK.",
    "KKK...KAAAAOAAAAKK...",
    ".......KKKKKKKKKK....",
};

/* ============================================================================
 * Theme 0: MAC 1984 — Authentic System 1.0 Finder Desktop Simulation
 * ============================================================================ */

static void draw_theme_mac84(const struct sofle_art_ctx *ctx, char *fl, size_t fl_sz, char *fr,
                             size_t fr_sz, uint32_t *fcol, uint32_t *bcol) {
    const uint16_t c_bg = RGB565(0xE9, 0xE5, 0xD5);
    const uint16_t c_ink = RGB565(0x18, 0x1A, 0x1E);
    const uint16_t c_dith = RGB565(0xC2, 0xBC, 0xAA);
    const uint16_t c_shd = RGB565(0x9A, 0x94, 0x84);
    const uint16_t c_wht = RGB565(0xF8, 0xF5, 0xEB);
    const uint16_t c_crt = RGB565(0xD8, 0xE8, 0xEC);
    const uint16_t c_blk = RGB565(0x0A, 0x0C, 0x10);
    const uint16_t c_grn = RGB565(0x61, 0xBB, 0x46);
    const uint16_t c_yel = RGB565(0xFD, 0xB8, 0x27);
    const uint16_t c_org = RGB565(0xF5, 0x82, 0x1F);
    const uint16_t c_red = RGB565(0xE0, 0x3A, 0x3E);
    const uint16_t c_pur = RGB565(0x96, 0x3D, 0x97);
    const uint16_t c_blu = RGB565(0x00, 0x9D, 0xDC);

    px_clear(c_bg, STAGE_H);
    px_dither_rect(0, 10, STAGE_W, STAGE_H - 10, c_bg, c_dith);

    /* Classic white top menu bar (flashes inverted on CAPS Apple menu alert!) */
    bool caps_alert = ctx->caps_on || fx_is(ctx, SOFLE_ART_FX_CAPS);
    bool ent_chime = fx_is(ctx, SOFLE_ART_FX_ENTER);
    bool spc_hop = fx_is(ctx, SOFLE_ART_FX_SPACE);
    bool shf_marq = mod_shift(ctx);
    bool trsh_rat = fx_recoil(ctx);
    bool tab_sel = fx_is(ctx, SOFLE_ART_FX_TAB);

    px_rect(0, 0, STAGE_W, 10, c_wht);
    if (caps_alert && ((ctx->frame & 4U) == 0U || fx_is(ctx, SOFLE_ART_FX_CAPS))) {
        px_rect(3, 0, 12, 10, c_ink);
    }
    px_hline(0, 10, STAGE_W, c_ink);

    /* System 1.0 black rounded CRT top corners */
    static const int8_t corners[][2] = {
        {0, 0}, {1, 0}, {2, 0}, {0, 1}, {1, 1}, {0, 2},
        {149, 0}, {148, 0}, {147, 0}, {149, 1}, {148, 1}, {149, 2},
    };
    for (size_t i = 0; i < ARRAY_SIZE(corners); i++) {
        px_set(corners[i][0], corners[i][1], c_blk);
    }

    uint16_t cm[128];
    cmap_init(cm);
    cm['G'] = c_grn; cm['Y'] = c_yel; cm['O'] = c_org;
    cm['R'] = c_red; cm['P'] = c_pur; cm['B'] = c_blu;
    px_blit(5, 1, SPR_APPLE_8X8, ARRAY_SIZE(SPR_APPLE_8X8), cm, false);

    if (caps_alert) {
        px_rect(17, 1, 24, 8, c_ink);
        px_text(19, 3, "CAPS!", c_wht);
        px_text(45, 3, "EDIT  VIEW  SPEC", c_ink);
    } else {
        px_text(17, 3, "FILE  EDIT  VIEW  SPEC", c_ink);
    }

    /* Live uptime MM:SS clock in menu bar */
    uint32_t sec = (uint32_t)((ctx->now_ms / 1000LL) % 3600LL);
    char clk[16];
    snprintf(clk, sizeof(clk), "%02u:%02u", (unsigned)(sec / 60U), (unsigned)(sec % 60U));
    px_text(126, 3, clk, c_ink);

    /* Classic Finder Window (x=6..113, y=14..70) w/ drop shadow */
    const int32_t wx = 6, wy = 14, ww = 108, wh = 56;
    px_rect(wx + 2, wy + 2, ww, wh, c_ink);
    px_rect(wx, wy, ww, wh, c_wht);
    px_rect_outline(wx, wy, ww, wh, c_ink);

    /* Pinstripe title bar + close box + centered "SOFLE" */
    for (int32_t py = wy + 2; py <= wy + 8; py += 2) {
        px_hline(wx + 2, py, ww - 4, c_ink);
    }
    px_rect(wx + 4, wy + 2, 7, 7, c_wht);
    px_rect_outline(wx + 5, wy + 3, 5, 5, c_ink);
    const char *title = ent_chime ? "OK!" : "SOFLE";
    int32_t tw = px_text_w(title);
    int32_t tx = wx + (ww - tw) / 2;
    px_rect(tx - 3, wy + 1, tw + 6, 9, ent_chime && ctx->key_fx_prog < 6 ? c_ink : c_wht);
    px_text(tx, wy + 3, title, ent_chime && ctx->key_fx_prog < 6 ? c_wht : c_ink);
    px_hline(wx, wy + 10, ww, c_ink);

    /* Info bar */
    px_text(wx + 5, wy + 12, "3", c_ink);
    px_text(wx + 82, wy + 12, shf_marq ? "SEL" : "640K", c_ink);
    px_hline(wx, wy + 18, ww, c_ink);
    px_hline(wx, wy + 20, ww, c_ink);

    /* Scrollbar */
    int32_t sbx = wx + ww - 8;
    px_vline(sbx, wy + 20, wh - 20, c_ink);
    px_dither_rect(sbx + 1, wy + 27, 6, wh - 34, c_wht, c_dith);
    int32_t thumb_y = wy + 28 + (int32_t)((ctx->frame / 8U) % 8U);
    px_rect(sbx + 1, thumb_y, 6, 11, c_wht);
    px_rect_outline(sbx + 1, thumb_y, 6, 11, c_ink);
    px_hline(sbx, wy + 26, 8, c_ink);
    px_hline(sbx, wy + wh - 7, 8, c_ink);
    px_set(sbx + 4, wy + 22, c_ink);
    px_hline(sbx + 3, wy + 23, 3, c_ink);
    px_hline(sbx + 3, wy + wh - 4, 3, c_ink);
    px_set(sbx + 4, wy + wh - 3, c_ink);

    /* Window icons: Blinking Happy Mac, 3.5" Floppy (bounces on SPACE!), Live WPM NotePad */
    cmap_init(cm);
    cm['K'] = c_ink; cm['W'] = c_bg; cm['P'] = c_crt; cm['S'] = c_shd;
    bool blink = ((ctx->frame % 46U) == 0U);
    px_blit(wx + 9, wy + 24, blink ? SPR_HAPPY_MAC_BLINK : SPR_HAPPY_MAC,
            ARRAY_SIZE(SPR_HAPPY_MAC), cm, false);
    if (shf_marq || (tab_sel && ((ctx->key_fx_prog / 5) % 3 == 0))) {
        px_rect(wx + 10, wy + 43, 14, 7, c_ink);
        px_text(wx + 11, wy + 44, "SYS", c_wht);
    } else {
        px_text(wx + 11, wy + 44, "SYS", c_ink);
    }

    int32_t flop_dy = 0;
    if (spc_hop) {
        int32_t p = (int32_t)ctx->key_fx_prog;
        flop_dy = (p < 8) ? -(4 - iabs32(p - 3)) : ((p < 12) ? -1 : 0);
        if (flop_dy < -4) flop_dy = -4;
    }
    cm['W'] = c_wht;
    px_blit(wx + 41, wy + 25 + flop_dy, SPR_FLOPPY, ARRAY_SIZE(SPR_FLOPPY), cm, false);
    if (spc_hop && flop_dy < 0) {
        px_hline(wx + 43, wy + 40, 10, c_dith);
    }
    if (shf_marq || (tab_sel && ((ctx->key_fx_prog / 5) % 3 == 1))) {
        px_rect(wx + 37, wy + 43, 21, 7, c_ink);
        px_text(wx + 38, wy + 44, "SOFLE", c_wht);
    } else {
        px_text(wx + 38, wy + 44, "SOFLE", c_ink);
    }

    int32_t nx = wx + 66, ny = wy + 23;
    px_rect(nx, ny, 29, 19, c_bg);
    px_rect_outline(nx, ny, 29, 19, c_ink);
    px_hline(nx + 2, ny + 3, 25, c_shd);
    char nbuf[8];
    snprintf(nbuf, sizeof(nbuf), "%uW", (unsigned)ctx->wpm);
    px_text(nx + 4, ny + 5, nbuf, c_ink);
    px_text(nx + 4, ny + 12, ctx->wpm >= 50U ? "MAX" : "OK", c_ink);
    if (tab_sel && ((ctx->key_fx_prog / 5) % 3 == 2)) {
        px_rect(wx + 70, wy + 43, 17, 7, c_ink);
        px_text(wx + 71, wy + 44, "NOTE", c_wht);
    } else {
        px_text(wx + 71, wy + 44, "NOTE", c_ink);
    }

    /* SHIFT: Classic Macintosh marching-ants marquee selection box! */
    if (shf_marq) {
        int32_t mx0 = wx + 4, my0 = wy + 22, mx1 = wx + 61, my1 = wy + 51;
        for (int32_t x = mx0; x <= mx1; x++) {
            if (((x + (int32_t)ctx->frame) & 3) < 2) {
                px_set(x, my0, c_ink);
                px_set(x, my1, c_ink);
            }
        }
        for (int32_t y = my0; y <= my1; y++) {
            if (((y + (int32_t)ctx->frame) & 3) < 2) {
                px_set(mx0, y, c_ink);
                px_set(mx1, y, c_ink);
            }
        }
    }

    /* ENTER: Classic System 1.0 modal chime dialog + sound rings! */
    if (ent_chime && ctx->key_fx_prog < 12) {
        int32_t dx = wx + 22, dy = wy + 22;
        px_rect(dx + 2, dy + 2, 56, 24, c_ink);
        px_rect(dx, dy, 56, 24, c_wht);
        px_rect_outline(dx, dy, 56, 24, c_ink);
        px_rect_outline(dx + 2, dy + 2, 52, 20, c_ink);
        bool flash = (ctx->key_fx_prog < 5) && ((ctx->key_fx_prog & 1) == 0);
        px_rrect(dx + 16, dy + 8, 24, 9, flash ? c_ink : c_wht, 1);
        px_rect_outline(dx + 16, dy + 8, 24, 9, c_ink);
        px_text(dx + 24, dy + 10, "OK", flash ? c_wht : c_ink);
        int32_t cr = 2 + (int32_t)ctx->key_fx_prog;
        px_circle_ring(wx + 16, wy + 31, MIN(12, cr), c_blu);
    }

    /* Desktop right column: Startup Floppy (also hops on SPACE!) & Trash Can (rattles on BSPC!) */
    cm['S'] = c_blu; cm['P'] = c_wht; cm['W'] = c_wht;
    px_blit(126, 15 + flop_dy, SPR_FLOPPY, ARRAY_SIZE(SPR_FLOPPY), cm, false);
    px_rect(125, 31, 16, 7, c_wht);
    px_text(127, 32, "MAC", c_ink);

    int32_t tr_dx = (trsh_rat && ctx->key_fx_prog < 10) ? ((ctx->key_fx_prog & 1) ? 2 : -2) : 0;
    px_blit(127 + tr_dx, 47, SPR_TRASH, ARRAY_SIZE(SPR_TRASH), cm, false);
    if (trsh_rat && ctx->key_fx_prog < 10) {
        int32_t p = (int32_t)ctx->key_fx_prog;
        px_set(130 - p / 2, 44 - p / 3, c_ink);
        px_set(136 + p / 2, 43 - p / 2, c_ink);
        px_set(133, 42 - p / 2, c_red);
    }
    px_rect(122, 63, 22, 7, trsh_rat ? c_ink : c_wht);
    px_text(123, 64, "TRASH", trsh_rat ? c_wht : c_ink);

    /* Subtle animated Mac arrow cursor */
    int32_t cur_x = 58 + (sin32_lut[(ctx->frame / 2U) & 31U] / 18);
    int32_t cur_y = 46 + (sin32_lut[((ctx->frame / 3U) + 8U) & 31U] / 26);
    px_blit(cur_x, cur_y, SPR_MAC_CURSOR, ARRAY_SIZE(SPR_MAC_CURSOR), cm, false);

    snprintf(fl, fl_sz, "MAC84");
    snprintf(fr, fr_sz, "%uW", (unsigned)ctx->wpm);
    *fcol = 0xF1ECDCU;
    *bcol = 0x767266U;
}

/* ============================================================================
 * Theme 1: HELLO 1984 — Keynote Cursive `hello.` + 6-Color Rainbow + Clock
 * ============================================================================ */

static void draw_theme_hello84(const struct sofle_art_ctx *ctx, char *fl, size_t fl_sz, char *fr,
                               size_t fr_sz, uint32_t *fcol, uint32_t *bcol) {
    const uint16_t c_bg = RGB565(0xF2, 0xEE, 0xE0);
    const uint16_t c_scan = RGB565(0xE6, 0xE1, 0xD0);
    const uint16_t c_ink = RGB565(0x16, 0x18, 0x1E);
    const uint16_t c_gry = RGB565(0x8C, 0x87, 0x78);
    const uint16_t c_hi = RGB565(0xFF, 0xFD, 0xF7);
    const uint16_t c_crt = RGB565(0xD5, 0xE6, 0xEA);
    const uint16_t c_blk = RGB565(0x0A, 0x0C, 0x10);
    const uint16_t rb[6] = {
        RGB565(0x61, 0xBB, 0x46), RGB565(0xFD, 0xB8, 0x27), RGB565(0xF5, 0x82, 0x1F),
        RGB565(0xE0, 0x3A, 0x3E), RGB565(0x96, 0x3D, 0x97), RGB565(0x00, 0x9D, 0xDC),
    };

    px_clear(c_bg, STAGE_H);
    for (int32_t y = 0; y < STAGE_H; y += 4) {
        px_hline(0, y, STAGE_W, c_scan);
    }

    static const int8_t corners[][2] = {
        {0, 0}, {1, 0}, {2, 0}, {0, 1}, {1, 1}, {0, 2},
        {149, 0}, {148, 0}, {147, 0}, {149, 1}, {148, 1}, {149, 2},
        {0, 75}, {1, 75}, {0, 74}, {149, 75}, {148, 75}, {149, 74},
    };
    for (size_t i = 0; i < ARRAY_SIZE(corners); i++) {
        px_set(corners[i][0], corners[i][1], c_blk);
    }

    uint16_t cm[128];
    cmap_init(cm);
    cm['G'] = rb[0]; cm['Y'] = rb[1]; cm['O'] = rb[2];
    cm['R'] = rb[3]; cm['P'] = rb[4]; cm['B'] = rb[5];
    px_blit(6, 4, SPR_APPLE_8X8, ARRAY_SIZE(SPR_APPLE_8X8), cm, false);
    px_text(18, 6, "84", c_gry);

    uint32_t sec = (uint32_t)((ctx->now_ms / 1000LL) % 3600LL);
    char clk[16];
    snprintf(clk, sizeof(clk), "%02u:%02u", (unsigned)(sec / 60U), (unsigned)(sec % 60U));
    px_text(124, 6, clk, c_ink);
    px_hline(6, 14, STAGE_W - 12, c_gry);

    /* ENTER: Rainbow firework sparkles bursting behind `hello.`! */
    if (fx_is(ctx, SOFLE_ART_FX_ENTER)) {
        int32_t p = (int32_t)ctx->key_fx_prog;
        int32_t r = 4 + p * 2;
        for (int k = 0; k < 12; k++) {
            int32_t a = (k * 21 + p * 3) & 255;
            int32_t sx = 75 + (cos256(a) * (r + (k & 1) * 14)) / 127;
            int32_t sy = 28 + (sin256(a) * (r / 2 + 4)) / 127;
            px_sparkle4(sx, sy, (p < 8) ? 3 : 2, rb[k % 6], c_hi);
        }
    }

    /* Centered cursive `hello.` with bouncy wave on SPACE & subtle recoil on BSPC */
    int32_t hx = (STAGE_W - 81) / 2 + (fx_recoil(ctx) && ctx->key_fx_prog < 6 ? ((ctx->key_fx_prog & 1) ? 2 : -2) : 0);
    int32_t hy = 20;
    if (fx_is(ctx, SOFLE_ART_FX_SPACE)) {
        int32_t p = (int32_t)ctx->key_fx_prog;
        hy -= (p < 10) ? MAX(0, 4 - iabs32(p - 4)) : 0;
    }
    cmap_init(cm);
    cm['#'] = mod_shift(ctx) ? rb[(ctx->frame / 2U) % 6U] : c_hi;
    px_blit(hx + 1, hy + 1, SPR_HELLO_CURSIVE, ARRAY_SIZE(SPR_HELLO_CURSIVE), cm, false);
    cm['#'] = c_ink;
    px_blit(hx, hy, SPR_HELLO_CURSIVE, ARRAY_SIZE(SPR_HELLO_CURSIVE), cm, false);

    /* 6-color Apple Rainbow ribbon (turbo shimmer on SHIFT, bouncy wave on SPACE!) */
    uint32_t shift = mod_shift(ctx) ? (ctx->frame % 6U)
                                    : ((ctx->wpm >= 25U) ? ((ctx->frame / 4U) % 6U) : 0U);
    for (int32_t i = 0; i < 6; i++) {
        int32_t wy = 46;
        if (fx_is(ctx, SOFLE_ART_FX_SPACE)) {
            wy += (sin256(i * 42 + (int32_t)ctx->key_fx_prog * 22) * fx_env(ctx)) / (127 * 4);
        }
        uint16_t rc = rb[(i + (int32_t)shift) % 6];
        px_rect(10 + i * 21, wy, 21, 3, rc);
        if (mod_shift(ctx) && ((int32_t)((ctx->frame / 2U) % 6U) == i)) {
            px_hline(12 + i * 21, wy + 1, 17, c_hi);
        }
    }
    px_rect(10 + 6 * 21, 46, 4, 3, rb[(5 + (int32_t)shift) % 6]);
    if (fx_is(ctx, SOFLE_ART_FX_TAB)) {
        int32_t sx = 10 + ((int32_t)ctx->key_fx_prog * 9);
        px_sparkle4(MIN(138, sx), 47, 3, rb[5], c_hi);
    }

    /* Happy Mac + compact visual WPM meter (no verbose sentence overlay!) */
    cmap_init(cm);
    cm['K'] = c_ink; cm['W'] = c_hi; cm['P'] = c_crt; cm['S'] = c_gry;
    bool blink = ((ctx->frame % 42U) == 0U) || fx_recoil(ctx);
    px_blit(10, 54, blink ? SPR_HAPPY_MAC_BLINK : SPR_HAPPY_MAC,
            ARRAY_SIZE(SPR_HAPPY_MAC), cm, false);
    int32_t wbar = CLAMP((int32_t)ctx->wpm, 0, 80);
    px_rect_outline(32, 60, 84, 5, c_gry);
    if (wbar > 0) {
        px_rect(34, 62, wbar, 1, ctx->caps_on ? rb[3] : rb[5]);
    }
    char sub[12];
    snprintf(sub, sizeof(sub), "%uW", (unsigned)ctx->wpm);
    px_text(122, 60, sub, ctx->caps_on ? rb[3] : c_ink);

    snprintf(fl, fl_sz, "HELLO84");
    snprintf(fr, fr_sz, "%s", clk);
    *fcol = 0xFBBF24U;
    *bcol = 0x767266U;
}

/* ============================================================================
 * Theme 2: TOASTERS — 1989 Classic Mac After Dark Flying Toasters Screensaver!
 * ============================================================================ */

static void draw_theme_toasters(const struct sofle_art_ctx *ctx, char *fl, size_t fl_sz, char *fr,
                                size_t fr_sz, uint32_t *fcol, uint32_t *bcol) {
    const uint16_t c_bg = RGB565(0x07, 0x09, 0x10);
    const uint16_t c_strk = RGB565(0x16, 0x1D, 0x2E);
    const uint16_t c_out = RGB565(0x1E, 0x24, 0x33);
    const uint16_t c_wht = RGB565(0xF8, 0xFA, 0xFC);
    const uint16_t c_lt = RGB565(0xCB, 0xD5, 0xE1);
    const uint16_t c_mid = RGB565(0x94, 0xA3, 0xB8);
    const uint16_t c_shd = RGB565(0x64, 0x74, 0x8B);
    const uint16_t c_slot = RGB565(0x0B, 0x10, 0x1E);
    const uint16_t c_crst = RGB565(0xB4, 0x62, 0x22);
    const uint16_t c_tst = RGB565(0xEA, 0xB3, 0x68);
    const uint16_t c_but = RGB565(0xFE, 0xF0, 0x8A);
    const uint16_t c_knob = RGB565(0xFB, 0x71, 0x85);
    const uint16_t c_cyn = RGB565(0x38, 0xBD, 0xF8);
    const uint16_t c_pur = RGB565(0xA7, 0x8B, 0xFA);

    px_clear(c_bg, STAGE_H);

    static const uint8_t stars[][3] = {
        {10, 15, 0}, {38, 22, 1}, {76, 12, 2}, {112, 14, 0}, {140, 26, 3},
        {18, 58, 3}, {68, 66, 0}, {96, 68, 1}, {136, 64, 2}, {8, 40, 0},
        {144, 44, 0}, {86, 40, 3},
    };
    const uint16_t scols[4] = {c_wht, c_cyn, c_but, c_pur};
    for (size_t i = 0; i < ARRAY_SIZE(stars); i++) {
        if (((ctx->frame + i * 7U) % 19U) != 0U) {
            px_set(stars[i][0], stars[i][1], scols[stars[i][2]]);
        }
    }

    bool shf_spd = mod_shift(ctx);
    bool ent_gld = fx_is(ctx, SOFLE_ART_FX_ENTER);
    bool spc_pop = fx_is(ctx, SOFLE_ART_FX_SPACE);
    bool bsp_jlt = fx_recoil(ctx);

    /* SHIFT: Diagonal speed lines streaking across starry sky! */
    if (shf_spd) {
        for (int i = 0; i < 10; i++) {
            int32_t sx = ((i * 29 - (int32_t)ctx->frame * 6) % 164 + 164) % 164 - 8;
            int32_t sy = 12 + (i * 13) % 58;
            px_blend_line(sx, sy, sx + 14, sy - 7, (i & 1) ? c_cyn : c_wht, 5);
        }
    }

    uint16_t tmap[128], bmap[128];
    cmap_init(tmap);
    tmap['K'] = c_out;
    tmap['W'] = ent_gld ? c_but : c_wht;
    tmap['L'] = ent_gld ? c_tst : c_lt;
    tmap['G'] = ent_gld ? c_crst : c_mid;
    tmap['S'] = c_shd; tmap['D'] = c_slot; tmap['T'] = c_tst; tmap['A'] = c_knob;
    cmap_init(bmap);
    bmap['K'] = c_out; bmap['B'] = c_crst; bmap['T'] = c_tst; bmap['Y'] = c_but;

    /* Smooth diagonal top-right -> bottom-left glide speed scales with WPM & SHIFT! */
    int32_t spd = 1 + (ctx->wpm / 28) + (shf_spd ? 2 : 0) + (ent_gld ? 1 : 0);
    int32_t prog = (int32_t)(ctx->frame * (uint32_t)spd);
    int32_t jolt = (bsp_jlt && ctx->key_fx_prog < 8) ? ((ctx->key_fx_prog & 1) ? 2 : -2) : 0;

    static const int16_t t_init[3][2] = {{64, 14}, {122, 26}, {32, 48}};
    for (int i = 0; i < 3; i++) {
        int32_t px = ((t_init[i][0] - (prog + i * 24)) % 196 + 196) % 196 - 38 + jolt;
        int32_t py = ((t_init[i][1] + (prog / 2 + i * 16)) % 92) - 10 + (jolt / 2);
        if (ent_gld) {
            px_glow_disc(px + 18, py + 11, 12, c_but, 3);
            px_sparkle4(px + 34, py + 2, 3, c_but, c_wht);
        }
        px_line(px + 28, py + 4, px + 36, py - 1, ent_gld ? c_but : c_strk);
        uint32_t flap_div = (spc_pop || ctx->wpm >= 45U || shf_spd || ctx->caps_on) ? 1U : 4U;
        bool up = (((ctx->frame / flap_div) + (uint32_t)i) & 1U) == 0U;
        if (up) {
            px_blit(px, py, SPR_TOASTER_UP, ARRAY_SIZE(SPR_TOASTER_UP), tmap, false);
        } else {
            px_blit(px, py + 3, SPR_TOASTER_DN, ARRAY_SIZE(SPR_TOASTER_DN), tmap, false);
        }
        if (bsp_jlt && ctx->key_fx_prog < 8) {
            px_set(px + 4, py + 4, c_wht);
            px_set(px + 32, py + 12, c_but);
        }
    }

    int32_t toast_jump = 0;
    if (spc_pop) {
        int32_t p = (int32_t)ctx->key_fx_prog;
        toast_jump = (p < 10) ? -MAX(0, 5 - iabs32(p - 4)) : 0;
    }
    static const int16_t b_init[2][2] = {{20, 22}, {94, 46}};
    for (int i = 0; i < 2; i++) {
        int32_t px = ((b_init[i][0] - (prog + i * 40)) % 180 + 180) % 180 - 16;
        int32_t py = ((b_init[i][1] + (prog / 2 + i * 22)) % 84) - 6 + toast_jump;
        px_line(px + 12, py + 2, px + 18, py - 2, ent_gld ? c_but : c_strk);
        px_blit(px, py, SPR_TOAST, ARRAY_SIZE(SPR_TOAST), bmap, false);
        if (spc_pop && ctx->key_fx_prog < 9) {
            px_sparkle4(px + 7, py - 3, 2, c_but, c_wht);
        }
    }

    uint32_t mult10 = 10U + (ctx->wpm / 5U);
    snprintf(fl, fl_sz, "TOAST");
    snprintf(fr, fr_sz, "%u.%uX", (unsigned)(mult10 / 10U), (unsigned)(mult10 % 10U));
    *fcol = 0xFBBF24U;
    *bcol = 0x303A4AU;
}

/* ============================================================================
 * Theme 3: BONGO v3 — Cozy Midnight Desk + 180-Deg Rotated Ergonomic Sofle!
 * ============================================================================ */

static void draw_bongo_mini_sofle_half(bool is_left, bool active, uint32_t frame, uint16_t c_body_on,
                                       uint16_t c_body_off, uint16_t c_edge_on, uint16_t c_edge_off,
                                       uint16_t c_wht, uint16_t c_dim, uint16_t c_blk,
                                       uint16_t c_grn, uint16_t c_mut) {
    uint16_t edge_c = active ? c_edge_on : c_edge_off;
    uint16_t body_c = active ? c_body_on : c_body_off;

    /* Helper lambda-style macros for exact horizontal mirror around STAGE_W = 150 */
#define SRECT(x, y, w, h, col)                                                                     \
    px_rect(is_left ? (x) : (STAGE_W - (x) - (w)), (y), (w), (h), (col))
#define SPSET(x, y, col) px_set(is_left ? (x) : (STAGE_W - 1 - (x)), (y), (col))

    /* 1. Contoured ergonomic Sofle silhouette rotated 180 deg (facing Bongo Cat at TOP!) */
    SRECT(18, 53, 39, 14, body_c);
    SRECT(30, 56, 20, 15, body_c);
    SRECT(36, 50, 29, 8, body_c);
    SRECT(56, 51, 10, 21, body_c);

    /* 2. Unbroken closed neon perimeter */
    SRECT(18, 53, 18, 1, edge_c);
    SRECT(36, 50, 1, 4, edge_c);
    SRECT(36, 50, 29, 1, edge_c);
    SRECT(65, 51, 1, 21, edge_c);
    SRECT(18, 53, 1, 14, edge_c);
    SRECT(18, 67, 13, 1, edge_c);
    SRECT(30, 67, 1, 4, edge_c);
    SRECT(30, 71, 20, 1, edge_c);
    SRECT(49, 68, 1, 4, edge_c);
    SRECT(49, 68, 8, 1, edge_c);
    SRECT(56, 68, 1, 4, edge_c);
    SRECT(56, 72, 10, 1, edge_c);

    /* 3. Top-inner 3-key curved thumb arc (facing the cat!) */
    static const int8_t th_xy[3][2] = {{37, 53}, {43, 52}, {49, 51}};
    for (int i = 0; i < 3; i++) {
        uint16_t col = (active && i == 1) ? c_wht : edge_c;
        SRECT(th_xy[i][0], th_xy[i][1], 5, 2, col);
    }

    /* 4. 6 staggered columns x 4 solid keycaps flipped 180 deg (middle col furthest down!) */
    static const int8_t col_stag[6] = {0, 0, 2, 4, 2, 1};
    int32_t hi_c = 2 + (int32_t)(frame % 3U);
    for (int32_t c = 0; c < 6; c++) {
        int32_t kx = 20 + c * 6;
        int32_t ky0 = 55 + col_stag[c];
        for (int32_t r = 0; r < 4; r++) {
            int32_t ky = ky0 + r * 3;
            uint16_t kcol;
            if (active) {
                bool lit = (c == hi_c && r <= 1) || (c == 4 && r == 0);
                kcol = lit ? c_wht : c_edge_on;
            } else {
                kcol = (c == 4 && r == 1) ? c_edge_off : c_dim;
            }
            SRECT(kx, ky, 4, 2, kcol);
        }
    }

    /* 5. Top-inner circular EC11 rotary encoder knob (facing cat!) */
    int32_t ecx = is_left ? 61 : (STAGE_W - 1 - 61);
    px_circle_fill(ecx, 54, 3, c_blk);
    SPSET(61, 54, edge_c);
    SPSET(60, 53, active ? c_wht : c_mut);

    /* 6. Bottom-inner vertical miniature OLED window (facing viewer!) */
    SRECT(58, 59, 6, 11, c_blk);
    SRECT(58, 59, 6, 1, edge_c);
    SRECT(58, 69, 6, 1, edge_c);
    SRECT(58, 59, 1, 11, edge_c);
    SRECT(63, 59, 1, 11, edge_c);
    SRECT(59, 61, 4, 1, edge_c);
    SRECT(60, 63, 2, 3, active ? c_wht : c_edge_on);
    SRECT(59, 67, 4, 1, c_grn);

#undef SRECT
#undef SPSET
}

static void draw_theme_bongo(const struct sofle_art_ctx *ctx, char *fl, size_t fl_sz, char *fr,
                             size_t fr_sz, uint32_t *fcol, uint32_t *bcol) {
    const uint16_t c_bg = RGB565(0x10, 0x15, 0x22);
    const uint16_t c_desk = RGB565(0x18, 0x20, 0x30);
    const uint16_t c_out = RGB565(0x14, 0x12, 0x1C);
    const uint16_t c_fur = RGB565(0xFC, 0xFA, 0xF2);
    const uint16_t c_shd = RGB565(0xDD, 0xD5, 0xC4);
    const uint16_t c_pnk = RGB565(0xFB, 0x8F, 0xB2);
    const uint16_t c_eye = RGB565(0x12, 0x15, 0x20);
    const uint16_t c_wht = RGB565(0xFF, 0xFF, 0xFF);
    const uint16_t c_cyn = RGB565(0x38, 0xBD, 0xF8);
    const uint16_t c_cynd = RGB565(0x12, 0x36, 0x4E);
    const uint16_t c_amb = RGB565(0xFB, 0xBF, 0x24);
    const uint16_t c_glow = RGB565(0x52, 0x43, 0x28);
    const uint16_t c_pur = RGB565(0xA7, 0x8B, 0xFA);
    const uint16_t c_dim = RGB565(0x28, 0x32, 0x46);
    const uint16_t c_grn = RGB565(0x34, 0xD3, 0x99);
    const uint16_t c_mut = RGB565(0x8B, 0x98, 0xA9);

    px_clear(c_bg, STAGE_H);

    /* Cozy starry window (upper-left) */
    px_rect(6, 13, 28, 25, c_out);
    px_rect(7, 14, 26, 23, c_bg);
    px_rect_outline(6, 13, 28, 25, c_dim);
    px_vline(19, 14, 23, c_dim);
    px_hline(7, 25, 26, c_dim);
    px_circle_fill(13, 19, 3, c_amb);
    px_circle_fill(15, 18, 3, c_bg);
    px_set(26, 18, c_wht);
    px_set(29, 22, c_cyn);
    px_set(12, 31, c_wht);

    /* Cozy warm desk lamp (upper-right) */
    px_rect(128, 13, 12, 5, c_amb);
    px_rect(126, 18, 16, 3, c_amb);
    px_dither_rect(124, 21, 20, 12, c_glow, c_bg);
    px_vline(138, 21, 27, c_dim);
    px_rect(133, 46, 11, 3, c_dim);

    bool spc_slam = fx_is(ctx, SOFLE_ART_FX_SPACE);
    bool ent_conf = fx_is(ctx, SOFLE_ART_FX_ENTER);
    bool shf_neon = mod_shift(ctx);
    bool flinch   = fx_recoil(ctx);
    bool caps_brw = ctx->caps_on || fx_is(ctx, SOFLE_ART_FX_CAPS);

    /* Floating music notes (bobbing gently when typing!) */
    uint16_t cm[128];
    int32_t nbob = (ctx->bongo_tapping || fx_is(ctx, SOFLE_ART_FX_TAB)) ? ((ctx->frame & 2U) ? -2 : 0) : 0;
    cmap_init(cm);
    cm['C'] = c_cyn;
    px_blit(40, 14 + nbob, SPR_MUSIC_NOTE, ARRAY_SIZE(SPR_MUSIC_NOTE), cm, false);
    cm['C'] = c_grn;
    px_blit(112, 15 - nbob, SPR_MUSIC_NOTE, ARRAY_SIZE(SPR_MUSIC_NOTE), cm, false);
    if (ctx->bongo_tapping || spc_slam) {
        px_rect(105, 11, 2, 2, c_amb);
        px_set(102, 22, c_pnk);
        px_set(38, 28, c_amb);
    }

    /* ENTER: Colorful celebration confetti showering around Bongo Cat! */
    if (ent_conf) {
        const uint16_t ccols[5] = {c_pnk, c_amb, c_cyn, c_grn, c_pur};
        int32_t p = (int32_t)ctx->key_fx_prog;
        for (int i = 0; i < 14; i++) {
            int32_t cxp = 28 + (i * 19 + p * ((i & 1) ? 2 : -2) + 120) % 94;
            int32_t cyp = 10 + ((i * 7 + p * 3) % 34);
            px_rect(cxp, cyp, 2, 2, ccols[i % 5]);
        }
    }

    /* SPACE: Floating hearts & golden stars rising above Bongo Cat! */
    if (spc_slam) {
        int32_t lift = (int32_t)ctx->key_fx_prog / 2;
        px_heart(48, 17 - lift, c_pnk);
        px_heart(98, 17 - lift, c_pnk);
        px_sparkle4(74, 14 - lift / 2, 3, c_amb, c_wht);
    }

    /* Determine live left/right paw slam state (SPACE = DOUBLE-PAW SLAM!) */
    bool l_slam = spc_slam || ctx->left_hit || (ctx->bongo_tapping && ((ctx->bongo_paw & 1U) == 0U));
    bool r_slam = spc_slam || ctx->right_hit || (ctx->bongo_tapping && ((ctx->bongo_paw & 1U) != 0U));
    if (!spc_slam && l_slam && r_slam && !ctx->left_hit && !ctx->right_hit) {
        r_slam = false;
    }

    /* Plump Bongo Cat body centered between the two Sofle halves */
    int32_t cat_y = flinch && ctx->key_fx_prog < 8 ? 23 : 24;
    cmap_init(cm);
    cm['K'] = c_out; cm['W'] = c_fur; cm['S'] = c_shd;
    cm['P'] = c_pnk; cm['E'] = c_eye; cm['H'] = c_wht;
    px_blit(53, cat_y, SPR_BONGO_BODY, ARRAY_SIZE(SPR_BONGO_BODY), cm, false);

    if (flinch && ctx->key_fx_prog < 12) {
        /* Startled O_O flinch eyes + shock ticks! */
        px_rect(60, cat_y + 7, 7, 6, c_fur);
        px_rect(78, cat_y + 7, 7, 6, c_fur);
        px_circle_ring(63, cat_y + 10, 3, c_eye);
        px_circle_fill(63, cat_y + 10, 2, c_wht);
        px_set(63, cat_y + 10, c_eye);
        px_circle_ring(81, cat_y + 10, 3, c_eye);
        px_circle_fill(81, cat_y + 10, 2, c_wht);
        px_set(81, cat_y + 10, c_eye);
        px_text(98, 22, "!", c_amb);
        px_text(46, 22, "!", c_amb);
    } else if ((ctx->frame % 44U) == 0U) {
        /* Blink animation */
        px_rect(61, cat_y + 8, 6, 4, c_fur);
        px_rect(79, cat_y + 8, 6, 4, c_fur);
        px_hline(62, cat_y + 10, 4, c_eye);
        px_hline(80, cat_y + 10, 4, c_eye);
    }

    /* CAPS: Fierce slanted brows! */
    if (caps_brw && !flinch) {
        px_line(60, cat_y + 7, 66, cat_y + 9, c_eye);
        px_line(60, cat_y + 8, 66, cat_y + 10, RGB565(0xFB, 0x71, 0x85));
        px_line(85, cat_y + 7, 79, cat_y + 9, c_eye);
        px_line(85, cat_y + 8, 79, cat_y + 10, RGB565(0xFB, 0x71, 0x85));
    }

    /* Raised paw(s) above desk showing pink toe beans */
    if (!r_slam) {
        px_blit(86, 33, SPR_BONGO_PAW_UP, ARRAY_SIZE(SPR_BONGO_PAW_UP), cm, false);
    }
    if (!l_slam) {
        px_blit(50, 33, SPR_BONGO_PAW_UP, ARRAY_SIZE(SPR_BONGO_PAW_UP), cm, true);
    }

    /* Desk surface + dark desk mat (turbo neon desk edge on SHIFT / rose on CAPS!) */
    px_rect(0, 47, STAGE_W, 29, c_desk);
    if (shf_neon) {
        const uint16_t neons[4] = {c_cyn, c_pnk, c_amb, c_grn};
        for (int32_t x = 0; x < STAGE_W; x += 6) {
            uint16_t nc = neons[((x / 6) + (int32_t)(ctx->frame / 2U)) & 3];
            px_hline(x, 47, 6, nc);
            px_hline(x, 48, 6, rgb565_lerp(nc, c_bg, 4, 8));
        }
    } else {
        px_hline(0, 47, STAGE_W, caps_brw ? c_pnk : c_cyn);
        px_hline(0, 48, STAGE_W, c_cynd);
    }
    px_rect(12, 49, 126, 25, c_bg);
    px_rect_outline(12, 49, 126, 25, shf_neon ? c_cyn : c_dim);

    /* 180-deg rotated mirror-symmetric ergonomic Sofle split keyboard facing the cat! */
    draw_bongo_mini_sofle_half(true, l_slam, ctx->frame, c_cynd, c_desk, c_cyn, c_pur, c_wht,
                               c_dim, c_out, c_grn, c_mut);
    draw_bongo_mini_sofle_half(false, r_slam, ctx->frame, c_cynd, c_desk, c_grn, c_pur, c_wht,
                               c_dim, c_out, c_grn, c_mut);

    /* Wireless 2.4G RF pulse dots in center gap */
    for (int i = 0; i < 3; i++) {
        bool pulse = ((ctx->frame / 4U) % 3U) == (uint32_t)i;
        px_set(71 + i * 4, 61, pulse ? c_cyn : c_dim);
    }

    /* Seamless chubby slamming paw(s) hitting the active Sofle half + impact sparks */
    if (l_slam) {
        px_blit(43, 45, SPR_BONGO_PAW_SLAM, ARRAY_SIZE(SPR_BONGO_PAW_SLAM), cm, false);
        px_line(41, 46, 37, 42, spc_slam ? c_pnk : c_cyn);
        px_line(44, 43, 42, 39, c_amb);
        px_line(38, 49, 34, 48, c_cyn);
    }
    if (r_slam) {
        px_blit(93, 45, SPR_BONGO_PAW_SLAM, ARRAY_SIZE(SPR_BONGO_PAW_SLAM), cm, true);
        px_line(108, 46, 112, 42, spc_slam ? c_pnk : c_grn);
        px_line(105, 43, 107, 39, c_amb);
        px_line(111, 49, 115, 48, c_grn);
    }

    snprintf(fl, fl_sz, "BONGO");
    snprintf(fr, fr_sz, "%uW", (unsigned)ctx->wpm);
    *fcol = ctx->caps_on ? 0xFB7185U : 0x34D399U;
    *bcol = 0x303A4AU;
}

/* ============================================================================
 * Theme 4: LUNA v2 — Shiba/Corgi Pixel Pup + Dusk Mountain Parallax
 * ============================================================================ */

static void draw_theme_luna(const struct sofle_art_ctx *ctx, char *fl, size_t fl_sz, char *fr,
                            size_t fr_sz, uint32_t *fcol, uint32_t *bcol) {
    const uint16_t c_sky0 = RGB565(0x13, 0x16, 0x2B);
    const uint16_t c_sky1 = RGB565(0x21, 0x21, 0x42);
    const uint16_t c_sky2 = RGB565(0x36, 0x2D, 0x52);
    const uint16_t c_mtn = RGB565(0x1A, 0x26, 0x3D);
    const uint16_t c_pine = RGB565(0x12, 0x31, 0x35);
    const uint16_t c_grs0 = RGB565(0x19, 0x4A, 0x3E);
    const uint16_t c_grs1 = RGB565(0x34, 0xD3, 0x99);
    const uint16_t c_out = RGB565(0x14, 0x13, 0x1C);
    const uint16_t c_coat = RGB565(0xD9, 0x8A, 0x3E);
    const uint16_t c_crm = RGB565(0xFA, 0xF5, 0xE8);
    const uint16_t c_scrf = RGB565(0xFB, 0x71, 0x85);
    const uint16_t c_amb = RGB565(0xFB, 0xBF, 0x24);
    const uint16_t c_wht = RGB565(0xFF, 0xFF, 0xFF);
    const uint16_t c_fnc = RGB565(0x64, 0x74, 0x8B);
    const uint16_t c_cld = RGB565(0x47, 0x55, 0x69);
    const uint16_t c_flw = RGB565(0xF4, 0x72, 0xB6);

    px_clear(c_sky0, STAGE_H);
    px_rect(0, 22, STAGE_W, 18, c_sky1);
    px_rect(0, 40, STAGE_W, 14, c_sky2);

    /* Crescent moon & stars */
    px_circle_fill(132, 16, 6, c_amb);
    px_circle_fill(135, 14, 6, c_sky0);
    static const uint8_t st_xy[][2] = {{18, 14}, {48, 11}, {78, 18}, {104, 12}, {62, 26}, {118, 25}};
    for (size_t i = 0; i < ARRAY_SIZE(st_xy); i++) {
        px_set(st_xy[i][0], st_xy[i][1], c_wht);
    }

    bool spc_jmp = fx_is(ctx, SOFLE_ART_FX_SPACE);
    bool ent_woof = fx_is(ctx, SOFLE_ART_FX_ENTER);
    bool shf_spr = mod_shift(ctx);
    bool bsp_skd = fx_recoil(ctx);

    int32_t spd = ((ctx->wpm >= 55U) ? 3 : ((ctx->wpm >= 18U) ? 2 : 1)) + (shf_spr ? 2 : 0);
    int32_t scr = (int32_t)(ctx->frame * (uint32_t)spd);

    /* Slowly drifting clouds */
    for (int i = 0; i < 2; i++) {
        int32_t cx = ((22 + i * 70 - (scr / 4)) % 170 + 170) % 170 - 20;
        int32_t cy = (i == 0) ? 20 : 16;
        px_rrect(cx, cy, 18, 5, c_cld, 2);
        px_rrect(cx + 4, cy - 3, 10, 4, c_fnc, 2);
    }

    /* Distant mountains */
    static const int16_t peaks[][2] = {
        {0, 48}, {22, 32}, {44, 46}, {68, 28}, {94, 46}, {118, 34}, {149, 48},
    };
    for (size_t i = 0; i + 1 < ARRAY_SIZE(peaks); i++) {
        int32_t x0 = peaks[i][0], y0 = peaks[i][1];
        int32_t x1 = peaks[i + 1][0], y1 = peaks[i + 1][1];
        int32_t dx = (x1 > x0) ? (x1 - x0) : 1;
        for (int32_t x = x0; x <= x1; x++) {
            int32_t y = y0 + ((x - x0) * (y1 - y0)) / dx;
            px_vline(x, y, 56 - y, c_mtn);
        }
    }

    /* Parallax pine silhouettes */
    for (int i = 0; i < 6; i++) {
        int32_t p_x = ((i * 27 - (scr / 2)) % 162 + 162) % 162 - 6;
        int32_t ph = (i & 1) ? 12 : 9;
        for (int32_t row = 0; row < ph; row++) {
            int32_t w = 1 + (row * 7) / ph;
            px_hline(p_x - w / 2, 54 - ph + row, w, c_pine);
        }
    }

    /* Scrolling wooden fence */
    px_hline(0, 51, STAGE_W, c_fnc);
    int32_t f_off = scr % 18;
    for (int32_t fx = 18 - f_off; fx < STAGE_W; fx += 18) {
        px_rect(fx, 48, 2, 7, c_fnc);
    }

    /* Grass turf + scrolling dashes & wildflowers */
    px_rect(0, 55, STAGE_W, 21, c_grs0);
    px_hline(0, 55, STAGE_W, c_grs1);
    px_hline(0, 56, STAGE_W, c_grs1);
    for (int i = 0; i < 5; i++) {
        int32_t gx = ((i * 31 - scr) % 156 + 156) % 156 - 6;
        px_rect(gx, (i & 1) ? 67 : 61, 7, 1, c_pine);
        int32_t fx = ((i * 37 + 12 - scr) % 154 + 154) % 154 - 4;
        int32_t fy = (i & 1) ? 65 : 60;
        px_set(fx, fy, (i & 1) ? c_flw : c_amb);
        px_set(fx, fy + 1, c_grs1);
    }

    /* SHIFT: Turbo sprint wind speed lines rushing past Luna! */
    if (shf_spr) {
        for (int i = 0; i < 6; i++) {
            int32_t wx = ((150 - ((int32_t)ctx->frame * 9 + i * 27)) % 160 + 160) % 160 - 10;
            int32_t wy = 18 + i * 6;
            px_blend_line(wx, wy, wx + 12, wy, (i & 1) ? c_wht : RGB565(0x38, 0xBD, 0xF8), 5);
        }
    }

    /* Animated dust puffs when moving fast (or big brake skid puff on BSPC!) */
    if (bsp_skd && ctx->key_fx_prog < 12) {
        int32_t dp = (int32_t)ctx->key_fx_prog;
        px_circle_fill(82 + dp / 2, 53, 3, c_crm);
        px_circle_fill(88 + dp / 2, 51, 2, c_fnc);
        px_circle_fill(76 + dp / 3, 54, 2, c_cld);
    } else if (ctx->wpm >= 15U || ctx->bongo_tapping || shf_spr || spc_jmp) {
        int32_t dp = (int32_t)(ctx->frame & 3U);
        px_circle_fill(38 - dp, 52, 3, c_fnc);
        px_circle_fill(30 - dp, 53, 2, c_cld);
    }

    uint16_t cm[128];
    cmap_init(cm);
    cm['K'] = c_out; cm['O'] = c_coat; cm['W'] = c_crm;
    cm['R'] = ctx->caps_on ? c_amb : c_scrf; cm['P'] = c_scrf; cm['E'] = c_out; cm['H'] = c_wht;
    bool stride = ((ctx->frame / (ctx->wpm >= 45U || shf_spr ? 2U : 4U)) & 1U) == 0U;
    int32_t bob = stride ? 0 : -1;
    if (spc_jmp) {
        int32_t p = (int32_t)ctx->key_fx_prog;
        int32_t arc = (p < 12) ? (6 - iabs32(p - 5)) : 0;
        bob -= MAX(0, arc);
        /* Crisp ground shadow directly beneath mid-air Shiba */
        px_hline(52, 55, 22, c_pine);
    } else if (fx_is(ctx, SOFLE_ART_FX_TAB) && ctx->key_fx_prog < 8) {
        bob -= 2;
    }
    int32_t dog_x = (bsp_skd && ctx->key_fx_prog < 10) ? 41 : 44;
    px_blit(dog_x, 37 + bob, (spc_jmp || stride) ? SPR_LUNA_RUN1 : SPR_LUNA_RUN2,
            ARRAY_SIZE(SPR_LUNA_RUN1), cm, false);

    if (ent_woof) {
        int32_t lift = (int32_t)ctx->key_fx_prog / 3;
        px_heart(86, 23 - lift, c_scrf);
        px_sparkle4(96, 28 - lift / 2, 3, c_amb, c_wht);
    } else if (spc_jmp) {
        int32_t lift = (int32_t)ctx->key_fx_prog / 3;
        px_line(86, 30 - lift, 89, 27 - lift, c_grs1);
        px_line(89, 27 - lift, 92, 30 - lift, c_grs1);
        px_sparkle4(95, 24 - lift, 2, c_amb, c_wht);
    } else if (ctx->wpm >= 20U || ctx->bongo_tapping) {
        /* Visual sprint speed ticks behind Shiba */
        px_hline(34, 41, 6, c_amb);
        px_hline(31, 45, 8, c_grs1);
    }

    snprintf(fl, fl_sz, "LUNA");
    snprintf(fr, fr_sz, "%uW", (unsigned)ctx->wpm);
    *fcol = 0xFBBF24U;
    *bcol = 0x303A4AU;
}

/* ============================================================================
 * Theme 5: WALK v2 — Cozy Rooftop Night Skyline + Orange Tabby & Golden Fish
 * ============================================================================ */

static void draw_theme_walk(const struct sofle_art_ctx *ctx, char *fl, size_t fl_sz, char *fr,
                            size_t fr_sz, uint32_t *fcol, uint32_t *bcol) {
    const uint16_t c_sky0 = RGB565(0x0B, 0x10, 0x22);
    const uint16_t c_sky1 = RGB565(0x14, 0x1B, 0x33);
    const uint16_t c_bldg = RGB565(0x1B, 0x23, 0x3C);
    const uint16_t c_wall = RGB565(0x28, 0x2F, 0x4A);
    const uint16_t c_trim = RGB565(0x47, 0x3A, 0x5C);
    const uint16_t c_out = RGB565(0x14, 0x12, 0x1C);
    const uint16_t c_org = RGB565(0xFB, 0x92, 0x3C);
    const uint16_t c_drk = RGB565(0xC2, 0x5E, 0x18);
    const uint16_t c_crm = RGB565(0xFA, 0xF5, 0xE8);
    const uint16_t c_pnk = RGB565(0xFB, 0x8F, 0xB2);
    const uint16_t c_amb = RGB565(0xFB, 0xBF, 0x24);
    const uint16_t c_yel = RGB565(0xFE, 0xF0, 0x8A);
    const uint16_t c_cyn = RGB565(0x38, 0xBD, 0xF8);
    const uint16_t c_pur = RGB565(0xA7, 0x8B, 0xFA);
    const uint16_t c_grn = RGB565(0x34, 0xD3, 0x99);
    const uint16_t c_pot = RGB565(0xD9, 0x77, 0x46);

    px_clear(c_sky0, STAGE_H);
    px_rect(0, 32, STAGE_W, 26, c_sky1);

    /* Cratered golden crescent moon */
    px_circle_fill(128, 17, 9, c_amb);
    px_circle_fill(132, 14, 8, c_sky0);
    px_set(123, 18, c_org);
    px_set(126, 22, c_org);

    /* Twinkling stars */
    static const uint8_t sxy[][2] = {{20, 15}, {52, 12}, {88, 18}, {108, 11}, {36, 24}};
    for (size_t i = 0; i < ARRAY_SIZE(sxy); i++) {
        px_set(sxy[i][0], sxy[i][1], (i == 2) ? c_cyn : c_yel);
    }
    px_set(68, 14, c_yel);
    px_set(67, 14, c_trim); px_set(69, 14, c_trim);
    px_set(68, 13, c_trim); px_set(68, 15, c_trim);

    /* City skyline silhouettes w/ warm & cool lit windows */
    static const uint8_t bldgs[][3] = {
        {0, 34, 18}, {18, 28, 16}, {34, 38, 14}, {48, 25, 20},
        {68, 35, 16}, {84, 30, 18}, {102, 40, 15}, {117, 32, 18}, {135, 37, 15},
    };
    for (size_t i = 0; i < ARRAY_SIZE(bldgs); i++) {
        int32_t bx = bldgs[i][0], by = bldgs[i][1], bw = bldgs[i][2];
        px_rect(bx, by, bw, 58 - by, c_bldg);
        for (int32_t wy = by + 3; wy < 54; wy += 5) {
            for (int32_t wx = bx + 3; wx < bx + bw - 3; wx += 4) {
                if (((wx * 7 + wy * 13) % 5) == 0) {
                    px_rect(wx, wy, 2, 2, ((wx & 1) == 0) ? c_amb : c_cyn);
                }
            }
        }
    }

    /* Rooftop brick parapet + potted cactus */
    px_rect(0, 58, STAGE_W, 18, c_wall);
    px_hline(0, 58, STAGE_W, c_pur);
    px_hline(0, 59, STAGE_W, c_trim);
    for (int ri = 0; ri < 2; ri++) {
        int32_t by = (ri == 0) ? 64 : 70;
        px_hline(0, by, STAGE_W, c_sky1);
        for (int32_t bx = (ri ? 8 : 0); bx < STAGE_W; bx += 16) {
            px_vline(bx, by - 5, 5, c_sky1);
        }
    }
    px_rect(8, 52, 6, 6, c_pot);
    px_rect(7, 51, 8, 2, c_pot);
    px_rect(10, 45, 3, 6, c_grn);
    px_rect(8, 47, 2, 2, c_grn);
    px_rect(13, 48, 2, 2, c_grn);

    bool spc_pnc = fx_is(ctx, SOFLE_ART_FX_SPACE);
    bool ent_cth = fx_is(ctx, SOFLE_ART_FX_ENTER);
    bool shf_brz = mod_shift(ctx);
    bool bsp_puf = fx_recoil(ctx);

    /* SHIFT: Brisk night rooftop breeze streaks drifting across skyline! */
    if (shf_brz) {
        for (int i = 0; i < 6; i++) {
            int32_t bx = ((150 - ((int32_t)ctx->frame * 7 + i * 29)) % 162 + 162) % 162 - 12;
            int32_t by = 16 + i * 6;
            px_blend_line(bx, by, bx + 11, by, (i & 1) ? c_cyn : c_pur, 5);
        }
    }

    /* Cat position paces gently & responds to SHIFT brisk pace, SPACE pounce, BSPC startle! */
    int32_t phase = (int32_t)(((ctx->frame * (shf_brz ? 2U : 1U)) / 2U) % 72U);
    bool go_left = (phase >= 36);
    int32_t offset = go_left ? (71 - phase) : phase; /* 0..35 */
    int32_t cat_x = 24 + offset;
    int32_t cat_y = 44;
    if (spc_pnc) {
        int32_t p = (int32_t)ctx->key_fx_prog;
        int32_t leap = (p < 12) ? (6 - iabs32(p - 5)) : 0;
        cat_y -= MAX(0, leap);
    } else if (bsp_puf && ctx->key_fx_prog < 10) {
        cat_y -= (ctx->key_fx_prog < 5) ? 3 : 1;
    }
    int32_t fish_x = go_left ? (cat_x - 26) : (cat_x + 56);
    if (fish_x < 18) fish_x = 18;
    if (fish_x > 118) fish_x = 118;
    int32_t swing = fx_is(ctx, SOFLE_ART_FX_TAB) ? 24 : 48;
    int32_t fish_y = 38 + (sin32_lut[(ctx->frame * 2U) & 31U] / swing);

    uint16_t cm[128];
    cmap_init(cm);
    cm['K'] = c_out; cm['O'] = c_org; cm['D'] = c_drk;
    cm['W'] = c_crm; cm['P'] = c_pnk; cm['E'] = c_out; cm['H'] = c_crm;
    bool step = ((ctx->frame / (shf_brz ? 2U : 4U)) & 1U) == 0U;
    px_blit(cat_x, cat_y, (spc_pnc || step) ? SPR_TABBY_1 : SPR_TABBY_2,
            ARRAY_SIZE(SPR_TABBY_1), cm, go_left);

    if (spc_pnc && cat_y < 43) {
        /* Eager upward pounce motion ticks under paws */
        px_vline(cat_x + 12, 55, 3, c_yel);
        px_vline(cat_x + 26, 55, 3, c_yel);
    }
    if (bsp_puf && ctx->key_fx_prog < 10) {
        /* Startled puff & shock exclamation above tabby */
        int32_t p = (int32_t)ctx->key_fx_prog;
        px_circle_fill(cat_x + (go_left ? 34 : 4), 53, 3, c_crm);
        px_text(cat_x + (go_left ? 4 : 28), cat_y - 7 - p / 4, "!", c_amb);
    }

    /* Dangling golden fish lure + string + sparkle trail */
    px_vline(fish_x + 10, 14, fish_y - 13, c_trim);
    cmap_init(cm);
    cm['K'] = c_out; cm['Y'] = c_yel; cm['A'] = c_amb;
    cm['O'] = c_org; cm['E'] = c_out; cm['H'] = c_crm;
    px_blit(fish_x, fish_y, SPR_FISH, ARRAY_SIZE(SPR_FISH), cm, go_left);

    int32_t sp_x = go_left ? (fish_x + 23) : (fish_x - 8);
    px_rect(sp_x, fish_y + 3, 2, 2, c_yel);
    px_set(sp_x + (go_left ? 4 : -4), fish_y + 6, c_cyn);

    /* ENTER: Sparkle catch burst + floating pink heart! */
    if (ent_cth) {
        int32_t lift = (int32_t)ctx->key_fx_prog / 3;
        px_sparkle4(fish_x + 10, fish_y + 4, 4, c_yel, c_crm);
        px_sparkle4(fish_x + 3, fish_y - 1, 2, c_cyn, c_crm);
        px_heart(cat_x + (go_left ? 6 : 26), cat_y - 7 - lift, c_pnk);
    }

    snprintf(fl, fl_sz, "WALK");
    snprintf(fr, fr_sz, "%lu", (unsigned long)ctx->key_count);
    *fcol = 0xFB923CU;
    *bcol = 0x303A4AU;
}

/* ============================================================================
 * Theme 6: EYES v3 — Razor-Sharp Slanted Cyber Eyes (OLED Parity + HD Color)
 * ============================================================================ */

static void dongle_sharp_eye_bounds(int32_t u, bool fierce, int32_t *out_top, int32_t *out_bot) {
    /* u = 0 (outer swept wing) .. 51 (inner pointed corner toward nose bridge) */
    int32_t top = (fierce ? 26 : 20) + (u * (fierce ? 17 : 18)) / 51;
    int32_t bot;
    if (u <= 10) {
        bot = 23 + (u * 23) / 10;
    } else if (u <= 26) {
        bot = 46 + ((u - 10) * 12) / 16;
    } else if (u <= 40) {
        bot = 58 - ((u - 26) * 5) / 14;
    } else {
        bot = 53 - ((u - 40) * 14) / 11;
    }
    if (fierce && bot > top + 3) {
        bot -= 3;
    }
    *out_top = top;
    *out_bot = bot;
}

static void draw_theme_eyes(const struct sofle_art_ctx *ctx, char *fl, size_t fl_sz, char *fr,
                            size_t fr_sz, uint32_t *fcol, uint32_t *bcol) {
    const uint16_t c_bg   = RGB565(0x03, 0x05, 0x0B);
    const uint16_t c_scan = RGB565(0x07, 0x0C, 0x16);
    const uint16_t c_rim  = ctx->caps_on ? RGB565(0x70, 0x10, 0x26) : RGB565(0x0A, 0x3A, 0x5E);
    const uint16_t c_mid  = ctx->caps_on ? RGB565(0xE1, 0x1D, 0x48) : RGB565(0x0E, 0x8C, 0xD6);
    const uint16_t c_main = ctx->caps_on ? RGB565(0xFB, 0x3E, 0x68) : RGB565(0x38, 0xCE, 0xFF);
    const uint16_t c_edge = ctx->caps_on ? RGB565(0xFD, 0xA4, 0xAF) : RGB565(0xA5, 0xF3, 0xFC);
    const uint16_t c_wht  = RGB565(0xFF, 0xFF, 0xFF);
    const uint16_t c_pup  = RGB565(0x04, 0x07, 0x10);
    const uint16_t c_grn  = RGB565(0x34, 0xD3, 0x99);
    const uint16_t c_blsh = RGB565(0xFB, 0x48, 0x74);
    const uint16_t c_hud  = ctx->caps_on ? RGB565(0xFB, 0x71, 0x85) : RGB565(0x38, 0xBD, 0xF8);

    px_clear(c_bg, STAGE_H);
    for (int32_t y = 3; y < STAGE_H; y += 3) {
        px_hline(0, y, STAGE_W, c_scan);
    }

    /* Razor-sharp HUD corner brackets (symmetric 3px top & bottom margins) */
    px_hline(3, 3, 8, c_hud);    px_vline(3, 3, 7, c_hud);
    px_hline(139, 3, 8, c_hud);  px_vline(146, 3, 7, c_hud);
    px_hline(3, 72, 8, c_hud);   px_vline(3, 66, 7, c_hud);
    px_hline(139, 72, 8, c_hud); px_vline(146, 66, 7, c_hud);

    bool spc_hap = fx_is(ctx, SOFLE_ART_FX_SPACE);
    bool ent_str = fx_is(ctx, SOFLE_ART_FX_ENTER);
    bool shf_trb = mod_shift(ctx);
    bool tab_scn = fx_is(ctx, SOFLE_ART_FX_TAB);
    bool bsp_fln = fx_recoil(ctx);
    bool fierce  = ctx->caps_on;

    /* Gaze offset tracks active keyboard half, TAB rapid scan, or idle sway */
    int32_t gx = 0;
    int32_t gy = 0;
    if (tab_scn) {
        gx = (((ctx->key_fx_prog / 2U) & 1U) ? 8 : -8);
    } else if (ctx->left_hit || ctx->last_half == 0U) {
        gx = -7;
    } else if (ctx->right_hit || ctx->last_half == 1U) {
        gx = 7;
    }
    if (!tab_scn && !ctx->bongo_tapping && ctx->wpm < 5U) {
        gx = sin32_lut[(ctx->frame / 3U) & 31U] / 18;
    }

    /* Tiny visual gaze/mood corner indicator LEDs (zero verbose text banner!) */
    px_rect(4, 4, 3, 3, (gx < -2) ? c_grn : c_rim);
    px_rect(143, 4, 3, 3, (gx > 2) ? c_grn : c_rim);
    if (fierce || bsp_fln || ent_str || shf_trb) {
        px_rect(73, 4, 4, 2, (fierce || bsp_fln) ? c_blsh : (ent_str ? RGB565(0xFB, 0xBF, 0x24) : c_edge));
    }

    bool blink = ((ctx->frame % 54U) == 0U);
    bool wink  = (!fierce && !spc_hap && !ent_str && !bsp_fln && ((ctx->frame % 97U) >= 94U));

    for (int e = 0; e < 2; e++) {
        bool is_left = (e == 0);

        /* BSPC/ESC: Razor-sharp startled `> <` chevrons! */
        if (bsp_fln) {
            int32_t jit = (ctx->key_fx_prog < 8 && (ctx->key_fx_prog & 1)) ? 1 : 0;
            int32_t ax = (is_left ? 20 : 129) + jit;
            int32_t bx = (is_left ? 61 : 88) + jit;
            int32_t my = 40;
            for (int32_t t = -2; t <= 2; t++) {
                px_line(ax, my - 13 + t, bx, my + t, (t == 0) ? c_wht : c_main);
                px_line(ax, my + 13 + t, bx, my + t, (t == 0) ? c_wht : c_main);
            }
            /* Sharp slanted brow above flinch */
            int32_t b0x = is_left ? 17 : 132;
            int32_t b1x = is_left ? 63 : 86;
            px_line(b0x, 18, b1x, 26, c_edge);
            px_line(b0x, 19, b1x, 27, c_main);
            continue;
        }

        /* SPACE: OLED-faithful sharp sleek slanted smiling chevron blade + cool brow */
        if (spc_hap) {
            for (int32_t u = 2; u <= 49; u++) {
                int32_t x = is_left ? (16 + u) : (133 - u);
                int32_t by = 16 + (u * 11) / 51;
                px_set(x, by, c_edge);
                px_set(x, by + 1, c_main);
            }
            for (int32_t t = 0; t < 4; t++) {
                uint16_t lc = (t == 1) ? c_wht : ((t == 0) ? c_edge : c_main);
                if (is_left) {
                    px_line(17, 43 + t, 39, 27 + t, lc);
                    px_line(39, 27 + t, 64, 49 + t, lc);
                } else {
                    px_line(132, 43 + t, 110, 27 + t, lc);
                    px_line(110, 27 + t, 85, 49 + t, lc);
                }
            }
            /* Sharp outer wing flick */
            int32_t fx = is_left ? 14 : 135;
            px_line(fx, 41, is_left ? 17 : 132, 43, c_edge);
            continue;
        }

        /* Wink: Left eye razor '>' blade while right eye casts cool side-glare */
        if (wink && is_left) {
            for (int32_t t = 0; t < 2; t++) {
                px_line(16, 17 + t, 64, 29 + t, (t == 0) ? c_edge : c_main);
            }
            for (int32_t t = 0; t < 4; t++) {
                uint16_t lc = (t == 1) ? c_wht : c_main;
                px_line(18, 28 + t, 60, 42 + t, lc);
                px_line(60, 42 + t, 22, 54 + t, lc);
            }
            continue;
        }

        /* Phase-locked sharp slanted single-blade blink */
        if (blink && !fierce) {
            for (int32_t u = 0; u <= 51; u++) {
                int32_t x = is_left ? (16 + u) : (133 - u);
                int32_t y = 33 + (u * 14) / 51;
                px_set(x, y, c_edge);
                px_set(x, y + 1, c_wht);
                px_set(x, y + 2, c_main);
                if (u >= 5 && u <= 46) {
                    px_set(x, y + 3, c_mid);
                }
            }
            px_set(is_left ? 14 : 135, 31, c_edge);
            px_set(is_left ? 15 : 134, 32, c_main);
            continue;
        }

        /* 1. Luminous razor-slanted almond-blade eye socket (column-clipped, zero puffy rounding!) */
        for (int32_t u = 0; u <= 51; u++) {
            int32_t top, bot;
            dongle_sharp_eye_bounds(u, fierce, &top, &bot);
            if (bot < top) continue;
            int32_t x = is_left ? (16 + u) : (133 - u);

            /* Crisp 1px outer neon glow border (widens 1px on SHIFT turbo!) */
            px_set(x, top - 1, shf_trb ? c_mid : c_rim);
            px_set(x, bot + 1, c_rim);

            /* Solid crisp cyber eye fill w/ sharp upper specular blade & lower shading */
            px_vline(x, top, bot - top + 1, c_main);
            px_set(x, top, c_edge);
            if (bot - top >= 4) {
                px_set(x, top + 1, (u < 34) ? c_wht : c_edge);
                px_set(x, bot, c_mid);
            }
        }

        /* 2. Focused pupil offset (predatory inward glare on CAPS, side-eye on wink) */
        int32_t dx = gx;
        int32_t dy = gy;
        if (fierce) {
            dx = is_left ? 7 : -7;
            dy = 2;
        } else if (wink && !is_left) {
            dx = -9;
            dy = 0;
        }

        /* 3. Sleek vertical feline/mecha dark iris STRICTLY clipped inside slanted eyelids! */
        int32_t pcx = (is_left ? 42 : 107) + dx;
        int32_t pcy = 41 + dy;
        int32_t rx = fierce ? 5 : (shf_trb ? 7 : 9);   /* Razor vertical slit on CAPS! */
        int32_t ry = fierce ? 13 : 15;

        for (int32_t u = 0; u <= 51; u++) {
            int32_t x = is_left ? (16 + u) : (133 - u);
            int32_t ox = iabs32(x - pcx);
            if (ox > rx) continue;

            int32_t top, bot;
            dongle_sharp_eye_bounds(u, fierce, &top, &bot);
            /* Keen diamond-tapered vertical blade iris */
            int32_t span = (ry * (rx + 1 - ox)) / (rx + 1);
            int32_t y0 = MAX(top + 2, pcy - span);
            int32_t y1 = MIN(bot - 1, pcy + span);
            if (y1 >= y0) {
                px_vline(x, y0, y1 - y0 + 1, c_pup);
                /* Razor 1px electric inner iris contour */
                if (ox == rx) {
                    px_vline(x, y0, y1 - y0 + 1, c_mid);
                } else {
                    px_set(x, y0, c_mid);
                    px_set(x, y1, c_mid);
                }
            }
        }

        /* 4. Sharp specular catchlights, Hyped ENTER star, or fierce cold razor glint */
        if (ent_str) {
            int32_t arm = ((ctx->key_fx_prog / 2U) & 1U) ? 8 : 6;
            uint16_t gold = RGB565(0xFE, 0xF0, 0x8A);
            px_hline(pcx - arm, pcy, arm * 2 + 1, gold);
            px_vline(pcx, pcy - arm, arm * 2 + 1, gold);
            px_line(pcx - 4, pcy - 4, pcx + 4, pcy + 4, RGB565(0xFB, 0xBF, 0x24));
            px_line(pcx + 4, pcy - 4, pcx - 4, pcy + 4, RGB565(0xFB, 0xBF, 0x24));
            px_rect(pcx - 1, pcy - 1, 3, 3, c_wht);
            /* Outer wing electric sparks */
            px_sparkle4(is_left ? 13 : 136, 17, 3, gold, c_wht);
            px_sparkle4(is_left ? 65 : 84, 56, 2, c_edge, c_wht);
        } else if (fierce) {
            /* Cold razor vertical specular glint near top of slit pupil */
            px_vline(pcx, pcy - 6, 4, c_wht);
            px_set(pcx + (is_left ? -1 : 1), pcy - 6, c_edge);
            px_set(pcx, pcy + 4, c_main);
        } else {
            /* Sharp anime/cyber rectangular catchlight + lower diagonal pinpoint */
            int32_t gx0 = pcx + (is_left ? -4 : 2);
            px_rect(gx0, pcy - 6, 3, 4, c_wht);
            px_set(gx0 + (is_left ? 3 : -1), pcy - 6, c_edge);
            px_rect(pcx + (is_left ? 3 : -4), pcy + 4, 2, 2, c_edge);
            px_set(pcx + (is_left ? 3 : -4), pcy + 4, c_wht);
        }

        /* SHIFT: Electric wing sparks along outer blades */
        if (shf_trb) {
            int32_t sx = is_left ? 12 : 137;
            int32_t sy = 20 + (int32_t)(ctx->frame & 7U) * 2;
            px_sparkle4(sx, sy, 3, c_edge, c_wht);
            px_line(is_left ? 11 : 138, 18, is_left ? 15 : 134, 21, c_wht);
        }

        /* TAB: Razor laser scanline slicing cleanly inside slanted socket */
        if (tab_scn) {
            int32_t su = ((int32_t)ctx->key_fx_prog * 51) / 15;
            int32_t top, bot;
            dongle_sharp_eye_bounds(su, fierce, &top, &bot);
            int32_t sx = is_left ? (16 + su) : (133 - su);
            if (bot > top) {
                px_vline(sx, top, bot - top + 1, c_wht);
                px_blend_line(sx + (is_left ? -1 : 1), top, sx + (is_left ? -1 : 1), bot, c_edge, 6);
            }
        }

        /* 5. Razor-sharp slanted eyebrow & fierce outer eyeliner wing flick (straight from OLED!) */
        int32_t brow_off = fierce ? 5 : 6;
        for (int32_t u = 0; u <= 49; u++) {
            int32_t top, bot;
            dongle_sharp_eye_bounds(u, fierce, &top, &bot);
            int32_t x = is_left ? (16 + u) : (133 - u);
            int32_t by = top - brow_off + (fierce ? (u / 12) : 0);
            px_set(x, by, c_edge);
            px_set(x, by + 1, c_main);
            if (fierce && u >= 10) {
                px_set(x, by + 2, c_mid);
            }
        }
        /* Sharp upturned outer eyeliner wing flick */
        int32_t wing_y = fierce ? 25 : 19;
        if (is_left) {
            px_line(12, wing_y - 2, 16, wing_y + 1, c_edge);
            px_line(13, wing_y - 1, 16, wing_y + 2, c_main);
        } else {
            px_line(137, wing_y - 2, 133, wing_y + 1, c_edge);
            px_line(136, wing_y - 1, 133, wing_y + 2, c_main);
        }
    }

    /* Sleek diagonal cyber cheek slashes (`///`) */
    for (int side = 0; side < 2; side++) {
        int32_t bx = (side == 0) ? 14 : 126;
        for (int i = 0; i < 3; i++) {
            px_line(bx + i * 4, 64, bx + i * 4 + 2, 60, c_blsh);
        }
    }

    /* Crisp angular cyber mouth (sharp smirk / grit / grin — zero soft round lips!) */
    if (bsp_fln) {
        px_line(72, 65, 75, 62, c_blsh);
        px_line(75, 62, 78, 65, c_blsh);
        px_line(72, 65, 75, 67, c_blsh);
        px_line(75, 67, 78, 65, c_blsh);
    } else if (ent_str || spc_hap) {
        px_line(67, 63, 75, 67, c_edge);
        px_line(75, 67, 83, 63, c_edge);
        px_line(68, 63, 82, 63, c_main);
    } else if (fierce) {
        /* Sharp gritted line tilted slightly */
        px_line(68, 65, 81, 64, c_main);
        px_line(69, 66, 80, 65, c_mid);
    } else {
        /* Cool asymmetric cyber smirk */
        px_line(69, 65, 78, 65, c_main);
        px_line(78, 65, 82, 62, c_edge);
    }

    snprintf(fl, fl_sz, "EYES");
    snprintf(fr, fr_sz, "CAP");
    *fcol = fierce ? 0xFB3E68U : 0x38CEFFU;
    *bcol = fierce ? 0xFB3E68U : 0x38CEFFU;
}

/* ============================================================================
 * Theme 7: RAINBOW EQ — 6-Color Apple Typing Spectrum + Phosphor Oscilloscope
 * ============================================================================ */

static uint8_t eq_lvl[16];
static uint8_t eq_peak[16];

static void draw_theme_eq(const struct sofle_art_ctx *ctx, char *fl, size_t fl_sz, char *fr,
                          size_t fr_sz, uint32_t *fcol, uint32_t *bcol) {
    const uint16_t c_bg = RGB565(0x09, 0x0D, 0x14);
    const uint16_t c_grd = RGB565(0x14, 0x1C, 0x28);
    const uint16_t c_off = RGB565(0x1E, 0x28, 0x38);
    const uint16_t c_wht = RGB565(0xF8, 0xFA, 0xFC);
    const uint16_t c_scp = RGB565(0x34, 0xD3, 0x99);
    const uint16_t c_sbg = RGB565(0x10, 0x36, 0x29);
    const uint16_t c_amb = RGB565(0xFD, 0xB8, 0x27);

    const uint16_t bar_cols[16] = {
        RGB565(0x61, 0xBB, 0x46), RGB565(0x61, 0xBB, 0x46), RGB565(0xA3, 0xE6, 0x35),
        RGB565(0xFD, 0xB8, 0x27), RGB565(0xFD, 0xB8, 0x27), RGB565(0xF5, 0x82, 0x1F),
        RGB565(0xF5, 0x82, 0x1F), RGB565(0xE0, 0x3A, 0x3E), RGB565(0xE0, 0x3A, 0x3E),
        RGB565(0xF4, 0x72, 0xB6), RGB565(0x96, 0x3D, 0x97), RGB565(0x96, 0x3D, 0x97),
        RGB565(0x00, 0x9D, 0xDC), RGB565(0x00, 0x9D, 0xDC), RGB565(0x38, 0xBD, 0xF8),
        RGB565(0x38, 0xBD, 0xF8),
    };

    px_clear(c_bg, STAGE_H);
    for (int32_t y = 14; y < 54; y += 8) {
        px_hline(4, y, STAGE_W - 8, c_grd);
    }

    bool spc_bass = fx_is(ctx, SOFLE_ART_FX_SPACE);
    bool ent_strb = fx_is(ctx, SOFLE_ART_FX_ENTER);
    bool shf_gain = mod_shift(ctx);
    bool bsp_dip  = fx_recoil(ctx);
    bool tab_swp  = fx_is(ctx, SOFLE_ART_FX_TAB);

    /* Compact 6-color visual Apple rainbow emblem top-left + compact peak readout */
    for (int i = 0; i < 6; i++) {
        px_rect(6 + i * 5, 4, 4, 3, bar_cols[(i * 3) & 15]);
    }
    char pk[8];
    snprintf(pk, sizeof(pk), "P%u", (unsigned)ctx->wpm_peak);
    px_text(144 - px_text_w(pk), 3, pk, spc_bass ? c_scp : (shf_gain ? c_amb : c_wht));

    /* Update 16 reactive spectrum bars + gravity peak-hold caps */
    int32_t base_amp = 3 + (ctx->wpm / 9) + (ctx->bongo_tapping ? 4 : 0) + (shf_gain ? 4 : 0);
    if (base_amp > 14) base_amp = 14;
    for (int i = 0; i < 16; i++) {
        int32_t s = sin32_lut[((ctx->frame * 2U) + (uint32_t)i * 3U) & 31U];
        int32_t target = base_amp + (s * 4) / 128;
        if (ctx->left_hit && i < 8) target += 3;
        if (ctx->right_hit && i >= 8) target += 3;
        if (spc_bass) {
            /* SPACE: Full-spectrum bass shockwave surging across all 16 bands! */
            int32_t shock = (fx_env(ctx) * 10) / 15;
            target += shock;
        }
        if (tab_swp && iabs32(i - (int32_t)ctx->key_fx_prog) <= 1) {
            target = 14;
        }
        if (bsp_dip && ctx->key_fx_prog < 10) {
            target = MAX(1, target - 6);
        }
        if (target < 1) target = 1;
        if (target > 14) target = 14;

        if (target > eq_lvl[i]) {
            eq_lvl[i] = (uint8_t)target;
        } else if (bsp_dip && ctx->key_fx_prog < 8) {
            eq_lvl[i] = (uint8_t)target;
        } else if (eq_lvl[i] > 1 && ((ctx->frame & 1U) == 0U)) {
            eq_lvl[i]--;
        }
        if (eq_lvl[i] >= eq_peak[i]) {
            eq_peak[i] = eq_lvl[i];
        } else if (eq_peak[i] > 1 && ((ctx->frame % 4U) == 0U)) {
            eq_peak[i]--;
        }

        int32_t bx = 7 + i * 9;
        for (int32_t seg = 0; seg < 14; seg++) {
            int32_t sy = 51 - seg * 3;
            uint16_t scol = bar_cols[i];
            if (ent_strb && seg >= eq_lvl[i] - 2 && seg < eq_lvl[i]) {
                scol = bar_cols[(i + (int32_t)ctx->frame * 2) & 15];
            }
            px_rect(bx, sy, 6, 2, (seg < eq_lvl[i]) ? scol : c_off);
        }
        int32_t ps = (eq_peak[i] > 0) ? (eq_peak[i] - 1) : 0;
        if (ps > 13) ps = 13;
        uint16_t pcol = ent_strb ? bar_cols[(i + (int32_t)ctx->frame * 3) & 15]
                                 : (ctx->caps_on ? RGB565(0xFB, 0x71, 0x85) : c_wht);
        px_rect(bx, 51 - ps * 3, 6, 2, pcol);
        if (ent_strb && ctx->key_fx_prog < 10) {
            px_hline(bx, 11, 6, bar_cols[(i + (int32_t)ctx->frame * 2) & 15]);
        }
    }

    /* Bottom phosphor oscilloscope strip */
    px_rect(6, 57, 138, 15, c_sbg);
    px_rect_outline(6, 57, 138, 15, shf_gain ? c_amb : c_grd);
    px_hline(7, 64, 136, c_grd);
    int32_t amp = 2 + (ctx->wpm / 22) + (ctx->bongo_tapping ? 2 : 0) + (shf_gain ? 2 : 0) +
                  (spc_bass ? 3 : 0);
    if (amp > 6) amp = 6;
    int32_t prev_y = 64;
    for (int32_t x = 8; x < 142; x++) {
        int32_t dist = (x > 74) ? (x - 74) : (74 - x);
        int32_t env = (dist < 46) ? (46 - dist) : 0;
        int32_t wv = (sin32_lut[((uint32_t)x + ctx->frame * 3U) & 31U] * amp * env) / (127 * 46);
        if (bsp_dip && ctx->key_fx_prog < 10 && x > 50 && x < 98) {
            /* BSPC: Crisp digital scope glitch dip */
            wv = ((x & 4) ? -5 : 5);
        }
        int32_t ny = 64 - wv;
        if (ny < 59) ny = 59;
        if (ny > 70) ny = 70;
        uint16_t lcol = bsp_dip ? RGB565(0xFB, 0x71, 0x85)
                                : (spc_bass ? c_wht : (ent_strb ? bar_cols[(x / 9) & 15] : c_scp));
        px_line(x - 1, prev_y, x, ny, lcol);
        prev_y = ny;
    }

    snprintf(fl, fl_sz, "EQ");
    snprintf(fr, fr_sz, "%uW", (unsigned)ctx->wpm);
    *fcol = 0xF472B6U;
    *bcol = 0x303A4AU;
}

/* ============================================================================
 * Theme 8: MATRIX — Full-Color Emerald/Cyan Digital Rain + HEX Keys HUD
 * ============================================================================ */

static void draw_theme_matrix(const struct sofle_art_ctx *ctx, char *fl, size_t fl_sz, char *fr,
                              size_t fr_sz, uint32_t *fcol, uint32_t *bcol) {
    const uint16_t c_bg = RGB565(0x05, 0x0B, 0x08);
    const uint16_t c_hud = RGB565(0x0A, 0x14, 0x12);
    const uint16_t c_g[7] = {
        RGB565(0xEC, 0xFD, 0xF5), /* 0: Blinding mint-white head */
        RGB565(0x99, 0xF6, 0xE4), /* 1: Cyan-mint glow */
        RGB565(0x34, 0xD3, 0x99), /* 2: Neon emerald */
        RGB565(0x22, 0xB8, 0x7B), /* 3: Bright green */
        RGB565(0x16, 0x7A, 0x52), /* 4: Mid emerald */
        RGB565(0x0F, 0x45, 0x2F), /* 5: Low emerald */
        RGB565(0x09, 0x1E, 0x15), /* 6: Dim trail */
    };

    px_clear(c_bg, STAGE_H);

    bool spc_srg = fx_is(ctx, SOFLE_ART_FX_SPACE);
    bool ent_ok  = fx_is(ctx, SOFLE_ART_FX_ENTER);
    bool shf_hyp = mod_shift(ctx);
    bool bsp_glt = fx_recoil(ctx);
    bool tab_swp = fx_is(ctx, SOFLE_ART_FX_TAB);

    static const char glyphs[] = "0123456789ABCDEFZMKSOFLE";
    static const uint8_t seeds[18] = {
        11, 47, 5, 61, 29, 17, 53, 3, 37, 67, 23, 41, 13, 59, 31, 7, 43, 19,
    };
    int32_t spd = 1 + (ctx->wpm / 35) + (shf_hyp ? 2 : 0);
    int32_t surge_y = spc_srg ? ((int32_t)ctx->key_fx_prog * 6) : -99;

    for (int col = 0; col < 18; col++) {
        int32_t cx = 4 + col * 8;
        int32_t col_spd = spd + (col & 1);
        int32_t head_y = (int32_t)((seeds[col] + ctx->frame * (uint32_t)col_spd * 2U) % 108U) - 8;
        int32_t len = 5 + (col % 5) + (shf_hyp ? 2 : 0);
        for (int k = 0; k < len; k++) {
            int32_t gy = head_y - k * 7;
            if (gy < 1 || gy > STAGE_H - 6) {
                continue;
            }
            int ci = (k < 7) ? k : 6;
            uint16_t gc = c_g[ci];
            if (spc_srg && iabs32(gy - surge_y) <= 10) {
                gc = c_g[0]; /* SPACE: Blinding white code surge wave! */
            } else if (bsp_glt && ctx->key_fx_prog < 10 && iabs32(gy - 28) <= 8) {
                gc = RGB565(0xFB, 0x71, 0x85);
            }
            uint32_t gi = ((uint32_t)col * 5U + (uint32_t)k * 7U + (ctx->frame / 6U)) % 24U;
            px_char3x5(cx, gy, glyphs[gi], gc);
        }
    }

    if (tab_swp) {
        int32_t sy = 6 + ((int32_t)ctx->key_fx_prog * 4);
        px_blend_line(0, sy, STAGE_W - 1, sy, c_g[1], 6);
    }
    if (bsp_glt && ctx->key_fx_prog < 11) {
        /* BSPC/ESC: Crimson digital glitch line tear across matrix! */
        int32_t gy = 22 + ((int32_t)ctx->key_fx_prog * 2);
        px_hline(0, gy, STAGE_W, RGB565(0xF4, 0x3F, 0x5E));
        px_blend_line(0, gy + 1, STAGE_W - 1, gy + 1, RGB565(0xFB, 0x71, 0x85), 5);
        px_rect(18 + (int32_t)(ctx->frame & 7U) * 10, gy - 2, 24, 5, RGB565(0x9F, 0x12, 0x39));
    }

    /* Compact floating HEX HUD chip w/ 2px outer black halo */
    int32_t hx = 52, hy = 57, hw = 46, hh = 13;
    px_rect(hx - 2, hy - 2, hw + 4, hh + 4, c_bg);
    px_rect(hx, hy, hw, hh, (ent_ok && ctx->key_fx_prog < 6) ? c_g[4] : c_hud);
    px_rect_outline(hx, hy, hw, hh,
                    bsp_glt ? RGB565(0xFB, 0x71, 0x85)
                            : ((spc_srg || ent_ok) ? c_g[0] : c_g[2]));
    if (ent_ok) {
        px_text(hx + 19, hy + 4, "OK", c_g[0]);
    } else {
        char hbuf[12];
        snprintf(hbuf, sizeof(hbuf), "0x%04lX", (unsigned long)(ctx->key_count & 0xFFFFUL));
        px_text(hx + (hw - px_text_w(hbuf)) / 2, hy + 4, hbuf,
                ctx->caps_on ? RGB565(0xFB, 0x71, 0x85) : c_g[0]);
    }

    snprintf(fl, fl_sz, "MTRX");
    snprintf(fr, fr_sz, "0x%04lX", (unsigned long)(ctx->key_count & 0xFFFFUL));
    *fcol = 0x34D399U;
    *bcol = 0x303A4AU;
}

/* ============================================================================
 * Theme 9: SYNTHWAVE — 1984 Outrun Striped Sunset + 3D Perspective Grid
 * ============================================================================ */

static void draw_theme_synth(const struct sofle_art_ctx *ctx, char *fl, size_t fl_sz, char *fr,
                             size_t fr_sz, uint32_t *fcol, uint32_t *bcol) {
    const uint16_t c_sky0 = RGB565(0x0D, 0x07, 0x20);
    const uint16_t c_sky1 = RGB565(0x1B, 0x0B, 0x3A);
    const uint16_t c_sky2 = RGB565(0x36, 0x10, 0x54);
    const uint16_t c_s0 = RGB565(0xFE, 0xF0, 0x8A);
    const uint16_t c_s1 = RGB565(0xFB, 0xBF, 0x24);
    const uint16_t c_s2 = RGB565(0xFB, 0x92, 0x3C);
    const uint16_t c_s3 = RGB565(0xF4, 0x3F, 0x5E);
    const uint16_t c_s4 = RGB565(0xEC, 0x48, 0x99);
    const uint16_t c_mtn = RGB565(0x10, 0x0A, 0x26);
    const uint16_t c_cyn = RGB565(0x38, 0xBD, 0xF8);
    const uint16_t c_mag = RGB565(0xC0, 0x26, 0xD3);
    const uint16_t c_gnd = RGB565(0x16, 0x09, 0x2E);
    const uint16_t c_wht = RGB565(0xF8, 0xFA, 0xFC);

    px_clear(c_sky0, STAGE_H);
    px_rect(0, 16, STAGE_W, 14, c_sky1);
    px_rect(0, 30, STAGE_W, 14, c_sky2);

    static const uint8_t st[][2] = {
        {12, 10}, {28, 16}, {46, 8}, {104, 11}, {124, 18}, {140, 9}, {20, 24}, {134, 26},
    };
    for (size_t i = 0; i < ARRAY_SIZE(st); i++) {
        px_set(st[i][0], st[i][1], c_wht);
    }
    px_set(36, 12, c_cyn);
    px_set(114, 14, c_cyn);

    bool spc_flr = fx_is(ctx, SOFLE_ART_FX_SPACE);
    bool ent_ntr = fx_is(ctx, SOFLE_ART_FX_ENTER);
    bool shf_hyp = mod_shift(ctx);
    bool bsp_crt = fx_recoil(ctx);

    /* Iconic 1984 Outrun striped sun (center 75, 34, radius 20) + SPACE solar flare pulse! */
    const int32_t cx = 75, cy = 34, rad = 20;
    if (spc_flr) {
        int32_t fr = rad + 1 + (int32_t)ctx->key_fx_prog;
        px_glow_disc(cx, cy, MIN(30, rad + 6), c_s1, 4);
        px_circle_ring(cx, cy, MIN(36, fr), c_s0);
        if (fr > 24) px_circle_ring(cx, cy, MIN(34, fr - 3), c_s4);
    }
    for (int32_t dy = -rad; dy <= 10; dy++) {
        int32_t y = cy + dy;
        if (y >= 44 || y == 32 || y == 36 || y == 39 || y == 40 || y == 42) {
            continue;
        }
        uint16_t scol = (spc_flr && ctx->key_fx_prog < 5)
                            ? c_wht
                            : ((dy < -11) ? c_s0
                               : (dy < -4) ? c_s1
                               : (dy < 1) ? c_s2
                               : (dy < 6) ? c_s3 : c_s4);
        int32_t span = (int32_t)isqrt32((uint32_t)(rad * rad - dy * dy));
        px_hline(cx - span, y, span * 2 + 1, scol);
    }

    /* Jagged mountains flanking the sun w/ neon cyan rim */
    static const int16_t m_l[][2] = {{0, 44}, {14, 29}, {28, 40}, {42, 26}, {58, 43}};
    static const int16_t m_r[][2] = {{92, 43}, {108, 28}, {122, 39}, {136, 30}, {149, 44}};
    for (int side = 0; side < 2; side++) {
        const int16_t (*pts)[2] = side ? m_r : m_l;
        for (int i = 0; i < 4; i++) {
            int32_t x0 = pts[i][0], y0 = pts[i][1];
            int32_t x1 = pts[i + 1][0], y1 = pts[i + 1][1];
            int32_t dx = (x1 > x0) ? (x1 - x0) : 1;
            for (int32_t x = x0; x <= x1; x++) {
                int32_t y = y0 + ((x - x0) * (y1 - y0)) / dx;
                px_vline(x, y, 44 - y, c_mtn);
                px_set(x, y, ent_ntr ? c_wht : c_cyn);
            }
        }
    }

    /* Scrolling 3D perspective neon grid (accelerates smoothly with WPM & SHIFT!) */
    px_rect(0, 44, STAGE_W, 32, c_gnd);
    px_hline(0, 44, STAGE_W, ent_ntr ? c_wht : c_s4);
    px_hline(0, 45, STAGE_W, ent_ntr ? c_s0 : c_cyn);
    if (ent_ntr) {
        /* ENTER: Blinding nitro horizon flash beam! */
        int32_t env = fx_env(ctx);
        px_blend_line(0, 43, STAGE_W - 1, 43, c_wht, MIN(8, env));
        px_blend_line(0, 46, STAGE_W - 1, 46, c_cyn, MIN(7, env));
        px_glow_disc(75, 44, 18, c_cyn, MIN(6, env / 2 + 1));
    }

    uint32_t gspd = 1U + (ctx->wpm / 24U) + (shf_hyp ? 2U : 0U) + (ent_ntr ? 2U : 0U);
    uint32_t phase = (ctx->frame * gspd) % 16U;
    for (int i = 0; i < 6; i++) {
        /* Exponential spacing in z for true 3D forward motion */
        uint32_t t = (uint32_t)i * 16U + phase; /* 0..95 */
        int32_t hy = 46 + (int32_t)((t * t) / 310U);
        if (hy >= 46 && hy < STAGE_H) {
            px_hline(0, hy, STAGE_W, (shf_hyp && (i & 1)) ? c_cyn : c_mag);
        }
    }

    static const int16_t rays[8] = {-110, -72, -40, -14, 14, 40, 72, 110};
    for (int i = 0; i < 8; i++) {
        uint16_t rcol = ent_ntr ? c_wht
                                : ((rays[i] >= -40 && rays[i] <= 40) ? c_cyn : c_mag);
        px_line(75, 45, 75 + rays[i], 75, rcol);
    }

    if (bsp_crt && ctx->key_fx_prog < 10) {
        /* BSPC: Retro CRT tracking glitch scanlines! */
        int32_t gy = 38 + ((int32_t)ctx->key_fx_prog * 2);
        px_hline(0, gy, STAGE_W, c_cyn);
        px_hline(12, gy + 2, STAGE_W - 24, c_s4);
        px_hline(0, gy + 4, STAGE_W - 18, c_wht);
    }

    px_text(4, 3, "84", (ctx->caps_on || ent_ntr) ? c_s0 : c_cyn);

    snprintf(fl, fl_sz, "SYNTH");
    snprintf(fr, fr_sz, "%uW", (unsigned)ctx->wpm);
    *fcol = 0xF472B6U;
    *bcol = 0x303A4AU;
}

/* ============================================================================
 * Theme 10: SONAR RADAR — HD Tactical Emerald CRT Radar + Phosphor Sweep + Blips
 * ============================================================================ */
static void draw_theme_radar(const struct sofle_art_ctx *ctx, char *fl, size_t fl_sz, char *fr,
                             size_t fr_sz, uint32_t *fcol, uint32_t *bcol) {
    const uint16_t c_bg   = RGB565(0x04, 0x0E, 0x0B);
    const uint16_t c_scan = RGB565(0x06, 0x16, 0x11);
    const uint16_t c_grid = RGB565(0x0E, 0x44, 0x32);
    const uint16_t c_grn  = RGB565(0x34, 0xD3, 0x99);
    const uint16_t c_hi   = RGB565(0xA7, 0xF3, 0xD0);
    const uint16_t c_cyn  = RGB565(0x38, 0xBD, 0xF8);
    const uint16_t c_amb  = RGB565(0xFB, 0xBF, 0x24);
    const uint16_t c_cor  = RGB565(0xFB, 0x71, 0x85);

    px_clear(c_bg, STAGE_H);
    for (int32_t y = 0; y < STAGE_H; y += 3) {
        px_hline(0, y, STAGE_W, c_scan);
    }

    const int32_t cx = 75, cy = 40, R = 31;
    px_glow_disc(cx, cy, R + 2, RGB565(0x06, 0x4E, 0x3B), 3);

    /* Concentric radar rings + crosshairs + 45-deg azimuth ticks */
    px_circle_ring(cx, cy, R, c_grn);
    px_circle_ring(cx, cy, 21, c_grid);
    px_circle_ring(cx, cy, 11, c_grid);
    px_hline(cx - R, cy, R * 2 + 1, c_grid);
    px_vline(cx, cy - R, R * 2 + 1, c_grid);
    for (int i = 0; i < 8; i++) {
        int32_t a = i * 8;
        int32_t x1 = cx + (egg_cos64(a) * (R - 2)) / 127;
        int32_t y1 = cy + (egg_sin64(a) * (R - 2)) / 127;
        int32_t x2 = cx + (egg_cos64(a) * (R + 2)) / 127;
        int32_t y2 = cy + (egg_sin64(a) * (R + 2)) / 127;
        px_line(x1, y1, x2, y2, c_grn);
    }

    bool spc_png = fx_is(ctx, SOFLE_ART_FX_SPACE);
    bool ent_lck = fx_is(ctx, SOFLE_ART_FX_ENTER);
    bool shf_2x  = mod_shift(ctx);
    bool bsp_stc = fx_recoil(ctx);

    /* Silky high-res phosphor trailing sweep wedge (2x sweep turbo on SHIFT!) */
    int32_t spd = (4 + (int32_t)(ctx->wpm / 12U)) * (shf_2x ? 2 : 1);
    int32_t head_a256 = (int32_t)((ctx->frame * (uint32_t)spd) & 255U);
    int32_t head_a = head_a256 >> 2;
    for (int32_t trail = 44; trail >= 1; trail--) {
        int32_t a = (head_a256 - trail) & 255;
        int32_t tx = cx + (cos256(a) * (R - 1)) / 127;
        int32_t ty = cy + (sin256(a) * (R - 1)) / 127;
        int32_t al = 1 + ((44 - trail) * (shf_2x ? 6 : 5)) / 44;
        px_blend_line(cx, cy, tx, ty, c_grn, al);
    }
    int32_t hx = cx + (cos256(head_a256) * (R - 1)) / 127;
    int32_t hy = cy + (sin256(head_a256) * (R - 1)) / 127;
    px_line(cx, cy, hx, hy, c_hi);
    px_circle_fill(cx, cy, 2, c_hi);

    /* SPACE: Expanding emerald sonar ping ring radiating from center! */
    if (spc_png) {
        int32_t pr = 3 + ((int32_t)ctx->key_fx_prog * (R - 3)) / 15;
        px_circle_ring(cx, cy, pr, c_hi);
        if (pr > 4) px_circle_ring(cx, cy, pr - 2, c_grn);
    }

    /* 5 Tactical Blips flaring when swept over (or ALL 5 target-lock flare on ENTER!) */
    static const int8_t blips[5][3] = {
        {8, 16, 0}, {21, 25, 1}, {36, 18, 0}, {49, 26, 2}, {58, 12, 1},
    };
    const uint16_t bcols[3] = {c_cyn, c_amb, c_cor};
    for (int i = 0; i < 5; i++) {
        int32_t ba = blips[i][0];
        int32_t br = blips[i][1];
        int32_t bx = cx + (egg_cos64(ba) * br) / 127;
        int32_t by = cy + (egg_sin64(ba) * br) / 127;
        int32_t age = (head_a - ba) & 63;
        uint16_t bc = ctx->caps_on ? c_cor : bcols[blips[i][2]];
        if (ent_lck) {
            px_rect_outline(bx - 3, by - 3, 7, 7, c_amb);
            px_circle_fill(bx, by, 1, c_hi);
        } else if (age < 10) {
            px_circle_ring(bx, by, 2 + age / 3, bc);
            px_circle_fill(bx, by, 1, c_hi);
        } else if (age < 38) {
            px_blend(bx, by, bc, 8 - (age - 10) / 4);
            px_blend(bx + 1, by, bc, 5 - (age - 10) / 6);
        }
    }

    /* BSPC/ESC: Brief tactical static noise flicker inside scope! */
    if (bsp_stc && ctx->key_fx_prog < 10) {
        for (int n = 0; n < 24; n++) {
            int32_t sx = cx - 24 + ((n * 19 + (int32_t)ctx->frame * 11) % 49);
            int32_t sy = cy - 22 + ((n * 13 + (int32_t)ctx->frame * 7) % 45);
            px_set(sx, sy, (n & 1) ? c_hi : c_amb);
        }
        px_hline(cx - 26, cy - 8 + (int32_t)ctx->key_fx_prog * 2, 52, c_amb);
    }

    /* Left & Right Minimal Tactical Visual Panels (numeric azimuth + LED pips + signal bars) */
    char hbuf[10];
    snprintf(hbuf, sizeof(hbuf), "%03u", (unsigned)((head_a256 * 360) / 256));
    px_text(5, 5, hbuf, shf_2x ? c_amb : c_hi);
    px_hline(5, 13, 30, c_grid);
    for (int i = 0; i < 5; i++) {
        uint16_t lc = ent_lck ? c_amb : (ctx->caps_on ? c_cor : bcols[blips[i][2]]);
        px_rect(5 + i * 6, 17, 4, 3, lc);
    }
    if (spc_png || ctx->caps_on) {
        px_rect(5, 24, 30, 2, ctx->caps_on ? c_cor : c_hi);
    }
    /* Mini signal bars bottom-left */
    for (int i = 0; i < 6; i++) {
        int32_t bh = 4 + (int32_t)((ctx->wpm / 10U + (uint32_t)i * 3U + ctx->frame / 2U) % 14U);
        px_rect(5 + i * 5, 68 - bh, 3, bh, (i >= 4) ? c_amb : c_grn);
    }

    /* Right panel: L/R hit LEDs + compact WPM + live bar */
    px_text(116, 5, "L", ctx->left_hit ? c_cyn : c_grid);
    px_rect(123, 6, 4, 3, ctx->left_hit ? c_cyn : c_grid);
    px_text(132, 5, "R", ctx->right_hit ? c_grn : c_grid);
    px_rect(139, 6, 4, 3, ctx->right_hit ? c_grn : c_grid);
    px_hline(115, 13, 30, c_grid);
    snprintf(hbuf, sizeof(hbuf), "%uW", (unsigned)ctx->wpm);
    px_text(116, 45, hbuf, c_hi);
    px_rect_outline(114, 56, 32, 12, c_grid);
    int32_t meter_w = MIN(28, 4 + (int32_t)ctx->wpm / 4);
    px_rect(116, 58, meter_w, 8, ctx->caps_on ? c_cor : c_grn);

    snprintf(fl, fl_sz, "RADR");
    snprintf(fr, fr_sz, "%uW", (unsigned)ctx->wpm);
    *fcol = 0x34D399U;
    *bcol = 0x166545U;
}

/* ============================================================================
 * Theme 11: REEF AQUARIUM — Sunlit Coral Reef + Clownfish, Blue Tang & Angelfish
 * ============================================================================ */
static void draw_theme_aquarium(const struct sofle_art_ctx *ctx, char *fl, size_t fl_sz, char *fr,
                                size_t fr_sz, uint32_t *fcol, uint32_t *bcol) {
    fb_w = STAGE_W;
    fb_clip_h = STAGE_H;

    int32_t f = (int32_t)ctx->frame;
    /* Clean dark-teal canopy above water so header text never collides with waves! */
    px_vgrad_band(0, 13, RGB565(0x06, 0x1D, 0x32), RGB565(0x0C, 0x42, 0x62));
    px_vgrad_band(13, 65, RGB565(0x0D, 0x4C, 0x70), RGB565(0x04, 0x17, 0x2C));

    /* Diagonal translucent sunlit underwater god-rays */
    for (int r = 0; r < 4; r++) {
        int32_t rx = 20 + r * 36 + (egg_sin64(f + r * 12) * 5) / 127;
        for (int w = 0; w < 6; w++) {
            px_blend_line(rx + w, 13, rx + w - 14, 63, RGB565(0x7D, 0xD3, 0xFC), (w == 2 || w == 3) ? 2 : 1);
        }
    }

    /* Animated shimmering turquoise water surface (y=12..15) */
    for (int32_t x = 0; x < STAGE_W; x++) {
        int32_t sy = 13 + (egg_sin64(x * 2 + f * 3) * 2) / 127;
        px_set(x, sy, RGB565(0x67, 0xE8, 0xF9));
        px_blend(x, sy + 1, RGB565(0xE0, 0xF2, 0xFE), 4);
    }

    /* Distant miniature school of 4 glowing neon tetras */
    for (int t = 0; t < 4; t++) {
        int32_t tx = ((f * 2 + 12 + t * 9) % 162) - 8;
        int32_t ty = 22 + (t & 1) * 4 + (egg_sin64(f * 3 + t * 10) * 2) / 127;
        px_hline(tx, ty, 3, RGB565(0x38, 0xBD, 0xF8));
        px_set(tx + 2, ty + 1, RGB565(0xFB, 0x71, 0x85));
    }

    /* Sandy golden seabed (y=65..75) + coral pebbles + coral reef + kelp */
    for (int32_t x = 0; x < STAGE_W; x++) {
        int32_t sb = 66 + (egg_sin64(x / 2 + 8) * 2) / 127;
        px_vline(x, sb, STAGE_H - sb, RGB565(0xB8, 0x8B, 0x52));
        px_set(x, sb, RGB565(0xE6, 0xC4, 0x86));
    }
    px_vgrad_band(70, 76, RGB565(0x9A, 0x70, 0x3E), RGB565(0x6E, 0x4C, 0x28));
    px_rrect(52, 68, 7, 4, RGB565(0x64, 0x74, 0x8B), 1);
    px_rrect(86, 69, 6, 3, RGB565(0x78, 0x71, 0x6C), 1);

    /* Coral reef silhouettes (pink staghorn left, purple anemone right) */
    px_line(18, 67, 14, 54, RGB565(0xFB, 0x71, 0x85));
    px_line(16, 61, 22, 55, RGB565(0xFB, 0x71, 0x85));
    px_line(15, 58, 10, 52, RGB565(0xF4, 0x3F, 0x5E));
    px_line(20, 67, 25, 58, RGB565(0xFB, 0x71, 0x85));
    px_circle_fill(108, 66, 5, RGB565(0x93, 0x33, 0xEA));
    for (int a = -3; a <= 3; a++) {
        px_line(108 + a, 63, 108 + a * 2 + (egg_sin64(f * 3 + a * 6) / 64), 54 + iabs32(a),
                RGB565(0xE8, 0x79, 0xF9));
    }

    /* 5 Swaying Emerald Kelp Stalks */
    static const uint8_t kelp_x[5] = {8, 36, 72, 126, 140};
    static const uint8_t kelp_h[5] = {24, 18, 15, 22, 26};
    for (int k = 0; k < 5; k++) {
        for (int32_t dy = 0; dy < kelp_h[k]; dy++) {
            int32_t sway = (egg_sin64(f * 2 + dy * 3 + k * 11) * (dy / 5 + 1)) / 127;
            int32_t kx = kelp_x[k] + sway;
            int32_t ky = 67 - dy;
            px_set(kx, ky, (dy & 2) ? RGB565(0x34, 0xD3, 0x99) : RGB565(0x10, 0xB9, 0x81));
            px_set(kx + 1, ky, RGB565(0x05, 0x96, 0x69));
        }
    }

    /* Charming Multi-Color Tropical Fish Sprites! */
    static const char *const clown_spr[9] = {
        ".....KKKKKK...",
        "...KKOOWWOOOK.",
        "KK.KOOWWOOOWK.",
        "KOKOOWWOOOWKKK",
        "KOOOWWOOOWOOK.",
        "KOKOOWWOOOWKKK",
        "KK.KOOWWOOOWK.",
        "...KKOOWWOOOK.",
        ".....KKKKKK...",
    };
    static const char *const tang_spr[9] = {
        "....KKKKKKK...",
        "..KKBBBBBBBKK.",
        "YYKBBKKBBBWWBK",
        "YYKBBBBKKBKBKK",
        "YYKBBBBBBBBBBK",
        "YYKBBBBBBBBBBK",
        "..KBBBBBBBBBKK",
        "...KKKKKKKKK..",
        "..............",
    };
    static const char *const angel_spr[11] = {
        "......KK.....",
        ".....KYYK....",
        "....KYYKYK...",
        "...KYYKYYKK..",
        "KK.KYKYYWKYK.",
        "KYKKYKYYKKYYK",
        "KK.KYKYYKYYK.",
        "...KYYKYYKK..",
        "....KYYKYK...",
        ".....KYYK....",
        "......KK.....",
    };
    uint16_t fm[128];
    cmap_init(fm);
    fm['K'] = RGB565(0x0B, 0x13, 0x20);
    fm['O'] = RGB565(0xFB, 0x7D, 0x20);
    fm['W'] = RGB565(0xFF, 0xFF, 0xFF);
    fm['B'] = RGB565(0x25, 0x63, 0xEB);
    fm['Y'] = RGB565(0xFD, 0xE0, 0x47);

    bool spc_bub = fx_is(ctx, SOFLE_ART_FX_SPACE);
    bool ent_fed = fx_is(ctx, SOFLE_ART_FX_ENTER);
    bool shf_cur = mod_shift(ctx);
    bool bsp_spl = fx_recoil(ctx);

    int32_t spd = 1 + (int32_t)(ctx->wpm / 45U) + (shf_cur ? 1 : 0);
    int32_t fx1 = ((f * spd * 2) % 180) - 16;
    int32_t fy1 = 27 + (egg_sin64(f * 2) * 5) / 127;
    px_blit(fx1, fy1, clown_spr, 9, fm, false);

    int32_t fx2 = 160 - (((f * spd * 2 + 54) % 182));
    int32_t fy2 = 44 + (egg_sin64(f * 2 + 20) * 5) / 127;
    px_blit(fx2, fy2, tang_spr, 9, fm, true);

    int32_t fx3 = ((f * spd + 85) % 176) - 14;
    int32_t fy3 = 34 + (egg_cos64(f * 2 + 9) * 5) / 127;
    px_blit(fx3, fy3, angel_spr, 11, fm, false);

    /* SHIFT: Swift translucent underwater current streamlines! */
    if (shf_cur) {
        for (int i = 0; i < 6; i++) {
            int32_t cxp = ((f * 7 + i * 29) % 162) - 12;
            int32_t cyp = 20 + i * 7;
            px_blend_line(cxp, cyp, cxp + 14, cyp, RGB565(0xBA, 0xE6, 0xFD), 4);
        }
    }

    /* Rising translucent bubbles + SPACE rising bubble column burst! */
    for (int b = 0; b < 8; b++) {
        int32_t bx = 18 + b * 17 + (egg_sin64(f * 3 + b * 7) * 2) / 127;
        int32_t by = 65 - ((f * 2 + b * 11) % 48);
        px_circle_ring(bx, by, (b & 1) ? 2 : 1, RGB565(0xBA, 0xE6, 0xFD));
        px_set(bx, by, RGB565(0xFF, 0xFF, 0xFF));
    }
    if (spc_bub) {
        int32_t p = (int32_t)ctx->key_fx_prog;
        for (int b = 0; b < 14; b++) {
            int32_t bx = 30 + (b * 7) + (sin256(p * 20 + b * 31) * 3) / 127;
            int32_t by = 66 - p * 3 - (b % 4) * 5;
            if (by > 14 && by < 67) {
                px_circle_ring(bx, by, (b % 3 == 0) ? 2 : 1, RGB565(0xE0, 0xF2, 0xFE));
                px_set(bx, by, RGB565(0xFF, 0xFF, 0xFF));
            }
        }
    }

    /* ENTER: Golden food pellet shower across the reef! */
    if (ent_fed) {
        int32_t p = (int32_t)ctx->key_fx_prog;
        for (int g = 0; g < 10; g++) {
            int32_t pxp = 26 + g * 11 + (sin256(g * 29 + p * 12) * 2) / 127;
            int32_t pyp = 15 + p * 3 + (g % 3) * 5;
            if (pyp < 64) {
                px_rect(pxp, pyp, 2, 2, RGB565(0xFE, 0xF0, 0x8A));
                px_set(pxp, pyp, RGB565(0xFF, 0xFF, 0xFF));
            }
        }
    } else if (ctx->bongo_tapping || ctx->left_hit || ctx->right_hit) {
        for (int p = 0; p < 3; p++) {
            int32_t py = 16 + ((f * 2 + p * 14) % 34);
            px_rect(64 + p * 10, py, 2, 2, RGB565(0xFB, 0xBF, 0x24));
        }
    }

    /* BSPC: Startled surface water splash droplets! */
    if (bsp_spl && ctx->key_fx_prog < 10) {
        int32_t p = (int32_t)ctx->key_fx_prog;
        for (int d = -3; d <= 3; d++) {
            int32_t dx = 75 + d * (3 + p);
            int32_t dy = 13 - MAX(0, 5 - iabs32(p - 3)) + iabs32(d);
            px_rect(dx, dy, 2, 2, RGB565(0xE0, 0xF2, 0xFE));
        }
    }

    snprintf(fl, fl_sz, "FISH");
    snprintf(fr, fr_sz, "%uW", (unsigned)ctx->wpm);
    *fcol = 0x22D3EEU;
    *bcol = 0x155E75U;
}

/* ============================================================================
 * Theme 12: STARFIGHTER DUEL — Deep-Space Laser Dogfight w/ Shields & Ion Trails
 * ============================================================================ */
static void draw_theme_duel(const struct sofle_art_ctx *ctx, char *fl, size_t fl_sz, char *fr,
                            size_t fr_sz, uint32_t *fcol, uint32_t *bcol) {
    fb_w = STAGE_W;
    fb_clip_h = STAGE_H;

    int32_t f = (int32_t)ctx->frame;
    px_vgrad_band(0, 76, RGB565(0x04, 0x06, 0x14), RGB565(0x11, 0x0B, 0x26));
    px_glow_disc(44, 36, 24, RGB565(0x06, 0xB6, 0xD4), 2);
    px_glow_disc(108, 44, 24, RGB565(0xE1, 0x1D, 0x48), 2);

    /* Parallax scrolling space stars */
    for (int i = 0; i < 28; i++) {
        int32_t sx = (i * 37 + f * (1 + (i & 1))) % 150;
        int32_t sy = 11 + (i * 19) % 61;
        px_set(sx, sy, (i % 3 == 0) ? RGB565(0x93, 0xC5, 0xFD) : RGB565(0xE2, 0xE8, 0xF0));
    }

    /* Sleek Rebel X-Wing (Left, 18x13) vs Imperial TIE Interceptor (Right, 18x13) */
    static const char *const xwing_spr[13] = {
        "..KKKK............",
        ".KWWWWKK..........",
        "KRRWWWWWKK........",
        "..KKWWWWWWKK......",
        "....KKWWWWWWKKKK..",
        "..KKKKWWCCWWWWWWKK",
        "KBBWWWWCCCWWWWWWWW",
        "..KKKKWWCCWWWWWWKK",
        "....KKWWWWWWKKKK..",
        "..KKWWWWWWKK......",
        "KRRWWWWWKK........",
        ".KWWWWKK..........",
        "..KKKK............",
    };
    static const char *const tie_spr[13] = {
        "........KKKKKKKK..",
        "......KKSSSSSSSSKK",
        ".....KSSKDDDDDDKSS",
        "....KSSKDDDDKK..KK",
        "....KKKKKK........",
        "..KKSSKKSSKK......",
        "KKSSGGEEGGSSKK....",
        "..KKSSKKSSKK......",
        "....KKKKKK........",
        "....KSSKDDDDKK..KK",
        ".....KSSKDDDDDDKSS",
        "......KKSSSSSSSSKK",
        "........KKKKKKKK..",
    };
    uint16_t dm[128];
    cmap_init(dm);
    dm['K'] = RGB565(0x0B, 0x0E, 0x18);
    dm['W'] = RGB565(0xF1, 0xF5, 0xF9);
    dm['C'] = RGB565(0x38, 0xBD, 0xF8);
    dm['B'] = RGB565(0x60, 0xA5, 0xFA);
    dm['R'] = RGB565(0xFB, 0x71, 0x85);
    dm['G'] = RGB565(0x34, 0xD3, 0x99);
    dm['E'] = RGB565(0xFB, 0xBF, 0x24);
    dm['S'] = RGB565(0xCB, 0xD5, 0xE1);
    dm['D'] = RGB565(0x33, 0x41, 0x55);

    int32_t lx = 14 + (egg_sin64(f * 2) * 5) / 127;
    int32_t ly = 36 + (egg_cos64(f * 3) * 14) / 127;
    int32_t rx = 118 + (egg_cos64(f * 2 + 12) * 5) / 127;
    int32_t ry = 36 + (egg_sin64(f * 3 + 8) * 14) / 127;

    bool spc_slv = fx_is(ctx, SOFLE_ART_FX_SPACE);
    bool ent_bmg = fx_is(ctx, SOFLE_ART_FX_ENTER);
    bool shf_ion = mod_shift(ctx);
    bool bsp_shd = fx_recoil(ctx);

    /* Ion engine glow trails (blazing ion thrusters on SHIFT!) */
    int32_t thr = shf_ion ? 18 : 10;
    px_blend_line(lx - thr, ly + 6, lx, ly + 6, RGB565(0x38, 0xBD, 0xF8), shf_ion ? 8 : 6);
    if (shf_ion) {
        px_glow_disc(lx - 2, ly + 6, 7, RGB565(0x38, 0xBD, 0xF8), 6);
        px_blend_line(lx - thr + 2, ly + 5, lx, ly + 5, RGB565(0xFF, 0xFF, 0xFF), 7);
        px_glow_disc(rx + 20, ry + 6, 7, RGB565(0x34, 0xD3, 0x99), 6);
    }
    px_blend_line(lx - (thr - 3), ly + 2, lx + 1, ly + 2, RGB565(0xFB, 0x71, 0x85), 5);
    px_blend_line(lx - (thr - 3), ly + 10, lx + 1, ly + 10, RGB565(0xFB, 0x71, 0x85), 5);
    px_blend_line(rx + 18, ry + 6, rx + 18 + thr, ry + 6, RGB565(0x34, 0xD3, 0x99), shf_ion ? 8 : 6);

    px_blit(lx, ly, xwing_spr, 13, dm, false);
    px_blit(rx, ry, tie_spr, 13, dm, false);

    /* Cross-screen Rebel crimson/cyan bolts vs Imperial emerald bolts (rapid salvo on SPACE!) */
    int n_bolts = spc_slv ? 5 : 3;
    for (int b = 0; b < n_bolts; b++) {
        int32_t p1 = (f * (spc_slv ? 10 : 7) + b * 20) % 96;
        int32_t bx1 = lx + 18 + p1;
        int32_t by1 = ly + ((b & 1) ? 2 : 10);
        if (bx1 < rx + 2) {
            px_rect(bx1, by1, spc_slv ? 11 : 9, 2, RGB565(0xFB, 0x71, 0x85));
            px_hline(bx1 + 2, by1, 5, RGB565(0xFE, 0xF0, 0x8A));
        }
        int32_t p2 = (f * 7 + b * 32 + 16) % 96;
        int32_t bx2 = rx - p2;
        int32_t by2 = ry + ((b & 1) ? 3 : 9);
        if (bx2 > lx + 14) {
            px_rect(bx2 - 8, by2, 9, 2, RGB565(0x34, 0xD3, 0x99));
            px_hline(bx2 - 6, by2, 5, RGB565(0xEC, 0xFD, 0xF5));
        }
    }

    /* ENTER: Mega plasma beam blasting straight across the screen! */
    if (ent_bmg) {
        int32_t env = fx_env(ctx);
        int32_t by = ly + 6;
        int32_t bw = 1 + (env / 4);
        for (int32_t dy = -bw; dy <= bw; dy++) {
            uint16_t bc = (iabs32(dy) <= 1) ? RGB565(0xFF, 0xFF, 0xFF) : RGB565(0x38, 0xBD, 0xF8);
            px_blend_line(lx + 18, by + dy, STAGE_W - 1, by + dy, bc, MIN(8, env / 2 + 2));
        }
        px_glow_disc(lx + 18, by, 7, RGB565(0xFE, 0xF0, 0x8A), MIN(7, env / 2 + 1));
        px_sparkle4(rx + 2, by, 5, RGB565(0xFE, 0xF0, 0x8A), RGB565(0xFF, 0xFF, 0xFF));
    }

    /* BSPC: Deflector shield flash dome around fighter! */
    if (bsp_shd) {
        px_circle_ring(lx + 9, ly + 6, 13, RGB565(0x38, 0xBD, 0xF8));
        px_circle_ring(lx + 9, ly + 6, 11, RGB565(0xFE, 0xF0, 0x8A));
        px_glow_disc(lx + 20, ly + 6, 6, RGB565(0xFB, 0xBF, 0x24), 5);
    }

    /* Crisp directional shield arc + sparks ONLY on glancing hit */
    if ((f % 16) < 3) {
        px_glow_disc(rx + 1, ry + 6, 5, RGB565(0xFB, 0xBF, 0x24), 5);
        for (int dy = -6; dy <= 6; dy++) {
            px_blend(rx - 2 + (dy * dy) / 14, ry + 6 + dy, RGB565(0x34, 0xD3, 0x99), 6);
        }
    }
    if (((f + 8) % 16) < 3) {
        px_glow_disc(lx + 18, ly + 6, 5, RGB565(0x38, 0xBD, 0xF8), 5);
        for (int dy = -6; dy <= 6; dy++) {
            px_blend(lx + 20 - (dy * dy) / 14, ly + 6 + dy, RGB565(0x38, 0xBD, 0xF8), 6);
        }
    }

    /* Compact arcade fighter shield bars (left Rebel cyan, right Imperial emerald) */
    px_rect_outline(4, 3, 24, 4, RGB565(0x38, 0xBD, 0xF8));
    px_rect(5, 4, bsp_shd ? 22 : 16, 2, (ent_bmg || spc_slv) ? RGB565(0xFE, 0xF0, 0x8A) : RGB565(0x38, 0xBD, 0xF8));
    px_rect_outline(122, 3, 24, 4, RGB565(0x34, 0xD3, 0x99));
    px_rect(123, 4, ctx->caps_on ? 10 : 18, 2, RGB565(0x34, 0xD3, 0x99));

    snprintf(fl, fl_sz, "DUEL");
    snprintf(fr, fr_sz, "%uW", (unsigned)ctx->wpm);
    *fcol = 0xFB7185U;
    *bcol = 0x4C1D35U;
}

/* ============================================================================
 * Theme 13: STORM HORIZON — Coastal Thunderstorm + Smooth Volumetric Lighthouse
 * ============================================================================ */
static void draw_theme_storm(const struct sofle_art_ctx *ctx, char *fl, size_t fl_sz, char *fr,
                             size_t fr_sz, uint32_t *fcol, uint32_t *bcol) {
    fb_w = STAGE_W;
    fb_clip_h = STAGE_H;

    bool spc_lht = fx_is(ctx, SOFLE_ART_FX_SPACE);
    bool ent_dbl = fx_is(ctx, SOFLE_ART_FX_ENTER);
    bool shf_gal = mod_shift(ctx);
    bool bsp_shk = fx_recoil(ctx);

    int32_t f = (int32_t)ctx->frame;
    int32_t shk = (bsp_shk && ctx->key_fx_prog < 8) ? ((ctx->key_fx_prog & 1) ? 2 : -2) : 0;
    bool bolt = ctx->caps_on || ent_dbl || ((f % 16) == 8) || ((f % 16) == 9) || ((f % 16) == 11);

    uint16_t s0 = bolt ? RGB565(0x28, 0x40, 0x66) : RGB565(0x08, 0x0E, 0x1C);
    uint16_t s1 = bolt ? RGB565(0x47, 0x62, 0x8A) : RGB565(0x19, 0x25, 0x3C);
    px_vgrad_band(0, 56, s0, s1);

    /* Smooth per-pixel volumetric golden Lighthouse searchlight cone (bright flare on SPACE!) */
    int32_t beam_slope = (egg_sin64(f * (fx_is(ctx, SOFLE_ART_FX_TAB) ? 5 : 2)) * 14) / 127;
    int32_t beam_boost = spc_lht ? 3 : 0;
    for (int32_t x = 23; x < STAGE_W; x++) {
        int32_t dx = x - 22;
        int32_t yc = 34 + shk + (beam_slope * dx) / 127;
        int32_t half_h = 2 + (dx * (spc_lht ? 20 : 15)) / 127;
        int32_t dist_att = (6 + beam_boost) - (dx * 3) / 127;
        for (int32_t dy = -half_h; dy <= half_h; dy++) {
            int32_t yy = yc + dy;
            if (yy < 14 || yy >= 58) continue;
            int32_t edge = half_h - iabs32(dy);
            int32_t al = MIN(8, (dist_att * (edge + 1)) / (half_h + 1));
            if (al > 0) {
                uint16_t bcol_c = (spc_lht && iabs32(dy) <= 2) ? RGB565(0xFF, 0xFF, 0xFF)
                                                               : RGB565(0xFE, 0xF0, 0x8A);
                px_blend(x, yy, bcol_c, al);
            }
        }
    }

    /* Forked cyan-white cloud-to-sea lightning bolt (ENTER summons DOUBLE forked lightning!) */
    if (bolt) {
        int n_bolts = ent_dbl ? 2 : 1;
        for (int b = 0; b < n_bolts; b++) {
            int32_t lx = (b == 0) ? (84 + (((f / 16) * 27) % 44)) : (54 + ((f * 7) % 24));
            int32_t cx = lx;
            for (int32_t y = 17; y < 57; y += 7) {
                int32_t nx = cx + ((((y * 11 + f * 3 + b * 17) % 11) - 5));
                px_blend_line(cx - 1, y, nx - 1, y + 7, RGB565(0x38, 0xBD, 0xF8), 5);
                px_blend_line(cx + 1, y, nx + 1, y + 7, RGB565(0x38, 0xBD, 0xF8), 4);
                px_line(cx, y, nx, y + 7, RGB565(0xFF, 0xFF, 0xFF));
                if (y == 31) {
                    px_line(nx, y + 7, nx + (b ? -10 : 11), y + 18, RGB565(0xBA, 0xE6, 0xFD));
                }
                cx = nx;
            }
        }
    }

    /* Slanted pouring rain streaks (SHIFT unleashes heavy driving gale rain!) */
    int32_t drops = 18 + MIN(24, (int32_t)(ctx->wpm / 3U)) + (shf_gal ? 22 : 0);
    for (int i = 0; i < drops; i++) {
        int32_t rx = (i * 19 + f * (shf_gal ? 7 : 4)) % 150;
        int32_t ry = 18 + ((i * 17 + f * (shf_gal ? 9 : 6)) % 40);
        px_blend_line(rx, ry, rx - (shf_gal ? 4 : 2), ry + (shf_gal ? 6 : 4),
                      RGB565(0x93, 0xC5, 0xFD), shf_gal ? 5 : 4);
    }

    /* Rolling dark thunderhead clouds across top (y=0..20) */
    px_rect(0, 0, STAGE_W, 11, RGB565(0x0D, 0x14, 0x22));
    for (int i = 0; i < 11; i++) {
        int32_t bx = i * 15 + ((f / 2) % 15) - 6 + shk;
        int32_t by = 13 + (egg_sin64(i * 9 + f) * 2) / 127;
        px_circle_fill(bx, by, 8, bolt ? RGB565(0x47, 0x62, 0x8A) : RGB565(0x1E, 0x29, 0x3B));
        px_circle_fill(bx, by - 2, 6, RGB565(0x11, 0x18, 0x27));
    }

    /* Rocky headland & Red-and-White Striped Lighthouse on left! */
    px_rect(0, 52 + shk / 2, 34, 14, RGB565(0x18, 0x20, 0x2C));
    px_line(34, 52 + shk / 2, 42, 62, RGB565(0x28, 0x35, 0x48));
    px_rect(17, 36 + shk / 2, 9, 17, RGB565(0xF1, 0xF5, 0xF9));
    px_rect(17, 39 + shk / 2, 9, 3, RGB565(0xE1, 0x1D, 0x48));
    px_rect(17, 46 + shk / 2, 9, 3, RGB565(0xE1, 0x1D, 0x48));
    px_rect(18, 32 + shk / 2, 7, 4, RGB565(0xFE, 0xF0, 0x8A)); /* Glowing lantern room */
    px_rect(16, 30 + shk / 2, 11, 2, RGB565(0xE1, 0x1D, 0x48)); /* Red roof cap */
    px_glow_disc(21, 34 + shk / 2, spc_lht ? 10 : 6, RGB565(0xFB, 0xBF, 0x24), spc_lht ? 7 : 5);

    /* Churning Stormy Ocean Waves (y=56..75) */
    for (int32_t x = 0; x < STAGE_W; x++) {
        int32_t w1 = 58 + (shk / 2) + (egg_sin64(x * 2 + f * 3) * (shf_gal ? 4 : 3)) / 127;
        int32_t w2 = 66 + (egg_sin64(x * 2 - f * 4 + 16) * 2) / 127;
        px_vline(x, w1, STAGE_H - w1, bolt ? RGB565(0x16, 0x35, 0x58) : RGB565(0x0B, 0x1E, 0x36));
        px_set(x, w1, (bolt || bsp_shk) ? RGB565(0xE0, 0xF2, 0xFE) : RGB565(0x38, 0xBD, 0xF8));
        px_vline(x, w2, STAGE_H - w2, RGB565(0x06, 0x12, 0x24));
        if (((x + f) & 3) == 0) px_set(x, w2, RGB565(0x7D, 0xD3, 0xFC));
    }

    snprintf(fl, fl_sz, "STRM");
    snprintf(fr, fr_sz, "%uW", (unsigned)ctx->wpm);
    *fcol = 0x38BDF8U;
    *bcol = 0x1E3A5FU;
}

/* ============================================================================
 * Theme 14: 3D B-DNA HELIX — Complex Multi-View Molecular Bio-Hologram
 *   - Real asymmetric B-DNA Major/Minor Grooves (146 deg strand phase offset!)
 *   - Dual sugar-phosphate ribbons + PO4 spheres + deoxyribose side-links
 *     + asymmetric Purine/Pyrimidine base pairs + glowing H-bond bridges
 *   - True 3D multi-view camera smoothly sweeping Oblique 3/4 -> Axial Tunnel -> Orbit!
 *   - Zero extra RAM (uses stage_fb unused tail for 24-slice painter Z-sort)
 * ============================================================================ */
struct dna_slice_3d {
    int16_t pxa, pya, pxb, pyb;     /* Backbone phosphate A & B */
    int16_t sxa, sya, sxb, syb;     /* Deoxyribose sugar A & B */
    int16_t hxm, hym;               /* Asymmetric H-bond midpoint */
    int16_t za, zb, zavg;           /* View-space depths */
    uint8_t idx;
};

static void draw_theme_helix(const struct sofle_art_ctx *ctx, char *fl, size_t fl_sz, char *fr,
                             size_t fr_sz, uint32_t *fcol, uint32_t *bcol) {
    fb_w = STAGE_W;
    fb_clip_h = STAGE_H;

    int32_t f = (int32_t)ctx->frame;
    px_vgrad_band(0, 76, RGB565(0x04, 0x07, 0x16), RGB565(0x0D, 0x12, 0x2A));
    /* Subtle scientific lab reticle grid */
    for (int32_t y = 14; y < 74; y += 15) {
        px_hline(0, y, STAGE_W, RGB565(0x0B, 0x14, 0x2B));
    }
    for (int32_t x = 15; x < STAGE_W; x += 30) {
        px_vline(x, 12, 62, RGB565(0x0B, 0x14, 0x2B));
    }
    px_glow_disc(75, 42, 34, RGB565(0x4C, 0x1D, 0x95), 2);

    bool spc_hbn = fx_is(ctx, SOFLE_ART_FX_SPACE);
    bool ent_axl = fx_is(ctx, SOFLE_ART_FX_ENTER);
    bool shf_2x  = mod_shift(ctx);
    bool bsp_mut = fx_recoil(ctx);

    /* Multi-view 3D Camera Orbit: smoothly arcs between 3/4 Oblique, Axial Tunnel, & Tilted Orbit! */
    int32_t spd = (1 + (int32_t)(ctx->wpm / 48U)) * (shf_2x ? 2 : 1);
    int32_t cam_p = (f * 2 * spd + (fx_is(ctx, SOFLE_ART_FX_TAB) ? 32 : 0)) & 255;
    int32_t spin  = (f * 5 * spd) & 255;       /* Continuous internal helix rotation */

    /* Yaw swings -54 deg .. +74 deg so at peak we look RIGHT DOWN the helical barrel! */
    int32_t yaw   = (sin256(cam_p) * 52) / 127 + 6;          /* in 256-steps (~-64..+82 deg) */
    int32_t pitch = (sin256(cam_p * 2 + 32) * 20) / 127;     /* subtle elevation arc */
    int32_t roll  = (cos256(cam_p + 20) * 18) / 127;         /* diagonal tilt sweep */

    int32_t sy = sin256(yaw),   cy = cos256(yaw);
    int32_t sp = sin256(pitch), cp = cos256(pitch);
    int32_t sr = sin256(roll),  cr = cos256(roll);

    /* Helper macro to transform local 3D point (lx, ly, lz) -> screen (ox, oy, oz) */
#define DNA_PROJ(lx, ly, lz, ox, oy, oz)                                                           \
    do {                                                                                           \
        int32_t _x1 = ((lx) * cr - (ly) * sr) >> 7;                                                \
        int32_t _y1 = ((lx) * sr + (ly) * cr) >> 7;                                                \
        int32_t _z1 = (lz);                                                                        \
        int32_t _x2 = (_x1 * cy + _z1 * sy) >> 7;                                                  \
        int32_t _z2 = (-_x1 * sy + _z1 * cy) >> 7;                                                 \
        int32_t _y3 = (_y1 * cp - _z2 * sp) >> 7;                                                  \
        int32_t _z3 = (_y1 * sp + _z2 * cp) >> 7;                                                  \
        int32_t _den = 132 + _z3;                                                                  \
        if (_den < 34) _den = 34;                                                                  \
        (ox) = (int16_t)(75 + (_x2 * 108) / _den);                                                 \
        (oy) = (int16_t)(41 + (_y3 * 108) / _den);                                                 \
        (oz) = (int16_t)_z3;                                                                       \
    } while (0)

    /* Subtle central helical core axis line (bright axial flash on ENTER!) */
    int16_t ax0, ay0, az0, ax1, ay1, az1;
    DNA_PROJ(-44, 0, 0, ax0, ay0, az0);
    DNA_PROJ(44, 0, 0, ax1, ay1, az1);
    (void)az0; (void)az1;
    if (ent_axl) {
        int32_t env = fx_env(ctx);
        px_glow_disc(75, 41, 24, RGB565(0x38, 0xBD, 0xF8), MIN(6, env / 2 + 1));
        px_blend_line(ax0, ay0 - 1, ax1, ay1 - 1, RGB565(0x67, 0xE8, 0xF9), MIN(7, env / 2 + 2));
        px_blend_line(ax0, ay0 + 1, ax1, ay1 + 1, RGB565(0x67, 0xE8, 0xF9), MIN(7, env / 2 + 2));
        px_line(ax0, ay0, ax1, ay1, RGB565(0xFF, 0xFF, 0xFF));
    } else {
        px_blend_line(ax0, ay0, ax1, ay1, RGB565(0x38, 0xBD, 0xF8), 2);
    }

    /* Store 22 slices & sort indices in unused stage_fb tail -> 0 B extra RAM! */
    struct dna_slice_3d *sl = (struct dna_slice_3d *)&stage_fb[STAGE_W * STAGE_H];
    uint8_t order[22];

    for (int i = 0; i < 22; i++) {
        int32_t u = -42 + i * 4;                  /* Framed cleanly inside y=13..66! */
        int32_t angA = (spin + i * 24) & 255;     /* ~34 deg twist per base pair */
        int32_t angB = (angA + 104) & 255;        /* 146 deg offset -> real Major & Minor Grooves! */

        int32_t rP = 18;                          /* Phosphate outer backbone radius */
        int32_t rS = 12;                          /* Deoxyribose sugar inner radius */
        int32_t ya = (sin256(angA) * rP) >> 7, za_l = (cos256(angA) * rP) >> 7;
        int32_t yb = (sin256(angB) * rP) >> 7, zb_l = (cos256(angB) * rP) >> 7;
        int32_t sya_l = (sin256(angA + 5) * rS) >> 7, sza_l = (cos256(angA + 5) * rS) >> 7;
        int32_t syb_l = (sin256(angB - 5) * rS) >> 7, szb_l = (cos256(angB - 5) * rS) >> 7;

        /* Asymmetric Purine (58%) / Pyrimidine (42%) junction */
        int32_t t_mid = (i & 1) ? 58 : 42;
        int32_t my_l = (sya_l * t_mid + syb_l * (100 - t_mid)) / 100;
        int32_t mz_l = (sza_l * t_mid + szb_l * (100 - t_mid)) / 100;

        int16_t tz;
        DNA_PROJ(u, ya, za_l, sl[i].pxa, sl[i].pya, sl[i].za);
        DNA_PROJ(u, yb, zb_l, sl[i].pxb, sl[i].pyb, sl[i].zb);
        DNA_PROJ(u + 1, sya_l, sza_l, sl[i].sxa, sl[i].sya, tz);
        DNA_PROJ(u - 1, syb_l, szb_l, sl[i].sxb, sl[i].syb, tz);
        DNA_PROJ(u, my_l, mz_l, sl[i].hxm, sl[i].hym, tz);
        (void)tz;
        sl[i].zavg = (int16_t)((sl[i].za + sl[i].zb) / 2);
        sl[i].idx = (uint8_t)i;
        order[i] = (uint8_t)i;
    }

    /* Painter's algorithm sort: farthest (largest zavg) -> nearest (smallest zavg) */
    for (int i = 1; i < 22; i++) {
        uint8_t key = order[i];
        int16_t kz = sl[key].zavg;
        int j = i - 1;
        while (j >= 0 && sl[order[j]].zavg < kz) {
            order[j + 1] = order[j];
            j--;
        }
        order[j + 1] = key;
    }

    /* Render back-to-front: continuous dual-strand ribbons + sugar links + purine/pyrimidine + PO4 atoms */
    for (int k = 0; k < 22; k++) {
        uint8_t i = order[k];
        const struct dna_slice_3d *c = &sl[i];

        /* 1. Continuous curved backbone ribbon link to previous nucleotide (if i > 0) */
        if (i > 0) {
            const struct dna_slice_3d *p = &sl[i - 1];
            int32_t zma = (c->za + p->za) / 2;
            uint16_t ca = (zma < -10) ? RGB565(0x38, 0xBD, 0xF8)
                          : (zma < 12) ? RGB565(0x02, 0x84, 0xC7)
                                       : RGB565(0x13, 0x3E, 0x58);
            px_line(p->pxa, p->pya, c->pxa, c->pya, ca);
            if (zma < -4) {
                px_blend_line(p->pxa, p->pya + 1, c->pxa, c->pya + 1, RGB565(0xBA, 0xE6, 0xFD), 5);
            }

            int32_t zmb = (c->zb + p->zb) / 2;
            uint16_t cb = (zmb < -10) ? RGB565(0xF4, 0x72, 0xB6)
                          : (zmb < 12) ? RGB565(0xDB, 0x27, 0x77)
                                       : RGB565(0x5B, 0x16, 0x3E);
            px_line(p->pxb, p->pyb, c->pxb, c->pyb, cb);
            if (zmb < -4) {
                px_blend_line(p->pxb, p->pyb + 1, c->pxb, c->pyb + 1, RGB565(0xFB, 0xCF, 0xE8), 5);
            }
        }

        /* 2. Sugar-Phosphate side struts + asymmetric Purine/Pyrimidine base pair w/ H-bonds */
        int32_t fade = (c->zavg < -12) ? 8 : ((c->zavg < 12) ? 6 : 3);
        px_blend_line(c->pxa, c->pya, c->sxa, c->sya, RGB565(0x7D, 0xD3, 0xFC), fade);
        px_blend_line(c->pxb, c->pyb, c->sxb, c->syb, RGB565(0xF9, 0xA8, 0xD4), fade);

        bool h_pulse = spc_hbn && (iabs32((int32_t)i - ((int32_t)ctx->key_fx_prog * 22) / 15) <= 3);
        uint16_t bcol_a = bsp_mut ? RGB565(0xFB, 0x71, 0x85)
                                  : (h_pulse ? RGB565(0xFF, 0xFF, 0xFF)
                                             : ((i & 2) ? RGB565(0x34, 0xD3, 0x99) : RGB565(0xFB, 0xBF, 0x24)));
        uint16_t bcol_b = bsp_mut ? RGB565(0xF4, 0x3F, 0x5E)
                                  : (h_pulse ? RGB565(0x67, 0xE8, 0xF9)
                                             : ((i & 2) ? RGB565(0x38, 0xBD, 0xF8) : RGB565(0xFB, 0x71, 0x85)));
        px_blend_line(c->sxa, c->sya, c->hxm, c->hym, bcol_a, h_pulse ? 8 : fade);
        px_blend_line(c->hxm, c->hym, c->sxb, c->syb, bcol_b, h_pulse ? 8 : fade);

        /* Deoxyribose pentagonal sugar nodes (small violet/emerald diamonds) */
        if (c->zavg < 18) {
            px_set(c->sxa, c->sya, RGB565(0xA7, 0x8B, 0xFA));
            px_set(c->sxb, c->syb, RGB565(0xA7, 0x8B, 0xFA));
            /* Glowing Hydrogen-Bond Bridge dot at purine-pyrimidine seam */
            if (h_pulse) {
                px_sparkle4(c->hxm, c->hym, 3, RGB565(0x34, 0xD3, 0x99), RGB565(0xFF, 0xFF, 0xFF));
            } else {
                px_blend(c->hxm, c->hym,
                         bsp_mut ? RGB565(0xFB, 0x71, 0x85) : RGB565(0xFF, 0xFF, 0xFF),
                         (c->zavg < 0) ? 7 : 4);
            }
        }

        /* 3. Depth-scaled Phosphate (PO4) outer atoms with 3D specular highlight */
        int32_t ra = (c->za < -14) ? 3 : ((c->za < 14) ? 2 : 1);
        uint16_t pa_c = (c->za < -12) ? RGB565(0x38, 0xBD, 0xF8)
                        : (c->za < 12) ? RGB565(0x0E, 0xA5, 0xE9)
                                       : RGB565(0x16, 0x4E, 0x63);
        px_circle_fill(c->pxa, c->pya, ra, pa_c);
        if (c->za < -6) px_set(c->pxa - 1, c->pya - 1, RGB565(0xFF, 0xFF, 0xFF));

        int32_t rb = (c->zb < -14) ? 3 : ((c->zb < 14) ? 2 : 1);
        uint16_t pb_c = (c->zb < -12) ? RGB565(0xF4, 0x72, 0xB6)
                        : (c->zb < 12) ? RGB565(0xEC, 0x48, 0x99)
                                       : RGB565(0x70, 0x1A, 0x4E);
        px_circle_fill(c->pxb, c->pyb, rb, pb_c);
        if (c->zb < -6) px_set(c->pxb - 1, c->pyb - 1, RGB565(0xFF, 0xFF, 0xFF));
    }
#undef DNA_PROJ

    snprintf(fl, fl_sz, "DNA");
    snprintf(fr, fr_sz, "%uW", (unsigned)ctx->wpm);
    *fcol = 0xA78BFAU;
    *bcol = 0x4C1D95U;
}

/* ============================================================================
 * Theme 15: 3D/4D POLYHEDRA LAB — Complex Multi-Solid & Multi-View Geometry
 *   Smoothly cycles 3 complex nested polyhedra with dynamic multi-angle camera:
 *     0: 4D Clifford Tesseract (true W-perspective inside-out!) + Dual Octahedron
 *     1: Geodesic Icosahedron (V12 E30 F20 shaded facets) + Dual Star + Gimbals
 *     2: Interlocking 3D Merkaba (Star Tetrahedron) inside Cuboctahedron (V12 E24)
 * ============================================================================ */
static void draw_theme_cube(const struct sofle_art_ctx *ctx, char *fl, size_t fl_sz, char *fr,
                            size_t fr_sz, uint32_t *fcol, uint32_t *bcol) {
    fb_w = STAGE_W;
    fb_clip_h = STAGE_H;

    bool spc_shk = fx_is(ctx, SOFLE_ART_FX_SPACE);
    bool ent_flr = fx_is(ctx, SOFLE_ART_FX_ENTER);
    bool shf_trb = mod_shift(ctx);
    bool bsp_glt = fx_recoil(ctx);

    int32_t f = (int32_t)ctx->frame;
    int32_t spd = (1 + (int32_t)(ctx->wpm / 45U)) * (shf_trb ? 2 : 1) + (ent_flr ? 2 : 0);
    int32_t mode = (((f / 48) + (fx_is(ctx, SOFLE_ART_FX_TAB) ? 1 : 0)) % 3);

    /* Dynamic multi-view camera elevation (Low Hero -> Oblique 3/4 -> High Mandala) */
    int32_t cam_arc = (f * 3) & 255;
    int32_t horizon_y = 58 + (sin256(cam_arc) * 6) / 127; /* Horizon shifts with camera pitch! */

    px_vgrad_band(0, horizon_y, RGB565(0x04, 0x06, 0x14), RGB565(0x11, 0x0D, 0x28));
    px_vgrad_band(horizon_y, 76, RGB565(0x18, 0x0E, 0x34), RGB565(0x05, 0x07, 0x12));

    /* Animated cyber floor perspective grid */
    px_hline(0, horizon_y, STAGE_W, RGB565(0x7C, 0x3A, 0xED));
    uint32_t gph = (ctx->frame * 2U) % 10U;
    for (int r = 0; r < 4; r++) {
        int32_t t = r * 10 + (int32_t)gph;
        int32_t hy = horizon_y + 1 + (t * t) / 96;
        if (hy < STAGE_H) px_hline(0, hy, STAGE_W, RGB565(0x4C, 0x1D, 0x95));
    }
    for (int i = -4; i <= 4; i++) {
        px_blend_line(75 + i * 10, horizon_y, 75 + i * 28, 75, RGB565(0x6D, 0x28, 0xD9), 4);
    }

    int32_t cy_c = 42;
    px_glow_disc(75, cy_c, 26, (mode == 0) ? RGB565(0x38, 0xBD, 0xF8)
                                           : ((mode == 1) ? RGB565(0x10, 0xB9, 0x81)
                                                          : RGB565(0xEC, 0x48, 0x99)),
                 2);

    /* Dual tilted orbital holographic gimbal rings + rich 3D multi-view camera angles */
    int32_t ang_y = (f * 3 * spd + 24) & 255;
    int32_t ang_x = (f * 2 * spd + (sin256(cam_arc) * 34) / 127 + 36) & 255;
    int32_t sy = sin256(ang_y), cy = cos256(ang_y);
    int32_t sx = sin256(ang_x), cx = cos256(ang_x);

    for (int ring = 0; ring < 2; ring++) {
        int32_t gx0 = 0, gy0 = 0;
        uint16_t rcol = (ring == 0) ? RGB565(0x4C, 0x1D, 0x95) : RGB565(0x0E, 0x74, 0x90);
        int32_t rrad = (ring == 0) ? 26 : 22;
        for (int32_t a = 0; a <= 256; a += 8) {
            int32_t rx = (cos256(a) * rrad) >> 7;
            int32_t ry_l = (ring == 0) ? 0 : ((sin256(a) * rrad) >> 7);
            int32_t rz_l = (ring == 0) ? ((sin256(a) * rrad) >> 7) : ((cos256(a + 40) * rrad) >> 8);
            int32_t x1 = (rx * cy - rz_l * sy) >> 7;
            int32_t z1 = (rx * sy + rz_l * cy) >> 7;
            int32_t y2 = (ry_l * cx - z1 * sx) >> 7;
            int32_t z2 = (ry_l * sx + z1 * cx) >> 7;
            int32_t den = 96 + z2;
            int32_t gx = 75 + (x1 * 92) / den;
            int32_t gy = cy_c + (y2 * 92) / den;
            if (a > 0) {
                px_blend_line(gx0, gy0, gx, gy, rcol, 4);
            }
            gx0 = gx;
            gy0 = gy;
        }
    }

    if (mode == 0) {
        /* SOLID 0: True 4D Clifford-Rotated Tesseract (XW + YZ) + Nested Dual Octahedron! */
        int32_t ang_w = (f * 4 * spd) & 255;
        int32_t sw = sin256(ang_w), cw = cos256(ang_w);
        int32_t px_v[16], py_v[16], pz_v[16];
        for (int i = 0; i < 16; i++) {
            int32_t x = (i & 1) ? 16 : -16;
            int32_t y = (i & 2) ? 16 : -16;
            int32_t z = (i & 4) ? 16 : -16;
            int32_t w = (i & 8) ? 16 : -16;
            /* 4D Clifford rotation in XW and YZ planes */
            int32_t xw = (x * cw - w * sw) >> 7;
            int32_t ww = (x * sw + w * cw) >> 7;
            int32_t yz = (y * cw - z * sw) >> 7;
            int32_t zz = (y * sw + z * cw) >> 7;
            /* True 4D -> 3D perspective projection (framed cleanly inside y=14..68!) */
            int32_t w_den = 56 + ww;
            int32_t x3 = (xw * 36) / w_den;
            int32_t y3 = (yz * 36) / w_den;
            int32_t z3 = (zz * 36) / w_den;
            /* 3D Camera Orbit */
            int32_t x1 = (x3 * cy - z3 * sy) >> 7;
            int32_t z1 = (x3 * sy + z3 * cy) >> 7;
            int32_t y2 = (y3 * cx - z1 * sx) >> 7;
            int32_t z2 = (y3 * sx + z1 * cx) >> 7;
            int32_t den = 90 + z2;
            px_v[i] = 75 + (x1 * 92) / den;
            py_v[i] = cy_c + (y2 * 92) / den;
            pz_v[i] = z2;
        }
        /* All 32 edges of the 4D Tesseract (vertices differing by 1 bit) */
        for (int i = 0; i < 16; i++) {
            for (int bit = 0; bit < 4; bit++) {
                int j = i ^ (1 << bit);
                if (j <= i) continue;
                bool front = (pz_v[i] + pz_v[j]) < 0;
                if (bit == 3) {
                    /* 4th-dimension W-struts in violet/magenta */
                    px_blend_line(px_v[i], py_v[i], px_v[j], py_v[j],
                                  front ? RGB565(0xF4, 0x72, 0xB6) : RGB565(0x6D, 0x28, 0xD9),
                                  front ? 7 : 4);
                } else {
                    if (front) {
                        px_line(px_v[i], py_v[i], px_v[j], py_v[j],
                                (i & 8) ? RGB565(0x38, 0xBD, 0xF8) : RGB565(0x67, 0xE8, 0xF9));
                    } else {
                        px_blend_line(px_v[i], py_v[i], px_v[j], py_v[j], RGB565(0x1D, 0x4E, 0xD8), 5);
                    }
                }
            }
        }
        /* Nested golden Octahedron Dual floating at the heart of the 4D Tesseract */
        static const int8_t oct_v[6][3] = {
            {9, 0, 0}, {-9, 0, 0}, {0, 9, 0}, {0, -9, 0}, {0, 0, 9}, {0, 0, -9},
        };
        int32_t ox[6], oy[6];
        for (int i = 0; i < 6; i++) {
            int32_t x1 = (oct_v[i][0] * cy + oct_v[i][2] * sy) >> 7;
            int32_t z1 = (-oct_v[i][0] * sy + oct_v[i][2] * cy) >> 7;
            int32_t y2 = (oct_v[i][1] * cx - z1 * sx) >> 7;
            int32_t z2 = (oct_v[i][1] * sx + z1 * cx) >> 7;
            int32_t den = 90 + z2;
            ox[i] = 75 + (x1 * 92) / den;
            oy[i] = cy_c + (y2 * 92) / den;
        }
        for (int a = 0; a < 2; a++) {
            for (int b = 2; b < 6; b++) {
                px_blend_line(ox[a], oy[a], ox[b], oy[b], RGB565(0xFB, 0xBF, 0x24), 6);
            }
        }
        for (int i = 0; i < 16; i++) {
            px_circle_fill(px_v[i], py_v[i], (pz_v[i] < -6) ? 2 : 1,
                           (pz_v[i] < 0) ? RGB565(0xFF, 0xFF, 0xFF) : RGB565(0x60, 0xA5, 0xFA));
        }
    } else if (mode == 1) {
        /* SOLID 1: Geodesic Golden-Ratio Icosahedron (V12 E30 F20) + Shaded Facets + Inner Core! */
        static const int8_t ico_v[12][3] = {
            {0, 12, 20},  {0, -12, 20},  {0, 12, -20},  {0, -12, -20},
            {12, 20, 0},  {-12, 20, 0},  {12, -20, 0},  {-12, -20, 0},
            {20, 0, 12},  {-20, 0, 12},  {20, 0, -12},  {-20, 0, -12},
        };
        static const uint8_t ico_f[20][3] = {
            {0, 1, 8},  {0, 8, 4},  {0, 4, 5},  {0, 5, 9},  {0, 9, 1},
            {1, 6, 8},  {8, 10, 4}, {4, 2, 5},  {5, 11, 9}, {9, 7, 1},
            {3, 2, 10}, {3, 10, 6}, {3, 6, 7},  {3, 7, 11}, {3, 11, 2},
            {2, 4, 10}, {10, 8, 6}, {6, 1, 7},  {7, 9, 11}, {11, 5, 2},
        };
        int32_t ix[12], iy[12], iz[12];
        int32_t cx_in[12], cy_in[12]; /* Nested counter-rotating dual energy core */
        for (int i = 0; i < 12; i++) {
            int32_t x1 = (ico_v[i][0] * cy - ico_v[i][2] * sy) >> 7;
            int32_t z1 = (ico_v[i][0] * sy + ico_v[i][2] * cy) >> 7;
            int32_t y2 = (ico_v[i][1] * cx - z1 * sx) >> 7;
            int32_t z2 = (ico_v[i][1] * sx + z1 * cx) >> 7;
            int32_t den = 92 + z2;
            ix[i] = 75 + (x1 * 96) / den;
            iy[i] = cy_c + (y2 * 96) / den;
            iz[i] = z2;

            /* Counter-rotating half-scale inner star vertices */
            int32_t rx1 = (ico_v[i][0] * cy + ico_v[i][2] * sy) >> 8;
            int32_t rz1 = (-ico_v[i][0] * sy + ico_v[i][2] * cy) >> 8;
            int32_t ry2 = (ico_v[i][1] * cx + rz1 * sx) >> 8;
            cx_in[i] = 75 + (rx1 * 96) / 92;
            cy_in[i] = cy_c + (ry2 * 96) / 92;
        }
        /* Draw back-facing edges dimmed, then glowing inner dual core, then shaded front facets! */
        for (int fi = 0; fi < 20; fi++) {
            uint8_t a = ico_f[fi][0], b = ico_f[fi][1], c = ico_f[fi][2];
            int32_t cross = (ix[b] - ix[a]) * (iy[c] - iy[a]) - (iy[b] - iy[a]) * (ix[c] - ix[a]);
            if (cross >= 0) {
                px_blend_line(ix[a], iy[a], ix[b], iy[b], RGB565(0x1E, 0x3A, 0x8A), 4);
                px_blend_line(ix[b], iy[b], ix[c], iy[c], RGB565(0x1E, 0x3A, 0x8A), 4);
                px_blend_line(ix[c], iy[c], ix[a], iy[a], RGB565(0x1E, 0x3A, 0x8A), 4);
            }
        }
        for (int i = 0; i < 12; i++) {
            px_blend_line(75, cy_c, cx_in[i], cy_in[i], RGB565(0xF4, 0x72, 0xB6), 5);
            px_set(cx_in[i], cy_in[i], RGB565(0xFE, 0xF0, 0x8A));
        }
        for (int fi = 0; fi < 20; fi++) {
            uint8_t a = ico_f[fi][0], b = ico_f[fi][1], c = ico_f[fi][2];
            int32_t cross = (ix[b] - ix[a]) * (iy[c] - iy[a]) - (iy[b] - iy[a]) * (ix[c] - ix[a]);
            if (cross < 0) {
                /* Subtle faceted holographic inner cross-fill + bright neon wireframe */
                int32_t mx = (ix[a] + ix[b] + ix[c]) / 3;
                int32_t my = (iy[a] + iy[b] + iy[c]) / 3;
                int32_t lit = -(iz[a] + iz[b] + iz[c]);
                uint16_t fc = (lit > 18) ? RGB565(0x67, 0xE8, 0xF9) : RGB565(0x34, 0xD3, 0x99);
                px_blend_line(mx, my, (ix[a] + ix[b]) / 2, (iy[a] + iy[b]) / 2, fc, 3);
                px_blend_line(mx, my, (ix[b] + ix[c]) / 2, (iy[b] + iy[c]) / 2, fc, 3);
                px_blend_line(mx, my, (ix[c] + ix[a]) / 2, (iy[c] + iy[a]) / 2, fc, 3);
                px_line(ix[a], iy[a], ix[b], iy[b], fc);
                px_line(ix[b], iy[b], ix[c], iy[c], fc);
                px_line(ix[c], iy[c], ix[a], iy[a], fc);
            }
        }
        for (int i = 0; i < 12; i++) {
            px_circle_fill(ix[i], iy[i], (iz[i] < 0) ? 2 : 1,
                           (iz[i] < 0) ? RGB565(0xFF, 0xFF, 0xFF) : RGB565(0x38, 0xBD, 0xF8));
        }
    } else {
        /* SOLID 2: Counter-Rotating 3D Merkaba (Star Tetrahedron) inside Cuboctahedron (V12 E24)! */
        /* Outer Cuboctahedron: 12 vertices at permutations of (±16, ±16, 0) */
        static const int8_t co_v[12][3] = {
            {16, 16, 0},  {16, -16, 0},  {-16, 16, 0},  {-16, -16, 0},
            {16, 0, 16},  {16, 0, -16},  {-16, 0, 16},  {-16, 0, -16},
            {0, 16, 16},  {0, 16, -16},  {0, -16, 16},  {0, -16, -16},
        };
        int32_t ux[12], uy[12], uz[12];
        for (int i = 0; i < 12; i++) {
            int32_t x1 = (co_v[i][0] * cy - co_v[i][2] * sy) >> 7;
            int32_t z1 = (co_v[i][0] * sy + co_v[i][2] * cy) >> 7;
            int32_t y2 = (co_v[i][1] * cx - z1 * sx) >> 7;
            int32_t z2 = (co_v[i][1] * sx + z1 * cx) >> 7;
            int32_t den = 92 + z2;
            ux[i] = 75 + (x1 * 92) / den;
            uy[i] = cy_c + (y2 * 92) / den;
            uz[i] = z2;
        }
        /* Connect adjacent cuboctahedron vertices (squared distance = 512) */
        for (int i = 0; i < 12; i++) {
            for (int j = i + 1; j < 12; j++) {
                int32_t dx = co_v[i][0] - co_v[j][0];
                int32_t dy = co_v[i][1] - co_v[j][1];
                int32_t dz = co_v[i][2] - co_v[j][2];
                if (dx * dx + dy * dy + dz * dz == 512) {
                    bool front = (uz[i] + uz[j]) < 0;
                    px_blend_line(ux[i], uy[i], ux[j], uy[j],
                                  front ? RGB565(0xA7, 0x8B, 0xFA) : RGB565(0x4C, 0x1D, 0x95),
                                  front ? 6 : 3);
                }
            }
        }
        /* Inner Interlocking Twin Tetrahedra (Merkaba) spinning counter-phase! */
        static const int8_t mk_v[8][3] = {
            {13, 13, 13}, {13, -13, -13}, {-13, 13, -13}, {-13, -13, 13},       /* Tetra A */
            {-13, -13, -13}, {-13, 13, 13}, {13, -13, 13}, {13, 13, -13},       /* Tetra B */
        };
        int32_t mx[8], my[8], mz[8];
        for (int i = 0; i < 8; i++) {
            int32_t x1 = (mk_v[i][0] * cy + mk_v[i][2] * sy) >> 7;
            int32_t z1 = (-mk_v[i][0] * sy + mk_v[i][2] * cy) >> 7;
            int32_t y2 = (mk_v[i][1] * cx - z1 * sx) >> 7;
            int32_t z2 = (mk_v[i][1] * sx + z1 * cx) >> 7;
            int32_t den = 92 + z2;
            mx[i] = 75 + (x1 * 96) / den;
            my[i] = cy_c + (y2 * 96) / den;
            mz[i] = z2;
        }
        for (int t = 0; t < 2; t++) {
            uint16_t tc = (t == 0) ? RGB565(0x38, 0xBD, 0xF8) : RGB565(0xFB, 0xBF, 0x24);
            int base = t * 4;
            for (int a = 0; a < 4; a++) {
                for (int b = a + 1; b < 4; b++) {
                    px_line(mx[base + a], my[base + a], mx[base + b], my[base + b], tc);
                }
            }
        }
        for (int i = 0; i < 8; i++) {
            px_circle_fill(mx[i], my[i], (mz[i] < 0) ? 2 : 1, RGB565(0xFF, 0xFF, 0xFF));
        }
    }

    /* SPACE: Expanding sacred-geometry shock ring! */
    if (spc_shk) {
        int32_t sr = 12 + (int32_t)ctx->key_fx_prog * 2;
        int32_t al = MIN(8, fx_env(ctx) / 2 + 2);
        px_poly_ring(75, cy_c, sr, (sr * 3) / 4, 6, f * 4, RGB565(0x67, 0xE8, 0xF9), al);
        px_circle_ring(75, cy_c, MIN(36, sr + 3), RGB565(0xFE, 0xF0, 0x8A));
    }
    /* ENTER: Hyper-spin vertex star flares! */
    if (ent_flr) {
        px_glow_disc(75, cy_c, 20, RGB565(0xFE, 0xF0, 0x8A), MIN(6, fx_env(ctx) / 2 + 1));
        for (int k = 0; k < 6; k++) {
            int32_t a = (k * 43 + f * 9) & 255;
            int32_t vx = 75 + (cos256(a) * 22) / 127;
            int32_t vy = cy_c + (sin256(a) * 18) / 127;
            px_sparkle4(vx, vy, 4, RGB565(0x67, 0xE8, 0xF9), RGB565(0xFF, 0xFF, 0xFF));
        }
    }
    /* BSPC: Wireframe chromatic glitch flicker! */
    if (bsp_glt && ctx->key_fx_prog < 10) {
        int32_t gy = 26 + ((int32_t)ctx->key_fx_prog * 3);
        px_hline(28, gy, 94, RGB565(0xF4, 0x72, 0xB6));
        px_hline(34, gy + 2, 82, RGB565(0x38, 0xBD, 0xF8));
    }

    /* 3 Visual Solid Mode Dots top-left (Cyan=Tesseract, Emerald=Icosahedron, Pink=Merkaba) */
    const uint16_t mcols[3] = {
        RGB565(0x38, 0xBD, 0xF8), RGB565(0x34, 0xD3, 0x99), RGB565(0xF4, 0x72, 0xB6),
    };
    for (int i = 0; i < 3; i++) {
        px_rect(4 + i * 7, 4, (i == mode) ? 5 : 3, 3,
                (i == mode) ? mcols[i] : RGB565(0x33, 0x41, 0x55));
    }

    snprintf(fl, fl_sz, "3D");
    snprintf(fr, fr_sz, "%uW", (unsigned)ctx->wpm);
    *fcol = 0x38BDF8U;
    *bcol = 0x1E3A8AU;
}

/* ============================================================================
 * Theme 16: 3D SATURN GLOBE — Hologram Planet + Continuous Silky Multi-Band Rings
 * ============================================================================ */
static void draw_saturn_ring_arc(int32_t cx, int32_t cy, bool front) {
    /* 5 rich holographic ring bands with a crisp Cassini Division gap at rr=32! */
    static const int8_t rads[5] = {25, 28, 30, 34, 37};
    const uint16_t cols_f[5] = {
        RGB565(0xFB, 0x92, 0x3C), RGB565(0xFE, 0xE2, 0x8A), RGB565(0xFB, 0xBF, 0x24),
        RGB565(0x38, 0xBD, 0xF8), RGB565(0xC0, 0x84, 0xFC),
    };
    const uint16_t cols_b[5] = {
        RGB565(0x9A, 0x34, 0x12), RGB565(0xCA, 0x8A, 0x04), RGB565(0xA1, 0x62, 0x07),
        RGB565(0x02, 0x84, 0xC7), RGB565(0x7E, 0x22, 0xCE),
    };
    int32_t a_start = front ? 0 : 128;
    int32_t a_end   = front ? 128 : 256;
    for (int b = 0; b < 5; b++) {
        int32_t rr = rads[b];
        uint16_t rc = front ? cols_f[b] : cols_b[b];
        int32_t px0 = 0, py0 = 0;
        for (int32_t a = a_start; a <= a_end; a += 4) {
            int32_t rx = (cos256(a) * rr) / 127;
            int32_t ry = (sin256(a) * (rr * 34 / 100)) / 127;
            int32_t tx = cx + (rx * 92 - ry * 34) / 100;
            int32_t ty = cy + (rx * 34 + ry * 92) / 100;
            if (a > a_start) {
                px_line(px0, py0, tx, ty, rc);
            }
            px0 = tx;
            py0 = ty;
        }
    }
}

static void draw_theme_globe(const struct sofle_art_ctx *ctx, char *fl, size_t fl_sz, char *fr,
                             size_t fr_sz, uint32_t *fcol, uint32_t *bcol) {
    fb_w = STAGE_W;
    fb_clip_h = STAGE_H;

    int32_t f = (int32_t)ctx->frame;
    px_vgrad_band(0, 76, RGB565(0x03, 0x05, 0x10), RGB565(0x0D, 0x0C, 0x24));
    for (int i = 0; i < 28; i++) {
        int32_t sx = (i * 41 + 7) % 146 + 2;
        int32_t sy = 11 + (i * 23) % 61;
        bool twink = (((f + i * 5) % 19) == 0);
        px_set(sx, sy, twink ? RGB565(0xFF, 0xFF, 0xFF)
                             : ((i & 1) ? RGB565(0xCB, 0xD5, 0xE1) : RGB565(0x60, 0xA5, 0xFA)));
    }

    bool spc_rng = fx_is(ctx, SOFLE_ART_FX_SPACE);
    bool ent_mtr = fx_is(ctx, SOFLE_ART_FX_ENTER);
    bool shf_spn = mod_shift(ctx);
    bool bsp_phs = fx_recoil(ctx);

    /* 3 Staggered Diagonal Shooting Stars / Meteors streaking across deep space behind Saturn! */
    static const struct {
        int16_t x0, y0;
        int8_t dx, dy;
        uint8_t period, phase;
    } meteors[3] = {
        {138, 12, -3, 1, 34, 4},   /* Upper-right -> upper-left swift cyan-white meteor */
        {52,  11, -2, 1, 42, 18},  /* Upper-left diagonal golden-white streak */
        {144, 44, -3, 1, 38, 28},  /* Mid-right -> lower-center subtle comet */
    };
    for (int m = 0; m < 3; m++) {
        int32_t age = (f + meteors[m].phase) % meteors[m].period;
        if (age < 15) {
            int32_t hx = meteors[m].x0 + meteors[m].dx * age * 2;
            int32_t hy = meteors[m].y0 + meteors[m].dy * age * 2;
            int32_t tx1 = hx - meteors[m].dx * 3;
            int32_t ty1 = hy - meteors[m].dy * 3;
            int32_t tx2 = hx - meteors[m].dx * 7;
            int32_t ty2 = hy - meteors[m].dy * 7;
            int32_t tx3 = hx - meteors[m].dx * 11;
            int32_t ty3 = hy - meteors[m].dy * 11;
            uint16_t mid_c = (m == 1) ? RGB565(0xFE, 0xF0, 0x8A) : RGB565(0x38, 0xBD, 0xF8);
            uint16_t far_c = (m == 1) ? RGB565(0xFB, 0x92, 0x3C) : RGB565(0x63, 0x66, 0xF1);
            px_blend_line(tx2, ty2, tx3, ty3, far_c, 3);
            px_blend_line(tx1, ty1, tx2, ty2, mid_c, 6);
            px_line(hx, hy, tx1, ty1, RGB565(0xFF, 0xFF, 0xFF));
            px_glow_disc(hx, hy, 2, mid_c, 5);
            px_set(hx, hy, RGB565(0xFF, 0xFF, 0xFF));
        }
    }

    /* ENTER: Extra dazzling meteor shower streak burst! */
    if (ent_mtr) {
        int32_t p = (int32_t)ctx->key_fx_prog;
        for (int m = 0; m < 4; m++) {
            int32_t hx = 144 - m * 22 - p * 6;
            int32_t hy = 12 + m * 12 + p * 2;
            if (hx > 4 && hy < 70) {
                px_blend_line(hx, hy, hx + 16, hy - 5, RGB565(0xFE, 0xF0, 0x8A), 6);
                px_line(hx, hy, hx + 7, hy - 2, RGB565(0xFF, 0xFF, 0xFF));
                px_sparkle4(hx, hy, 2, RGB565(0x38, 0xBD, 0xF8), RGB565(0xFF, 0xFF, 0xFF));
            }
        }
    }

    const int32_t cx = 75, cy = 42, R = 18;
    px_glow_disc(cx, cy, R + 8, ctx->caps_on ? RGB565(0xFB, 0xBF, 0x24) : RGB565(0x25, 0x63, 0xEB),
                 ctx->caps_on ? 4 : 2);

    /* Orbiting Moon kinematics (fast spin on SHIFT!) */
    int32_t ma = (f * (shf_spn ? 4 : 2)) & 63;
    int32_t mx = cx + (egg_cos64(ma) * 46) / 127;
    int32_t my = cy + (egg_sin64(ma) * 14) / 127;
    bool moon_front = (egg_sin64(ma) >= 0);

    if (!moon_front) {
        px_circle_fill(mx, my, 3, RGB565(0x94, 0xA3, 0xB8));
    }

    /* 1. Continuous back half of Saturn's multi-band rings */
    draw_saturn_ring_arc(cx, cy, false);

    /* 2. Smooth Phong-shaded 3D Planet Sphere + Lat/Lon Holographic Meridians */
    for (int32_t dy = -R; dy <= R; dy++) {
        for (int32_t dx = -R; dx <= R; dx++) {
            int32_t d2 = dx * dx + dy * dy;
            if (d2 <= R * R) {
                int32_t lit = -(dx * 6 + dy * 5) / 5;
                int32_t band = (iabs32(dy) < 5) ? 3 : 0;
                int32_t v = lit + band;
                uint16_t pc = (v > 18) ? RGB565(0x7D, 0xD3, 0xFC)
                              : (v > 10) ? RGB565(0x38, 0xBD, 0xF8)
                              : (v > 1) ? RGB565(0x1D, 0x4E, 0xD8)
                              : (v > -9) ? RGB565(0x1E, 0x29, 0x5A)
                                         : RGB565(0x0B, 0x11, 0x28);
                px_set(cx + dx, cy + dy, pc);
            }
        }
    }
    for (int lat = -2; lat <= 2; lat++) {
        int32_t py = cy + lat * 6;
        int32_t hw = (int32_t)isqrt32((uint32_t)MAX(0, R * R - (lat * 6) * (lat * 6)));
        px_blend_line(cx - hw, py, cx + hw, py, RGB565(0x7D, 0xD3, 0xFC), 3);
    }
    int32_t spin = (f * ((1 + (int32_t)(ctx->wpm / 45U)) * (shf_spn ? 2 : 1))) & 63;
    for (int m = 0; m < 6; m++) {
        int32_t a = (spin + m * 11) & 63;
        int32_t cos_m = egg_cos64(a);
        if (egg_sin64(a) < 0) continue;
        for (int32_t dy = -R + 1; dy <= R - 1; dy++) {
            int32_t rx = (int32_t)isqrt32((uint32_t)MAX(0, R * R - dy * dy));
            int32_t mxp = cx + (rx * cos_m) / 127;
            px_blend(mxp, cy + dy, RGB565(0xE0, 0xF2, 0xFE), 4);
        }
    }
    px_circle_ring(cx, cy, R, ctx->caps_on ? RGB565(0xFE, 0xF0, 0x8A) : RGB565(0x60, 0xA5, 0xFA));

    /* BSPC: Holographic phase flicker scanline across sphere! */
    if (bsp_phs && ctx->key_fx_prog < 10) {
        int32_t py = cy - R + ((int32_t)ctx->key_fx_prog * 4);
        if (py >= cy - R && py <= cy + R) {
            px_hline(cx - R - 8, py, R * 2 + 16, RGB565(0x67, 0xE8, 0xF9));
            px_hline(cx - R - 4, py + 2, R * 2 + 8, RGB565(0xF4, 0x72, 0xB6));
        }
    }

    /* 3. Continuous front half of Saturn's multi-band rings + SPACE harmonic shimmer! */
    draw_saturn_ring_arc(cx, cy, true);
    if (spc_rng) {
        int32_t sr = 26 + ((int32_t)ctx->key_fx_prog * 12) / 15;
        int32_t px0 = 0, py0 = 0;
        for (int32_t a = 0; a <= 128; a += 4) {
            int32_t rx = (cos256(a) * sr) / 127;
            int32_t ry = (sin256(a) * (sr * 34 / 100)) / 127;
            int32_t tx = cx + (rx * 92 - ry * 34) / 100;
            int32_t ty = cy + (rx * 34 + ry * 92) / 100;
            if (a > 0) px_line(px0, py0, tx, ty, RGB565(0xFF, 0xFF, 0xFF));
            px0 = tx;
            py0 = ty;
        }
    }

    if (moon_front) {
        px_circle_fill(mx, my, 3, RGB565(0xFE, 0xF9, 0xC3));
        px_set(mx - 1, my - 1, RGB565(0xFF, 0xFF, 0xFF));
        if (fx_is(ctx, SOFLE_ART_FX_TAB)) {
            px_circle_ring(mx, my, 6, RGB565(0x38, 0xBD, 0xF8));
        }
    }

    snprintf(fl, fl_sz, "GLB");
    snprintf(fr, fr_sz, "%uW", (unsigned)ctx->wpm);
    *fcol = 0x60A5FAU;
    *bcol = 0x1E3A8AU;
}

/* ============================================================================
 * Theme 17: 3D VOLUMETRIC CONTOUR TERRAIN — Airborne Flyover 3D Iso-Contour Relief
 *   - True Front-to-Back Voxel-Space 3D terrain raycasting (142 cols x 44 depth steps)
 *   - Real vertical 3D mountain extrusion, peak-over-valley occlusion, S-curve flight
 *     path, banking horizon roll & altitude parallax (0 B extra RAM!)
 *   - Every visible 3D mountain slope renders exact horizontal iso-elevation CONTOUR
 *     RINGS wrapping around sculpted peaks + sweeping forward LiDAR pulse wave!
 * ============================================================================ */
static inline int32_t terrain_elev_at(int32_t wx, int32_t wz) {
    /* Winding alpine canyon flanked by sculpted 3D mountain massifs & ridges */
    int32_t canyon_c = (sin256(wz * 2) * 32) >> 7;
    int32_t dx = wx - canyon_c;
    int32_t walls = MIN(26, (dx * dx) / 145);
    int32_t peak1 = (sin256(wx * 3 + wz * 2) * cos256(wx * 2 - wz * 2)) >> 10; /* -15..+15 */
    int32_t peak2 = (sin256(wx * 5 - wz * 3 + 45)) >> 4;                       /* -8..+8 */
    int32_t peak3 = (cos256(wx * 2 + wz * 5 + 120)) >> 5;                      /* -4..+4 */
    return CLAMP(walls + peak1 + peak2 + peak3 + 12, 0, 44);
}

static uint16_t terrain_voxel_color(int32_t band, bool is_contour, bool is_crest, bool in_wave,
                                    bool on_wave_crest, bool far_fog, bool mid_fog,
                                    bool spc_ldr, bool ent_pkf) {
    if ((on_wave_crest || (spc_ldr && in_wave) || (ent_pkf && band >= 4)) && is_contour) {
        return (ent_pkf && band >= 5) ? RGB565(0xFE, 0xF0, 0x8A) : RGB565(0xFF, 0xFF, 0xFF);
    }
    if (is_contour) {
        if (in_wave) {
            return (band >= 6) ? RGB565(0xFF, 0xFF, 0xFF)
                   : (band == 5) ? RGB565(0xFB, 0xCF, 0xE8)
                   : (band == 4) ? RGB565(0xFE, 0xF9, 0xC3)
                                 : RGB565(0xA5, 0xF3, 0xFC);
        }
        if (far_fog) {
            return (band >= 5) ? RGB565(0x9D, 0x4E, 0x9E)
                   : (band >= 3) ? RGB565(0x1E, 0x6A, 0x94)
                                 : RGB565(0x12, 0x5E, 0x56);
        }
        if (mid_fog) {
            return (band >= 6) ? RGB565(0xF9, 0xA8, 0xD4)
                   : (band == 5) ? RGB565(0xDB, 0x27, 0x77)
                   : (band == 4) ? RGB565(0xEA, 0xB3, 0x08)
                   : (band == 3) ? RGB565(0x0E, 0xA5, 0xE9)
                   : (band == 2) ? RGB565(0x10, 0xB9, 0x81)
                                 : RGB565(0x3B, 0x82, 0xF6);
        }
        return (band >= 6) ? RGB565(0xFF, 0xFF, 0xFF)
               : (band == 5) ? RGB565(0xF4, 0x72, 0xB6)
               : (band == 4) ? RGB565(0xFE, 0xF0, 0x8A)
               : (band == 3) ? RGB565(0x38, 0xBD, 0xF8)
               : (band == 2) ? RGB565(0x34, 0xD3, 0x99)
                             : RGB565(0x60, 0xA5, 0xFA);
    }
    if (is_crest) {
        return on_wave_crest ? RGB565(0xA5, 0xF3, 0xFC)
               : far_fog ? RGB565(0x1B, 0x35, 0x58)
                         : ((band >= 5) ? RGB565(0x9D, 0x32, 0x70)
                           : (band == 4) ? RGB565(0x8A, 0x68, 0x20)
                           : (band >= 3) ? RGB565(0x14, 0x58, 0x80)
                                         : RGB565(0x0E, 0x50, 0x48));
    }
    if (in_wave) {
        return (band >= 4) ? RGB565(0x28, 0x24, 0x4A) : RGB565(0x0D, 0x32, 0x4A);
    }
    if (far_fog) {
        return RGB565(0x0A, 0x13, 0x28);
    }
    return (band >= 5) ? RGB565(0x24, 0x10, 0x30)
           : (band == 4) ? RGB565(0x22, 0x1B, 0x12)
           : (band == 3) ? RGB565(0x08, 0x1D, 0x32)
           : (band == 2) ? RGB565(0x06, 0x1E, 0x20)
                         : RGB565(0x05, 0x11, 0x24);
}

static void draw_theme_terrain(const struct sofle_art_ctx *ctx, char *fl, size_t fl_sz, char *fr,
                               size_t fr_sz, uint32_t *fcol, uint32_t *bcol) {
    fb_w = STAGE_W;
    fb_clip_h = STAGE_H;

    int32_t f = (int32_t)ctx->frame;
    const int32_t map_w = 142;
    const int32_t cx = 71;
    const int32_t cy = 43;

    bool spc_ldr = fx_is(ctx, SOFLE_ART_FX_SPACE);
    bool ent_pkf = fx_is(ctx, SOFLE_ART_FX_ENTER);
    bool shf_sup = mod_shift(ctx);
    bool tab_bnk = fx_is(ctx, SOFLE_ART_FX_TAB);
    bool bsp_jlt = fx_recoil(ctx);

    /* Smooth Airborne Flyover Kinematics + Low-Frequency Graceful Barrel Roll (300f cycle!)
     *   0..179 (60%): Calm scenic canyon cruise w/ subtle +/-5 deg curve bank (~12-15s)
     * 180..251 (24%): Single slow, cosine-eased 360 deg roll maneuver (~5s, never dizzy!)
     * 252..299 (16%): Calm level stabilization glide (~3-4s) */
    int32_t spd = 2 + (int32_t)(ctx->wpm / 34U) + (shf_sup ? 3 : 0);
    int32_t cam_z = f * spd;
    int32_t fly_p = (f * 3) & 255;
    int32_t cam_x = (sin256(fly_p) * 34) >> 7;
    int32_t cam_yaw = (cos256(fly_p) * 18) >> 7;
    int32_t cam_alt = 46 + ((sin256(f * 4) * 5) >> 7);

    int32_t cyc = f % 300;
    bool in_roll = false;
    int32_t roll_ang = 0; /* 0..255 = 0..360 deg */
    if (cyc >= 180 && cyc < 252) {
        in_roll = true;
        int32_t t = cyc - 180; /* 0..71 */
        /* Smooth S-curve ease-in/out 0..256 */
        int32_t ease = 128 - cos256((t * 128) / 72);
        roll_ang = ease & 255;
    } else {
        /* Gentle +/-5 deg banking during scenic cruise */
        roll_ang = ((cos256(fly_p) * 4) >> 7) & 255;
    }
    if (tab_bnk) {
        int32_t env = fx_env(ctx);
        roll_ang = (roll_ang + (env * 16) / 15) & 255;
    }
    if (bsp_jlt && ctx->key_fx_prog < 10) {
        roll_ang = (roll_ang + ((ctx->key_fx_prog & 1) ? 9 : -9)) & 255;
    }

    int32_t cosR = cos256(roll_ang);
    int32_t sinR = sin256(roll_ang);
    int32_t scan_z = spc_ldr ? (13 + (int32_t)ctx->key_fx_prog * 4) : (14 + ((f * 4) % 74));
    bool true_roll = (in_roll || tab_bnk || (iabs32(sinR) > 12));

    if (!true_roll) {
        /* Fast exact upright Voxel-Space path during calm cruise */
        int32_t cam_bank = (sinR * 127) >> 7;
        px_vgrad_band(0, 34, RGB565(0x03, 0x06, 0x14), RGB565(0x10, 0x1C, 0x3A));
        px_vgrad_band(34, 76, RGB565(0x0A, 0x14, 0x2B), RGB565(0x04, 0x08, 0x16));
        for (int i = 0; i < 14; i++) {
            px_set((i * 37 + 9) % 136 + 3, 11 + (i * 11) % 14, RGB565(0x64, 0x74, 0x8B));
        }

        for (int32_t x = 0; x < map_w; x++) {
            int32_t u = x - cx;
            int32_t hor_y = 28 + ((u * cam_bank) >> 7);
            int32_t y_buf = STAGE_H;
            int32_t prev_elev = 0;
            int32_t prev_z = 10;

            int32_t z = 11;
            for (int step = 0; step < 54 && y_buf > 0; step++) {
                int32_t dz = (step < 28) ? 1 : ((step < 44) ? 2 : 3);
                z += dz;

                int32_t wx = cam_x + ((u + cam_yaw) * z) / 56;
                int32_t wz = cam_z + z;
                int32_t elev = terrain_elev_at(wx, wz);

                int32_t sy = hor_y + ((cam_alt - elev) * 54) / z;
                if (sy < y_buf) {
                    int32_t z_dist_scan = iabs32(z - scan_z);
                    bool in_wave = (z_dist_scan <= 3);
                    bool on_wave_crest = (z_dist_scan <= 1);
                    bool far_fog = (z > 66);
                    bool mid_fog = (z > 42);
                    int32_t slope = elev - prev_elev;
                    int32_t y_start = MAX(0, sy);

                    for (int32_t y = y_start; y < y_buf; y++) {
                        int32_t h_px = CLAMP(cam_alt - ((y - hor_y) * z) / 54, 0, elev);
                        int32_t h_below = CLAMP(cam_alt - ((y + 1 - hor_y) * z) / 54, 0, elev);
                        int32_t band = CLAMP(h_px / 6, 0, 6);
                        int32_t band_b = CLAMP(h_below / 6, 0, 6);
                        bool is_contour = (band > band_b) && ((y + 1) < y_buf);
                        if (y == y_start && step > 0 && ((elev / 6) != (prev_elev / 6))) {
                            is_contour = true;
                        }
                        bool is_crest = (y == y_start && (slope >= 2 || (step > 0 && (z - prev_z) >= 1 && elev > prev_elev + 1)));
                        px_set(x, y, terrain_voxel_color(band, is_contour, is_crest, in_wave,
                                                         on_wave_crest, far_fog, mid_fog,
                                                         spc_ldr, ent_pkf));
                    }
                    y_buf = y_start;
                }
                prev_elev = elev;
                prev_z = z;
            }
        }
    } else {
        /* True arbitrary-angle 3D Rolled Voxel-Space Renderer (0..360 deg, 0 pinholes!) */
        /* 1. Paint exact rolled atmospheric sky gradient + stars across viewport */
        for (int32_t y = 0; y < STAGE_H; y++) {
            int32_t dy = y - cy;
            for (int32_t x = 0; x < map_w; x++) {
                int32_t dx = x - cx;
                int32_t v_sky = (-dx * sinR + dy * cosR) >> 7; /* camera vertical (-80..+80) */
                uint16_t scol;
                if (v_sky < -15) {
                    int32_t t = CLAMP(v_sky + 48, 0, 33);
                    scol = rgb565_lerp(RGB565(0x03, 0x06, 0x14), RGB565(0x10, 0x1C, 0x3A), t, 33);
                } else {
                    int32_t t = CLAMP(v_sky + 15, 0, 48);
                    scol = rgb565_lerp(RGB565(0x0A, 0x14, 0x2B), RGB565(0x04, 0x08, 0x16), t, 48);
                }
                px_set(x, y, scol);
            }
        }
        /* Rolled background stars in upper camera sky */
        for (int i = 0; i < 14; i++) {
            int32_t su = ((i * 37 + 9) % 136) - 68;
            int32_t sv = -32 + (i * 11) % 14;
            int32_t sx = cx + ((su * cosR - sv * sinR) >> 7);
            int32_t sy = cy + ((su * sinR + sv * cosR) >> 7);
            if (sx >= 0 && sx < map_w && sy >= 0 && sy < STAGE_H) {
                px_set(sx, sy, RGB565(0x64, 0x74, 0x8B));
            }
        }

        /* 2. Half-pixel supersampled rolled Voxel-Space rays (guaranteed 0 pinholes at any angle!) */
        const int32_t hor_v = -15; /* Matches hor_y = 28 when roll == 0 (43 - 15 = 28) */
        for (int32_t u2 = -164; u2 <= 164; u2++) {
            /* Compute tight screen-clipped v interval along this tilted ray */
            int32_t v_lo = 100, v_hi = -100;
            for (int32_t vt = -84; vt <= 84; vt += 2) {
                int32_t sx = cx + ((u2 * cosR - 2 * vt * sinR + 128) >> 8);
                int32_t sy = cy + ((u2 * sinR + 2 * vt * cosR + 128) >> 8);
                if (sx >= -1 && sx <= map_w && sy >= -1 && sy <= STAGE_H) {
                    if (vt < v_lo) v_lo = vt;
                    if (vt > v_hi) v_hi = vt;
                }
            }
            if (v_lo > v_hi) continue;
            v_lo = MAX(-84, v_lo - 2);
            v_hi = MIN(84, v_hi + 2);

            int32_t u_px = u2 / 2;
            int32_t v_buf = v_hi + 1;
            int32_t prev_elev = 0;
            int32_t prev_z = 10;

            int32_t z = 11;
            for (int step = 0; step < 54 && v_buf > v_lo; step++) {
                int32_t dz = (step < 28) ? 1 : ((step < 44) ? 2 : 3);
                z += dz;

                int32_t wx = cam_x + ((u_px + cam_yaw) * z) / 56;
                int32_t wz = cam_z + z;
                int32_t elev = terrain_elev_at(wx, wz);

                int32_t sv = hor_v + ((cam_alt - elev) * 54) / z;
                if (sv < v_buf) {
                    int32_t z_dist_scan = iabs32(z - scan_z);
                    bool in_wave = (z_dist_scan <= 3);
                    bool on_wave_crest = (z_dist_scan <= 1);
                    bool far_fog = (z > 66);
                    bool mid_fog = (z > 42);
                    int32_t slope = elev - prev_elev;
                    int32_t v_start = MAX(v_lo, sv);

                    int32_t prev_sx = -999, prev_sy = -999;
                    for (int32_t v = v_start; v < v_buf; v++) {
                        int32_t h_px = CLAMP(cam_alt - ((v - hor_v) * z) / 54, 0, elev);
                        int32_t h_below = CLAMP(cam_alt - ((v + 1 - hor_v) * z) / 54, 0, elev);
                        int32_t band = CLAMP(h_px / 6, 0, 6);
                        int32_t band_b = CLAMP(h_below / 6, 0, 6);
                        bool is_contour = (band > band_b) && ((v + 1) < v_buf);
                        if (v == v_start && step > 0 && ((elev / 6) != (prev_elev / 6))) {
                            is_contour = true;
                        }
                        bool is_crest = (v == v_start && (slope >= 2 || (step > 0 && (z - prev_z) >= 1 && elev > prev_elev + 1)));
                        uint16_t col = terrain_voxel_color(band, is_contour, is_crest, in_wave,
                                                           on_wave_crest, far_fog, mid_fog,
                                                           spc_ldr, ent_pkf);

                        int32_t sx = cx + ((u2 * cosR - 2 * v * sinR + 128) >> 8);
                        int32_t sy = cy + ((u2 * sinR + 2 * v * cosR + 128) >> 8);
                        if (sx >= 0 && sx < map_w && sy >= 0 && sy < STAGE_H) {
                            px_set(sx, sy, col);
                        }
                        /* 4-connected diagonal fill eliminates single-pixel rotation gaps */
                        if (prev_sx != -999 && sx != prev_sx && sy != prev_sy) {
                            if (prev_sx >= 0 && prev_sx < map_w && sy >= 0 && sy < STAGE_H) {
                                px_set(prev_sx, sy, col);
                            }
                        }
                        prev_sx = sx;
                        prev_sy = sy;
                    }
                    v_buf = v_start;
                }
                prev_elev = elev;
                prev_z = z;
            }
        }
    }

    /* Live Rotating Avionics Artificial Horizon Pitch/Bank Brackets */
    uint16_t hud_c = bsp_jlt ? RGB565(0xFB, 0xBF, 0x24)
                             : (in_roll ? RGB565(0xFE, 0xF0, 0x8A) : RGB565(0x67, 0xE8, 0xF9));
    int32_t h_x0 = cx + ((-46 * cosR) >> 7), h_y0 = cy + ((-46 * sinR) >> 7);
    int32_t h_x1 = cx + ((-34 * cosR) >> 7), h_y1 = cy + ((-34 * sinR) >> 7);
    int32_t h_x2 = cx + (( 34 * cosR) >> 7), h_y2 = cy + (( 34 * sinR) >> 7);
    int32_t h_x3 = cx + (( 46 * cosR) >> 7), h_y3 = cy + (( 46 * sinR) >> 7);
    px_blend_line(h_x0, h_y0, h_x1, h_y1, hud_c, (in_roll || bsp_jlt) ? 6 : 4);
    px_blend_line(h_x2, h_y2, h_x3, h_y3, hud_c, (in_roll || bsp_jlt) ? 6 : 4);
    px_blend(cx, cy, RGB565(0x34, 0xD3, 0x99), 5);
    if (shf_sup) {
        px_blend_line(4, 22, 14, 22, RGB565(0xFF, 0xFF, 0xFF), 5);
        px_blend_line(128, 22, 138, 22, RGB565(0xFF, 0xFF, 0xFF), 5);
    }

    /* Right-Edge Hypsometric Elevation Legend Bar (pure visual altitude scale) */
    px_rect(142, 0, 8, 76, RGB565(0x04, 0x08, 0x14));
    px_rect(144, 12, 3, 10, RGB565(0xF4, 0x72, 0xB6));
    px_rect(144, 22, 3, 10, RGB565(0xFE, 0xF0, 0x8A));
    px_rect(144, 32, 3, 10, RGB565(0x38, 0xBD, 0xF8));
    px_rect(144, 42, 3, 10, RGB565(0x34, 0xD3, 0x99));
    px_rect(144, 52, 3, 10, RGB565(0x60, 0xA5, 0xFA));
    px_rect_outline(143, 11, 5, 52, RGB565(0x33, 0x41, 0x55));

    snprintf(fl, fl_sz, "TOPO");
    snprintf(fr, fr_sz, "%uW", (unsigned)ctx->wpm);
    *fcol = 0x34D399U;
    *bcol = 0x166545U;
}

/* ============================================================================
 * Theme 18: 3D TRENCH RUN — Sci-Fi Neon Canyon Flight + Targeting HUD + Lasers
 * ============================================================================ */
static void draw_theme_trench(const struct sofle_art_ctx *ctx, char *fl, size_t fl_sz, char *fr,
                              size_t fr_sz, uint32_t *fcol, uint32_t *bcol) {
    fb_w = STAGE_W;
    fb_clip_h = STAGE_H;

    int32_t f = (int32_t)ctx->frame;
    px_vgrad_band(0, 38, RGB565(0x04, 0x07, 0x12), RGB565(0x0F, 0x17, 0x2A));
    px_vgrad_band(38, 76, RGB565(0x16, 0x1D, 0x30), RGB565(0x09, 0x0E, 0x1A));

    bool spc_vly = fx_is(ctx, SOFLE_ART_FX_SPACE);
    bool ent_trp = fx_is(ctx, SOFLE_ART_FX_ENTER);
    bool shf_thr = mod_shift(ctx);
    bool bsp_jlt = fx_recoil(ctx);

    /* Dynamic banking sway reacting to L/R typing & BSPC cockpit shield jolt! */
    int32_t jlt = (bsp_jlt && ctx->key_fx_prog < 8) ? ((ctx->key_fx_prog & 1) ? 3 : -3) : 0;
    int32_t bank = (egg_sin64(f * 2) * 8) / 127 + (ctx->left_hit ? -6 : (ctx->right_hit ? 6 : 0)) + jlt;
    int32_t vx = 75 + bank;
    int32_t vy = 37 + (jlt / 2);

    /* 4 Perspective trench corner rails */
    px_line(vx, vy, 0, 11, RGB565(0x38, 0xBD, 0xF8));
    px_line(vx, vy, 149, 11, RGB565(0x38, 0xBD, 0xF8));
    px_line(vx, vy, 0, 75, RGB565(0xA7, 0x8B, 0xFA));
    px_line(vx, vy, 149, 75, RGB565(0xA7, 0x8B, 0xFA));
    px_blend_line(vx, vy, 0, 44, RGB565(0x1D, 0x4E, 0xD8), 5);
    px_blend_line(vx, vy, 149, 44, RGB565(0x1D, 0x4E, 0xD8), 5);

    /* 6 Rushing perspective armored canyon frames accelerating exponentially (SHIFT = FULL THROTTLE!) */
    int32_t spd = 2 + (int32_t)(ctx->wpm / 32U) + (shf_thr ? 3 : 0);
    uint32_t ph = (ctx->frame * (uint32_t)spd) % 16U;
    for (int i = 0; i < 6; i++) {
        int32_t t = i * 16 + (int32_t)ph;
        int32_t hw = 4 + (t * t * 72) / 9025;
        int32_t hh = 3 + (t * t * 35) / 9025;
        uint16_t fc = (t > 68) ? RGB565(0x38, 0xBD, 0xF8)
                      : (t > 38) ? RGB565(0x60, 0xA5, 0xFA)
                                 : RGB565(0x33, 0x41, 0x55);
        int32_t x0 = vx - hw, x1 = vx + hw;
        int32_t y0 = vy - hh, y1 = vy + hh;
        px_hline(x0, y1, hw * 2 + 1, fc);
        px_vline(x0, y0, hh * 2 + 1, fc);
        px_vline(x1, y0, hh * 2 + 1, fc);
        if (t > 30 && (i & 1) == 0) {
            px_rect(x0 + 1, vy - 1, 2, 3, RGB565(0xFB, 0xBF, 0x24));
            px_rect(x1 - 2, vy - 1, 2, 3, RGB565(0xFB, 0xBF, 0x24));
        }
    }

    /* Twin converging neon-emerald laser cannons firing from cockpit flanks (SPACE = rapid volley!) */
    int n_shots = spc_vly ? 4 : 2;
    for (int s = 0; s < n_shots; s++) {
        int32_t lt = (f * (spc_vly ? 7 : 5) + s * (20 / n_shots)) % 20;
        int32_t fx1 = 14 + ((vx - 14) * lt) / 20;
        int32_t fx2 = 136 + ((vx - 136) * lt) / 20;
        int32_t fy  = 73 + ((vy - 73) * lt) / 20;
        int32_t tx1 = 14 + ((vx - 14) * MIN(20, lt + 5)) / 20;
        int32_t tx2 = 136 + ((vx - 136) * MIN(20, lt + 5)) / 20;
        int32_t ty  = 73 + ((vy - 73) * MIN(20, lt + 5)) / 20;
        px_line(fx1, fy, tx1, ty, RGB565(0x34, 0xD3, 0x99));
        px_line(fx1, fy - 1, tx1, ty - 1, RGB565(0xEC, 0xFD, 0xF5));
        px_line(fx2, fy, tx2, ty, RGB565(0x34, 0xD3, 0x99));
        px_line(fx2, fy - 1, tx2, ty - 1, RGB565(0xEC, 0xFD, 0xF5));
    }

    /* ENTER: Twin golden proton torpedoes curving straight into exhaust target! */
    if (ent_trp) {
        int32_t p = (int32_t)ctx->key_fx_prog;
        int32_t lx1 = 36 + ((vx - 36) * p) / 13;
        int32_t lx2 = 114 + ((vx - 114) * p) / 13;
        int32_t ly  = 68 + ((vy - 68) * p) / 13;
        if (p < 12) {
            px_glow_disc(lx1, ly, 4, RGB565(0xFB, 0xBF, 0x24), 6);
            px_circle_fill(lx1, ly, 2, RGB565(0xFF, 0xFF, 0xFF));
            px_glow_disc(lx2, ly, 4, RGB565(0xFB, 0xBF, 0x24), 6);
            px_circle_fill(lx2, ly, 2, RGB565(0xFF, 0xFF, 0xFF));
        } else {
            px_glow_disc(vx, vy, 12, RGB565(0xFE, 0xF0, 0x8A), 7);
            px_sparkle4(vx, vy, 7, RGB565(0xFB, 0xBF, 0x24), RGB565(0xFF, 0xFF, 0xFF));
        }
    }

    /* BSPC: Amber cockpit shield impact perimeter flash! */
    if (bsp_jlt && ctx->key_fx_prog < 10) {
        px_rect_outline(1, 11, STAGE_W - 2, STAGE_H - 12, RGB565(0xFB, 0xBF, 0x24));
    }

    /* Crisp armored cockpit gun barrels anchored at bottom corners */
    px_line(4, 75, 16, 70, RGB565(0x94, 0xA3, 0xB8));
    px_line(5, 75, 17, 71, RGB565(0x47, 0x55, 0x69));
    px_line(145, 75, 133, 70, RGB565(0x94, 0xA3, 0xB8));
    px_line(144, 75, 132, 71, RGB565(0x47, 0x55, 0x69));

    /* Glowing Star Wars Targeting Computer HUD Reticle */
    uint16_t hc = ctx->caps_on ? RGB565(0xFB, 0x71, 0x85)
                               : (ent_trp ? RGB565(0xFE, 0xF0, 0x8A) : RGB565(0x34, 0xD3, 0x99));
    px_rect_outline(vx - 8, vy - 6, 17, 13, hc);
    px_hline(vx - 13, vy, 5, hc);
    px_hline(vx + 9, vy, 5, hc);
    px_vline(vx, vy - 9, 3, hc);
    px_vline(vx, vy + 7, 3, hc);
    px_set(vx, vy, RGB565(0xFB, 0xBF, 0x24));

    snprintf(fl, fl_sz, "TRN");
    snprintf(fr, fr_sz, "%uW", (unsigned)ctx->wpm);
    *fcol = 0x34D399U;
    *bcol = 0x1E3A5FU;
}

/* ============================================================================
 * Theme 19: 3D WEB DONUT — Authentic Monospace `donut.c` Luminous ASCII Shader!
 *   - Crisp 35x14 monospace grid (4x4 px cell pitch: 3x3/3x4 glyph + 1px dark gap!)
 *     so EVERY single `.,-~:;=!*#$@` character is individually sharp like web terminal
 *   - Sleek WebGL phosphor cyan-emerald-white ramp + rotating 3D XYZ viewport gizmo
 *   - Reuses stage_fb unused 15.6 KB tail -> 0 B extra RAM!
 * ============================================================================ */
static void draw_theme_donut(const struct sofle_art_ctx *ctx, char *fl, size_t fl_sz, char *fr,
                             size_t fr_sz, uint32_t *fcol, uint32_t *bcol) {
    fb_w = STAGE_W;
    fb_clip_h = STAGE_H;

    bool spc_fls = fx_is(ctx, SOFLE_ART_FX_SPACE);
    bool ent_str = fx_is(ctx, SOFLE_ART_FX_ENTER);
    bool shf_tmb = mod_shift(ctx);
    bool tab_pal = fx_is(ctx, SOFLE_ART_FX_TAB);
    bool bsp_inv = fx_recoil(ctx);

    px_vgrad_band(0, 76, RGB565(0x02, 0x04, 0x0A), RGB565(0x06, 0x09, 0x15));

    /* Smooth Camera Zoom In / Zoom Out + Gentle Orbital Parallax Drift (144-frame choreography!) */
    int32_t z_phase = (int32_t)((ctx->frame * 256U) / 144U) & 255;
    int32_t z_wave  = sin256(z_phase); /* -127 (close-up!) .. +127 (wide far view!) */
    /* Camera distance in Q4: 56*16 (hero close-up!) .. 110*16 (far wide!) + SPACE/ENTER punch */
    int32_t cam_dist = 83 * 16 + ((z_wave * 27 * 16) >> 7);
    if (spc_fls) {
        cam_dist -= (fx_env(ctx) * 10 * 16) / 15;
    } else if (ent_str) {
        cam_dist -= (fx_env(ctx) * 14 * 16) / 15;
    }
    cam_dist = CLAMP(cam_dist, 54 * 16, 114 * 16);

    /* Subtle horizontal/vertical camera pan so zoom feels genuinely 3D */
    int32_t pan_x = (sin256((int32_t)(ctx->frame * 2U) & 255) * 3) >> 7;
    int32_t pan_y = (cos256((int32_t)(ctx->frame * 3U) & 255) * 1) >> 7;

    /* Depth-reactive perspective viewfinder reticle & zooming parallax field */
    int32_t z_rad = CLAMP((32 * 83 * 16) / cam_dist, 18, 50);
    uint16_t grid_c = ent_str ? RGB565(0x38, 0xBD, 0xF8) : RGB565(0x0D, 0x16, 0x2B);
    px_hline(10, 42, 130, grid_c);
    px_vline(75, 13, 58, grid_c);
    /* Zooming corner depth brackets that expand as camera approaches & contract as it pulls back! */
    int32_t bx0 = CLAMP(75 - z_rad, 6, 62), bx1 = CLAMP(75 + z_rad, 88, 144);
    int32_t by0 = CLAMP(42 - (z_rad * 2) / 3, 13, 35), by1 = CLAMP(42 + (z_rad * 2) / 3, 49, 71);
    uint16_t brk_c = RGB565(0x1E, 0x3A, 0x5F);
    px_hline(bx0, by0, 5, brk_c); px_vline(bx0, by0, 4, brk_c);
    px_hline(bx1 - 4, by0, 5, brk_c); px_vline(bx1, by0, 4, brk_c);
    px_hline(bx0, by1, 5, brk_c); px_vline(bx0, by1 - 3, 4, brk_c);
    px_hline(bx1 - 4, by1, 5, brk_c); px_vline(bx1, by1 - 3, 4, brk_c);
    if (ent_str) {
        int32_t sr = 10 + (int32_t)ctx->key_fx_prog * 2;
        px_circle_ring(75, 42, MIN(36, sr), RGB565(0x67, 0xE8, 0xF9));
        px_circle_ring(75, 42, MIN(32, sr - 3), RGB565(0xFE, 0xF0, 0x8A));
    }

    /* 37 cols x 15 rows @ 4x4 logical px pitch (full 148x60 viewport w/ crisp monospace margins!) */
    enum { D_COLS = 37, D_ROWS = 15, D_CELLS = D_COLS * D_ROWS };
    uint8_t *zbuf = (uint8_t *)&stage_fb[STAGE_W * STAGE_H];
    uint8_t *lbuf = zbuf + D_CELLS;
    memset(zbuf, 0, D_CELLS);
    memset(lbuf, 0, D_CELLS);

    int32_t spd = (2 + (int32_t)(ctx->wpm / 26U)) * (shf_tmb ? 2 : 1);
    int32_t angA = (int32_t)((ctx->frame * (uint32_t)spd * 2U + 36U) & 255U);
    int32_t angB = (int32_t)((ctx->frame * (uint32_t)spd + 18U) & 255U);
    int32_t sinA = sin256(angA), cosA = cos256(angA);
    int32_t sinB = sin256(angB), cosB = cos256(angB);

    /* Sculptural a1k0n donut.c proportions (R2=22, R1=8.5 -> unmistakable open center hole!)
     * Adaptive poloidal sampling eliminates close-up gaps while staying ultra-fast! */
    int32_t j_step = (cam_dist < 72 * 16) ? 2 : 3;
    for (int32_t j = 0; j < 256; j += j_step) {
        int32_t ct = cos256(j);
        int32_t st = sin256(j);
        int32_t h_fp = 22 * 16 * 127 + 85 * 16 * ct / 10;
        int32_t y0 = (85 * 16 * st) / 1280;
        for (int32_t i = 0; i < 256; i += 2) {
            int32_t cp = cos256(i);
            int32_t sp = sin256(i);

            int32_t x0 = (h_fp * cp) >> 14;
            int32_t z0 = (h_fp * sp) >> 14;

            /* Rotate around X (angA) then Z (angB) */
            int32_t y1 = (y0 * cosA - z0 * sinA) >> 7;
            int32_t z1 = (y0 * sinA + z0 * cosA) >> 7;
            int32_t x2 = (x0 * cosB - y1 * sinB) >> 7;
            int32_t y2 = (x0 * sinB + y1 * cosB) >> 7;

            int32_t ooz_d = cam_dist + z1;
            if (ooz_d <= 200) continue;
            uint8_t zkey = (uint8_t)CLAMP(255 - ((ooz_d - 220) >> 3), 1, 255);

            /* Perspective projection scaled for crisp close-up <-> wide far zoom! */
            int32_t col = 18 + pan_x + (x2 * 22) / ooz_d;
            int32_t row = 7  + pan_y + (y2 * 19) / ooz_d;
            if ((uint32_t)col >= D_COLS || (uint32_t)row >= D_ROWS) continue;

            int32_t idx_c = row * D_COLS + col;
            if (zkey > zbuf[idx_c]) {
                zbuf[idx_c] = zkey;

                int32_t nx0 = (ct * cp) >> 7;
                int32_t ny0 = st;
                int32_t nz0 = (ct * sp) >> 7;
                int32_t ny1 = (ny0 * cosA - nz0 * sinA) >> 7;
                int32_t nz1 = (ny0 * sinA + nz0 * cosA) >> 7;
                int32_t nx2 = (nx0 * cosB - ny1 * sinB) >> 7;
                int32_t ny2 = (nx0 * sinB + ny1 * cosB) >> 7;

                /* True a1k0n sculptural shading gradient spanning ALL 12 glyphs .,-~:;=!*#$@ */
                int32_t lum = (nx2 * 4 - ny2 * 7 - nz1 * 5) / 185 + 4;
                lbuf[idx_c] = (uint8_t)CLAMP(lum, 1, 12);
            }
        }
    }

    /* Crisp monospace 3x3/3x4 glyphs in 4x4 pitch -> 1px dark margin around EVERY symbol! */
    static const uint8_t ascii_3x3[12][3] = {
        {0x0, 0x0, 0x2}, /* 0: '.' */
        {0x0, 0x2, 0x4}, /* 1: ',' */
        {0x0, 0x7, 0x0}, /* 2: '-' */
        {0x2, 0x5, 0x0}, /* 3: '~' */
        {0x2, 0x0, 0x2}, /* 4: ':' */
        {0x2, 0x2, 0x4}, /* 5: ';' */
        {0x7, 0x0, 0x7}, /* 6: '=' */
        {0x2, 0x2, 0x0}, /* 7: '!' */
        {0x5, 0x2, 0x5}, /* 8: '*' */
        {0x5, 0x7, 0x5}, /* 9: '#' */
        {0x6, 0x7, 0x3}, /* 10: '$' */
        {0x7, 0x5, 0x7}, /* 11: '@' */
    };
    /* Classic Web-Terminal Cyan/White Phosphor Ramp (TAB switches briefly to Matrix Emerald!) */
    static const uint16_t ascii_col_cyan[12] = {
        RGB565(0x1E, 0x29, 0x46), RGB565(0x33, 0x41, 0x6B), RGB565(0x47, 0x55, 0x8F),
        RGB565(0x3B, 0x82, 0xD6), RGB565(0x02, 0x84, 0xC7), RGB565(0x06, 0xB6, 0xD4),
        RGB565(0x22, 0xD3, 0xEE), RGB565(0x38, 0xBD, 0xF8), RGB565(0x67, 0xE8, 0xF9),
        RGB565(0xA5, 0xF3, 0xFC), RGB565(0xE0, 0xF2, 0xFE), RGB565(0xFF, 0xFF, 0xFF),
    };
    static const uint16_t ascii_col_grn[12] = {
        RGB565(0x06, 0x28, 0x1A), RGB565(0x0A, 0x3D, 0x28), RGB565(0x0E, 0x5A, 0x3A),
        RGB565(0x10, 0x7A, 0x4E), RGB565(0x10, 0x99, 0x64), RGB565(0x10, 0xB9, 0x81),
        RGB565(0x34, 0xD3, 0x99), RGB565(0x6E, 0xE7, 0xB7), RGB565(0xA7, 0xF3, 0xD0),
        RGB565(0xD1, 0xFA, 0xE5), RGB565(0xEC, 0xFD, 0xF5), RGB565(0xFF, 0xFF, 0xFF),
    };
    const uint16_t *pal = tab_pal ? ascii_col_grn : ascii_col_cyan;

    int32_t inv_row = bsp_inv ? (2 + ((int32_t)ctx->key_fx_prog % 11)) : -99;
    for (int r = 0; r < D_ROWS; r++) {
        int32_t py = 12 + r * 4;
        bool is_inv = (bsp_inv && ctx->key_fx_prog < 10 && iabs32(r - inv_row) <= 1);
        if (is_inv) {
            px_rect(1, py - 1, 148, 4, RGB565(0x38, 0xBD, 0xF8));
        }
        for (int c = 0; c < D_COLS; c++) {
            uint8_t lv = lbuf[r * D_COLS + c];
            if (lv == 0U) continue;
            int32_t boost = spc_fls ? ((fx_env(ctx) * 3) / 15) : 0;
            uint8_t gi = (uint8_t)CLAMP((int32_t)lv - 1 + boost, 0, 11);
            uint16_t gc = is_inv ? RGB565(0x04, 0x06, 0x10)
                                 : ((ctx->caps_on && gi >= 9U) ? RGB565(0xFE, 0xF0, 0x8A) : pal[gi]);
            int32_t px = 1 + c * 4;
            for (int ry = 0; ry < 3; ry++) {
                uint8_t bits = ascii_3x3[gi][ry];
                if (bits & 4U) px_set(px,     py + ry, gc);
                if (bits & 2U) px_set(px + 1, py + ry, gc);
                if (bits & 1U) px_set(px + 2, py + ry, gc);
            }
            if (gi == 7U) px_set(px + 1, py + 3, gc);
        }
    }

    /* Live rotating 3D XYZ WebGL Viewport Axis Gizmo (scales subtly with zoom!) */
    const int32_t gx = 13, gy = 63;
    int32_t g_len = CLAMP((9 * 76 * 16) / cam_dist, 6, 12);
    const uint16_t acols[3] = {
        RGB565(0xFB, 0x71, 0x85), RGB565(0x34, 0xD3, 0x99), RGB565(0x38, 0xBD, 0xF8),
    };
    for (int a = 0; a < 3; a++) {
        int32_t x0 = (a == 0) ? g_len : 0;
        int32_t y0 = (a == 1) ? g_len : 0;
        int32_t z0 = (a == 2) ? g_len : 0;
        int32_t y1 = (y0 * cosA - z0 * sinA) >> 7;
        int32_t x2 = (x0 * cosB - y1 * sinB) >> 7;
        int32_t y2 = (x0 * sinB + y1 * cosB) >> 7;
        px_line(gx, gy, gx + x2, gy + y2, tab_pal ? RGB565(0xFF, 0xFF, 0xFF) : acols[a]);
    }
    px_set(gx, gy, RGB565(0xFF, 0xFF, 0xFF));

    snprintf(fl, fl_sz, "DNT");
    snprintf(fr, fr_sz, "%uW", (unsigned)ctx->wpm);
    *fcol = 0x38BDF8U;
    *bcol = 0x1E3A8AU;
}

/* ============================================================================
 * Theme 20: 3D WARP STARSHIP — Hyperspace Radial Starfield + NCC Starship
 * ============================================================================ */
static void draw_theme_warp(const struct sofle_art_ctx *ctx, char *fl, size_t fl_sz, char *fr,
                            size_t fr_sz, uint32_t *fcol, uint32_t *bcol) {
    fb_w = STAGE_W;
    fb_clip_h = STAGE_H;

    bool spc_def = fx_is(ctx, SOFLE_ART_FX_SPACE);
    bool ent_w99 = fx_is(ctx, SOFLE_ART_FX_ENTER);
    bool shf_nac = mod_shift(ctx);
    bool bsp_shk = fx_recoil(ctx);

    int32_t f = (int32_t)ctx->frame;
    px_clear(RGB565(0x03, 0x05, 0x0E), STAGE_H);
    px_glow_disc(75, 41, ent_w99 ? 36 : 24,
                 ent_w99 ? RGB565(0xBA, 0xE6, 0xFD) : RGB565(0x1D, 0x4E, 0xD8),
                 ent_w99 ? MIN(7, fx_env(ctx) / 2 + 2) : 2);

    /* 44 Radial Hyperspace Warp Star Streaks exploding from vanishing center (75, 41) */
    int32_t warp_spd = 2 + (int32_t)(ctx->wpm / 22U) + (ctx->caps_on ? 3 : 0) +
                       (shf_nac ? 3 : 0) + (ent_w99 ? 5 : 0);
    for (int i = 0; i < 44; i++) {
        int32_t a = (i * 19 + 3) & 63;
        int32_t age = (int32_t)((ctx->frame * (uint32_t)warp_spd + (uint32_t)i * 7U) % 40U);
        int32_t r0 = 3 + (age * age) / 24;
        int32_t r1 = r0 + 2 + (age * warp_spd) / 10;
        int32_t dx = egg_cos64(a);
        int32_t dy = egg_sin64(a);
        int32_t x0 = 75 + (dx * r0) / 127;
        int32_t y0 = 41 + (dy * r0 * 65) / (127 * 100);
        int32_t x1 = 75 + (dx * r1) / 127;
        int32_t y1 = 41 + (dy * r1 * 65) / (127 * 100);
        uint16_t sc = (age > 24) ? RGB565(0xFF, 0xFF, 0xFF)
                      : (i % 3 == 0) ? RGB565(0x38, 0xBD, 0xF8)
                      : (i % 3 == 1) ? RGB565(0xA7, 0x8B, 0xFA)
                                     : RGB565(0x93, 0xC5, 0xFD);
        px_line(x0, y0, x1, y1, sc);
    }

    /* Detailed 36x19 Sleek NCC-1701 Starship Silhouette (chase view, subtle banking!) */
    static const char *const ncc_spr[19] = {
        "..............KKKKKKKK..............",
        "...........KKKWWWWWWWWKKK...........",
        ".........KKWWWWWWWWWWWWWWKK.........",
        "........KWWWWWSSWWWWSSWWWWWK........",
        "........KWWWWWWWWCCWWWWWWWWK........",
        ".........KKWWWWWWWWWWWWWWKK.........",
        "...........KKKWWWWWWWWKKK...........",
        "....KKK.......KKWWWWKK.......KKK....",
        "...KCCCK.......KWWWWK.......KCCCK...",
        "..KCCWWCK.....KWWWWWWK.....KCWWCCK..",
        "..KCCWWCK....KWWBBBBWWK....KCWWCCK..",
        "..KCCWWCK...KWWBBAAABWWK...KCWWCCK..",
        "...KSSSKK..KKWWBBAAABWWKK..KKSSSK...",
        "....KSSKKKKWWWWWBBBBWWWWKKKKSSK.....",
        ".....KKKWWKKKKWWWWWWWWKKKKWWKKK.....",
        "........KK....KKWWWWKK....KK........",
        "................KWWK................",
        ".................KK.................",
        "....................................",
    };
    uint16_t nm[128];
    cmap_init(nm);
    nm['K'] = RGB565(0x0B, 0x10, 0x1E);
    nm['W'] = RGB565(0xE2, 0xE8, 0xF0);
    nm['S'] = RGB565(0x94, 0xA3, 0xB8);
    nm['C'] = RGB565(0x38, 0xBD, 0xF8);
    nm['B'] = RGB565(0x25, 0x63, 0xEB);
    nm['A'] = RGB565(0xFB, 0xBF, 0x24);

    int32_t shk = (bsp_shk && ctx->key_fx_prog < 8) ? ((ctx->key_fx_prog & 1) ? 2 : -2) : 0;
    int32_t sx = 57 + (egg_sin64(f * 2) * 3) / 127 + shk;
    int32_t sy = 36 + (egg_cos64(f * 2) * 2) / 127 + (shk / 2);

    /* Blazing cyan warp nacelle plasma wakes (overdrive on SHIFT!) */
    int32_t nac_r = shf_nac ? 11 : 7;
    px_glow_disc(sx + 5, sy + 10, nac_r, RGB565(0x38, 0xBD, 0xF8), shf_nac ? 8 : 6);
    px_glow_disc(sx + 30, sy + 10, nac_r, RGB565(0x38, 0xBD, 0xF8), shf_nac ? 8 : 6);
    px_blend_line(sx + 4, sy + 12, sx - (shf_nac ? 14 : 8), sy + 28, RGB565(0x38, 0xBD, 0xF8), shf_nac ? 8 : 6);
    px_blend_line(sx + 5, sy + 12, sx - (shf_nac ? 11 : 6), sy + 28, RGB565(0xFF, 0xFF, 0xFF), shf_nac ? 7 : 4);
    px_blend_line(sx + 31, sy + 12, sx + (shf_nac ? 49 : 43), sy + 28, RGB565(0x38, 0xBD, 0xF8), shf_nac ? 8 : 6);
    px_blend_line(sx + 30, sy + 12, sx + (shf_nac ? 46 : 41), sy + 28, RGB565(0xFF, 0xFF, 0xFF), shf_nac ? 7 : 4);

    px_blit(sx, sy, ncc_spr, 19, nm, false);

    /* SPACE or CAPS: Translucent front bow deflector shimmer! */
    if (ctx->caps_on || spc_def) {
        int32_t al = spc_def ? MIN(8, fx_env(ctx) / 2 + 3) : 5;
        for (int32_t a = 156; a <= 228; a += 4) {
            int32_t rx = sx + 18 + (cos256(a) * 21) / 127;
            int32_t ry = sy + 9 + (sin256(a) * 16) / 127;
            px_blend(rx, ry, spc_def ? RGB565(0xFE, 0xF0, 0x8A) : RGB565(0x67, 0xE8, 0xF9), al);
            if (spc_def) {
                px_blend(rx, ry - 1, RGB565(0x67, 0xE8, 0xF9), MAX(2, al - 2));
            }
        }
    }
    /* ENTER: WARP 9.9 blinding white hyperspace flash! */
    if (ent_w99 && ctx->key_fx_prog < 10) {
        int32_t env = fx_env(ctx);
        px_sparkle4(sx + 18, sy + 6, 12 + (int32_t)ctx->key_fx_prog, RGB565(0x67, 0xE8, 0xF9), RGB565(0xFF, 0xFF, 0xFF));
        px_blend_line(0, sy + 6, STAGE_W - 1, sy + 6, RGB565(0xFF, 0xFF, 0xFF), MIN(7, env / 2 + 1));
    }
    /* BSPC: Impact shake amber hull sparks! */
    if (bsp_shk && ctx->key_fx_prog < 10) {
        px_sparkle4(sx + 10, sy + 4, 4, RGB565(0xFB, 0xBF, 0x24), RGB565(0xFF, 0xFF, 0xFF));
        px_circle_ring(sx + 18, sy + 9, 17, RGB565(0xFB, 0x92, 0x3C));
    }
    if (fx_is(ctx, SOFLE_ART_FX_TAB)) {
        px_circle_ring(sx + 18, sy + 5, 4 + (int32_t)ctx->key_fx_prog, RGB565(0x34, 0xD3, 0x99));
    }

    uint32_t wf = (ent_w99 || ctx->caps_on || shf_nac) ? 9U : (1U + MIN(8U, ctx->wpm / 12U));
    /* Sleek 5-segment warp-core energy bar in top-left (visual warp speed indicator) */
    uint32_t segs = MIN(5U, (wf + 1U) / 2U);
    for (uint32_t i = 0; i < 5U; i++) {
        uint16_t wc = (i < segs) ? ((ent_w99 || ctx->caps_on) ? RGB565(0xFB, 0xBF, 0x24)
                                                              : RGB565(0x38, 0xBD, 0xF8))
                                 : RGB565(0x1E, 0x29, 0x3B);
        px_rect(4 + (int32_t)i * 6, 4, 4, 3, wc);
    }

    snprintf(fl, fl_sz, "WARP");
    snprintf(fr, fr_sz, "W%u", (unsigned)wf);
    *fcol = 0x38BDF8U;
    *bcol = 0x1E3A8AU;
}

/* ============================================================================
 * Theme 21: RX-0 UNICORN GUNDAM — All 3 UC-0096 Units w/ Independent NT-D Morphs!
 *   Authentic Japanese Super Robot Wars (SRW) 88x66 4-bit indexed pixel art in Flash
 *   (0 B extra RAM!), featuring a continuous 240-frame UC-0096 3-unit storyline:
 *     Unit 01 · RX-0 UNICORN (0..119):
 *       0..13   : uni_spr_sealed (Unicorn Mode, charging NT-D)
 *       14..23  : 2-stage NT-D laser wipe (sealed -> mid -> destroy Red)
 *       24..47  : RX-0 UNICORN (Red NT-D Crimson Psycho-Frame + Newtype sparks)
 *       48..77  : PERFECTIBILITY (Red->Blue morph + Armed Armor XC/DE blue wings)
 *       78..113 : UNICORN DIVINE (Luminous Crystal Body! uni_spr_crystal + crystal
 *                 sparkle glints + Sacred Iridescent Halo + 3 Shield Funnels)
 *       114..119: Clean golden phase wipe transitioning to Unit 02
 *     Unit 02 · RX-0[N] BANSHEE NORN (120..179):
 *       120..133: ban_spr_sealed (Obsidian-Navy Sealed Mode w/ single golden horn)
 *       134..145: 2-stage golden NT-D laser wipe (sealed -> mid -> destroy)
 *       146..179: BANSHEE NORN (Full Destroy Mode w/ molten amber-gold PF + XC)
 *     Unit 03 · RX-0 PHENEX (180..239):
 *       180..193: phx_spr_sealed (Metallic Gold Sealed Unicorn Mode)
 *       194..205: 2-stage electric-blue/gold NT-D laser wipe (sealed -> mid -> destroy)
 *       206..239: RX-0 PHENEX (Full Destroy Mode + Twin Golden Phoenix DE Wings)
 * ============================================================================ */
#include "sofle_unicorn_sprites.h"

static inline uint8_t uni_spr_px(const uint8_t *spr, int32_t lx, int32_t ly) {
    if ((uint32_t)lx >= (uint32_t)UNI_SPR_W || (uint32_t)ly >= (uint32_t)UNI_SPR_H) {
        return 0U;
    }
    uint8_t packed = spr[ly * (UNI_SPR_W / 2) + (lx >> 1)];
    return (lx & 1) ? (packed & 0x0FU) : (packed >> 4);
}

static inline bool uni_col_is_crystal(uint16_t c) {
    /* True ONLY for luminous emerald-mint/cyan crystal tones in RGB565 (excludes white armor) */
    int32_t r = (int32_t)((c >> 11) & 0x1FU);
    int32_t g = (int32_t)((c >> 5) & 0x3FU);
    return (g >= 34) && ((g - r * 2) >= 8);
}

static void px_blit_4bit_split(int32_t ox, int32_t oy, const uint8_t *spr_top,
                               const uint16_t *pal_top, const uint8_t *spr_bot,
                               const uint16_t *pal_bot, int32_t split_row) {
    /* Draws `spr_top` for rows < split_row and `spr_bot` for rows >= split_row */
    for (int32_t y = 0; y < UNI_SPR_H; y++) {
        int32_t dy = oy + y;
        if ((uint32_t)dy >= (uint32_t)fb_clip_h) continue;
        bool use_top = (y < split_row);
        const uint8_t *row_p = (use_top ? spr_top : spr_bot) + y * (UNI_SPR_W / 2);
        const uint16_t *pal = use_top ? pal_top : pal_bot;
        for (int32_t x = 0; x < UNI_SPR_W; x += 2) {
            uint8_t packed = row_p[x >> 1];
            uint8_t c0 = packed >> 4;
            uint8_t c1 = packed & 0x0FU;
            if (c0 != 0U) px_set(ox + x,     dy, pal[c0]);
            if (c1 != 0U) px_set(ox + x + 1, dy, pal[c1]);
        }
    }
}

static void uni_pal_lerp(uint16_t dst[16], const uint16_t a[16], const uint16_t b[16], int32_t t16) {
    int32_t t = CLAMP(t16, 0, 16);
    for (int i = 0; i < 16; i++) {
        dst[i] = rgb565_lerp(a[i], b[i], t, 16);
    }
}

static void draw_unicorn_mini_funnel(int32_t sx, int32_t sy, uint16_t pf_glow, uint16_t pf_core) {
    /* Sleek 9x13 floating Shield Funnel / DE Wing accent */
    const uint16_t wht = RGB565(0xEC, 0xFA, 0xF4);
    const uint16_t out = RGB565(0x0B, 0x16, 0x1E);
    px_rect(sx - 3, sy - 4, 7, 9, wht);
    px_hline(sx - 2, sy - 5, 5, wht);
    px_hline(sx - 1, sy - 6, 3, out);
    px_hline(sx - 2, sy + 5, 5, RGB565(0x9E, 0xCE, 0xC2));
    px_hline(sx - 1, sy + 6, 3, out);
    px_vline(sx - 4, sy - 4, 9, out);
    px_vline(sx + 4, sy - 4, 9, out);
    px_line(sx - 2, sy - 3, sx + 2, sy + 3, pf_glow);
    px_line(sx + 2, sy - 3, sx - 2, sy + 3, pf_glow);
    px_set(sx, sy, pf_core);
}

static void draw_theme_unicorn(const struct sofle_art_ctx *ctx, char *fl, size_t fl_sz, char *fr,
                               size_t fr_sz, uint32_t *fcol, uint32_t *bcol) {
    fb_w = STAGE_W;
    fb_clip_h = STAGE_H;

    int32_t f = (int32_t)ctx->frame;
    int32_t cyc = f % 240;

    bool caps_od  = ctx->caps_on;
    bool shf_bst  = mod_shift(ctx);
    bool spc_ifld = fx_is(ctx, SOFLE_ART_FX_SPACE);
    bool ent_beam = fx_is(ctx, SOFLE_ART_FX_ENTER);
    bool tab_nt   = fx_is(ctx, SOFLE_ART_FX_TAB);
    bool bsp_grd  = fx_recoil(ctx);
    bool caps_pls = fx_is(ctx, SOFLE_ART_FX_CAPS);

    /* CAPS locks NT-D OVERDRIVE: skips sealed pauses across all 3 units! */
    if (caps_od) {
        if (cyc < 14) {
            cyc = 24 + cyc;
        } else if (cyc >= 120 && cyc < 134) {
            cyc = 146 + (cyc - 120);
        } else if (cyc >= 180 && cyc < 194) {
            cyc = 206 + (cyc - 180);
        }
    }

    const uint8_t *spr_top = uni_spr_destroy;
    const uint8_t *spr_bot = uni_spr_destroy;
    uint16_t pal_top_buf[16], pal_bot_buf[16];
    const uint16_t *pal_top = uni_pal_red;
    const uint16_t *pal_bot = uni_pal_red;
    int32_t split_row = UNI_SPR_H; /* Default: draw 100% spr_top */
    int32_t scan_y = -1;

    uint16_t c_bg0 = RGB565(0x09, 0x05, 0x0D);
    uint16_t c_bg1 = RGB565(0x1B, 0x09, 0x17);
    uint16_t c_pf_glow = RGB565(0xFF, 0x2A, 0x52);
    uint16_t c_pf_core = RGB565(0xFF, 0xE4, 0xE8);
    uint16_t c_pf_deep = RGB565(0xBE, 0x12, 0x3C);
    uint32_t hex_foot = 0xFB7185U, hex_bdr = 0x881337U;
    int32_t ntd_pct = 100;
    uint8_t unit_idx = 0U;
    /* fx_mode: -1/-2/-3 = Sealed U1/U2/U3; 0=Red, 1=PerfectBlue, 2=DivineCrystal, 3=Banshee, 4=Phenex */
    int32_t fx_mode = 0;

    if (cyc < 14) {
        /* 0..13: Unit 01 Sealed Unicorn Mode (charging NT-D) */
        spr_top = uni_spr_sealed; pal_top = uni_pal_sealed;
        c_bg0 = RGB565(0x05, 0x08, 0x14); c_bg1 = RGB565(0x10, 0x16, 0x28);
        c_pf_glow = RGB565(0xFB, 0x71, 0x85); c_pf_core = RGB565(0xFF, 0xE4, 0xE8);
        c_pf_deep = RGB565(0x64, 0x74, 0x8B);
        ntd_pct = (cyc * 30) / 13;
        fx_mode = -1;
    } else if (cyc < 19) {
        /* 14..18: Unit 01 NT-D Stage 1 Wipe (uni_spr_sealed -> uni_spr_mid) */
        int32_t t = cyc - 14; /* 0..4 */
        split_row = 10 + (t * 52) / 4;
        scan_y = 10 + split_row;
        spr_top = uni_spr_mid;    pal_top = uni_pal_mid;
        spr_bot = uni_spr_sealed; pal_bot = uni_pal_sealed;
        ntd_pct = 35 + t * 10;
        fx_mode = 0;
    } else if (cyc < 24) {
        /* 19..23: Unit 01 NT-D Stage 2 Wipe (uni_spr_mid -> uni_spr_destroy Red) */
        int32_t t = cyc - 19; /* 0..4 */
        split_row = 10 + (t * 52) / 4;
        scan_y = 10 + split_row;
        spr_top = uni_spr_destroy; pal_top = uni_pal_red;
        spr_bot = uni_spr_mid;     pal_bot = uni_pal_mid;
        ntd_pct = 80 + t * 5;
        fx_mode = 0;
    } else if (cyc < 48) {
        /* 24..47: RX-0 UNICORN — Crimson Red NT-D Destroy Mode */
        spr_top = uni_spr_destroy; pal_top = uni_pal_red;
        fx_mode = 0;
    } else if (cyc < 78) {
        /* 48..77: PERFECTIBILITY — Smooth Red->Electric Blue + Armed Armor XC/DE Wings! */
        int32_t lt = CLAMP((cyc - 48) * 2, 0, 16);
        uni_pal_lerp(pal_top_buf, uni_pal_red, uni_pal_blue, lt);
        spr_top = uni_spr_destroy; pal_top = pal_top_buf;
        c_bg0 = RGB565(0x04, 0x08, 0x18); c_bg1 = RGB565(0x0B, 0x1A, 0x3C);
        c_pf_glow = rgb565_lerp(RGB565(0xFF, 0x2A, 0x52), RGB565(0x38, 0xBD, 0xF8), lt, 16);
        c_pf_core = RGB565(0xE0, 0xF7, 0xFF); c_pf_deep = RGB565(0x02, 0x84, 0xC7);
        hex_foot = 0x38BDF8U; hex_bdr = 0x1E3A8AU;
        fx_mode = 1;
    } else if (cyc < 114) {
        /* 78..113: UNICORN DIVINE — Luminous Crystal Awakened! (uni_spr_crystal + Halo + Funnels) */
        c_bg0 = RGB565(0x03, 0x0F, 0x11); c_bg1 = RGB565(0x08, 0x2A, 0x26);
        c_pf_glow = RGB565(0x34, 0xD3, 0x99);
        c_pf_core = RGB565(0xEC, 0xFD, 0xF5); c_pf_deep = RGB565(0x05, 0x96, 0x69);
        hex_foot = 0x34D399U; hex_bdr = 0x065F46U;
        if (cyc < 84) {
            int32_t t = cyc - 78; /* 0..5 smooth bloom scanline transition into uni_spr_crystal */
            split_row = 8 + (t * 54) / 5;
            scan_y = 10 + split_row;
            uni_pal_lerp(pal_bot_buf, uni_pal_blue, uni_pal_green, CLAMP(t * 3 + 1, 0, 16));
            spr_top = uni_spr_crystal; pal_top = uni_pal_crystal;
            spr_bot = uni_spr_destroy; pal_bot = pal_bot_buf;
            c_pf_glow = rgb565_lerp(RGB565(0x38, 0xBD, 0xF8), RGB565(0x34, 0xD3, 0x99), t + 1, 6);
        } else {
            spr_top = uni_spr_crystal; pal_top = uni_pal_crystal;
        }
        fx_mode = 2;
    } else if (cyc < 120) {
        /* 114..119: Clean golden phase wipe transitioning from Unit 01 Divine -> Unit 02 Sealed! */
        int32_t t = cyc - 114; /* 0..5 */
        split_row = 8 + (t * 54) / 5;
        scan_y = 10 + split_row;
        spr_top = ban_spr_sealed;  pal_top = ban_pal_sealed;
        spr_bot = uni_spr_crystal; pal_bot = uni_pal_crystal;
        c_bg0 = rgb565_lerp(RGB565(0x03, 0x0F, 0x11), RGB565(0x07, 0x06, 0x12), t, 5);
        c_bg1 = rgb565_lerp(RGB565(0x08, 0x2A, 0x26), RGB565(0x18, 0x13, 0x22), t, 5);
        c_pf_glow = RGB565(0xFB, 0xBF, 0x24); c_pf_core = RGB565(0xFE, 0xF9, 0xC3);
        c_pf_deep = RGB565(0xB4, 0x53, 0x09);
        hex_foot = 0xFBBF24U; hex_bdr = 0x92400EU;
        ntd_pct = CLAMP(100 - t * 18, 10, 100);
        unit_idx = 1U;
        fx_mode = -2;
    } else if (cyc < 134) {
        /* 120..133: Unit 02 RX-0[N] BANSHEE NORN — Sealed Unicorn Mode w/ single golden horn! */
        spr_top = ban_spr_sealed; pal_top = ban_pal_sealed;
        c_bg0 = RGB565(0x07, 0x06, 0x12); c_bg1 = RGB565(0x18, 0x13, 0x22);
        c_pf_glow = RGB565(0xFB, 0xBF, 0x24); c_pf_core = RGB565(0xFE, 0xF9, 0xC3);
        c_pf_deep = RGB565(0x78, 0x35, 0x0F);
        hex_foot = 0xFBBF24U; hex_bdr = 0x78350FU;
        ntd_pct = ((cyc - 120) * 30) / 13;
        unit_idx = 1U;
        fx_mode = -2;
    } else if (cyc < 140) {
        /* 134..139: Unit 02 Golden NT-D Stage 1 Wipe (ban_spr_sealed -> ban_spr_mid) */
        int32_t t = cyc - 134; /* 0..5 */
        split_row = 8 + (t * 54) / 5;
        scan_y = 10 + split_row;
        spr_top = ban_spr_mid;    pal_top = ban_pal_mid;
        spr_bot = ban_spr_sealed; pal_bot = ban_pal_sealed;
        c_bg0 = RGB565(0x08, 0x06, 0x12); c_bg1 = RGB565(0x20, 0x15, 0x22);
        c_pf_glow = RGB565(0xFB, 0xBF, 0x24); c_pf_core = RGB565(0xFE, 0xF9, 0xC3);
        c_pf_deep = RGB565(0xD9, 0x77, 0x06);
        hex_foot = 0xFBBF24U; hex_bdr = 0x92400EU;
        ntd_pct = 35 + t * 8;
        unit_idx = 1U;
        fx_mode = 3;
    } else if (cyc < 146) {
        /* 140..145: Unit 02 Golden NT-D Stage 2 Wipe (ban_spr_mid -> ban_spr_destroy) */
        int32_t t = cyc - 140; /* 0..5 */
        split_row = 8 + (t * 54) / 5;
        scan_y = 10 + split_row;
        spr_top = ban_spr_destroy; pal_top = ban_pal_destroy;
        spr_bot = ban_spr_mid;     pal_bot = ban_pal_mid;
        c_bg0 = RGB565(0x08, 0x06, 0x12); c_bg1 = RGB565(0x22, 0x16, 0x20);
        c_pf_glow = RGB565(0xFB, 0xBF, 0x24); c_pf_core = RGB565(0xFE, 0xF9, 0xC3);
        c_pf_deep = RGB565(0xD9, 0x77, 0x06);
        hex_foot = 0xFBBF24U; hex_bdr = 0x92400EU;
        ntd_pct = 75 + t * 5;
        unit_idx = 1U;
        fx_mode = 3;
    } else if (cyc < 180) {
        /* 146..179: BANSHEE NORN — Full Destroy Mode (Molten Amber-Gold PF + Lion-Mane XC!) */
        spr_top = ban_spr_destroy; pal_top = ban_pal_destroy;
        c_bg0 = RGB565(0x08, 0x06, 0x12); c_bg1 = RGB565(0x24, 0x16, 0x1F);
        c_pf_glow = RGB565(0xFB, 0xBF, 0x24); c_pf_core = RGB565(0xFE, 0xF9, 0xC3);
        c_pf_deep = RGB565(0xD9, 0x77, 0x06);
        hex_foot = 0xFBBF24U; hex_bdr = 0x92400EU;
        unit_idx = 1U;
        fx_mode = 3;
    } else if (cyc < 194) {
        /* 180..193: Unit 03 RX-0 PHENEX — Metallic Gold Sealed Unicorn Mode! */
        spr_top = phx_spr_sealed; pal_top = phx_pal_sealed;
        c_bg0 = RGB565(0x08, 0x07, 0x16); c_bg1 = RGB565(0x1B, 0x17, 0x2E);
        c_pf_glow = RGB565(0x38, 0xBD, 0xF8); c_pf_core = RGB565(0xFE, 0xF9, 0xC3);
        c_pf_deep = RGB565(0xB4, 0x53, 0x09);
        hex_foot = 0xFBBF24U; hex_bdr = 0x1D4ED8U;
        ntd_pct = ((cyc - 180) * 30) / 13;
        unit_idx = 2U;
        fx_mode = -3;
    } else if (cyc < 200) {
        /* 194..199: Unit 03 Electric-Blue/Gold NT-D Stage 1 Wipe (phx_spr_sealed -> phx_spr_mid) */
        int32_t t = cyc - 194; /* 0..5 */
        split_row = 8 + (t * 54) / 5;
        scan_y = 10 + split_row;
        spr_top = phx_spr_mid;    pal_top = phx_pal_mid;
        spr_bot = phx_spr_sealed; pal_bot = phx_pal_sealed;
        c_bg0 = RGB565(0x08, 0x07, 0x16); c_bg1 = RGB565(0x1E, 0x19, 0x34);
        c_pf_glow = RGB565(0x38, 0xBD, 0xF8); c_pf_core = RGB565(0xFE, 0xF9, 0xC3);
        c_pf_deep = RGB565(0xD9, 0x77, 0x06);
        hex_foot = 0xFBBF24U; hex_bdr = 0x1D4ED8U;
        ntd_pct = 35 + t * 8;
        unit_idx = 2U;
        fx_mode = 4;
    } else if (cyc < 206) {
        /* 200..205: Unit 03 Electric-Blue/Gold NT-D Stage 2 Wipe (phx_spr_mid -> phx_spr_destroy) */
        int32_t t = cyc - 200; /* 0..5 */
        split_row = 8 + (t * 54) / 5;
        scan_y = 10 + split_row;
        spr_top = phx_spr_destroy; pal_top = phx_pal_destroy;
        spr_bot = phx_spr_mid;     pal_bot = phx_pal_mid;
        c_bg0 = RGB565(0x08, 0x07, 0x16); c_bg1 = RGB565(0x1E, 0x19, 0x36);
        c_pf_glow = RGB565(0x38, 0xBD, 0xF8); c_pf_core = RGB565(0xFE, 0xF9, 0xC3);
        c_pf_deep = RGB565(0xD9, 0x77, 0x06);
        hex_foot = 0xFBBF24U; hex_bdr = 0x1D4ED8U;
        ntd_pct = 75 + t * 5;
        unit_idx = 2U;
        fx_mode = 4;
    } else {
        /* 206..239: RX-0 PHENEX — Full Destroy Mode (Gold + Cyan-Blue PF + Twin Phoenix DE Wings!) */
        spr_top = phx_spr_destroy; pal_top = phx_pal_destroy;
        c_bg0 = RGB565(0x07, 0x07, 0x17); c_bg1 = RGB565(0x1E, 0x19, 0x36);
        c_pf_glow = RGB565(0x38, 0xBD, 0xF8); c_pf_core = RGB565(0xFE, 0xF9, 0xC3);
        c_pf_deep = RGB565(0xD9, 0x77, 0x06);
        hex_foot = 0xFBBF24U; hex_bdr = 0x1D4ED8U;
        unit_idx = 2U;
        fx_mode = 4;
    }

    /* Subtle Psycho-Frame breathing luminance pulse (and SHIFT Psycho-Boost supercharge!) */
    if (spr_top == uni_spr_destroy && pal_top != pal_top_buf) {
        memcpy(pal_top_buf, pal_top, sizeof(pal_top_buf));
        pal_top = pal_top_buf;
    }
    if (spr_top == uni_spr_destroy &&
        ((f & 6) == 2 || ctx->left_hit || ctx->right_hit || shf_bst || caps_od)) {
        int32_t boost_n = (shf_bst || caps_od) ? 3 : 2;
        pal_top_buf[12] = rgb565_lerp(pal_top_buf[12], pal_top_buf[13], boost_n, 4);
        pal_top_buf[13] = rgb565_lerp(pal_top_buf[13], pal_top_buf[14], boost_n, 4);
        if (shf_bst || caps_od) {
            pal_top_buf[14] = rgb565_lerp(pal_top_buf[14], RGB565(0xFF, 0xFF, 0xFF), 2, 4);
        }
    }

    /* 1. Deep UC Space / Hangar Backdrop + Radiant Psycho-Field Aura */
    px_vgrad_band(0, 76, c_bg0, c_bg1);
    for (int i = 0; i < 20; i++) {
        int32_t sx = (i * 43 + 11) % 146 + 2;
        int32_t sy = 11 + (i * 19) % 62;
        px_set(sx, sy, (i % 3 == 0) ? c_pf_deep : RGB565(0x47, 0x55, 0x69));
    }
    px_hline(26, 44, 98, RGB565(0x14, 0x1A, 0x2A));
    px_vline(75, 12, 62, RGB565(0x14, 0x1A, 0x2A));

    int32_t cx = 75;
    int32_t bob = (sin256(f * 5) * 1) / 127; /* Gentle zero-G space float (-1..+1 px) */
    int32_t recoil_dx = (bsp_grd && ctx->key_fx_prog < 8)
                            ? ((ctx->key_fx_prog & 1) ? 2 : -2)
                            : 0;
    int32_t spr_x = cx - (UNI_SPR_W / 2) + recoil_dx; /* 31..118, clean HUD clearance! */
    int32_t spr_y = 10 + bob;

    /* SHIFT: PSYCHO-BOOST / THRUST radial speed streaks & supercharged core aura! */
    if (shf_bst) {
        for (int s = 0; s < 16; s++) {
            int32_t a = (s * 16 + f * 3) & 255;
            int32_t r0 = 24 + ((f * 3 + s * 5) % 10);
            int32_t r1 = r0 + 14;
            px_blend_line(cx + (cos256(a) * r0) / 127, 42 + bob + (sin256(a) * r0 * 65) / 12700,
                          cx + (cos256(a) * r1) / 127, 42 + bob + (sin256(a) * r1 * 65) / 12700,
                          (s & 1) ? c_pf_core : c_pf_glow, 6);
        }
        px_glow_disc(cx, 44 + bob, 36, c_pf_glow, 5);
    }

    /* CAPS: Blazing NT-D OVERDRIVE aura + outer pulse ring! */
    if (caps_od) {
        px_glow_disc(cx, 44 + bob, 38, c_pf_glow, 5);
        px_circle_ring(cx, 42 + bob, 31 + (int32_t)((f / 2) & 3), c_pf_glow);
        if (caps_pls) {
            px_circle_ring(cx, 42 + bob, 16 + (int32_t)ctx->key_fx_prog * 2, c_pf_core);
        }
    } else if (fx_mode >= 0) {
        px_glow_disc(cx, 44 + bob, 32, c_pf_glow, 3);
    } else {
        /* Sealed mode subtle NT-D charge build ring */
        int32_t chg_r = 14 + (ntd_pct / 2);
        px_circle_ring(cx, 43 + bob, chg_r, c_pf_deep);
        if ((cyc >= 180 && cyc <= 183) || (cyc <= 2)) {
            px_circle_ring(cx, 42 + bob, 26 + (cyc & 3) * 3, c_pf_glow);
        }
    }

    if (scan_y >= 0) {
        /* Newtype ignition shockwave ring behind bust during stage transitions */
        px_circle_ring(cx, 42 + bob, 22 + ((scan_y - 10) / 3), c_pf_glow);
        if (fx_mode == 2) {
            px_glow_disc(cx, 42 + bob, 35, RGB565(0x34, 0xD3, 0x99), 5);
        }
    }

    /* TAB: Iconic 4-point NEWTYPE FLASH behind the Gundam head! */
    if (tab_nt) {
        int32_t env = fx_env(ctx);
        int32_t nty = 23 + bob;
        int32_t hr = 22 + (env * 2);
        int32_t vr = 10 + env;
        uint16_t nt_c = RGB565(0xFE, 0xF0, 0x8A);
        px_glow_disc(cx, nty, 12 + env / 2, nt_c, MIN(7, env / 2 + 2));
        px_blend_line(cx - hr, nty - 1, cx + hr, nty - 1, c_pf_glow, MIN(6, env / 2 + 1));
        px_blend_line(cx - hr, nty + 1, cx + hr, nty + 1, c_pf_glow, MIN(6, env / 2 + 1));
        px_blend_line(cx - hr, nty, cx + hr, nty, RGB565(0xFF, 0xFF, 0xFF), MIN(8, env / 2 + 3));
        px_blend_line(cx, nty - vr, cx, nty + vr, RGB565(0xFF, 0xFF, 0xFF), MIN(8, env / 2 + 3));
        px_blend_line(cx - 8, nty - 6, cx + 8, nty + 6, nt_c, MIN(6, env / 2 + 1));
        px_blend_line(cx + 8, nty - 6, cx - 8, nty + 6, nt_c, MIN(6, env / 2 + 1));
    }

    /* 2. Variant Micro-Accessory Back-Layer Effects (Behind SRW Sprite!) */
    if (fx_mode == 1) {
        /* PERFECTIBILITY (Blue): Glowing Armed Armor XC/DE Blue Wings & Sweeping Feather Tails! */
        for (int side = -1; side <= 1; side += 2) {
            int32_t wx = cx + side * 41;
            int32_t wy = 30 + bob;
            int32_t sw = (sin256(f * 4 + side * 24) * 2) / 127;
            /* Upper Armed Armor XC/DE luminous blue wing-blades */
            px_blend_line(cx + side * 22, 39 + bob, wx + side * 2, wy - 12 + sw, RGB565(0x38, 0xBD, 0xF8), 7);
            px_blend_line(cx + side * 24, 41 + bob, wx + side * 6, wy - 7 + sw, RGB565(0xBA, 0xE6, 0xFD), 6);
            px_blend_line(cx + side * 24, 43 + bob, wx + side * 4, wy - 2 + sw, RGB565(0x02, 0x84, 0xC7), 5);
            /* Sweeping feather stabilizer tails trailing downward behind shoulders */
            px_blend_line(wx, wy + 2, CLAMP(wx + side * 11, 22, 128), 58 + sw, RGB565(0x38, 0xBD, 0xF8), 6);
            px_blend_line(wx - side * 2, wy + 6, CLAMP(wx + side * 7, 22, 128), 63 + sw, RGB565(0x67, 0xE8, 0xF9), 5);
            px_blend_line(wx - side * 4, wy + 10, CLAMP(wx + side * 3, 22, 128), 66, RGB565(0x02, 0x84, 0xC7), 4);
            draw_unicorn_mini_funnel(wx, wy, RGB565(0x38, 0xBD, 0xF8), RGB565(0xE0, 0xF7, 0xFF));
        }
    } else if (fx_mode == 2) {
        /* UNICORN DIVINE (Luminous Crystal Awakened!): Rotating Sacred Iridescent Halo + God-Rays! */
        for (int32_t a = 0; a < 256; a += 3) {
            int32_t x1 = cx + (cos256(a) * 29) / 127;
            int32_t y1 = 40 + bob + (sin256(a) * 29) / 127;
            int32_t x2 = cx + (cos256(a) * 34) / 127;
            int32_t y2 = 40 + bob + (sin256(a) * 34) / 127;
            int32_t ph = (a + f * 6) & 255;
            uint16_t hc = (ph < 85) ? RGB565(0x34, 0xD3, 0x99)
                          : (ph < 170) ? RGB565(0x67, 0xE8, 0xF9)
                                       : RGB565(0xFE, 0xF0, 0x8A);
            px_blend(x1, y1, hc, 7);
            px_blend(x2, y2, c_pf_core, 4);
        }
        for (int r = 0; r < 8; r++) {
            int32_t a = (r * 32 + f * 2) & 255;
            px_blend_line(cx + (cos256(a) * 30) / 127, 40 + bob + (sin256(a) * 30) / 127,
                          cx + (cos256(a) * 39) / 127, 40 + bob + (sin256(a) * 39) / 127,
                          RGB565(0xA7, 0xF3, 0xD0), 4);
        }
    } else if (fx_mode == 3) {
        /* BANSHEE NORN: Golden Lion-Mane XC dorsal energy flare behind dark obsidian shoulders! */
        for (int side = -1; side <= 1; side += 2) {
            px_blend_line(cx + side * 18, 36 + bob, cx + side * 38, 22 + bob, RGB565(0xFB, 0xBF, 0x24), 5);
            px_blend_line(cx + side * 20, 40 + bob, cx + side * 42, 30 + bob, RGB565(0xF5, 0x9E, 0x0B), 4);
            px_blend_line(cx + side * 20, 44 + bob, cx + side * 39, 48 + bob, RGB565(0xD9, 0x77, 0x06), 4);
        }
    } else if (fx_mode == 4) {
        /* RX-0 PHENEX: Twin Golden Phoenix Armed Armor DE Wings & Flowing Golden-Cyan Tail Plumes! */
        for (int side = -1; side <= 1; side += 2) {
            int32_t sw = (sin256(f * 5 + side * 32) * 3) / 127;
            int32_t wx = cx + side * 43;
            int32_t wy = 28 + bob + sw;
            /* Upper golden phoenix wing plumes */
            px_blend_line(cx + side * 22, 38 + bob, wx + side * 3, wy - 12, RGB565(0xFE, 0xF0, 0x8A), 7);
            px_blend_line(cx + side * 24, 40 + bob, wx + side * 6, wy - 6, RGB565(0xFB, 0xBF, 0x24), 6);
            px_blend_line(cx + side * 24, 42 + bob, wx + side * 3, wy, RGB565(0x38, 0xBD, 0xF8), 6);
            /* Sweeping golden-cyan phoenix stabilizer tail streams */
            px_blend_line(wx, wy + 2, CLAMP(wx + side * 10, 22, 128), 59 + sw, RGB565(0xFB, 0xBF, 0x24), 6);
            px_blend_line(wx - side * 2, wy + 5, CLAMP(wx + side * 6, 22, 128), 65 + sw, RGB565(0x38, 0xBD, 0xF8), 5);
            px_blend_line(wx - side * 4, wy + 9, CLAMP(wx + side * 2, 22, 128), 68, RGB565(0xFE, 0xF0, 0x8A), 4);
        }
    }

    /* 3. BLIT REAL 88x66 SRW PIXEL-ART MECHA SPRITE (with live NT-D scanline split!) */
    px_blit_4bit_split(spr_x, spr_y, spr_top, pal_top, spr_bot, pal_bot, split_row);

    /* 4. Foreground Variant VFX: Crystal Sparkle Glints, 3 Shield Funnels, Unit Particles! */
    if (fx_mode == 2) {
        /* Shimmering animated crystalline sparkle glints directly over uni_spr_crystal clusters! */
        static const uint8_t cry_anchors[10][2] = {
            {17, 25}, {70, 25}, /* Left & right erupting shoulder crystals */
            {23, 33}, {64, 33}, /* Inner shoulder & clavicle crystal ridges */
            {34, 38}, {53, 38}, /* Chest vent crystal clusters */
            {39, 26}, {48, 26}, /* Collar emerald crystal flares */
            {15, 49}, {72, 49}, /* Forearm crystal spires */
        };
        for (int k = 0; k < 10; k++) {
            int32_t phase = (f + k * 5) % 14;
            if (phase >= 6) continue;
            int32_t ax = (int32_t)cry_anchors[k][0];
            int32_t ay = (int32_t)cry_anchors[k][1];
            /* Snap glint onto nearest actual luminous emerald-mint crystal pixel in uni_spr_crystal */
            int32_t bx = -1, by = -1;
            for (int32_t dy = -4; dy <= 4 && bx < 0; dy += 2) {
                for (int32_t dx = -4; dx <= 4; dx += 2) {
                    uint8_t ci = uni_spr_px(uni_spr_crystal, ax + dx, ay + dy);
                    if (ci != 0U && uni_col_is_crystal(uni_pal_crystal[ci])) {
                        bx = ax + dx;
                        by = ay + dy;
                        break;
                    }
                }
            }
            if (bx >= 0 && (by < split_row)) {
                int32_t gr = (phase == 2 || phase == 3) ? 3 : 2;
                px_sparkle4(spr_x + bx, spr_y + by, gr, RGB565(0x67, 0xE8, 0xF9), RGB565(0xFF, 0xFF, 0xFF));
            }
        }

        /* 3 Orbiting Emerald Shield Funnels w/ Psycho-Field tether beams */
        static const int16_t f_pos[3][2] = {{-45, -8}, {45, -8}, {-44, 10}};
        for (int s = 0; s < 3; s++) {
            int32_t fx = cx + f_pos[s][0] + (sin256(f * 5 + s * 80) * 2) / 127;
            int32_t fy = 38 + f_pos[s][1] + (cos256(f * 5 + s * 80) * 2) / 127;
            px_blend_line(cx + (f_pos[s][0] > 0 ? 22 : -22), 42 + bob, fx, fy, c_pf_glow, 3);
            draw_unicorn_mini_funnel(fx, fy, c_pf_glow, c_pf_core);
        }
    }

    if (fx_mode == 3) {
        /* Banshee Norn: Swirling golden molten sparks orbiting & rising */
        for (int p = 0; p < 14; p++) {
            int32_t a = (p * 19 + f * 6) & 255;
            int32_t rr = 22 + (p % 4) * 6;
            int32_t pxp = cx + (cos256(a) * rr) / 127;
            int32_t pyp = 72 - ((f * 3 + p * 9) % 58);
            px_blend(pxp, pyp, (p & 1) ? RGB565(0xFE, 0xF9, 0xC3) : RGB565(0xFB, 0xBF, 0x24), 7);
        }
    } else if (fx_mode >= 0) {
        /* Rising luminous Newtype / Phoenix golden-cyan particles */
        for (int p = 0; p < 14; p++) {
            int32_t pxp = 26 + ((p * 23 + f * 2) % 98);
            int32_t pyp = 73 - ((f * 3 + p * 11) % 58);
            uint16_t sp_c = (fx_mode == 4)
                                ? ((p % 3 == 0) ? RGB565(0xFE, 0xF0, 0x8A)
                                                : ((p % 3 == 1) ? RGB565(0x38, 0xBD, 0xF8)
                                                                : RGB565(0xFF, 0xFF, 0xFF)))
                                : ((p & 1) ? c_pf_core : c_pf_glow);
            px_blend(pxp, pyp, sp_c, 6);
            if (fx_mode == 4 && (p % 4 == 0)) {
                px_blend(pxp, pyp + 2, RGB565(0xFB, 0xBF, 0x24), 4);
            }
        }
    }

    /* Blazing Horizontal NT-D Laser Wipe Beam during sprite transitions */
    if (scan_y >= 10 && scan_y < STAGE_H) {
        px_blend_line(24, scan_y - 1, 126, scan_y - 1, c_pf_glow, 6);
        px_blend_line(24, scan_y,     126, scan_y,     c_pf_core, 8);
        px_blend_line(24, scan_y + 1, 126, scan_y + 1, c_pf_glow, 6);
    }

    /* Interactive Gundam Foreground Key-Pulse VFX (SPACE / ENTER / BSPC-ESC)! */
    if (spc_ifld) {
        /* SPACE: Crisp translucent glowing hexagonal/octagonal I-FIELD HEX BARRIER! */
        int32_t env = fx_env(ctx);
        int32_t hr = 18 + (int32_t)ctx->key_fx_prog + (int32_t)(ctx->key_fx_prog / 2);
        int32_t al = MIN(8, env / 2 + 2);
        px_poly_ring(cx, 42 + bob, hr + 3, ((hr + 3) * 82) / 100, 6, f * 3, c_pf_glow, al);
        px_poly_ring(cx, 42 + bob, hr - 1, ((hr - 1) * 82) / 100, 6, f * 3 + 21, c_pf_core, MAX(3, al - 1));
        px_poly_ring(cx, 42 + bob, hr - 5, ((hr - 5) * 82) / 100, 8, -f * 2, c_pf_glow, MAX(2, al - 3));
        for (int v = 0; v < 6; v++) {
            int32_t a = (f * 3 + (v * 256) / 6) & 255;
            int32_t vx = cx + (cos256(a) * (hr + 3)) / 127;
            int32_t vy = 42 + bob + (sin256(a) * (((hr + 3) * 82) / 100)) / 127;
            px_sparkle4(vx, vy, 2, c_pf_glow, RGB565(0xFF, 0xFF, 0xFF));
        }
    }
    if (ent_beam) {
        /* ENTER: Blinding BEAM MAGNUM plasma flash + twin NT-D shockwave rings (clean HUD margin!) */
        int32_t env = fx_env(ctx);
        int32_t by = 40 + bob;
        int32_t half_w = 48 + (env / 2); /* Stays cleanly inside x=24..126 away from HUD pips! */
        int32_t x0 = MAX(24, cx - half_w);
        int32_t x1 = MIN(125, cx + half_w);
        px_blend_line(x0 + 4, by - 3, x1 - 4, by - 3, c_pf_glow, MIN(4, env / 3 + 1));
        px_blend_line(x0 + 4, by + 3, x1 - 4, by + 3, c_pf_glow, MIN(4, env / 3 + 1));
        px_blend_line(x0 + 2, by - 2, x1 - 2, by - 2, c_pf_glow, MIN(6, env / 2 + 1));
        px_blend_line(x0 + 2, by + 2, x1 - 2, by + 2, c_pf_glow, MIN(6, env / 2 + 1));
        px_blend_line(x0,     by - 1, x1,     by - 1, c_pf_core, MIN(7, env / 2 + 2));
        px_blend_line(x0,     by + 1, x1,     by + 1, c_pf_core, MIN(7, env / 2 + 2));
        px_blend_line(x0,     by,     x1,     by,     RGB565(0xFF, 0xFF, 0xFF), MIN(8, env / 2 + 3));
        int32_t r1 = 10 + (int32_t)ctx->key_fx_prog * 2;
        px_circle_ring(cx, by, MIN(36, r1), c_pf_core);
        if (r1 > 6) px_circle_ring(cx, by, MIN(34, r1 - 5), c_pf_glow);
        px_glow_disc(cx, by, 10 + env / 2, c_pf_core, MIN(6, env / 2 + 1));
    }
    if (bsp_grd && ctx->key_fx_prog < 12) {
        /* BSPC / ESC: Protective dual-flank amber SHIELD GUARD energy arcs + impact sparks! */
        int32_t al = MIN(8, fx_env(ctx) / 2 + 2);
        for (int32_t a = -42; a <= 42; a += 4) {
            int32_t rx_r = cx + (cos256(a) * 35) / 127;
            int32_t ry_r = 42 + bob + (sin256(a) * 26) / 127;
            px_blend(rx_r, ry_r, RGB565(0xFB, 0xBF, 0x24), al);
            px_blend(rx_r - 1, ry_r, RGB565(0xFE, 0xF0, 0x8A), MAX(2, al - 2));
            int32_t rx_l = cx - (cos256(a) * 35) / 127;
            px_blend(rx_l, ry_r, RGB565(0xFB, 0xBF, 0x24), al);
            px_blend(rx_l + 1, ry_r, RGB565(0xFE, 0xF0, 0x8A), MAX(2, al - 2));
        }
        px_sparkle4(cx + 34, 38 + bob, 4, RGB565(0xFB, 0xBF, 0x24), RGB565(0xFF, 0xFF, 0xFF));
        px_sparkle4(cx - 34, 45 + bob, 3, RGB565(0xFB, 0xBF, 0x24), RGB565(0xFF, 0xFF, 0xFF));
    }

    /* 5. Clean Visual Cockpit HUD (strictly outside x=31..118 bust zone!) */
    const uint16_t u_cols[3] = {c_pf_glow, RGB565(0xFB, 0xBF, 0x24), RGB565(0x38, 0xBD, 0xF8)};
    for (uint8_t u = 0; u < 3U; u++) {
        px_rect(4 + (int32_t)u * 6, 4, (u == unit_idx) ? 5 : 3, 3,
                (u == unit_idx) ? u_cols[u] : RGB565(0x23, 0x2E, 0x42));
    }
    px_text(131, 4, "NT-D", (fx_mode >= 0 || caps_od) ? c_pf_core : RGB565(0x47, 0x55, 0x69));

    /* Left slim NT-D gauge (x=4..10) + Held Modifier UC Micro-Pips (x=13..20) */
    px_rect_outline(4, 14, 6, 44, RGB565(0x33, 0x41, 0x55));
    int32_t bar_h = ((caps_od ? 100 : ntd_pct) * 40) / 100;
    if (bar_h > 0) {
        px_rect(6, 56 - bar_h, 2, bar_h, c_pf_glow);
        px_hline(6, 56 - bar_h, 2, c_pf_core);
    }

    /* 5 Crisp UC Telemetry Modifier Micro-Pips: S(Shift) C(Ctrl) A(Alt) G(Gui) L(Caps) */
    static const char pip_ch[5] = {'S', 'C', 'A', 'G', 'L'};
    const bool pip_on[5] = {
        (ctx->mods_held & SOFLE_MOD_SHIFT) != 0U,
        (ctx->mods_held & SOFLE_MOD_CTRL) != 0U,
        (ctx->mods_held & SOFLE_MOD_ALT) != 0U,
        (ctx->mods_held & SOFLE_MOD_GUI) != 0U,
        caps_od,
    };
    const uint16_t pip_col[5] = {
        RGB565(0xFB, 0xBF, 0x24), RGB565(0x38, 0xBD, 0xF8), RGB565(0xC0, 0x84, 0xFC),
        RGB565(0x34, 0xD3, 0x99), RGB565(0xFB, 0x71, 0x85),
    };
    const uint16_t pip_off = RGB565(0x23, 0x2E, 0x42);
    for (int p = 0; p < 5; p++) {
        int32_t py = 20 + p * 7;
        px_rect(13, py + 1, 2, 3, pip_on[p] ? pip_col[p] : pip_off);
        px_char3x5(17, py, pip_ch[p], pip_on[p] ? RGB565(0xFF, 0xFF, 0xFF) : pip_off);
    }

    /* Right slim Psycho-Wave HUD (x=127..146) */
    for (int i = 0; i < 4; i++) {
        int32_t bh = 3 + (int32_t)((ctx->wpm / 12U + (uint32_t)(ntd_pct / 8) + (shf_bst ? 6U : 0U) +
                                    (uint32_t)i * 4U + ctx->frame / 2U) % 18U);
        px_rect(127 + i * 5, 57 - bh, 3, bh, (i == 3) ? c_pf_core : c_pf_glow);
    }

    snprintf(fl, fl_sz, "RX0");
    snprintf(fr, fr_sz, "%uW", (unsigned)ctx->wpm);
    *fcol = hex_foot;
    *bcol = hex_bdr;
}

/* ============================================================================
 * Universal Active-Modifier & Special-Key Micro-Badge Overlay (Bottom-Right)
 *   - Rendered ONLY when mods_held != 0 || caps_on || key_fx != SOFLE_ART_FX_NONE
 *   - Zero visual clutter when idle; compact 15x7 translucent pills right-to-left
 * ============================================================================ */

static void draw_key_pill(int32_t rx, int32_t py, const char *lbl, uint16_t col, bool flash) {
    const int32_t pw = 15;
    const int32_t ph = 7;
    int32_t px = rx - pw;
    if (px < 2) return;

    if (flash) {
        px_rect(px, py, pw, ph, col);
        px_rect_outline(px, py, pw, ph, RGB565(0xFF, 0xFF, 0xFF));
        px_text(px + 2, py + 1, lbl, RGB565(0x06, 0x0A, 0x14));
    } else {
        for (int32_t y = py + 1; y < py + ph - 1; y++) {
            for (int32_t x = px + 1; x < px + pw - 1; x++) {
                px_blend(x, y, RGB565(0x05, 0x09, 0x14), 6);
            }
        }
        px_rect_outline(px, py, pw, ph, col);
        px_text(px + 2, py + 1, lbl, RGB565(0xF8, 0xFA, 0xFC));
    }
}

static void draw_theme_key_feedback_overlay(const struct sofle_art_ctx *ctx, uint16_t accent) {
    int32_t rx = STAGE_W - 2;
    const int32_t py = STAGE_H - 8;
    bool drew_cap_fx = false;

    /* 1. Transient special-key pulse pill (rightmost) */
    if (ctx->key_fx != SOFLE_ART_FX_NONE) {
        const char *klbl = NULL;
        uint16_t kcol = accent;
        switch (ctx->key_fx) {
        case SOFLE_ART_FX_SPACE: klbl = "SPC"; kcol = accent; break;
        case SOFLE_ART_FX_ENTER: klbl = "ENT"; kcol = RGB565(0xFB, 0xBF, 0x24); break;
        case SOFLE_ART_FX_TAB:   klbl = "TAB"; kcol = RGB565(0x38, 0xBD, 0xF8); break;
        case SOFLE_ART_FX_CAPS:  klbl = "CAP"; kcol = RGB565(0xFB, 0x71, 0x85); drew_cap_fx = true; break;
        case SOFLE_ART_FX_BSPC:  klbl = "BSP"; kcol = RGB565(0xFB, 0x92, 0x3C); break;
        case SOFLE_ART_FX_ESC:   klbl = "ESC"; kcol = RGB565(0xF4, 0x3F, 0x5E); break;
        default: break;
        }
        if (klbl) {
            draw_key_pill(rx, py, klbl, kcol, ctx->key_fx_prog < 4U);
            rx -= 17;
        }
    }

    /* 2. Active Caps Lock + held modifier pills (right-to-left) */
    if (ctx->caps_on && !drew_cap_fx) {
        draw_key_pill(rx, py, "CAP", RGB565(0xFB, 0x71, 0x85), false);
        rx -= 17;
    }
    if ((ctx->mods_held & SOFLE_MOD_SHIFT) != 0U) {
        draw_key_pill(rx, py, "SHF", RGB565(0xFB, 0xBF, 0x24), false);
        rx -= 17;
    }
    if ((ctx->mods_held & SOFLE_MOD_CTRL) != 0U) {
        draw_key_pill(rx, py, "CTL", RGB565(0x38, 0xBD, 0xF8), false);
        rx -= 17;
    }
    if ((ctx->mods_held & SOFLE_MOD_ALT) != 0U) {
        draw_key_pill(rx, py, "ALT", RGB565(0xC0, 0x84, 0xFC), false);
        rx -= 17;
    }
    if ((ctx->mods_held & SOFLE_MOD_GUI) != 0U) {
        draw_key_pill(rx, py, "GUI", RGB565(0x34, 0xD3, 0x99), false);
        rx -= 17;
    }
}

/* ============================================================================
 * Public Page 1 Theme Dispatcher (22 Full-Color HD Themes!)
 * ============================================================================ */

void sofle_art_render_theme(uint8_t theme, const struct sofle_art_ctx *ctx, char *foot_l,
                            size_t fl_sz, char *foot_r, size_t fr_sz, uint32_t *foot_col_hex,
                            uint32_t *border_hex) {
    uint32_t fcol = 0x38BDF8U;
    uint32_t bcol = 0x303A4AU;

    switch (theme % SOFLE_ART_THEME_COUNT) {
    case SOFLE_ART_MAC84:
        draw_theme_mac84(ctx, foot_l, fl_sz, foot_r, fr_sz, &fcol, &bcol);
        break;
    case SOFLE_ART_HELLO84:
        draw_theme_hello84(ctx, foot_l, fl_sz, foot_r, fr_sz, &fcol, &bcol);
        break;
    case SOFLE_ART_TOASTERS:
        draw_theme_toasters(ctx, foot_l, fl_sz, foot_r, fr_sz, &fcol, &bcol);
        break;
    case SOFLE_ART_BONGO:
        draw_theme_bongo(ctx, foot_l, fl_sz, foot_r, fr_sz, &fcol, &bcol);
        break;
    case SOFLE_ART_LUNA:
        draw_theme_luna(ctx, foot_l, fl_sz, foot_r, fr_sz, &fcol, &bcol);
        break;
    case SOFLE_ART_WALK:
        draw_theme_walk(ctx, foot_l, fl_sz, foot_r, fr_sz, &fcol, &bcol);
        break;
    case SOFLE_ART_EYES:
        draw_theme_eyes(ctx, foot_l, fl_sz, foot_r, fr_sz, &fcol, &bcol);
        break;
    case SOFLE_ART_EQ:
        draw_theme_eq(ctx, foot_l, fl_sz, foot_r, fr_sz, &fcol, &bcol);
        break;
    case SOFLE_ART_MATRIX:
        draw_theme_matrix(ctx, foot_l, fl_sz, foot_r, fr_sz, &fcol, &bcol);
        break;
    case SOFLE_ART_SYNTH:
        draw_theme_synth(ctx, foot_l, fl_sz, foot_r, fr_sz, &fcol, &bcol);
        break;
    case SOFLE_ART_RADAR:
        draw_theme_radar(ctx, foot_l, fl_sz, foot_r, fr_sz, &fcol, &bcol);
        break;
    case SOFLE_ART_AQUARIUM:
        draw_theme_aquarium(ctx, foot_l, fl_sz, foot_r, fr_sz, &fcol, &bcol);
        break;
    case SOFLE_ART_DUEL:
        draw_theme_duel(ctx, foot_l, fl_sz, foot_r, fr_sz, &fcol, &bcol);
        break;
    case SOFLE_ART_STORM:
        draw_theme_storm(ctx, foot_l, fl_sz, foot_r, fr_sz, &fcol, &bcol);
        break;
    case SOFLE_ART_HELIX:
        draw_theme_helix(ctx, foot_l, fl_sz, foot_r, fr_sz, &fcol, &bcol);
        break;
    case SOFLE_ART_CUBE:
        draw_theme_cube(ctx, foot_l, fl_sz, foot_r, fr_sz, &fcol, &bcol);
        break;
    case SOFLE_ART_GLOBE:
        draw_theme_globe(ctx, foot_l, fl_sz, foot_r, fr_sz, &fcol, &bcol);
        break;
    case SOFLE_ART_TERRAIN:
        draw_theme_terrain(ctx, foot_l, fl_sz, foot_r, fr_sz, &fcol, &bcol);
        break;
    case SOFLE_ART_TRENCH:
        draw_theme_trench(ctx, foot_l, fl_sz, foot_r, fr_sz, &fcol, &bcol);
        break;
    case SOFLE_ART_DONUT:
        draw_theme_donut(ctx, foot_l, fl_sz, foot_r, fr_sz, &fcol, &bcol);
        break;
    case SOFLE_ART_WARP:
        draw_theme_warp(ctx, foot_l, fl_sz, foot_r, fr_sz, &fcol, &bcol);
        break;
    case SOFLE_ART_UNICORN:
    default:
        draw_theme_unicorn(ctx, foot_l, fl_sz, foot_r, fr_sz, &fcol, &bcol);
        break;
    }

    if (ctx->mods_held != 0U || ctx->caps_on || ctx->key_fx != SOFLE_ART_FX_NONE) {
        draw_theme_key_feedback_overlay(ctx, hex24_to_rgb565(fcol));
    }

    if (foot_col_hex) *foot_col_hex = fcol;
    if (border_hex) *border_hex = bcol;
}

/* ============================================================================
 * Page 2: Upgraded SOFLE MAP (150x44 @ 2x = 300x88 px)
 *   - 6 staggered columns x 4 individual crisp keycaps per half
 *   - Curved 3-key thumb arcs + circular EC11 encoders
 *   - Twin live 11x26 (22x52 px) vertical miniature OLED windows mirroring
 *     ALL 8 real Sofle OLED themes (`PET/WPM/DASH/LUNA/MTRX/RADR/EYES/WALK`)
 *   - Center Mini-Macintosh 128K RF hub + LED6/USB indicator + OLED:<THEME> pill
 * ============================================================================ */

static void draw_mini_vertical_oled(int32_t ox, int32_t oy, bool is_right, bool connected,
                                    const struct sofle_art_ctx *ctx) {
    const uint16_t c_glass = RGB565(0x04, 0x08, 0x0E);
    const uint16_t c_cyn = RGB565(0x38, 0xBD, 0xF8);
    const uint16_t c_blu = RGB565(0x60, 0xA5, 0xFA);
    const uint16_t c_grn = RGB565(0x34, 0xD3, 0x99);
    const uint16_t c_grnd = RGB565(0x16, 0x65, 0x45);
    const uint16_t c_amb = RGB565(0xFB, 0xBF, 0x24);
    const uint16_t c_org = RGB565(0xFB, 0x92, 0x3C);
    const uint16_t c_pur = RGB565(0xA7, 0x8B, 0xFA);
    const uint16_t c_cor = RGB565(0xFB, 0x71, 0x85);
    const uint16_t c_wht = RGB565(0xF0, 0xF4, 0xF8);

    uint8_t page = is_right ? ctx->kbd_page_r : ctx->kbd_page;
    bool is_3d = (page >= SOFLE_OLED_PAGE_HELIX && page <= SOFLE_OLED_PAGE_GLOBE) ||
                 (page >= SOFLE_OLED_PAGE_MESH && page <= SOFLE_OLED_PAGE_WARP);
    uint16_t bdr = !connected ? c_amb
                   : ctx->easter_egg_active ? (((ctx->frame / 2U) & 1U) ? c_amb : c_cor)
                   : (page == SOFLE_OLED_PAGE_MTRX) ? c_grn
                   : is_3d ? c_pur
                   : (page >= SOFLE_OLED_PAGE_EYES) ? c_blu : c_cyn;
    px_rect(ox, oy, 11, 26, c_glass);
    px_rect_outline(ox, oy, 11, 26, bdr);

    if (!connected) {
        /* Waiting dashed link indicator inside offline OLED */
        for (int i = 0; i < 3; i++) {
            px_hline(ox + 3, oy + 9 + i * 3, 5, ((ctx->frame / 4U) % 3U == (uint32_t)i) ? c_amb : c_grnd);
        }
        return;
    }

    if (ctx->easter_egg_active) {
        /* 7s Dual-Screen Easter Egg celebration burst */
        for (int i = 0; i < 6; i++) {
            int32_t sx = ox + 2 + (int32_t)((ctx->frame * 3U + (uint32_t)i * 5U + (is_right ? 3U : 0U)) % 7U);
            int32_t sy = oy + 3 + (int32_t)((ctx->frame * 2U + (uint32_t)i * 4U) % 19U);
            px_set(sx, sy, (i & 1) ? c_amb : c_cor);
        }
        px_circle_fill(ox + 5, oy + 13, 2, c_wht);
        return;
    }

    switch (page) {
    case SOFLE_OLED_PAGE_EYES: {
        px_hline(ox + 2, oy + 2, 7, is_right ? c_grn : c_blu);
        px_rrect(ox + 2, oy + 7, 7, 11, c_cyn, 2);
        int32_t gx = (ctx->last_half == 0U) ? 0 : 2;
        px_rect(ox + 3 + gx, oy + 10, 3, 5, c_glass);
        px_set(ox + 4 + gx, oy + 11, c_wht);
        px_hline(ox + 2, oy + 22, 7, c_grn);
        break;
    }
    case SOFLE_OLED_PAGE_MTRX: {
        for (int ci = 0; ci < 3; ci++) {
            int32_t mx = ox + 2 + ci * 3;
            int32_t hy = 4 + (int32_t)((ctx->frame + (uint32_t)ci * 7U + (is_right ? 5U : 0U)) % 20U);
            for (int k = 0; k < 5; k++) {
                int32_t yy = oy + hy - k * 3;
                if (yy >= oy + 2 && yy <= oy + 22) {
                    px_rect(mx, yy, 2, 2, (k == 0) ? c_wht : ((k <= 2) ? c_grn : c_grnd));
                }
            }
        }
        break;
    }
    case SOFLE_OLED_PAGE_LUNA: {
        px_hline(ox + 2, oy + 2, 7, c_amb);
        px_hline(ox + 1, oy + 18, 9, c_grn);
        int32_t dx = (int32_t)((ctx->frame / 3U) % 4U);
        px_rect(ox + 2 + (dx & 1), oy + 12, 6, 4, c_org);
        px_rect(ox + 6, oy + 10, 3, 3, c_wht);
        px_hline(ox + 2, oy + 22, 7, c_amb);
        break;
    }
    case SOFLE_OLED_PAGE_WALK: {
        px_set(ox + 8, oy + 4, c_amb);
        px_hline(ox + 1, oy + 19, 9, c_pur);
        px_rect(ox + 2, oy + 14, 5, 4, c_org);
        px_rect(ox + 7, oy + 10, 2, 2, c_amb);
        px_hline(ox + 2, oy + 22, 7, c_pur);
        break;
    }
    case SOFLE_OLED_PAGE_FISH: {
        px_hline(ox + 1, oy + 6, 9, c_cyn);
        int32_t fx = 2 + (int32_t)((ctx->frame / 3U + (is_right ? 2U : 0U)) % 4U);
        px_rect(ox + fx, oy + 12, 4, 3, c_org);
        px_set(ox + 4, oy + 9, c_wht);
        px_hline(ox + 1, oy + 21, 9, c_grn);
        break;
    }
    case SOFLE_OLED_PAGE_DUEL: {
        px_rect(ox + (is_right ? 6 : 2), oy + 10, 3, 5, c_cyn);
        px_hline(ox + 2, oy + 12, 7, ((ctx->frame / 2U) & 1U) ? c_cor : c_amb);
        px_hline(ox + 2, oy + 22, 7, c_cor);
        break;
    }
    case SOFLE_OLED_PAGE_WAVE: {
        for (int wx = 0; wx < 7; wx++) {
            int32_t wy = 13 + (((wx + (int)(ctx->frame / 2U)) & 3) - 2) * 2;
            px_set(ox + 2 + wx, oy + wy, c_grn);
        }
        px_hline(ox + 2, oy + 22, 7, c_grn);
        break;
    }
    case SOFLE_OLED_PAGE_STRM: {
        px_rect(ox + 2, oy + 6, 7, 4, c_wht);
        px_set(ox + 5, oy + 12, c_amb);
        px_set(ox + 4, oy + 14, c_amb);
        px_set(ox + 6, oy + 16, c_amb);
        px_hline(ox + 2, oy + 22, 7, c_blu);
        break;
    }
    case SOFLE_OLED_PAGE_HELIX: {
        for (int hy = 0; hy < 14; hy += 2) {
            int32_t off = (((hy + (int)(ctx->frame / 2U)) & 3) < 2) ? 0 : 4;
            px_set(ox + 3 + off, oy + 6 + hy, c_cyn);
            px_set(ox + 7 - off, oy + 6 + hy, c_pur);
        }
        break;
    }
    case SOFLE_OLED_PAGE_CUBE:
    case SOFLE_OLED_PAGE_DONUT: {
        int32_t sh = (int32_t)((ctx->frame / 3U) & 1U);
        px_rect_outline(ox + 2 + sh, oy + 8, 6, 8, c_pur);
        px_rect_outline(ox + 3 - sh, oy + 10, 6, 8, c_cyn);
        break;
    }
    case SOFLE_OLED_PAGE_GRID:
    case SOFLE_OLED_PAGE_MESH: {
        px_circle_fill(ox + 5, oy + 9, 2, c_org);
        px_hline(ox + 1, oy + 14, 9, c_cor);
        px_hline(ox + 1, oy + 18, 9, c_pur);
        px_hline(ox + 1, oy + 22, 9, c_cyn);
        break;
    }
    case SOFLE_OLED_PAGE_GLOBE: {
        px_circle_fill(ox + 5, oy + 13, 3, c_blu);
        px_hline(ox + 1, oy + 13, 9, c_amb);
        break;
    }
    case SOFLE_OLED_PAGE_TRNCH:
    case SOFLE_OLED_PAGE_WARP: {
        px_rect_outline(ox + 2, oy + 6, 7, 13, c_cyn);
        px_rect_outline(ox + 4, oy + 9, 3, 7, c_pur);
        px_set(ox + 5, oy + 12, c_wht);
        break;
    }
    case SOFLE_OLED_PAGE_WPM:
    case SOFLE_OLED_PAGE_DASH: {
        px_hline(ox + 2, oy + 2, 7, c_cyn);
        for (int b = 0; b < 4; b++) {
            int32_t bh = 3 + (int32_t)((ctx->wpm / 12U + (uint32_t)b * 3U + ctx->frame / 4U) % 10U);
            px_rect(ox + 2 + b * 2, oy + 21 - bh, 1, bh, (b & 1) ? c_grn : c_cyn);
        }
        break;
    }
    case SOFLE_OLED_PAGE_RADR: {
        px_circle_fill(ox + 5, oy + 13, 3, c_grnd);
        px_set(ox + 5, oy + 13, c_grn);
        px_set(ox + 6, oy + 11, c_amb);
        px_hline(ox + 2, oy + 22, 7, c_grn);
        break;
    }
    case SOFLE_OLED_PAGE_PET:
    default: {
        /* Mini Bongo Cat inside Sofle OLED */
        px_hline(ox + 2, oy + 2, 7, c_cyn);
        px_rect(ox + 2, oy + 8, 7, 6, c_wht);
        px_set(ox + 3, oy + 10, c_glass);
        px_set(ox + 7, oy + 10, c_glass);
        px_hline(ox + 2, oy + 16, 7, c_cyn);
        px_hline(ox + 2, oy + 22, 7, c_grn);
        break;
    }
    }
}

void sofle_art_render_sofle_map(const struct sofle_art_ctx *ctx) {
    const uint16_t c_card = RGB565(0x1B, 0x22, 0x2C);
    const uint16_t c_top = RGB565(0x16, 0x1B, 0x22);
    const uint16_t c_alt = RGB565(0x21, 0x29, 0x36);
    const uint16_t c_bg = RGB565(0x0D, 0x11, 0x17);
    const uint16_t c_bdr = RGB565(0x30, 0x3A, 0x4A);
    const uint16_t c_cyn = RGB565(0x38, 0xBD, 0xF8);
    const uint16_t c_cynd = RGB565(0x15, 0x30, 0x42);
    const uint16_t c_blu = RGB565(0x60, 0xA5, 0xFA);
    const uint16_t c_grn = RGB565(0x34, 0xD3, 0x99);
    const uint16_t c_grnd = RGB565(0x12, 0x38, 0x2B);
    const uint16_t c_amb = RGB565(0xFB, 0xBF, 0x24);
    const uint16_t c_cor = RGB565(0xFB, 0x71, 0x85);
    const uint16_t c_pur = RGB565(0xA7, 0x8B, 0xFA);
    const uint16_t c_crm = RGB565(0xF1, 0xEC, 0xDC);
    const uint16_t c_wht = RGB565(0xF0, 0xF4, 0xF8);

    px_clear(c_card, SOFLE_H);

    static const int8_t l_stag[6] = {5, 5, 2, 0, 2, 4};
    static const int8_t r_stag[6] = {4, 2, 0, 2, 5, 5};

    /* Left Half: 6 staggered columns x 4 individual crisp keycaps */
    for (int c = 0; c < 6; c++) {
        bool ch = ctx->col_hit[c];
        int32_t cx = 3 + c * 6;
        int32_t cy = 2 + l_stag[c];
        for (int r = 0; r < 4; r++) {
            int32_t ky = cy + r * 5;
            bool kh = ch && (ctx->col_row[c] == (uint8_t)r);
            uint16_t fill = kh ? c_cyn : (ch ? c_cynd : c_top);
            uint16_t out = ch ? c_cyn : (ctx->peer_valid[0] ? c_blu : c_bdr);
            px_rect(cx, ky, 5, 4, fill);
            px_rect_outline(cx, ky, 5, 4, out);
        }
    }
    /* Left 3-key thumb arc */
    for (int t = 0; t < 3; t++) {
        uint16_t f = ctx->thumb_hit[0] ? c_cyn : c_top;
        uint16_t o = ctx->thumb_hit[0] ? c_cyn : (ctx->peer_valid[0] ? c_blu : c_bdr);
        px_rect(17 + t * 7, 27 + t * 2, 6, 4, f);
        px_rect_outline(17 + t * 7, 27 + t * 2, 6, 4, o);
    }

    /* Left Miniature Vertical OLED Window (11x26 logical = 22x52 px!) */
    draw_mini_vertical_oled(40, 2, false, ctx->peer_valid[0], ctx);

    /* Left EC11 Rotary Encoder below OLED */
    px_circle_fill(45, 34, 4, ctx->enc_hit[0] ? c_amb : (ctx->peer_valid[0] ? c_pur : c_bdr));
    if (!ctx->enc_hit[0]) {
        px_circle_fill(45, 34, 2, c_bg);
    }

    /* Center RF Hub: L dot -- [Mini Mac 128K] -- R dot */
    px_circle_fill(56, 15, 2, ctx->peer_valid[0] ? c_grn : c_amb);
    px_hline(59, 15, 6, c_bdr);

    /* Mini Macintosh 128K body (x=66..84, y=4..25) */
    uint16_t mac_bdr = ctx->usb_powered ? c_cyn : c_amb;
    px_rrect(66, 4, 19, 21, c_crm, 2);
    px_rect_outline(66, 4, 19, 21, mac_bdr);
    px_rect(68, 6, 15, 10, c_bg);
    px_rect_outline(68, 6, 15, 10, (ctx->kbd_page == SOFLE_OLED_PAGE_MTRX) ? c_grn : c_cyn);
    if (ctx->kbd_page == SOFLE_OLED_PAGE_MTRX) {
        const uint16_t rbc[5] = {c_grn, c_amb, c_cor, c_pur, c_cyn};
        for (int i = 0; i < 5; i++) {
            px_rect(70 + i * 2, 8, 2, 6, rbc[i]);
        }
    } else {
        /* Cute Happy Mac face inside center Mini-Mac */
        px_rect(72, 9, 2, 2, c_cyn);
        px_rect(77, 9, 2, 2, c_cyn);
        px_hline(73, 13, 5, c_cyn);
    }
    /* Chin indicator: USB rainbow strip vs Battery single LED6 amber dot! */
    if (ctx->usb_powered && ctx->ring_on) {
        const uint16_t rbc[5] = {c_grn, c_amb, c_cor, c_pur, c_cyn};
        for (int i = 0; i < 5; i++) {
            px_rect(69 + i * 3, 19, 2, 2, rbc[i]);
        }
    } else {
        px_rect(69, 19, 3, 3, c_amb); /* Single LED6 12% status dot! */
        px_hline(75, 20, 7, c_bg);
    }

    px_hline(86, 15, 6, c_bdr);
    px_circle_fill(94, 15, 2, ctx->peer_valid[1] ? c_grn : c_amb);

    /* OLED:<THEME> Sync Pill right under Mini-Mac (x=55..94, y=28..37) */
    uint16_t pcol = ctx->easter_egg_active ? c_amb
                    : (ctx->kbd_page == SOFLE_OLED_PAGE_MTRX) ? c_grn
                    : (ctx->kbd_page >= SOFLE_OLED_PAGE_EYES) ? c_pur : c_cyn;
    px_rrect(55, 28, 41, 9, c_alt, 2);
    px_rect_outline(55, 28, 41, 9, pcol);
    char opill[12];
    if (ctx->easter_egg_active) {
        snprintf(opill, sizeof(opill), "EGG");
    } else if (ctx->kbd_page == ctx->kbd_page_r) {
        snprintf(opill, sizeof(opill), "%s", sofle_art_oled_name(ctx->kbd_page));
    } else {
        snprintf(opill, sizeof(opill), "%.3s|%.3s", sofle_art_oled_name(ctx->kbd_page),
                 sofle_art_oled_name(ctx->kbd_page_r));
    }
    int32_t ow = px_text_w(opill);
    px_text(55 + (41 - ow) / 2, 30, opill, pcol);

    /* Right Miniature Vertical OLED Window (11x26 logical = 22x52 px!) */
    draw_mini_vertical_oled(99, 2, true, ctx->peer_valid[1], ctx);

    /* Right EC11 Rotary Encoder */
    px_circle_fill(104, 34, 4, ctx->enc_hit[1] ? c_amb : (ctx->peer_valid[1] ? c_cyn : c_bdr));
    if (!ctx->enc_hit[1]) {
        px_circle_fill(104, 34, 2, c_bg);
    }

    /* Right Half: 6 mirrored staggered columns x 4 individual keycaps */
    for (int c = 0; c < 6; c++) {
        bool ch = ctx->col_hit[6 + c];
        int32_t cx = 112 + c * 6;
        int32_t cy = 2 + r_stag[c];
        for (int r = 0; r < 4; r++) {
            int32_t ky = cy + r * 5;
            bool kh = ch && (ctx->col_row[6 + c] == (uint8_t)r);
            uint16_t fill = kh ? c_grn : (ch ? c_grnd : c_top);
            uint16_t out = ch ? c_grn : (ctx->peer_valid[1] ? c_blu : c_bdr);
            px_rect(cx, ky, 5, 4, fill);
            px_rect_outline(cx, ky, 5, 4, out);
        }
    }
    /* Right 3-key thumb arc */
    for (int t = 0; t < 3; t++) {
        uint16_t f = ctx->thumb_hit[1] ? c_grn : c_top;
        uint16_t o = ctx->thumb_hit[1] ? c_grn : (ctx->peer_valid[1] ? c_blu : c_bdr);
        px_rect(112 + t * 7, 31 - t * 2, 6, 4, f);
        px_rect_outline(112 + t * 7, 31 - t * 2, 6, 4, o);
    }
    (void)c_wht;
}

/* ============================================================================
 * Classic 1984 Macintosh Full-Screen Boot (3.6s) & Shallow-Wake (1.05s) Splash
 *   - 160x120 native RGB565 scaled 2x nearest -> 320x240 crisp full-screen IPS
 *   - Authentic System 1.0 dithered desktop, CRT rounded bezel, 6-color Apple,
 *     pinstripe "WELCOME TO SOFLE MAC" window, Happy Mac, miniature glowing
 *     Sofle split keyboard hub, dual 24x24 colorized OLED theme thumbnail reel
 *     (all 20 Sofle themes!), and 6-color Macintosh rainbow progress bar.
 * ============================================================================ */

static const char *const splash_oled_short[SOFLE_OLED_PAGE_COUNT] = {
    "PET", "WPM", "DSH", "LUN", "MTX", "RDR", "HLX", "CUB", "GRD", "GLB",
    "EYE", "WLK", "FSH", "DUL", "WVE", "STM", "TOP", "TRN", "DNT", "WRP",
};

static uint16_t splash_oled_theme_color(uint8_t page) {
    switch (page % SOFLE_OLED_PAGE_COUNT) {
    case SOFLE_OLED_PAGE_PET:   return RGB565(0xF1, 0xF5, 0xF9);
    case SOFLE_OLED_PAGE_WPM:   return RGB565(0x38, 0xBD, 0xF8);
    case SOFLE_OLED_PAGE_DASH:  return RGB565(0xFB, 0xBF, 0x24);
    case SOFLE_OLED_PAGE_LUNA:  return RGB565(0xFB, 0x92, 0x3C);
    case SOFLE_OLED_PAGE_MTRX:  return RGB565(0x34, 0xD3, 0x99);
    case SOFLE_OLED_PAGE_RADR:  return RGB565(0x34, 0xD3, 0x99);
    case SOFLE_OLED_PAGE_HELIX: return RGB565(0xA7, 0x8B, 0xFA);
    case SOFLE_OLED_PAGE_CUBE:  return RGB565(0x38, 0xBD, 0xF8);
    case SOFLE_OLED_PAGE_GRID:  return RGB565(0xFB, 0x71, 0x85);
    case SOFLE_OLED_PAGE_GLOBE: return RGB565(0x60, 0xA5, 0xFA);
    case SOFLE_OLED_PAGE_EYES:  return RGB565(0x38, 0xBD, 0xF8);
    case SOFLE_OLED_PAGE_WALK:  return RGB565(0xFB, 0x92, 0x3C);
    case SOFLE_OLED_PAGE_FISH:  return RGB565(0x22, 0xD3, 0xEE);
    case SOFLE_OLED_PAGE_DUEL:  return RGB565(0xFB, 0x71, 0x85);
    case SOFLE_OLED_PAGE_WAVE:  return RGB565(0x34, 0xD3, 0x99);
    case SOFLE_OLED_PAGE_STRM:  return RGB565(0xFB, 0xBF, 0x24);
    case SOFLE_OLED_PAGE_MESH:  return RGB565(0x34, 0xD3, 0x99);
    case SOFLE_OLED_PAGE_TRNCH: return RGB565(0x38, 0xBD, 0xF8);
    case SOFLE_OLED_PAGE_DONUT: return RGB565(0xA7, 0x8B, 0xFA);
    case SOFLE_OLED_PAGE_WARP:
    default:                    return RGB565(0x60, 0xA5, 0xFA);
    }
}

static inline void sthumb_px(int32_t ox, int32_t oy, int32_t x, int32_t y, uint16_t col,
                             int32_t clip_x0, int32_t clip_x1) {
    int32_t xx = ox + x;
    if (xx >= clip_x0 && xx < clip_x1 && y >= 0 && y < 24) {
        px_set(xx, oy + y, col);
    }
}

static void sthumb_line(int32_t ox, int32_t oy, int32_t x0, int32_t y0, int32_t x1, int32_t y1,
                        uint16_t col, int32_t clip_x0, int32_t clip_x1) {
    int32_t dx = (x1 > x0) ? (x1 - x0) : (x0 - x1);
    int32_t sx = (x0 < x1) ? 1 : -1;
    int32_t dy = -((y1 > y0) ? (y1 - y0) : (y0 - y1));
    int32_t sy = (y0 < y1) ? 1 : -1;
    int32_t err = dx + dy;
    for (;;) {
        sthumb_px(ox, oy, x0, y0, col, clip_x0, clip_x1);
        if (x0 == x1 && y0 == y1) {
            break;
        }
        int32_t e2 = 2 * err;
        if (e2 >= dy) {
            err += dy;
            x0 += sx;
        }
        if (e2 <= dx) {
            err += dx;
            y0 += sy;
        }
    }
}

static void sthumb_sprite(int32_t ox, int32_t oy, int32_t dy, const char *const *rows, int32_t nrows,
                          uint16_t col, int32_t clip_x0, int32_t clip_x1) {
    for (int32_t r = 0; r < nrows; r++) {
        const char *s = rows[r];
        for (int32_t c = 0; s[c] != '\0'; c++) {
            if (s[c] == '#') {
                sthumb_px(ox, oy, c, r + dy, col, clip_x0, clip_x1);
            }
        }
    }
}

/* Colorized 24x24 pixel-art thumbnails matching all 20 Sofle OLED themes 1:1 */
static void draw_splash_oled_thumb_24x24(int32_t ox, int32_t oy, uint8_t page, uint32_t phase,
                                         int32_t clip_x0, int32_t clip_x1) {
    static const int8_t sin32[32] = {
        0,   2,   5,   7,   8,   10,  11,  12,  12,  12,  11,  10,  8,   7,   5,   2,
        0,   -2,  -5,  -7,  -8,  -10, -11, -12, -12, -12, -11, -10, -8,  -7,  -5,  -2,
    };
    const uint16_t col = splash_oled_theme_color(page);
    const uint16_t bg = RGB565(0x08, 0x0D, 0x16);

    switch (page % SOFLE_OLED_PAGE_COUNT) {
    case SOFLE_OLED_PAGE_PET: {
        static const char *const art[16] = {
            "....##............##....",
            "...#..#..........#..#...",
            "..#....##########....#..",
            "..#..................#..",
            ".#....................#.",
            ".#...##..........##...#.",
            ".#...##....##....##...#.",
            ".#........#..#........#.",
            "..#..................#..",
            "..#..###........###..#..",
            ".#..#...#......#...#..#.",
            "####....########....####",
            "........................",
            "########################",
            "..###..............###..",
            "..###..............###..",
        };
        sthumb_sprite(ox, oy, 4, art, 16, col, clip_x0, clip_x1);
        if (phase & 1U) {
            for (int32_t i = 0; i < 4; i++) {
                sthumb_px(ox, oy, 3 + i, 15, RGB565(0x38, 0xBD, 0xF8), clip_x0, clip_x1);
                sthumb_px(ox, oy, 3 + i, 16, RGB565(0x38, 0xBD, 0xF8), clip_x0, clip_x1);
            }
        }
        break;
    }
    case SOFLE_OLED_PAGE_WPM: {
        static const uint8_t bars[8] = {4, 7, 6, 11, 9, 15, 13, 18};
        for (int32_t i = 0; i < 8; i++) {
            int32_t hh = bars[i] + ((i == 7 && (phase & 1U)) ? 1 : 0);
            uint16_t bc = (i >= 6) ? RGB565(0x34, 0xD3, 0x99) : col;
            for (int32_t y = 21 - hh; y < 21; y++) {
                sthumb_px(ox, oy, i * 3, y, bc, clip_x0, clip_x1);
                sthumb_px(ox, oy, i * 3 + 1, y, bc, clip_x0, clip_x1);
            }
        }
        for (int32_t x = 0; x < 24; x++) {
            sthumb_px(ox, oy, x, 22, RGB565(0x64, 0x74, 0x8B), clip_x0, clip_x1);
        }
        sthumb_px(ox, oy, 21, 1, RGB565(0xFB, 0xBF, 0x24), clip_x0, clip_x1);
        sthumb_px(ox, oy, 22, 1, RGB565(0xFB, 0xBF, 0x24), clip_x0, clip_x1);
        sthumb_px(ox, oy, 21, 2, RGB565(0xFB, 0xBF, 0x24), clip_x0, clip_x1);
        sthumb_px(ox, oy, 22, 2, RGB565(0xFB, 0xBF, 0x24), clip_x0, clip_x1);
        break;
    }
    case SOFLE_OLED_PAGE_DASH: {
        static const int8_t arc[14][2] = {
            {3, 13},  {3, 11},  {4, 9},   {5, 7},   {7, 5},   {9, 4},   {11, 4},
            {13, 4},  {15, 4},  {17, 5},  {19, 7},  {20, 9},  {21, 11}, {21, 13},
        };
        for (int32_t i = 0; i < 14; i++) {
            sthumb_px(ox, oy, arc[i][0], arc[i][1], col, clip_x0, clip_x1);
            sthumb_px(ox, oy, arc[i][0], arc[i][1] - 1, col, clip_x0, clip_x1);
        }
        sthumb_line(ox, oy, 12, 13, (phase & 1U) ? 17 : 15, (phase & 1U) ? 7 : 6,
                    RGB565(0xFB, 0x71, 0x85), clip_x0, clip_x1);
        for (int32_t dy = -1; dy <= 1; dy++) {
            for (int32_t dx = -1; dx <= 1; dx++) {
                sthumb_px(ox, oy, 12 + dx, 13 + dy, RGB565(0xF8, 0xFA, 0xFC), clip_x0, clip_x1);
            }
        }
        for (int32_t x = 2; x < 22; x++) {
            if (x < 16 || (x % 2 == 0)) {
                sthumb_px(ox, oy, x, 18, RGB565(0x34, 0xD3, 0x99), clip_x0, clip_x1);
            }
            if (x < 16) {
                sthumb_px(ox, oy, x, 19, RGB565(0x34, 0xD3, 0x99), clip_x0, clip_x1);
            }
            if (x < 12 || (x % 2 == 0)) {
                sthumb_px(ox, oy, x, 21, RGB565(0x38, 0xBD, 0xF8), clip_x0, clip_x1);
            }
            if (x < 12) {
                sthumb_px(ox, oy, x, 22, RGB565(0x38, 0xBD, 0xF8), clip_x0, clip_x1);
            }
        }
        break;
    }
    case SOFLE_OLED_PAGE_LUNA: {
        static const char *const art[13] = {
            "................###.....",
            "...............#####....",
            "..............##.#.##...",
            ".............########...",
            "....#.......######......",
            "...##......######.......",
            "....##############......",
            ".....#############......",
            ".....#############......",
            ".....###.......###......",
            ".....##.........##......",
            ".....##.........##......",
            "....###........###......",
        };
        sthumb_sprite(ox, oy, 6, art, 13, col, clip_x0, clip_x1);
        if (phase & 1U) {
            sthumb_px(ox, oy, 21, 5, RGB565(0xFB, 0xBF, 0x24), clip_x0, clip_x1);
            sthumb_px(ox, oy, 22, 4, RGB565(0xFB, 0xBF, 0x24), clip_x0, clip_x1);
            sthumb_px(ox, oy, 22, 7, RGB565(0xFB, 0xBF, 0x24), clip_x0, clip_x1);
        }
        break;
    }
    case SOFLE_OLED_PAGE_MTRX: {
        static const uint8_t cols[6][2] = {{2, 4}, {6, 12}, {10, 7}, {14, 16}, {18, 10}, {22, 14}};
        for (int32_t i = 0; i < 6; i++) {
            int32_t cx = cols[i][0];
            int32_t hy = (int32_t)((cols[i][1] + phase * 3U) % 22U);
            sthumb_px(ox, oy, cx, hy, RGB565(0xE2, 0xFD, 0xEC), clip_x0, clip_x1);
            sthumb_px(ox, oy, cx - 1, hy, RGB565(0xE2, 0xFD, 0xEC), clip_x0, clip_x1);
            sthumb_px(ox, oy, cx, (hy + 23) % 24, col, clip_x0, clip_x1);
            for (int32_t k = 2; k < 10; k += 2) {
                sthumb_px(ox, oy, cx, (hy + 24 - k) % 24,
                          (k <= 4) ? col : RGB565(0x16, 0x65, 0x45), clip_x0, clip_x1);
            }
        }
        break;
    }
    case SOFLE_OLED_PAGE_RADR: {
        static const int8_t ring[8][2] = {
            {10, 0}, {10, 2}, {9, 4}, {8, 6}, {6, 8}, {4, 9}, {2, 10}, {0, 10},
        };
        for (int32_t i = 0; i < 8; i++) {
            int32_t rx = ring[i][0];
            int32_t ry = ring[i][1];
            sthumb_px(ox, oy, 12 + rx, 12 + ry, col, clip_x0, clip_x1);
            sthumb_px(ox, oy, 12 - rx, 12 + ry, col, clip_x0, clip_x1);
            sthumb_px(ox, oy, 12 + rx, 12 - ry, col, clip_x0, clip_x1);
            sthumb_px(ox, oy, 12 - rx, 12 - ry, col, clip_x0, clip_x1);
        }
        for (int32_t i = 4; i <= 20; i += 3) {
            sthumb_px(ox, oy, i, 12, RGB565(0x16, 0x65, 0x45), clip_x0, clip_x1);
            sthumb_px(ox, oy, 12, i, RGB565(0x16, 0x65, 0x45), clip_x0, clip_x1);
        }
        sthumb_line(ox, oy, 12, 12, 19, 5, col, clip_x0, clip_x1);
        sthumb_line(ox, oy, 12, 12, 20, 8, col, clip_x0, clip_x1);
        sthumb_px(ox, oy, 16, 8, RGB565(0xFB, 0xBF, 0x24), clip_x0, clip_x1);
        sthumb_px(ox, oy, 17, 8, RGB565(0xFB, 0xBF, 0x24), clip_x0, clip_x1);
        sthumb_px(ox, oy, 16, 9, RGB565(0xFB, 0xBF, 0x24), clip_x0, clip_x1);
        sthumb_px(ox, oy, 7, 15, RGB565(0xFB, 0x71, 0x85), clip_x0, clip_x1);
        sthumb_px(ox, oy, 8, 15, RGB565(0xFB, 0x71, 0x85), clip_x0, clip_x1);
        break;
    }
    case SOFLE_OLED_PAGE_HELIX: {
        for (int32_t y = 2; y < 22; y++) {
            uint8_t a = (uint8_t)((y * 2 + (int32_t)(phase * 3U)) & 31);
            int32_t s = (sin32[a] * 7) / 12;
            int32_t x1 = 12 + s;
            int32_t x2 = 12 - s;
            if ((y % 4) == 0) {
                sthumb_line(ox, oy, x1, y, x2, y, RGB565(0x64, 0x74, 0x8B), clip_x0, clip_x1);
            }
            sthumb_px(ox, oy, x1, y, col, clip_x0, clip_x1);
            sthumb_px(ox, oy, x1 + 1, y, col, clip_x0, clip_x1);
            sthumb_px(ox, oy, x2, y, RGB565(0x38, 0xBD, 0xF8), clip_x0, clip_x1);
            sthumb_px(ox, oy, x2 - 1, y, RGB565(0x38, 0xBD, 0xF8), clip_x0, clip_x1);
        }
        break;
    }
    case SOFLE_OLED_PAGE_CUBE: {
        static const int8_t v[6][2] = {{12, 2}, {21, 7}, {21, 17}, {12, 22}, {3, 17}, {3, 7}};
        for (int32_t i = 0; i < 6; i++) {
            int32_t j = (i + 1) % 6;
            sthumb_line(ox, oy, v[i][0], v[i][1], v[j][0], v[j][1], col, clip_x0, clip_x1);
        }
        sthumb_line(ox, oy, 12, 12, 12, 22, RGB565(0xA7, 0x8B, 0xFA), clip_x0, clip_x1);
        sthumb_line(ox, oy, 12, 12, 3, 7, RGB565(0xA7, 0x8B, 0xFA), clip_x0, clip_x1);
        sthumb_line(ox, oy, 12, 12, 21, 7, RGB565(0xA7, 0x8B, 0xFA), clip_x0, clip_x1);
        sthumb_px(ox, oy, 12, 6, RGB565(0xF8, 0xFA, 0xFC), clip_x0, clip_x1);
        sthumb_px(ox, oy, 12, 9, RGB565(0xF8, 0xFA, 0xFC), clip_x0, clip_x1);
        break;
    }
    case SOFLE_OLED_PAGE_GRID: {
        static const uint8_t sun_half[9] = {0, 2, 4, 5, 5, 0, 5, 0, 4};
        for (int32_t i = 0; i < 9; i++) {
            int32_t y = 2 + i;
            int32_t h = sun_half[i];
            uint16_t sc = (i < 4) ? RGB565(0xFB, 0xBF, 0x24) : col;
            if (h > 0) {
                for (int32_t x = 12 - h; x <= 12 + h; x++) {
                    sthumb_px(ox, oy, x, y, sc, clip_x0, clip_x1);
                }
            }
        }
        sthumb_line(ox, oy, 0, 12, 23, 12, RGB565(0x38, 0xBD, 0xF8), clip_x0, clip_x1);
        static const uint8_t rays[5] = {0, 6, 12, 18, 23};
        for (int32_t i = 0; i < 5; i++) {
            sthumb_line(ox, oy, 12, 12, rays[i], 23, RGB565(0xA7, 0x8B, 0xFA), clip_x0, clip_x1);
        }
        sthumb_line(ox, oy, 0, 15, 23, 15, col, clip_x0, clip_x1);
        sthumb_line(ox, oy, 0, 18, 23, 18, col, clip_x0, clip_x1);
        sthumb_line(ox, oy, 0, 22, 23, 22, col, clip_x0, clip_x1);
        break;
    }
    case SOFLE_OLED_PAGE_GLOBE: {
        for (int32_t dy = -6; dy <= 6; dy++) {
            for (int32_t dx = -6; dx <= 6; dx++) {
                int32_t d2 = dx * dx + dy * dy;
                if (d2 <= 36) {
                    if (d2 >= 26 || (dx + dy) < 0 || (((dx + dy) & 1) == 0)) {
                        sthumb_px(ox, oy, 12 + dx, 12 + dy, col, clip_x0, clip_x1);
                    }
                }
            }
        }
        for (int32_t i = 0; i < 32; i++) {
            int32_t cv = sin32[(i + 8) & 31];
            int32_t sv = sin32[i];
            int32_t rx = (11 * cv) / 12;
            int32_t ry = (4 * sv) / 12;
            int32_t tx = (rx * 9 - ry * 4) / 10;
            int32_t ty = (rx * 4 + ry * 9) / 10;
            if (ry >= 0 || (tx * tx + ty * ty) > 38) {
                sthumb_px(ox, oy, 12 + tx, 12 + ty, RGB565(0xFB, 0xBF, 0x24), clip_x0, clip_x1);
            }
        }
        break;
    }
    case SOFLE_OLED_PAGE_EYES: {
        sthumb_line(ox, oy, 2, 7, 21, 11, col, clip_x0, clip_x1);
        sthumb_line(ox, oy, 2, 8, 21, 12, col, clip_x0, clip_x1);
        sthumb_line(ox, oy, 2, 7, 5, 16, col, clip_x0, clip_x1);
        sthumb_line(ox, oy, 21, 11, 18, 18, col, clip_x0, clip_x1);
        sthumb_line(ox, oy, 5, 16, 18, 18, col, clip_x0, clip_x1);
        for (int32_t y = 10; y < 16; y++) {
            for (int32_t x = 10; x < 15; x++) {
                sthumb_px(ox, oy, x, y, RGB565(0x60, 0xA5, 0xFA), clip_x0, clip_x1);
            }
        }
        sthumb_px(ox, oy, 11, 11, RGB565(0xFF, 0xFF, 0xFF), clip_x0, clip_x1);
        (void)bg;
        break;
    }
    case SOFLE_OLED_PAGE_WALK: {
        static const char *const art[11] = {
            "............#..#........",
            "...........######.......",
            "..........##.##.##......",
            "....#.....#######.......",
            "...#......######........",
            "....############........",
            ".....###########........",
            ".....##########.........",
            ".....##.....##..........",
            "....##.......##.........",
            "...##.........##........",
        };
        sthumb_sprite(ox, oy, 6, art, 11, col, clip_x0, clip_x1);
        sthumb_line(ox, oy, 0, 10, 2, 10, RGB565(0x38, 0xBD, 0xF8), clip_x0, clip_x1);
        sthumb_line(ox, oy, 0, 13, 3, 13, RGB565(0x38, 0xBD, 0xF8), clip_x0, clip_x1);
        for (int32_t x = 0; x < 24; x += 2) {
            sthumb_px(ox, oy, x, 19, RGB565(0xA7, 0x8B, 0xFA), clip_x0, clip_x1);
        }
        break;
    }
    case SOFLE_OLED_PAGE_FISH: {
        static const char *const art[11] = {
            ".................#......",
            "................#.#.....",
            ".................#......",
            ".............#..........",
            "......####..............",
            "....########....#.......",
            "..##########..###.......",
            ".####.###########.......",
            "..##########..###.......",
            "....########....#.......",
            "......####..............",
        };
        sthumb_sprite(ox, oy, 6, art, 11, RGB565(0xFB, 0x92, 0x3C), clip_x0, clip_x1);
        for (int32_t x = 0; x < 24; x++) {
            sthumb_px(ox, oy, x, 2 + (((x / 3) & 1) ? 1 : 0), col, clip_x0, clip_x1);
        }
        break;
    }
    case SOFLE_OLED_PAGE_DUEL: {
        static const char *const art[5] = {
            "..##................##..",
            "..####............####..",
            ".#######........#######.",
            "..####............####..",
            "..##................##..",
        };
        sthumb_sprite(ox, oy, 9, art, 5, RGB565(0x38, 0xBD, 0xF8), clip_x0, clip_x1);
        sthumb_line(ox, oy, 9, 11, 14, 11, col, clip_x0, clip_x1);
        sthumb_line(ox, oy, 11, 8, 13, 14, RGB565(0xFB, 0xBF, 0x24), clip_x0, clip_x1);
        sthumb_line(ox, oy, 13, 8, 11, 14, RGB565(0xFB, 0xBF, 0x24), clip_x0, clip_x1);
        break;
    }
    case SOFLE_OLED_PAGE_WAVE: {
        static const int8_t pts[9][2] = {
            {0, 13}, {4, 13}, {6, 10}, {8, 15}, {10, 4}, {12, 20}, {14, 11}, {16, 13}, {23, 13},
        };
        for (int32_t i = 0; i < 8; i++) {
            sthumb_line(ox, oy, pts[i][0], pts[i][1], pts[i + 1][0], pts[i + 1][1], col, clip_x0,
                        clip_x1);
            sthumb_line(ox, oy, pts[i][0], pts[i][1] - 1, pts[i + 1][0], pts[i + 1][1] - 1, col,
                        clip_x0, clip_x1);
        }
        for (int32_t x = 0; x < 24; x += 3) {
            sthumb_px(ox, oy, x, 19, RGB565(0x16, 0x65, 0x45), clip_x0, clip_x1);
        }
        break;
    }
    case SOFLE_OLED_PAGE_STRM: {
        static const char *const art[13] = {
            ".........#####..........",
            ".......#########........",
            ".....#############......",
            "....################....",
            "....################....",
            ".....##############.....",
            "............####........",
            "...........####.........",
            "..........######........",
            "............###.........",
            "...........###..........",
            "..........##............",
            ".........#..............",
        };
        sthumb_sprite(ox, oy, 4, art, 6, RGB565(0xE2, 0xE8, 0xF0), clip_x0, clip_x1);
        sthumb_sprite(ox, oy, 10, &art[6], 7, col, clip_x0, clip_x1);
        sthumb_px(ox, oy, 6, 16, RGB565(0x38, 0xBD, 0xF8), clip_x0, clip_x1);
        sthumb_px(ox, oy, 5, 18, RGB565(0x38, 0xBD, 0xF8), clip_x0, clip_x1);
        sthumb_px(ox, oy, 19, 15, RGB565(0x38, 0xBD, 0xF8), clip_x0, clip_x1);
        sthumb_px(ox, oy, 18, 17, RGB565(0x38, 0xBD, 0xF8), clip_x0, clip_x1);
        break;
    }
    case SOFLE_OLED_PAGE_MESH: {
        static const uint8_t r1[24] = {18, 17, 15, 13, 12, 13, 15, 16, 15, 13, 11, 10,
                                       11, 13, 15, 16, 17, 16, 14, 13, 14, 16, 17, 18};
        static const uint8_t r2[24] = {13, 12, 10, 9,  8,  9,  11, 12, 11, 9,  7,  6,
                                       7,  9,  11, 12, 12, 11, 10, 9,  10, 11, 12, 13};
        static const uint8_t r3[24] = {8, 7, 6, 5, 5, 6, 7, 8, 7, 6, 4, 3,
                                       4, 6, 7, 8, 8, 7, 6, 6, 7, 7, 8, 8};
        for (int32_t x = 0; x < 23; x++) {
            sthumb_line(ox, oy, x, r1[x], x + 1, r1[x + 1], col, clip_x0, clip_x1);
            sthumb_line(ox, oy, x, r2[x], x + 1, r2[x + 1], RGB565(0x38, 0xBD, 0xF8), clip_x0,
                        clip_x1);
            if ((x & 1) == 0) {
                sthumb_px(ox, oy, x, r3[x], RGB565(0xA7, 0x8B, 0xFA), clip_x0, clip_x1);
            }
        }
        sthumb_line(ox, oy, 9, 22, 12, 20, RGB565(0xFB, 0xBF, 0x24), clip_x0, clip_x1);
        sthumb_line(ox, oy, 12, 20, 15, 22, RGB565(0xFB, 0xBF, 0x24), clip_x0, clip_x1);
        break;
    }
    case SOFLE_OLED_PAGE_TRNCH: {
        sthumb_line(ox, oy, 1, 2, 22, 2, col, clip_x0, clip_x1);
        sthumb_line(ox, oy, 1, 21, 22, 21, col, clip_x0, clip_x1);
        sthumb_line(ox, oy, 1, 2, 1, 21, col, clip_x0, clip_x1);
        sthumb_line(ox, oy, 22, 2, 22, 21, col, clip_x0, clip_x1);
        sthumb_line(ox, oy, 5, 5, 18, 5, RGB565(0xA7, 0x8B, 0xFA), clip_x0, clip_x1);
        sthumb_line(ox, oy, 5, 18, 18, 18, RGB565(0xA7, 0x8B, 0xFA), clip_x0, clip_x1);
        sthumb_line(ox, oy, 5, 5, 5, 18, RGB565(0xA7, 0x8B, 0xFA), clip_x0, clip_x1);
        sthumb_line(ox, oy, 18, 5, 18, 18, RGB565(0xA7, 0x8B, 0xFA), clip_x0, clip_x1);
        sthumb_line(ox, oy, 9, 9, 14, 9, RGB565(0xFB, 0x71, 0x85), clip_x0, clip_x1);
        sthumb_line(ox, oy, 9, 14, 14, 14, RGB565(0xFB, 0x71, 0x85), clip_x0, clip_x1);
        sthumb_line(ox, oy, 9, 9, 9, 14, RGB565(0xFB, 0x71, 0x85), clip_x0, clip_x1);
        sthumb_line(ox, oy, 14, 9, 14, 14, RGB565(0xFB, 0x71, 0x85), clip_x0, clip_x1);
        sthumb_line(ox, oy, 1, 2, 9, 9, col, clip_x0, clip_x1);
        sthumb_line(ox, oy, 22, 2, 14, 9, col, clip_x0, clip_x1);
        sthumb_line(ox, oy, 1, 21, 9, 14, col, clip_x0, clip_x1);
        sthumb_line(ox, oy, 22, 21, 14, 14, col, clip_x0, clip_x1);
        sthumb_px(ox, oy, 11, 11, RGB565(0xFF, 0xFF, 0xFF), clip_x0, clip_x1);
        sthumb_px(ox, oy, 12, 11, RGB565(0xFF, 0xFF, 0xFF), clip_x0, clip_x1);
        sthumb_px(ox, oy, 11, 12, RGB565(0xFF, 0xFF, 0xFF), clip_x0, clip_x1);
        sthumb_px(ox, oy, 12, 12, RGB565(0xFF, 0xFF, 0xFF), clip_x0, clip_x1);
        break;
    }
    case SOFLE_OLED_PAGE_DONUT: {
        for (int32_t dy = -9; dy <= 9; dy++) {
            for (int32_t dx = -9; dx <= 9; dx++) {
                int32_t d2 = dx * dx + dy * dy;
                if (d2 >= 13 && d2 <= 85) {
                    int32_t lit = -(dx + dy);
                    if (lit >= 3) {
                        sthumb_px(ox, oy, 12 + dx, 12 + dy, RGB565(0xE0, 0xD4, 0xFC), clip_x0,
                                  clip_x1);
                    } else if ((lit >= -4 && (((dx ^ dy) & 1) == 0)) || d2 >= 72 || d2 <= 18) {
                        sthumb_px(ox, oy, 12 + dx, 12 + dy, col, clip_x0, clip_x1);
                    }
                }
            }
        }
        break;
    }
    case SOFLE_OLED_PAGE_WARP:
    default: {
        static const char *const art[9] = {
            "......############......",
            "....################....",
            ".....##############.....",
            "..##......####......##..",
            ".###.....######.....###.",
            ".####...########...####.",
            "..###..###.##.###..###..",
            "...##.....####.....##...",
            "...#................#...",
        };
        sthumb_line(ox, oy, 1, 1, 4, 5, RGB565(0x38, 0xBD, 0xF8), clip_x0, clip_x1);
        sthumb_line(ox, oy, 22, 1, 19, 5, RGB565(0x38, 0xBD, 0xF8), clip_x0, clip_x1);
        sthumb_line(ox, oy, 0, 19, 4, 16, RGB565(0x38, 0xBD, 0xF8), clip_x0, clip_x1);
        sthumb_line(ox, oy, 23, 19, 19, 16, RGB565(0x38, 0xBD, 0xF8), clip_x0, clip_x1);
        sthumb_px(ox, oy, 12, 2, RGB565(0xFF, 0xFF, 0xFF), clip_x0, clip_x1);
        sthumb_px(ox, oy, 6, 3, RGB565(0xFB, 0xBF, 0x24), clip_x0, clip_x1);
        sthumb_px(ox, oy, 18, 3, RGB565(0xFB, 0xBF, 0x24), clip_x0, clip_x1);
        sthumb_sprite(ox, oy, 8, art, 9, col, clip_x0, clip_x1);
        break;
    }
    }
}

/* Shared classic System 1.0 dithered Macintosh desktop + menu bar + CRT corners (160x120) */
static void draw_mac_splash_backdrop(const struct sofle_art_splash_ctx *ctx, const char *right_txt) {
    const uint16_t c_bg = RGB565(0xE9, 0xE5, 0xD5);
    const uint16_t c_dith = RGB565(0xC2, 0xBC, 0xAA);
    const uint16_t c_wht = RGB565(0xF8, 0xF5, 0xEB);
    const uint16_t c_ink = RGB565(0x18, 0x1A, 0x1E);
    const uint16_t c_blk = RGB565(0x0A, 0x0C, 0x10);
    const uint16_t rb[6] = {
        RGB565(0x61, 0xBB, 0x46), RGB565(0xFD, 0xB8, 0x27), RGB565(0xF5, 0x82, 0x1F),
        RGB565(0xE0, 0x3A, 0x3E), RGB565(0x96, 0x3D, 0x97), RGB565(0x00, 0x9D, 0xDC),
    };

    px_clear_wh(c_bg, SPLASH_W, SPLASH_H);
    px_dither_rect(0, 10, SPLASH_W, SPLASH_H - 10, c_bg, c_dith);

    /* Classic white top menu bar */
    px_rect(0, 0, SPLASH_W, 10, c_wht);
    px_hline(0, 10, SPLASH_W, c_ink);

    /* Authentic Macintosh 128K black rounded CRT corners (all 4 corners) */
    static const uint8_t corners[][2] = {
        {0, 0},   {1, 0},   {2, 0},   {0, 1},   {1, 1},   {0, 2},
        {159, 0}, {158, 0}, {157, 0}, {159, 1}, {158, 1}, {159, 2},
        {0, 119}, {1, 119}, {2, 119}, {0, 118}, {1, 118}, {0, 117},
        {159, 119}, {158, 119}, {157, 119}, {159, 118}, {158, 118}, {159, 117},
    };
    for (size_t i = 0; i < ARRAY_SIZE(corners); i++) {
        px_set(corners[i][0], corners[i][1], c_blk);
    }

    uint16_t cm[128];
    cmap_init(cm);
    cm['G'] = rb[0]; cm['Y'] = rb[1]; cm['O'] = rb[2];
    cm['R'] = rb[3]; cm['P'] = rb[4]; cm['B'] = rb[5];
    px_blit(5, 1, SPR_APPLE_8X8, ARRAY_SIZE(SPR_APPLE_8X8), cm, false);

    px_text(17, 3, "SOFLE", c_ink);
    if (right_txt && right_txt[0]) {
        int32_t rw = px_text_w(right_txt);
        px_text(154 - rw, 3, right_txt, c_ink);
    }
    (void)ctx;
}

/* Miniature glowing 1-to-2 Sofle split keyboard + center Mini-Mac RF hub (68x30 card) */
static void draw_splash_mini_sofle_card(int32_t x, int32_t y, uint32_t anim_f, bool usb_pwr) {
    const uint16_t c_ink = RGB565(0x18, 0x1A, 0x1E);
    const uint16_t c_bg = RGB565(0x0E, 0x14, 0x20);
    const uint16_t c_dim = RGB565(0x26, 0x33, 0x48);
    const uint16_t c_cyn = RGB565(0x38, 0xBD, 0xF8);
    const uint16_t c_grn = RGB565(0x34, 0xD3, 0x99);
    const uint16_t c_pur = RGB565(0xA7, 0x8B, 0xFA);
    const uint16_t c_crm = RGB565(0xF1, 0xEC, 0xDC);
    const uint16_t c_wht = RGB565(0xF8, 0xFA, 0xFC);
    const uint16_t rb[6] = {
        RGB565(0x61, 0xBB, 0x46), RGB565(0xFD, 0xB8, 0x27), RGB565(0xF5, 0x82, 0x1F),
        RGB565(0xE0, 0x3A, 0x3E), RGB565(0x96, 0x3D, 0x97), RGB565(0x00, 0x9D, 0xDC),
    };

    px_rect(x, y, 68, 30, c_bg);
    px_rect_outline(x, y, 68, 30, c_ink);

    static const int8_t stag[5] = {2, 1, 0, 1, 2};
    uint32_t wave_col = anim_f % 10U;

    /* Left Sofle Half (5 staggered key cols x 3 rows + 2 thumb keys + mini OLED + knob) */
    for (int32_t c = 0; c < 5; c++) {
        int32_t kx = x + 3 + c * 3;
        int32_t ky0 = y + 3 + stag[c];
        for (int32_t r = 0; r < 3; r++) {
            bool hi = ((uint32_t)c == (wave_col % 5U));
            uint16_t kc = hi ? rb[(c + r + (int32_t)(anim_f / 2U)) % 6] : c_dim;
            px_rect(kx, ky0 + r * 3, 2, 2, kc);
        }
    }
    px_rect(x + 11, y + 15, 3, 2, c_cyn);
    px_rect(x + 15, y + 16, 3, 2, c_cyn);
    /* Left mini OLED bar + EC11 knob */
    px_rect(x + 19, y + 3, 4, 11, RGB565(0x04, 0x08, 0x0E));
    px_rect_outline(x + 19, y + 3, 4, 11, c_cyn);
    px_rect(x + 20, y + 5 + (int32_t)(anim_f % 5U), 2, 2, c_wht);
    px_rect(x + 20, y + 16, 3, 3, c_pur);
    px_set(x + 21, y + 17, c_bg);

    /* Center Mini-Mac 128K Hub (10x13 at x+29..38, y+4..16) + Animated RF Waves */
    int32_t mx = x + 29;
    int32_t my = y + 4;
    px_rect(mx, my, 10, 13, c_crm);
    px_rect_outline(mx, my, 10, 13, usb_pwr ? c_cyn : RGB565(0xFB, 0xBF, 0x24));
    px_rect(mx + 2, my + 2, 6, 5, c_bg);
    px_set(mx + 3, my + 3, c_cyn);
    px_set(mx + 6, my + 3, c_cyn);
    px_hline(mx + 4, my + 5, 2, c_grn);
    px_set(mx + 2, my + 9, rb[(anim_f / 2U) % 6U]);
    px_set(mx + 4, my + 9, rb[(anim_f / 2U + 2U) % 6U]);
    px_set(mx + 6, my + 9, rb[(anim_f / 2U + 4U) % 6U]);

    /* Animated RF pulse dots between halves and center Mini-Mac */
    uint32_t rf_step = (anim_f / 2U) % 3U;
    for (uint32_t d = 0; d < 3U; d++) {
        px_set(x + 24 + (int32_t)d * 2, y + 10, (d == rf_step) ? c_cyn : c_dim);
        px_set(x + 43 - (int32_t)d * 2, y + 10, (d == rf_step) ? c_grn : c_dim);
    }

    /* Right Sofle Half (mirror symmetric!) */
    px_rect(x + 45, y + 3, 4, 11, RGB565(0x04, 0x08, 0x0E));
    px_rect_outline(x + 45, y + 3, 4, 11, c_grn);
    px_rect(x + 46, y + 5 + (int32_t)((anim_f + 2U) % 5U), 2, 2, c_wht);
    px_rect(x + 45, y + 16, 3, 3, c_cyn);
    px_set(x + 46, y + 17, c_bg);

    for (int32_t c = 0; c < 5; c++) {
        int32_t kx = x + 51 + c * 3;
        int32_t ky0 = y + 3 + stag[4 - c];
        for (int32_t r = 0; r < 3; r++) {
            bool hi = ((uint32_t)(4 - c) == (wave_col % 5U));
            uint16_t kc = hi ? rb[(c + r + (int32_t)(anim_f / 2U) + 3) % 6] : c_dim;
            px_rect(kx, ky0 + r * 3, 2, 2, kc);
        }
    }
    px_rect(x + 50, y + 16, 3, 2, c_grn);
    px_rect(x + 54, y + 15, 3, 2, c_grn);

    /* Bottom RF legend inside card */
    px_text(x + 6, y + 22, "L", c_cyn);
    for (int32_t d = 0; d < 3; d++) {
        px_set(x + 13 + d * 4, y + 24, ((uint32_t)d == rf_step) ? c_cyn : c_dim);
        px_set(x + 54 - d * 4, y + 24, ((uint32_t)d == rf_step) ? c_grn : c_dim);
    }
    px_text(x + 28, y + 22, "MAC", c_crm);
    px_text(x + 59, y + 22, "R", c_grn);
}

/* Classic 6-color Macintosh rainbow progress bar with animated diagonal barber-pole sheen */
static void draw_mac_rainbow_progress(int32_t x, int32_t y, int32_t w, int32_t h, int32_t pct,
                                      uint32_t anim_f, bool draw_ticks) {
    const uint16_t c_ink = RGB565(0x18, 0x1A, 0x1E);
    const uint16_t c_wht = RGB565(0xF8, 0xF5, 0xEB);
    const uint16_t c_trk = RGB565(0xE2, 0xDC, 0xCB);
    const uint16_t c_shd = RGB565(0x9A, 0x94, 0x84);
    const uint16_t rb[6] = {
        RGB565(0x61, 0xBB, 0x46), RGB565(0xFD, 0xB8, 0x27), RGB565(0xF5, 0x82, 0x1F),
        RGB565(0xE0, 0x3A, 0x3E), RGB565(0x96, 0x3D, 0x97), RGB565(0x00, 0x9D, 0xDC),
    };
    const uint16_t rb_hi[6] = {
        RGB565(0x9A, 0xE2, 0x82), RGB565(0xFE, 0xDB, 0x7A), RGB565(0xFB, 0xB4, 0x74),
        RGB565(0xF4, 0x88, 0x8B), RGB565(0xC8, 0x86, 0xC9), RGB565(0x66, 0xCA, 0xF0),
    };

    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;

    if (draw_ticks) {
        for (int32_t q = 1; q <= 3; q++) {
            int32_t tx = x + (w * q) / 4;
            px_set(tx, y - 2, c_shd);
            px_set(tx, y + h + 1, c_shd);
        }
    }

    px_rect(x, y, w, h, c_wht);
    px_rect_outline(x, y, w, h, c_ink);
    int32_t ix = x + 2;
    int32_t iy = y + 2;
    int32_t iw = w - 4;
    int32_t ih = h - 4;
    px_rect(ix, iy, iw, ih, c_trk);

    int32_t fill_w = (pct * iw + 50) / 100;
    for (int32_t fx = 0; fx < fill_w; fx++) {
        int32_t seg = (fx * 6) / iw;
        if (seg > 5) seg = 5;
        for (int32_t fy = 0; fy < ih; fy++) {
            bool sheen = (((fx + fy - (int32_t)anim_f) % 6 + 6) % 6) == 0;
            uint16_t c = (fx == fill_w - 1 && pct < 100) ? c_wht : (sheen ? rb_hi[seg] : rb[seg]);
            px_set(ix + fx, iy + fy, c);
        }
    }
}

void sofle_art_render_boot_splash(const struct sofle_art_splash_ctx *ctx) {
    const uint16_t c_ink = RGB565(0x18, 0x1A, 0x1E);
    const uint16_t c_wht = RGB565(0xF8, 0xF5, 0xEB);
    const uint16_t c_bg = RGB565(0xE9, 0xE5, 0xD5);
    const uint16_t c_shd = RGB565(0x9A, 0x94, 0x84);
    const uint16_t c_crt = RGB565(0xD8, 0xE8, 0xEC);
    const uint16_t c_glass = RGB565(0x08, 0x0D, 0x16);
    const uint16_t c_cyn = RGB565(0x38, 0xBD, 0xF8);
    const uint16_t c_grn = RGB565(0x34, 0xD3, 0x99);
    const uint16_t c_blu = RGB565(0x00, 0x9D, 0xDC);
    const uint16_t rb[6] = {
        RGB565(0x61, 0xBB, 0x46), RGB565(0xFD, 0xB8, 0x27), RGB565(0xF5, 0x82, 0x1F),
        RGB565(0xE0, 0x3A, 0x3E), RGB565(0x96, 0x3D, 0x97), RGB565(0x00, 0x9D, 0xDC),
    };

    int64_t elapsed = (ctx->elapsed_ms < 0) ? 0 : ctx->elapsed_ms;
    int64_t total_ms = (ctx->total_ms > 480) ? ctx->total_ms : 3600;
    int64_t load_ms = total_ms - 480;
    int32_t pct = (elapsed >= load_ms) ? 100 : (int32_t)((elapsed * 100LL) / load_ms);
    if (pct < 0) {
        pct = 0;
    } else if (pct > 100) {
        pct = 100;
    }
    uint32_t anim_f = (uint32_t)(elapsed / 64LL);

    /* 1. Classic System 1.0 Desktop Backdrop + Menu Bar */
    draw_mac_splash_backdrop(ctx, "84");

    /* 2. Classic Startup Window (x=5..154, y=14..115) */
    const int32_t wx = 5, wy = 14, ww = 150, wh = 102;
    px_rect(wx + 2, wy + 2, ww, wh, c_ink);
    px_rect(wx, wy, ww, wh, c_wht);
    px_rect_outline(wx, wy, ww, wh, c_ink);

    /* Pinstripe Title Bar + Close Box */
    for (int32_t py = wy + 2; py <= wy + 8; py += 2) {
        px_hline(wx + 2, py, ww - 4, c_ink);
    }
    px_rect(wx + 4, wy + 2, 7, 7, c_wht);
    px_rect_outline(wx + 5, wy + 3, 5, 5, c_ink);
    const char *wtitle = "SOFLE 84";
    int32_t wtw = px_text_w(wtitle);
    int32_t wtx = wx + (ww - wtw) / 2;
    px_rect(wtx - 3, wy + 1, wtw + 6, 9, c_wht);
    px_text(wtx, wy + 3, wtitle, c_ink);
    px_hline(wx, wy + 10, ww, c_ink);

    /* 6-Color Apple Rainbow Ribbon flush edge-to-edge beneath title bar */
    for (int32_t xx = 0; xx < ww - 2; xx++) {
        int32_t seg = (xx * 6) / (ww - 2);
        if (seg > 5) seg = 5;
        px_vline(wx + 1 + xx, wy + 11, 2, rb[seg]);
    }

    /* 3. Determine synchronized 10-step filmstrip index (matches Sofle L P1..P10 & R P11..P20) */
    int32_t idx = 0;
    int32_t slide_x = 0;
    if (elapsed < 220) {
        idx = 0;
        slide_x = (int32_t)(((220 - elapsed) * 16LL) / 220);
    } else {
        int64_t reel_ms = elapsed - 220;
        const int64_t slot_ms = 290;
        idx = (int32_t)(reel_ms / slot_ms);
        if (idx > 9) {
            idx = 9;
        }
        int64_t in_slot = reel_ms - (int64_t)idx * slot_ms;
        if (in_slot < 55 && idx > 0) {
            slide_x = (int32_t)(((55 - in_slot) * 12LL) / 55);
        }
    }
    uint8_t left_p = (uint8_t)idx;
    uint8_t right_p = (uint8_t)(10 + idx);

    /* 4. Twin OLED Theme Thumbnail Cards (Left: P1..P10, Right: P11..P20) */
    for (int32_t side = 0; side < 2; side++) {
        int32_t cx = (side == 0) ? 10 : 116;
        int32_t cy = 29;
        uint8_t pid = (side == 0) ? left_p : right_p;
        uint16_t accent = (side == 0) ? c_cyn : c_grn;

        px_rect(cx, cy, 34, 49, c_bg);
        px_rect_outline(cx, cy, 34, 49, c_ink);
        /* Dark OLED glass panel (32x35) */
        px_rect(cx + 1, cy + 1, 32, 35, c_glass);
        draw_splash_oled_thumb_24x24(cx + 5 + slide_x, cy + 3, pid, anim_f, cx + 2, cx + 32);

        /* 10-step filmstrip index dots */
        for (int32_t i = 0; i < 10; i++) {
            int32_t dx = cx + 2 + i * 3;
            if (i == idx) {
                px_rect(dx, cy + 30, 2, 4, accent);
            } else if (i < idx) {
                px_rect(dx, cy + 32, 2, 2, c_wht);
            } else {
                px_set(dx, cy + 33, RGB565(0x47, 0x55, 0x69));
            }
        }
        px_hline(cx, cy + 36, 34, c_ink);
        const char *lbl = splash_oled_short[pid];
        int32_t lw = px_text_w(lbl);
        px_text(cx + (34 - lw) / 2, cy + 40, lbl, c_ink);
    }

    /* 5. Center Hero: Happy Mac + Compact L/R Icons + Glowing Miniature Sofle Split Kit */
    uint16_t cm[128];
    cmap_init(cm);
    cm['K'] = c_ink; cm['W'] = c_bg; cm['P'] = c_crt; cm['S'] = c_shd;
    bool blink = ((anim_f % 26U) == 0U);
    px_blit(48, 29, blink ? SPR_HAPPY_MAC_BLINK : SPR_HAPPY_MAC, ARRAY_SIZE(SPR_HAPPY_MAC), cm,
            false);
    px_text(68, 31, "SOFLE", c_ink);
    px_rect(68, 40, 4, 3, c_cyn);
    px_text(74, 39, "L", c_ink);
    px_rect(82, 40, 4, 3, c_grn);
    px_text(88, 39, "R", c_ink);
    px_text(97, 39, "84", c_blu);

    draw_splash_mini_sofle_card(46, 48, anim_f, ctx->usb_powered);

    /* 6. Lower Macintosh Rainbow Progress Panel (Y=80..113) */
    for (int32_t x = 10; x < 150; x += 2) {
        px_set(x, 80, c_shd);
    }

    const char *stage = (pct >= 100) ? "OK"
                        : (pct >= 72) ? "RF"
                        : (pct >= 35) ? "OLED"
                                      : "BOOT";
    px_text(10, 84, stage, (pct >= 100) ? RGB565(0x0E, 0x7A, 0x56) : c_ink);

    if (pct >= 100) {
        px_rect(127, 82, 23, 9, c_ink);
        px_text(131, 84, "100%", c_wht);
    } else {
        char pbuf[8];
        snprintf(pbuf, sizeof(pbuf), "%u%%", (unsigned)pct);
        int32_t pw = px_text_w(pbuf);
        px_text(150 - pw, 84, pbuf, c_ink);
    }

    draw_mac_rainbow_progress(10, 93, 140, 10, pct, anim_f, true);

    /* Footer visual L/D/R indicator dots + compact power readout */
    px_rect(10, 108, 4, 3, ctx->batt_l_valid ? c_cyn : c_shd);
    px_rect(17, 108, 4, 3, c_blu);
    px_rect(24, 108, 4, 3, ctx->batt_r_valid ? c_grn : c_shd);
    char fbuf[16];
    snprintf(fbuf, sizeof(fbuf), "D%u %s", (unsigned)ctx->batt_dongle,
             ctx->usb_powered ? "USB" : "BAT");
    int32_t fw = px_text_w(fbuf);
    px_text(150 - fw, 107, fbuf, c_ink);
}

/* ============================================================================
 * Apple OOBE Style Cursive "hello." & Calligraphy "你好" Shallow-Wake Engine
 *   - Pure fixed-point Catmull-Rom spline calligraphy (0 float, 0 extra RAM)
 *   - Variable-width pressure-sensitive glowing brush w/ soft anti-aliased halo
 *   - Alternates Apple cursive "hello." (even wakes) & flowing "你好" (odd wakes)
 * ============================================================================ */

struct calli_pt {
    uint8_t x;
    uint8_t y;
};

struct calli_stroke {
    uint8_t start;
    uint8_t count;
    uint8_t is_dot;
};

static const struct calli_pt hello_pts[] = {
    /* h: graceful rising lead-in -> tall slender loop -> lush downstroke -> arch -> exit */
    {16, 54}, {24, 46}, {34, 32}, {37, 21}, {31, 19}, {26, 28},
    {22, 49}, {19, 73}, {20, 74},
    {24, 62}, {31, 51}, {37, 51}, {40, 59}, {38, 70}, {42, 74},
    /* e: diagonal sweep -> airy loop -> round belly -> exit */
    {51, 66}, {60, 56}, {60, 49}, {54, 48}, {48, 55}, {48, 66}, {55, 74}, {64, 71},
    /* l1: tall open ascender loop -> slanted stem -> lower curve */
    {72, 56}, {80, 35}, {83, 21}, {77, 19}, {71, 28}, {68, 49}, {67, 68}, {73, 74}, {81, 71},
    /* l2: parallel tall open ascender loop -> slanted stem -> lower curve */
    {89, 56}, {97, 35}, {100, 21}, {94, 19}, {88, 28}, {85, 49}, {85, 68}, {91, 74}, {99, 70},
    /* o: smooth clockwise-into-top entry -> full clean oval -> iconic ribbon exit tail */
    {106, 59}, {112, 50}, {120, 50}, {124, 58}, {120, 71}, {111, 74},
    {105, 66}, {108, 55}, {116, 50}, {123, 56}, {132, 58}, {139, 53},
    /* Finishing period '.' */
    {142, 71}, {143, 71},
};

static const struct calli_stroke hello_strokes[] = {
    {0, 53, 0},
    {53, 2, 1},
};

static const struct calli_pt nihao_pts[] = {
    /* 你: 1.亻撇 (0..3) */
    {43, 25}, {37, 39}, {30, 50}, {23, 58},
    /* 2.亻竖 (4..6) */
    {35, 44}, {35, 63}, {35, 82},
    /* 3.尔上撇 (7..9) */
    {56, 24}, {52, 35}, {45, 46},
    /* 4.尔横钩 (10..15) */
    {51, 36}, {63, 34}, {72, 33}, {74, 34}, {72, 37}, {68, 45},
    /* 5.尔竖钩 (16..21) */
    {59, 43}, {59, 63}, {59, 80}, {59, 83}, {57, 81}, {52, 76},
    /* 6.尔左点 (22..24) */
    {50, 56}, {47, 65}, {43, 72},
    /* 7.尔右点 (25..27) */
    {67, 56}, {71, 64}, {76, 72},
    /* 好: 8.女撇点 (28..34) */
    {97, 26}, {92, 43}, {88, 57}, {87, 60}, {90, 62}, {98, 68}, {107, 76},
    /* 9.女撇 (35..38) */
    {106, 43}, {101, 59}, {94, 72}, {84, 82},
    /* 10.女提横 (39..41) */
    {83, 52}, {96, 48}, {110, 44},
    /* 11.子横撇 (42..47) */
    {114, 31}, {125, 30}, {132, 30}, {134, 31}, {131, 35}, {121, 45},
    /* 12.子弯钩 (48..54) */
    {121, 45}, {126, 58}, {126, 72}, {124, 81}, {122, 83}, {119, 82}, {114, 77},
    /* 13.子长横 (55..57) */
    {108, 57}, {123, 56}, {139, 56},
};

static const struct calli_stroke nihao_strokes[] = {
    {0, 4, 0},  {4, 3, 0},  {7, 3, 0},  {10, 6, 0}, {16, 6, 0}, {22, 3, 0}, {25, 3, 0},
    {28, 7, 0}, {35, 4, 0}, {39, 3, 0}, {42, 6, 0}, {48, 7, 0}, {55, 3, 0},
};

static uint16_t calli_sample_pal(const uint16_t *pal, int32_t count, int32_t u_q8) {
    int32_t u = CLAMP(u_q8, 0, 256);
    int32_t pos = u * (count - 1);
    int32_t idx = pos >> 8;
    if (idx >= count - 1) {
        return pal[count - 1];
    }
    return rgb565_lerp(pal[idx], pal[idx + 1], pos & 255, 256);
}

static inline int32_t catmull_rom_q4(int32_t p0, int32_t p1, int32_t p2, int32_t p3,
                                     int32_t t, int32_t steps) {
    /* Exact integer Catmull-Rom: returns coordinate scaled by 16 (Q4) */
    int32_t s = steps;
    int32_t s2 = s * s;
    int32_t s3 = s2 * s;
    int32_t t2 = t * t;
    int32_t t3 = t2 * t;
    int32_t a = 2 * p1;
    int32_t b = (-p0 + p2);
    int32_t c = (2 * p0 - 5 * p1 + 4 * p2 - p3);
    int32_t d = (-p0 + 3 * p1 - 3 * p2 + p3);
    int64_t num = (int64_t)a * s3 + (int64_t)b * t * s2 + (int64_t)c * t2 * s + (int64_t)d * t3;
    return (int32_t)((num * 8LL) / (int64_t)s3);
}

static void draw_calli_dab(int32_t fx_q4, int32_t fy_q4, int32_t rad_q4, uint16_t col,
                           int32_t sheen8) {
    int32_t r_outer = rad_q4 + 34; /* +2.1 logical px soft glowing aura */
    int32_t rx_i = (r_outer + 15) >> 4;
    int32_t cx_i = fx_q4 >> 4;
    int32_t cy_i = fy_q4 >> 4;
    int32_t x0 = MAX(0, cx_i - rx_i);
    int32_t x1 = MIN(SPLASH_W - 1, cx_i + rx_i);
    int32_t y0 = MAX(0, cy_i - rx_i);
    int32_t y1 = MIN(SPLASH_H - 1, cy_i + rx_i);

    int32_t r_core = (rad_q4 * 9) >> 4;
    int32_t r_core2 = r_core * r_core;
    int32_t r_mid2 = rad_q4 * rad_q4;
    int32_t r_aa = rad_q4 + 17;
    int32_t r_aa2 = r_aa * r_aa;
    int32_t r_out2 = r_outer * r_outer;

    uint16_t core_col = rgb565_lerp(col, RGB565(0xFF, 0xFF, 0xFF), 3 + ((sheen8 * 5) >> 3), 8);
    uint16_t body_col = (sheen8 > 0) ? rgb565_lerp(col, RGB565(0xFF, 0xFF, 0xFF), sheen8 >> 1, 8) : col;

    for (int32_t y = y0; y <= y1; y++) {
        int32_t dy = (y << 4) - fy_q4;
        int32_t dy2 = dy * dy;
        for (int32_t x = x0; x <= x1; x++) {
            int32_t dx = (x << 4) - fx_q4;
            int32_t d2 = dx * dx + dy2;
            if (d2 <= r_core2) {
                stage_fb[y * SPLASH_W + x] = core_col;
            } else if (d2 <= r_mid2) {
                stage_fb[y * SPLASH_W + x] = body_col;
            } else if (d2 <= r_aa2) {
                int32_t a = 5 - ((d2 - r_mid2) * 4) / MAX(1, r_aa2 - r_mid2);
                px_blend(x, y, body_col, CLAMP(a, 1, 6));
            } else if (d2 <= r_out2) {
                int32_t a = 2 - ((d2 - r_aa2) * 2) / MAX(1, r_out2 - r_aa2);
                if (a > 0) {
                    px_blend(x, y, col, a);
                }
            }
        }
    }
}

void sofle_art_render_wake_splash(const struct sofle_art_splash_ctx *ctx) {
    fb_w = SPLASH_W;
    fb_clip_h = SPLASH_H;

    int64_t elapsed = (ctx->elapsed_ms < 0) ? 0 : ctx->elapsed_ms;
    int64_t draw_dur = (ctx->total_ms > 500) ? (ctx->total_ms - 510) : 1020; /* ~1140 ms */
    bool is_nihao = ((ctx->wake_style & 1U) != 0U);

    /* 1. Velvety Apple Dark Obsidian + Soft Shifting Aurora Bokeh Backdrop */
    int32_t bloom_q8 = (int32_t)CLAMP((elapsed * 256LL) / 260LL, 0LL, 256LL);
    int32_t drift_a = (int32_t)((elapsed * 128LL) / MAX(1LL, ctx->total_ms)) & 255;
    int32_t ox1 = 44 + ((sin256(drift_a) * 14) >> 7);
    int32_t oy1 = 42 + ((cos256(drift_a) * 8) >> 7);
    int32_t ox2 = 116 - ((sin256(drift_a) * 12) >> 7);
    int32_t oy2 = 62 - ((cos256(drift_a) * 8) >> 7);
    const int32_t ox3 = 80, oy3 = 50;

    int32_t c1r = is_nihao ? 14 : 78,  c1g = is_nihao ? 80 : 22, c1b = is_nihao ? 106 : 102;
    int32_t c2r = is_nihao ? 20 : 16,  c2g = is_nihao ? 96 : 82, c2b = is_nihao ? 72 : 126;
    int32_t c3r = is_nihao ? 102 : 124, c3g = is_nihao ? 36 : 30, c3b = is_nihao ? 92 : 70;

    for (int32_t y = 0; y < SPLASH_H; y++) {
        uint16_t *row = &stage_fb[y * SPLASH_W];
        int32_t base_b = 18 + (y >> 4);
        int32_t dy1 = y - oy1, dy2 = y - oy2, dy3 = y - oy3;
        int32_t dy1_2 = dy1 * dy1, dy2_2 = dy2 * dy2, dy3_2 = dy3 * dy3;
        for (int32_t x = 0; x < SPLASH_W; x++) {
            int32_t r = 7, g = 10, b = base_b;
            int32_t dx1 = x - ox1;
            int32_t d1 = dx1 * dx1 + dy1_2;
            if (d1 < 3600) {
                int32_t w = (3600 - d1) >> 5; /* 0..112 */
                int32_t w2 = ((w * w) >> 8) * bloom_q8 >> 8; /* 0..49 */
                r += (c1r * w2) >> 7;
                g += (c1g * w2) >> 7;
                b += (c1b * w2) >> 7;
            }
            int32_t dx2 = x - ox2;
            int32_t d2 = dx2 * dx2 + dy2_2;
            if (d2 < 3600) {
                int32_t w = (3600 - d2) >> 5;
                int32_t w2 = ((w * w) >> 8) * bloom_q8 >> 8;
                r += (c2r * w2) >> 7;
                g += (c2g * w2) >> 7;
                b += (c2b * w2) >> 7;
            }
            int32_t dx3 = x - ox3;
            int32_t d3 = dx3 * dx3 + dy3_2;
            if (d3 < 2800) {
                int32_t w = (2800 - d3) >> 5; /* 0..87 */
                int32_t w2 = ((w * w) >> 9) * bloom_q8 >> 8; /* 0..15 */
                r += (c3r * w2) >> 7;
                g += (c3g * w2) >> 7;
                b += (c3b * w2) >> 7;
            }
            row[x] = RGB565(MIN(255, r), MIN(255, g), MIN(255, b));
        }
    }

    /* 2. Select Calligraphy Table & Apple Liquid-Rainbow Ink Palette */
    static const uint16_t pal_hello[6] = {
        RGB565(0xFF, 0x5E, 0x7E), RGB565(0xFF, 0xA5, 0x3E), RGB565(0xFF, 0xE0, 0x5C),
        RGB565(0x34, 0xD3, 0x99), RGB565(0x38, 0xBD, 0xF8), RGB565(0xA8, 0x84, 0xFC),
    };
    static const uint16_t pal_nihao[5] = {
        RGB565(0x38, 0xD6, 0xF8), RGB565(0x34, 0xD3, 0x99), RGB565(0xFD, 0xE0, 0x47),
        RGB565(0xFB, 0x71, 0x85), RGB565(0xC0, 0x84, 0xFC),
    };

    const struct calli_pt *pts = is_nihao ? nihao_pts : hello_pts;
    const struct calli_stroke *strokes = is_nihao ? nihao_strokes : hello_strokes;
    int32_t n_strokes = is_nihao ? (int32_t)ARRAY_SIZE(nihao_strokes)
                                 : (int32_t)ARRAY_SIZE(hello_strokes);
    const uint16_t *pal = is_nihao ? pal_nihao : pal_hello;
    int32_t pal_n = is_nihao ? 5 : 6;

    /* Compute total uniform arc-sampled dabs across all strokes */
    int32_t total_dabs = 0;
    for (int32_t si = 0; si < n_strokes; si++) {
        int32_t st = strokes[si].start;
        int32_t cnt = strokes[si].count;
        for (int32_t i = 0; i < cnt - 1; i++) {
            int32_t dx = iabs32((int32_t)pts[st + i + 1].x - (int32_t)pts[st + i].x);
            int32_t dy = iabs32((int32_t)pts[st + i + 1].y - (int32_t)pts[st + i].y);
            int32_t approx = MAX(dx, dy) + (MIN(dx, dy) >> 1);
            int32_t steps = MAX(3, approx);
            total_dabs += steps + ((i == cnt - 2) ? 1 : 0);
        }
    }

    /* Smooth S-curve stroke progress across [110 .. draw_dur] ms, then specular sheen sweep */
    int32_t prog_q10 = 0;
    if (elapsed > 90) {
        int64_t lin = ((elapsed - 90) * 1024LL) / MAX(1LL, draw_dur - 90);
        prog_q10 = (int32_t)CLAMP(lin, 0LL, 1024LL);
    }
    int32_t max_dabs = (total_dabs * prog_q10) >> 10;
    if (elapsed > 90 && max_dabs < 1) {
        max_dabs = 1;
    }

    /* Diagonal white specular sheen sweeps across completed calligraphy after drawing finishes */
    int32_t sheen_x = -999;
    if (elapsed >= draw_dur) {
        int64_t sh_t = elapsed - draw_dur;
        sheen_x = -12 + (int32_t)((sh_t * 176LL) / 280LL);
    }

    int32_t base_r_q4 = is_nihao ? 23 : 24; /* 1.44 .. 1.50 logical px */
    int32_t down_k_q4 = is_nihao ? 10 : 12; /* lush downstroke swell */

    int32_t dab_idx = 0;
    int32_t tip_x_q4 = -1, tip_y_q4 = -1;

    for (int32_t si = 0; si < n_strokes && dab_idx < max_dabs; si++) {
        int32_t st = strokes[si].start;
        int32_t cnt = strokes[si].count;
        bool is_dot = (strokes[si].is_dot != 0U);

        /* Count samples in this stroke for natural entry/exit pressure taper */
        int32_t stroke_dabs = 0;
        for (int32_t i = 0; i < cnt - 1; i++) {
            int32_t dx = iabs32((int32_t)pts[st + i + 1].x - (int32_t)pts[st + i].x);
            int32_t dy = iabs32((int32_t)pts[st + i + 1].y - (int32_t)pts[st + i].y);
            int32_t approx = MAX(dx, dy) + (MIN(dx, dy) >> 1);
            stroke_dabs += MAX(3, approx) + ((i == cnt - 2) ? 1 : 0);
        }

        int32_t local_idx = 0;
        int32_t prev_x_q4 = (int32_t)pts[st].x << 4;
        int32_t prev_y_q4 = (int32_t)pts[st].y << 4;

        for (int32_t i = 0; i < cnt - 1 && dab_idx < max_dabs; i++) {
            int32_t i0 = st + MAX(0, i - 1);
            int32_t i1 = st + i;
            int32_t i2 = st + i + 1;
            int32_t i3 = st + MIN(cnt - 1, i + 2);
            int32_t dx = iabs32((int32_t)pts[i2].x - (int32_t)pts[i1].x);
            int32_t dy = iabs32((int32_t)pts[i2].y - (int32_t)pts[i1].y);
            int32_t approx = MAX(dx, dy) + (MIN(dx, dy) >> 1);
            int32_t steps = MAX(3, approx);
            int32_t s_end = steps + ((i == cnt - 2) ? 1 : 0);

            for (int32_t s = 0; s < s_end && dab_idx < max_dabs; s++) {
                int32_t fx_q4 = catmull_rom_q4(pts[i0].x, pts[i1].x, pts[i2].x, pts[i3].x, s, steps);
                int32_t fy_q4 = catmull_rom_q4(pts[i0].y, pts[i1].y, pts[i2].y, pts[i3].y, s, steps);

                int32_t ddx = fx_q4 - prev_x_q4;
                int32_t ddy = fy_q4 - prev_y_q4;
                int32_t mag = MAX(1, MAX(iabs32(ddx), iabs32(ddy)) + (MIN(iabs32(ddx), iabs32(ddy)) >> 1));
                int32_t down_q8 = (ddy > 0) ? ((ddy << 8) / mag) : 0;

                int32_t u_glob_q8 = (dab_idx << 8) / MAX(1, total_dabs - 1);
                uint16_t col = calli_sample_pal(pal, pal_n, u_glob_q8);

                int32_t rad_q4;
                if (is_dot) {
                    rad_q4 = 34; /* 2.12 logical px dot */
                } else {
                    int32_t u_loc_q8 = (local_idx << 8) / MAX(1, stroke_dabs - 1);
                    int32_t taper_q8 = 256;
                    if (u_loc_q8 < 22) {
                        taper_q8 = 200 + (u_loc_q8 * 56) / 22;
                    } else if (u_loc_q8 > 210) {
                        taper_q8 = 256 - ((u_loc_q8 - 210) * 108) / 46;
                    }
                    int32_t r_raw = base_r_q4 + ((down_k_q4 * down_q8) >> 8);
                    rad_q4 = (r_raw * taper_q8) >> 8;
                }

                int32_t sheen8 = 0;
                if (sheen_x > -500) {
                    int32_t diag = (fx_q4 >> 4) - ((fy_q4 >> 4) / 3);
                    int32_t ds = iabs32(diag - sheen_x);
                    if (ds < 14) {
                        sheen8 = ((14 - ds) * 8) / 14;
                    }
                }

                draw_calli_dab(fx_q4, fy_q4, rad_q4, col, sheen8);
                tip_x_q4 = fx_q4;
                tip_y_q4 = fy_q4;
                prev_x_q4 = fx_q4;
                prev_y_q4 = fy_q4;
                local_idx++;
                dab_idx++;
            }
        }
    }

    /* 3. Live Glowing White-Hot Stylus Nib + 4-Point Cross Sparkle while drawing */
    if (prog_q10 > 0 && prog_q10 < 1018 && tip_x_q4 >= 0) {
        draw_calli_dab(tip_x_q4, tip_y_q4, 28, RGB565(0xFF, 0xFF, 0xFF), 8);
        int32_t tx = tip_x_q4 >> 4;
        int32_t ty = tip_y_q4 >> 4;
        for (int32_t k = -5; k <= 5; k++) {
            int32_t a = 7 - iabs32(k);
            if (a > 0) {
                px_blend(tx + k, ty, RGB565(0xFF, 0xFF, 0xFF), a);
                px_blend(tx, ty + k, RGB565(0xFF, 0xFF, 0xFF), a);
            }
        }
    }

    /* 4. Minimal Apple Wake Status Strip (fades in subtly at bottom, zero clutter!) */
    if (elapsed >= 280) {
        int32_t fa = (int32_t)CLAMP(((elapsed - 280) * 8LL) / 360LL, 1LL, 8LL);
        uint16_t c_sub = rgb565_lerp(RGB565(0x10, 0x16, 0x26), RGB565(0x94, 0xA3, 0xB8), fa, 8);
        uint16_t c_acc = rgb565_lerp(RGB565(0x10, 0x16, 0x26),
                                     ctx->is_usb_transport ? RGB565(0x38, 0xBD, 0xF8)
                                                           : RGB565(0x60, 0xA5, 0xFA),
                                     fa, 8);

        /* Whisper-subtle top-left link indicator & top-right SOFLE MAC signature */
        px_circle_fill(10, 9, 2, c_acc);
        char tr[8];
        if (ctx->is_usb_transport) {
            snprintf(tr, sizeof(tr), "USB");
        } else {
            snprintf(tr, sizeof(tr), "BT%u", (unsigned)(ctx->bt_profile + 1U));
        }
        px_text(16, 7, tr, c_sub);
        const char *sig = "SOFLE";
        px_text(SPLASH_W - 8 - px_text_w(sig), 7, sig, c_sub);

        /* Centered battery readout (Y=100) */
        char lstr[8], rstr[8], fbuf[36];
        if (ctx->half_usb_l) {
            snprintf(lstr, sizeof(lstr), "CHG");
        } else if (ctx->batt_l_valid) {
            snprintf(lstr, sizeof(lstr), "%u", (unsigned)ctx->batt_l);
        } else {
            snprintf(lstr, sizeof(lstr), "--");
        }
        if (ctx->half_usb_r) {
            snprintf(rstr, sizeof(rstr), "CHG");
        } else if (ctx->batt_r_valid) {
            snprintf(rstr, sizeof(rstr), "%u", (unsigned)ctx->batt_r);
        } else {
            snprintf(rstr, sizeof(rstr), "--");
        }
        snprintf(fbuf, sizeof(fbuf), "D%u  L%s  R%s", (unsigned)ctx->batt_dongle, lstr, rstr);
        int32_t fw = px_text_w(fbuf);
        px_text((SPLASH_W - fw) / 2, 100, fbuf, c_sub);

        /* Sleek 80px centered Apple rainbow progress hairline (Y=111) */
        const int32_t bx = 40, bw = 80, by = 111;
        px_hline(bx, by, bw, RGB565(0x1E, 0x29, 0x3B));
        int32_t fill_w = (bw * prog_q10) >> 10;
        for (int32_t x = 0; x < fill_w; x++) {
            uint16_t bc = calli_sample_pal(pal, pal_n, (x << 8) / bw);
            px_set(bx + x, by, bc);
            px_blend(bx + x, by - 1, bc, 2);
            px_blend(bx + x, by + 1, bc, 2);
        }
    }
}

/* ============================================================================
 * 1000-Key Typing Milestone Full-Color HD Celebrations (8 Spectacles, 7.0s)
 *   - 160x120 native RGB565 scaled 2x nearest -> 320x240 full-screen IPS
 *   - Driven directly by elapsed_ms (0..7000 ms) for silky 15-18 FPS motion
 *   - Synchronized 1:1 with Left & Right Sofle OLED 7.0s milestone eggs,
 *     upgraded with atmospheric gradients, alpha-blended beams/glows, live
 *     water reflections, multi-tone pixel sprites & native 320x240 LVGL HUD!
 * ============================================================================ */

static const char *const egg_titles[SOFLE_EGG_COUNT] = {
    "FW", "TORN", "DRGN", "UFO", "METR", "RCKT", "WHAL", "NOVA",
};

static const uint32_t egg_accents[SOFLE_EGG_COUNT] = {
    0xFBBF24U, /* 1. Fireworks: festive gold */
    0x38BDF8U, /* 2. Tornado: storm lightning cyan */
    0xFB7185U, /* 3. Dragon: crimson dragonfire */
    0x34D399U, /* 4. UFO: tractor-beam emerald */
    0xFB923CU, /* 5. Meteors: molten amber */
    0x60A5FAU, /* 6. Rocket: orbital sky blue */
    0x22D3EEU, /* 7. Whale: bioluminescent aqua */
    0xA78BFAU, /* 8. Supernova: cosmic violet */
};

const char *sofle_art_egg_title(uint8_t kind) {
    if (kind >= 1U && kind <= SOFLE_EGG_COUNT) {
        return egg_titles[kind - 1U];
    }
    return "EGG";
}

uint32_t sofle_art_egg_accent_hex(uint8_t kind) {
    if (kind >= 1U && kind <= SOFLE_EGG_COUNT) {
        return egg_accents[kind - 1U];
    }
    return 0xFBBF24U;
}

/* ----------------------------------------------------------------------------
 * Egg 1: FIREWORKS — Grand Harbor Fireworks over Lit Skyline & Water Reflection
 * ---------------------------------------------------------------------------- */
static void draw_egg_fireworks(int64_t elapsed_ms) {
    fb_w = SPLASH_W;
    fb_clip_h = SPLASH_H;

    uint32_t tk = (uint32_t)(elapsed_ms / 50LL); /* 20 Hz fluid step */
    const uint16_t c_sky0 = RGB565(0x04, 0x07, 0x16);
    const uint16_t c_sky1 = RGB565(0x0C, 0x16, 0x36);
    const uint16_t c_sky2 = RGB565(0x22, 0x1C, 0x42);
    const uint16_t c_sea0 = RGB565(0x09, 0x12, 0x2B);
    const uint16_t c_sea1 = RGB565(0x03, 0x07, 0x14);
    const uint16_t c_wht  = RGB565(0xFF, 0xFF, 0xFF);
    const uint16_t c_bld  = RGB565(0x0D, 0x13, 0x22);
    const uint16_t c_bld2 = RGB565(0x16, 0x1E, 0x32);
    const uint16_t c_win1 = RGB565(0xFD, 0xD8, 0x6A);
    const uint16_t c_win2 = RGB565(0x38, 0xBD, 0xF8);

    px_vgrad_band(0, 56, c_sky0, c_sky1);
    px_vgrad_band(56, 98, c_sky1, c_sky2);
    px_vgrad_band(98, 120, c_sea0, c_sea1);

    /* Twinkling multi-color stars */
    static const uint8_t stars[][3] = {
        {12, 18, 0}, {32, 24, 1}, {58, 16, 2}, {84, 21, 0}, {108, 17, 1}, {136, 22, 2},
        {24, 42, 2}, {48, 36, 0}, {72, 44, 1}, {98, 34, 0}, {122, 40, 2}, {148, 32, 1},
        {14, 58, 1}, {62, 55, 0}, {116, 52, 2}, {144, 56, 0},
    };
    const uint16_t scols[3] = {c_wht, RGB565(0x93, 0xC5, 0xFD), RGB565(0xFE, 0xF0, 0x8A)};
    for (size_t i = 0; i < ARRAY_SIZE(stars); i++) {
        if (((tk / 3U + (uint32_t)i * 5U) % 11U) != 0U) {
            px_set(stars[i][0], stars[i][1], scols[stars[i][2]]);
        }
    }

    /* Glowing crescent moon (upper-left) */
    px_glow_disc(19, 28, 11, RGB565(0xFE, 0xF0, 0x8A), 2);
    px_circle_fill(19, 28, 5, RGB565(0xFE, 0xF3, 0xC7));
    px_circle_fill(21, 26, 4, rgb565_lerp(c_sky0, c_sky1, 28, 56));

    /* 6 Staggered Multi-Color Firework Launchers (each 1600 ms cycle) */
    static const uint16_t fw_pal[6][3] = {
        {RGB565(0xFF, 0x45, 0x60), RGB565(0xFF, 0xC8, 0x3D), RGB565(0xFF, 0xF5, 0xCC)},
        {RGB565(0x22, 0xD3, 0xEE), RGB565(0x60, 0xA5, 0xFA), RGB565(0xE0, 0xF7, 0xFF)},
        {RGB565(0xE8, 0x79, 0xF9), RGB565(0xA7, 0x8B, 0xFA), RGB565(0xFF, 0xD6, 0xF8)},
        {RGB565(0x34, 0xD3, 0x99), RGB565(0xBE, 0xF2, 0x64), RGB565(0xEC, 0xFD, 0xF5)},
        {RGB565(0xFB, 0x92, 0x3C), RGB565(0xFB, 0xBF, 0x24), RGB565(0xFF, 0xFA, 0xE0)},
        {RGB565(0xFB, 0x71, 0x85), RGB565(0x38, 0xBD, 0xF8), RGB565(0xFD, 0xE0, 0x47)},
    };
    static const uint8_t fw_cfg[6][4] = {
        {34, 34, 22, 0}, {122, 32, 23, 2}, {78, 28, 26, 5},
        {52, 46, 20, 8}, {104, 44, 21, 10}, {140, 38, 19, 13},
    };

    for (int b = 0; b < 6; b++) {
        int64_t cycle = 1600LL;
        int64_t t_off = elapsed_ms + (int64_t)fw_cfg[b][3] * 100LL;
        int32_t wave = (int32_t)(t_off / cycle);
        int32_t loc = (int32_t)(t_off % cycle);
        int32_t cx = (int32_t)fw_cfg[b][0] + (((wave * 11 + b * 7) % 19) - 9);
        int32_t cy = (int32_t)fw_cfg[b][1] + (((wave * 9 + b * 5) % 13) - 6);
        if (cx < 34) cx = 34;
        if (cx > 142) cx = 142;
        if (cy < 24) cy = 24;
        if (cy > 56) cy = 56;
        int32_t max_r = fw_cfg[b][2];
        uint16_t c_main = fw_pal[(b + wave) % 6][0];
        uint16_t c_mid  = fw_pal[(b + wave) % 6][1];
        uint16_t c_core = fw_pal[(b + wave) % 6][2];

        if (loc < 320) {
            /* Rising rocket streak */
            int32_t ry = 94 - ((94 - cy) * loc) / 320;
            px_line(cx, ry, cx, ry + 8, c_mid);
            px_set(cx, ry, c_wht);
            px_set(cx - 1, ry + 4, c_main);
            px_set(cx + 1, ry + 6, c_main);
        } else if (loc < 1420) {
            int32_t age = loc - 320; /* 0..1100 ms */
            int32_t r = (max_r * (age * 2 - (age * age) / 1100)) / 1100;
            if (r < 2) r = 2;
            int32_t droop = (age * age) / 110000; /* Gentle parabolic willow droop */

            /* Soft sky bloom flash right after burst */
            if (age < 380) {
                int32_t ga = 4 - (age * 3) / 380;
                px_glow_disc(cx, cy, r + 6, c_main, ga);
            }

            /* 16-ray chrysanthemum + inner contrasting ring */
            int32_t rays = 16;
            for (int i = 0; i < rays; i++) {
                int32_t a64 = i * 4 + (b & 1) * 2;
                int32_t dx = egg_cos64(a64);
                int32_t dy = egg_sin64(a64);
                int32_t x_out = cx + (dx * r) / 127;
                int32_t y_out = cy + (dy * r) / 127 + droop;
                int32_t r_in = (r * 58) / 100;
                int32_t x_in = cx + (dx * r_in) / 127;
                int32_t y_in = cy + (dy * r_in) / 127 + (droop / 2);

                if (age < 520) {
                    px_line(x_in, y_in, x_out, y_out, (i & 1) ? c_main : c_mid);
                    px_set(x_out, y_out, c_core);
                } else if (age < 920) {
                    if (((age / 60 + i) & 1) == 0) {
                        px_set(x_out, y_out, c_core);
                        px_set(x_out, y_out + 1, c_main);
                    } else {
                        px_set(x_out, y_out, c_mid);
                    }
                    px_set(x_in, y_in, c_main);
                } else if (((age / 50 + i) % 3) == 0) {
                    px_blend(x_out, y_out + 2, c_mid, 5);
                }
            }
            /* Inner festive double-ring peony + trailing golden glitter sparkles */
            if (age < 760) {
                int32_t ir = (r * 48) / 100;
                for (int i = 0; i < 12; i++) {
                    int32_t a64 = (i * 64) / 12 + 2;
                    px_set(cx + (egg_cos64(a64) * ir) / 127,
                           cy + (egg_sin64(a64) * ir) / 127 + droop / 3,
                           (i & 1) ? c_core : c_wht);
                }
            }
            if (age >= 420 && age < 1050) {
                /* Crackling golden glitter sparks drifting downward */
                for (int g = 0; g < 10; g++) {
                    int32_t a64 = (g * 7 + b * 5 + wave * 3) & 63;
                    int32_t gr = (r * (55 + (g * 17) % 45)) / 100;
                    int32_t gx = cx + (egg_cos64(a64) * gr) / 127;
                    int32_t gy = cy + (egg_sin64(a64) * gr) / 127 + droop + 1;
                    if (((age / 45 + g) % 3) == 0) {
                        px_set(gx, gy, c_wht);
                    }
                }
            }
            if (age < 180) {
                px_circle_fill(cx, cy, 3 - age / 70, c_wht);
            }

            /* Shimmering live firework color reflection onto harbor water! */
            int32_t refl_a = (age < 800) ? (5 - (age * 4) / 800) : 1;
            for (int32_t wy = 100; wy < 118; wy += 2) {
                int32_t rw = 4 + ((wy - 98) * r) / 26;
                int32_t wob = egg_sin64((int32_t)(tk * 2U) + wy * 5) / 36;
                px_blend_line(cx - rw + wob, wy, cx + rw + wob, wy, (wy & 2) ? c_mid : c_main,
                              refl_a);
            }
        }
    }

    /* Detailed 16-building metropolitan harbor skyline (y=68..97) + Radio Spire */
    static const uint8_t blds[][4] = {
        {0, 10, 14, 0},  {10, 9, 20, 1},  {19, 11, 13, 0}, {30, 8, 25, 1},
        {38, 12, 18, 0}, {50, 9, 28, 1},  {59, 11, 16, 0}, {70, 10, 22, 1},
        {80, 13, 30, 0}, {93, 9, 19, 1},  {102, 10, 24, 0},{112, 8, 15, 1},
        {120, 12, 26, 0},{132, 9, 17, 1}, {141, 10, 21, 0},{151, 9, 14, 1},
    };
    /* Tall glowing broadcast tower spire on central tower (x=86) */
    px_vline(86, 56, 14, RGB565(0x47, 0x55, 0x69));
    px_hline(84, 62, 5, RGB565(0x47, 0x55, 0x69));
    px_set(86, 55, ((tk / 6U) & 1U) ? RGB565(0xFF, 0x3B, 0x5C) : RGB565(0x7F, 0x1D, 0x1D));

    for (size_t i = 0; i < ARRAY_SIZE(blds); i++) {
        int32_t bx = blds[i][0], bw = blds[i][1], bh = blds[i][2];
        int32_t by = 98 - bh;
        uint16_t bc = blds[i][3] ? c_bld2 : c_bld;
        px_rect(bx, by, bw, bh, bc);
        px_hline(bx, by, bw, RGB565(0x28, 0x34, 0x4E));
        for (int32_t wy = by + 3; wy < 95; wy += 4) {
            for (int32_t wx = bx + 2; wx < bx + bw - 2; wx += 3) {
                uint32_t h = (uint32_t)(wx * 17 + wy * 31 + (int32_t)i * 13);
                if ((h % 3U) != 0U) {
                    bool alt = ((h + tk / 18U) % 9U) == 0U;
                    uint16_t wc = alt ? c_win2 : c_win1;
                    px_set(wx, wy, wc);
                    px_set(wx + 1, wy, wc);
                }
            }
        }
    }
    /* Harbor seawall + golden pier lights */
    px_hline(0, 98, SPLASH_W, RGB565(0x33, 0x41, 0x55));
    for (int32_t px = 4; px < SPLASH_W; px += 12) {
        px_set(px, 97, c_win1);
        px_blend(px, 99, c_win1, 4);
        px_blend(px, 101, c_win1, 2);
    }
}

/* ----------------------------------------------------------------------------
 * Egg 2: TORNADO — Supercell Funnel Vortex + Forked Lightning + Prairie
 * ---------------------------------------------------------------------------- */
static void draw_egg_tornado(int64_t elapsed_ms) {
    fb_w = SPLASH_W;
    fb_clip_h = SPLASH_H;

    int32_t tk = (int32_t)(elapsed_ms / 50LL); /* 0..140 */
    int32_t flash_phase = tk % 28;
    bool lightning = (flash_phase == 12 || flash_phase == 13 || flash_phase == 15);

    uint16_t c_sky0 = lightning ? RGB565(0x1E, 0x32, 0x52) : RGB565(0x09, 0x0E, 0x1A);
    uint16_t c_sky1 = lightning ? RGB565(0x3B, 0x55, 0x7A) : RGB565(0x1C, 0x28, 0x3E);
    uint16_t c_sky2 = lightning ? RGB565(0x52, 0x6A, 0x8A) : RGB565(0x33, 0x42, 0x57);
    px_vgrad_band(0, 48, c_sky0, c_sky1);
    px_vgrad_band(48, 98, c_sky1, c_sky2);

    /* Slanted wind-driven storm rain curtains across background */
    for (int r = 0; r < 26; r++) {
        int32_t rx = (r * 19 + tk * 5) % 160;
        int32_t ry = 26 + ((r * 23 + tk * 7) % 68);
        px_blend_line(rx, ry, rx - 3, ry + 5,
                      lightning ? RGB565(0xBA, 0xE6, 0xFD) : RGB565(0x47, 0x55, 0x69), 3);
    }

    /* Distant prairie hills & twilight ground (y=94..119) */
    for (int32_t x = 0; x < SPLASH_W; x++) {
        int32_t hy = 95 + (egg_sin64(x / 2 + 6) * 3) / 127;
        px_vline(x, hy, 120 - hy, RGB565(0x14, 0x1E, 0x1B));
        px_set(x, hy, RGB565(0x28, 0x3A, 0x32));
    }
    px_vgrad_band(103, 120, RGB565(0x18, 0x20, 0x19), RGB565(0x0D, 0x11, 0x0E));

    /* Tiny prairie barn on left & windmill silhouette on right for epic scale! */
    px_rect(10, 91, 14, 10, RGB565(0x45, 0x1B, 0x1E));
    px_line(9, 91, 17, 86, RGB565(0x6B, 0x24, 0x26));
    px_line(17, 86, 25, 91, RGB565(0x6B, 0x24, 0x26));
    px_rect(12, 89, 10, 2, RGB565(0x5C, 0x20, 0x24));
    px_rect(15, 95, 4, 6, RGB565(0xFB, 0xBF, 0x24)); /* Warm lit barn door */
    /* Right windmill silhouette */
    px_line(142, 100, 145, 84, RGB565(0x1E, 0x29, 0x3B));
    px_line(148, 100, 145, 84, RGB565(0x1E, 0x29, 0x3B));
    int32_t wa = (tk * 4) & 63;
    for (int b = 0; b < 4; b++) {
        int32_t ba = (wa + b * 16) & 63;
        px_line(145, 84, 145 + (egg_cos64(ba) * 6) / 127, 84 + (egg_sin64(ba) * 6) / 127,
                RGB565(0x64, 0x74, 0x8B));
    }

    /* Forked cloud-to-ground lightning bolt behind/beside funnel */
    if (lightning) {
        int32_t lx = ((tk / 28) & 1) ? 34 : 126;
        int32_t cur_x = lx;
        for (int32_t ly = 24; ly < 96; ly += 8) {
            int32_t nx = cur_x + ((((ly * 7 + tk * 3) % 13) - 6));
            px_blend_line(cur_x - 1, ly, nx - 1, ly + 8, RGB565(0x38, 0xBD, 0xF8), 5);
            px_blend_line(cur_x + 1, ly, nx + 1, ly + 8, RGB565(0x38, 0xBD, 0xF8), 5);
            px_line(cur_x, ly, nx, ly + 8, RGB565(0xFF, 0xFF, 0xFF));
            if (ly == 48) {
                px_line(nx, ly + 8, nx + (lx < 80 ? -12 : 12), ly + 22, RGB565(0xBA, 0xE6, 0xFD));
            }
            cur_x = nx;
        }
    }

    /* Sculpted 3D-shaded Supercell Funnel Vortex sweeping sinuously across prairie */
    int32_t cx_base = 80 + (egg_sin64(tk / 2) * 30) / 127;
    const uint16_t c_core = RGB565(0x16, 0x20, 0x30);
    const uint16_t c_mid  = RGB565(0x3A, 0x4D, 0x68);
    const uint16_t c_hi   = RGB565(0x94, 0xB0, 0xCE);
    const uint16_t c_rim  = RGB565(0xCB, 0xE4, 0xF8);

    for (int32_t y = 24; y <= 104; y++) {
        int32_t p = y - 24; /* 0..80 */
        /* Exponential-like funnel taper from broad mesocyclone top -> narrow whip base */
        int32_t inv = 80 - p;
        int32_t hw = 4 + (inv * inv * 30) / 6400;
        int32_t sway = (egg_sin64((p * 3) / 4 + tk * 2) * (6 + p / 6)) / 127;
        int32_t cx = cx_base + sway;

        /* Layered 3D cylindrical shading */
        px_hline(cx - hw, y, hw * 2 + 1, c_mid);
        int32_t core_w = (hw * 62) / 100;
        if (core_w > 1) {
            px_hline(cx - core_w / 2, y, core_w, c_core);
        }
        /* Highlight wind-shear leading edge */
        px_hline(cx - hw, y, MAX(1, hw / 3), lightning ? c_rim : c_hi);
        /* Spiraling condensation rings spinning rapidly around the funnel */
        if (((p + tk * 2) % 6) < 2) {
            int32_t band_off = (egg_sin64(p * 3 + tk * 5) * hw) / 200;
            px_hline(cx - hw + 1 + MAX(0, band_off), y, MAX(2, hw),
                     (((p + tk) & 2) == 0) ? c_rim : c_hi);
        }
    }

    /* Boiling dust & debris touchdown cloud at ground impact (y=96..110) */
    int32_t tx = cx_base + (egg_sin64(60 + tk * 2) * 19) / 127;
    px_glow_disc(tx, 103, 20, RGB565(0x6B, 0x52, 0x38), 6);
    for (int i = 0; i < 6; i++) {
        int32_t dx = tx - 14 + i * 6 + (egg_sin64(tk * 5 + i * 11) * 3) / 127;
        int32_t dy = 101 + (egg_cos64(tk * 4 + i * 13) * 3) / 127;
        px_circle_fill(dx, dy, 4 + (i & 1), (i & 1) ? RGB565(0x78, 0x5A, 0x3D) : RGB565(0x4E, 0x3B, 0x2A));
    }

    /* 20 swirling airborne debris chunks & sparks orbiting in 3D */
    for (int d = 0; d < 20; d++) {
        int32_t prog = (d * 19 + tk * 3) % 76;
        int32_t dy = 102 - prog;
        int32_t orbit_r = 8 + (prog * 24) / 76;
        int32_t ang = (tk * 6 + d * 9) & 63;
        int32_t dx = cx_base + (egg_cos64(ang) * orbit_r) / 127;
        uint16_t dc = (d % 4 == 0) ? RGB565(0xFB, 0xBF, 0x24)
                      : (d % 3 == 0) ? RGB565(0xB4, 0x7A, 0x4A)
                                     : RGB565(0xCB, 0xD5, 0xE1);
        px_rect(dx, dy, (d & 1) ? 2 : 1, 1, dc);
    }

    /* Billowing multi-layered dark supercell anvil clouds across top (y=0..28) */
    px_rect(0, 0, SPLASH_W, 18, RGB565(0x0E, 0x15, 0x24));
    for (int i = 0; i < 12; i++) {
        int32_t bx = (i * 15 + ((tk / 2) % 15)) - 6;
        int32_t by = 18 + (egg_sin64(i * 7 + tk) * 4) / 127;
        px_circle_fill(bx, by, 10 + (i & 3), lightning ? RGB565(0x3B, 0x52, 0x70) : RGB565(0x1C, 0x26, 0x38));
        px_circle_fill(bx, by - 3, 8 + (i & 1), RGB565(0x11, 0x19, 0x28));
        px_hline(bx - 5, by + 8, 10, lightning ? c_rim : RGB565(0x38, 0x4B, 0x66));
    }
}

/* ----------------------------------------------------------------------------
 * Egg 3: DRAGON — Round-Trip Armored Cosmic Dragon + Volumetric Plasma Breath
 * ---------------------------------------------------------------------------- */
static void draw_egg_dragon(int64_t elapsed_ms) {
    fb_w = SPLASH_W;
    fb_clip_h = SPLASH_H;

    int32_t tk = (int32_t)(elapsed_ms / 50LL); /* 0..140 */
    px_vgrad_band(0, 64, RGB565(0x04, 0x05, 0x12), RGB565(0x12, 0x0C, 0x2B));
    px_vgrad_band(64, 120, RGB565(0x12, 0x0C, 0x2B), RGB565(0x22, 0x12, 0x3B));

    /* Glowing cosmic nebula clouds */
    px_glow_disc(42, 48, 28, RGB565(0x93, 0x33, 0xEA), 2);
    px_glow_disc(112, 66, 30, RGB565(0x06, 0xB6, 0xD4), 2);

    /* Multi-color starfield */
    for (int i = 0; i < 34; i++) {
        int32_t sx = (i * 37 + 11) % 156 + 2;
        int32_t sy = (i * 29 + 17) % 92 + 6;
        if (((tk / 2 + i * 3) % 9) != 0) {
            uint16_t sc = (i % 5 == 0) ? RGB565(0x38, 0xBD, 0xF8)
                          : (i % 4 == 0) ? RGB565(0xFB, 0xBF, 0x24)
                                         : RGB565(0xE2, 0xE8, 0xF0);
            px_set(sx, sy, sc);
        }
    }

    /* Detailed Ringed Saturn Planet in upper-right sky */
    int32_t px0 = 132, py0 = 32;
    /* Back half of rings */
    for (int32_t a = 32; a < 64; a++) {
        int32_t rx = (egg_cos64(a) * 19) / 127;
        int32_t ry = (egg_sin64(a) * 5) / 127;
        int32_t tx = (rx * 9 - ry * 3) / 10;
        int32_t ty = (rx * 3 + ry * 9) / 10;
        px_set(px0 + tx, py0 + ty, RGB565(0xFB, 0xBF, 0x24));
    }
    /* Shaded planet sphere */
    for (int32_t dy = -9; dy <= 9; dy++) {
        for (int32_t dx = -9; dx <= 9; dx++) {
            if (dx * dx + dy * dy <= 81) {
                int32_t band = (dy + 9) / 3;
                uint16_t bc = (band & 1) ? RGB565(0xE6, 0xA2, 0x5C) : RGB565(0xC2, 0x7A, 0x45);
                if (dx + dy > 5) bc = RGB565(0x69, 0x3B, 0x2B);
                px_set(px0 + dx, py0 + dy, bc);
            }
        }
    }
    /* Front half of rings */
    for (int32_t a = 0; a < 32; a++) {
        int32_t rx = (egg_cos64(a) * 19) / 127;
        int32_t ry = (egg_sin64(a) * 5) / 127;
        int32_t tx = (rx * 9 - ry * 3) / 10;
        int32_t ty = (rx * 3 + ry * 9) / 10;
        px_set(px0 + tx, py0 + ty, RGB565(0xFE, 0xE2, 0x8A));
        px_set(px0 + tx, py0 + ty + 1, RGB565(0x38, 0xBD, 0xF8));
    }

    /* Jagged backlit alien mountain ridge along bottom (y=98..119) */
    for (int32_t x = 0; x < SPLASH_W; x++) {
        int32_t h1 = 104 - (iabs32((x % 32) - 16) / 2) - ((egg_sin64(x / 3) + 127) / 42);
        px_vline(x, h1, 120 - h1, RGB565(0x0D, 0x09, 0x1C));
        px_set(x, h1, RGB565(0x6D, 0x28, 0xD9));
    }

    /* Majestic 48x24 Winged Cosmic Dragon (SNES 16-bit style: horns, roaring fangs, huge wings, spade tail!) */
    static const char *const drg_up[24] = {
        "..........KK....................................",
        ".........KRRKK..................................",
        "........KRRORRKK................................",
        ".......KRRORRRRRKK...KK.........................",
        "......KRRORRRRRRRRKKKRRK............KK..KK......",
        "......KRRORRRRRRRRRKRRORK..........KYYKKYYK.....",
        ".......KRRORRRRRRRRKRRORRK........KKGGGGGGK.....",
        "........KRRORRRRRRRKRRORRRK......KLLGGGGGGGKK...",
        ".........KRRORRRRRRKRRORRRK.....KGGGGEWGGGGGGKK.",
        "..........KRRRRRRRRKRRRRRRK....KGGGGGKKGGGGGGNGK",
        "...........KRRRRRRRRRKKKKK....KGGGGGYYYYGGGGGGGK",
        "KKK.........KKKRRRRRGGKLLKK..KGGGGGGYYYYGGWGGWGK",
        "KRRKK.........KKGGGGGGGGGGKKKGGGGGGYYYYGGGGMMMK.",
        "KRRRRKK......KKGGGGGGGGGGGGGGGGGGGYYYYGGGGMMMKK.",
        ".KKKGGKK...KKGGGGGGGGGGGGGGGGGGGGYYYYGGGGGKKWGGK",
        "....KGGGKKKGGGGGGDDGGGGGGGGGGGGGYYYYGGGGGGGGGGGK",
        ".....KKGGGGGGGGGGDDGGGGGGGGGGGGYYYYGGGGGGKKKKKK.",
        ".......KKKGGGGGGGGGGGGGGGGGYYYYYYYYKKKKKK.......",
        "..........KKKKGGGGGGGGGYYYYKKKKKKK..............",
        "..............KGGKKGGGGGGK......................",
        ".............KGGK..KGGKGGK......................",
        "............KYYK....KYYKYYK.....................",
        "................................................",
        "................................................",
    };
    static const char *const drg_dn[24] = {
        "................................................",
        "................................................",
        "................................................",
        "................................................",
        "....................................KK..KK......",
        "...................................KYYKKYYK.....",
        "..................................KKGGGGGGK.....",
        ".................................KLLGGGGGGGKK...",
        "................................KGGGGEWGGGGGGKK.",
        "...............................KGGGGGKKGGGGGGNGK",
        "...................KKKKK......KGGGGGYYYYGGGGGGGK",
        "KKK.............KKKGGGGGLLKK.KGGGGGGYYYYGGWGGWGK",
        "KRRKK........KKKGGGGGGGGGGGGKGGGGGGYYYYGGGGMMMK.",
        "KRRRRKK....KKGGGGGGGGGGGGGGGGGGGGGYYYYGGGGMMMKK.",
        ".KKKGGKK..KGGGGGGGGGRRRRRRRGGGGGGYYYYGGGGGKKWGGK",
        "....KGGGKKGGGGGGGRRRRRORRRRRRGGGYYYYGGGGGGGGGGGK",
        ".....KKGGGGGGGRRRRRORRRRRRRRRRGGYYYGGGGGGKKKKKK.",
        ".......KKKKKKRRRRORRRRRKRRRRRRKYYYYKKKKKK.......",
        "...........KRRRRORRRRRK.KRRRRRK.................",
        "..........KRRRROORRRRK...KRRRK..................",
        ".........KRRRRORRRRRK.....KKK...................",
        "........KRRRRORRRKK.............................",
        ".......KRRRRRKKK................................",
        ".......KKKKKK...................................",
    };

    bool rev = (elapsed_ms >= 3500);
    int32_t leg = rev ? (int32_t)(elapsed_ms - 3500) : (int32_t)elapsed_ms; /* 0..3500 */
    int32_t dx = rev ? (164 - (leg * 214) / 3500) : (-48 + (leg * 214) / 3500);
    int32_t dy = (rev ? 46 : 38) + (egg_sin64(tk * 3) * 7) / 127;

    /* Volumetric 3-Layer Plasma Fire Breath shooting directly from open roaring jaws! */
    int32_t dir = rev ? -1 : 1;
    int32_t mx = rev ? (dx + 3) : (dx + 44);
    int32_t my = dy + 12;
    int32_t blen = 56 + (tk & 3) * 3;
    px_glow_disc(mx + dir * 16, my, 18, RGB565(0xFB, 0x92, 0x3C), 3);
    for (int32_t k = 0; k < blen; k++) {
        int32_t fx = mx + k * dir;
        if ((uint32_t)fx >= (uint32_t)SPLASH_W) continue;
        int32_t spread = 1 + (k * 10) / blen;
        int32_t wob = (egg_sin64(k * 5 + tk * 8) * (1 + k / 10)) / 127;
        int32_t fy = my + wob;
        /* Outer crimson plume */
        px_vline(fx, fy - spread, spread * 2 + 1, RGB565(0xDC, 0x26, 0x26));
        /* Mid orange-gold flame */
        int32_t ms = (spread * 66) / 100;
        if (ms > 0) {
            px_vline(fx, fy - ms, ms * 2 + 1, RGB565(0xFB, 0x92, 0x3C));
        }
        /* Inner white-yellow plasma core */
        int32_t cs = (spread * 38) / 100;
        if (k < (blen * 74) / 100) {
            px_vline(fx, fy - cs, cs * 2 + 1,
                     (k < blen / 3) ? RGB565(0xFF, 0xFF, 0xEE) : RGB565(0xFD, 0xE0, 0x47));
        }
        /* Dancing ember sparks around cone */
        if (((k + tk) % 5) == 0) {
            px_set(fx, fy - spread - 2 - (k & 1), RGB565(0xFE, 0xF0, 0x8A));
            px_set(fx, fy + spread + 2 + (k & 1), RGB565(0xFB, 0x71, 0x85));
        }
    }

    uint16_t cm[128];
    cmap_init(cm);
    cm['K'] = RGB565(0x0B, 0x0E, 0x16);
    cm['G'] = RGB565(0x10, 0xB9, 0x81);
    cm['D'] = RGB565(0x06, 0x7A, 0x56);
    cm['L'] = RGB565(0x6E, 0xE7, 0xB7);
    cm['R'] = RGB565(0xE1, 0x1D, 0x48);
    cm['O'] = RGB565(0xFB, 0x71, 0x85);
    cm['M'] = RGB565(0x9F, 0x12, 0x39);
    cm['Y'] = RGB565(0xFB, 0xBF, 0x24);
    cm['E'] = RGB565(0xFF, 0xF0, 0x40);
    cm['N'] = RGB565(0x06, 0x5F, 0x46);
    cm['W'] = RGB565(0xFF, 0xFF, 0xFF);
    px_blit(dx, dy, (((tk / 3) & 1) == 0) ? drg_up : drg_dn, 24, cm, rev);

    /* Trailing golden stardust embers behind spade tail */
    for (int e = 0; e < 7; e++) {
        int32_t ex = rev ? (dx + 49 + e * 6) : (dx - 3 - e * 6);
        int32_t ey = dy + 13 + ((egg_sin64(tk * 4 + e * 9) * 4) / 127);
        px_set(ex, ey, (e & 1) ? RGB565(0x34, 0xD3, 0x99) : RGB565(0xFB, 0xBF, 0x24));
    }
}

/* ----------------------------------------------------------------------------
 * Egg 4: UFO — 4-Act Alien Mothership Abduction Cinema (Cow + Orange Cat!)
 * ---------------------------------------------------------------------------- */
static void draw_egg_ufo(int64_t elapsed_ms) {
    fb_w = SPLASH_W;
    fb_clip_h = SPLASH_H;

    int32_t tk = (int32_t)(elapsed_ms / 50LL); /* 0..140 */
    px_vgrad_band(0, 62, RGB565(0x04, 0x08, 0x1A), RGB565(0x0E, 0x1D, 0x3C));
    px_vgrad_band(62, 96, RGB565(0x0E, 0x1D, 0x3C), RGB565(0x16, 0x2F, 0x4A));

    /* Stars */
    for (int i = 0; i < 24; i++) {
        if (((tk / 3 + i * 5) % 9) != 0) {
            px_set((i * 41 + 7) % 156 + 2, (i * 23 + 12) % 60 + 8,
                   (i & 1) ? RGB565(0xE2, 0xE8, 0xF0) : RGB565(0x93, 0xC5, 0xFD));
        }
    }

    /* Full glowing cream moon (upper-right) */
    px_glow_disc(134, 28, 16, RGB565(0xFE, 0xF0, 0x8A), 2);
    px_circle_fill(134, 28, 8, RGB565(0xFE, 0xF9, 0xC3));
    px_circle_fill(131, 26, 2, RGB565(0xE2, 0xDA, 0xA2));
    px_circle_fill(137, 30, 1, RGB565(0xE2, 0xDA, 0xA2));

    /* Rolling midnight emerald countryside hills (y=90..119) */
    for (int32_t x = 0; x < SPLASH_W; x++) {
        int32_t hy = 94 + (egg_sin64(x / 2 + 12) * 4) / 127;
        px_vline(x, hy, 120 - hy, RGB565(0x0C, 0x26, 0x22));
        px_set(x, hy, RGB565(0x14, 0x44, 0x38));
    }
    px_vgrad_band(102, 120, RGB565(0x0E, 0x2E, 0x25), RGB565(0x07, 0x1A, 0x16));

    /* Cozy farmhouse silhouette on left + pine trees on right */
    px_rect(12, 92, 16, 11, RGB565(0x1E, 0x29, 0x3B));
    px_line(10, 92, 20, 85, RGB565(0x33, 0x41, 0x55));
    px_line(20, 85, 30, 92, RGB565(0x33, 0x41, 0x55));
    px_rect(14, 88, 12, 4, RGB565(0x28, 0x35, 0x4A));
    px_rect(15, 95, 4, 4, RGB565(0xFB, 0xBF, 0x24)); /* Warm yellow window */
    px_rect(22, 95, 3, 4, RGB565(0xFB, 0xBF, 0x24));
    /* Pine tree silhouettes */
    static const uint8_t pines[4] = {122, 132, 142, 151};
    for (int p = 0; p < 4; p++) {
        int32_t tx = pines[p], ty = 86 + (p & 1) * 4;
        for (int32_t r = 0; r < 11; r++) {
            int32_t hw = r / 2 + 1;
            px_hline(tx - hw, ty + r, hw * 2 + 1, RGB565(0x09, 0x20, 0x1E));
        }
        px_rect(tx - 1, ty + 11, 2, 3, RGB565(0x2E, 0x21, 0x1B));
    }

    /* 4-Act Mothership Kinematics */
    int32_t uy;
    if (elapsed_ms < 1000) {
        uy = -12 + (int32_t)((elapsed_ms * 44LL) / 1000); /* Act 1: Descent to y=32 */
    } else if (elapsed_ms < 5400) {
        uy = 32 + (egg_sin64(tk * 2) * 3) / 127; /* Act 2-3: Hover */
    } else {
        int32_t wt = (int32_t)(elapsed_ms - 5400);
        uy = 32 - (wt * wt) / 22000; /* Act 4: Hyper-warp ascent */
    }
    int32_t ux = 80 + (egg_sin64(tk) * 14) / 127;

    /* Translucent Emerald-Cyan Conical Tractor Beam (1000..4700 ms) */
    if (elapsed_ms >= 1000 && elapsed_ms < 4700) {
        int32_t btop = uy + 12;
        int32_t span = MAX(1, 108 - btop);
        for (int32_t y = btop; y < 108; y++) {
            int32_t hw = 8 + ((y - btop) * 30) / span;
            bool ring = (((y + tk * 2) % 9) < 2);
            for (int32_t x = ux - hw; x <= ux + hw; x++) {
                int32_t dist = iabs32(x - ux);
                int32_t a = ring ? 5 : ((dist > hw - 3) ? 4 : 2);
                uint16_t bc = ring ? RGB565(0x6E, 0xE7, 0xB7) : RGB565(0x10, 0xB9, 0x81);
                px_blend(x, y, bc, a);
            }
        }
        /* Ground beam pool illumination */
        px_glow_disc(ux, 108, 22, RGB565(0x34, 0xD3, 0x99), 4);
    } else if (elapsed_ms >= 4700 && elapsed_ms < 5400) {
        /* Absorption cyan-white energy flash rings */
        int32_t ar = 4 + (int32_t)((elapsed_ms - 4700) * 22LL) / 700;
        px_circle_ring(ux, uy + 13, ar, RGB565(0x6E, 0xE7, 0xB7));
        if (ar > 5) px_circle_ring(ux, uy + 13, ar - 4, RGB565(0xFF, 0xFF, 0xFF));
    } else if (elapsed_ms >= 5400) {
        /* Hyper-warp starlight engine trails */
        for (int t = 0; t < 6; t++) {
            int32_t tx = ux - 10 + t * 4;
            px_blend_line(tx, uy + 13, tx, uy + 38, (t & 1) ? RGB565(0x38, 0xBD, 0xF8) : RGB565(0xE8, 0x79, 0xF9), 6);
        }
    }

    /* Cute High-Detail 22x14 Holstein Dairy Cow (pink snout, horns, spots, udder)
     * + 17x13 Chubby Startled Orange Tabby Cat (pink ears, O_O eyes, striped tail)! */
    static const char *const cow_spr[14] = {
        "..KY..KY..............",
        ".KWWKKWWK.............",
        "KWWWWWWWWK............",
        "KWWKWWKWWKKKKKKKKKK...",
        ".KWPPPPWKWWKKKWWWWWK..",
        ".KPPDPPPKWWKKKKWWWWWK.",
        "..KPPPPKWWWWKKKWWKKWWK",
        "...KKKKWWWWWWWWWWKKWWK",
        "......KWWWWWWWWWWWWWWK",
        "......KSSWWKKWWPPPWWWK",
        ".......KKWWKKWWPPPKWKK",
        ".......KWWK..KWWK.KWWK",
        ".......KWWK..KWWK.KWWK",
        ".......KKK....KKK..KKK",
    };
    static const char *const cat_spr[13] = {
        ".KK...KK.........",
        "KOPK.KPOK........",
        "KOOKKKOOK........",
        "KOBOBOBOK........",
        "KWKWOWKWK.....KK.",
        "KWWOPOWWK....KOOK",
        ".KOOCCOK.....KBOK",
        "..KOOOKKKKK..KOOK",
        "..KOOOBOOBOKKBOOK",
        "..KOCCCOOOOBOOOK.",
        "...KCCOOOOOOOOK..",
        "...KCCK....KCCK..",
        "...KKK......KKK..",
    };
    if (elapsed_ms < 4700) {
        int32_t lift = (elapsed_ms < 1000) ? 0 : (int32_t)(((elapsed_ms - 1000) * 52LL) / 3700);
        int32_t py_cow = 93 - lift;
        int32_t py_cat = 94 - (lift * 88) / 100;
        int32_t sway_c = (elapsed_ms >= 1000) ? (egg_sin64(tk * 4) * 3) / 127 : 0;
        uint16_t pm[128];
        cmap_init(pm);
        pm['K'] = RGB565(0x11, 0x18, 0x27);
        pm['W'] = RGB565(0xF8, 0xFA, 0xFC);
        pm['S'] = RGB565(0xCB, 0xD5, 0xE1);
        pm['P'] = RGB565(0xFB, 0x8F, 0xB2);
        pm['D'] = RGB565(0xBE, 0x18, 0x5D);
        pm['Y'] = RGB565(0xFD, 0xE6, 0x8A);
        pm['O'] = RGB565(0xFB, 0x92, 0x3C);
        pm['B'] = RGB565(0xB4, 0x53, 0x09);
        pm['C'] = RGB565(0xFF, 0xF7, 0xED);
        if (py_cow > uy + 11) {
            px_blit(ux - 24 + sway_c, py_cow, cow_spr, 14, pm, false);
        }
        if (py_cat > uy + 11) {
            px_blit(ux + 7 - sway_c, py_cat, cat_spr, 13, pm, false);
        }
    }

    /* Detailed 34x13 Metallic Alien Mothership with Glass Dome & Rotating Beacons */
    static const char *const ufo_spr[13] = {
        "............KKKKKKKKKK............",
        "..........KKCCCCCCCCCCKK..........",
        ".........KCCCHHCCCGGCCCCK.........",
        "........KCCCHCCCCGGGGCCCCK........",
        ".......KCCCCCCCCGKGKGKCCCCK.......",
        ".....KKSSSSSSSSSSSSSSSSSSSSKK.....",
        "...KKLLLLLLLLLLLLLLLLLLLLLLLLKK...",
        ".KKLLLLLLLLLLLLLLLLLLLLLLLLLLLLKK.",
        "KMMBMMMMBMMMMBMMMMBMMMMBMMMMBMMMMK",
        ".KKDDDDDDDDDDDDDDDDDDDDDDDDDDDDKK.",
        "...KKKKDDDDDDGGGGGGDDDDDDKKKK.....",
        ".......KKKKKKGGGGGGKKKKKK.........",
        ".............KKKKKK...............",
    };
    uint16_t um[128];
    cmap_init(um);
    um['K'] = RGB565(0x0B, 0x10, 0x1B);
    um['C'] = RGB565(0x38, 0xBD, 0xF8);
    um['H'] = RGB565(0xE0, 0xF2, 0xFE);
    um['G'] = RGB565(0x34, 0xD3, 0x99);
    um['S'] = RGB565(0xCB, 0xD5, 0xE1);
    um['L'] = RGB565(0x94, 0xA3, 0xB8);
    um['M'] = RGB565(0x47, 0x55, 0x69);
    um['D'] = RGB565(0x1E, 0x29, 0x3B);
    um['B'] = RGB565(0xFB, 0xBF, 0x24);
    px_blit(ux - 17, uy, ufo_spr, 13, um, false);

    /* Rotating rainbow rim beacons */
    const uint16_t rbc[4] = {
        RGB565(0x38, 0xBD, 0xF8), RGB565(0xFB, 0xBF, 0x24),
        RGB565(0xFB, 0x71, 0x85), RGB565(0x34, 0xD3, 0x99),
    };
    for (int i = 0; i < 6; i++) {
        px_rect(ux - 14 + i * 5, uy + 8, 2, 1, rbc[(i + tk / 2) & 3]);
    }
}

/* ----------------------------------------------------------------------------
 * Egg 5: METEORS — Blazing Diagonal Meteor Storm + Molten Lunar Crater Impacts
 * ---------------------------------------------------------------------------- */
static void draw_egg_meteors(int64_t elapsed_ms) {
    fb_w = SPLASH_W;
    fb_clip_h = SPLASH_H;

    int32_t tk = (int32_t)(elapsed_ms / 50LL);
    px_vgrad_band(0, 62, RGB565(0x04, 0x05, 0x12), RGB565(0x12, 0x0E, 0x2A));
    px_vgrad_band(62, 100, RGB565(0x12, 0x0E, 0x2A), RGB565(0x29, 0x17, 0x38));

    /* Luminous diagonal Milky Way star dust band */
    for (int i = 0; i < 42; i++) {
        int32_t sx = (i * 19 + 5) % 156 + 2;
        int32_t sy = (sx * 45) / 160 + ((i * 13) % 24) + 6;
        if (sy < 90) {
            px_blend(sx, sy, (i & 1) ? RGB565(0xA7, 0x8B, 0xFA) : RGB565(0x38, 0xBD, 0xF8), 4);
        }
    }

    /* Crescent blue Earth hanging in upper-left lunar sky */
    px_glow_disc(26, 30, 14, RGB565(0x38, 0xBD, 0xF8), 2);
    for (int32_t dy = -9; dy <= 9; dy++) {
        for (int32_t dx = -9; dx <= 9; dx++) {
            if (dx * dx + dy * dy <= 81) {
                uint16_t ec = (dx + dy < 4)
                                  ? (((dx + dy * 2) & 4) ? RGB565(0x34, 0xD3, 0x99)
                                                         : RGB565(0x25, 0x63, 0xEB))
                                  : RGB565(0x0B, 0x17, 0x36);
                if (dx == -6 && dy < 2) ec = RGB565(0xE0, 0xF2, 0xFE); /* Cloud swirl */
                px_set(26 + dx, 30 + dy, ec);
            }
        }
    }

    /* Detailed shaded lunar crater ridge (y=90..119) */
    for (int32_t x = 0; x < SPLASH_W; x++) {
        int32_t ridge = 96 - ((egg_sin64(x) + 127) / 48) - ((egg_sin64(x / 3 + 10) + 127) / 64);
        px_vline(x, ridge, 120 - ridge, RGB565(0x2A, 0x31, 0x42));
        px_set(x, ridge, RGB565(0x64, 0x74, 0x8B));
    }
    px_vgrad_band(102, 120, RGB565(0x26, 0x2D, 0x3D), RGB565(0x13, 0x17, 0x22));
    /* Terraced lunar craters */
    static const uint8_t craters[4][3] = {{26, 108, 10}, {68, 111, 13}, {110, 107, 11}, {142, 112, 8}};
    for (int i = 0; i < 4; i++) {
        px_rect(craters[i][0] - craters[i][2], craters[i][1], craters[i][2] * 2, 4,
                RGB565(0x16, 0x1B, 0x26));
        px_hline(craters[i][0] - craters[i][2] + 1, craters[i][1] + 4, craters[i][2] * 2 - 2,
                 RGB565(0x47, 0x55, 0x69));
    }

    /* 9 Staggered Blazing Diagonal Meteors + Molten Crater Impact Fireballs */
    static const uint8_t m_cfg[9][4] = {
        {46, 0, 4, 0},   {88, 0, 5, 2},   {126, 0, 4, 4},
        {162, 4, 5, 6},  {68, 0, 5, 9},   {110, 0, 4, 11},
        {148, 0, 5, 13}, {182, 8, 5, 15}, {96, 0, 4, 17},
    };
    for (int m = 0; m < 9; m++) {
        int32_t cyc = 1300;
        int32_t loc = (int32_t)((elapsed_ms + (int64_t)m_cfg[m][3] * 85LL) % cyc);
        int32_t flight = 880;
        int32_t spd = m_cfg[m][2];
        int32_t hx = (int32_t)m_cfg[m][0] - (loc * spd * 14) / 880;
        int32_t hy = (int32_t)m_cfg[m][1] + (loc * 96) / flight;

        if (loc < flight && hy < 95) {
            /* Long tapering fiery plasma tail (top-right behind meteor head) */
            for (int32_t t = 1; t <= 26; t++) {
                int32_t tx = hx + (t * spd) / 4;
                int32_t ty = hy - t;
                uint16_t tc = (t <= 4) ? RGB565(0xFF, 0xFA, 0xCC)
                              : (t <= 10) ? RGB565(0xFB, 0xBF, 0x24)
                              : (t <= 17) ? RGB565(0xEA, 0x58, 0x0C)
                                          : RGB565(0x93, 0x33, 0xEA);
                px_set(tx, ty, tc);
                if (t <= 12) {
                    px_set(tx + 1, ty, tc);
                    px_set(tx, ty - 1, tc);
                }
                if (t > 12 && ((t + tk) & 1) == 0) {
                    px_blend(tx + 1, ty, tc, 4);
                }
            }
            /* Incandescent meteor core + warm glow */
            px_glow_disc(hx, hy, 5, RGB565(0xFB, 0x92, 0x3C), 5);
            px_circle_fill(hx, hy, 2, RGB565(0xFF, 0xFF, 0xEE));
        } else {
            /* Perspective Ground Impact Shockwave Ellipse + Clipped Upper Plasma Dome + Ballistic Lava! */
            int32_t imp_x = (int32_t)m_cfg[m][0] - spd * 14;
            int32_t iage = loc - flight; /* 0..420 ms */
            if (iage >= 0 && iage < 420 && imp_x >= -12 && imp_x <= 172) {
                int32_t ground_y = 95 - ((egg_sin64(MAX(0, MIN(159, imp_x))) + 127) / 48);
                int32_t dome_r = 4 + (iage * 11) / 420;
                int32_t shock_rx = 5 + (iage * 21) / 420;
                int32_t shock_ry = 2 + (iage * 4) / 420;

                /* 1. Soft upward-biased sky flash glow above crater */
                px_glow_disc(imp_x, ground_y - 4, dome_r + 8, RGB565(0xFB, 0x92, 0x3C),
                             6 - (iage * 5) / 420);

                /* 2. Upper-hemisphere molten plasma fireball (strictly clipped above lunar surface!) */
                if (iage < 320) {
                    int32_t fr = (dome_r * (320 - iage)) / 320 + 3;
                    int32_t fr2 = fr * fr;
                    for (int32_t dy = -fr; dy <= 1; dy++) {
                        for (int32_t dx = -fr; dx <= fr; dx++) {
                            int32_t d2 = dx * dx + dy * dy;
                            if (d2 <= fr2) {
                                uint16_t fc = (d2 * 4 < fr2 && iage < 170)
                                                  ? RGB565(0xFF, 0xFF, 0xEE)
                                                  : (d2 * 2 < fr2)
                                                        ? RGB565(0xFD, 0xE0, 0x47)
                                                        : RGB565(0xEA, 0x58, 0x0C);
                                px_set(imp_x + dx, ground_y + dy, fc);
                            }
                        }
                    }
                }

                /* 3. Flattened perspective ground shockwave ellipse hugging the lunar horizon! */
                uint16_t sw_c = (iage < 180) ? RGB565(0xFF, 0xFA, 0xCC)
                                : (iage < 300) ? RGB565(0xFB, 0xBF, 0x24)
                                               : RGB565(0xEA, 0x58, 0x0C);
                for (int32_t a = 0; a < 64; a++) {
                    int32_t sx = imp_x + (egg_cos64(a) * shock_rx) / 127;
                    int32_t sy = ground_y + (egg_sin64(a) * shock_ry) / 127;
                    px_set(sx, sy, sw_c);
                    if (iage < 260 && (a & 1) == 0) {
                        px_blend(sx, sy - 1, RGB565(0xFB, 0x92, 0x3C), 5);
                    }
                }

                /* 4. Incandescent cooling molten lava pool inside crater rim */
                int32_t lw = MAX(2, 8 - iage / 70);
                px_hline(imp_x - lw, ground_y + 1, lw * 2 + 1,
                         (iage < 220) ? RGB565(0xFD, 0xE0, 0x47) : RGB565(0xDC, 0x26, 0x26));

                /* 5. V-cone upward ejecta plume + 8 parabolic ballistic lava droplets */
                if (iage < 200) {
                    static const int8_t vx[5] = {-3, -1, 0, 1, 3};
                    static const int8_t vy[5] = {-2, -4, -5, -4, -2};
                    int32_t elen = 4 + (iage * 10) / 200;
                    for (int i = 0; i < 5; i++) {
                        px_line(imp_x, ground_y - 1, imp_x + (vx[i] * elen) / 3,
                                ground_y - 1 + (vy[i] * elen) / 3,
                                (i == 2) ? RGB565(0xFF, 0xFF, 0xEE) : RGB565(0xFB, 0xBF, 0x24));
                    }
                }
                for (int s = -4; s <= 4; s++) {
                    if (s == 0) continue;
                    int32_t sx = imp_x + (s * iage) / 48;
                    int32_t vy0 = 15 - iabs32(s) * 2;
                    int32_t sy = ground_y - 2 - (iage * vy0) / 210 + (iage * iage) / 12500;
                    if (sy <= ground_y + 2) {
                        px_set(sx, sy,
                               (iabs32(s) <= 2) ? RGB565(0xFE, 0xF0, 0x8A) : RGB565(0xFB, 0x71, 0x85));
                    }
                }
            }
        }
    }
}

/* ----------------------------------------------------------------------------
 * Egg 6: ROCKET — Heavy Orbital Liftoff + Stage Separation + Curved Earth Limb
 * ---------------------------------------------------------------------------- */
static void draw_egg_rocket(int64_t elapsed_ms) {
    fb_w = SPLASH_W;
    fb_clip_h = SPLASH_H;

    int32_t tk = (int32_t)(elapsed_ms / 50LL);
    /* Altitude factor 0..100: sky darkens seamlessly from sunset launchpad -> outer space! */
    int32_t alt = (elapsed_ms < 1400) ? 0
                  : (elapsed_ms < 5200) ? (int32_t)(((elapsed_ms - 1400) * 100LL) / 3800) : 100;

    uint16_t sky_t = rgb565_lerp(RGB565(0x16, 0x2E, 0x62), RGB565(0x03, 0x05, 0x0F), alt, 100);
    uint16_t sky_m = rgb565_lerp(RGB565(0x4C, 0x3D, 0x72), RGB565(0x06, 0x0A, 0x1A), alt, 100);
    uint16_t sky_b = rgb565_lerp(RGB565(0xC9, 0x6A, 0x4E), RGB565(0x0B, 0x1A, 0x38), alt, 100);
    px_vgrad_band(0, 62, sky_t, sky_m);
    px_vgrad_band(62, 120, sky_m, sky_b);

    /* Rushing star streaks emerging as rocket climbs into stratosphere & space */
    int32_t star_scroll = (elapsed_ms < 1400) ? 0 : (int32_t)((elapsed_ms - 1400) / 18LL);
    int32_t star_cnt = 10 + (alt * 28) / 100;
    for (int i = 0; i < star_cnt; i++) {
        int32_t sx = (i * 37 + 9) % 156 + 2;
        int32_t sy = (i * 29 + star_scroll * (1 + (i & 1))) % 118;
        px_set(sx, sy, (i % 4 == 0) ? RGB565(0x93, 0xC5, 0xFD) : RGB565(0xE2, 0xE8, 0xF0));
        if (alt > 45 && (i & 1) == 0) {
            px_set(sx, sy - 1, RGB565(0x64, 0x74, 0x8B));
        }
    }

    /* Curved luminous blue Earth horizon emerging at bottom once high in orbit (alt > 55) */
    if (alt > 55) {
        int32_t e_rise = ((alt - 55) * 18) / 45;
        for (int32_t x = 0; x < SPLASH_W; x++) {
            int32_t dx = x - 80;
            int32_t ey = 122 - e_rise + (dx * dx) / 420;
            if (ey < 120) {
                px_vline(x, ey, 120 - ey, RGB565(0x1D, 0x4E, 0xD8));
                px_set(x, ey, RGB565(0x7D, 0xD3, 0xFC));
                px_blend(x, ey - 1, RGB565(0x38, 0xBD, 0xF8), 5);
            }
        }
    }

    /* Launchpad & gantry tower scrolling down after liftoff (0..3200 ms) */
    if (elapsed_ms < 3200) {
        int32_t pad_y = 104 + ((elapsed_ms < 1400) ? 0 : (int32_t)(((elapsed_ms - 1400) * 80LL) / 1800));
        px_rect(0, pad_y, SPLASH_W, 120 - pad_y, RGB565(0x1E, 0x24, 0x33));
        px_hline(0, pad_y, SPLASH_W, RGB565(0x64, 0x74, 0x8B));
        /* Red-steel gantry tower on left */
        px_rect(44, pad_y - 44, 6, 44, RGB565(0x99, 0x1B, 0x1B));
        for (int32_t gy = pad_y - 42; gy < pad_y; gy += 6) {
            px_line(44, gy, 50, gy + 5, RGB565(0xEF, 0x44, 0x44));
        }
        /* Retracting umbilical arm */
        int32_t arm_w = (elapsed_ms < 900) ? 24 : MAX(4, 24 - (int32_t)((elapsed_ms - 900) / 25LL));
        px_rect(50, pad_y - 34, arm_w, 3, RGB565(0x94, 0xA3, 0xB8));
    }

    /* Rocket vertical kinematics across 4 phases */
    int32_t ry;
    if (elapsed_ms < 1400) {
        ry = 68; /* Ignition on launchpad */
    } else if (elapsed_ms < 4500) {
        int32_t t = (int32_t)(elapsed_ms - 1400);
        ry = 68 - (int32_t)(((int64_t)t * t * 34LL) / (3100LL * 3100LL)); /* Climb to y=34 */
    } else if (elapsed_ms < 5750) {
        ry = 34 + ((tk & 1) ? 0 : 1); /* Stage separation cruise */
    } else {
        int32_t t = (int32_t)(elapsed_ms - 5750);
        ry = 34 - (t * t) / 14000; /* Final orbital burn off top */
    }
    int32_t shake = (elapsed_ms >= 350 && elapsed_ms < 1800) ? ((tk & 1) ? 1 : -1) : 0;
    int32_t rx = 72 + shake;

    /* Roaring 3-layer volumetric engine exhaust flame */
    bool sep = (elapsed_ms >= 4500);
    int32_t ftop = sep ? (ry + 18) : (ry + 31);
    int32_t flen = (elapsed_ms < 350) ? 6 : ((elapsed_ms < 1400) ? 14 + (int32_t)(elapsed_ms / 80LL) : 34);
    if (sep) {
        /* Sleek blue-violet vacuum engine plume */
        px_glow_disc(rx + 8, ftop + 8, 12, RGB565(0x60, 0xA5, 0xFA), 4);
        for (int32_t dy = 0; dy < 24; dy++) {
            int32_t hw = MAX(1, 4 - dy / 6);
            px_hline(rx + 8 - hw, ftop + dy, hw * 2 + 1, RGB565(0x60, 0xA5, 0xFA));
            if (dy < 12) px_hline(rx + 8 - MAX(0, hw - 1), ftop + dy, MAX(1, hw * 2 - 1), RGB565(0xE0, 0xF2, 0xFE));
        }
    } else {
        px_glow_disc(rx + 8, ftop + 10, 16, RGB565(0xFB, 0x92, 0x3C), 4);
        for (int32_t dy = 0; dy < flen; dy++) {
            int32_t hw = (dy < 16) ? MAX(1, 6 - dy / 4) : MAX(1, 3 - (dy - 16) / 6);
            int32_t wob = (egg_sin64(dy * 5 + tk * 8) * 2) / 127;
            px_hline(rx + 8 - hw + wob, ftop + dy, hw * 2 + 1, RGB565(0xEF, 0x44, 0x44));
            if (hw > 1) {
                px_hline(rx + 8 - (hw - 1) + wob, ftop + dy, (hw - 1) * 2 + 1, RGB565(0xFB, 0xBF, 0x24));
            }
            if (dy < 18 && hw > 2) {
                /* Bright Mach shock diamonds pulsing inside exhaust plume */
                bool diamond = ((dy % 5) == 1 || (dy % 5) == 2);
                px_hline(rx + 8 - (hw - 2) + wob, ftop + dy, (hw - 2) * 2 + 1,
                         diamond ? RGB565(0xFF, 0xFF, 0xFF) : RGB565(0xFE, 0xF0, 0x8A));
            }
        }
    }

    /* Detailed 17x18 Upper Stage + 17x13 First-Stage Booster */
    static const char *const rocket_top[18] = {
        "........K........",
        ".......KRK.......",
        "......KRRRK......",
        ".....KRRRRRK.....",
        ".....KWWWWWK.....",
        "....KWWWWSSWK....",
        "....KWWKKSSWK....",
        "....KWKCCKSWK....",
        "....KWKCCKSWK....",
        "....KWWKKSSWK....",
        "....KWWWWSSWK....",
        "....KKKKKKKKK....",
        "....KWWWWSSWK....",
        "....KWWKKSSWK....",
        "....KWWWWSSWK....",
        "...KKWWWWSSWKK...",
        "...KDDDDDDDDDK...",
        "....KKK...KKK....",
    };
    static const char *const rocket_bot[13] = {
        "....KKKKKKKKK....",
        "....KWWWWSSWK....",
        "....KKKWWSSWK....",
        "....KKKWWSSWK....",
        "....KWWWWSSWK....",
        "...KKWWWWSSWKK...",
        "..KRRKWWWSSKRRK..",
        ".KRRRKWWWSSKRRRK.",
        "KRRRRKWWWSSKRRRRK",
        "KRRKKKDDDDDKKKRRK",
        "KK...KDDDDDK...KK",
        ".....KKK.KKK.....",
        ".................",
    };
    uint16_t rm[128];
    cmap_init(rm);
    rm['K'] = RGB565(0x0F, 0x17, 0x2A);
    rm['W'] = RGB565(0xF8, 0xFA, 0xFC);
    rm['S'] = RGB565(0xCB, 0xD5, 0xE1);
    rm['R'] = RGB565(0xEF, 0x44, 0x44);
    rm['C'] = RGB565(0x38, 0xBD, 0xF8);
    rm['D'] = RGB565(0x47, 0x55, 0x69);

    px_blit(rx, ry, rocket_top, 18, rm, false);
    if (!sep) {
        px_blit(rx, ry + 18, rocket_bot, 13, rm, false);
    } else {
        /* Dropping spent first-stage booster + separation spark flash */
        int32_t b_drop = (int32_t)((elapsed_ms - 4500) * 68LL) / 1400;
        if (ry + 22 + b_drop < 120) {
            px_blit(rx + (b_drop / 12), ry + 22 + b_drop, rocket_bot, 13, rm, false);
        }
        if (elapsed_ms < 4950) {
            int32_t sr = 4 + (int32_t)((elapsed_ms - 4500) * 14LL) / 450;
            px_circle_ring(rx + 8, ry + 19, sr, RGB565(0xFE, 0xF0, 0x8A));
        }
    }

    /* Billowing sunlit launchpad steam clouds + horizontal flame-trench deflection jets */
    if (elapsed_ms >= 300 && elapsed_ms < 3000) {
        int32_t sp = MIN(56, (int32_t)((elapsed_ms - 300) * 56LL) / 1800);
        int32_t cy_s = 104 + ((elapsed_ms < 1400) ? 0 : (int32_t)(((elapsed_ms - 1400) * 50LL) / 1600));
        px_glow_disc(80, cy_s - 2, 24, RGB565(0xFB, 0x92, 0x3C), 5);
        for (int i = 0; i < 7; i++) {
            int32_t off = (i * sp) / 6;
            uint16_t sc = (i < 2) ? RGB565(0xFE, 0xD7, 0x7A) : RGB565(0xCB, 0xD5, 0xE1);
            px_circle_fill(80 - off, cy_s - (i & 1) * 3, 6 + (i / 2), sc);
            px_circle_fill(80 + off, cy_s - ((i + 1) & 1) * 3, 6 + (i / 2), sc);
        }
        if (elapsed_ms < 1600) {
            int32_t jw = 12 + (int32_t)((elapsed_ms - 300) * 22LL) / 1300;
            px_rect(80 - jw, cy_s - 2, jw * 2, 3, RGB565(0xFD, 0xE0, 0x47));
            px_hline(80 - jw / 2, cy_s - 1, jw, RGB565(0xFF, 0xFF, 0xEE));
        }
    }
}

/* ----------------------------------------------------------------------------
 * Egg 7: WHALE — Bioluminescent Moonlit Ocean Whale Double Breach
 * ---------------------------------------------------------------------------- */
static void draw_egg_whale(int64_t elapsed_ms) {
    fb_w = SPLASH_W;
    fb_clip_h = SPLASH_H;

    int32_t tk = (int32_t)(elapsed_ms / 50LL);
    px_vgrad_band(0, 56, RGB565(0x04, 0x09, 0x1C), RGB565(0x0E, 0x20, 0x42));
    px_vgrad_band(56, 86, RGB565(0x0E, 0x20, 0x42), RGB565(0x18, 0x38, 0x5E));

    /* Starlight sky */
    for (int i = 0; i < 22; i++) {
        if (((tk / 3 + i * 7) % 10) != 0) {
            px_set((i * 43 + 5) % 156 + 2, (i * 19 + 8) % 68 + 6, RGB565(0xE2, 0xE8, 0xF0));
        }
    }

    /* Giant luminous golden-cream full moon centered behind the leaping whale! */
    px_glow_disc(80, 42, 30, RGB565(0xFE, 0xF3, 0xC7), 3);
    px_circle_fill(80, 42, 16, RGB565(0xFE, 0xF9, 0xE2));
    px_circle_fill(75, 38, 4, RGB565(0xE8, 0xDF, 0xBC));
    px_circle_fill(86, 46, 3, RGB565(0xE8, 0xDF, 0xBC));
    px_circle_fill(85, 36, 2, RGB565(0xE8, 0xDF, 0xBC));

    /* Back ocean wave plane (behind whale plunge) */
    px_vgrad_band(86, 120, RGB565(0x0A, 0x26, 0x47), RGB565(0x04, 0x10, 0x24));
    /* Shimmering golden moonbeam reflections across the ocean! */
    for (int32_t wy = 88; wy < 118; wy += 2) {
        int32_t rw = 16 - (wy - 88) / 3 + (egg_sin64(tk * 2 + wy * 5) * 3) / 127;
        if (rw > 2) {
            px_blend_line(80 - rw, wy, 80 + rw, wy, RGB565(0xFE, 0xF3, 0xC7), 4);
        }
    }

    /* Double-Breach Whale Kinematics (0..3500 L->R, 3500..7000 R->L) */
    bool rev = (elapsed_ms >= 3500);
    int32_t leg = rev ? (int32_t)(elapsed_ms - 3500) : (int32_t)elapsed_ms; /* 0..3500 */
    int32_t wx = rev ? (142 - (leg * 172) / 3500) : (-28 + (leg * 172) / 3500);
    int32_t dt = leg - 1750;
    int32_t wy = 29 + (int32_t)(((int64_t)dt * dt * 60LL) / (1750LL * 1750LL));

    /* Sculpted 44x20 Humpback Whale (graceful arched back, forked tail flukes, long pectoral fin, pleated white belly!) */
    static const char *const wh_up[20] = {
        ".............................KKKKKK.........",
        "...........................KKHHHHDDKK.......",
        ".........................KKHHDDDDDDDDKK.....",
        ".......................KKHHDDBBBBBBBBDDK....",
        ".....................KKHHDDBBBBBBBBBBBDDK...",
        "...................KKHHDDBBBBBBBBBBWWBBDDK..",
        ".................KKHHDDBBBBBBBBBBBBWKBBDDDK.",
        "...............KKHHDDBBBBBBBBBBBBBBLLBBDDK..",
        ".............KKHHDDBBBBBBBBBBBBBLLLLLLLKK...",
        "...........KKHHDDBBBBBBBBBBBBBLLLLLLLLK.....",
        ".........KKDDDBBBBBBBBBBBBBLLLLLLLLKKK......",
        "KKK.....KDDDDBBBBBBBBBBBBLLLLLLKKKK.........",
        "KDDKK..KDDDDBBBBBBBBBBBLLLLLKKK.............",
        ".KDDDKKDDDDBBBBBBBBBBBBBLLKK................",
        "..KKDDDDDDBBBBBBBBBBWWBBK...................",
        "....KKDDDBBBBBBBBBWWLLBK....................",
        "...KKDDKKKBBBBBBBWWLLKK.....................",
        "..KDDKK...KKKKKKWWLLK.......................",
        ".KKKK...........KWWK........................",
        ".................KK.........................",
    };
    static const char *const wh_top[20] = {
        "............................................",
        "............................................",
        "..................KKK.......................",
        "................KKHHDDKKKKKKKKKK............",
        "..............KKHHDDDDDDDDDDDDDDKKK.........",
        ".KKK........KKHHDDBBBBBBBBBBBBBBBBBKK.......",
        "KDDDKK....KKHHDDBBBBBBBBBBBBBBBBBBBBBKK.....",
        ".KDDDDK..KKDDBBBBBBBBBBBBBBBBBBBBBBBBBBKK...",
        "..KDDDDKKDDBBBBBBBBBBBBBBBBBBBBBBBBBWWBBBK..",
        "...KKDDDDDBBBBBBBBBBBBBBBBBBBBBBBBBBWKBBBDK.",
        "....KDDDDDBBBBBBBBBBBBBBBBBBBBBBBBBBBBLLBDK.",
        "...KDDDDKKBBBBBBBBBBBBBBLLLLLLLLLLLLLLLLKK..",
        "..KDDKK...KKKKKBBBBBBBBLLLLLLLLLLLLLLLLK....",
        ".KKKK..........KKKKKKKLLLLLLLLLLLLLKKKK.....",
        "......................KWWLLLLLKKKKK.........",
        ".......................KWWLLLK..............",
        "........................KWWLLK..............",
        ".........................KWWK...............",
        "..........................KK................",
        "............................................",
    };
    static const char *const wh_dn[20] = {
        ".KKK........................................",
        "KDDDKK......................................",
        ".KDDDDKK....................................",
        "..KDDDDDKK..................................",
        "...KKDDDDDKKK...............................",
        "....KDDDDDBBBKK.............................",
        "...KDDDKKBBBBBBKK...........................",
        "..KDDKK..KKBBBBBBKK.........................",
        ".KKKK......KKBBBBBBKKK......................",
        ".............KKBBBBBBBKKK...................",
        "...............KKBBBBBBBBKKK................",
        ".................KLLBBBBBBBBKK..............",
        "..................KLLLBBBBBBBBKK............",
        "...................KLLLLBBBBBBBBKK..........",
        "....................KLLLLLBBBBWWBBK.........",
        ".....................KKLLLLBBBWKBBDK........",
        "......................KWWLLBBBBLLBDK........",
        ".......................KWWKKLLLLKK..........",
        "........................KK..KKKK............",
        "............................................",
    };
    uint16_t wm[128];
    cmap_init(wm);
    wm['K'] = RGB565(0x06, 0x0E, 0x1E);
    wm['D'] = RGB565(0x1E, 0x3A, 0x8A);
    wm['B'] = RGB565(0x25, 0x63, 0xEB);
    wm['H'] = RGB565(0x93, 0xC5, 0xFD);
    wm['L'] = RGB565(0xE0, 0xF2, 0xFE);
    wm['W'] = RGB565(0xFF, 0xFF, 0xFF);

    if (leg < 1150) {
        px_blit(wx, wy, wh_up, 20, wm, rev);
    } else if (leg < 2350) {
        px_blit(wx, wy, wh_top, 20, wm, rev);
    } else {
        px_blit(wx, wy, wh_dn, 20, wm, rev);
    }

    /* Silvery blowhole mist spout rising softly during crest */
    if (leg > 700 && leg < 2400) {
        int32_t spx = rev ? (wx + 11) : (wx + 32);
        int32_t spy = wy + 3;
        for (int s = 0; s < 5; s++) {
            px_blend(spx - 1 - s / 2, spy - 2 - s * 2, RGB565(0xE0, 0xF2, 0xFE), 6 - s);
            px_blend(spx + 1 + s / 2, spy - 2 - s * 2, RGB565(0x67, 0xE8, 0xF9), 6 - s);
        }
    }

    /* Bioluminescent aqua water droplets trailing off leaping whale flukes */
    for (int d = 0; d < 9; d++) {
        int32_t dx = rev ? (wx + 44 + d * 4) : (wx - 2 - d * 4);
        int32_t dy = wy + 10 + ((d * 5 + tk * 2) % 14);
        if (dy < 88) {
            px_set(dx, dy, (d & 1) ? RGB565(0x67, 0xE8, 0xF9) : RGB565(0xE0, 0xF2, 0xFE));
        }
    }

    /* Exit splash crown (leg = 100..1150) & massive plunge splash crown (leg = 2400..3500) */
    int32_t ex_x = rev ? 124 : 36;
    int32_t en_x = rev ? 36 : 124;
    if (leg >= 100 && leg < 1150) {
        int32_t age = leg - 100;
        int32_t r = 6 + (age * 20) / 1050;
        static const int8_t sdx[7] = {-3, -2, -1, 0, 1, 2, 3};
        static const int8_t sdy[7] = {-2, -4, -5, -6, -5, -4, -2};
        for (int i = 0; i < 7; i++) {
            int32_t tx = ex_x + (sdx[i] * r) / 3;
            int32_t ty = 88 + (sdy[i] * r) / 3 + (age * age) / 80000;
            if (age < 520) {
                px_line(ex_x, 88, tx, ty, (i & 1) ? RGB565(0x67, 0xE8, 0xF9) : RGB565(0xFF, 0xFF, 0xFF));
            } else {
                px_rect(tx, ty, 2, 2, RGB565(0xBA, 0xE6, 0xFD));
            }
        }
    }
    if (leg >= 2400) {
        int32_t age = leg - 2400;
        int32_t r = 8 + (age * 26) / 1100;
        px_glow_disc(en_x, 88, r, RGB565(0x22, 0xD3, 0xEE), 4 - (age * 3) / 1100);
        static const int8_t sdx[8] = {-4, -3, -2, -1, 1, 2, 3, 4};
        static const int8_t sdy[8] = {-2, -4, -5, -6, -6, -5, -4, -2};
        for (int i = 0; i < 8; i++) {
            int32_t tx = en_x + (sdx[i] * r) / 4;
            int32_t ty = 88 + (sdy[i] * r) / 4 + (age * age) / 70000;
            if (age < 520) {
                px_line(en_x, 88, tx, ty, (i & 1) ? RGB565(0x22, 0xD3, 0xEE) : RGB565(0xFF, 0xFF, 0xFF));
            } else {
                px_rect(tx, ty, 2, 2, RGB565(0xE0, 0xF2, 0xFE));
            }
        }
    }

    /* Foreground layered animated ocean waves with bioluminescent cyan crests (clips whale entry cleanly!) */
    for (int32_t x = 0; x < SPLASH_W; x++) {
        int32_t w1 = 88 + (egg_sin64(x + tk * 2) * 3) / 127;
        int32_t w2 = 96 + (egg_sin64(x * 2 - tk * 3) * 3) / 127;
        int32_t w3 = 107 + (egg_sin64(x + tk * 4 + 20) * 2) / 127;
        px_set(x, w1, RGB565(0x38, 0xBD, 0xF8));
        px_vline(x, w2, 120 - w2, RGB565(0x07, 0x1D, 0x38));
        px_set(x, w2, RGB565(0x22, 0xD3, 0xEE));
        px_vline(x, w3, 120 - w3, RGB565(0x04, 0x11, 0x24));
        if (((x + tk) & 3) == 0) px_set(x, w3, RGB565(0x67, 0xE8, 0xF9));
    }
}

/* ----------------------------------------------------------------------------
 * Egg 8: SUPERNOVA — Black Hole Accretion Implosion -> Relativistic Supernova
 * ---------------------------------------------------------------------------- */
static void draw_egg_supernova(int64_t elapsed_ms) {
    fb_w = SPLASH_W;
    fb_clip_h = SPLASH_H;

    int32_t tk = (int32_t)(elapsed_ms / 50LL);
    px_clear_wh(RGB565(0x03, 0x04, 0x0B), SPLASH_W, SPLASH_H);

    const int32_t cx = 80, cy = 62;

    /* Deep cosmos starfield (subtly pulled inward during implosion!) */
    int32_t pull = (elapsed_ms < 2200) ? (int32_t)((elapsed_ms * 12LL) / 2200) : 0;
    for (int i = 0; i < 40; i++) {
        int32_t sx = (i * 47 + 13) % 156 + 2;
        int32_t sy = (i * 31 + 19) % 112 + 4;
        if (pull > 0) {
            sx += ((cx - sx) * pull) / 48;
            sy += ((cy - sy) * pull) / 48;
        }
        uint16_t sc = (i % 5 == 0) ? RGB565(0x93, 0xC5, 0xFD)
                      : (i % 4 == 0) ? RGB565(0xFE, 0xF0, 0x8A)
                                     : RGB565(0xCB, 0xD5, 0xE1);
        px_set(sx, sy, sc);
    }

    if (elapsed_ms < 2200) {
        /* Stage 1 (0..2.2s): Black Hole Accretion Disk & Spiraling Infall Streams */
        int32_t r_stream = 58 - (int32_t)((elapsed_ms * 44LL) / 2200);
        px_glow_disc(cx, cy, 34, RGB565(0x7C, 0x3A, 0xED), 3);

        /* 24 spiraling golden-cyan infall starlight streams */
        for (int i = 0; i < 24; i++) {
            int32_t a64 = (i * 3 + tk * 3) & 63;
            int32_t rad = MAX(6, r_stream - (i & 3) * 8);
            int32_t x1 = cx + (egg_cos64(a64) * rad) / 127;
            int32_t y1 = cy + (egg_sin64(a64) * (rad * 3) / 4) / 127;
            int32_t x2 = cx + (egg_cos64(a64 - 3) * (rad + 7)) / 127;
            int32_t y2 = cy + (egg_sin64(a64 - 3) * ((rad + 7) * 3) / 4) / 127;
            px_line(x1, y1, x2, y2, (i & 1) ? RGB565(0xFB, 0xBF, 0x24) : RGB565(0x38, 0xBD, 0xF8));
        }

        /* Interstellar Gargantua Gravitational-Lensing Black Hole + Accretion Disk! */
        int32_t eh_r = 10 + (int32_t)(elapsed_ms / 500LL);
        /* 1. Gravitationally lensed upper & lower golden photon-ring arcs bending over/under horizon */
        for (int32_t lr = eh_r + 1; lr <= eh_r + 6; lr++) {
            uint16_t lc = (lr <= eh_r + 2) ? RGB565(0xFF, 0xFA, 0xD6)
                          : (lr <= eh_r + 4) ? RGB565(0xFB, 0xBF, 0x24)
                                             : RGB565(0xEA, 0x58, 0x0C);
            for (int32_t a = 0; a < 64; a++) {
                int32_t lx = (egg_cos64(a) * (lr + 2)) / 127;
                int32_t ly = (egg_sin64(a) * lr) / 127;
                px_blend(cx + lx, cy + ly, lc, (lr <= eh_r + 3) ? 7 : 4);
            }
        }
        /* 2. Back half of blazing horizontal accretion disk */
        for (int32_t ring = eh_r + 4; ring <= eh_r + 22; ring += 2) {
            for (int32_t a = 32; a < 64; a++) {
                int32_t rx = (egg_cos64(a) * ring) / 127;
                int32_t ry = (egg_sin64(a) * ring) / 420;
                uint16_t ac = (ring < eh_r + 10) ? RGB565(0xFF, 0xF7, 0xCC)
                              : (ring < eh_r + 16) ? RGB565(0xFB, 0x92, 0x3C)
                                                   : RGB565(0xA7, 0x8B, 0xFA);
                px_set(cx + rx, cy + ry, ac);
            }
        }
        /* 3. Pitch-black event horizon shadow + razor-thin photon ring */
        px_circle_fill(cx, cy, eh_r, RGB565(0x02, 0x02, 0x05));
        px_circle_ring(cx, cy, eh_r + 1, RGB565(0xFF, 0xFA, 0xCC));
        /* 4. Front Doppler-boosted horizontal accretion belt crossing IN FRONT of shadow! */
        for (int32_t ring = eh_r + 3; ring <= eh_r + 23; ring++) {
            for (int32_t a = 0; a <= 32; a++) {
                int32_t rx = (egg_cos64(a) * ring) / 127;
                int32_t ry = (egg_sin64(a) * ring) / 420;
                bool doppler = (rx < 0); /* Approaching left side shines brighter white-gold */
                uint16_t ac = (ring < eh_r + 8) ? (doppler ? RGB565(0xFF, 0xFF, 0xF5) : RGB565(0xFE, 0xE2, 0x8A))
                              : (ring < eh_r + 15) ? RGB565(0xFB, 0x92, 0x3C)
                                                   : RGB565(0xC0, 0x84, 0xFC);
                px_set(cx + rx, cy + ry, ac);
            }
        }
    } else if (elapsed_ms < 2750) {
        /* Stage 2 (2.2..2.75s): Relativistic Core Flash + Full-Width Polar Jets */
        int32_t age = (int32_t)(elapsed_ms - 2200);
        int32_t r = 10 + (age * 28) / 550;
        px_glow_disc(cx, cy, r + 24, RGB565(0x38, 0xBD, 0xF8), 6);
        px_glow_disc(cx, cy, r + 10, RGB565(0xFF, 0xFF, 0xFF), 7);
        px_circle_fill(cx, cy, r, RGB565(0xFF, 0xFF, 0xFF));
        /* Blinding horizontal relativistic beam edge-to-edge */
        int32_t bh = 2 + (age * 5) / 550;
        px_rect(0, cy - bh, SPLASH_W, bh * 2 + 1, RGB565(0xE0, 0xF2, 0xFE));
        px_hline(0, cy, SPLASH_W, RGB565(0xFF, 0xFF, 0xFF));
        px_vline(cx, 0, SPLASH_H, RGB565(0xBA, 0xE6, 0xFD));
    } else if (elapsed_ms < 5250) {
        /* Stage 3 (2.75..5.25s): Twin Expanding Supernova Shockwaves + 24 Ejecta Rays */
        int32_t age = (int32_t)(elapsed_ms - 2750); /* 0..2500 ms */
        int32_t r1 = 12 + (age * 68) / 2500;
        int32_t r2 = MAX(4, r1 - 14);
        px_glow_disc(cx, cy, MIN(56, r1), RGB565(0xA7, 0x8B, 0xFA), 3);

        for (int i = 0; i < 24; i++) {
            int32_t a64 = (i * 64) / 24;
            int32_t dx = egg_cos64(a64);
            int32_t dy = egg_sin64(a64);
            int32_t x1 = cx + (dx * MAX(3, r1 - 14)) / 127;
            int32_t y1 = cy + (dy * MAX(3, r1 - 14)) / 127;
            int32_t x2 = cx + (dx * (r1 + 8)) / 127;
            int32_t y2 = cy + (dy * (r1 + 8)) / 127;
            uint16_t rc = (i % 3 == 0) ? RGB565(0x38, 0xBD, 0xF8)
                          : (i % 3 == 1) ? RGB565(0xFB, 0xBF, 0x24)
                                         : RGB565(0xFB, 0x71, 0x85);
            px_line(x1, y1, x2, y2, rc);
            px_set(x2, y2, RGB565(0xFF, 0xFF, 0xFF));
        }
        /* Outer electric-cyan shock front + inner blazing gold-coral plasma wave */
        px_circle_ring(cx, cy, r1, RGB565(0x38, 0xBD, 0xF8));
        px_circle_ring(cx, cy, r1 - 1, RGB565(0xE0, 0xF2, 0xFE));
        if (age < 1900) {
            px_circle_ring(cx, cy, r2, RGB565(0xFB, 0x92, 0x3C));
            px_circle_ring(cx, cy, MAX(2, r2 - 2), RGB565(0xFE, 0xF0, 0x8A));
        }
        px_circle_fill(cx, cy, 5, RGB565(0xFF, 0xFF, 0xFF));
    } else {
        /* Stage 4 (5.25..7.0s): Crab Nebula Glow + Rotating Twin-Beam Pulsar */
        int32_t age = (int32_t)(elapsed_ms - 5250);
        int32_t echo_r = 10 + (age * 58) / 1750;
        px_glow_disc(cx - 12, cy - 6, 36, RGB565(0xE8, 0x79, 0xF9), 3);
        px_glow_disc(cx + 14, cy + 8, 34, RGB565(0x06, 0xB6, 0xD4), 3);
        px_glow_disc(cx, cy, 26, RGB565(0xFB, 0xBF, 0x24), 2);
        px_circle_ring(cx, cy, echo_r, RGB565(0xA7, 0x8B, 0xFA));

        /* Rotating Pulsar twin lighthouse beams */
        int32_t pa = (tk * 5) & 63;
        int32_t bx = (egg_cos64(pa) * 62) / 127;
        int32_t by = (egg_sin64(pa) * 52) / 127;
        px_blend_line(cx - bx, cy - by, cx + bx, cy + by, RGB565(0x38, 0xBD, 0xF8), 6);
        px_line(cx - bx / 2, cy - by / 2, cx + bx / 2, cy + by / 2, RGB565(0xFF, 0xFF, 0xFF));
        px_circle_fill(cx, cy, 4 + (tk & 1), RGB565(0xFF, 0xFF, 0xFF));
        px_circle_ring(cx, cy, 8, RGB565(0x38, 0xBD, 0xF8));
    }
}

void sofle_art_render_milestone_egg(const struct sofle_art_egg_ctx *ctx) {
    int64_t elapsed = (ctx->elapsed_ms < 0) ? 0 : ctx->elapsed_ms;
    switch (ctx->kind) {
    case SOFLE_EGG_FIREWORKS:
        draw_egg_fireworks(elapsed);
        break;
    case SOFLE_EGG_TORNADO:
        draw_egg_tornado(elapsed);
        break;
    case SOFLE_EGG_DRAGON:
        draw_egg_dragon(elapsed);
        break;
    case SOFLE_EGG_UFO:
        draw_egg_ufo(elapsed);
        break;
    case SOFLE_EGG_METEORS:
        draw_egg_meteors(elapsed);
        break;
    case SOFLE_EGG_ROCKET:
        draw_egg_rocket(elapsed);
        break;
    case SOFLE_EGG_WHALE:
        draw_egg_whale(elapsed);
        break;
    case SOFLE_EGG_SUPERNOVA:
    default:
        draw_egg_supernova(elapsed);
        break;
    }
}

/* ============================================================================
 * Vibe Coding Monitor — 1:1 Native 124x116 Crisp Pixel-Art Companion Engine
 *   - ZERO extra static RAM: streams RLE directly onto stage_fb[0..14383] (< 0.25 ms!)
 *   - 100% razor-sharp 1:1 native ZipZipPipe pixel fidelity (zero rotation aliasing,
 *     zero neck distortion!) with harmonized Claude bust proportion
 *   - Organic bottom-pinned chest-expansion breathing (0..1 px normal, 0..2 px on DONE;
 *     lower bust hem stays 100% locked at y = COMP_H - 1 while head/neck/face rise cleanly!)
 *   - ALL 10 real anime expressions per character (40 faces total):
 *       SMILE / CALM / ALERT / SHY / POUT / HAPPY / FOCUS / SAD / BLINK / SPEAK
 *     with smooth 3-stage blinking (OPEN -> BLINK -> HAPPY -> BLINK -> OPEN),
 *     Grok VOICE lip-sync, and rich calm mood expressions!
 * ============================================================================ */

static void draw_4pt_star(int32_t cx, int32_t cy, int32_t arm, uint16_t col, uint16_t core) {
    for (int32_t k = -arm; k <= arm; k++) {
        int32_t a = (arm > 0) ? (7 - (iabs32(k) * 5) / arm) : 7;
        px_blend(cx + k, cy, col, CLAMP(a, 2, 7));
        px_blend(cx, cy + k, col, CLAMP(a, 2, 7));
    }
    if (arm >= 3) {
        px_blend(cx - 1, cy - 1, col, 4);
        px_blend(cx + 1, cy - 1, col, 4);
        px_blend(cx - 1, cy + 1, col, 4);
        px_blend(cx + 1, cy + 1, col, 4);
    }
    px_set(cx, cy, core);
}

static inline int32_t vibe_mod_pos(int64_t v, int32_t period) {
    int32_t r = (int32_t)(v % (int64_t)period);
    return (r < 0) ? (r + period) : r;
}

static inline int32_t vibe_phase_1024(int64_t t_ms, int32_t period_ms, int32_t offset_1024) {
    int32_t m = vibe_mod_pos(t_ms, period_ms);
    int64_t p = (((int64_t)m * 1024LL) / (int64_t)period_ms) + (int64_t)offset_1024;
    return (int32_t)((uint32_t)p & 1023U);
}

/* Smooth C1-continuous sine: phase in [0..1023] = [0..2*pi), returns [-256..+256] (Q8) */
static int32_t vibe_sin_q8(int32_t phase) {
    int32_t p = (int32_t)((uint32_t)phase & 1023U);
    int32_t sign = 1;
    if (p >= 512) {
        p -= 512;
        sign = -1;
    }
    int32_t y = (p * (512 - p)) >> 8;
    int32_t y2 = (y * y) >> 8;
    int32_t s = (y * 198 + y2 * 58 + 128) >> 8;
    return (sign < 0) ? -s : s;
}

/* Stream soft 64x64 RLE backdrop watermark (levels 0..3) strictly BEHIND portrait */
static void vibe_blit_wm64(uint8_t comp, int32_t ox, int32_t oy, uint16_t col, int32_t max_alpha) {
    uint8_t cid = (comp < SOFLE_COMP_COUNT) ? comp : 0U;
    const uint8_t *rle = vibe_comp_wms64[cid];
    const uint32_t rle_len = (uint32_t)vibe_comp_wm64_lens[cid];
    const uint32_t total = (uint32_t)VIBE_WM_SZ * (uint32_t)VIBE_WM_SZ;
    uint32_t px_i = 0U;

    for (uint32_t i = 0U; i < rle_len && px_i < total;) {
        uint8_t b = rle[i++];
        uint32_t cnt = 1U;
        uint8_t val = b;
        if ((b & 0x80U) != 0U) {
            cnt = (uint32_t)(b & 0x7FU) + 2U;
            val = (i < rle_len) ? rle[i++] : 0U;
        }
        if (val == 0U) {
            px_i += cnt;
            continue;
        }
        int32_t al = ((int32_t)(val & 3U) * max_alpha + 1) / 3;
        if (al < 1) {
            al = 1;
        }
        while (cnt-- > 0U && px_i < total) {
            int32_t sx = ox + (int32_t)(px_i % (uint32_t)VIBE_WM_SZ);
            int32_t sy = oy + (int32_t)(px_i / (uint32_t)VIBE_WM_SZ);
            px_blend(sx, sy, col, al);
            px_i++;
        }
    }
}

/* Crisp 19x19 rounded dark-glass brand logo badge with 15x15 4-bit anti-aliased official icon */
static void vibe_draw_brand_badge(uint8_t comp, int32_t bx, int32_t by, uint16_t rim_col) {
    uint8_t cid = (comp < SOFLE_COMP_COUNT) ? comp : 0U;
    uint16_t bg_fill, fg_a, fg_b;
    switch (cid) {
    case SOFLE_COMP_CODEX:
        /* OpenAI / Codex: deep obsidian-navy pill + pure white -> ice-cyan hex blossom */
        bg_fill = RGB565(0x0B, 0x15, 0x26);
        fg_a = RGB565(0xFF, 0xFF, 0xFF);
        fg_b = RGB565(0x7D, 0xD3, 0xFC);
        break;
    case SOFLE_COMP_CLAUDE:
        /* Claude / Anthropic: warm espresso pill + terracotta orange -> golden core sunburst */
        bg_fill = RGB565(0x24, 0x12, 0x0B);
        fg_a = RGB565(0xEA, 0x73, 0x3D);
        fg_b = RGB565(0xFD, 0xD0, 0x54);
        break;
    case SOFLE_COMP_GROK:
        /* Grok / xAI: deep charcoal-obsidian pill + crisp pure white -> silver orbital slash */
        bg_fill = RGB565(0x11, 0x09, 0x14);
        fg_a = RGB565(0xFF, 0xFF, 0xFF);
        fg_b = RGB565(0xE2, 0xE8, 0xF0);
        break;
    case SOFLE_COMP_DEEPSEEK:
        /* DeepSeek: deep abyssal-ocean pill + seafoam-sky -> DeepSeek cobalt spouting whale */
        bg_fill = RGB565(0x08, 0x14, 0x2E);
        fg_a = RGB565(0xBA, 0xE6, 0xFD);
        fg_b = RGB565(0x4D, 0x6B, 0xFE);
        break;
    case SOFLE_COMP_GEMINI:
    default:
        /* Google Gemini: midnight indigo pill + cyan-blue -> indigo -> violet-pink sparkle */
        bg_fill = RGB565(0x0F, 0x11, 0x2E);
        fg_a = RGB565(0x38, 0xBD, 0xF8);
        fg_b = RGB565(0xD8, 0xB4, 0xFE);
        break;
    }

    /* Rounded 19x19 dark-glass badge with crisp 1-px colored rim */
    px_rrect(bx, by, 19, 19, bg_fill, 4);
    px_hline(bx + 2, by, 15, rim_col);
    px_hline(bx + 2, by + 18, 15, rim_col);
    px_vline(bx, by + 2, 15, rim_col);
    px_vline(bx + 18, by + 2, 15, rim_col);
    px_set(bx + 1, by + 1, rim_col);
    px_set(bx + 17, by + 1, rim_col);
    px_set(bx + 1, by + 17, rim_col);
    px_set(bx + 17, by + 17, rim_col);

    const uint8_t *pack = vibe_comp_logos15[cid];
    for (int32_t ly = 0; ly < VIBE_LOGO_SZ; ly++) {
        for (int32_t lx = 0; lx < VIBE_LOGO_SZ; lx++) {
            uint32_t idx = (uint32_t)ly * (uint32_t)VIBE_LOGO_SZ + (uint32_t)lx;
            uint8_t byte = pack[idx >> 1];
            uint8_t a4 = ((idx & 1U) == 0U) ? (byte & 0x0FU) : (byte >> 4);
            if (a4 == 0U) {
                continue;
            }
            uint16_t fg;
            if (cid == SOFLE_COMP_GEMINI) {
                /* Google Gemini signature cyan -> sapphire -> violet diagonal sparkle gradient */
                int32_t t = lx + ly;
                if (t <= 14) {
                    fg = rgb565_lerp(RGB565(0x38, 0xBD, 0xF8), RGB565(0x81, 0x8C, 0xF8), t, 14);
                } else {
                    fg = rgb565_lerp(RGB565(0x81, 0x8C, 0xF8), RGB565(0xF0, 0xAB, 0xFC), t - 14, 14);
                }
            } else if (cid == SOFLE_COMP_CLAUDE) {
                /* Warm radial glow: golden hub -> signature Claude terracotta rays */
                int32_t dist = iabs32(lx - 7) + iabs32(ly - 7);
                fg = rgb565_lerp(fg_b, fg_a, CLAMP(dist, 0, 10), 10);
            } else if (cid == SOFLE_COMP_DEEPSEEK) {
                /* Vertical ocean whale glow: crisp icy spout -> bright cyan/cobalt whale body */
                fg = rgb565_lerp(fg_a, fg_b, ly, VIBE_LOGO_SZ - 1);
            } else {
                fg = rgb565_lerp(fg_a, fg_b, lx + ly, 28);
            }
            int32_t a8 = ((int32_t)a4 + 1) >> 1; /* 1..8 alpha */
            if (a8 >= 8) {
                px_set(bx + 2 + lx, by + 2 + ly, fg);
            } else {
                px_blend(bx + 2 + lx, by + 2 + ly, fg, a8);
            }
        }
    }
}

/* Stream RLE base portrait with bottom-pinned chest-expansion breathing (0..2 px).
 * Head, eyes, neck, and collar stay 100% pixel-perfect 1:1 while bottom hem stays pinned! */
static void vibe_blit_base_breathing(const struct vibe_rle_box *box, const uint16_t *pal,
                                     int32_t base_ox, int32_t base_oy, uint8_t breath_row,
                                     int32_t breath_px) {
    const uint32_t bw = (uint32_t)box->w;
    const uint32_t total = bw * (uint32_t)box->h;
    const uint8_t *rle = box->rle;
    const uint32_t rle_len = (uint32_t)box->rle_len;
    const int32_t ox = base_ox + (int32_t)box->x;
    const int32_t by = (int32_t)box->y;
    const int32_t br = (int32_t)breath_row;
    const int32_t r1 = br - 4;
    const int32_t r2 = br + 4;
    uint32_t px_i = 0U;

    for (uint32_t i = 0U; i < rle_len && px_i < total;) {
        uint8_t b = rle[i++];
        uint32_t cnt = 1U;
        uint8_t val = b;
        if ((b & 0x80U) != 0U) {
            cnt = (uint32_t)(b & 0x7FU) + 2U;
            val = (i < rle_len) ? rle[i++] : 0U;
        }
        if (val == 0U) {
            px_i += cnt;
            continue;
        }
        uint16_t col = pal[val & 0x3FU];
        while (cnt-- > 0U && px_i < total) {
            int32_t sx = ox + (int32_t)(px_i % bw);
            int32_t sy_c = by + (int32_t)(px_i / bw);
            if (breath_px <= 0) {
                px_set(sx, base_oy + sy_c, col);
            } else if (breath_px == 1) {
                if (sy_c < br) {
                    px_set(sx, base_oy + sy_c - 1, col);
                } else if (sy_c == br) {
                    px_set(sx, base_oy + sy_c - 1, col);
                    px_set(sx, base_oy + sy_c, col);
                } else {
                    px_set(sx, base_oy + sy_c, col);
                }
            } else {
                if (sy_c < r1) {
                    px_set(sx, base_oy + sy_c - 2, col);
                } else if (sy_c == r1) {
                    px_set(sx, base_oy + sy_c - 2, col);
                    px_set(sx, base_oy + sy_c - 1, col);
                } else if (sy_c < r2) {
                    px_set(sx, base_oy + sy_c - 1, col);
                } else if (sy_c == r2) {
                    px_set(sx, base_oy + sy_c - 1, col);
                    px_set(sx, base_oy + sy_c, col);
                } else {
                    px_set(sx, base_oy + sy_c, col);
                }
            }
            px_i++;
        }
    }
}

/* Stream sparse face-expression RLE patch locked 1:1 to head breathing offset */
static void vibe_blit_expr_patch(const struct vibe_rle_box *box, const uint16_t *pal,
                                 int32_t base_ox, int32_t base_oy, int32_t breath_px) {
    const uint32_t pw = (uint32_t)box->w;
    const uint32_t total = pw * (uint32_t)box->h;
    const uint8_t *rle = box->rle;
    const uint32_t rle_len = (uint32_t)box->rle_len;
    const int32_t ox = base_ox + (int32_t)box->x;
    const int32_t oy = base_oy + (int32_t)box->y - breath_px;
    uint32_t px_i = 0U;

    for (uint32_t i = 0U; i < rle_len && px_i < total;) {
        uint8_t b = rle[i++];
        uint32_t cnt = 1U;
        uint8_t val = b;
        if ((b & 0x80U) != 0U) {
            cnt = (uint32_t)(b & 0x7FU) + 2U;
            val = (i < rle_len) ? rle[i++] : 0U;
        }
        if (val == 0U) {
            px_i += cnt;
            continue;
        }
        uint16_t col = pal[val & 0x3FU];
        while (cnt-- > 0U && px_i < total) {
            int32_t sx = ox + (int32_t)(px_i % pw);
            int32_t sy = oy + (int32_t)(px_i / pw);
            px_set(sx, sy, col);
            px_i++;
        }
    }
}

void sofle_art_render_companion(const struct sofle_art_comp_ctx *ctx) {
    fb_w = COMP_W;
    fb_clip_h = COMP_H;

    uint8_t comp = (ctx->companion < SOFLE_COMP_COUNT) ? ctx->companion : SOFLE_COMP_GEMINI;
    int64_t t_ms = (ctx->now_ms >= 0) ? ctx->now_ms : ((int64_t)ctx->frame * 65LL);
    /* Framerate-independent smooth clocks (identical speed at 8/11/18 FPS!) */
    int32_t t_slow = (int32_t)((t_ms / 18LL) & 255LL);
    int32_t t_med = (int32_t)((t_ms / 11LL) & 255LL);
    uint32_t t_tick = (uint32_t)(t_ms / 140LL);

    /* 1. Per-Companion Themed Cyber-Studio Backdrop (harmonized w/ ZipZipPipe canon palettes) */
    uint16_t bg_top, bg_bot, acc, acc2;
    switch (comp) {
    case SOFLE_COMP_CODEX:
        bg_top = RGB565(0x09, 0x12, 0x22);
        bg_bot = RGB565(0x16, 0x20, 0x38);
        acc = RGB565(0x7D, 0xD3, 0xFC);
        acc2 = RGB565(0xC4, 0xB5, 0xFD);
        break;
    case SOFLE_COMP_CLAUDE:
        bg_top = RGB565(0x1F, 0x11, 0x0C);
        bg_bot = RGB565(0x36, 0x1B, 0x12);
        acc = RGB565(0xEA, 0x73, 0x3D);
        acc2 = RGB565(0xFB, 0xBF, 0x24);
        break;
    case SOFLE_COMP_GROK:
        bg_top = RGB565(0x0E, 0x08, 0x12);
        bg_bot = RGB565(0x28, 0x0C, 0x18);
        acc = RGB565(0xF4, 0x3F, 0x5E);
        acc2 = RGB565(0xFB, 0xBF, 0x24);
        break;
    case SOFLE_COMP_DEEPSEEK:
        bg_top = RGB565(0x06, 0x10, 0x26);
        bg_bot = RGB565(0x0F, 0x25, 0x4E);
        acc = RGB565(0x4D, 0x6B, 0xFE);
        acc2 = RGB565(0x38, 0xBD, 0xF8);
        break;
    case SOFLE_COMP_GEMINI:
    default:
        bg_top = RGB565(0x0C, 0x0E, 0x28);
        bg_bot = RGB565(0x20, 0x14, 0x3E);
        acc = RGB565(0x63, 0x66, 0xF1);
        acc2 = RGB565(0xC0, 0x84, 0xFC);
        break;
    }

    for (int32_t y = 0; y < COMP_H; y++) {
        uint16_t row_c = rgb565_lerp(bg_top, bg_bot, y, COMP_H - 1);
        px_hline(0, y, COMP_W, row_c);
    }

    /* Companion-specific signature background FX (all strictly BEHIND the portrait) */
    if (comp == SOFLE_COMP_GEMINI) {
        int32_t ax = 62 + ((sin256(t_slow) * 16) >> 7);
        px_glow_disc(ax, 54, 42, acc, 2);
        px_glow_disc(124 - ax, 44, 34, acc2, 2);
        static const int8_t sx[5] = {12, 110, 18, 106, 62};
        static const int8_t sy[5] = {16, 18, 44, 46, 10};
        for (int32_t i = 0; i < 5; i++) {
            int32_t arm = (((t_tick / 2U + (uint32_t)i) % 5U) == 0U) ? 4 : 2;
            draw_4pt_star(sx[i], sy[i], arm, (i & 1) ? acc2 : RGB565(0x38, 0xBD, 0xF8),
                          RGB565(0xFF, 0xFF, 0xFF));
        }
    } else if (comp == SOFLE_COMP_CODEX) {
        for (int32_t gx = 12; gx < COMP_W; gx += 16) {
            for (int32_t gy = 0; gy < COMP_H; gy += 2) {
                px_blend(gx, gy, acc, 1);
            }
        }
        int32_t scan_y = (int32_t)((t_ms / 28LL) % (int64_t)COMP_H);
        for (int32_t x = 0; x < COMP_W; x++) {
            px_blend(x, scan_y, acc2, 2);
        }
        px_glow_disc(62, 58, 44, acc, 2);
        for (int32_t c = 0; c < 4; c++) {
            int32_t rx = (c < 2) ? (8 + c * 9) : (100 + (c - 2) * 11);
            int32_t ry = (int32_t)(((t_ms / (34LL + c * 6LL)) + c * 29LL) % (int64_t)COMP_H);
            px_vline(rx, ry, 7, (c & 1) ? acc2 : acc);
            px_set(rx, ry + 7, RGB565(0xFF, 0xFF, 0xFF));
        }
    } else if (comp == SOFLE_COMP_CLAUDE) {
        px_glow_disc(62, 56, 46, acc, 2);
        int32_t base_a = (t_slow >> 1) & 255;
        for (int32_t r = 0; r < 8; r++) {
            int32_t a = (base_a + r * 32) & 255;
            int32_t x1 = 62 + ((cos256(a) * 58) >> 7);
            int32_t y1 = 56 + ((sin256(a) * 52) >> 7);
            px_blend_line(62, 56, x1, y1, acc2, 2);
        }
        for (int32_t i = 0; i < 4; i++) {
            int32_t mx = 10 + i * 34;
            int32_t my = 98 - (int32_t)(((t_ms / 48LL) + i * 24LL) % 86LL);
            px_circle_fill(mx, my, 1, acc2);
            px_blend(mx, my - 2, acc, 3);
        }
    } else if (comp == SOFLE_COMP_DEEPSEEK) {
        /* Deep-ocean bioluminescent caustic shafts + gently rising sea bubbles */
        px_glow_disc(62, 54, 48, acc, 2);
        px_glow_disc(34, 24, 30, acc2, 2);
        for (int32_t r = 0; r < 3; r++) {
            int32_t rx = 20 + r * 38 + ((sin256((t_slow + r * 55) & 255) * 6) >> 7);
            for (int32_t w = -1; w <= 1; w++) {
                px_blend_line(rx + w, 0, rx + w - 18, COMP_H - 1, acc2, (w == 0) ? 2 : 1);
            }
        }
        static const int8_t bx0[6] = {12, 24, 102, 114, 16, 108};
        for (int32_t i = 0; i < 6; i++) {
            int32_t by = COMP_H - 6 - (int32_t)(((t_ms / (42LL + i * 7LL)) + i * 19LL) % 104LL);
            int32_t bx = bx0[i] + ((sin256((t_med + i * 43) & 255) * 2) >> 7);
            int32_t br = (i % 3 == 0) ? 2 : 1;
            px_circle_ring(bx, by, br, acc2);
            px_set(bx - (br > 1 ? 1 : 0), by - (br > 1 ? 1 : 0), RGB565(0xE0, 0xF2, 0xFE));
        }
    } else {
        px_glow_disc(62, 56, 42, acc, 2);
        for (int32_t d = -2; d <= 2; d++) {
            px_blend_line(6, COMP_H - 10 + d, COMP_W - 6, 12 + d,
                          (d == 0) ? acc2 : acc, (d == 0) ? 5 : 2);
        }
        for (int32_t i = 0; i < 4; i++) {
            int32_t sx = (int32_t)(((t_ms / 24LL) + i * 31LL) % (int64_t)COMP_W);
            int32_t sy = 14 + i * 24;
            px_blend_line(sx, sy, sx - 8, sy + 4, (i & 1) ? acc : acc2, 4);
            px_set(sx, sy, RGB565(0xFF, 0xFF, 0xFF));
        }
    }

    /* Soft official AI brand 64x64 watermark in the studio backdrop (strictly BEHIND portrait!) */
    int32_t wm_ox = (ctx->vibe_state == SOFLE_VIBE_VOICE) ? 4 : 56;
    int32_t wm_oy = 12;
    int32_t wm_al = (sin256(t_slow) > 0) ? 2 : 1;
    vibe_blit_wm64(comp, wm_ox, wm_oy, (comp == SOFLE_COMP_GROK) ? acc : acc2, wm_al);

    /* State-reactive studio aura BEHIND character (never slashes across face or hair!) */
    if (ctx->vibe_state == SOFLE_VIBE_VOICE) {
        uint16_t vc = RGB565(0x22, 0xD3, 0xEE);
        int32_t r1 = 36 + (int32_t)((t_ms / 45LL) % 24LL);
        int32_t r2 = 36 + (int32_t)(((t_ms / 45LL) + 12LL) % 24LL);
        px_glow_disc(62, 62, 48, vc, 2);
        px_circle_ring(62, 64, r1, vc);
        px_circle_ring(62, 64, r2, RGB565(0x0E, 0x74, 0x90));
    } else if (ctx->vibe_state == SOFLE_VIBE_WAITING) {
        int32_t pa = (sin256((t_med * 2) & 255) > 0) ? 3 : 1;
        px_glow_disc(62, 58, 52, RGB565(0xFB, 0xBF, 0x24), pa);
    } else if (ctx->vibe_state == SOFLE_VIBE_ERROR) {
        int32_t pa = (sin256((t_med * 3) & 255) > 0) ? 3 : 1;
        px_glow_disc(62, 58, 52, RGB565(0xFB, 0x71, 0x85), pa);
    }

    /* 2. Soft Bottom-Pinned Breathing (0..1 px normal, 0..2 px on DONE; zero head distortion!) */
    const struct vibe_comp_asset *asset = &vibe_comp_assets[comp];
    const uint16_t *pal = vibe_comp_pals[comp];
    const bool typing_active = ctx->typing_hit || (ctx->wpm >= 30U);

    int32_t breath_period = (ctx->vibe_state == SOFLE_VIBE_DONE)       ? 1300
                            : (ctx->vibe_state == SOFLE_VIBE_THINKING) ? 3900
                                                                       : 1950;
    int32_t bs = vibe_sin_q8(vibe_phase_1024(t_ms, breath_period, comp * 210));
    int32_t breath_px;
    if (ctx->vibe_state == SOFLE_VIBE_DONE) {
        breath_px = (bs >= 145) ? 2 : ((bs >= -55) ? 1 : 0);
    } else {
        breath_px = (bs >= 24) ? 1 : 0;
    }

    /* 3. Expressive Personality Choreography across all 10 real anime expressions!
     *    Natural 3-stage blink (OPEN -> BLINK -> HAPPY -> BLINK -> OPEN) + occasional moods. */
    static const int16_t blink_start_ms[SOFLE_COMP_COUNT] = {845, 1170, 1040, 1235, 975};
    int32_t cm = vibe_mod_pos(t_ms, 3900);
    uint32_t cycle_idx = (uint32_t)((t_ms / 3900LL) % 3LL);
    int32_t bm = vibe_mod_pos(t_ms - (int64_t)blink_start_ms[comp], 3900);
    uint8_t blink_stage = 0U;
    if (bm < 65) {
        blink_stage = 1U;
    } else if (bm < 195) {
        blink_stage = 2U;
    } else if (bm < 260) {
        blink_stage = 1U;
    }

    uint8_t expr = VIBE_EXPR_SMILE;
    if (ctx->vibe_state == SOFLE_VIBE_DONE) {
        expr = VIBE_EXPR_HAPPY;
    } else if (ctx->vibe_state == SOFLE_VIBE_ERROR) {
        /* Surprised ALERT transitioning into adorable teary SAD! */
        expr = (cm >= 3120 || cm < 1300) ? VIBE_EXPR_SAD : VIBE_EXPR_ALERT;
    } else if (ctx->vibe_state == SOFLE_VIBE_WAITING) {
        if (blink_stage == 2U) {
            expr = VIBE_EXPR_HAPPY;
        } else if (blink_stage == 1U) {
            expr = VIBE_EXPR_BLINK;
        } else if (cm >= 1430 && cm < 2600) {
            /* Occasional adorable blushing SHY (or POUT on alternate cycles) while awaiting OK! */
            expr = ((cycle_idx & 1U) == 0U) ? VIBE_EXPR_SHY : VIBE_EXPR_POUT;
        } else {
            expr = VIBE_EXPR_ALERT;
        }
    } else if (ctx->vibe_state == SOFLE_VIBE_THINKING) {
        if (blink_stage == 2U) {
            expr = VIBE_EXPR_HAPPY;
        } else if (blink_stage == 1U) {
            expr = VIBE_EXPR_BLINK;
        } else if (cm >= 1560 && cm < 2665) {
            /* Cute thoughtful POUT / SHY beat mid-thinking! */
            expr = (cycle_idx == 0U) ? VIBE_EXPR_POUT
                   : (cycle_idx == 1U) ? VIBE_EXPR_SHY
                                       : VIBE_EXPR_CALM;
        } else if (cm >= 2665 && cm < 3380) {
            expr = VIBE_EXPR_CALM;
        } else {
            expr = VIBE_EXPR_FOCUS;
        }
    } else if (ctx->vibe_state == SOFLE_VIBE_VOICE) {
        int32_t sm = vibe_mod_pos(t_ms, 780);
        bool speaking = (sm >= 65 && sm < 250) || (sm >= 365 && sm < 560);
        if (blink_stage == 2U) {
            expr = VIBE_EXPR_HAPPY;
        } else if (blink_stage == 1U) {
            expr = VIBE_EXPR_BLINK;
        } else if (cm >= 1625 && cm < 2210) {
            /* Occasional cheeky POUT beat during voice chat! */
            expr = VIBE_EXPR_POUT;
        } else {
            expr = speaking ? VIBE_EXPR_SPEAK : VIBE_EXPR_SMILE;
        }
    } else {
        /* Normal CODING: warm SMILE + smooth 3-stage blink + occasional SHY / FOCUS / POUT! */
        if (blink_stage == 2U) {
            expr = VIBE_EXPR_HAPPY;
        } else if (blink_stage == 1U) {
            expr = VIBE_EXPR_BLINK;
        } else if (cm >= 1560 && cm < 2470) {
            expr = (cycle_idx == 0U) ? VIBE_EXPR_SHY
                   : (cycle_idx == 1U) ? VIBE_EXPR_FOCUS
                                       : VIBE_EXPR_POUT;
        } else {
            expr = VIBE_EXPR_SMILE;
        }
    }

    const int32_t base_ox = (COMP_W - VIBE_COMP_W) / 2; /* 6 px horizontal margin */
    const int32_t base_oy = COMP_H - VIBE_COMP_H;       /* 4 px top margin, bottom pinned! */
    vibe_blit_base_breathing(&asset->base, pal, base_ox, base_oy, asset->breath_row, breath_px);
    if (expr >= 1U && expr <= VIBE_EXPR_PATCH_COUNT) {
        vibe_blit_expr_patch(&asset->patches[expr - 1U], pal, base_ox, base_oy, breath_px);
    }

    /* 4. Clean Non-Obstructing Side Sparkles & Corner State Indicators */
    if (typing_active) {
        int32_t sy1 = 96 - (int32_t)((t_ms / 32LL) % 72LL);
        int32_t sy2 = 96 - (int32_t)(((t_ms / 32LL) + 36LL) % 72LL);
        draw_4pt_star(8, sy1, 2, acc2, RGB565(0xFF, 0xFF, 0xFF));
        draw_4pt_star(COMP_W - 9, sy2, 2, acc, RGB565(0xFF, 0xFF, 0xFF));
    }

    if (ctx->vibe_state == SOFLE_VIBE_VOICE) {
        uint16_t vc = RGB565(0x22, 0xD3, 0xEE);
        px_rrect(7, 7, 24, 11, RGB565(0x08, 0x33, 0x44), 3);
        px_rect_outline(7, 7, 24, 11, vc);
        px_text(11, 10, "MIC", RGB565(0xFF, 0xFF, 0xFF));
        for (int32_t b = 0; b < 4; b++) {
            int32_t a = (int32_t)(((t_ms / 6LL) + b * 55LL) & 255LL);
            int32_t bh = 3 + (((sin256(a) + 128) * 6) >> 8);
            px_rect(9 + b * 5, 29 - bh, 3, bh, (b & 1) ? RGB565(0xFF, 0xFF, 0xFF) : vc);
        }
    } else if (ctx->vibe_state == SOFLE_VIBE_THINKING) {
        for (int32_t i = 0; i < 3; i++) {
            int32_t a = (int32_t)(((t_ms / 10LL) + i * 85LL) & 255LL);
            int32_t tx = (COMP_W - 18) + ((cos256(a) * 8) >> 7);
            int32_t ty = 17 + ((sin256(a) * 6) >> 7);
            px_circle_fill(tx, ty, 2, (i == 0) ? RGB565(0xFF, 0xFF, 0xFF) : acc2);
        }
    } else if (ctx->vibe_state == SOFLE_VIBE_WAITING) {
        int32_t by = 7 + ((sin256((t_med * 2) & 255) > 0) ? 0 : 1);
        uint16_t am = RGB565(0xFB, 0xBF, 0x24);
        px_rrect(COMP_W - 31, by, 24, 12, RGB565(0x45, 0x1A, 0x03), 3);
        px_rect_outline(COMP_W - 31, by, 24, 12, am);
        px_text(COMP_W - 27, by + 3, "OK!", am);
    } else if (ctx->vibe_state == SOFLE_VIBE_DONE) {
        uint16_t gr = RGB565(0x34, 0xD3, 0x99);
        int32_t dy = (sin256((t_med * 2) & 255) > 0) ? 1 : 0;
        draw_4pt_star(30, 13 + dy, 3, gr, RGB565(0xFF, 0xFF, 0xFF));
        draw_4pt_star(COMP_W - 14, 16 - dy, 4, RGB565(0xFD, 0xE0, 0x47),
                      RGB565(0xFF, 0xFF, 0xFF));
    } else if (ctx->vibe_state == SOFLE_VIBE_ERROR) {
        uint16_t er = RGB565(0xFB, 0x71, 0x85);
        px_rrect(COMP_W - 29, 7, 22, 12, RGB565(0x4C, 0x05, 0x19), 3);
        px_rect_outline(COMP_W - 29, 7, 22, 12, er);
        px_text(COMP_W - 25, 10, "ERR", er);
    }

    /* Crisp Official AI Brand Logo Badge (top-left normally; top-right on VOICE to clear MIC) */
    if (ctx->vibe_state == SOFLE_VIBE_VOICE) {
        vibe_draw_brand_badge(comp, COMP_W - 24, 5, acc);
    } else {
        vibe_draw_brand_badge(comp, 5, 5, acc);
    }

    /* 5. Crisp 4-Corner Tactical Coding Reticle when Coding Mode is Active */
    if (ctx->coding_mode) {
        uint16_t rc = (ctx->vibe_state == SOFLE_VIBE_WAITING) ? RGB565(0xFB, 0xBF, 0x24)
                      : (ctx->vibe_state == SOFLE_VIBE_ERROR) ? RGB565(0xFB, 0x71, 0x85)
                                                              : acc2;
        px_hline(1, 1, 8, rc);
        px_vline(1, 1, 8, rc);
        px_hline(COMP_W - 9, 1, 8, rc);
        px_vline(COMP_W - 2, 1, 8, rc);
        px_hline(1, COMP_H - 2, 8, rc);
        px_vline(1, COMP_H - 9, 8, rc);
        px_hline(COMP_W - 9, COMP_H - 2, 8, rc);
        px_vline(COMP_W - 2, COMP_H - 9, 8, rc);
    }
}
