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

#define STAGE_W ((int32_t)SOFLE_ART_STAGE_W)
#define STAGE_H ((int32_t)SOFLE_ART_STAGE_H)
#define SOFLE_H ((int32_t)SOFLE_ART_SOFLE_H)

#define RGB565(r, g, b)                                                                            \
    ((uint16_t)((((uint16_t)(r) & 0xF8U) << 8) | (((uint16_t)(g) & 0xFCU) << 3) |                  \
                (((uint16_t)(b) & 0xF8U) >> 3)))

static uint16_t stage_fb[SOFLE_ART_STAGE_W * SOFLE_ART_STAGE_H];

static const lv_image_dsc_t stage_img_dsc = {
    .header = {
        .magic = LV_IMAGE_HEADER_MAGIC,
        .cf = LV_COLOR_FORMAT_RGB565,
        .flags = 0,
        .w = SOFLE_ART_STAGE_W,
        .h = SOFLE_ART_STAGE_H,
        .stride = SOFLE_ART_STAGE_W * 2U,
    },
    .data_size = sizeof(stage_fb),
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

static int32_t fb_clip_h = STAGE_H;

const lv_image_dsc_t *sofle_art_get_stage_dsc(void) {
    return &stage_img_dsc;
}

const lv_image_dsc_t *sofle_art_get_sofle_dsc(void) {
    return &sofle_img_dsc;
}

static const char *const theme_names[SOFLE_ART_THEME_COUNT] = {
    "MAC 1984",   "HELLO 1984", "TOASTERS",  "BONGO CAT", "LUNA DOG",
    "NIGHT WALK", "CYBER EYES", "APPLE EQ",  "MATRIX",    "SYNTHWAVE",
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

static inline void px_clear(uint16_t col, int32_t h) {
    fb_clip_h = h;
    int32_t n = STAGE_W * h;
    for (int32_t i = 0; i < n; i++) {
        stage_fb[i] = col;
    }
}

static inline void px_set(int32_t x, int32_t y, uint16_t col) {
    if ((uint32_t)x < (uint32_t)STAGE_W && (uint32_t)y < (uint32_t)fb_clip_h) {
        stage_fb[y * STAGE_W + x] = col;
    }
}

static void px_rect(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t col) {
    if (w <= 0 || h <= 0) {
        return;
    }
    int32_t x0 = (x < 0) ? 0 : x;
    int32_t y0 = (y < 0) ? 0 : y;
    int32_t x1 = (x + w > STAGE_W) ? STAGE_W : (x + w);
    int32_t y1 = (y + h > fb_clip_h) ? fb_clip_h : (y + h);
    for (int32_t yy = y0; yy < y1; yy++) {
        uint16_t *row = &stage_fb[yy * STAGE_W];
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
    int32_t x1 = (x + w > STAGE_W) ? STAGE_W : (x + w);
    int32_t y1 = (y + h > fb_clip_h) ? fb_clip_h : (y + h);
    for (int32_t yy = y0; yy < y1; yy++) {
        uint16_t *row = &stage_fb[yy * STAGE_W];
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

    /* Classic white top menu bar */
    px_rect(0, 0, STAGE_W, 10, c_wht);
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

    px_text(17, 3, "FILE  EDIT  VIEW  SPEC", c_ink);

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

    /* Pinstripe title bar + close box + centered "SOFLE MAC" */
    for (int32_t py = wy + 2; py <= wy + 8; py += 2) {
        px_hline(wx + 2, py, ww - 4, c_ink);
    }
    px_rect(wx + 4, wy + 2, 7, 7, c_wht);
    px_rect_outline(wx + 5, wy + 3, 5, 5, c_ink);
    const char *title = "SOFLE MAC";
    int32_t tw = px_text_w(title);
    int32_t tx = wx + (ww - tw) / 2;
    px_rect(tx - 3, wy + 1, tw + 6, 9, c_wht);
    px_text(tx, wy + 3, title, c_ink);
    px_hline(wx, wy + 10, ww, c_ink);

    /* Info bar */
    px_text(wx + 5, wy + 12, "3 ITEMS", c_ink);
    px_text(wx + 66, wy + 12, "640K FREE", c_ink);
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

    /* Window icons: Blinking Happy Mac, 3.5" Floppy, Live WPM NotePad */
    cmap_init(cm);
    cm['K'] = c_ink; cm['W'] = c_bg; cm['P'] = c_crt; cm['S'] = c_shd;
    bool blink = ((ctx->frame % 46U) == 0U);
    px_blit(wx + 9, wy + 24, blink ? SPR_HAPPY_MAC_BLINK : SPR_HAPPY_MAC,
            ARRAY_SIZE(SPR_HAPPY_MAC), cm, false);
    px_text(wx + 6, wy + 44, "SYSTEM", c_ink);

    cm['W'] = c_wht;
    px_blit(wx + 41, wy + 25, SPR_FLOPPY, ARRAY_SIZE(SPR_FLOPPY), cm, false);
    px_text(wx + 38, wy + 44, "SOFLE", c_ink);

    int32_t nx = wx + 66, ny = wy + 23;
    px_rect(nx, ny, 29, 19, c_bg);
    px_rect_outline(nx, ny, 29, 19, c_ink);
    px_hline(nx + 2, ny + 3, 25, c_shd);
    char nbuf[8];
    snprintf(nbuf, sizeof(nbuf), "%uWPM", (unsigned)ctx->wpm);
    px_text(nx + 4, ny + 5, nbuf, c_ink);
    px_text(nx + 4, ny + 12, ctx->wpm >= 50U ? "TURBO" : "READY", c_ink);
    px_text(wx + 71, wy + 44, "NOTE", c_ink);

    /* Desktop right column: Startup Floppy & Trash Can */
    cm['S'] = c_blu; cm['P'] = c_wht; cm['W'] = c_wht;
    px_blit(126, 15, SPR_FLOPPY, ARRAY_SIZE(SPR_FLOPPY), cm, false);
    px_rect(120, 31, 26, 7, c_wht);
    px_text(121, 32, "DONGLE", c_ink);

    px_blit(127, 47, SPR_TRASH, ARRAY_SIZE(SPR_TRASH), cm, false);
    px_rect(122, 63, 22, 7, c_wht);
    px_text(123, 64, "TRASH", c_ink);

    /* Subtle animated Mac arrow cursor */
    int32_t cur_x = 58 + (sin32_lut[(ctx->frame / 2U) & 31U] / 18);
    int32_t cur_y = 46 + (sin32_lut[((ctx->frame / 3U) + 8U) & 31U] / 26);
    px_blit(cur_x, cur_y, SPR_MAC_CURSOR, ARRAY_SIZE(SPR_MAC_CURSOR), cm, false);

    snprintf(fl, fl_sz, "MAC 1984 // FINDER");
    snprintf(fr, fr_sz, "%u WPM", (unsigned)ctx->wpm);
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
    px_text(18, 6, "MACINTOSH  1984", c_gry);

    uint32_t sec = (uint32_t)((ctx->now_ms / 1000LL) % 3600LL);
    char clk[16];
    snprintf(clk, sizeof(clk), "%02u:%02u", (unsigned)(sec / 60U), (unsigned)(sec % 60U));
    px_text(124, 6, clk, c_ink);
    px_hline(6, 14, STAGE_W - 12, c_gry);

    /* Centered cursive `hello.` with subtle highlight shadow */
    int32_t hx = (STAGE_W - 81) / 2;
    int32_t hy = 20;
    cmap_init(cm);
    cm['#'] = c_hi;
    px_blit(hx + 1, hy + 1, SPR_HELLO_CURSIVE, ARRAY_SIZE(SPR_HELLO_CURSIVE), cm, false);
    cm['#'] = c_ink;
    px_blit(hx, hy, SPR_HELLO_CURSIVE, ARRAY_SIZE(SPR_HELLO_CURSIVE), cm, false);

    /* 6-color Apple Rainbow ribbon (gently shifts color phase when typing fast!) */
    uint32_t shift = (ctx->wpm >= 25U) ? ((ctx->frame / 4U) % 6U) : 0U;
    for (int32_t i = 0; i < 6; i++) {
        px_rect(10 + i * 21, 46, 21, 3, rb[(i + (int32_t)shift) % 6]);
    }
    px_rect(10 + 6 * 21, 46, 4, 3, rb[(5 + (int32_t)shift) % 6]);

    /* Happy Mac + greeting */
    cmap_init(cm);
    cm['K'] = c_ink; cm['W'] = c_hi; cm['P'] = c_crt; cm['S'] = c_gry;
    bool blink = ((ctx->frame % 42U) == 0U);
    px_blit(10, 54, blink ? SPR_HAPPY_MAC_BLINK : SPR_HAPPY_MAC,
            ARRAY_SIZE(SPR_HAPPY_MAC), cm, false);
    px_text(31, 57, "WELCOME TO MACINTOSH.", c_ink);
    char sub[28];
    snprintf(sub, sizeof(sub), "SOFLE OS // %u WPM", (unsigned)ctx->wpm);
    px_text(31, 65, sub, c_gry);

    snprintf(fl, fl_sz, "HELLO 1984 // RETRO");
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

    px_text(4, 3, "AFTER DARK // 1989", c_mid);
    char flp[12];
    snprintf(flp, sizeof(flp), "FLAP:%u", (unsigned)ctx->wpm);
    px_text(112, 3, flp, c_cyn);

    uint16_t tmap[128], bmap[128];
    cmap_init(tmap);
    tmap['K'] = c_out; tmap['W'] = c_wht; tmap['L'] = c_lt; tmap['G'] = c_mid;
    tmap['S'] = c_shd; tmap['D'] = c_slot; tmap['T'] = c_tst; tmap['A'] = c_knob;
    cmap_init(bmap);
    bmap['K'] = c_out; bmap['B'] = c_crst; bmap['T'] = c_tst; bmap['Y'] = c_but;

    /* Smooth diagonal top-right -> bottom-left glide speed scales with WPM! */
    int32_t spd = 1 + (ctx->wpm / 28);
    int32_t prog = (int32_t)(ctx->frame * (uint32_t)spd);

    static const int16_t t_init[3][2] = {{64, 14}, {122, 26}, {32, 48}};
    for (int i = 0; i < 3; i++) {
        int32_t px = ((t_init[i][0] - (prog + i * 24)) % 196 + 196) % 196 - 38;
        int32_t py = ((t_init[i][1] + (prog / 2 + i * 16)) % 92) - 10;
        px_line(px + 28, py + 4, px + 36, py - 1, c_strk);
        bool up = (((ctx->frame / (ctx->wpm >= 45U ? 2U : 4U)) + (uint32_t)i) & 1U) == 0U;
        if (up) {
            px_blit(px, py, SPR_TOASTER_UP, ARRAY_SIZE(SPR_TOASTER_UP), tmap, false);
        } else {
            px_blit(px, py + 3, SPR_TOASTER_DN, ARRAY_SIZE(SPR_TOASTER_DN), tmap, false);
        }
    }

    static const int16_t b_init[2][2] = {{20, 22}, {94, 46}};
    for (int i = 0; i < 2; i++) {
        int32_t px = ((b_init[i][0] - (prog + i * 40)) % 180 + 180) % 180 - 16;
        int32_t py = ((b_init[i][1] + (prog / 2 + i * 22)) % 84) - 6;
        px_line(px + 12, py + 2, px + 18, py - 2, c_strk);
        px_blit(px, py, SPR_TOAST, ARRAY_SIZE(SPR_TOAST), bmap, false);
    }

    uint32_t mult10 = 10U + (ctx->wpm / 5U);
    snprintf(fl, fl_sz, "FLYING TOASTERS!");
    snprintf(fr, fr_sz, "SPEED %u.%uX", (unsigned)(mult10 / 10U), (unsigned)(mult10 % 10U));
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

    /* Header */
    px_text(4, 3, "BONGO CAT // COZY DESK", c_cyn);
    px_text(120, 3, ctx->wpm >= 55U ? "TURBO!" : (ctx->bongo_tapping ? "TYPE!" : "CHILL"),
            ctx->wpm >= 55U ? c_grn : c_mut);

    /* Floating music notes (bobbing gently when typing!) */
    uint16_t cm[128];
    int32_t nbob = ctx->bongo_tapping ? ((ctx->frame & 2U) ? -2 : 0) : 0;
    cmap_init(cm);
    cm['C'] = c_cyn;
    px_blit(40, 14 + nbob, SPR_MUSIC_NOTE, ARRAY_SIZE(SPR_MUSIC_NOTE), cm, false);
    cm['C'] = c_grn;
    px_blit(112, 15 - nbob, SPR_MUSIC_NOTE, ARRAY_SIZE(SPR_MUSIC_NOTE), cm, false);
    if (ctx->bongo_tapping) {
        px_rect(105, 11, 2, 2, c_amb);
        px_set(102, 22, c_pnk);
        px_set(38, 28, c_amb);
    }

    /* Determine live left/right paw slam state */
    bool l_slam = ctx->left_hit || (ctx->bongo_tapping && ((ctx->bongo_paw & 1U) == 0U));
    bool r_slam = ctx->right_hit || (ctx->bongo_tapping && ((ctx->bongo_paw & 1U) != 0U));
    if (l_slam && r_slam && !ctx->left_hit && !ctx->right_hit) {
        r_slam = false;
    }

    /* Plump Bongo Cat body centered between the two Sofle halves */
    cmap_init(cm);
    cm['K'] = c_out; cm['W'] = c_fur; cm['S'] = c_shd;
    cm['P'] = c_pnk; cm['E'] = c_eye; cm['H'] = c_wht;
    px_blit(53, 24, SPR_BONGO_BODY, ARRAY_SIZE(SPR_BONGO_BODY), cm, false);

    /* Blink animation */
    if ((ctx->frame % 44U) == 0U) {
        px_rect(61, 32, 6, 4, c_fur);
        px_rect(79, 32, 6, 4, c_fur);
        px_hline(62, 34, 4, c_eye);
        px_hline(80, 34, 4, c_eye);
    }

    /* Raised paw(s) above desk showing pink toe beans */
    if (!r_slam) {
        px_blit(86, 33, SPR_BONGO_PAW_UP, ARRAY_SIZE(SPR_BONGO_PAW_UP), cm, false);
    }
    if (!l_slam) {
        px_blit(50, 33, SPR_BONGO_PAW_UP, ARRAY_SIZE(SPR_BONGO_PAW_UP), cm, true);
    }

    /* Desk surface + dark desk mat */
    px_rect(0, 47, STAGE_W, 29, c_desk);
    px_hline(0, 47, STAGE_W, c_cyn);
    px_hline(0, 48, STAGE_W, c_cynd);
    px_rect(12, 49, 126, 25, c_bg);
    px_rect_outline(12, 49, 126, 25, c_dim);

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
        px_line(41, 46, 37, 42, c_cyn);
        px_line(44, 43, 42, 39, c_amb);
        px_line(38, 49, 34, 48, c_cyn);
    }
    if (r_slam) {
        px_blit(93, 45, SPR_BONGO_PAW_SLAM, ARRAY_SIZE(SPR_BONGO_PAW_SLAM), cm, true);
        px_line(108, 46, 112, 42, c_grn);
        px_line(105, 43, 107, 39, c_amb);
        px_line(111, 49, 115, 48, c_grn);
    }

    snprintf(fl, fl_sz,
             ctx->caps_on ? "CAPS LOCK ACTIVE!"
                          : (ctx->wpm >= 60U ? "TURBO TYPING!!"
                                             : (ctx->bongo_tapping ? "HAPPY TYPING!" : "CHILL DESK")));
    snprintf(fr, fr_sz, "%u WPM", (unsigned)ctx->wpm);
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

    int32_t spd = (ctx->wpm >= 55U) ? 3 : ((ctx->wpm >= 18U) ? 2 : 1);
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

    px_text(4, 3, "LUNA // SHIBA RUN", c_amb);
    const char *tag = (ctx->wpm >= 55U) ? "TURBO!" : ((ctx->wpm >= 20U) ? "SPRINT!" : "TROTS");
    px_text(118, 3, tag, c_grs1);

    /* Animated dust puffs when moving fast */
    if (ctx->wpm >= 15U || ctx->bongo_tapping) {
        int32_t dp = (int32_t)(ctx->frame & 3U);
        px_circle_fill(38 - dp, 52, 3, c_fnc);
        px_circle_fill(30 - dp, 53, 2, c_cld);
    }

    uint16_t cm[128];
    cmap_init(cm);
    cm['K'] = c_out; cm['O'] = c_coat; cm['W'] = c_crm;
    cm['R'] = c_scrf; cm['P'] = c_scrf; cm['E'] = c_out; cm['H'] = c_wht;
    bool stride = ((ctx->frame / (ctx->wpm >= 45U ? 2U : 4U)) & 1U) == 0U;
    int32_t bob = stride ? 0 : -1;
    px_blit(44, 37 + bob, stride ? SPR_LUNA_RUN1 : SPR_LUNA_RUN2,
            ARRAY_SIZE(SPR_LUNA_RUN1), cm, false);

    if (ctx->wpm >= 20U || ctx->bongo_tapping) {
        px_rrect(98, 25, 28, 11, c_sky0, 2);
        px_rect_outline(98, 25, 28, 11, c_amb);
        px_text(102, 28, (ctx->wpm >= 60U) ? "WOOF!" : "RUN!!", c_amb);
        px_set(95, 36, c_amb);
    }

    snprintf(fl, fl_sz,
             ctx->wpm >= 55U ? "LUNA: TURBO RUN!"
                             : (ctx->wpm >= 20U ? "LUNA: SPRINTING" : "LUNA: WALKING"));
    snprintf(fr, fr_sz, "%u WPM", (unsigned)ctx->wpm);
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

    px_text(4, 3, "ROOFTOP // NIGHT WALK", c_pur);

    /* Cat position paces gently & responds to last_half / pet_world_x */
    int32_t phase = (int32_t)((ctx->frame / 2U) % 72U);
    bool go_left = (phase >= 36);
    int32_t offset = go_left ? (71 - phase) : phase; /* 0..35 */
    int32_t cat_x = 24 + offset;
    int32_t fish_x = go_left ? (cat_x - 26) : (cat_x + 56);
    if (fish_x < 18) fish_x = 18;
    if (fish_x > 118) fish_x = 118;
    int32_t fish_y = 38 + (sin32_lut[(ctx->frame * 2U) & 31U] / 48);

    uint16_t cm[128];
    cmap_init(cm);
    cm['K'] = c_out; cm['O'] = c_org; cm['D'] = c_drk;
    cm['W'] = c_crm; cm['P'] = c_pnk; cm['E'] = c_out; cm['H'] = c_crm;
    bool step = ((ctx->frame / 4U) & 1U) == 0U;
    px_blit(cat_x, 44, step ? SPR_TABBY_1 : SPR_TABBY_2, ARRAY_SIZE(SPR_TABBY_1), cm, go_left);

    /* Dangling golden fish lure + string + sparkle trail */
    px_vline(fish_x + 10, 14, fish_y - 13, c_trim);
    cmap_init(cm);
    cm['K'] = c_out; cm['Y'] = c_yel; cm['A'] = c_amb;
    cm['O'] = c_org; cm['E'] = c_out; cm['H'] = c_crm;
    px_blit(fish_x, fish_y, SPR_FISH, ARRAY_SIZE(SPR_FISH), cm, go_left);

    int32_t sp_x = go_left ? (fish_x + 23) : (fish_x - 8);
    px_rect(sp_x, fish_y + 3, 2, 2, c_yel);
    px_set(sp_x + (go_left ? 4 : -4), fish_y + 6, c_cyn);

    snprintf(fl, fl_sz, "CAT CHASING FISH!");
    snprintf(fr, fr_sz, "KEYS %lu", (unsigned long)ctx->key_count);
    *fcol = 0xFB923CU;
    *bcol = 0x303A4AU;
}

/* ============================================================================
 * Theme 6: EYES v2 — Layered Neon Cyber Visor Eyes + Expressions
 * ============================================================================ */

static void draw_theme_eyes(const struct sofle_art_ctx *ctx, char *fl, size_t fl_sz, char *fr,
                            size_t fr_sz, uint32_t *fcol, uint32_t *bcol) {
    const uint16_t c_bg = RGB565(0x06, 0x0A, 0x12);
    const uint16_t c_scan = RGB565(0x0B, 0x13, 0x20);
    const uint16_t c_halo = ctx->caps_on ? RGB565(0x45, 0x12, 0x20) : RGB565(0x0E, 0x2C, 0x42);
    const uint16_t c_mid = ctx->caps_on ? RGB565(0xBE, 0x29, 0x48) : RGB565(0x19, 0x7A, 0xB8);
    const uint16_t c_main = ctx->caps_on ? RGB565(0xFB, 0x71, 0x85) : RGB565(0x38, 0xBD, 0xF8);
    const uint16_t c_shn = ctx->caps_on ? RGB565(0xFD, 0xA4, 0xAF) : RGB565(0x8C, 0xE6, 0xFF);
    const uint16_t c_wht = RGB565(0xF8, 0xFA, 0xFC);
    const uint16_t c_pup = RGB565(0x09, 0x0E, 0x17);
    const uint16_t c_grn = RGB565(0x34, 0xD3, 0x99);
    const uint16_t c_blsh = RGB565(0xFB, 0x71, 0x85);
    const uint16_t c_hud = RGB565(0x60, 0xA5, 0xFA);

    px_clear(c_bg, STAGE_H);
    for (int32_t y = 0; y < STAGE_H; y += 3) {
        px_hline(0, y, STAGE_W, c_scan);
    }

    /* Corner HUD visor brackets */
    px_hline(3, 11, 7, c_hud);   px_vline(3, 11, 7, c_hud);
    px_hline(140, 11, 7, c_hud); px_vline(146, 11, 7, c_hud);
    px_hline(3, 72, 7, c_hud);   px_vline(3, 66, 7, c_hud);
    px_hline(140, 72, 7, c_hud); px_vline(146, 66, 7, c_hud);

    /* Gaze offset tracks active keyboard half or linked eye_gaze */
    int32_t gx = 0;
    const char *gtxt = "CENTER";
    if (ctx->left_hit || ctx->last_half == 0U) {
        gx = -6;
        gtxt = "LOOK < L";
    } else if (ctx->right_hit || ctx->last_half == 1U) {
        gx = 6;
        gtxt = "LOOK > R";
    }
    if (!ctx->bongo_tapping && ctx->wpm < 5U) {
        int32_t sway = sin32_lut[(ctx->frame / 3U) & 31U] / 24;
        gx = sway;
        gtxt = (sway < -2) ? "LOOK < L" : ((sway > 2) ? "LOOK > R" : "IDLE");
    }

    px_text(4, 3, "SOFLE CYBER EYES", c_main);
    px_text(114, 3, ctx->caps_on ? "CAPS!!" : gtxt, ctx->caps_on ? c_main : c_grn);

    bool blink = ((ctx->frame % 54U) == 0U);
    bool wink = ((ctx->frame % 97U) >= 94U);

    for (int e = 0; e < 2; e++) {
        int32_t ex = (e == 0) ? 25 : 81;
        int32_t ey = 16;
        if (blink || (wink && e == 1)) {
            px_rrect(ex, ey + 19, 44, 7, c_main, 3);
            px_hline(ex + 4, ey + 21, 36, c_shn);
            continue;
        }
        px_rrect(ex - 2, ey - 2, 48, 48, c_halo, 11);
        px_rrect(ex, ey, 44, 44, c_main, 10);
        px_rrect(ex + 4, ey + 2, 36, 7, c_shn, 3);

        int32_t ppx = ex + 13 + gx;
        int32_t ppy = ey + 12;
        px_rrect(ppx - 1, ppy - 1, 20, 24, c_mid, 6);
        px_rrect(ppx, ppy, 18, 22, c_pup, 5);
        px_rrect(ppx + 3, ppy + 3, 6, 7, c_wht, 2);
        px_rrect(ppx + 11, ppy + 14, 4, 4, c_main, 1);
        px_set(ppx + 12, ppy + 15, c_wht);

        if (ctx->caps_on) {
            /* Fierce slanted cyber eyebrows */
            if (e == 0) {
                px_line(ex + 4, ey - 2, ex + 40, ey + 8, c_bg);
                px_line(ex + 4, ey - 1, ex + 40, ey + 9, c_bg);
                px_line(ex + 4, ey - 3, ex + 40, ey + 7, c_main);
            } else {
                px_line(ex + 4, ey + 8, ex + 40, ey - 2, c_bg);
                px_line(ex + 4, ey + 9, ex + 40, ey - 1, c_bg);
                px_line(ex + 4, ey + 7, ex + 40, ey - 3, c_main);
            }
        } else {
            px_hline(ex + 6, ey - 4, 32, c_main);
            px_hline(ex + 8, ey - 5, 28, c_halo);
        }
    }

    /* Pixel blush bars (`///`) */
    for (int side = 0; side < 2; side++) {
        int32_t bx = (side == 0) ? 17 : 125;
        for (int i = 0; i < 3; i++) {
            px_line(bx + i * 3, 66, bx + i * 3 + 1, 63, c_blsh);
        }
    }

    /* Responsive mouth */
    if (ctx->caps_on) {
        px_hline(69, 65, 12, c_main);
    } else {
        px_hline(70, 65, 10, c_main);
        px_set(69, 64, c_main); px_set(80, 64, c_main);
        px_set(68, 63, c_mid);  px_set(81, 63, c_mid);
    }

    snprintf(fl, fl_sz,
             ctx->caps_on ? "MOOD: FIERCE CAPS!"
                          : ((gx < 0) ? "GAZE: LEFT HALF"
                                      : ((gx > 0) ? "GAZE: RIGHT HALF" : "GAZE: CENTER")));
    snprintf(fr, fr_sz, "CAPS=FIERCE");
    *fcol = ctx->caps_on ? 0xFB7185U : 0x38BDF8U;
    *bcol = ctx->caps_on ? 0xFB7185U : 0x38BDF8U;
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

    px_text(4, 3, "APPLE RAINBOW // EQ", c_amb);
    char pk[12];
    snprintf(pk, sizeof(pk), "PEAK %u", (unsigned)ctx->wpm_peak);
    px_text(110, 3, pk, c_wht);

    /* Update 16 reactive spectrum bars + gravity peak-hold caps */
    int32_t base_amp = 3 + (ctx->wpm / 9) + (ctx->bongo_tapping ? 4 : 0);
    if (base_amp > 14) base_amp = 14;
    for (int i = 0; i < 16; i++) {
        int32_t s = sin32_lut[((ctx->frame * 2U) + (uint32_t)i * 3U) & 31U];
        int32_t target = base_amp + (s * 4) / 128;
        if (ctx->left_hit && i < 8) target += 3;
        if (ctx->right_hit && i >= 8) target += 3;
        if (target < 1) target = 1;
        if (target > 14) target = 14;

        if (target > eq_lvl[i]) {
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
            px_rect(bx, sy, 6, 2, (seg < eq_lvl[i]) ? bar_cols[i] : c_off);
        }
        int32_t ps = (eq_peak[i] > 0) ? (eq_peak[i] - 1) : 0;
        if (ps > 13) ps = 13;
        px_rect(bx, 51 - ps * 3, 6, 2, c_wht);
    }

    /* Bottom phosphor oscilloscope strip */
    px_rect(6, 57, 138, 15, c_sbg);
    px_rect_outline(6, 57, 138, 15, c_grd);
    px_hline(7, 64, 136, c_grd);
    int32_t amp = 2 + (ctx->wpm / 22) + (ctx->bongo_tapping ? 2 : 0);
    if (amp > 5) amp = 5;
    int32_t prev_y = 64;
    for (int32_t x = 8; x < 142; x++) {
        int32_t dist = (x > 74) ? (x - 74) : (74 - x);
        int32_t env = (dist < 46) ? (46 - dist) : 0;
        int32_t wv = (sin32_lut[((uint32_t)x + ctx->frame * 3U) & 31U] * amp * env) / (127 * 46);
        int32_t ny = 64 - wv;
        if (ny < 59) ny = 59;
        if (ny > 70) ny = 70;
        px_line(x - 1, prev_y, x, ny, c_scp);
        prev_y = ny;
    }

    snprintf(fl, fl_sz, "RHYTHM SPECTRUM");
    snprintf(fr, fr_sz, "%u WPM", (unsigned)ctx->wpm);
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

    static const char glyphs[] = "0123456789ABCDEFZMKSOFLE";
    static const uint8_t seeds[18] = {
        11, 47, 5, 61, 29, 17, 53, 3, 37, 67, 23, 41, 13, 59, 31, 7, 43, 19,
    };
    int32_t spd = 1 + (ctx->wpm / 35);

    for (int col = 0; col < 18; col++) {
        int32_t cx = 4 + col * 8;
        int32_t col_spd = spd + (col & 1);
        int32_t head_y = (int32_t)((seeds[col] + ctx->frame * (uint32_t)col_spd * 2U) % 108U) - 8;
        int32_t len = 5 + (col % 5);
        for (int k = 0; k < len; k++) {
            int32_t gy = head_y - k * 7;
            if (gy < 1 || gy > STAGE_H - 6) {
                continue;
            }
            int ci = (k < 7) ? k : 6;
            uint32_t gi = ((uint32_t)col * 5U + (uint32_t)k * 7U + (ctx->frame / 6U)) % 24U;
            px_char3x5(cx, gy, glyphs[gi], c_g[ci]);
        }
    }

    /* Clean floating HUD box w/ 2px outer black halo */
    int32_t hx = 28, hy = 46, hw = 94, hh = 24;
    px_rect(hx - 2, hy - 2, hw + 4, hh + 4, c_bg);
    px_rect(hx, hy, hw, hh, c_hud);
    px_rect_outline(hx, hy, hw, hh, c_g[2]);
    px_text(hx + 6, hy + 5, "MATRIX // SOFLE", c_g[1]);
    char hbuf[24];
    snprintf(hbuf, sizeof(hbuf), "HEX KEYS: 0x%04lX", (unsigned long)(ctx->key_count & 0xFFFFUL));
    px_text(hx + 6, hy + 14, hbuf, c_g[0]);

    snprintf(fl, fl_sz, "MATRIX CODE RAIN");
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

    /* Iconic 1984 Outrun striped sun (center 75, 34, radius 20) */
    const int32_t cx = 75, cy = 34, rad = 20;
    for (int32_t dy = -rad; dy <= 10; dy++) {
        int32_t y = cy + dy;
        if (y >= 44 || y == 32 || y == 36 || y == 39 || y == 40 || y == 42) {
            continue;
        }
        uint16_t scol = (dy < -11) ? c_s0
                        : (dy < -4) ? c_s1
                        : (dy < 1) ? c_s2
                        : (dy < 6) ? c_s3 : c_s4;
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
                px_set(x, y, c_cyn);
            }
        }
    }

    /* Scrolling 3D perspective neon grid (accelerates smoothly with WPM!) */
    px_rect(0, 44, STAGE_W, 32, c_gnd);
    px_hline(0, 44, STAGE_W, c_s4);
    px_hline(0, 45, STAGE_W, c_cyn);

    uint32_t gspd = 1U + (ctx->wpm / 24U);
    uint32_t phase = (ctx->frame * gspd) % 16U;
    for (int i = 0; i < 6; i++) {
        /* Exponential spacing in z for true 3D forward motion */
        uint32_t t = (uint32_t)i * 16U + phase; /* 0..95 */
        int32_t hy = 46 + (int32_t)((t * t) / 310U);
        if (hy >= 46 && hy < STAGE_H) {
            px_hline(0, hy, STAGE_W, c_mag);
        }
    }

    static const int16_t rays[8] = {-110, -72, -40, -14, 14, 40, 72, 110};
    for (int i = 0; i < 8; i++) {
        uint16_t rcol = (rays[i] >= -40 && rays[i] <= 40) ? c_cyn : c_mag;
        px_line(75, 45, 75 + rays[i], 75, rcol);
    }

    px_text(4, 3, "OUTRUN // 1984", c_cyn);
    px_text(114, 3, ctx->wpm >= 50U ? "NITRO!" : "CRUISE", c_s0);

    snprintf(fl, fl_sz, "SYNTHWAVE 1984");
    snprintf(fr, fr_sz, "%u WPM", (unsigned)ctx->wpm);
    *fcol = 0xF472B6U;
    *bcol = 0x303A4AU;
}

/* ============================================================================
 * Public Page 1 Theme Dispatcher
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
    default:
        draw_theme_synth(ctx, foot_l, fl_sz, foot_r, fr_sz, &fcol, &bcol);
        break;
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
    char opill[14];
    if (ctx->easter_egg_active) {
        snprintf(opill, sizeof(opill), "EGG SHOW");
    } else if (ctx->kbd_page == ctx->kbd_page_r) {
        snprintf(opill, sizeof(opill), "L+R:%s", sofle_art_oled_name(ctx->kbd_page));
    } else {
        snprintf(opill, sizeof(opill), "%.4s|%.4s", sofle_art_oled_name(ctx->kbd_page),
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
