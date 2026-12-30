#!/usr/bin/env python3
"""Sofle-Dongle v1 (FW 2.5) 1:1 C-Backed UI Preview Generator.

Compiles the real firmware pixel-art renderer (`module/src/sofle_dongle_art.c`)
into a native host shared library via `clang` so EVERY Page 1 art stage, Page 2
Sofle split + dual OLED map, and Page 3 AI Companion anime portrait is rendered
bit-accurately from the exact firmware C source code, composited into the
icon-first LVGL 9 console chrome (`sofle_dongle_screen.c`) at crisp 2x HiDPI.

Visual features showcased 1:1 with firmware:
  - Direct pixel logos in Top Bar: USB trident / BT rune + ch 1..5, Apple / Win /
    iPhone / Tux Linux pixel logos + cyan AUTO / amber LOCK dot (zero text!)
  - Ultra-slim 3px theme-styled horizontal gradient progress hairlines across all
    4 pages with reclaimed rich live telemetry rows
  - Proportional physical Dongle button deck on Page 3 ([K2 K3 / K4 | K1 Choc w/
    inner keycap bevel] + 2x2 miniature 14x12 hardware-chord silhouette tiles)

Outputs:
  1. firmware/dongle_screen_preview.png       — 4-Page Console (DASH/ART/MAP/CODE)
  2. firmware/dongle_vibe_coding_preview.png  — 5 AI Companions + 50 FPS 9-LED ring
"""

from __future__ import annotations

import ctypes
import hashlib
import math
import subprocess
import tempfile
from pathlib import Path
from typing import Sequence

import numpy as np
from PIL import Image, ImageDraw, ImageFont

# ---------------------------------------------------------------------------
# Paths & Firmware Color Palette (exact hex match with sofle_dongle_screen.c)
# ---------------------------------------------------------------------------
SCRIPT_DIR = Path(__file__).resolve().parent
FW_DIR = SCRIPT_DIR.parent
MOD_INC = FW_DIR / "module" / "include"
MOD_SRC = FW_DIR / "module" / "src"

COL_BG = (0x0D, 0x11, 0x17)
COL_TOPBAR = (0x16, 0x1B, 0x22)
COL_CARD = (0x1B, 0x22, 0x2C)
COL_CARD_ALT = (0x21, 0x29, 0x36)
COL_BORDER = (0x30, 0x3A, 0x4A)
COL_TEXT = (0xF0, 0xF4, 0xF8)
COL_MUTED = (0x8B, 0x98, 0xA9)
COL_CYAN = (0x38, 0xBD, 0xF8)
COL_BLUE = (0x60, 0xA5, 0xFA)
COL_GREEN = (0x34, 0xD3, 0x99)
COL_AMBER = (0xFB, 0xBF, 0x24)
COL_CORAL = (0xFB, 0x71, 0x85)
COL_PURPLE = (0xA7, 0x8B, 0xFA)
COL_INDIGO = (0x81, 0x8C, 0xF8)
COL_MAC_CREAM = (0xF3, 0xEE, 0xD9)

SCREEN_W, SCREEN_H = 320, 240
TOPBAR_H = 32
STAGE_W, STAGE_H = 150, 76
SOFLE_H = 44
COMP_W, COMP_H = 124, 116
S = 2  # Crisp 2x HiDPI scale (each 320x240 LCD renders at 640x480)

COMP_NAMES = ("GEMINI", "CODEX", "CLAUDE", "GROK", "DEEPSEEK")
COMP_ACCENT = (
    (0x63, 0x66, 0xF1),  # Gemini:   Electric Indigo-Violet
    (0x7D, 0xD3, 0xFC),  # Codex:    White-Dragon Ice Sky
    (0xEA, 0x73, 0x3D),  # Claude:   Warm Daisy Terracotta
    (0xF4, 0x3F, 0x5E),  # Grok:     Gothic Vampire Crimson
    (0x4D, 0x6B, 0xFE),  # DeepSeek: Deep-Ocean Cobalt Blue
)
COMP_BORDER = (
    (0xC0, 0x84, 0xFC),  # Gemini:   Starlight Lavender
    (0xC4, 0xB5, 0xFD),  # Codex:    Dragon Crystal Violet
    (0xFB, 0xBF, 0x24),  # Claude:   Sunburst Amber Gold
    (0xFB, 0xBF, 0x24),  # Grok:     Blonde Gothic Gold
    (0x38, 0xBD, 0xF8),  # DeepSeek: Bioluminescent Ocean Cyan
)

HOST_OS_COLS = (COL_MAC_CREAM, COL_CYAN, COL_INDIGO, COL_AMBER)

# Per-Theme Ultra-Slim 3px Progress Bar Styles (exact match with theme_bar_styles in C)
THEME_BAR_STYLES: dict[int, tuple[tuple[int, int, int], tuple[int, int, int], tuple[int, int, int], float]] = {
    0:  ((0xE8, 0xE3, 0xD0), (0xFF, 0xFF, 0xFF), (0x2A, 0x2D, 0x32), 0.0),  # MAC84
    1:  ((0xFB, 0xBF, 0x24), (0x34, 0xD3, 0x99), (0x23, 0x20, 0x18), 1.5),  # HELLO84
    2:  ((0xF5, 0x9E, 0x0B), (0xFD, 0xE6, 0x8A), (0x24, 0x1B, 0x12), 1.5),  # TOASTERS
    3:  ((0xF5, 0x9E, 0x0B), (0x38, 0xBD, 0xF8), (0x16, 0x1E, 0x2B), 1.5),  # BONGO
    4:  ((0xFB, 0x92, 0x3C), (0xFB, 0xBF, 0x24), (0x1D, 0x19, 0x26), 1.5),  # LUNA
    5:  ((0xFB, 0x92, 0x3C), (0xFD, 0xE0, 0x47), (0x15, 0x1B, 0x2E), 1.5),  # WALK
    6:  ((0x0E, 0xA5, 0xE9), (0x67, 0xE8, 0xF9), (0x0D, 0x1B, 0x2A), 1.0),  # EYES
    7:  ((0x61, 0xBB, 0x46), (0x38, 0xBD, 0xF8), (0x12, 0x1A, 0x24), 0.0),  # EQ
    8:  ((0x10, 0xB9, 0x81), (0x6E, 0xE7, 0xB7), (0x07, 0x1C, 0x14), 0.0),  # MATRIX
    9:  ((0xF4, 0x72, 0xB6), (0x38, 0xBD, 0xF8), (0x1E, 0x12, 0x2B), 1.0),  # SYNTH
    21: ((0xEF, 0x44, 0x44), (0x34, 0xD3, 0x99), (0x22, 0x0E, 0x14), 0.0),  # UNICORN
}

# Theme enum IDs
ART_MAC84 = 0
ART_HELLO84 = 1
ART_BONGO = 3
ART_LUNA = 4
ART_EYES = 6
ART_EQ = 7
ART_SYNTH = 9
ART_UNICORN = 21

OLED_MTRX = 4
OLED_EYES = 10

VIBE_IDLE = 0
VIBE_VOICE = 1
VIBE_THINKING = 2
VIBE_WAITING = 3
VIBE_DONE = 4
VIBE_ERROR = 5

FX_NONE = 0
FX_SPACE = 1
FX_ENTER = 2


def hex_to_rgb(h: int) -> tuple[int, int, int]:
    return ((h >> 16) & 0xFF, (h >> 8) & 0xFF, h & 0xFF)


def blend(fg: tuple[int, int, int], bg: tuple[int, int, int], alpha: float) -> tuple[int, int, int]:
    return tuple(int(round(fg[i] * alpha + bg[i] * (1.0 - alpha))) for i in range(3))


# ---------------------------------------------------------------------------
# Exact Pixel-Icon Sprites (1:1 identical bitmaps to sofle_dongle_screen.c!)
# ---------------------------------------------------------------------------
def make_pixel_icon(rows: Sequence[str], palette: dict[str, tuple[int, int, int]]) -> Image.Image:
    h = len(rows)
    w = len(rows[0])
    arr = np.zeros((h, w, 3), dtype=np.uint8)
    for y, row in enumerate(rows):
        for x, ch in enumerate(row):
            arr[y, x] = palette[ch]
    return Image.fromarray(arr, mode="RGB").resize((w * S, h * S), Image.Resampling.NEAREST)


ICON_USB_ROWS = (
    "..............",
    ".......XX.....",
    "......XXXX....",
    ".....XX.......",
    ".XX.XX....XX..",
    "XXXXXXXXXXXXX.",
    "XXXXXXXXXXXXX.",
    ".XX..XX...XX..",
    "......XX......",
    ".......XXXX...",
    ".........XX...",
    "..............",
)

ICON_BT_ROWS = (
    "....XX....",
    "....XXX...",
    ".X..X.XX..",
    ".XX.X..XX.",
    "..XXX.XX..",
    "...XXXX...",
    "...XXXX...",
    "..XXX.XX..",
    ".XX.X..XX.",
    ".X..X.XX..",
    "....XXX...",
    "....XX....",
)

ICON_OS_MAC_ROWS = (
    "......CM....",
    ".....CM.....",
    "............",
    "..MMM..MMM..",
    ".MMMMMMMMM..",
    ".MMMMMMMM...",
    ".MMMMMMMM...",
    ".MMMMMMMMM..",
    ".MMMMMMMMMC.",
    "..MMMMMMMC..",
    "..MMC..CMC..",
    "............",
)

ICON_OS_WIN_ROWS = (
    "............",
    ".KKKK..BBBB.",
    ".KKKK..BBBB.",
    ".KKKK..BBBB.",
    ".KKKK..BBBB.",
    "............",
    "............",
    ".BBBB..KKKK.",
    ".BBBB..KKKK.",
    ".BBBB..KKKK.",
    ".BBBB..KKKK.",
    "............",
)

ICON_OS_IOS_ROWS = (
    "...IIIIII...",
    "..ISWWWWSI..",
    "..ISSSSSSI..",
    "..ISSKSSSI..",
    "..ISKSSSSI..",
    "..ISSSSSSI..",
    "..ISSSSSSI..",
    "..ISSSSSSI..",
    "..ISSSSSSI..",
    "..ISSSSSSI..",
    "..ISWWWWSI..",
    "...IIIIII...",
)

ICON_OS_LNX_ROWS = (
    "....RRRR....",
    "...RTTTTR...",
    "...TWTTWT...",
    "...TTAATT...",
    "..RTTTTTTR..",
    ".RTWWWWWWTR.",
    ".RTWWWWWWTR.",
    ".RTWWWWWWTR.",
    "..TTWWWWTT..",
    "...TWWWWT...",
    "..AAA..AAA..",
    "............",
)

ICON_CHORD_GRID = (
    "..............",
    "2222.3333.1111",
    "2222.3333.1111",
    "2222.3333.1111",
    "2222.3333.1111",
    "2222.3333.1111",
    "..........1111",
    "444444444.1111",
    "444444444.1111",
    "444444444.1111",
    "444444444.1111",
    "..............",
)

IC_PAL_BASE = {
    "M": COL_MAC_CREAM,
    "C": (0xCE, 0xC8, 0xB4),
    "K": COL_CYAN,
    "B": COL_BLUE,
    "I": COL_INDIGO,
    "S": (0x17, 0x20, 0x3A),
    "W": COL_TEXT,
    "T": (0x0B, 0x0F, 0x17),
    "R": COL_MUTED,
    "A": COL_AMBER,
    ".": COL_CARD_ALT,
}

IMG_USB = make_pixel_icon(ICON_USB_ROWS, {".": COL_CYAN, "X": COL_BG})
IMG_BT_CONN = make_pixel_icon(ICON_BT_ROWS, {".": COL_BLUE, "X": COL_BG})
IMG_BT_BOND = make_pixel_icon(ICON_BT_ROWS, {".": COL_AMBER, "X": COL_BG})
IMG_OS = (
    make_pixel_icon(ICON_OS_MAC_ROWS, IC_PAL_BASE),
    make_pixel_icon(ICON_OS_WIN_ROWS, IC_PAL_BASE),
    make_pixel_icon(ICON_OS_IOS_ROWS, IC_PAL_BASE),
    make_pixel_icon(ICON_OS_LNX_ROWS, IC_PAL_BASE),
)

_CHORD_ACTIVE = (("2", "3"), ("2", "4"), ("3", "4"), ("1", "4"))
IMG_CHORDS = tuple(
    make_pixel_icon(
        ICON_CHORD_GRID,
        {
            ".": COL_TOPBAR,
            **{k: (COL_AMBER if k in pair else (0x47, 0x55, 0x69)) for k in ("1", "2", "3", "4")},
        },
    )
    for pair in _CHORD_ACTIVE
)


# ---------------------------------------------------------------------------
# Font Loading (crisp macOS geometric sans, mono, and CJK fonts)
# ---------------------------------------------------------------------------
def load_font(size: int, *, kind: str = "sans_bold") -> ImageFont.FreeTypeFont:
    candidates_map = {
        "sans_bold": [
            ("/System/Library/Fonts/Avenir Next.ttc", 2),
            ("/System/Library/Fonts/Supplemental/Arial Bold.ttf", 0),
            ("/System/Library/Fonts/HelveticaNeue.ttc", 1),
        ],
        "mono_bold": [
            ("/System/Library/Fonts/Menlo.ttc", 1),
            ("/System/Library/Fonts/SFNSMono.ttf", 0),
            ("/System/Library/Fonts/Supplemental/Arial Bold.ttf", 0),
        ],
        "cjk": [
            ("/System/Library/Fonts/Hiragino Sans GB.ttc", 0),
            ("/System/Library/Fonts/STHeiti Medium.ttc", 0),
            ("/System/Library/Fonts/Supplemental/Arial Unicode.ttf", 0),
        ],
        "cjk_bold": [
            ("/System/Library/Fonts/Hiragino Sans GB.ttc", 2),
            ("/System/Library/Fonts/STHeiti Medium.ttc", 0),
            ("/System/Library/Fonts/Supplemental/Arial Unicode.ttf", 0),
        ],
    }
    for path, idx in candidates_map[kind]:
        if Path(path).is_file():
            try:
                return ImageFont.truetype(path, size=size, index=idx)
            except Exception:
                try:
                    return ImageFont.truetype(path, size=size)
                except Exception:
                    continue
    return ImageFont.load_default()


UI_10 = load_font(9 * S + 1, kind="sans_bold")
UI_11 = load_font(10 * S, kind="sans_bold")
UI_12 = load_font(11 * S, kind="sans_bold")
UI_12_MONO = load_font(10 * S + 1, kind="mono_bold")
UI_12_PILL = load_font(10 * S, kind="sans_bold")
UI_14 = load_font(13 * S, kind="sans_bold")
UI_16 = load_font(15 * S, kind="sans_bold")
UI_28 = load_font(28 * S, kind="mono_bold")
UI_CJK_14 = load_font(13 * S, kind="cjk")
UI_CJK_13 = load_font(12 * S, kind="cjk")

GAL_TITLE = load_font(34, kind="cjk_bold")
GAL_SUB = load_font(19, kind="cjk")
GAL_CAP = load_font(18, kind="cjk")
GAL_FOOT = load_font(18, kind="cjk")
RING_SM = load_font(18, kind="cjk")
RING_XS = load_font(15, kind="cjk")


# ---------------------------------------------------------------------------
# Native C Firmware Art Renderer Bridge (compiles real sofle_dongle_art.c!)
# ---------------------------------------------------------------------------
SHIM_UTIL_H = r"""
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#ifndef ARRAY_SIZE
#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))
#endif
#ifndef MIN
#define MIN(a, b) (((a) < (b)) ? (a) : (b))
#endif
#ifndef MAX
#define MAX(a, b) (((a) > (b)) ? (a) : (b))
#endif
#ifndef CLAMP
#define CLAMP(val, lo, hi) (((val) < (lo)) ? (lo) : (((val) > (hi)) ? (hi) : (val)))
#endif
#ifndef ARG_UNUSED
#define ARG_UNUSED(x) ((void)(x))
#endif
#define Z_IS_ENABLED1(config_macro) Z_IS_ENABLED2(_XXXX##config_macro)
#define _XXXX1 _YYYY,
#define Z_IS_ENABLED2(one_or_two_args) Z_IS_ENABLED3(one_or_two_args 1, 0)
#define Z_IS_ENABLED3(ignore_this, val, ...) val
#define IS_ENABLED(config_macro) Z_IS_ENABLED1(config_macro)
"""

SHIM_LVGL_H = r"""
#pragma once
#include <stdint.h>
#define LV_IMAGE_HEADER_MAGIC 0x19U
#define LV_COLOR_FORMAT_RGB565 0x12U
typedef struct {
    uint32_t magic : 8;
    uint32_t cf : 8;
    uint32_t flags : 16;
    uint32_t w : 16;
    uint32_t h : 16;
    uint32_t stride : 16;
    uint32_t reserved_2 : 16;
} lv_image_header_t;
typedef struct {
    lv_image_header_t header;
    uint32_t data_size;
    const uint8_t *data;
    const void *reserved;
    const void *reserved_2;
} lv_image_dsc_t;
typedef struct { int dummy; } lv_font_t;
"""

BRIDGE_C = r"""
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <zephyr/sys/util.h>
#include <sofle_features.h>

static void rgb565_to_rgb888(const uint16_t *src, int32_t count, uint8_t *dst) {
    for (int32_t i = 0; i < count; i++) {
        uint16_t px = src[i];
        uint8_t r = (uint8_t)((px >> 11) & 0x1FU);
        uint8_t g = (uint8_t)((px >> 5) & 0x3FU);
        uint8_t b = (uint8_t)(px & 0x1FU);
        dst[i * 3 + 0] = (uint8_t)((r << 3) | (r >> 2));
        dst[i * 3 + 1] = (uint8_t)((g << 2) | (g >> 4));
        dst[i * 3 + 2] = (uint8_t)((b << 3) | (b >> 2));
    }
}

void bridge_render_theme(
    uint8_t theme, uint32_t frame, int64_t now_ms,
    uint8_t wpm, uint8_t wpm_peak, uint32_t key_count,
    uint8_t caps_on, uint8_t left_hit, uint8_t right_hit,
    uint8_t last_half, uint8_t bongo_paw, uint8_t bongo_tapping,
    uint8_t theme_auto, uint8_t kbd_page, uint8_t kbd_page_r,
    uint8_t eye_gaze, uint8_t eye_mood,
    uint8_t mods_held, uint8_t key_fx, uint8_t key_fx_prog,
    uint8_t *out_rgb, uint32_t *border_hex_out
) {
    struct sofle_art_ctx ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.frame = frame;
    ctx.now_ms = now_ms;
    ctx.wpm = wpm;
    ctx.wpm_peak = wpm_peak;
    ctx.key_count = key_count;
    ctx.caps_on = (caps_on != 0);
    ctx.left_hit = (left_hit != 0);
    ctx.right_hit = (right_hit != 0);
    ctx.last_half = last_half;
    ctx.bongo_paw = bongo_paw;
    ctx.bongo_tapping = (bongo_tapping != 0);
    ctx.theme_auto = (theme_auto != 0);
    ctx.kbd_page = kbd_page;
    ctx.kbd_page_r = kbd_page_r;
    ctx.eye_gaze = eye_gaze;
    ctx.eye_mood = eye_mood;
    ctx.mods_held = mods_held;
    ctx.key_fx = key_fx;
    ctx.key_fx_prog = key_fx_prog;
    ctx.usb_powered = true;
    ctx.peer_valid[0] = true;
    ctx.peer_valid[1] = true;

    char fl[8] = {0}, fr[8] = {0};
    uint32_t fcol = 0x38BDF8U, bcol = 0x303A4AU;
    sofle_art_render_theme(theme, &ctx, fl, sizeof(fl), fr, sizeof(fr), &fcol, &bcol);
    if (border_hex_out) {
        *border_hex_out = bcol;
    }
    const lv_image_dsc_t *dsc = sofle_art_get_stage_dsc();
    rgb565_to_rgb888((const uint16_t *)dsc->data, SOFLE_ART_STAGE_W * SOFLE_ART_STAGE_H, out_rgb);
}

void bridge_render_sofle_map(
    uint32_t frame, int64_t now_ms, uint8_t wpm, uint8_t caps_on,
    uint8_t kbd_page, uint8_t kbd_page_r, uint8_t usb_powered, uint8_t ring_on,
    uint8_t peer0_valid, uint8_t peer1_valid,
    uint16_t col_hit_mask, const uint8_t *col_rows,
    uint8_t thumb_mask, uint8_t enc_mask, uint8_t mods_held,
    uint8_t *out_rgb
) {
    struct sofle_art_ctx ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.frame = frame;
    ctx.now_ms = now_ms;
    ctx.wpm = wpm;
    ctx.caps_on = (caps_on != 0);
    ctx.kbd_page = kbd_page;
    ctx.kbd_page_r = kbd_page_r;
    ctx.usb_powered = (usb_powered != 0);
    ctx.ring_on = (ring_on != 0);
    ctx.peer_valid[0] = (peer0_valid != 0);
    ctx.peer_valid[1] = (peer1_valid != 0);
    ctx.mods_held = mods_held;
    for (int i = 0; i < 12; i++) {
        ctx.col_hit[i] = ((col_hit_mask & (1U << i)) != 0);
        ctx.col_row[i] = col_rows ? col_rows[i] : 0;
    }
    ctx.thumb_hit[0] = ((thumb_mask & 1U) != 0);
    ctx.thumb_hit[1] = ((thumb_mask & 2U) != 0);
    ctx.enc_hit[0] = ((enc_mask & 1U) != 0);
    ctx.enc_hit[1] = ((enc_mask & 2U) != 0);

    sofle_art_render_sofle_map(&ctx);
    const lv_image_dsc_t *dsc = sofle_art_get_sofle_dsc();
    rgb565_to_rgb888((const uint16_t *)dsc->data, SOFLE_ART_STAGE_W * SOFLE_ART_SOFLE_H, out_rgb);
}

void bridge_render_companion(
    uint8_t companion, uint8_t vibe_state, uint32_t frame, int64_t now_ms,
    uint8_t wpm, uint8_t coding_mode, uint8_t typing_hit, uint8_t caps_on,
    uint8_t *out_rgb
) {
    struct sofle_art_comp_ctx ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.companion = companion;
    ctx.vibe_state = (enum sofle_vibe_state)vibe_state;
    ctx.frame = frame;
    ctx.now_ms = now_ms;
    ctx.wpm = wpm;
    ctx.coding_mode = (coding_mode != 0);
    ctx.typing_hit = (typing_hit != 0);
    ctx.caps_on = (caps_on != 0);

    sofle_art_render_companion(&ctx);
    const lv_image_dsc_t *dsc = sofle_art_get_companion_dsc();
    rgb565_to_rgb888((const uint16_t *)dsc->data, SOFLE_ART_COMP_W * SOFLE_ART_COMP_H, out_rgb);
}
"""


class FirmwareArtBridge:
    def __init__(self) -> None:
        art_c = MOD_SRC / "sofle_dongle_art.c"
        feat_h = MOD_INC / "sofle_features.h"
        h = hashlib.sha256(
            art_c.read_bytes() + feat_h.read_bytes() + BRIDGE_C.encode()
        ).hexdigest()[:12]
        build_dir = Path(tempfile.gettempdir()) / f"sofle_art_bridge_{h}"
        lib_path = build_dir / "libsofle_art_bridge.dylib"

        if not lib_path.is_file():
            build_dir.mkdir(parents=True, exist_ok=True)
            (build_dir / "zephyr" / "sys").mkdir(parents=True, exist_ok=True)
            (build_dir / "zephyr" / "sys" / "util.h").write_text(SHIM_UTIL_H, encoding="utf-8")
            (build_dir / "lvgl.h").write_text(SHIM_LVGL_H, encoding="utf-8")
            bridge_c_path = build_dir / "bridge.c"
            bridge_c_path.write_text(BRIDGE_C, encoding="utf-8")

            cmd = [
                "clang",
                "-O2",
                "-shared",
                "-fPIC",
                "-DCONFIG_SOFLE_DONGLE_HUB=1",
                f"-I{build_dir}",
                f"-I{MOD_INC}",
                f"-I{MOD_SRC}",
                str(art_c),
                str(bridge_c_path),
                "-o",
                str(lib_path),
            ]
            res = subprocess.run(cmd, capture_output=True, text=True)
            if res.returncode != 0:
                raise RuntimeError(f"clang build failed:\n{res.stderr}")

        self.lib = ctypes.CDLL(str(lib_path))
        self.lib.bridge_render_theme.argtypes = [
            ctypes.c_uint8, ctypes.c_uint32, ctypes.c_int64,
            ctypes.c_uint8, ctypes.c_uint8, ctypes.c_uint32,
            ctypes.c_uint8, ctypes.c_uint8, ctypes.c_uint8,
            ctypes.c_uint8, ctypes.c_uint8, ctypes.c_uint8,
            ctypes.c_uint8, ctypes.c_uint8, ctypes.c_uint8,
            ctypes.c_uint8, ctypes.c_uint8,
            ctypes.c_uint8, ctypes.c_uint8, ctypes.c_uint8,
            ctypes.c_void_p, ctypes.POINTER(ctypes.c_uint32),
        ]
        self.lib.bridge_render_sofle_map.argtypes = [
            ctypes.c_uint32, ctypes.c_int64, ctypes.c_uint8, ctypes.c_uint8,
            ctypes.c_uint8, ctypes.c_uint8, ctypes.c_uint8, ctypes.c_uint8,
            ctypes.c_uint8, ctypes.c_uint8,
            ctypes.c_uint16, ctypes.c_void_p,
            ctypes.c_uint8, ctypes.c_uint8, ctypes.c_uint8,
            ctypes.c_void_p,
        ]
        self.lib.bridge_render_companion.argtypes = [
            ctypes.c_uint8, ctypes.c_uint8, ctypes.c_uint32, ctypes.c_int64,
            ctypes.c_uint8, ctypes.c_uint8, ctypes.c_uint8, ctypes.c_uint8,
            ctypes.c_void_p,
        ]

    def render_theme(
        self,
        theme: int,
        *,
        frame: int = 42,
        now_ms: int = 128000,
        wpm: int = 78,
        wpm_peak: int = 104,
        key_count: int = 4865,
        caps_on: bool = False,
        left_hit: bool = False,
        right_hit: bool = False,
        last_half: int = 0,
        bongo_paw: int = 0,
        bongo_tapping: bool = True,
        theme_auto: bool = True,
        kbd_page: int = OLED_EYES,
        kbd_page_r: int = OLED_EYES,
        eye_gaze: int = 0,
        eye_mood: int = 0,
        mods_held: int = 0,
        key_fx: int = FX_NONE,
        key_fx_prog: int = 0,
    ) -> tuple[Image.Image, tuple[int, int, int]]:
        buf = np.zeros((STAGE_H, STAGE_W, 3), dtype=np.uint8)
        bhex = ctypes.c_uint32(0x303A4A)
        self.lib.bridge_render_theme(
            theme, frame, now_ms, wpm, wpm_peak, key_count,
            int(caps_on), int(left_hit), int(right_hit),
            last_half, bongo_paw, int(bongo_tapping),
            int(theme_auto), kbd_page, kbd_page_r,
            eye_gaze, eye_mood, mods_held, key_fx, key_fx_prog,
            buf.ctypes.data, ctypes.byref(bhex),
        )
        return Image.fromarray(buf, mode="RGB"), hex_to_rgb(bhex.value)

    def render_sofle_map(
        self,
        *,
        frame: int = 36,
        now_ms: int = 92000,
        wpm: int = 76,
        caps_on: bool = False,
        kbd_page: int = OLED_EYES,
        kbd_page_r: int = OLED_EYES,
        usb_powered: bool = False,
        ring_on: bool = False,
        peer0_valid: bool = True,
        peer1_valid: bool = True,
        col_hits: Sequence[int] = (2, 7),
        col_rows: Sequence[int] = (0, 0, 1, 0, 0, 0, 0, 2, 0, 0, 0, 0),
        thumb_mask: int = 0,
        enc_mask: int = 0,
        mods_held: int = 0,
    ) -> Image.Image:
        buf = np.zeros((SOFLE_H, STAGE_W, 3), dtype=np.uint8)
        mask = 0
        for c in col_hits:
            mask |= 1 << c
        rows_arr = np.array(col_rows, dtype=np.uint8)
        self.lib.bridge_render_sofle_map(
            frame, now_ms, wpm, int(caps_on),
            kbd_page, kbd_page_r, int(usb_powered), int(ring_on),
            int(peer0_valid), int(peer1_valid),
            mask, rows_arr.ctypes.data,
            thumb_mask, enc_mask, mods_held,
            buf.ctypes.data,
        )
        return Image.fromarray(buf, mode="RGB")

    def render_companion(
        self,
        companion: int,
        vibe_state: int,
        *,
        frame: int = 24,
        now_ms: int = 45000,
        wpm: int = 84,
        coding_mode: bool = True,
        typing_hit: bool = True,
        caps_on: bool = False,
    ) -> Image.Image:
        buf = np.zeros((COMP_H, COMP_W, 3), dtype=np.uint8)
        self.lib.bridge_render_companion(
            companion, vibe_state, frame, now_ms,
            wpm, int(coding_mode), int(typing_hit), int(caps_on),
            buf.ctypes.data,
        )
        return Image.fromarray(buf, mode="RGB")


# ---------------------------------------------------------------------------
# 2x HiDPI Scaled LVGL Widget Primitives (1:1 coordinate fidelity to C UI)
# ---------------------------------------------------------------------------
def rrect(
    d: ImageDraw.ImageDraw,
    x: float,
    y: float,
    w: float,
    h: float,
    r: float,
    fill: tuple[int, int, int] | None,
    outline: tuple[int, int, int] | None = None,
    width: int = 1,
    *,
    scaled: bool = True,
) -> None:
    k = S if scaled else 1
    x0, y0 = int(round(x * k)), int(round(y * k))
    x1, y1 = int(round((x + w) * k)) - 1, int(round((y + h) * k)) - 1
    rad = max(0, int(round(r * k)))
    bw = max(1, int(round(width * k))) if outline is not None and width > 0 else 0
    if rad > 0:
        d.rounded_rectangle([x0, y0, x1, y1], radius=rad, fill=fill, outline=outline, width=bw)
    else:
        d.rectangle([x0, y0, x1, y1], fill=fill, outline=outline, width=bw)


def dot(
    d: ImageDraw.ImageDraw,
    x: float,
    y: float,
    sz: float,
    fill: tuple[int, int, int],
    *,
    scaled: bool = True,
) -> None:
    k = S if scaled else 1
    x0, y0 = int(round(x * k)), int(round(y * k))
    x1, y1 = int(round((x + sz) * k)) - 1, int(round((y + sz) * k)) - 1
    d.ellipse([x0, y0, x1, y1], fill=fill)


def txt_center(
    d: ImageDraw.ImageDraw,
    x: float,
    y: float,
    w: float,
    h: float,
    text: str,
    font: ImageFont.FreeTypeFont,
    fill: tuple[int, int, int],
    *,
    scaled: bool = True,
    dy: float = 0.0,
) -> None:
    k = S if scaled else 1
    cx = (x + w / 2.0) * k
    cy = (y + h / 2.0 + dy) * k
    d.text((cx, cy), text, font=font, fill=fill, anchor="mm")


def txt_left(
    d: ImageDraw.ImageDraw,
    x: float,
    y: float,
    text: str,
    font: ImageFont.FreeTypeFont,
    fill: tuple[int, int, int],
    *,
    scaled: bool = True,
) -> None:
    k = S if scaled else 1
    d.text((x * k, y * k), text, font=font, fill=fill, anchor="lt")


def txt_right(
    d: ImageDraw.ImageDraw,
    rx: float,
    y: float,
    text: str,
    font: ImageFont.FreeTypeFont,
    fill: tuple[int, int, int],
    *,
    scaled: bool = True,
) -> None:
    k = S if scaled else 1
    d.text((rx * k, y * k), text, font=font, fill=fill, anchor="rt")


def mini_bar(
    d: ImageDraw.ImageDraw,
    x: float,
    y: float,
    w: float,
    h: float,
    pct: int,
    ind_col: tuple[int, int, int],
    bg_col: tuple[int, int, int] = COL_BG,
    radius: float | None = None,
) -> None:
    rad = (1.5 if h >= 3 else 0.0) if radius is None else radius
    rrect(d, x, y, w, h, rad, bg_col)
    pct = max(0, min(100, pct))
    if pct > 0:
        fw = max(h if rad > 0 else 1, w * pct / 100.0)
        rrect(d, x, y, min(w, fw), h, rad, ind_col)


def grad_bar(
    im: Image.Image,
    d: ImageDraw.ImageDraw,
    x: float,
    y: float,
    w: float,
    h: float,
    pct: int,
    col_start: tuple[int, int, int],
    col_end: tuple[int, int, int],
    bg_col: tuple[int, int, int],
    radius: float,
) -> None:
    """Ultra-slim horizontal gradient progress bar matching LVGL LV_GRAD_DIR_HOR."""
    rrect(d, x, y, w, h, radius, bg_col)
    pct = max(0, min(100, pct))
    if pct <= 0:
        return
    x0 = int(round(x * S))
    y0 = int(round(y * S))
    pw = max(int(round(h * S)) if radius > 0 else 2, int(round(w * S * pct / 100.0)))
    pw = min(int(round(w * S)), pw)
    ph = max(2, int(round(h * S)))

    # Generate crisp horizontal RGB gradient strip
    t = np.linspace(0.0, 1.0, max(1, pw), dtype=np.float32)[:, None]
    c0 = np.array(col_start, dtype=np.float32)
    c1 = np.array(col_end, dtype=np.float32)
    strip = np.clip(np.round(c0 * (1.0 - t) + c1 * t), 0, 255).astype(np.uint8)
    grad_img = Image.fromarray(np.broadcast_to(strip[None, :, :], (ph, pw, 3)).copy(), mode="RGB")

    if radius > 0:
        mask = Image.new("L", (pw, ph), 0)
        md = ImageDraw.Draw(mask)
        md.rounded_rectangle([0, 0, pw - 1, ph - 1], radius=int(round(radius * S)), fill=255)
        im.paste(grad_img, (x0, y0), mask)
    else:
        im.paste(grad_img, (x0, y0))


def mode_dot_col(mode: str) -> tuple[int, int, int]:
    """cyan=RND, blue=SEQ, amber=LCK, grey=OFF (exact match with cycle_mode_dot_color)."""
    return {
        "RND": COL_CYAN,
        "SEQ": COL_BLUE,
        "LCK": COL_AMBER,
        "OFF": COL_BORDER,
    }[mode]


# ---------------------------------------------------------------------------
# Top Menu Bar (320x32 — Direct Pixel Logos: USB/BT + Apple/Win/iPhone/Tux)
# ---------------------------------------------------------------------------
def draw_top_bar(
    im: Image.Image,
    d: ImageDraw.ImageDraw,
    *,
    is_usb: bool = True,
    bt_ch: int = 1,
    bt_connected: bool = True,
    os_id: int = 0,
    os_auto: bool = True,
    batt: str = "D+98 L86 R90",
    vibe_badge: tuple[str, tuple[int, int, int]] | None = None,
    caps_on: bool = False,
    layer: str = "BASE",
    layer_fill: tuple[int, int, int] | None = None,
    sleep_pct: int = 12,
) -> None:
    rrect(d, 0, 0, SCREEN_W, TOPBAR_H, 0, COL_TOPBAR)

    # Transport logo pill (x=4, y=4, w=34, h=22)
    if is_usb:
        rrect(d, 4, 4, 34, 22, 6, COL_CYAN, COL_CYAN, 1)
        im.paste(IMG_USB, ((4 + 10) * S, (4 + 5) * S))
    else:
        cc = COL_BLUE if bt_connected else COL_AMBER
        rrect(d, 4, 4, 34, 22, 6, cc, cc, 1)
        im.paste(IMG_BT_CONN if bt_connected else IMG_BT_BOND, ((4 + 6) * S, (4 + 5) * S))
        txt_center(d, 4 + 18, 4, 13, 22, str(bt_ch), UI_12_PILL, COL_BG)

    # Host OS logo pill (x=40, y=4, w=24, h=22) + cyan AUTO / amber LOCK corner dot
    os_col = HOST_OS_COLS[os_id & 3]
    rrect(d, 40, 4, 24, 22, 6, COL_CARD_ALT, os_col, 1)
    im.paste(IMG_OS[os_id & 3], ((40 + 6) * S, (4 + 5) * S))
    dot(d, 40 + 19, 4 + 17, 3, COL_CYAN if os_auto else COL_AMBER)

    # 126px battery readout (x=68..194)
    txt_left(d, 68, 9, batt, UI_12_MONO, COL_TEXT)

    # Optional Vibe / Mod pill (x=197, w=36)
    if vibe_badge is not None:
        vtxt, vcol = vibe_badge
        rrect(d, 197, 4, 36, 22, 6, vcol, vcol, 1)
        txt_center(d, 197, 4, 36, 22, vtxt, UI_12_PILL, COL_BG)

    # Optional CAPS pill (x=235, w=32)
    if caps_on:
        rrect(d, 235, 4, 32, 22, 6, COL_CORAL, COL_CORAL, 1)
        txt_center(d, 235, 4, 32, 22, "CAP", UI_12_PILL, COL_BG)

    # Layer pill (x=269, w=47)
    if layer_fill is not None:
        rrect(d, 269, 4, 47, 22, 6, layer_fill, layer_fill, 1)
        txt_center(d, 269, 4, 47, 22, layer, UI_12_PILL, COL_BG)
    else:
        rrect(d, 269, 4, 47, 22, 6, COL_CARD_ALT, COL_BORDER, 1)
        txt_center(d, 269, 4, 47, 22, layer, UI_12_PILL, COL_CYAN)

    # Global 2px idle/sleep hairline along bottom edge of top bar
    scol = COL_CORAL if sleep_pct >= 90 else (COL_AMBER if sleep_pct >= 70 else COL_CYAN)
    mini_bar(d, 0, TOPBAR_H - 2, SCREEN_W, 2, sleep_pct, scol, bg_col=COL_BORDER, radius=0.0)


def new_screen() -> tuple[Image.Image, ImageDraw.ImageDraw]:
    im = Image.new("RGB", (SCREEN_W * S, SCREEN_H * S), COL_BG)
    return im, ImageDraw.Draw(im)


# ---------------------------------------------------------------------------
# Page 0: DASH (Reclaimed Ring Status + +10px Taller Wave + Slim 3px Hairlines)
# ---------------------------------------------------------------------------
def render_page_dash(
    *,
    os_id: int = 0,
    os_auto: bool = True,
    wpm: int = 84,
    peak: int = 112,
    uptime: str = "01:28",
    bl_pct: int = 85,
    keys_str: str = "12,480",
    pwr_str: str = "USB+ 18F",
    rgb_str: str = "KB RBM 50% H190",
    ring_str: str = "RG THM 25% H205",
    slp_pct: int = 18,
    thm_mode: str = "RND",
    thm_pct: int = 74,
    oled_mode: str = "SEQ",
    oled_pct: int = 68,
) -> Image.Image:
    im, d = new_screen()
    draw_top_bar(
        im, d,
        is_usb=True,
        os_id=os_id,
        os_auto=os_auto,
        batt="D+100 L92 R88",
        vibe_badge=("R:1", COL_BLUE),
        layer="BASE",
        sleep_pct=slp_pct,
    )
    oy = TOPBAR_H

    # Left hero WPM card (8, 6, 126, 86)
    rrect(d, 8, oy + 6, 126, 86, 8, COL_CARD, COL_BORDER)
    txt_left(d, 18, oy + 11, "WPM", UI_12, COL_MUTED)

    mini_y = (9, 5, 7)
    for i in range(3):
        rrect(d, 8 + 78 + i * 5, oy + 6 + mini_y[i], 4, 11, 1, COL_CYAN, COL_CYAN)
        rrect(d, 8 + 99 + i * 5, oy + 6 + mini_y[2 - i], 4, 11, 1, COL_GREEN, COL_GREEN)

    txt_left(d, 18, oy + 24, f"{wpm:03d}", UI_28, COL_CYAN)
    txt_left(d, 18, oy + 58, f"PK {peak}", UI_12, COL_AMBER)
    txt_left(d, 18, oy + 74, f"{uptime}  BL{bl_pct}", UI_12_MONO, COL_MUTED)

    # Right telemetry card (140, 6, 172, 86): Keys + KB RGB + 9-LED Ring + 3px Sleep hairline
    rrect(d, 140, oy + 6, 172, 86, 8, COL_CARD, COL_BORDER)
    txt_left(d, 150, oy + 11, "KEYS", UI_12, COL_MUTED)
    txt_right(d, 140 + 162, oy + 11, pwr_str, UI_12, COL_GREEN)
    txt_left(d, 150, oy + 25, keys_str, UI_16, COL_TEXT)
    txt_left(d, 150, oy + 45, rgb_str, UI_11, COL_PURPLE)
    txt_left(d, 150, oy + 61, ring_str, UI_11, COL_CYAN)
    mini_bar(d, 150, oy + 82, 152, 3, slp_pct, COL_GREEN, radius=1.5)

    # Bottom +10px taller 24-bar WPM wave card (8, 98, 304, 106) + 3px [Theme | OLED] hairlines
    rrect(d, 8, oy + 98, 304, 106, 8, COL_CARD, COL_BORDER)
    txt_left(d, 18, oy + 103, "WAVE", UI_12, COL_MUTED)

    hist = [
        22, 28, 34, 42, 48, 55, 46, 38, 52, 68, 76, 84,
        92, 86, 72, 60, 44, 58, 74, 88, 96, 82, 78, 84,
    ]
    vmax = max(30, max(hist))
    for i, v in enumerate(hist):
        bh = 4 + (v * 66) // vmax
        bc = COL_CORAL if v >= 75 else (COL_GREEN if v >= 40 else COL_CYAN)
        rrect(d, 8 + 12 + i * 12, oy + 98 + (92 - bh), 8, bh, 2, bc)

    tdc = mode_dot_col(thm_mode)
    odc = mode_dot_col(oled_mode)
    dot(d, 8 + 12, oy + 98 + 96, 5, tdc)
    mini_bar(d, 8 + 20, oy + 98 + 97, 130, 3, thm_pct if thm_mode in ("RND", "SEQ") else 0, tdc, radius=1.5)
    dot(d, 8 + 158, oy + 98 + 96, 5, odc)
    mini_bar(d, 8 + 166, oy + 98 + 97, 126, 3, oled_pct if oled_mode in ("RND", "SEQ") else 0, COL_PURPLE, radius=1.5)

    return im


# ---------------------------------------------------------------------------
# Page 1: ART (C-Rendered Stage + Theme-Styled 3px Gradient Bars + 2-Row Data)
# ---------------------------------------------------------------------------
def render_page_art(
    bridge: FirmwareArtBridge,
    theme: int,
    *,
    is_usb: bool = True,
    bt_ch: int = 1,
    bt_connected: bool = True,
    os_id: int = 0,
    os_auto: bool = True,
    batt: str = "D+98 L86 R90",
    vibe_badge: tuple[str, tuple[int, int, int]] | None = None,
    caps_on: bool = False,
    wpm: int = 78,
    peak: int = 104,
    keys_compact: str = "4.8K",
    uptime: str = "01:28",
    fps: int = 18,
    kb_str: str = "KB RBM 50% USB+",
    rg_str: str = "RG THM 25%",
    rg_on: bool = True,
    thm_mode: str = "RND",
    thm_pct: int = 52,
    oled_mode: str = "RND",
    oled_pct: int = 68,
    slp_pct: int = 14,
    art_kwargs: dict | None = None,
) -> Image.Image:
    im, d = new_screen()
    draw_top_bar(
        im, d,
        is_usb=is_usb,
        bt_ch=bt_ch,
        bt_connected=bt_connected,
        os_id=os_id,
        os_auto=os_auto,
        batt=batt,
        vibe_badge=vibe_badge,
        caps_on=caps_on,
        layer="BASE",
        sleep_pct=slp_pct,
    )
    oy = TOPBAR_H

    stage_img, bcol = bridge.render_theme(
        theme,
        wpm=wpm,
        wpm_peak=peak,
        caps_on=caps_on,
        **(art_kwargs or {}),
    )

    # Stage card (8, 4, 304, 156, r=2, border=2)
    rrect(d, 8, oy + 4, 304, 156, 2, COL_BG, bcol, 2)
    up = stage_img.resize((300 * S, 152 * S), Image.Resampling.NEAREST)
    im.paste(up, (10 * S, (oy + 6) * S))

    # Ultra-slim 3px theme-styled gradient progress strip right below stage (y=163..168)
    cs, ce, tr, rad = THEME_BAR_STYLES.get(theme, (COL_CYAN, COL_PURPLE, COL_BG, 1.5))
    tdc = mode_dot_col(thm_mode)
    odc = mode_dot_col(oled_mode)
    scol = COL_CORAL if slp_pct >= 90 else (COL_AMBER if slp_pct >= 70 else COL_GREEN)

    dot(d, 8, oy + 163, 5, tdc)
    grad_bar(im, d, 16, oy + 164, 88, 3, thm_pct if thm_mode in ("RND", "SEQ") else 0, cs, ce, tr, rad)

    dot(d, 110, oy + 163, 5, odc)
    grad_bar(im, d, 118, oy + 164, 88, 3, oled_pct if oled_mode in ("RND", "SEQ") else 0, ce, COL_PURPLE, tr, rad)

    grad_bar(im, d, 212, oy + 164, 100, 3, slp_pct, scol, scol, tr, rad)

    # Reclaimed rich 2-row compact data footer (8, 171, 304, 34, r=6)
    fy = oy + 171
    rrect(d, 8, fy, 304, 34, 6, COL_CARD, COL_BORDER)
    txt_left(d, 16, fy + 4, f"W{wpm} PK{peak} K{keys_compact}", UI_11, COL_CYAN)
    txt_right(d, 304, fy + 4, f"{uptime}  {fps}F", UI_11, COL_MAC_CREAM)

    txt_left(d, 16, fy + 18, kb_str, UI_11, COL_PURPLE if "OFF" not in kb_str else COL_MUTED)
    txt_right(d, 304, fy + 18, rg_str, UI_11, COL_CYAN if rg_on else COL_MUTED)

    return im


# ---------------------------------------------------------------------------
# Page 2: MAP (Expanded 136px Sofle Split + Unified Slim 61px Telemetry Card)
# ---------------------------------------------------------------------------
def render_page_map(
    bridge: FirmwareArtBridge,
    *,
    is_usb: bool = False,
    bt_ch: int = 1,
    os_id: int = 1,
    os_auto: bool = True,
    batt_top: str = "D98 L86 R90",
    vibe_badge: tuple[str, tuple[int, int, int]] | None = None,
    layer: str = "BASE",
    layer_idx: int = 0,
    l_state: str = "online",  # online | chg | off
    r_state: str = "online",  # online | chg | off
    l_pct: int = 86,
    d_pct: int = 98,
    r_pct: int = 90,
    kbd_page: int = OLED_EYES,
    usb_powered: bool = False,
    ring_on: bool = False,
    kb_str: str = "KB RIP 45% ECO",
    rg_str: str = "RG 1D",
    wpm_str: str = "W78 PK112 K12.5K",
    up_str: str = "01:28  8F",
    oled_mode: str = "RND",
    oled_pct: int = 68,
    slp_pct: int = 16,
    col_hits: Sequence[int] = (2, 7),
) -> Image.Image:
    im, d = new_screen()
    draw_top_bar(
        im, d,
        is_usb=is_usb,
        bt_ch=bt_ch,
        os_id=os_id,
        os_auto=os_auto,
        batt=batt_top,
        vibe_badge=vibe_badge,
        layer=layer,
        sleep_pct=slp_pct,
    )
    oy = TOPBAR_H

    # Expanded 136px blueprint card (8, 4, 304, 136, r=8)
    rrect(d, 8, oy + 4, 304, 136, 8, COL_CARD, COL_BORDER)
    map_img = bridge.render_sofle_map(
        kbd_page=kbd_page,
        kbd_page_r=kbd_page,
        usb_powered=usb_powered,
        ring_on=ring_on,
        peer0_valid=(l_state != "off"),
        peer1_valid=(r_state != "off"),
        col_hits=col_hits,
    )
    up = map_img.resize((300 * S, 88 * S), Image.Resampling.NEAREST)
    im.paste(up, (10 * S, (oy + 28) * S))

    # Header: SOFLE + twin 6x6 RF link LEDs + layer tag
    txt_left(d, 18, oy + 9, "SOFLE", UI_12, COL_CYAN)
    led_map = {"chg": COL_CYAN, "online": COL_GREEN, "off": COL_BORDER}
    dot(d, 8 + 56, oy + 4 + 8, 6, led_map[l_state])
    dot(d, 8 + 66, oy + 4 + 8, 6, led_map[r_state])
    txt_right(d, 8 + 294, oy + 9, f"L{layer_idx} {layer}", UI_12, COL_BLUE)

    # Bottom battery readouts inside blueprint card
    l_lbl = "L CHG" if l_state == "chg" else (f"L {l_pct}%" if l_state == "online" else "L --")
    l_col = COL_CYAN if l_state == "chg" else (COL_GREEN if l_state == "online" else COL_MUTED)
    r_lbl = "R CHG" if r_state == "chg" else (f"R {r_pct}%" if r_state == "online" else "R --")
    r_col = COL_CYAN if r_state == "chg" else (COL_GREEN if r_state == "online" else COL_MUTED)

    txt_left(d, 18, oy + 121, l_lbl, UI_12, l_col)
    txt_center(d, 8 + 110, oy + 119, 84, 16, f"D {d_pct}%", UI_12, COL_CYAN)
    txt_right(d, 8 + 294, oy + 121, r_lbl, UI_12, r_col)

    # Unified slim telemetry card (8, 144, 304, 61, r=8)
    my = oy + 144
    rrect(d, 8, my, 304, 61, 8, COL_CARD, COL_BORDER)
    # Top 3px L / D / R battery hairlines
    mini_bar(d, 18, my + 6, 88, 3, 100 if l_state == "chg" else (l_pct if l_state == "online" else 0), l_col, radius=1.5)
    mini_bar(d, 116, my + 6, 88, 3, d_pct, COL_GREEN, radius=1.5)
    mini_bar(d, 214, my + 6, 88, 3, 100 if r_state == "chg" else (r_pct if r_state == "online" else 0), r_col, radius=1.5)

    # Rich Row 1: KB RGB + Dongle Ring
    txt_left(d, 18, my + 14, kb_str, UI_11, COL_PURPLE)
    txt_right(d, 302, my + 14, rg_str, UI_11, COL_CYAN if ring_on else COL_MUTED)

    # Rich Row 2: WPM/Peak/Keys + Uptime/FPS
    txt_left(d, 18, my + 31, wpm_str, UI_11, COL_TEXT)
    txt_right(d, 302, my + 31, up_str, UI_11, COL_MUTED)

    # Bottom 3px [● OLED | Sleep] hairlines (zero percentage text!)
    odc = mode_dot_col(oled_mode)
    dot(d, 18, my + 50, 5, odc)
    mini_bar(d, 26, my + 51, 132, 3, oled_pct if oled_mode in ("RND", "SEQ") else 0, COL_PURPLE, radius=1.5)
    mini_bar(d, 166, my + 51, 136, 3, slp_pct, COL_GREEN, radius=1.5)

    return im


# ---------------------------------------------------------------------------
# Page 3: CODE (Proportional Physical Key Deck + 2x2 Chord Silhouettes + 3px Grad)
# ---------------------------------------------------------------------------
def render_page_vibe(
    bridge: FirmwareArtBridge,
    cid: int,
    *,
    is_usb: bool = True,
    bt_ch: int = 1,
    os_id: int = 0,
    os_auto: bool = True,
    batt: str = "D+100 L94 R92",
    top_vibe: tuple[str, tuple[int, int, int]] | None = None,
    vibe_state: int = VIBE_IDLE,
    state_txt: str = "CODE",
    timer_txt: str = "84W",
    queue_txt: str = "",
    link_txt: str = "USB",
    cjk_valid: bool = True,
    host_title: str = "",
    host_detail: str = "",
    action_badge: str = "",
    eq_wpm: int = 84,
    eq_frame: int = 13,
    prog_pct: int = 84,
    hit_key: int = -1,    # 0=K1, 1=K2, 2=K3, 3=K4
    hit_combo: int = -1,  # 0..3 = C1..C4
    comp_frame: int = 24,
) -> Image.Image:
    im, d = new_screen()
    acc = COMP_ACCENT[cid]
    brd = COMP_BORDER[cid]

    draw_top_bar(
        im, d,
        is_usb=is_usb,
        bt_ch=bt_ch,
        os_id=os_id,
        os_auto=os_auto,
        batt=batt,
        vibe_badge=top_vibe,
        layer="CODE",
        layer_fill=acc,
        sleep_pct=8,
    )
    oy = TOPBAR_H

    if vibe_state == VIBE_VOICE:
        vc, led_c = COL_CYAN, COL_CYAN
    elif vibe_state == VIBE_THINKING:
        vc, led_c = acc, acc
    elif vibe_state == VIBE_WAITING:
        vc, led_c = COL_AMBER, COL_AMBER
    elif vibe_state == VIBE_DONE:
        vc, led_c = COL_GREEN, COL_GREEN
    elif vibe_state == VIBE_ERROR:
        vc, led_c = COL_CORAL, COL_CORAL
    else:
        vc, led_c = acc, brd

    # Hero card (6, 4, 308, 128, r=8, border=2)
    cx, cy = 6, oy + 4
    rrect(d, cx, cy, 308, 128, 8, COL_CARD, vc, 2)

    # Left 124x116 native C-rendered companion stage
    rrect(d, cx + 4, cy + 5, COMP_W + 2, COMP_H + 2, 2, COL_BG, brd, 1)
    comp_img = bridge.render_companion(
        cid,
        vibe_state,
        frame=comp_frame,
        wpm=eq_wpm,
        coding_mode=True,
        typing_hit=(vibe_state in (VIBE_IDLE, VIBE_VOICE)),
    )
    im.paste(comp_img.resize((COMP_W * S, COMP_H * S), Image.Resampling.NEAREST), ((cx + 5) * S, (cy + 6) * S))

    # Row 1: Companion pill + CODE mode pill + optional queue count
    rrect(d, cx + 135, cy + 6, 78, 20, 5, acc, acc, 1)
    txt_center(d, cx + 135, cy + 6, 78, 20, COMP_NAMES[cid], UI_12_PILL, COL_BG)
    rrect(d, cx + 216, cy + 6, 44, 20, 5, brd, brd, 1)
    txt_center(d, cx + 216, cy + 6, 44, 20, "CODE", UI_12_PILL, COL_BG)
    if queue_txt:
        qcol = COL_AMBER if "W1" in queue_txt else brd
        txt_right(d, cx + 302, cy + 10, queue_txt, UI_12_MONO, qcol)

    # Row 2: Visual Animated State LED + Crisp State + Timer/WPM
    dot(d, cx + 135, cy + 33, 12, blend(led_c, COL_CARD, 0.30))
    dot(d, cx + 136, cy + 34, 10, led_c)
    txt_left(d, cx + 150, cy + 30, state_txt, UI_16, vc)
    txt_right(d, cx + 302, cy + 33, timer_txt, UI_12_MONO, COL_TEXT)

    # Row 3: 5 Companion Color-Pip Dots + Link & CJK LED pills
    px = cx + 136
    for i in range(5):
        act = i == cid
        pw = 18 if act else 7
        pfill = COMP_ACCENT[i] if act else blend(COMP_ACCENT[i], COL_CARD, 0.42)
        pbrd = COMP_BORDER[i] if act else None
        rrect(d, px, cy + 56, pw, 7, 3, pfill, pbrd, 1 if act else 0)
        px += pw + 4

    lcol = COL_CYAN if link_txt == "USB" else (COL_BLUE if link_txt == "BLE" else COL_MUTED)
    lbdr = lcol if link_txt in ("USB", "BLE") else COL_BORDER
    rrect(d, cx + 234, cy + 51, 32, 16, 4, COL_TOPBAR, lbdr, 1)
    txt_center(d, cx + 234, cy + 51, 32, 16, link_txt, UI_11, lcol)

    rrect(
        d, cx + 270, cy + 51, 32, 16, 4,
        COL_CARD_ALT if cjk_valid else COL_BG,
        COL_GREEN if cjk_valid else COL_BORDER, 1,
    )
    txt_center(d, cx + 270, cy + 51, 32, 16, "CJK", UI_11, COL_GREEN if cjk_valid else COL_BORDER)

    # Row 4A (Host-managed UTF-8) vs Row 4B (Local 12-bar live visual EQ + action pill)
    if host_title or host_detail:
        tfont = UI_CJK_14 if any(ord(ch) >= 128 for ch in host_title) else UI_14
        dfont = UI_CJK_13 if any(ord(ch) >= 128 for ch in host_detail) else UI_12
        txt_left(d, cx + 136, cy + 71, host_title, tfont, COL_TEXT)
        txt_left(d, cx + 136, cy + 91, host_detail, dfont, COL_MUTED)
    else:
        eq_wave = (5, 8, 12, 15, 16, 15, 12, 8, 5, 3, 2, 1, 2, 3, 4, 5)
        energy = min(34, 4 + (eq_wpm * 24) // 90 + 8 + (14 if vibe_state == VIBE_VOICE else 0) + 3)
        for i in range(12):
            widx = (eq_frame + i * 2) & 15
            dist_mid = (5 - i) if i < 6 else (i - 6)
            env = 12 - dist_mid
            bh = max(3, min(34, 3 + (energy * eq_wave[widx] * env) // (16 * 12)))
            if action_badge and i >= 9:
                bh = min(bh, 16)
            bcol = (COL_TEXT if bh >= 20 else COL_CYAN) if vibe_state == VIBE_VOICE else (brd if bh >= 18 else acc)
            rrect(d, cx + 136 + i * 14, cy + 107 - bh, 10, bh, 2, bcol)
        if action_badge:
            rrect(d, cx + 262, cy + 71, 40, 17, 4, COL_BG, brd, 1)
            txt_center(d, cx + 262, cy + 71, 40, 17, action_badge, UI_11, brd)

    # Row 5: Ultra-slim 3px companion-gradient progress bar (136, 115, 166, 3)
    g0 = acc if vibe_state in (VIBE_IDLE, VIBE_THINKING) else vc
    g1 = brd if vibe_state in (VIBE_IDLE, VIBE_THINKING) else vc
    grad_bar(im, d, cx + 136, cy + 115, 166, 3, prog_pct, g0, g1, COL_TOPBAR, 1.0)

    # Lower Proportional Physical Dongle Key & 2x2 Visual Chord Deck (6, 136, 308, 68)
    dx, dy = 6, oy + 136
    rrect(d, dx, dy, 308, 68, 8, COL_CARD_ALT, acc, 1)

    # Left hardware cluster: K2 (top-left), K3 (top-mid), K4 (bottom wide), K1 (tall Choc w/ bevel)
    specs = (
        (1, 5, 4, 62, 28, "ES/^C"),
        (2, 71, 4, 62, 28, "MC/MD"),
        (3, 5, 36, 128, 26, "FC/EX"),
    )
    for kidx, kx, ky, kw, kh, klbl in specs:
        khit = hit_key == kidx
        rrect(d, dx + kx, dy + ky, kw, kh, 5, acc if khit else COL_CARD, brd if khit else acc, 1)
        txt_center(d, dx + kx, dy + ky, kw, kh, klbl, UI_11, COL_BG if khit else COL_TEXT)

    # Tall mechanical Choc K1 keycap (x=137, y=4, w=56, h=58) + inner keycap bevel + stacked OK / AL
    k1hit = hit_key == 0
    rrect(d, dx + 137, dy + 4, 56, 58, 6, acc if k1hit else COL_CARD, brd if k1hit else acc, 1)
    rrect(d, dx + 142, dy + 9, 46, 48, 4, acc if k1hit else COL_CARD_ALT, COL_BG if k1hit else brd, 1)
    txt_center(d, dx + 142, dy + 11, 46, 22, "OK", UI_16, COL_BG if k1hit else COL_TEXT)
    txt_center(d, dx + 142, dy + 35, 46, 18, "AL", UI_11, COL_BG if k1hit else brd)

    # Right 2x2 visual combo cluster: 14x12 hardware-chord silhouette + crisp 2-3 char action
    c_specs = (
        (0, 199, 4, 50, 28, "AI+"),
        (1, 253, 4, 50, 28, "AI-"),
        (2, 199, 36, 50, 26, "MSP"),
        (3, 253, 36, 50, 26, "PG+"),
    )
    for cidx, cxp, cyp, cw, ch, clbl in c_specs:
        chit = hit_combo == cidx
        c_bd = COL_AMBER if chit else brd
        c_fg = COL_AMBER if chit else brd
        rrect(d, dx + cxp, dy + cyp, cw, ch, 5, COL_TOPBAR, c_bd, 2 if chit else 1)
        im.paste(IMG_CHORDS[cidx], ((dx + cxp + 4) * S, int(round((dy + cyp + (ch - 12) / 2.0) * S))))
        txt_center(d, dx + cxp + 19, dy + cyp, 29, ch, clbl, UI_10, c_fg)

    return im


# ---------------------------------------------------------------------------
# Panel 6 for Vibe Preview: 9-LED Ring 50 FPS Cosine+Gamma & ADJUST Panel
# ---------------------------------------------------------------------------
def render_ring_panel() -> Image.Image:
    im, d = new_screen()
    rrect(d, 0, 0, SCREEN_W, TOPBAR_H, 0, COL_TOPBAR)
    rrect(d, 6, 5, 78, 22, 6, COL_CYAN, COL_CYAN, 1)
    txt_center(d, 6, 5, 78, 22, "9-LED RING", UI_12_PILL, COL_BG)
    txt_left(d, 92, 10, "50 FPS 柔和呼吸 · 0Hz 亚灯珠", RING_SM, COL_TEXT)
    d.line([(0, (TOPBAR_H - 1) * S), (SCREEN_W * S, (TOPBAR_H - 1) * S)], fill=COL_BORDER, width=2)

    oy = TOPBAR_H
    rrect(d, 6, oy + 6, 144, 142, 8, COL_CARD, COL_BORDER)
    cx_r, cy_r, rad = 78.0, oy + 68.0, 41.0
    rrect(d, cx_r - 23, cy_r - 24, 46, 48, 7, COL_TOPBAR, COL_BORDER, 1)
    rrect(d, cx_r - 17, cy_r - 19, 34, 24, 4, (0x10, 0x1E, 0x33), COL_CYAN, 1)
    txt_center(d, cx_r - 17, cy_r - 19, 34, 24, "25%", UI_14, COL_CYAN)
    txt_center(d, cx_r - 22, cy_r + 9, 44, 13, "CIE γ1.9", UI_11, COL_MUTED)

    for i in range(9):
        ang = math.radians(-90 + i * (360.0 / 9.0))
        lx = cx_r + math.cos(ang) * rad
        ly = cy_r + math.sin(ang) * rad
        glow = 0.35 + 0.65 * (0.5 + 0.5 * math.cos(math.radians(i * 40 - 30)))
        col = blend(COL_CYAN, COL_BLUE, glow)
        dot(d, lx - 7.5, ly - 7.5, 15, blend(col, COL_CARD, 0.28))
        rrect(d, lx - 5, ly - 5, 10, 10, 5, blend(col, COL_TOPBAR, 0.55), col, 1)

    txt_center(d, 6, oy + 129, 144, 16, "默认 25% 护眼 · 0.000mA 关断", RING_XS, COL_MUTED)

    rrect(d, 156, oy + 6, 158, 142, 8, COL_CARD, COL_BORDER)
    d.text(((156 + 10) * S, (oy + 12) * S), "呼吸曲线 (50 FPS)", font=RING_SM, fill=COL_TEXT)

    gx, gy, gw, gh = 166, oy + 36, 138, 66
    rrect(d, gx, gy, gw, gh, 4, COL_TOPBAR, COL_BORDER, 1)
    for k in (1, 2):
        yy = (gy + gh * k // 3) * S
        d.line([(gx * S + 4, yy), ((gx + gw) * S - 4, yy)], fill=(0x25, 0x2F, 0x3F), width=1)

    pts_old, pts_new = [], []
    for step in range(60):
        t = step / 59.0
        tri = 1.0 - abs(2.0 * t - 1.0)
        cos_g = (0.5 * (1.0 - math.cos(2.0 * math.pi * t))) ** 1.9
        px = (gx + 5 + t * (gw - 10)) * S
        pts_old.append((px, (gy + gh - 5 - tri * (gh - 12)) * S))
        pts_new.append((px, (gy + gh - 5 - cos_g * (gh - 12)) * S))
    d.line(pts_old, fill=blend(COL_CORAL, COL_MUTED, 0.55), width=3)
    d.line(pts_new, fill=COL_CYAN, width=4)

    d.line([((gx + 2) * S, (oy + 114) * S), ((gx + 16) * S, (oy + 114) * S)], fill=COL_CYAN, width=4)
    d.text(((gx + 20) * S, (oy + 107) * S), "余弦 + Gamma (丝滑)", font=RING_XS, fill=COL_CYAN)
    d.line([((gx + 2) * S, (oy + 131) * S), ((gx + 16) * S, (oy + 131) * S)], fill=COL_CORAL, width=3)
    d.text(((gx + 20) * S, (oy + 124) * S), "线性三角 (低端发硬)", font=RING_XS, fill=COL_MUTED)

    rrect(d, 6, oy + 154, 308, 50, 8, COL_CARD_ALT, COL_GREEN, 1)
    d.text(((6 + 10) * S, (oy + 160) * S), "ADJUST (FUNC+RAISE) 环灯细调 · 掉电 NVS 记忆", font=RING_XS, fill=COL_GREEN)
    pills = (
        ("7/8 开关/7效", COL_GREEN),
        (";/' 亮5-100%", COL_CYAN),
        (",/. 色0-345°", COL_PURPLE),
        ("//RET 速1-5", COL_AMBER),
    )
    for i, (ptxt, pcol) in enumerate(pills):
        px = 12 + i * 75
        rrect(d, px, oy + 178, 72, 20, 4, COL_TOPBAR, pcol, 1)
        d.text(((px + 36) * S, (oy + 188) * S), ptxt, font=RING_XS, fill=pcol, anchor="mm")

    return im


# ---------------------------------------------------------------------------
# Gallery Compositors
# ---------------------------------------------------------------------------
def build_screen_preview(bridge: FirmwareArtBridge) -> Path:
    cols, rows = 3, 4
    sw, sh = SCREEN_W * S, SCREEN_H * S
    pad = 36
    header_h = 112
    card_pad = 14
    label_h = 44
    gap = 24

    cell_w = sw + card_pad * 2
    cell_h = sh + card_pad * 2 + label_h
    bw = pad * 2 + cols * cell_w + (cols - 1) * gap
    bh = header_h + pad // 2 + rows * cell_h + (rows - 1) * gap + pad

    canvas = Image.new("RGB", (bw, bh), (0x08, 0x0B, 0x10))
    d = ImageDraw.Draw(canvas)

    d.text(
        (pad, 22),
        "Sofle-Dongle v1 (FW 2.5) 图标化实机界面总览 — 像素徽标 · 3px 主题进度线 · 等比例机身键图",
        font=GAL_TITLE,
        fill=COL_TEXT,
    )
    sub_txt = "顶栏直出 USB/BT + Apple/Win/iOS/Tux 像素徽标 · 3px 主题渐变进度线释放更多实时数据 · 模式点:"
    d.text((pad, 68), sub_txt, font=GAL_SUB, fill=COL_MUTED)
    lx = int(pad + d.textlength(sub_txt, font=GAL_SUB) + 18)
    for lbl, col in (("RND", COL_CYAN), ("SEQ", COL_BLUE), ("LCK", COL_AMBER), ("OFF", COL_BORDER)):
        d.ellipse([lx, 72, lx + 14, 86], fill=col)
        d.text((lx + 20, 68), lbl, font=GAL_SUB, fill=col if col != COL_BORDER else COL_MUTED)
        lx += int(20 + d.textlength(lbl, font=GAL_SUB) + 22)

    panels = [
        # Row 1: Page 0 DASH + Page 2 MAP (both online + L CHG / R offline)
        (
            "01 · Page 0 DASH · USB/Apple 徽标 + 9灯环数据 + 加高波形",
            render_page_dash(os_id=0, os_auto=True, thm_mode="RND", thm_pct=74, oled_mode="SEQ", oled_pct=68),
            COL_CYAN,
        ),
        (
            "02 · Page 2 MAP · BT1/Win 徽标 + 加高分体图 + 合并遥测卡",
            render_page_map(
                bridge, is_usb=False, bt_ch=1, os_id=1, os_auto=True, batt_top="D98 L86 R90",
                layer="BASE", layer_idx=0, l_state="online", r_state="online",
                kbd_page=OLED_EYES, usb_powered=False, ring_on=False,
                kb_str="KB RIP 45% ECO", rg_str="RG 1D", wpm_str="W78 PK112 K12.5K",
                up_str="01:28  8F", oled_mode="RND", oled_pct=68,
            ),
            COL_AMBER,
        ),
        (
            "03 · Page 2 MAP · Tux 手动锁(琥珀点) + 左充 CHG / 右离线 R--",
            render_page_map(
                bridge, is_usb=True, os_id=3, os_auto=False, batt_top="D+100 LCHG R--",
                vibe_badge=("CS", COL_PURPLE), layer="FUNC", layer_idx=1,
                l_state="chg", r_state="off", d_pct=100,
                kbd_page=OLED_MTRX, usb_powered=True, ring_on=True,
                kb_str="KB RBM 55% USB+", rg_str="RG THM 25%", wpm_str="W84 PK112 K12.6K",
                up_str="01:29  18F", oled_mode="LCK", oled_pct=0, slp_pct=10, col_hits=(1, 3),
            ),
            COL_AMBER,
        ),
        # Row 2: Page 3 CODE + Classic Banner-Free Macintosh Art w/ Theme-Styled 3px Bars
        (
            "04 · Page 3 CODE · 等比例 [K2 K3/K4|K1] + 2×2 组合剪影",
            render_page_vibe(
                bridge, 0, is_usb=True, os_id=0, os_auto=True, batt="D+100 L94 R92",
                vibe_state=VIBE_IDLE, state_txt="CODE", timer_txt="84W",
                link_txt="USB", cjk_valid=True, action_badge="OK",
                eq_wpm=84, eq_frame=13, prog_pct=84, hit_combo=0,
            ),
            COMP_BORDER[0],
        ),
        (
            "05 · Page 1 ART · MAC 1984 (复古直角银白 3px 进度线)",
            render_page_art(
                bridge, ART_MAC84, is_usb=True, os_id=0, os_auto=True, vibe_badge=("R:1", COL_BLUE),
                wpm=78, peak=96, keys_compact="4.8K", uptime="01:28", fps=18,
                kb_str="KB RBM 50% USB+", rg_str="RG MAC 25%", rg_on=True,
                thm_mode="RND", thm_pct=42, oled_mode="RND", oled_pct=62, slp_pct=14,
                art_kwargs={"frame": 38, "left_hit": True},
            ),
            COL_MAC_CREAM,
        ),
        (
            "06 · Page 1 ART · HELLO 1984 (iPhone 徽标 + 暖金翠绿线)",
            render_page_art(
                bridge, ART_HELLO84, is_usb=False, bt_ch=2, os_id=2, os_auto=True,
                batt="D98 L86 R90", wpm=64, peak=96, keys_compact="4.8K", uptime="01:28", fps=8,
                kb_str="KB AUR 45% ECO", rg_str="RG 1D", rg_on=False,
                thm_mode="RND", thm_pct=56, oled_mode="SEQ", oled_pct=64, slp_pct=18,
                art_kwargs={"frame": 40},
            ),
            COL_INDIGO,
        ),
        # Row 3: Banner-Free Pixel Pets & TRUE ELECTRIC CYAN EYES v3!
        (
            "07 · Page 1 ART · BONGO v3 (琥珀→青圆角 3px 渐变线)",
            render_page_art(
                bridge, ART_BONGO, is_usb=True, os_id=0, os_auto=True, vibe_badge=("CS", COL_PURPLE),
                wpm=86, peak=104, keys_compact="4.9K", uptime="01:29", fps=18,
                kb_str="KB RIP 55% USB+", rg_str="RG THM 25%", rg_on=True,
                thm_mode="RND", thm_pct=74, oled_mode="RND", oled_pct=68, slp_pct=10,
                art_kwargs={"frame": 46, "bongo_paw": 1, "bongo_tapping": True, "key_fx": FX_SPACE, "key_fx_prog": 4},
            ),
            COL_CYAN,
        ),
        (
            "08 · Page 1 ART · LUNA v2 (日落暖橙 3px 线 + BT1/Win)",
            render_page_art(
                bridge, ART_LUNA, is_usb=False, bt_ch=1, os_id=1, os_auto=True,
                batt="D98 L86 R90", wpm=68, peak=104, keys_compact="4.9K", uptime="01:30", fps=8,
                kb_str="KB SWL 40% ECO", rg_str="RG 1D", rg_on=False,
                thm_mode="SEQ", thm_pct=36, oled_mode="SEQ", oled_pct=70, slp_pct=20,
                art_kwargs={"frame": 52, "key_fx": FX_SPACE, "key_fx_prog": 5},
            ),
            COL_CYAN,
        ),
        (
            "09 · Page 1 ART · EYES v3 (默认冰蓝斜切赛博眼 + 青光进度)",
            render_page_art(
                bridge, ART_EYES, is_usb=True, os_id=0, os_auto=True, caps_on=False,
                wpm=75, peak=104, keys_compact="5.0K", uptime="01:31", fps=18,
                kb_str="KB RBM 50% USB+", rg_str="RG THM 25%", rg_on=True,
                thm_mode="RND", thm_pct=58, oled_mode="LCK", oled_pct=0, slp_pct=12,
                art_kwargs={"frame": 30, "eye_gaze": 1, "left_hit": True},
            ),
            COL_CYAN,
        ),
        # Row 4: Clean Banner-Free Effects & RX-0 Unicorn Gundam
        (
            "10 · Page 1 ART · RAINBOW EQ (直角频谱线 + CAP 徽标)",
            render_page_art(
                bridge, ART_EQ, is_usb=True, os_id=0, os_auto=True, caps_on=True, batt="D+98 L-- R--",
                wpm=92, peak=104, keys_compact="5.0K", uptime="01:31", fps=18,
                kb_str="KB RBM 50% USB+", rg_str="RG RBM 25%", rg_on=True,
                thm_mode="RND", thm_pct=68, oled_mode="OFF", oled_pct=0, slp_pct=9,
                art_kwargs={"frame": 34},
            ),
            COL_CORAL,
        ),
        (
            "11 · Page 1 ART · SYNTHWAVE 84 (洋红→青霓虹线 + Tux)",
            render_page_art(
                bridge, ART_SYNTH, is_usb=False, bt_ch=1, os_id=3, os_auto=True,
                batt="D98 L86 R90", wpm=80, peak=104, keys_compact="5.1K", uptime="01:32", fps=8,
                kb_str="KB RBM 50% ECO", rg_str="RG 1D", rg_on=False,
                thm_mode="LCK", thm_pct=0, oled_mode="RND", oled_pct=80, slp_pct=14,
                art_kwargs={"frame": 44},
            ),
            COL_CORAL,
        ),
        (
            "12 · Page 1 ART · RX-0 UNICORN (红→翠绿直角 NT-D 机甲线)",
            render_page_art(
                bridge, ART_UNICORN, is_usb=True, os_id=1, os_auto=True, vibe_badge=("R:2", COL_BLUE),
                wpm=88, peak=104, keys_compact="5.2K", uptime="01:33", fps=18,
                kb_str="KB RBM 50% USB+", rg_str="RG THM 25%", rg_on=True,
                thm_mode="RND", thm_pct=84, oled_mode="RND", oled_pct=76, slp_pct=12,
                art_kwargs={"frame": 90, "now_ms": 6000, "key_fx": FX_ENTER, "key_fx_prog": 3},
            ),
            COL_GREEN,
        ),
    ]

    for idx, (caption, scr, cap_col) in enumerate(panels):
        r, c = divmod(idx, cols)
        x = pad + c * (cell_w + gap)
        y = header_h + r * (cell_h + gap)
        rrect(d, x, y, cell_w, cell_h, 18, (0x12, 0x17, 0x20), COL_BORDER, 2, scaled=False)
        d.text((x + card_pad, y + 12), caption, font=GAL_CAP, fill=cap_col)
        bx, by = x + card_pad, y + label_h + 2
        rrect(d, bx - 3, by - 3, sw + 6, sh + 6, 8, (0x04, 0x06, 0x09), (0x45, 0x52, 0x66), 2, scaled=False)
        canvas.paste(scr, (bx, by))

    out_path = FW_DIR / "dongle_screen_preview.png"
    canvas.save(out_path, optimize=True)
    print(f"SAVED: {out_path} ({canvas.width}x{canvas.height})")
    return out_path


def build_vibe_preview(bridge: FirmwareArtBridge) -> Path:
    cols, rows = 3, 2
    sw, sh = SCREEN_W * S, SCREEN_H * S
    pad = 32
    header_h = 84
    footer_h = 52
    card_pad = 10
    gap = 22

    cell_w = sw + card_pad * 2
    cell_h = sh + card_pad * 2
    bw = pad * 2 + cols * cell_w + (cols - 1) * gap
    bh = header_h + rows * cell_h + (rows - 1) * gap + footer_h + pad

    canvas = Image.new("RGB", (bw, bh), (0x08, 0x0B, 0x10))
    d = ImageDraw.Draw(canvas)

    d.text(
        (pad, 20),
        "Sofle-Dongle v1 · Vibe Coding 五大 AI 看板娘（物理等比例键图 + 2×2 组合剪影 + 3px 渐变条）",
        font=GAL_TITLE,
        fill=COL_TEXT,
    )

    screens = [
        # 1. Gemini — Local CODE mode w/ 12-bar live EQ + OK badge + USB/Apple AUTO
        render_page_vibe(
            bridge, 0, is_usb=True, os_id=0, os_auto=True, batt="D+100 L94 R92",
            vibe_state=VIBE_IDLE, state_txt="CODE", timer_txt="84W",
            link_txt="USB", cjk_valid=True, action_badge="OK",
            eq_wpm=84, eq_frame=13, prog_pct=84, hit_combo=0, comp_frame=18,
        ),
        # 2. Codex — Host-managed RUN state w/ R1W0 + UTF-8 + USB/Apple AUTO
        render_page_vibe(
            bridge, 1, is_usb=True, os_id=0, os_auto=True, batt="D+100 L94 R92",
            top_vibe=("R:1", COL_BLUE), vibe_state=VIBE_THINKING,
            state_txt="RUN", timer_txt="00:13", queue_txt="R1W0",
            link_txt="USB", cjk_valid=True,
            host_title="Running west build...", host_detail="west build dongle_v1",
            prog_pct=52, comp_frame=28,
        ),
        # 3. Claude — Host-managed WAIT approval state w/ R1W1 + USB/Win AUTO
        render_page_vibe(
            bridge, 2, is_usb=True, os_id=1, os_auto=True, batt="D+100 L94 R92",
            top_vibe=("W:1", COL_AMBER), vibe_state=VIBE_WAITING,
            state_txt="WAIT", timer_txt="00:08", queue_txt="R1W1",
            link_txt="USB", cjk_valid=True,
            host_title="Edit sofle_dongle.c?", host_detail="Apply patch +38/-4",
            prog_pct=75, hit_key=0, comp_frame=36,
        ),
        # 4. Grok — Local Voice MIC state w/ cyan voice 12-bar EQ + BT1/iPhone AUTO
        render_page_vibe(
            bridge, 3, is_usb=False, bt_ch=1, os_id=2, os_auto=True, batt="D98 L94 R92",
            top_vibe=("MIC", COL_CYAN), vibe_state=VIBE_VOICE,
            state_txt="MIC", timer_txt="96W",
            link_txt="BLE", cjk_valid=True, action_badge="MIC",
            eq_wpm=96, eq_frame=12, prog_pct=96, hit_key=2, comp_frame=14,
        ),
        # 5. DeepSeek — Host-managed CJK DONE state w/ green LED + USB/Tux LOCK
        render_page_vibe(
            bridge, 4, is_usb=True, os_id=3, os_auto=False, batt="D+100 L94 R92",
            top_vibe=("OK", COL_GREEN), vibe_state=VIBE_DONE,
            state_txt="DONE", timer_txt="00:24",
            link_txt="USB", cjk_valid=True,
            host_title="重构 ZMK Studio 布局", host_detail="DeepSeek R1 编译通过",
            prog_pct=100, hit_combo=0, comp_frame=22,
        ),
        # 6. 9-LED Ring 50 FPS Cosine+Gamma & ADJUST controls
        render_ring_panel(),
    ]

    for idx, scr in enumerate(screens):
        r, c = divmod(idx, cols)
        x = pad + c * (cell_w + gap)
        y = header_h + r * (cell_h + gap)
        rrect(d, x, y, cell_w, cell_h, 14, (0x12, 0x17, 0x20), COL_BORDER, 2, scaled=False)
        bx, by = x + card_pad, y + card_pad
        rrect(d, bx - 2, by - 2, sw + 4, sh + 4, 6, (0x04, 0x06, 0x09), (0x45, 0x52, 0x66), 2, scaled=False)
        canvas.paste(scr, (bx, by))

    d.text(
        (pad, bh - footer_h + 10),
        "底部按键区严格对应实体分布 [左上K2 右上K3 / 下横条K4 | 右竖Choc大键K1] + 右侧 2×2 双键高亮剪影（全部 ZMK Studio 改键实时同步）",
        font=GAL_FOOT,
        fill=COL_MUTED,
    )

    out_path = FW_DIR / "dongle_vibe_coding_preview.png"
    canvas.save(out_path, optimize=True)
    print(f"SAVED: {out_path} ({canvas.width}x{canvas.height})")
    return out_path


# ---------------------------------------------------------------------------
# Annotated Real-Screen Legend Sheet for README (dongle_ui_legend.png)
# ---------------------------------------------------------------------------
LEG_TITLE = load_font(34, kind="cjk_bold")
LEG_H2 = load_font(22, kind="cjk_bold")
LEG_H3 = load_font(18, kind="cjk_bold")
LEG_BODY = load_font(16, kind="cjk")
LEG_SM = load_font(14, kind="cjk")
LEG_NUM = load_font(16, kind="sans_bold")


def badge_pin(
    d: ImageDraw.ImageDraw,
    cx: float,
    cy: float,
    text: str,
    fill: tuple[int, int, int],
    text_col: tuple[int, int, int] = COL_BG,
    r: float = 13.0,
) -> None:
    d.ellipse([cx - r, cy - r, cx + r, cy + r], fill=fill, outline=COL_BG, width=2)
    d.text((cx, cy), text, font=LEG_NUM, fill=text_col, anchor="mm")


def make_top_bar_strip(
    *,
    is_usb: bool = True,
    bt_ch: int = 1,
    bt_connected: bool = True,
    os_id: int = 0,
    os_auto: bool = True,
    batt: str = "D+100 L94 R92",
    vibe_badge: tuple[str, tuple[int, int, int]] | None = None,
    caps_on: bool = False,
    layer: str = "BASE",
    layer_fill: tuple[int, int, int] | None = None,
    sleep_pct: int = 24,
) -> Image.Image:
    im = Image.new("RGB", (SCREEN_W * S, TOPBAR_H * S), COL_TOPBAR)
    d = ImageDraw.Draw(im)
    draw_top_bar(
        im, d,
        is_usb=is_usb,
        bt_ch=bt_ch,
        bt_connected=bt_connected,
        os_id=os_id,
        os_auto=os_auto,
        batt=batt,
        vibe_badge=vibe_badge,
        caps_on=caps_on,
        layer=layer,
        layer_fill=layer_fill,
        sleep_pct=sleep_pct,
    )
    return im


def make_standalone_transport_pill(is_usb: bool, bt_ch: int = 1, bt_connected: bool = True) -> Image.Image:
    im = Image.new("RGB", (34 * S, 22 * S), COL_TOPBAR)
    d = ImageDraw.Draw(im)
    if is_usb:
        rrect(d, 0, 0, 34, 22, 6, COL_CYAN, COL_CYAN, 1)
        im.paste(IMG_USB, (10 * S, 5 * S))
    else:
        cc = COL_BLUE if bt_connected else COL_AMBER
        rrect(d, 0, 0, 34, 22, 6, cc, cc, 1)
        im.paste(IMG_BT_CONN if bt_connected else IMG_BT_BOND, (6 * S, 5 * S))
        txt_center(d, 18, 0, 13, 22, str(bt_ch), UI_12_PILL, COL_BG)
    return im


def make_standalone_os_pill(os_id: int, os_auto: bool) -> Image.Image:
    im = Image.new("RGB", (24 * S, 22 * S), COL_TOPBAR)
    d = ImageDraw.Draw(im)
    os_col = HOST_OS_COLS[os_id & 3]
    rrect(d, 0, 0, 24, 22, 6, COL_CARD_ALT, os_col, 1)
    im.paste(IMG_OS[os_id & 3], (6 * S, 5 * S))
    dot(d, 19, 17, 3, COL_CYAN if os_auto else COL_AMBER)
    return im


def build_ui_legend(bridge: FirmwareArtBridge) -> Path:
    W, H = 2080, 2672
    pad = 36
    canvas = Image.new("RGB", (W, H), (0x08, 0x0B, 0x10))
    d = ImageDraw.Draw(canvas)

    # Global Poster Header
    d.text(
        (pad, 22),
        "Sofle-Dongle v1 (FW 2.5) · 屏幕图元、像素徽标与 3px 进度条实机图解",
        font=LEG_TITLE,
        fill=COL_TEXT,
    )
    d.text(
        (pad, 68),
        "全部界面与像素图元由实机固件 C 渲染器 1:1 直出 · 顶栏像素 Logo / 三层自动 OS 识别 / 3px 主题进度线 / 模式灯点 / 等比例机身键图 / EYES 警戒红眼",
        font=GAL_SUB,
        fill=COL_MUTED,
    )

    def zone_header(zx: int, zy: int, num: str, col: tuple[int, int, int], title: str) -> None:
        rrect(d, zx, zy, 42, 30, 7, col, col, 1, scaled=False)
        d.text((zx + 21, zy + 15), num, font=LEG_H3, fill=COL_BG, anchor="mm")
        d.text((zx + 54, zy + 3), title, font=LEG_H2, fill=COL_TEXT)

    # =========================================================================
    # ZONE 1 — 顶栏像素 Logo 与三层自动系统识别实机图解 (y = 112..552, h = 440)
    # =========================================================================
    z1y, z1h = 112, 440
    rrect(d, pad, z1y, W - pad * 2, z1h, 16, (0x11, 0x16, 0x1F), COL_BORDER, 2, scaled=False)
    zone_header(58, z1y + 16, "01", COL_CYAN, "顶栏像素 Logo 与三层自动系统识别实机图解（零冗长英文缩写）")

    # Left: Real 3x Enlarged Top Bar (960x96 px) with clean straight vertical callouts
    tb_full = make_top_bar_strip(
        is_usb=True, os_id=0, os_auto=True, batt="D+100 L94 R92",
        vibe_badge=("R:1", COL_BLUE), caps_on=True, layer="BASE", sleep_pct=36,
    ).resize((960, 96), Image.Resampling.NEAREST)
    tbx, tby = 58, z1y + 98
    rrect(d, tbx - 3, tby - 3, 966, 102, 8, (0x04, 0x06, 0x09), (0x45, 0x52, 0x66), 2, scaled=False)
    canvas.paste(tb_full, (tbx, tby))

    # Top pins (1, 3, 5) — straight vertical leaders down into pill top
    top_pins = (
        ("1", 4 + 17, COL_CYAN, "传输徽标"),
        ("3", 68 + 62, COL_GREEN, "三端电量/充电/离线"),
        ("5", 235 + 16, COL_CORAL, "CAP大写"),
    )
    for num, lx_320, col, lbl in top_pins:
        px = tbx + int(round(lx_320 * 3.0))
        d.line([(px, tby - 2), (px, tby - 22)], fill=col, width=2)
        badge_pin(d, px, tby - 32, num, col, r=12)
        d.text((px + 17, tby - 32), lbl, font=LEG_SM, fill=col, anchor="lm")

    # Bottom pins (2, 4, 6, 7) — straight vertical leaders up to pill bottom
    bot_pins = (
        ("2", 40 + 12, COL_MAC_CREAM, "OS徽标+角点"),
        ("4", 197 + 18, COL_BLUE, "AI/修饰键"),
        ("6", 269 + 23, COL_CYAN, "当前层"),
        ("7", 112, COL_CYAN, "2px全局休眠线"),
    )
    for num, lx_320, col, lbl in bot_pins:
        px = tbx + int(round(lx_320 * 3.0))
        target_y = (tby + 96) if num == "7" else (tby + 82)
        py_pin = tby + 124
        d.line([(px, target_y), (px, py_pin - 12)], fill=col, width=2)
        badge_pin(d, px, py_pin, num, col, r=12)
        if num == "6":
            d.text((px - 17, py_pin), lbl, font=LEG_SM, fill=col, anchor="rm")
        else:
            d.text((px + 17, py_pin), lbl, font=LEG_SM, fill=col, anchor="lm")

    # Left-Bottom: 2 extra real Top Bar state examples (BT1+Win AUTO & USB+Tux LOCK+LCHG+R--)
    ex_box_y = z1y + 258
    rrect(d, 58, ex_box_y, 960, 164, 10, COL_CARD, COL_BORDER, 1, scaled=False)
    d.text((74, ex_box_y + 10), "实机顶栏多通道/异常态示例（实时状态直出）", font=LEG_H3, fill=COL_MUTED)

    ex1 = make_top_bar_strip(
        is_usb=False, bt_ch=1, bt_connected=True, os_id=1, os_auto=True,
        batt="D98 L86 R90", vibe_badge=None, caps_on=False, layer="BASE", sleep_pct=18,
    )
    rrect(d, 72, ex_box_y + 40, 644, 68, 6, (0x04, 0x06, 0x09), COL_BORDER, 1, scaled=False)
    canvas.paste(ex1, (74, ex_box_y + 42))
    d.text((730, ex_box_y + 48), "BT1 已连 + Windows", font=LEG_BODY, fill=COL_CYAN)
    d.text((730, ex_box_y + 72), "青角点 = AUTO 自动识别", font=LEG_SM, fill=COL_MUTED)

    ex2 = make_top_bar_strip(
        is_usb=True, os_id=3, os_auto=False,
        batt="D+100 LCHG R--", vibe_badge=("CS", COL_PURPLE), caps_on=False, layer="FUNC", sleep_pct=76,
    )
    rrect(d, 72, ex_box_y + 114, 644, 44, 6, (0x04, 0x06, 0x09), COL_BORDER, 1, scaled=False)
    canvas.paste(ex2.resize((640, 40), Image.Resampling.NEAREST), (74, ex_box_y + 116))
    d.text((730, ex_box_y + 115), "Tux 琥珀点(手动锁) + 左充/右离线", font=LEG_SM, fill=COL_AMBER)
    d.text((730, ex_box_y + 135), "CS 修饰键 + ≥70% 琥珀休眠线", font=LEG_SM, fill=COL_MUTED)

    # Right Side of Zone 1 (x=1044..2022): Enlarged Real Pixel Sprite Catalog
    rx, rw = 1044, 978
    # Subcard 1A: 3 Transport Sprites
    rrect(d, rx, z1y + 62, rw, 108, 10, COL_CARD, COL_BORDER, 1, scaled=False)
    d.text((rx + 16, z1y + 72), "① 传输协议像素徽标（3 态）", font=LEG_H3, fill=COL_CYAN)
    t_items = (
        (make_standalone_transport_pill(True), "USB 有线", "青底三叉戟 · 18 FPS", COL_CYAN),
        (make_standalone_transport_pill(False, 1, True), "BT 1..5 已连", "蓝底符文 + 槽位号", COL_BLUE),
        (make_standalone_transport_pill(False, 2, False), "BT 待连/配对", "琥珀底符文 + 槽位号", COL_AMBER),
    )
    for i, (pimg, t1, t2, tc) in enumerate(t_items):
        ix = rx + 18 + i * 320
        canvas.paste(pimg, (ix, z1y + 108))
        d.text((ix + 80, z1y + 108), t1, font=LEG_BODY, fill=tc)
        d.text((ix + 80, z1y + 132), t2, font=LEG_SM, fill=COL_MUTED)

    # Subcard 1B: 4 Host OS Pixel Logos + Corner Dot AUTO vs LOCK
    rrect(d, rx, z1y + 180, rw, 162, 10, COL_CARD, COL_BORDER, 1, scaled=False)
    d.text((rx + 16, z1y + 190), "② 四大主机系统像素徽标 & 三层自动识别（BLE GATT + HID + Vibe Link OS|）", font=LEG_H3, fill=COL_MAC_CREAM)
    os_items = (
        (0, True, "macOS", "DIS 0x004C / Cmd键", COL_MAC_CREAM),
        (1, True, "Windows", "DIS 0x0006 / NumLk", COL_CYAN),
        (2, True, "iOS/iPadOS", "BLE ANCS 专属服务", COL_INDIGO),
        (3, False, "Linux", "BlueZ / Ctrl+Shift", COL_AMBER),
    )
    for i, (oid, is_auto, o1, o2, oc) in enumerate(os_items):
        ix = rx + 18 + i * 240
        pimg = make_standalone_os_pill(oid, is_auto)
        canvas.paste(pimg, (ix, z1y + 228))
        d.text((ix + 60, z1y + 228), o1, font=LEG_BODY, fill=oc)
        d.text((ix + 60, z1y + 252), o2, font=LEG_SM, fill=COL_MUTED)

    # AUTO vs LOCK corner dot callout bar inside Subcard 1B
    rrect(d, rx + 16, z1y + 292, rw - 32, 38, 6, COL_TOPBAR, COL_BORDER, 1, scaled=False)
    d.ellipse([rx + 30, z1y + 305, rx + 42, z1y + 317], fill=COL_CYAN)
    d.text((rx + 50, z1y + 301), "右下青点 = AUTO 自动识别", font=LEG_SM, fill=COL_CYAN)
    d.ellipse([rx + 286, z1y + 305, rx + 298, z1y + 317], fill=COL_AMBER)
    d.text((rx + 306, z1y + 301), "右下琥珀点 = 手动锁定", font=LEG_SM, fill=COL_AMBER)
    d.text((rx + 508, z1y + 301), "ADJUST+9 切 5 档 (MAC→WIN→IOS→LNX→AUTO)", font=LEG_SM, fill=COL_MUTED)

    # Subcard 1C: Compact Reference for pins 3..7
    rrect(d, rx, z1y + 352, rw, 70, 10, COL_CARD_ALT, COL_BORDER, 1, scaled=False)
    d.text((rx + 16, z1y + 362), "③ D+100 插线充 / LCHG 键盘充 / R-- 离线清旧值   ④ R:1运行 W:1待批 MIC语音 CSAG修饰键", font=LEG_SM, fill=COL_TEXT)
    d.text((rx + 16, z1y + 388), "⑤ CAP 大写锁定高亮   ⑥ BASE/FUNC/RAIS/ADJ/CODE 当前层   ⑦ 2px 休眠线 (<70%青 / ≥70%琥珀 / ≥90%红)", font=LEG_SM, fill=COL_MUTED)

    # =========================================================================
    # ZONE 2 — 四大视图极薄 3px 主题进度线 & 模式灯点实机标注 (y = 574..1384, h = 810)
    # =========================================================================
    z2y, z2h = 574, 810
    rrect(d, pad, z2y, W - pad * 2, z2h, 16, (0x11, 0x16, 0x1F), COL_BORDER, 2, scaled=False)
    zone_header(58, z2y + 16, "02", COL_PURPLE, "极薄 3px 主题进度线、模式圆点与扩展数据区实机标注（DASH / MAP / ART 三风格对比）")

    # 3 Columns locked to x = 58, 720, 1382 (each w = 640, h = 480)
    col_xs = (58, 720, 1382)
    sy2 = z2y + 66

    # Col 1: Real Page 0 DASH
    scr_dash = render_page_dash(os_id=0, os_auto=True, thm_mode="RND", thm_pct=74, oled_mode="SEQ", oled_pct=68)
    rrect(d, col_xs[0] - 2, sy2 - 2, 644, 484, 8, (0x04, 0x06, 0x09), (0x45, 0x52, 0x66), 2, scaled=False)
    canvas.paste(scr_dash, (col_xs[0], sy2))
    badge_pin(d, col_xs[0] + 618, sy2 + 198, "A", COL_CYAN, r=13)
    badge_pin(d, col_xs[0] + 618, sy2 + 454, "B", COL_BLUE, r=13)

    # Col 2: Real Page 2 MAP (L CHG cyan + R 90% green to showcase live RF LEDs + unified card)
    scr_map = render_page_map(
        bridge, is_usb=True, os_id=1, os_auto=True, batt_top="D+100 LCHG R90",
        layer="BASE", layer_idx=0, l_state="chg", r_state="online", d_pct=100, r_pct=90,
        kbd_page=OLED_EYES, usb_powered=True, ring_on=True,
        kb_str="KB RIP 45% USB+", rg_str="RG THM 25%", wpm_str="W78 PK112 K12.5K",
        up_str="01:28  18F", oled_mode="RND", oled_pct=68, slp_pct=16,
    )
    rrect(d, col_xs[1] - 2, sy2 - 2, 644, 484, 8, (0x04, 0x06, 0x09), (0x45, 0x52, 0x66), 2, scaled=False)
    canvas.paste(scr_map, (col_xs[1], sy2))
    badge_pin(d, col_xs[1] + 196, sy2 + 90, "C", COL_GREEN, r=13)
    badge_pin(d, col_xs[1] + 618, sy2 + 370, "D", COL_AMBER, r=13)

    # Col 3: 3 Real Page 1 ART lower-half crops (148px tall each + 18px gap = 480px total!)
    art_strips = (
        (
            "MAC 1984 · 直角银白 r=0 复古线",
            COL_MAC_CREAM,
            render_page_art(
                bridge, ART_MAC84, os_id=0, wpm=78, peak=96, keys_compact="4.8K",
                uptime="01:28", fps=18, kb_str="KB RBM 50% USB+", rg_str="RG MAC 25%",
                thm_mode="RND", thm_pct=48, oled_mode="RND", oled_pct=64, slp_pct=16,
                art_kwargs={"frame": 38, "left_hit": True},
            ),
        ),
        (
            "BONGO v3 · 琥珀→青圆角 r=2 暖光渐变",
            COL_AMBER,
            render_page_art(
                bridge, ART_BONGO, os_id=0, wpm=86, peak=104, keys_compact="4.9K",
                uptime="01:29", fps=18, kb_str="KB RIP 55% USB+", rg_str="RG THM 25%",
                thm_mode="RND", thm_pct=74, oled_mode="SEQ", oled_pct=68, slp_pct=12,
                art_kwargs={"frame": 46, "bongo_paw": 1, "bongo_tapping": True, "key_fx": FX_SPACE, "key_fx_prog": 4},
            ),
        ),
        (
            "SYNTHWAVE 84 · 洋红→青 r=1 霓虹渐变",
            COL_CORAL,
            render_page_art(
                bridge, ART_SYNTH, is_usb=False, bt_ch=1, os_id=3, os_auto=True,
                batt="D98 L86 R90", wpm=80, peak=104, keys_compact="5.1K",
                uptime="01:32", fps=8, kb_str="KB RBM 50% ECO", rg_str="RG 1D", rg_on=False,
                thm_mode="LCK", thm_pct=0, oled_mode="RND", oled_pct=80, slp_pct=18,
                art_kwargs={"frame": 44},
            ),
        ),
    )
    for i, (tag, tcol, full_art) in enumerate(art_strips):
        # Crop bottom 148px of 480px screen (y=332..480: bottom art edge + 3px bar strip + 2-row data footer!)
        crop = full_art.crop((0, 332, 640, 480))
        cy = sy2 + i * 166
        rrect(d, col_xs[2] - 2, cy - 2, 644, 152, 8, (0x04, 0x06, 0x09), tcol, 2, scaled=False)
        canvas.paste(crop, (col_xs[2], cy))
        # Crisp tag pill in top-right of stage crop (zero obstruction of 3px bar or footer!)
        tw = int(d.textlength(tag, font=LEG_SM)) + 20
        rrect(d, col_xs[2] + 634 - tw, cy + 6, tw, 24, 5, (0x0B, 0x10, 0x1B), tcol, 1, scaled=False)
        d.text((col_xs[2] + 634 - tw // 2, cy + 18), tag, font=LEG_SM, fill=tcol, anchor="mm")
    badge_pin(d, col_xs[2] + 22, sy2 + 64, "E", COL_PURPLE, r=13)

    # Bottom 3 aligned Legend Cards directly below Columns 1, 2, 3 (y = z2y + 564 .. z2y + 790)
    cy2 = z2y + 564
    ch2 = 226
    # Card 2A (DASH)
    rrect(d, col_xs[0], cy2, 640, ch2, 10, COL_CARD, COL_BORDER, 1, scaled=False)
    d.text((col_xs[0] + 16, cy2 + 12), "Page 0 · DASH（实时仪表盘）", font=LEG_H3, fill=COL_CYAN)
    badge_pin(d, col_xs[0] + 28, cy2 + 60, "A", COL_CYAN, r=11)
    d.text((col_xs[0] + 48, cy2 + 49), "右卡释出 9 灯环行 RG THM 25% H205", font=LEG_BODY, fill=COL_TEXT)
    d.text((col_xs[0] + 48, cy2 + 73), "底部 3px 休眠线替代原 SAV 12% 08:48 文本", font=LEG_SM, fill=COL_MUTED)
    badge_pin(d, col_xs[0] + 28, cy2 + 120, "B", COL_BLUE, r=11)
    d.text((col_xs[0] + 48, cy2 + 109), "24 柱 WPM 波形加高 +10px，底部仅留双 3px 线", font=LEG_BODY, fill=COL_TEXT)
    d.text((col_xs[0] + 48, cy2 + 133), "左线 = Dongle 30s 主题轮播  |  右线 = 键盘 OLED 轮播", font=LEG_SM, fill=COL_MUTED)
    rrect(d, col_xs[0] + 16, cy2 + 168, 608, 42, 6, COL_TOPBAR, COL_BORDER, 1, scaled=False)
    d.text((col_xs[0] + 28, cy2 + 180), "左卡双翼图标随左右半手敲击实时亮青/亮绿 · 顶部数字为瞬时 WPM", font=LEG_SM, fill=COL_MUTED)

    # Card 2B (MAP)
    rrect(d, col_xs[1], cy2, 640, ch2, 10, COL_CARD, COL_BORDER, 1, scaled=False)
    d.text((col_xs[1] + 16, cy2 + 12), "Page 2 · MAP（分体蓝图 & 双半 RF 链路灯）", font=LEG_H3, fill=COL_AMBER)
    badge_pin(d, col_xs[1] + 28, cy2 + 60, "C", COL_GREEN, r=11)
    d.text((col_xs[1] + 48, cy2 + 49), "SOFLE 旁双侧 6×6 RF 链路灯（左半 / 右半）", font=LEG_BODY, fill=COL_TEXT)
    rf_x = col_xs[1] + 48
    for lbl, col in (("青 = 充电 CHG", COL_CYAN), ("绿 = 在线", COL_GREEN), ("灰 = 离线 --", COL_BORDER)):
        d.ellipse([rf_x, cy2 + 76, rf_x + 12, cy2 + 88], fill=col)
        d.text((rf_x + 18, cy2 + 73), lbl, font=LEG_SM, fill=col if col != COL_BORDER else COL_MUTED)
        rf_x += 168
    badge_pin(d, col_xs[1] + 28, cy2 + 120, "D", COL_AMBER, r=11)
    d.text((col_xs[1] + 48, cy2 + 109), "合并单卡（61px）：顶 3px L/D/R 电量线 + 双行数据", font=LEG_BODY, fill=COL_TEXT)
    d.text((col_xs[1] + 48, cy2 + 133), "KB 键盘灯效 / RG 9灯环 / W·PK·K / 运行时长与 FPS", font=LEG_SM, fill=COL_MUTED)
    rrect(d, col_xs[1] + 16, cy2 + 168, 608, 42, 6, COL_TOPBAR, COL_BORDER, 1, scaled=False)
    d.text((col_xs[1] + 28, cy2 + 180), "底部两条 3px 细线 = [● 键盘 OLED 轮播进度  |  全局休眠进度]", font=LEG_SM, fill=COL_MUTED)

    # Card 2C (ART + 4 Mode Dots Legend)
    rrect(d, col_xs[2], cy2, 640, ch2, 10, COL_CARD, COL_BORDER, 1, scaled=False)
    d.text((col_xs[2] + 16, cy2 + 12), "Page 1 · ART（3 条主题进度线 & 4 色模式圆点）", font=LEG_H3, fill=COL_PURPLE)
    badge_pin(d, col_xs[2] + 28, cy2 + 58, "E", COL_PURPLE, r=11)
    d.text((col_xs[2] + 48, cy2 + 48), "舞台下 3 条 3px 线：[Theme 主题 | OLED | Sleep 休眠]", font=LEG_BODY, fill=COL_TEXT)
    d.text((col_xs[2] + 48, cy2 + 72), "22 套主题独立渐变/轨道/圆角；零百分比字，底栏扩至 2 行完整遥测", font=LEG_SM, fill=COL_MUTED)

    # Prominent 4-color mode dot grid inside Card 2C
    rrect(d, col_xs[2] + 16, cy2 + 104, 608, 106, 8, COL_TOPBAR, COL_BORDER, 1, scaled=False)
    d.text((col_xs[2] + 28, cy2 + 114), "全页通用 4 色轮播模式圆点（位于 Theme / OLED 3px 进度线左侧）：", font=LEG_SM, fill=COL_TEXT)
    mdots = (
        (COL_CYAN, "RND 随机洗牌", "30s/5m 不重复切主题"),
        (COL_BLUE, "SEQ 顺序轮播", "按编号依次循环播放"),
        (COL_AMBER, "LCK 锁定当前", "进度条归零，长驻当前"),
        (COL_BORDER, "OFF / 离线", "键盘未连接或已关闭"),
    )
    for i, (dc, m1, m2) in enumerate(mdots):
        mx = col_xs[2] + 28 + (i % 2) * 300
        my = cy2 + 142 + (i // 2) * 32
        d.ellipse([mx, my + 3, mx + 12, my + 15], fill=dc)
        d.text((mx + 20, my), f"{m1} · {m2}", font=LEG_SM, fill=dc if dc != COL_BORDER else COL_MUTED)

    # =========================================================================
    # ZONE 3 — Page 3 CODE 看板娘台 & 等比例实机键位图解 (y = 1406..1986, h = 580)
    # =========================================================================
    z3y, z3h = 1406, 580
    rrect(d, pad, z3y, W - pad * 2, z3h, 16, (0x11, 0x16, 0x1F), COL_BORDER, 2, scaled=False)
    zone_header(58, z3y + 16, "03", COMP_BORDER[0], "Page 3 CODE 看板娘控制台 & 物理等比例按键 / 2×2 组合剪影实机图解")

    sy3 = z3y + 68
    scr_vibe = render_page_vibe(
        bridge, 0, is_usb=True, os_id=0, os_auto=True, batt="D+100 L94 R92",
        vibe_state=VIBE_IDLE, state_txt="CODE", timer_txt="84W",
        link_txt="USB", cjk_valid=True, action_badge="OK",
        eq_wpm=84, eq_frame=13, prog_pct=84, hit_combo=0, comp_frame=18,
    )
    rrect(d, 56, sy3 - 2, 644, 484, 8, (0x04, 0x06, 0x09), COMP_ACCENT[0], 2, scaled=False)
    canvas.paste(scr_vibe, (58, sy3))

    # Crisp numbered callout pins overlaid cleanly on Page 3 without hiding key elements
    v_pins = (
        ("1", 58 + 382, sy3 + 190, COMP_BORDER[0]),  # 5 expanding companion pips
        ("2", 58 + 278, sy3 + 144, COMP_ACCENT[0]),  # Animated state LED + CODE
        ("3", 58 + 618, sy3 + 188, COL_GREEN),       # USB + CJK pills
        ("4", 58 + 474, sy3 + 272, COL_CYAN),        # 12-bar live EQ + OK badge + 3px grad bar
        ("5", 58 + 338, sy3 + 462, COL_TEXT),        # Proportional [K2 K3 / K4 | K1]
        ("6", 58 + 618, sy3 + 462, COL_AMBER),       # 2x2 gold chord silhouettes
    )
    for num, px, py, col in v_pins:
        badge_pin(d, px, py, num, col, r=12)

    # Middle 6 callout cards (x = 722, w = 766, h = 480)
    mx3, mw3 = 722, 766
    c_rows = (
        ("1", COMP_BORDER[0], "5 颗展开式 AI 看板娘色点（替代 1/5 文字）",
         "蓝紫 Gemini / 冰蓝 Codex / 暖橘 Claude / 绯红 Grok / 深海蓝 DeepSeek；激活项自动横向展开加框"),
        ("2", COMP_ACCENT[0], "10×10 动态状态 LED + 极简 2–4 字状态码",
         "实心/脉冲灯珠 + IDLE / CODE / MIC / RUN / WAIT / DONE / ERR，右侧同步显示瞬时 WPM 或任务计时"),
        ("3", COL_GREEN, "通信状态胶囊 + W25Q128 中文字库灯",
         "USB (青) / BLE (蓝) / LOC (灰) 指示主机桥接通道；CJK 亮绿表示外置 16px GB2312 中文字库就绪"),
        ("4", COL_CYAN, "本地 12 段声浪 EQ + 瞬态徽标 / 主机 16px 中英任务流",
         "本地敲击或语音自动切 12 段动态声浪 + OK/MIC 动作角标；主机推送时自动切中英双行文本 + 3px 渐变条"),
        ("5", COL_TEXT, "左侧物理等比例按键图 [K2 K3 / K4 | 右竖 Choc K1]",
         "1:1 复刻机身微动与右竖机械大键比例（K1 带内倒角与上下叠字），彻底去除 K1..K4 冗余前缀"),
        ("6", COL_AMBER, "右侧 2×2 双键高亮剪影（14×12 像素 · ZMK Studio 实时同步）",
         "金色亮块直指需同按的两颗物理键，彻底去除 2+3 / 1+4 文本；Studio 改键后全部 8 格即刻刷新"),
    )
    for i, (num, col, h1, h2) in enumerate(c_rows):
        ry = sy3 + i * 81
        rrect(d, mx3, ry, mw3, 73, 8, COL_CARD, COL_BORDER, 1, scaled=False)
        badge_pin(d, mx3 + 24, ry + 26, num, col, r=12)
        d.text((mx3 + 46, ry + 14), h1, font=LEG_H3, fill=col)
        d.text((mx3 + 46, ry + 43), h2, font=LEG_SM, fill=COL_MUTED)

    # Far-Right Card (x = 1510, w = 512, h = 480): 4x Zoomed Chord Silhouettes + Host CJK Inset
    rx3, rw3 = 1510, 512
    rrect(d, rx3, sy3, rw3, 480, 10, COL_CARD, COL_BORDER, 1, scaled=False)
    d.text((rx3 + 16, sy3 + 12), "⑥ 4 组双键高亮剪影放大速查（CODE / BASE）", font=LEG_H3, fill=COL_AMBER)

    chord_docs = (
        ("K2 + K3", "CODE: AI+ 下位看板娘", "BASE: OUT 切 USB/BLE"),
        ("K2 + K4", "CODE: AI- 上位看板娘", "BASE: SLP 立即休眠"),
        ("K3 + K4", "CODE: MSP 命令面板 Cmd+Shift+P", "BASE: SOF 键盘软关机"),
        ("K1 + K4", "CODE: PG+ 巡检切彩屏页", "BASE: RST Dongle 软重启"),
    )
    for i, (keys, c_code, c_base) in enumerate(chord_docs):
        cy = sy3 + 48 + i * 66
        rrect(d, rx3 + 14, cy, rw3 - 28, 58, 7, COL_TOPBAR, COL_BORDER, 1, scaled=False)
        # 2x放大已S=2的14x12图 -> 56x48 px crisp!
        big_ch = IMG_CHORDS[i].resize((56, 48), Image.Resampling.NEAREST)
        canvas.paste(big_ch, (rx3 + 22, cy + 5))
        d.text((rx3 + 90, cy + 7), keys, font=LEG_H3, fill=COL_AMBER)
        d.text((rx3 + 178, cy + 8), c_code, font=LEG_SM, fill=COL_TEXT)
        d.text((rx3 + 90, cy + 32), c_base, font=LEG_SM, fill=COL_MUTED)

    # Bottom Host-Managed CJK crop inset inside Far-Right Card
    d.text((rx3 + 16, sy3 + 318), "主机推送自动切换 16px 中英任务流实机截图：", font=LEG_SM, fill=COL_CYAN)
    scr_ds = render_page_vibe(
        bridge, 4, is_usb=True, os_id=3, os_auto=False, batt="D+100 L94 R92",
        top_vibe=("OK", COL_GREEN), vibe_state=VIBE_DONE, state_txt="DONE", timer_txt="00:24",
        link_txt="USB", cjk_valid=True,
        host_title="重构 ZMK Studio 布局", host_detail="DeepSeek R1 编译通过",
        prog_pct=100, comp_frame=22,
    )
    # Crop right status pane of DeepSeek card (x=276..626, y=130..324 -> 350x194 scaled cleanly into 480x132)
    ds_crop = scr_ds.crop((14, 72, 626, 324)).resize((480, 128), Image.Resampling.LANCZOS)
    rrect(d, rx3 + 14, sy3 + 340, 484, 132, 6, (0x04, 0x06, 0x09), COL_GREEN, 1, scaled=False)
    canvas.paste(ds_crop, (rx3 + 16, sy3 + 342))

    # =========================================================================
    # ZONE 4 — EYES v3 日常电光青蓝 vs CAP 大写警戒红眼 真实对比 (y = 2008..2608, h = 600)
    # =========================================================================
    z4y, z4h = 2008, 600
    rrect(d, pad, z4y, W - pad * 2, z4h, 16, (0x11, 0x16, 0x1F), COL_BORDER, 2, scaled=False)
    zone_header(58, z4y + 16, "04", COL_CORAL, "EYES v3 实机双态对比 — 日常默认电光青蓝 vs Caps Lock 大写警戒绯红斜眼")

    sy4 = z4y + 84
    # Left: Real EYES v3 default electric cyan (caps_on=False)
    scr_eyes_cyan = render_page_art(
        bridge, ART_EYES, is_usb=True, os_id=0, os_auto=True, caps_on=False,
        wpm=75, peak=104, keys_compact="5.0K", uptime="01:31", fps=18,
        kb_str="KB RBM 50% USB+", rg_str="RG THM 25%", rg_on=True,
        thm_mode="RND", thm_pct=58, oled_mode="RND", oled_pct=72, slp_pct=12,
        art_kwargs={"frame": 30, "eye_gaze": 1, "left_hit": True},
    )
    rrect(d, 56, sy4 - 2, 644, 484, 8, (0x04, 0x06, 0x09), COL_CYAN, 2, scaled=False)
    canvas.paste(scr_eyes_cyan, (58, sy4))
    d.text((58, sy4 - 28), "日常默认态 (CAPS OFF)：电光青蓝赛博眼", font=LEG_H3, fill=COL_CYAN)

    # Right: Real EYES v3 CAPS alert crimson red (caps_on=True)
    scr_eyes_red = render_page_art(
        bridge, ART_EYES, is_usb=True, os_id=0, os_auto=True, caps_on=True,
        wpm=75, peak=104, keys_compact="5.0K", uptime="01:31", fps=18,
        kb_str="KB RBM 50% USB+", rg_str="RG THM 25%", rg_on=True,
        thm_mode="RND", thm_pct=58, oled_mode="RND", oled_pct=72, slp_pct=12,
        art_kwargs={"frame": 30, "eye_gaze": 0},
    )
    rrect(d, 1380, sy4 - 2, 644, 484, 8, (0x04, 0x06, 0x09), COL_CORAL, 2, scaled=False)
    canvas.paste(scr_eyes_red, (1382, sy4))
    d.text((1382, sy4 - 28), "大写锁定警戒态 (CAPS ON)：绯红斜眼 + 窄竖瞳 + CAP 徽标", font=LEG_H3, fill=COL_CORAL)

    # Center comparison breakdown card (x = 722, w = 636, h = 480)
    cx4, cw4 = 722, 636
    rrect(d, cx4, sy4, cw4, 480, 12, COL_CARD, COL_BORDER, 1, scaled=False)

    # Top half: Default Cyan state
    rrect(d, cx4 + 16, sy4 + 18, cw4 - 32, 186, 10, COL_TOPBAR, COL_CYAN, 1, scaled=False)
    rrect(d, cx4 + 28, sy4 + 30, 150, 26, 5, COL_CYAN, COL_CYAN, 1, scaled=False)
    d.text((cx4 + 103, sy4 + 43), "默认 · 电光青蓝", font=LEG_SM, fill=COL_BG, anchor="mm")
    d.text((cx4 + 190, sy4 + 34), "CAPS LOCK 关闭（正常打字态）", font=LEG_BODY, fill=COL_CYAN)
    d.text((cx4 + 30, sy4 + 74), "• 虹膜主色：电光青蓝 (#38CEFF / #0E8CD6) + 柔和双高光", font=LEG_BODY, fill=COL_TEXT)
    d.text((cx4 + 30, sy4 + 106), "• 互动注视：左右半手敲击时，双瞳平滑追踪注视对应方向", font=LEG_BODY, fill=COL_TEXT)
    d.text((cx4 + 30, sy4 + 138), "• 边框与进度：四角 HUD 框线与 3px 主题进度线同步冰蓝渐变", font=LEG_BODY, fill=COL_MUTED)
    d.text((cx4 + 30, sy4 + 168), "• 顶栏纯净：无 CAP 警示徽标，9 颗灯环保持当前主题流光", font=LEG_BODY, fill=COL_MUTED)

    # Middle VS divider badge
    d.line([(cx4 + 28, sy4 + 240), (cx4 + cw4 - 28, sy4 + 240)], fill=COL_BORDER, width=2)
    rrect(d, cx4 + cw4 // 2 - 122, sy4 + 222, 244, 36, 18, COL_CARD_ALT, COL_AMBER, 1, scaled=False)
    d.text((cx4 + cw4 // 2, sy4 + 240), "按下 CAPS LOCK 瞬间切换", font=LEG_H3, fill=COL_AMBER, anchor="mm")

    # Bottom half: CAPS Red Alert state
    rrect(d, cx4 + 16, sy4 + 276, cw4 - 32, 186, 10, COL_TOPBAR, COL_CORAL, 1, scaled=False)
    rrect(d, cx4 + 28, sy4 + 288, 150, 26, 5, COL_CORAL, COL_CORAL, 1, scaled=False)
    d.text((cx4 + 103, sy4 + 301), "警戒 · 绯红斜眼", font=LEG_SM, fill=COL_BG, anchor="mm")
    d.text((cx4 + 190, sy4 + 292), "CAPS LOCK 激活（防误输全大写）", font=LEG_BODY, fill=COL_CORAL)
    d.text((cx4 + 30, sy4 + 332), "• 虹膜主色：绯红警戒 (#FB3E68 / #E11D48) + 锐利压低眉角", font=LEG_BODY, fill=COL_TEXT)
    d.text((cx4 + 30, sy4 + 364), "• 瞳孔变形：自动收窄为警戒竖瞳，情绪与状态一眼即明", font=LEG_BODY, fill=COL_TEXT)
    d.text((cx4 + 30, sy4 + 396), "• 顶栏 + 舞台：顶栏点亮红底 CAP 胶囊，右下角同步弹出 CAP 框", font=LEG_BODY, fill=COL_MUTED)
    d.text((cx4 + 30, sy4 + 426), "• 灯环联动：9 灯环自动压暗底光并亮起顶部玫瑰红柔和呼吸灯", font=LEG_BODY, fill=COL_MUTED)

    # Global Footer
    d.text(
        (pad, H - 46),
        "Sofle-Dongle v1 · 2.0\" ST7789V 320×240 IPS · 所有图元、像素徽标与页面均由固件源码 (sofle_dongle_art.c / sofle_dongle_screen.c) 1:1 真实渲染",
        font=GAL_FOOT,
        fill=COL_MUTED,
    )

    out_path = FW_DIR / "dongle_ui_legend.png"
    canvas.save(out_path, optimize=True)
    print(f"SAVED: {out_path} ({canvas.width}x{canvas.height})")
    return out_path


def main() -> None:
    bridge = FirmwareArtBridge()
    build_screen_preview(bridge)
    build_vibe_preview(bridge)
    build_ui_legend(bridge)


if __name__ == "__main__":
    main()
