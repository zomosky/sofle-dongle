#!/usr/bin/env python3
"""FW 2.4 v2 Visual Design Mockup (1:1 320x240 Pixel-Accurate Preview — BEFORE firmware edits).

Every Page 1 theme stage is strictly rendered inside a 150x76 16-color indexed
pixel framebuffer (`PixelStage`) scaled 2x nearest-neighbor -> 300x152 px.
This matches LVGL 9 `LV_COLOR_FORMAT_I4` (5.7 KB RAM total, shared across all
themes!) so every single pixel shown here is 100% buildable on the real
nRF52840 + ST7789V 320x240 IPS hardware.

Panels (3 x 4 = 12 screens):
  Row 1 (Authentic 1984-1989 Apple Macintosh Classics):
    1. MAC 1984    — System 1.0 Finder desktop, 6-color Apple menu, Happy Mac, Floppy, Trash, cursor
    2. HELLO 1984  — Iconic 1984 keynote cursive `hello.` + 6-color Apple rainbow + retro desk clock
    3. TOASTERS    — 1989 Mac After Dark Flying Toasters + buttered toast screensaver
  Row 2 (Polished px=2 High-Detail Pixel Pets):
    4. BONGO v3    — Cohesive px=2 Bongo Cat at cozy midnight desk slamming glowing Sofle split
    5. LUNA v2     — Upgraded Shiba/Corgi pixel pup sprinting across dusk mountain/pine parallax
    6. WALK v2     — Cozy rooftop night skyline + crescent moon + orange tabby chasing golden fish
  Row 3 (Cool Dynamic Effects — ZERO weather radar):
    7. EYES v2     — Layered neon cyber visor eyes w/ specular catchlights, blush & gaze tracking
    8. RAINBOW EQ  — Retro 6-color Apple rainbow 16-band typing spectrum + phosphor oscilloscope
    9. MATRIX      — Full-color emerald/cyan phosphor digital rain + HEX keystroke HUD
  Row 4 (Bonus Retro Effect + Upgraded Sofle Dual-OLED Live Mirror):
   10. SYNTHWAVE   — 1984 Outrun striped sunset + mountains + scrolling neon perspective grid
   11. SOFLE MAP A — Upgraded 4-row keycap matrix + twin live mini OLED windows (OLED:EYES, BAT 1-LED)
   12. SOFLE MAP B — Same Page 2 dynamically syncing to Sofle OLED theme (OLED:MTRX, USB Rainbow)
"""

from __future__ import annotations

import math
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

# Shared Chrome / Topbar / Card Palette (matches firmware sofle_dongle_screen.c)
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
COL_ORANGE = (0xFB, 0x92, 0x3C)
COL_CORAL = (0xFB, 0x71, 0x85)
COL_PINK = (0xF4, 0x72, 0xB6)
COL_PURPLE = (0xA7, 0x8B, 0xFA)
COL_MAC_CREAM = (0xF1, 0xEC, 0xDC)

SCREEN_W, SCREEN_H = 320, 240
TOPBAR_H = 32
STAGE_W, STAGE_H = 150, 76  # 2x nearest -> 300x152 px inside 304x156 card


def load_font(size: int, *, cjk: bool = False, bold: bool = False) -> ImageFont.FreeTypeFont:
    candidates = (
        [
            "/System/Library/Fonts/STHeiti Medium.ttc",
            "/System/Library/Fonts/Hiragino Sans GB.ttc",
            "/System/Library/Fonts/Supplemental/Arial Unicode.ttf",
        ]
        if cjk
        else (
            [
                "/System/Library/Fonts/Supplemental/Arial Bold.ttf",
                "/System/Library/Fonts/SFNSMono.ttf",
            ]
            if bold
            else ["/System/Library/Fonts/Supplemental/Arial.ttf"]
        )
    )
    for path in candidates:
        if Path(path).is_file():
            return ImageFont.truetype(path, size=size)
    return ImageFont.load_default()


F10 = load_font(10, bold=True)
F11 = load_font(11, bold=True)
F12 = load_font(11, bold=True)
F14 = load_font(13, bold=True)
FCJK12 = load_font(12, cjk=True)
FCJK13 = load_font(13, cjk=True)
FCJK15 = load_font(15, cjk=True)
FCJK22 = load_font(22, cjk=True)


# Crisp 3x5 pixel bitmap font for in-stage retro Macintosh / HUD labels
FONT_3X5: dict[str, list[str]] = {
    "A": [".#.", "#.#", "###", "#.#", "#.#"],
    "B": ["##.", "#.#", "##.", "#.#", "##."],
    "C": [".##", "#..", "#..", "#..", ".##"],
    "D": ["##.", "#.#", "#.#", "#.#", "##."],
    "E": ["###", "#..", "##.", "#..", "###"],
    "F": ["###", "#..", "##.", "#..", "#.."],
    "G": [".##", "#..", "#.#", "#.#", ".##"],
    "H": ["#.#", "#.#", "###", "#.#", "#.#"],
    "I": ["###", ".#.", ".#.", ".#.", "###"],
    "J": ["..#", "..#", "..#", "#.#", ".#."],
    "K": ["#.#", "#.#", "##.", "#.#", "#.#"],
    "L": ["#..", "#..", "#..", "#..", "###"],
    "M": ["#.#", "###", "###", "#.#", "#.#"],
    "N": ["##.", "#.#", "#.#", "#.#", "#.#"],
    "O": [".#.", "#.#", "#.#", "#.#", ".#."],
    "P": ["##.", "#.#", "##.", "#..", "#.."],
    "Q": [".#.", "#.#", "#.#", "#.#", ".##"],
    "R": ["##.", "#.#", "##.", "#.#", "#.#"],
    "S": [".##", "#..", ".#.", "..#", "##."],
    "T": ["###", ".#.", ".#.", ".#.", ".#."],
    "U": ["#.#", "#.#", "#.#", "#.#", ".##"],
    "V": ["#.#", "#.#", "#.#", "#.#", ".#."],
    "W": ["#.#", "#.#", "###", "###", "#.#"],
    "X": ["#.#", "#.#", ".#.", "#.#", "#.#"],
    "Y": ["#.#", "#.#", ".#.", ".#.", ".#."],
    "Z": ["###", "..#", ".#.", "#..", "###"],
    "0": ["###", "#.#", "#.#", "#.#", "###"],
    "1": [".#.", "##.", ".#.", ".#.", "###"],
    "2": ["##.", "..#", ".#.", "#..", "###"],
    "3": ["##.", "..#", ".#.", "..#", "##."],
    "4": ["#.#", "#.#", "###", "..#", "..#"],
    "5": ["###", "#..", "##.", "..#", "##."],
    "6": [".##", "#..", "###", "#.#", "###"],
    "7": ["###", "..#", ".#.", ".#.", ".#."],
    "8": ["###", "#.#", "###", "#.#", "###"],
    "9": ["###", "#.#", "###", "..#", "##."],
    ":": ["...", ".#.", "...", ".#.", "..."],
    ".": ["...", "...", "...", "...", ".#."],
    ",": ["...", "...", "...", ".#.", "#.."],
    "!": [".#.", ".#.", ".#.", "...", ".#."],
    "-": ["...", "...", "###", "...", "..."],
    "+": ["...", ".#.", "###", ".#.", "..."],
    "/": ["..#", "..#", ".#.", "#..", "#.."],
    ">": ["#..", ".#.", "..#", ".#.", "#.."],
    "<": ["..#", ".#.", "#..", ".#.", "..#"],
    "[": ["##.", "#..", "#..", "#..", "##."],
    "]": [".##", "..#", "..#", "..#", ".##"],
    " ": ["...", "...", "...", "...", "..."],
    "x": ["...", "#.#", ".#.", "#.#", "..."],
}


class PixelStage:
    """Strict 150x76 16-color indexed framebuffer matching LVGL 9 LV_COLOR_FORMAT_I4."""

    def __init__(self, palette: list[tuple[int, int, int]], bg: int = 0) -> None:
        assert len(palette) <= 16, f"I4 palette supports at most 16 colors, got {len(palette)}"
        self.w = STAGE_W
        self.h = STAGE_H
        self.palette = palette
        self.buf = [[bg] * self.w for _ in range(self.h)]

    def pset(self, x: int, y: int, c: int) -> None:
        if 0 <= x < self.w and 0 <= y < self.h:
            self.buf[y][x] = c

    def rect(self, x: int, y: int, w: int, h: int, c: int) -> None:
        x0, y0 = max(0, x), max(0, y)
        x1, y1 = min(self.w, x + w), min(self.h, y + h)
        for yy in range(y0, y1):
            row = self.buf[yy]
            for xx in range(x0, x1):
                row[xx] = c

    def rect_outline(self, x: int, y: int, w: int, h: int, c: int) -> None:
        self.hline(x, y, w, c)
        self.hline(x, y + h - 1, w, c)
        self.vline(x, y, h, c)
        self.vline(x + w - 1, y, h, c)

    def rrect(self, x: int, y: int, w: int, h: int, c: int, r: int = 2) -> None:
        for yy in range(y, y + h):
            for xx in range(x, x + w):
                dx = max(x + r - xx, 0, xx - (x + w - 1 - r))
                dy = max(y + r - yy, 0, yy - (y + h - 1 - r))
                if dx * dx + dy * dy <= r * r:
                    self.pset(xx, yy, c)

    def hline(self, x: int, y: int, w: int, c: int) -> None:
        self.rect(x, y, w, 1, c)

    def vline(self, x: int, y: int, h: int, c: int) -> None:
        self.rect(x, y, 1, h, c)

    def line(self, x0: int, y0: int, x1: int, y1: int, c: int) -> None:
        dx = abs(x1 - x0)
        dy = -abs(y1 - y0)
        sx = 1 if x0 < x1 else -1
        sy = 1 if y0 < y1 else -1
        err = dx + dy
        while True:
            self.pset(x0, y0, c)
            if x0 == x1 and y0 == y1:
                break
            e2 = 2 * err
            if e2 >= dy:
                err += dy
                x0 += sx
            if e2 <= dx:
                err += dx
                y0 += sy

    def circle_fill(self, cx: int, cy: int, r: int, c: int) -> None:
        for dy in range(-r, r + 1):
            for dx in range(-r, r + 1):
                if dx * dx + dy * dy <= r * r:
                    self.pset(cx + dx, cy + dy, c)

    def dither_rect(self, x: int, y: int, w: int, h: int, c0: int, c1: int) -> None:
        for yy in range(max(0, y), min(self.h, y + h)):
            for xx in range(max(0, x), min(self.w, x + w)):
                self.buf[yy][xx] = c0 if ((xx + yy) & 1) == 0 else c1

    def blit(self, ox: int, oy: int, rows: list[str], cmap: dict[str, int]) -> None:
        for r, row in enumerate(rows):
            for c, ch in enumerate(row):
                idx = cmap.get(ch)
                if idx is not None:
                    self.pset(ox + c, oy + r, idx)

    def text(self, ox: int, oy: int, s: str, c: int, scale: int = 1, spacing: int = 1) -> int:
        x = ox
        for ch in s:
            glyph = FONT_3X5.get(ch) or FONT_3X5.get(ch.upper(), FONT_3X5[" "])
            for r, row in enumerate(glyph):
                for col, px in enumerate(row):
                    if px == "#":
                        self.rect(x + col * scale, oy + r * scale, scale, scale, c)
            x += (3 + spacing) * scale
        return x - ox

    def text_width(self, s: str, scale: int = 1, spacing: int = 1) -> int:
        if not s:
            return 0
        return len(s) * (3 + spacing) * scale - spacing * scale

    def to_image_2x(self) -> Image.Image:
        img = Image.new("RGB", (self.w, self.h))
        px = img.load()
        for y in range(self.h):
            row = self.buf[y]
            for x in range(self.w):
                px[x, y] = self.palette[row[x]]
        return img.resize((self.w * 2, self.h * 2), Image.Resampling.NEAREST)


def rrect(d: ImageDraw.ImageDraw, x: int, y: int, w: int, h: int, r: int, fill, outline=None, width: int = 1) -> None:
    d.rounded_rectangle([x, y, x + w - 1, y + h - 1], radius=r, fill=fill, outline=outline, width=width if outline else 0)


def text_center(d: ImageDraw.ImageDraw, x: int, y: int, w: int, h: int, txt: str, font, fill) -> None:
    bbox = d.textbbox((0, 0), txt, font=font)
    tw, th = bbox[2] - bbox[0], bbox[3] - bbox[1]
    d.text((x + (w - tw) // 2 - bbox[0], y + (h - th) // 2 - bbox[1]), txt, font=font, fill=fill)


def draw_topbar(
    d: ImageDraw.ImageDraw,
    *,
    conn_txt: str = "USB",
    conn_col=COL_CYAN,
    vibe_badge: tuple[str, tuple[int, int, int]] | None = None,
    layer_txt: str = "BASE",
) -> None:
    d.rectangle([0, 0, SCREEN_W - 1, TOPBAR_H - 1], fill=COL_TOPBAR)
    d.line([0, TOPBAR_H - 1, SCREEN_W - 1, TOPBAR_H - 1], fill=COL_BORDER, width=1)
    rrect(d, 6, 5, 52, 22, 6, conn_col, conn_col)
    text_center(d, 6, 5, 52, 22, conn_txt, F12, COL_BG)
    d.text((63, 9), "D100 L98 R96", font=F12, fill=COL_TEXT)
    if vibe_badge:
        rrect(d, 166, 5, 48, 22, 6, vibe_badge[1], vibe_badge[1])
        text_center(d, 166, 5, 48, 22, vibe_badge[0], F12, COL_BG)
    rrect(d, 262, 5, 52, 22, 6, COL_CARD_ALT, COL_BLUE)
    text_center(d, 262, 5, 52, 22, layer_txt, F12, COL_BLUE)


def compose_page1_screen(
    stage: PixelStage,
    *,
    conn_txt: str = "USB",
    conn_col=COL_CYAN,
    vibe_badge: tuple[str, tuple[int, int, int]] | None = None,
    footer_left: str,
    footer_col,
    footer_right: str,
    stage_border=COL_BORDER,
) -> Image.Image:
    im = Image.new("RGB", (SCREEN_W, SCREEN_H), COL_BG)
    d = ImageDraw.Draw(im)
    draw_topbar(d, conn_txt=conn_txt, conn_col=conn_col, vibe_badge=vibe_badge)
    oy = TOPBAR_H
    # Crisp 2px framed stage card holding exact 300x152 (150x76 @ 2x) LV_COLOR_FORMAT_I4 image!
    rrect(d, 8, oy + 6, 304, 156, 6, COL_BG, stage_border, width=2)
    im.paste(stage.to_image_2x(), (10, oy + 8))
    # Clean unified footer bar
    rrect(d, 8, oy + 168, 304, 32, 8, COL_CARD, COL_BORDER)
    d.text((18, oy + 176), footer_left, font=F14, fill=footer_col)
    bbox = d.textbbox((0, 0), footer_right, font=F14)
    tw = bbox[2] - bbox[0]
    d.text((302 - tw, oy + 176), footer_right, font=F14, fill=COL_CYAN)
    return im


# ==============================================================================
# Shared Iconic Apple / Macintosh Mini Sprites
# ==============================================================================
RAINBOW_APPLE_8X8 = [
    "....GG..",
    "...GG...",
    ".GGGGG..",
    "YYYYYYY.",
    "OOOOOO..",
    "RRRRRR..",
    "PPPPPPP.",
    ".BB.BB..",
]

HAPPY_MAC_15X16 = [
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
]

FLOPPY_14X14 = [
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
]

TRASH_12X14 = [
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
]

MAC_CURSOR_8X11 = [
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
]


# ==============================================================================
# 1. MAC 1984 — Authentic System 1.0 Finder Desktop Simulation
# ==============================================================================
def render_theme_mac_1984() -> Image.Image:
    pal = [
        (0xE9, 0xE5, 0xD5),  # 0: Warm Mac desktop light
        (0x18, 0x1A, 0x1E),  # 1: Crisp 1-bit ink black
        (0xC2, 0xBC, 0xAA),  # 2: Classic 50% dither warm gray
        (0x9A, 0x94, 0x84),  # 3: Shadow / metal gray
        (0xF8, 0xF5, 0xEB),  # 4: Pure paper white
        (0x61, 0xBB, 0x46),  # 5: Apple Rainbow Green
        (0xFD, 0xB8, 0x27),  # 6: Apple Rainbow Yellow
        (0xF5, 0x82, 0x1F),  # 7: Apple Rainbow Orange
        (0xE0, 0x3A, 0x3E),  # 8: Apple Rainbow Red
        (0x96, 0x3D, 0x97),  # 9: Apple Rainbow Purple
        (0x00, 0x9D, 0xDC),  # 10: Apple Rainbow Blue
        (0xD8, 0xE8, 0xEC),  # 11: Happy Mac CRT screen tint
        (0x0A, 0x0C, 0x10),  # 12: Outer CRT rounded mask black
    ]
    st = PixelStage(pal, bg=0)

    # Classic System 1.0 checkerboard desktop pattern
    st.dither_rect(0, 10, STAGE_W, STAGE_H - 10, 0, 2)

    # Classic white top menu bar
    st.rect(0, 0, STAGE_W, 10, 4)
    st.hline(0, 10, STAGE_W, 1)

    # Authentic System 1.0 black rounded CRT top corners!
    for cx, cy in ((0, 0), (1, 0), (2, 0), (0, 1), (1, 1), (0, 2),
                   (STAGE_W - 1, 0), (STAGE_W - 2, 0), (STAGE_W - 3, 0),
                   (STAGE_W - 1, 1), (STAGE_W - 2, 1), (STAGE_W - 1, 2)):
        st.pset(cx, cy, 12)

    # 6-color rainbow Apple logo in menu bar
    st.blit(5, 1, RAINBOW_APPLE_8X8, {"G": 5, "Y": 6, "O": 7, "R": 8, "P": 9, "B": 10})
    st.text(17, 3, "FILE  EDIT  VIEW  SPEC", 1)
    st.text(126, 3, "14:28", 1)

    # Classic Finder Window (x=6..113, y=14..70) with 1px drop shadow!
    wx, wy, ww, wh = 6, 14, 108, 56
    st.rect(wx + 2, wy + 2, ww, wh, 1)  # Drop shadow
    st.rect(wx, wy, ww, wh, 4)
    st.rect_outline(wx, wy, ww, wh, 1)

    # Striped Title Bar (y=15..23)
    for py in (wy + 2, wy + 4, wy + 6, wy + 8):
        st.hline(wx + 2, py, ww - 4, 1)
    # Close box on left
    st.rect(wx + 4, wy + 2, 7, 7, 4)
    st.rect_outline(wx + 5, wy + 3, 5, 5, 1)
    # Centered title box over pinstripes (compact so classic pinstripes shine on both sides!)
    title = "SOFLE MAC"
    tw = st.text_width(title)
    tx = wx + (ww - tw) // 2
    st.rect(tx - 3, wy + 1, tw + 6, 9, 4)
    st.text(tx, wy + 3, title, 1)
    st.hline(wx, wy + 10, ww, 1)

    # Info bar strip ("3 ITEMS   640K FREE")
    st.text(wx + 5, wy + 12, "3 ITEMS", 1)
    st.text(wx + 66, wy + 12, "640K FREE", 1)
    st.hline(wx, wy + 18, ww, 1)
    st.hline(wx, wy + 20, ww, 1)

    # Authentic right scrollbar (x=wx+ww-8..wx+ww-1)
    sbx = wx + ww - 8
    st.vline(sbx, wy + 20, wh - 20, 1)
    st.dither_rect(sbx + 1, wy + 27, 6, wh - 34, 4, 2)
    st.rect(sbx + 1, wy + 29, 6, 11, 4)
    st.rect_outline(sbx + 1, wy + 29, 6, 11, 1)
    # Top & bottom scroll arrows
    st.hline(sbx, wy + 26, 8, 1)
    st.hline(sbx, wy + wh - 7, 8, 1)
    st.pset(sbx + 4, wy + 22, 1)
    st.hline(sbx + 3, wy + 23, 3, 1)
    st.hline(sbx + 3, wy + wh - 4, 3, 1)
    st.pset(sbx + 4, wy + wh - 3, 1)

    # Window contents: Happy Mac + 3.5" Floppy + Retro NotePad WPM card
    st.blit(wx + 9, wy + 24, HAPPY_MAC_15X16, {"K": 1, "W": 0, "P": 11, "S": 3})
    st.text(wx + 6, wy + 44, "SYSTEM", 1)

    st.blit(wx + 41, wy + 25, FLOPPY_14X14, {"K": 1, "S": 3, "P": 11, "W": 4})
    st.text(wx + 38, wy + 44, "SOFLE", 1)

    # Mini retro NotePad card inside Finder (19px tall with clean margin!)
    nx, ny = wx + 66, wy + 23
    st.rect(nx, ny, 29, 19, 0)
    st.rect_outline(nx, ny, 29, 19, 1)
    st.hline(nx + 2, ny + 3, 25, 3)
    st.text(nx + 4, ny + 5, "78WPM", 1)
    st.text(nx + 4, ny + 12, "READY", 1)
    st.text(wx + 71, wy + 44, "NOTE", 1)

    # Right desktop icons: Startup Floppy & classic Trash Can
    st.blit(126, 15, FLOPPY_14X14, {"K": 1, "S": 10, "P": 4, "W": 4})
    st.rect(120, 31, 26, 7, 4)
    st.text(121, 32, "DONGLE", 1)

    st.blit(127, 47, TRASH_12X14, {"K": 1, "W": 4})
    st.rect(122, 63, 22, 7, 4)
    st.text(123, 64, "TRASH", 1)

    # Classic crisp Mac arrow cursor hovering in Finder
    st.blit(59, 47, MAC_CURSOR_8X11, {"K": 1, "W": 4})

    return compose_page1_screen(
        st,
        conn_txt="USB",
        conn_col=COL_CYAN,
        vibe_badge=("R:1", COL_BLUE),
        footer_left="MAC 1984 // FINDER",
        footer_col=COL_MAC_CREAM,
        footer_right="78 WPM",
        stage_border=(0x76, 0x72, 0x66),
    )


# ==============================================================================
# 2. HELLO 1984 — Iconic Keynote Cursive `hello.` + 6-Color Rainbow + Clock
# ==============================================================================
HELLO_CURSIVE = [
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
]


def render_theme_hello_1984() -> Image.Image:
    pal = [
        (0xF2, 0xEE, 0xE0),  # 0: Warm keynote cream CRT
        (0xE6, 0xE1, 0xD0),  # 1: Subtle horizontal CRT scanline tint
        (0x16, 0x18, 0x1E),  # 2: Deep cursive ink black
        (0x8C, 0x87, 0x78),  # 3: Vintage warm gray
        (0x61, 0xBB, 0x46),  # 4: Apple Green
        (0xFD, 0xB8, 0x27),  # 5: Apple Yellow
        (0xF5, 0x82, 0x1F),  # 6: Apple Orange
        (0xE0, 0x3A, 0x3E),  # 7: Apple Red
        (0x96, 0x3D, 0x97),  # 8: Apple Purple
        (0x00, 0x9D, 0xDC),  # 9: Apple Blue
        (0xFF, 0xFD, 0xF7),  # 10: Paper highlight
        (0xD5, 0xE6, 0xEA),  # 11: Happy Mac screen tint
        (0x0A, 0x0C, 0x10),  # 12: CRT corner mask
    ]
    st = PixelStage(pal, bg=0)
    # Subtle warm CRT scanlines every 4 rows
    for y in range(0, STAGE_H, 4):
        st.hline(0, y, STAGE_W, 1)

    # Rounded classic CRT bezel corners
    for cx, cy in ((0, 0), (1, 0), (2, 0), (0, 1), (1, 1), (0, 2),
                   (STAGE_W - 1, 0), (STAGE_W - 2, 0), (STAGE_W - 3, 0),
                   (STAGE_W - 1, 1), (STAGE_W - 2, 1), (STAGE_W - 1, 2),
                   (0, STAGE_H - 1), (1, STAGE_H - 1), (0, STAGE_H - 2),
                   (STAGE_W - 1, STAGE_H - 1), (STAGE_W - 2, STAGE_H - 1), (STAGE_W - 1, STAGE_H - 2)):
        st.pset(cx, cy, 12)

    # Top subtle vintage header
    st.blit(6, 4, RAINBOW_APPLE_8X8, {"G": 4, "Y": 5, "O": 6, "R": 7, "P": 8, "B": 9})
    st.text(18, 6, "MACINTOSH  1984", 3)
    st.text(124, 6, "14:28", 2)
    st.hline(6, 14, STAGE_W - 12, 3)

    # Iconic keynote `hello.` pixel calligraphy centered!
    hx = (STAGE_W - len(HELLO_CURSIVE[0])) // 2
    hy = 20
    st.blit(hx + 1, hy + 1, HELLO_CURSIVE, {"#": 10})
    st.blit(hx, hy, HELLO_CURSIVE, {"#": 2})

    # Iconic 6-color Apple Rainbow ribbon across lower third
    rb_y = 46
    for i, col in enumerate((4, 5, 6, 7, 8, 9)):
        st.rect(10 + i * 21, rb_y, 21, 3, col)
    st.rect(10 + 6 * 21, rb_y, 4, 3, 9)

    # Bottom row: Cute Happy Mac badge + retro typing/clock status
    st.blit(10, 54, HAPPY_MAC_15X16, {"K": 2, "W": 10, "P": 11, "S": 3})
    st.text(31, 57, "WELCOME TO MACINTOSH.", 2)
    st.text(31, 65, "SOFLE OS  //  78 WPM", 3)

    return compose_page1_screen(
        st,
        conn_txt="BT1*",
        conn_col=COL_BLUE,
        footer_left="HELLO 1984 // RETRO",
        footer_col=COL_AMBER,
        footer_right="14:28",
        stage_border=(0x76, 0x72, 0x66),
    )


# ==============================================================================
# 3. TOASTERS — 1989 Classic Mac After Dark Flying Toasters Screensaver!
# ==============================================================================
# Iconic 3D Chrome Isometric Flying Toaster (34x23, Wings UP)
TOASTER_UP = [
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
]

# Iconic 3D Chrome Isometric Flying Toaster (36x18, Wings SPREAD/DOWN)
TOASTER_DN = [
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
]

TOAST_14X14 = [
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
]


def render_theme_toasters() -> Image.Image:
    pal = [
        (0x07, 0x09, 0x10),  # 0: Deep CRT space black
        (0x16, 0x1D, 0x2E),  # 1: Diagonal motion streak
        (0x1E, 0x24, 0x33),  # 2: Dark outline
        (0xF8, 0xFA, 0xFC),  # 3: Pure white wings & chrome highlight
        (0xCB, 0xD5, 0xE1),  # 4: Light brushed chrome
        (0x94, 0xA3, 0xB8),  # 5: Mid chrome silver
        (0x64, 0x74, 0x8B),  # 6: Shaded steel
        (0x0B, 0x10, 0x1E),  # 7: Dark toast slot
        (0xB4, 0x62, 0x22),  # 8: Golden crust brown
        (0xEA, 0xB3, 0x68),  # 9: Warm toasted crumb / peeking toast
        (0xFE, 0xF0, 0x8A),  # 10: Melting butter yellow
        (0xFB, 0x71, 0x85),  # 11: Retro red-coral toaster lever knob
        (0x38, 0xBD, 0xF8),  # 12: Cyan star / label
        (0xA7, 0x8B, 0xFA),  # 13: Dim purple star
    ]
    st = PixelStage(pal, bg=0)

    # Starry retro Macintosh After Dark cosmos
    stars = [
        (10, 15, 3), (38, 22, 12), (76, 12, 10), (112, 14, 3), (140, 26, 13),
        (18, 58, 13), (68, 66, 3), (96, 68, 12), (136, 64, 10), (8, 40, 5),
        (144, 44, 3), (86, 40, 6),
    ]
    for sx, sy, sc in stars:
        st.pset(sx, sy, sc)
    for sx, sy, sc in ((42, 13, 10), (128, 13, 12), (16, 66, 3)):
        st.pset(sx, sy, sc)
        st.pset(sx - 1, sy, 6)
        st.pset(sx + 1, sy, 6)
        st.pset(sx, sy - 1, 6)
        st.pset(sx, sy + 1, 6)

    # Subtle header
    st.text(4, 3, "AFTER DARK // 1989", 5)
    st.text(112, 3, "FLAP:78", 12)

    tmap = {"K": 2, "W": 3, "L": 4, "G": 5, "S": 6, "D": 7, "T": 9, "A": 11}
    bmap = {"K": 2, "B": 8, "T": 9, "Y": 10}

    # Diagonal motion streaks behind flying items
    for lx, ly in ((72, 16), (128, 22), (56, 48), (112, 46), (26, 20)):
        st.line(lx, ly, lx + 8, ly - 5, 1)

    # Crisp diagonal formation: 3 iconic big Flying Toasters + 2 golden buttered toasts!
    st.blit(10, 18, TOAST_14X14, bmap)
    st.blit(46, 13, TOASTER_UP, tmap)
    st.blit(106, 20, TOASTER_DN, tmap)
    st.blit(18, 46, TOASTER_UP, tmap)
    st.blit(84, 47, TOAST_14X14, bmap)

    return compose_page1_screen(
        st,
        conn_txt="USB",
        conn_col=COL_CYAN,
        footer_left="FLYING TOASTERS!",
        footer_col=COL_AMBER,
        footer_right="SPEED 2.4X",
    )


# ==============================================================================
# 4. BONGO v3 — Cohesive px=2 High-Detail Cozy Desk Bongo Cat!
# ==============================================================================
BONGO_V3_CAT = [
    "........KKKK.............KKKK.................",
    ".......KWWWWK...........KWWWWK................",
    "......KWWPPWWK.........KWWPPWWK...............",
    ".....KWWPPPWWWK.......KWWWPPPWWK..............",
    ".....KWWPPPWWWWKKKKKKKWWWWPPPWWK..............",
    "....KWWWWWWWWWWWWWWWWWWWWWWWWWWWK.............",
    "....KWWWWWWWWWWWWWWWWWWWWWWWWWWWK.............",
    "...KWWWWWWWWWWWWWWWWWWWWWWWWWWWWWK............",
    "...KWWWWWWKKWWWWWWWWWWWWKKWWWWWWWK............",
    "...KWWWWWKEHKWWWWWWWWWWKEHKWWWWWWK....KKKK....",
    "...KWWWWWKEEKWWWWWWWWWWKEEKWWWWWWK...KWWWWK...",
    "..KWWWWWWWKKWWWWWWWWWWWWKKWWWWWWWWK..KWPPWWK..",
    "..KWWPPPWWWWWWWWKWWKWWWWWWWWPPPWWWK.KWWPPPWWK.",
    "..KWWPPPWWWWWWWWWKKWWWWWWWWWPPPWWWK.KWWPPPWWK.",
    "..KWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWK.KWWWWWWWK.",
    "..KSSWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWKKWWWWWWWK.",
    "..KSSWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWK..",
    "..KSSWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWK...",
    "..KSSWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWK....",
    "..KSSWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWK.....",
    "..KSSWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWSSK......",
    "..KSSSWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWSSSK......",
    "..KSSSWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWSSSK......",
    "...KSSSWWWWWWWWWWWWWWWWWWWWWWWWWWWWSSSK.......",
]

# Chubby connected slamming arm + paw growing seamlessly out of cat's left shoulder onto Left Sofle!
BONGO_V3_PAW_SLAM = [
    "........KKKKWW",
    "......KKWWWWWW",
    "....KKWWWWWWWW",
    "..KKWWWWWWWWWW",
    ".KWWWWWWWWWWWK",
    "KWWWSWWWSWWWK.",
    "KWWWWWWWWWWK..",
    ".KKKKKKKKKK...",
]

MUSIC_NOTE_7X8 = [
    "....CCC",
    "....C.C",
    "....C..",
    "....C..",
    "..CCC..",
    ".CCCC..",
    ".CCCC..",
    "..CC...",
]


def render_theme_bongo_v3() -> Image.Image:
    pal = [
        (0x10, 0x15, 0x22),  # 0: Cozy midnight room bg
        (0x18, 0x20, 0x30),  # 1: Desk surface / room wall panel
        (0x14, 0x12, 0x1C),  # 2: Crisp dark pixel outline
        (0xFC, 0xFA, 0xF2),  # 3: Pure warm cream cat fur
        (0xDD, 0xD5, 0xC4),  # 4: Soft fur shading
        (0xFB, 0x8F, 0xB2),  # 5: Rosy pink inner ears, cheeks & toe beans
        (0x12, 0x15, 0x20),  # 6: Deep glossy eyes
        (0xFF, 0xFF, 0xFF),  # 7: Eye sparkle highlight
        (0x38, 0xBD, 0xF8),  # 8: Electric cyan Sofle glow & impact
        (0x12, 0x36, 0x4E),  # 9: Cyan keycap fill
        (0xFB, 0xBF, 0x24),  # 10: Warm desk lamp amber & sparks
        (0x52, 0x43, 0x28),  # 11: Soft lamp warm glow
        (0xA7, 0x8B, 0xFA),  # 12: Purple right Sofle accent
        (0x28, 0x32, 0x46),  # 13: Keyboard case / border
        (0x34, 0xD3, 0x99),  # 14: Green music note
        (0x8B, 0x98, 0xA9),  # 15: Muted HUD label
    ]
    st = PixelStage(pal, bg=0)

    # Cozy pixel window on upper-left with starry night + crescent moon
    st.rect(6, 13, 28, 25, 2)
    st.rect(7, 14, 26, 23, 0)
    st.rect_outline(6, 13, 28, 25, 13)
    st.vline(19, 14, 23, 13)
    st.hline(7, 25, 26, 13)
    st.circle_fill(13, 19, 3, 10)
    st.circle_fill(15, 18, 3, 0)
    st.pset(26, 18, 7)
    st.pset(29, 22, 8)
    st.pset(12, 31, 7)

    # Cozy mini desk lamp on upper-right casting warm amber glow!
    st.rect(128, 13, 12, 5, 10)
    st.rect(126, 18, 16, 3, 10)
    st.dither_rect(124, 21, 20, 12, 11, 0)
    st.vline(138, 21, 27, 13)
    st.rect(133, 46, 11, 3, 13)

    # Subtle header
    st.text(4, 3, "BONGO CAT // COZY DESK", 8)
    st.text(120, 3, "TURBO!", 14)

    # Floating pixel music notes & joyful sparks
    st.blit(40, 14, MUSIC_NOTE_7X8, {"C": 8})
    st.blit(112, 15, MUSIC_NOTE_7X8, {"C": 14})
    st.rect(105, 11, 2, 2, 10)
    st.pset(102, 22, 5)
    st.pset(38, 28, 10)

    # Hero plump Bongo Cat centered cleanly between the two Sofle halves!
    st.blit(53, 24, BONGO_V3_CAT, {"K": 2, "W": 3, "S": 4, "P": 5, "E": 6, "H": 7})

    # Desk surface (y=47..75) with crisp cyan edge highlight & subtle dark desk mat
    st.rect(0, 47, STAGE_W, 29, 1)
    st.hline(0, 47, STAGE_W, 8)
    st.hline(0, 48, STAGE_W, 9)
    st.rect(12, 49, 126, 25, 0)
    st.rect_outline(12, 49, 126, 25, 13)

    # Helper: draw an EXACT mirror-symmetric 180-deg-rotated ergonomic Sofle half (facing the cat at TOP!)
    # Uses exact mirror helper `sx(x, w)` around STAGE_W=150 so Left (x=18..65) & Right (x=84..131) match 100%!
    # Anatomy rotated 180 deg (facing cat seated at TOP):
    # - TOP-INNER: 3-key curved thumb arc + circular EC11 rotary encoder (closest to cat!)
    # - BOTTOM-INNER: crisp vertical miniature OLED screen (closest to viewer!)
    # - 6x4 staggered individual keycaps flipped vertically (pinky cols highest, middle col pokes furthest down!)
    def draw_mini_sofle_half(is_left: bool, active: bool) -> None:
        edge_c = 8 if active else 12
        body_c = 9 if active else 1

        def srect(x: int, y: int, w: int, h: int, c: int) -> None:
            rx = x if is_left else (STAGE_W - x - w)
            st.rect(rx, y, w, h, c)

        def spset(x: int, y: int, c: int) -> None:
            rx = x if is_left else (STAGE_W - 1 - x)
            st.pset(rx, y, c)

        # 1. Contoured ergonomic Sofle PCB/case fill (x=18..65 for Left, exact mirror x=84..131 for Right)
        srect(18, 53, 39, 14, body_c)  # Main 6-col matrix body
        srect(30, 56, 20, 15, body_c)  # Downward middle-finger stagger protrusion (cols 2..4)
        srect(36, 50, 29, 8, body_c)   # Top-inner curved thumb wing + encoder bay (facing cat!)
        srect(56, 51, 10, 21, body_c)  # Inner encoder + vertical OLED bay

        # 2. Unbroken closed neon perimeter outline hugging every ergonomic contour step!
        srect(18, 53, 18, 1, edge_c)   # Top outer (cols 0..2)
        srect(36, 50, 1, 4, edge_c)    # Step up into thumb wing
        srect(36, 50, 29, 1, edge_c)   # Top inner thumb/encoder edge (facing cat)
        srect(65, 51, 1, 21, edge_c)   # Inner center edge
        srect(18, 53, 1, 14, edge_c)   # Outer pinky edge
        srect(18, 67, 13, 1, edge_c)   # Bottom outer pinky edge
        srect(30, 67, 1, 4, edge_c)    # Step down into middle stagger
        srect(30, 71, 20, 1, edge_c)   # Bottom middle-finger stagger edge (furthest toward viewer!)
        srect(49, 68, 1, 4, edge_c)    # Step up from middle stagger
        srect(49, 68, 8, 1, edge_c)    # Bottom under index col
        srect(56, 68, 1, 4, edge_c)    # Step down into inner OLED bay
        srect(56, 72, 10, 1, edge_c)   # Bottom OLED bay edge

        # 3. Top-inner 3-Key Curved Thumb Cluster (closest to cat!)
        for idx, (tx, ty) in enumerate(((37, 53), (43, 52), (49, 51))):
            col = 7 if (active and idx == 1) else (8 if active else 12)
            srect(tx, ty, 5, 2, col)

        # 4. 6 Staggered Columns x 4 Crisp Solid Keycaps (pinky col 0 highest -> middle col 3 lowest!)
        col_stag = (0, 0, 2, 4, 2, 1)
        for c in range(6):
            kx = 20 + c * 6
            ky0 = 55 + col_stag[c]
            for r in range(4):
                ky = ky0 + r * 3
                if active:
                    lit = (c == 3 and r <= 1) or (c == 4 and r == 0)
                    kcol = 7 if lit else 8
                else:
                    kcol = 12 if (c == 4 and r == 1) else 13
                srect(kx, ky, 4, 2, kcol)

        # 5. Top-inner Circular EC11 Rotary Encoder Knob (facing cat!)
        ecx = 61 if is_left else (STAGE_W - 1 - 61)
        st.circle_fill(ecx, 54, 3, 2)
        spset(61, 54, 8 if active else 12)
        spset(60, 53, 7 if active else 15)

        # 6. Bottom-inner Crisp Vertical Miniature OLED Screen (facing viewer!)
        srect(58, 59, 6, 11, 2)
        srect(58, 59, 6, 1, edge_c)
        srect(58, 69, 6, 1, edge_c)
        srect(58, 59, 1, 11, edge_c)
        srect(63, 59, 1, 11, edge_c)
        srect(59, 61, 4, 1, 8 if active else 12)   # Mini OLED header bar
        srect(60, 63, 2, 3, 7 if active else 8)    # Mini OLED live icon/eye
        srect(59, 67, 4, 1, 14)                    # Mini OLED WPM bar

    draw_mini_sofle_half(is_left=True, active=True)
    draw_mini_sofle_half(is_left=False, active=False)

    # Subtle wireless 2.4G RF link pulse dots in the center split gap
    for dx in (71, 75, 79):
        st.pset(dx, 61, 8 if dx == 75 else 13)

    # Chubby connected Left Paw growing seamlessly from cat's left body onto Left Sofle keys + sparks!
    st.blit(43, 45, BONGO_V3_PAW_SLAM, {"K": 2, "W": 3, "S": 4, "P": 5})
    st.line(41, 46, 37, 42, 8)
    st.line(44, 43, 42, 39, 10)
    st.line(38, 49, 34, 48, 8)

    return compose_page1_screen(
        st,
        conn_txt="USB",
        conn_col=COL_CYAN,
        vibe_badge=("R:1", COL_BLUE),
        footer_left="TURBO TYPING!!",
        footer_col=COL_GREEN,
        footer_right="86 WPM",
    )


# ==============================================================================
# 5. LUNA v2 — Upgraded Cute Shiba/Corgi Pixel Pup + Dusk Mountain Parallax
# ==============================================================================
LUNA_V2_PUP = [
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
]


def render_theme_luna_v2() -> Image.Image:
    pal = [
        (0x13, 0x16, 0x2B),  # 0: Dusk upper night indigo
        (0x21, 0x21, 0x42),  # 1: Dusk mid twilight violet
        (0x36, 0x2D, 0x52),  # 2: Horizon warm plum
        (0x1A, 0x26, 0x3D),  # 3: Distant mountain silhouette
        (0x12, 0x31, 0x35),  # 4: Pine tree dark teal
        (0x19, 0x4A, 0x3E),  # 5: Grass dark hill
        (0x34, 0xD3, 0x99),  # 6: Bright turf top edge
        (0x14, 0x13, 0x1C),  # 7: Dark pixel outline
        (0xD9, 0x8A, 0x3E),  # 8: Warm Shiba caramel coat
        (0xFA, 0xF5, 0xE8),  # 9: Fluffy cream belly/cheeks/paws
        (0xFB, 0x71, 0x85),  # 10: Fluttering coral-red scarf & pink tongue
        (0xFB, 0xBF, 0x24),  # 11: Moon & wildflowers amber
        (0xFF, 0xFF, 0xFF),  # 12: Eye sparkle & clouds
        (0x64, 0x74, 0x8B),  # 13: Fence / dust clouds
        (0x47, 0x55, 0x69),  # 14: Cloud shadow
        (0xF4, 0x72, 0xB6),  # 15: Pink pixel wildflower
    ]
    st = PixelStage(pal, bg=0)

    # Layered dusk sky bands
    st.rect(0, 22, STAGE_W, 18, 1)
    st.rect(0, 40, STAGE_W, 14, 2)

    # Crescent moon & stars
    st.circle_fill(132, 16, 6, 11)
    st.circle_fill(135, 14, 6, 0)
    for sx, sy in ((18, 14), (48, 11), (78, 18), (104, 12), (62, 26), (118, 25)):
        st.pset(sx, sy, 12)

    # Pixel clouds
    for cx, cy in ((22, 20), (88, 16)):
        st.rrect(cx, cy, 18, 5, 14, r=2)
        st.rrect(cx + 4, cy - 3, 10, 4, 13, r=2)

    # Distant jagged pixel mountain range
    peaks = [(0, 48), (22, 32), (44, 46), (68, 28), (94, 46), (118, 34), (149, 48)]
    for i in range(len(peaks) - 1):
        x0, y0 = peaks[i]
        x1, y1 = peaks[i + 1]
        for x in range(x0, x1 + 1):
            t = (x - x0) / max(1, x1 - x0)
            y = int(y0 + t * (y1 - y0))
            st.vline(x, y, 56 - y, 3)

    # Mid-ground pixel pine trees
    for px in (12, 26, 40, 108, 126, 140):
        h = 12 if (px % 4 == 0) else 9
        base_y = 54
        for row in range(h):
            w = 1 + (row * 7) // h
            st.hline(px - w // 2, base_y - h + row, w, 4)

    # Wooden parallax fence posts along grass edge
    st.hline(0, 51, STAGE_W, 13)
    for fx in range(8, STAGE_W, 18):
        st.rect(fx, 48, 2, 7, 13)

    # Rolling emerald grass horizon
    st.rect(0, 55, STAGE_W, 21, 5)
    st.hline(0, 55, STAGE_W, 6)
    st.hline(0, 56, STAGE_W, 6)
    # Speed grass dashes & cute wildflowers
    for gx, gy in ((14, 62), (44, 67), (78, 61), (114, 68), (132, 60)):
        st.rect(gx, gy, 7, 1, 4)
    for fx, fy, fc in ((22, 60, 11), (64, 68, 15), (102, 62, 11), (138, 65, 15)):
        st.pset(fx, fy, fc)
        st.pset(fx, fy + 1, 6)

    # Header
    st.text(4, 3, "LUNA // SHIBA RUN", 11)
    st.text(118, 3, "SPRINT!", 6)

    # Puffy dust clouds trailing behind sprinting Luna
    st.circle_fill(38, 52, 3, 13)
    st.circle_fill(30, 53, 2, 14)
    st.pset(24, 54, 13)

    # Hero Shiba/Corgi pixel pup! (larger, fluffier 39x19 sprite)
    st.blit(44, 37, LUNA_V2_PUP, {"K": 7, "O": 8, "W": 9, "R": 10, "P": 10, "E": 7, "H": 12})

    # Cute pixel speech bubble cleanly separated from Luna
    st.rrect(98, 25, 28, 11, 0, r=2)
    st.rect_outline(98, 25, 28, 11, 11)
    st.text(102, 28, "RUN!!", 11)
    st.pset(95, 36, 11)

    return compose_page1_screen(
        st,
        conn_txt="BT1*",
        conn_col=COL_BLUE,
        footer_left="LUNA: SPRINTING",
        footer_col=COL_AMBER,
        footer_right="68 WPM",
    )


# ==============================================================================
# 6. WALK v2 — Cozy Rooftop Night Skyline + Plump Orange Tabby & Golden Fish
# ==============================================================================
TABBY_V2 = [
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
]

FISH_V2 = [
    ".........KKKKKKK.....",
    ".......KKYYYYYYYKK...",
    "KKK...KYYYYYAAAEHYK..",
    "KYYKKKYYYYYYAAYYAAAK.",
    "KYYYYKAAAAAOAAAAAAAOK",
    "KYYKKKAAAAAOAAAAAAKK.",
    "KKK...KAAAAOAAAAKK...",
    ".......KKKKKKKKKK....",
]


def render_theme_walk_v2() -> Image.Image:
    pal = [
        (0x0B, 0x10, 0x22),  # 0: Midnight city sky
        (0x14, 0x1B, 0x33),  # 1: Horizon skyline glow
        (0x1B, 0x23, 0x3C),  # 2: City building silhouettes
        (0x28, 0x2F, 0x4A),  # 3: Rooftop parapet wall
        (0x47, 0x3A, 0x5C),  # 4: Brick highlight / ledge trim
        (0x14, 0x12, 0x1C),  # 5: Crisp dark outline
        (0xFB, 0x92, 0x3C),  # 6: Warm orange tabby fur
        (0xC2, 0x5E, 0x18),  # 7: Darker ginger tabby stripes
        (0xFA, 0xF5, 0xE8),  # 8: Cream belly, paws & highlight
        (0xFB, 0x8F, 0xB2),  # 9: Cute pink inner ears & nose
        (0xFB, 0xBF, 0x24),  # 10: Golden moon, fish & warm lit windows
        (0xFE, 0xF0, 0x8A),  # 11: Bright fish sheen & sparkles
        (0x38, 0xBD, 0xF8),  # 12: Cool cyan apartment window / star
        (0xA7, 0x8B, 0xFA),  # 13: Purple rooftop accent
        (0x34, 0xD3, 0x99),  # 14: Tiny potted cactus green
        (0xD9, 0x77, 0x46),  # 15: Terracotta pot
    ]
    st = PixelStage(pal, bg=0)
    st.rect(0, 32, STAGE_W, 26, 1)

    # Detailed cratered golden crescent moon
    st.circle_fill(128, 17, 9, 10)
    st.circle_fill(132, 14, 8, 0)
    st.pset(123, 18, 6)
    st.pset(126, 22, 6)

    # Twinkling cross stars
    for sx, sy, sc in ((20, 15, 11), (52, 12, 8), (88, 18, 12), (108, 11, 11), (36, 24, 8)):
        st.pset(sx, sy, sc)
    for sx, sy in ((68, 14), (100, 24)):
        st.pset(sx, sy, 11)
        st.pset(sx - 1, sy, 4)
        st.pset(sx + 1, sy, 4)
        st.pset(sx, sy - 1, 4)
        st.pset(sx, sy + 1, 4)

    # Silhouetted pixel city skyline with warm lit windows!
    buildings = [
        (0, 34, 18), (18, 28, 16), (34, 38, 14), (48, 25, 20),
        (68, 35, 16), (84, 30, 18), (102, 40, 15), (117, 32, 18), (135, 37, 15),
    ]
    for bx, by, bw in buildings:
        st.rect(bx, by, bw, 58 - by, 2)
        for wy in range(by + 3, 54, 5):
            for wx in range(bx + 3, bx + bw - 3, 4):
                if ((wx * 7 + wy * 13) % 5) == 0:
                    st.rect(wx, wy, 2, 2, 10 if (wx % 2 == 0) else 12)

    # Brick rooftop parapet ledge along bottom (y=58..75)
    st.rect(0, 58, STAGE_W, 18, 3)
    st.hline(0, 58, STAGE_W, 13)
    st.hline(0, 59, STAGE_W, 4)
    for row_i, by in enumerate((64, 70)):
        st.hline(0, by, STAGE_W, 1)
        off = 8 if (row_i % 2) else 0
        for bx in range(off, STAGE_W, 16):
            st.vline(bx, by - 5, 5, 1)

    # Cute tiny pixel potted cactus on far-left parapet
    st.rect(8, 52, 6, 6, 15)
    st.rect(7, 51, 8, 2, 15)
    st.rect(10, 45, 3, 6, 14)
    st.rect(8, 47, 2, 2, 14)
    st.rect(13, 48, 2, 2, 14)

    # Header
    st.text(4, 3, "ROOFTOP // NIGHT WALK", 13)

    # Plump orange tabby cat trotting right toward glowing golden fish!
    st.blit(32, 44, TABBY_V2, {"K": 5, "O": 6, "D": 7, "W": 8, "P": 9, "E": 5, "H": 8})

    # Dangling golden fish lure + string + sparkle trail!
    st.vline(104, 16, 24, 4)
    st.blit(93, 39, FISH_V2, {"K": 5, "Y": 11, "A": 10, "O": 6, "E": 5, "H": 8})
    st.rect(84, 43, 2, 2, 11)
    st.pset(79, 46, 12)
    st.pset(89, 37, 10)

    return compose_page1_screen(
        st,
        conn_txt="BT1*",
        conn_col=COL_BLUE,
        footer_left="CAT CHASING FISH!",
        footer_col=COL_ORANGE,
        footer_right="KEYS 4,821",
    )


# ==============================================================================
# 7. EYES v2 — Upgraded Layered Neon Cyber Visor Eyes + Expressions
# ==============================================================================
def render_theme_eyes_v2() -> Image.Image:
    pal = [
        (0x06, 0x0A, 0x12),  # 0: Deep cyber visor black
        (0x0B, 0x13, 0x20),  # 1: Faint CRT scanline
        (0x0E, 0x2C, 0x42),  # 2: Soft outer cyan glow halo
        (0x19, 0x7A, 0xB8),  # 3: Mid iris shadow
        (0x38, 0xBD, 0xF8),  # 4: Luminous electric cyan sclera
        (0x8C, 0xE6, 0xFF),  # 5: Bright ice-cyan top sheen
        (0xF8, 0xFA, 0xFC),  # 6: Pure white anime specular catchlight
        (0x09, 0x0E, 0x17),  # 7: Deep obsidian pupil
        (0x34, 0xD3, 0x99),  # 8: Status emerald green
        (0xFB, 0x71, 0x85),  # 9: Cute cyber pixel blush
        (0x60, 0xA5, 0xFA),  # 10: HUD bracket blue
        (0xA7, 0x8B, 0xFA),  # 11: Inner iris violet-blue highlight
    ]
    st = PixelStage(pal, bg=0)
    # Subtle horizontal CRT visor scanlines
    for y in range(0, STAGE_H, 3):
        st.hline(0, y, STAGE_W, 1)

    # Corner HUD visor brackets
    for bx, by, dx, dy in ((3, 11, 1, 1), (146, 11, -1, 1), (3, 72, 1, -1), (146, 72, -1, -1)):
        st.hline(bx if dx > 0 else bx - 6, by, 7, 10)
        st.vline(bx, by if dy > 0 else by - 6, 7, 10)

    # Header
    st.text(4, 3, "SOFLE CYBER EYES", 4)
    st.text(114, 3, "LOOK > R", 8)

    # Twin giant luminous layered cyber eyes looking right (gaze +6 px right!)
    for ex in (25, 81):
        ey = 16
        # Soft glow halo
        st.rrect(ex - 2, ey - 2, 48, 48, 2, r=11)
        # Main electric cyan eye
        st.rrect(ex, ey, 44, 44, 4, r=10)
        # Bright ice-cyan top glossy highlight crescent
        st.rrect(ex + 4, ey + 2, 36, 7, 5, r=3)
        # Deep pupil shifted right
        px, py = ex + 19, ey + 12
        st.rrect(px - 1, py - 1, 20, 24, 3, r=6)
        st.rrect(px, py, 18, 22, 7, r=5)
        # Inner glowing cyan iris accent arc + twin anime catchlights!
        st.rrect(px + 3, py + 3, 6, 7, 6, r=2)
        st.rrect(px + 11, py + 14, 4, 4, 4, r=1)
        st.pset(px + 12, py + 15, 6)
        # Sleek angled upper happy/focused brow bar
        st.hline(ex + 6, ey - 4, 32, 4)
        st.hline(ex + 8, ey - 5, 28, 2)

    # Cute pixel blush bars under outer eye corners (`///`)
    for bx in (17, 125):
        for i in range(3):
            st.line(bx + i * 3, 66, bx + i * 3 + 1, 63, 9)

    # Cute responsive curved smile between lower eyes
    st.hline(70, 65, 10, 4)
    st.pset(69, 64, 4)
    st.pset(80, 64, 4)
    st.pset(68, 63, 3)
    st.pset(81, 63, 3)

    return compose_page1_screen(
        st,
        conn_txt="USB",
        conn_col=COL_CYAN,
        footer_left="GAZE: RIGHT HALF",
        footer_col=COL_CYAN,
        footer_right="CAPS=FIERCE",
        stage_border=COL_CYAN,
    )


# ==============================================================================
# 8. RAINBOW EQ — Retro 6-Color Apple Typing Rhythm Spectrum + Oscilloscope
# ==============================================================================
def render_theme_rainbow_eq() -> Image.Image:
    pal = [
        (0x09, 0x0D, 0x14),  # 0: Deep hi-fi analyzer black
        (0x14, 0x1C, 0x28),  # 1: Subtle grid line
        (0x1E, 0x28, 0x38),  # 2: Unlit LED segment
        (0x61, 0xBB, 0x46),  # 3: Apple Green
        (0xA3, 0xE6, 0x35),  # 4: Lime Green
        (0xFD, 0xB8, 0x27),  # 5: Apple Yellow
        (0xF5, 0x82, 0x1F),  # 6: Apple Orange
        (0xE0, 0x3A, 0x3E),  # 7: Apple Red
        (0xF4, 0x72, 0xB6),  # 8: Hot Pink
        (0x96, 0x3D, 0x97),  # 9: Apple Purple
        (0x00, 0x9D, 0xDC),  # 10: Apple Blue
        (0x38, 0xBD, 0xF8),  # 11: Electric Cyan
        (0xF8, 0xFA, 0xFC),  # 12: Peak-hold white cap
        (0x34, 0xD3, 0x99),  # 13: Oscilloscope green phosphor
        (0x10, 0x36, 0x29),  # 14: Scope dark green bg
        (0x8B, 0x98, 0xA9),  # 15: Muted label
    ]
    st = PixelStage(pal, bg=0)

    # Subtle background grid
    for y in range(14, 54, 8):
        st.hline(4, y, STAGE_W - 8, 1)

    st.text(4, 3, "APPLE RAINBOW // EQ", 5)
    st.text(114, 3, "PEAK 96", 12)

    # 16 segmented LED spectrum bars sweeping the classic Apple 6-color rainbow!
    heights = [6, 9, 12, 10, 14, 15, 13, 11, 14, 12, 9, 13, 15, 11, 8, 5]
    peaks =   [8, 11, 14, 12, 16, 16, 15, 13, 16, 14, 11, 15, 16, 13, 10, 7]
    bar_cols = [3, 3, 4, 5, 5, 6, 6, 7, 7, 8, 9, 9, 10, 10, 11, 11]

    for i in range(16):
        bx = 7 + i * 9
        col = bar_cols[i]
        # 16 vertical LED bricks (each 6x2 px with 1px gap -> 48 px tall, y=54 down to y=12)
        for seg in range(14):
            sy = 51 - seg * 3
            if seg < heights[i]:
                st.rect(bx, sy, 6, 2, col)
            else:
                st.rect(bx, sy, 6, 2, 2)
        # Floating bright white peak-hold cap
        p_seg = min(13, peaks[i] - 1)
        st.rect(bx, 51 - p_seg * 3, 6, 2, 12)

    # Lower Phosphor Oscilloscope Strip (y=57..72)
    st.rect(6, 57, 138, 15, 14)
    st.rect_outline(6, 57, 138, 15, 1)
    st.hline(7, 64, 136, 1)
    prev_y = 64
    for x in range(8, 142):
        env = math.exp(-((x - 74) / 36.0) ** 2)
        wv = math.sin(x * 0.42) * 5.2 * env + math.sin(x * 0.17) * 1.4
        ny = max(59, min(70, int(64 - wv)))
        st.line(x - 1, prev_y, x, ny, 13)
        prev_y = ny

    return compose_page1_screen(
        st,
        conn_txt="USB",
        conn_col=COL_CYAN,
        footer_left="RHYTHM SPECTRUM",
        footer_col=COL_PINK,
        footer_right="78 WPM",
    )


# ==============================================================================
# 9. MATRIX — Full-Color Phosphor Digital Rain + HEX Keystroke HUD
# ==============================================================================
def render_theme_matrix() -> Image.Image:
    pal = [
        (0x05, 0x0B, 0x08),  # 0: Pitch CRT phosphor black
        (0x09, 0x1E, 0x15),  # 1: Dim trailing tail
        (0x0F, 0x45, 0x2F),  # 2: Low emerald
        (0x16, 0x7A, 0x52),  # 3: Mid emerald
        (0x22, 0xB8, 0x7B),  # 4: Bright matrix green
        (0x34, 0xD3, 0x99),  # 5: Neon emerald
        (0x99, 0xF6, 0xE4),  # 6: Cyan-mint glow
        (0xEC, 0xFD, 0xF5),  # 7: Blinding white-mint drop head
        (0x0A, 0x14, 0x12),  # 8: HUD panel fill
        (0x38, 0xBD, 0xF8),  # 9: Cyan accent
        (0xFB, 0xBF, 0x24),  # 10: Amber burst accent
    ]
    st = PixelStage(pal, bg=0)

    # 18 cascading vertical digital-rain streams
    glyph_chars = "0123456789ABCDEFZMKSOFLE"
    heads = [28, 56, 18, 66, 40, 24, 62, 14, 48, 70, 32, 58, 22, 68, 44, 16, 52, 36]
    lengths = [6, 8, 5, 9, 7, 5, 8, 4, 7, 9, 6, 8, 5, 9, 7, 5, 8, 6]

    for col_i in range(18):
        cx = 4 + col_i * 8
        head_y = heads[col_i]
        ln = lengths[col_i]
        for k in range(ln):
            gy = head_y - k * 7
            if gy < 2 or gy > STAGE_H - 6:
                continue
            if k == 0:
                c = 7
            elif k == 1:
                c = 6
            elif k == 2:
                c = 5
            elif k == 3:
                c = 4
            elif k <= 5:
                c = 3
            elif k <= 7:
                c = 2
            else:
                c = 1
            ch = glyph_chars[(col_i * 5 + k * 7) % len(glyph_chars)]
            st.text(cx, gy, ch, c)

    # Crisp dark floating HUD pill in bottom-center w/ 1px outer black halo for clean separation
    hx, hy, hw, hh = 28, 46, 94, 24
    st.rect(hx - 2, hy - 2, hw + 4, hh + 4, 0)
    st.rect(hx, hy, hw, hh, 8)
    st.rect_outline(hx, hy, hw, hh, 5)
    st.text(hx + 6, hy + 5, "MATRIX // SOFLE", 6)
    st.text(hx + 6, hy + 14, "HEX KEYS: 0x12D5", 7)

    return compose_page1_screen(
        st,
        conn_txt="BT1*",
        conn_col=COL_BLUE,
        footer_left="MATRIX CODE RAIN",
        footer_col=COL_GREEN,
        footer_right="0x12D5",
    )


# ==============================================================================
# 10. SYNTHWAVE — 1984 Outrun Striped Sunset + Neon Perspective Grid
# ==============================================================================
def render_theme_synthwave() -> Image.Image:
    pal = [
        (0x0D, 0x07, 0x20),  # 0: Deep cosmic violet sky
        (0x1B, 0x0B, 0x3A),  # 1: Mid purple sky
        (0x36, 0x10, 0x54),  # 2: Horizon magenta-plum
        (0xFE, 0xF0, 0x8A),  # 3: Sun top bright lemon
        (0xFB, 0xBF, 0x24),  # 4: Sun gold amber
        (0xFB, 0x92, 0x3C),  # 5: Sun coral orange
        (0xF4, 0x3F, 0x5E),  # 6: Sun crimson-rose
        (0xEC, 0x48, 0x99),  # 7: Hot Outrun magenta
        (0x10, 0x0A, 0x26),  # 8: Mountain dark indigo
        (0x38, 0xBD, 0xF8),  # 9: Electric cyan mountain rim & grid
        (0xC0, 0x26, 0xD3),  # 10: Neon fuchsia grid lines
        (0x16, 0x09, 0x2E),  # 11: Ground deep purple
        (0xF8, 0xFA, 0xFC),  # 12: Crisp white stars
    ]
    st = PixelStage(pal, bg=0)

    # Sky gradient bands (y=0..43)
    st.rect(0, 16, STAGE_W, 14, 1)
    st.rect(0, 30, STAGE_W, 14, 2)

    # Twinkling stars
    for sx, sy in ((12, 10), (28, 16), (46, 8), (104, 11), (124, 18), (140, 9), (20, 24), (134, 26)):
        st.pset(sx, sy, 12)
    for sx, sy in ((36, 12), (114, 14)):
        st.pset(sx, sy, 9)

    # Iconic 1984 Outrun Striped Sunset centered at (75, 34), radius 20!
    cx, cy, rad = 75, 34, 20
    for dy in range(-rad, 11):
        y = cy + dy
        if y >= 44:
            continue
        # Retro horizontal sunset slice gaps in lower half!
        if y in (32, 36, 39, 40, 42):
            continue
        if dy < -11:
            scol = 3
        elif dy < -4:
            scol = 4
        elif dy < 1:
            scol = 5
        elif dy < 6:
            scol = 6
        else:
            scol = 7
        span = int(math.sqrt(max(0, rad * rad - dy * dy)))
        st.hline(cx - span, y, span * 2 + 1, scol)

    # Jagged Outrun mountain silhouettes flanking the sunset with neon cyan rims!
    m_pts = [
        (0, 44), (14, 29), (28, 40), (42, 26), (58, 43),
        (92, 43), (108, 28), (122, 39), (136, 30), (149, 44),
    ]
    for i in range(len(m_pts) - 1):
        x0, y0 = m_pts[i]
        x1, y1 = m_pts[i + 1]
        if x0 == 58 and x1 == 92:
            continue  # Leave open canyon gap under the sunset!
        for x in range(x0, x1 + 1):
            t = (x - x0) / max(1, x1 - x0)
            y = int(y0 + t * (y1 - y0))
            st.vline(x, y, 44 - y, 8)
            st.pset(x, y, 9)

    # Neon Ground Plane + 3D Perspective Grid (y=44..75)
    st.rect(0, 44, STAGE_W, 32, 11)
    st.hline(0, 44, STAGE_W, 7)
    st.hline(0, 45, STAGE_W, 9)

    # Exponentially spaced horizontal perspective grid lines
    for hy in (48, 51, 55, 60, 66, 73):
        st.hline(0, hy, STAGE_W, 10)

    # Radiating perspective vertical lines from vanishing point (75, 44)
    for vx in (-110, -72, -40, -14, 14, 40, 72, 110):
        st.line(75, 45, 75 + vx, 75, 9 if abs(vx) <= 40 else 10)

    st.text(4, 3, "OUTRUN // 1984", 9)
    st.text(114, 3, "CRUISE", 3)

    return compose_page1_screen(
        st,
        conn_txt="USB",
        conn_col=COL_CYAN,
        footer_left="SYNTHWAVE 1984",
        footer_col=COL_PINK,
        footer_right="78 WPM",
    )


# ==============================================================================
# 11 & 12. Upgraded Page 2: SOFLE MAP w/ 4-Row Keycaps + Live Dual-OLED Mirror!
# ==============================================================================
def render_sofle_map_v2(*, oled_mode: str = "EYES", usb_mode: bool = False) -> Image.Image:
    im = Image.new("RGB", (SCREEN_W, SCREEN_H), COL_BG)
    d = ImageDraw.Draw(im)
    draw_topbar(
        d,
        conn_txt="USB" if usb_mode else "BT1*",
        conn_col=COL_CYAN if usb_mode else COL_BLUE,
        vibe_badge=("R:1", COL_BLUE) if usb_mode else None,
        layer_txt="BASE" if oled_mode == "EYES" else "NAV",
    )
    oy = TOPBAR_H

    bx, by = 8, oy + 6
    rrect(d, bx, by, 304, 116, 8, COL_CARD, COL_BORDER)
    d.text((bx + 10, by + 5), "SOFLE RGB // LIVE SPLIT + OLED", font=F11, fill=COL_CYAN)
    d.text((bx + 244, by + 5), "L0 BASE" if oled_mode == "EYES" else "L1 NAV", font=F11, fill=COL_BLUE)

    l_stag = (10, 10, 5, 1, 5, 8)
    r_stag = (8, 5, 1, 5, 10, 10)

    # Left Half: 6 staggered columns, each drawn with 4 CRISP INDIVIDUAL KEYCAPS!
    for c in range(6):
        col_hit = (c == 3) if oled_mode == "EYES" else (c == 2)
        cx = bx + 8 + c * 11
        cy = by + 22 + l_stag[c]
        for r in range(4):
            ky = cy + r * 10
            key_hit = col_hit and (r == 1)
            fill = COL_CYAN if key_hit else ((0x15, 0x30, 0x42) if col_hit else COL_TOPBAR)
            out = COL_CYAN if col_hit else COL_BLUE
            rrect(d, cx, ky, 9, 8, 2, fill, out)
    # Left 3-key Thumb Arc
    for t in range(3):
        hit = (t == 1) if oled_mode == "EYES" else False
        rrect(d, bx + 36 + t * 13, by + 72 + t * 3, 11, 7, 2, COL_CYAN if hit else COL_TOPBAR, COL_CYAN if hit else COL_BLUE)

    # Left Miniature Vertical OLED Screen (22x52 px!) LIVE-MIRRORING Sofle's active OLED theme!
    olx, oly = bx + 78, by + 23
    rrect(d, olx, oly, 22, 52, 3, (0x04, 0x08, 0x0E), COL_CYAN if oled_mode == "EYES" else COL_GREEN, width=1)
    if oled_mode == "EYES":
        d.rectangle([olx + 3, oly + 4, olx + 18, oly + 6], fill=COL_BLUE)
        rrect(d, olx + 4, oly + 14, 14, 22, 4, COL_CYAN)
        rrect(d, olx + 10, oly + 20, 6, 9, 2, COL_BG)
        d.rectangle([olx + 11, oly + 22, olx + 12, oly + 24], fill=COL_TEXT)
        d.rectangle([olx + 4, oly + 44, olx + 17, oly + 46], fill=COL_GREEN)
    else:
        # Mini Matrix Green Digital Rain mirrored inside Left OLED (bright & readable!)
        for col_i, hy in enumerate((22, 40, 29, 46)):
            mx = olx + 3 + col_i * 4
            for k in range(5):
                yy = hy - k * 5
                if oly + 4 <= yy <= oly + 46:
                    c = COL_TEXT if k == 0 else (COL_GREEN if k <= 2 else (0x1B, 0x85, 0x58))
                    d.rectangle([mx, yy, mx + 2, yy + 3], fill=c)

    # Left EC11 Encoder Knob below mini OLED
    rrect(d, bx + 82, by + 78, 14, 14, 7, COL_BG, COL_PURPLE, width=2)

    # Center RF Hub: L dot -- [Mini Mac 128K] -- R dot + OLED Theme Sync Pill!
    rrect(d, bx + 107, by + 44, 6, 6, 3, COL_GREEN)
    rrect(d, bx + 115, by + 46, 13, 2, 1, COL_BORDER)
    # Mini Macintosh 128K shell
    rrect(d, bx + 132, by + 27, 40, 42, 5, COL_MAC_CREAM, COL_CYAN if usb_mode else COL_AMBER)
    rrect(d, bx + 137, by + 32, 30, 20, 2, COL_BG, COL_CYAN if oled_mode == "EYES" else COL_GREEN)
    if oled_mode == "EYES":
        # Tiny Happy Mac smile inside Mini-Mac!
        d.rectangle([bx + 145, by + 38, bx + 147, by + 41], fill=COL_CYAN)
        d.rectangle([bx + 157, by + 38, bx + 159, by + 41], fill=COL_CYAN)
        d.line([bx + 147, by + 45, bx + 157, by + 45], fill=COL_CYAN, width=2)
    else:
        # Tiny rainbow strip + green bars
        for i, rc in enumerate((COL_GREEN, COL_AMBER, COL_CORAL, COL_PURPLE, COL_CYAN)):
            d.rectangle([bx + 141 + i * 4, by + 36, bx + 143 + i * 4, by + 46], fill=rc)
    # Single LED6 indicator (Battery: warm single amber dot; USB: mini rainbow strip!)
    if usb_mode:
        for i, rc in enumerate((COL_GREEN, COL_AMBER, COL_CORAL, COL_PURPLE, COL_CYAN)):
            d.rectangle([bx + 138 + i * 5, by + 58, bx + 141 + i * 5, by + 61], fill=rc)
    else:
        rrect(d, bx + 138, by + 57, 6, 6, 3, COL_AMBER)  # LED6 12% battery indicator!
        rrect(d, bx + 149, by + 59, 14, 2, 1, COL_BG)

    rrect(d, bx + 176, by + 46, 13, 2, 1, COL_BORDER)
    rrect(d, bx + 191, by + 44, 6, 6, 3, COL_GREEN)

    # OLED Theme Sync Pill right under Mini-Mac
    pill_col = COL_CYAN if oled_mode == "EYES" else COL_GREEN
    rrect(d, bx + 116, by + 73, 72, 16, 4, COL_CARD_ALT, pill_col)
    text_center(d, bx + 116, by + 73, 72, 16, f"OLED:{oled_mode}", F10, pill_col)

    # Right Miniature Vertical OLED Screen (22x52 px!)
    orx, ory = bx + 204, by + 23
    rrect(d, orx, ory, 22, 52, 3, (0x04, 0x08, 0x0E), pill_col, width=1)
    if oled_mode == "EYES":
        d.rectangle([orx + 3, ory + 4, orx + 18, ory + 6], fill=COL_GREEN)
        rrect(d, orx + 4, ory + 14, 14, 22, 4, COL_CYAN)
        rrect(d, orx + 10, ory + 20, 6, 9, 2, COL_BG)
        d.rectangle([orx + 11, ory + 22, orx + 12, ory + 24], fill=COL_TEXT)
        d.rectangle([orx + 4, ory + 44, orx + 17, ory + 46], fill=COL_GREEN)
    else:
        for col_i, hy in enumerate((44, 24, 38, 19)):
            mx = orx + 3 + col_i * 4
            for k in range(5):
                yy = hy - k * 5
                if ory + 4 <= yy <= ory + 46:
                    c = COL_TEXT if k == 0 else (COL_GREEN if k <= 2 else (0x1B, 0x85, 0x58))
                    d.rectangle([mx, yy, mx + 2, yy + 3], fill=c)

    # Right EC11 Encoder Knob
    rrect(d, bx + 208, by + 78, 14, 14, 7, COL_AMBER if oled_mode == "EYES" else COL_BG, COL_AMBER if oled_mode == "EYES" else COL_CYAN, width=2)

    # Right Half: 6 mirrored staggered columns w/ 4 individual keycaps each!
    for c in range(6):
        col_hit = (c == 1) if oled_mode == "EYES" else (c == 4)
        cx = bx + 230 + c * 11
        cy = by + 22 + r_stag[c]
        for r in range(4):
            ky = cy + r * 10
            key_hit = col_hit and (r == 2)
            fill = COL_GREEN if key_hit else ((0x12, 0x38, 0x2B) if col_hit else COL_TOPBAR)
            out = COL_GREEN if col_hit else COL_BLUE
            rrect(d, cx, ky, 9, 8, 2, fill, out)
    for t in range(3):
        rrect(d, bx + 230 + t * 13, by + 78 - t * 3, 11, 7, 2, COL_TOPBAR, COL_BLUE)

    # Bottom battery labels inside card
    d.text((bx + 10, by + 97), "L 98%", font=F11, fill=COL_GREEN)
    text_center(d, bx + 112, by + 95, 80, 16, "D 100%", F11, COL_CYAN)
    d.text((bx + 258, by + 97), "R 96%", font=F11, fill=COL_GREEN)

    # Middle telemetry bar
    mx, my = 8, oy + 128
    rrect(d, mx, my, 304, 35, 8, COL_CARD, COL_BORDER)
    ring_str = "RING:USB-RAINBOW" if usb_mode else "RING:BAT-1LED"
    d.text((mx + 10, my + 4), f"KB:RIPPLE  OLED:{oled_mode}[A]  {ring_str}", font=F11, fill=COL_PURPLE if not usb_mode else COL_CYAN)
    for bx_bar, pct in ((mx + 10, 98), (mx + 108, 100), (mx + 206, 96)):
        rrect(d, bx_bar, my + 22, 88, 6, 3, COL_BG)
        rrect(d, bx_bar, my + 22, int(88 * pct / 100), 6, 3, COL_GREEN)

    # Bottom Key Legend
    rrect(d, 8, oy + 168, 304, 32, 8, COL_CARD_ALT, COL_BORDER)
    text_center(d, 8, oy + 168, 304, 32, "K1:OK/ALL  K2:ESC/^C  K3:MIC/MD  K4:PG/THEME", F11, COL_TEXT)
    return im


def main() -> None:
    scale = 2
    sw, sh = SCREEN_W * scale, SCREEN_H * scale
    cols, rows = 3, 4
    pad = 24
    header_h = 74
    card_pad = 12
    label_h = 34
    gap = 18

    cell_w = sw + card_pad * 2
    cell_h = sh + card_pad * 2 + label_h
    board_w = pad * 2 + cols * cell_w + (cols - 1) * gap
    board_h = header_h + pad + rows * cell_h + (rows - 1) * gap + pad

    canvas = Image.new("RGB", (board_w, board_h), (0x08, 0x0B, 0x10))
    d = ImageDraw.Draw(canvas)

    d.text(
        (pad, 16),
        "Sofle-Dongle v1 FW 2.4 实机界面总览 — 10 套麦金塔/像素桌宠/特效主题 + Sofle 4 行键帽双 OLED 实时镜像",
        font=FCJK22,
        fill=COL_TEXT,
    )
    d.text(
        (pad, 48),
        "全部 Page 1 舞台严格按 150×76 RGB565 像素缓冲 2× 整数无抗锯齿放大至 300×152 px 生成；K4 长按切主题/锁定（默认每 30 秒自动轮播）",
        font=FCJK13,
        fill=COL_MUTED,
    )

    screens = [
        ("01 · MAC 1984 原始麦金塔 System 1.0 桌面（彩虹苹果 + Finder + 软盘/垃圾桶）", render_theme_mac_1984(), COL_MAC_CREAM),
        ("02 · HELLO 1984 发布会经典手写 hello. + 6 色苹果彩虹 + 复古桌面时钟", render_theme_hello_1984(), COL_AMBER),
        ("03 · TOASTERS 1989 经典 Mac After Dark 飞天烤面包机屏保（随 WPM 加速振翅）", render_theme_toasters(), COL_AMBER),
        ("04 · BONGO v3 再精修像素打字猫猫（统一 px=2 风格 + 书桌台灯 + Sofle 发光键盘）", render_theme_bongo_v3(), COL_CYAN),
        ("05 · LUNA v2 再精修柴犬小狗（暮色山林松树视差卷轴 + 飘扬红领巾）", render_theme_luna_v2(), COL_CYAN),
        ("06 · WALK v2 再精修星空屋顶橘猫追小鱼干（像素城市灯火天际线 + 弯月）", render_theme_walk_v2(), COL_CYAN),
        ("07 · EYES v2 再精修霓虹赛博双大眼（多层虹膜高光 + 腮红 + 左右手跟随）", render_theme_eyes_v2(), COL_PURPLE),
        ("08 · RAINBOW EQ 复古 6 色苹果彩虹打字节奏频谱仪 + 荧光示波器", render_theme_rainbow_eq(), COL_PINK),
        ("09 · MATRIX 全彩黑客帝国数字雨 + HEX 十六进制击键里程表", render_theme_matrix(), COL_GREEN),
        ("10 · SYNTHWAVE 1984 霓虹落日 + 随打字速度飞驰的 3D 透视网格", render_theme_synthwave(), COL_PINK),
        ("11 · Page 2 SOFLE MAP（4 行独立键帽 + 双 OLED 镜像 EYES + 电池单灯指示）", render_sofle_map_v2(oled_mode="EYES", usb_mode=False), COL_AMBER),
        ("12 · Page 2 SOFLE MAP 联动演示（同步切换 OLED:MATRIX + USB 彩虹环态）", render_sofle_map_v2(oled_mode="MTRX", usb_mode=True), COL_AMBER),
    ]

    for idx, (caption, scr, cap_col) in enumerate(screens):
        r = idx // cols
        c = idx % cols
        x = pad + c * (cell_w + gap)
        y = header_h + r * (cell_h + gap)

        rrect(d, x, y, cell_w, cell_h, 14, (0x13, 0x18, 0x22), COL_BORDER, width=2)
        d.text((x + card_pad, y + 10), caption, font=FCJK13, fill=cap_col)
        bx, by = x + card_pad, y + label_h + 2
        rrect(d, bx - 2, by - 2, sw + 4, sh + 4, 6, (0x04, 0x06, 0x09), (0x45, 0x52, 0x66), width=2)
        up = scr.resize((sw, sh), Image.Resampling.NEAREST)
        canvas.paste(up, (bx, by))

    out_art = Path(__file__).resolve().parents[1] / "dongle_screen_preview.png"
    canvas.save(out_art)
    print(f"MOCKUP V2 SAVED: {out_art} ({canvas.width}x{canvas.height})")

    # Also export a crisp 3x zoomed close-up of upgraded BONGO v3 (180-deg rotated Sofle facing cat!)
    bongo_scr = screens[3][1]
    cu_scale = 3
    cu_w, cu_h = SCREEN_W * cu_scale, SCREEN_H * cu_scale
    cu_canvas = Image.new("RGB", (cu_w + 48, cu_h + 104), (0x08, 0x0B, 0x10))
    cd = ImageDraw.Draw(cu_canvas)
    cd.text(
        (24, 14),
        "BONGO v3 局部放大（3× 原像素）— Sofle 分体键盘已旋转 180° 朝向猫猫",
        font=FCJK22,
        fill=COL_TEXT,
    )
    cd.text(
        (24, 46),
        "顶部内侧：3 键弧形拇指区 + EC11 旋钮朝向猫猫  |  底部内侧：迷你竖屏 OLED  |  6×4 错落键帽向下方外延（中指列最靠下）",
        font=FCJK13,
        fill=COL_CYAN,
    )
    rrect(cd, 22, 76, cu_w + 4, cu_h + 4, 8, (0x04, 0x06, 0x09), (0x45, 0x52, 0x66), width=2)
    cu_canvas.paste(bongo_scr.resize((cu_w, cu_h), Image.Resampling.NEAREST), (24, 78))
    out_cu = Path(__file__).resolve().parents[1] / "dongle_bongo_closeup.png"
    cu_canvas.save(out_cu)
    print(f"BONGO CLOSEUP SAVED: {out_cu} ({cu_canvas.width}x{cu_canvas.height})")


if __name__ == "__main__":
    main()
