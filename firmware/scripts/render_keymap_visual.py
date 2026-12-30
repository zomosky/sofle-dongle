#!/usr/bin/env python3
"""
High-DPI Physical-Layout Visual Keymap & Combo Renderer for Sofle-Dongle v1 (FW 2.5.0 / ZMK 4.1).
Uses exact Sofle RGB v2.1 CAD switch / encoder / PCB outline geometry from
sofle_shell/pcb/spec/improved_sofle_v21_spec.json, exact 68-key ZMK Studio layout from
config/boards/shields/sofle_dongle/sofle_dongle.overlay, authoritative bindings from
config/sofle_dongle.keymap, and anime-palettes `ichika-leoneed` (Grade A, 6/6 colorblind-safe).

Outputs (under sofle-dongle/firmware/):
  - keymap_dongle_controls.png  (Hero dual-mode Mini Macintosh Dongle K1-K4 + C1-C4 visual card)
  - keymap_layer0_base.png      (60-key Sofle + Dongle Control Dock)
  - keymap_layer1_func.png
  - keymap_layer2_raise.png
  - keymap_layer3_adjust.png
  - keymap_layer4_code.png
  - keymap_all_layers.png       (Complete stacked cheat-sheet poster: Dongle Hero + Layers 0-4)
"""

from __future__ import annotations

import json
import math
import os
from pathlib import Path
from fontTools.ttLib import TTFont
from PIL import Image, ImageDraw, ImageFont

OUT_DIR = Path(__file__).resolve().parent.parent
REPO_ROOT = OUT_DIR.parent

# Resolve Sofle v2.1 CAD geometry JSON (env override -> sibling sofle_shell repo)
_SPEC_CANDIDATES = [
    Path(os.environ["SOFLE_SPEC_JSON"]) if "SOFLE_SPEC_JSON" in os.environ else None,
    REPO_ROOT.parent / "sofle_shell" / "pcb" / "spec" / "improved_sofle_v21_spec.json",
    Path("/Users/zmy/design/sofle_shell/pcb/spec/improved_sofle_v21_spec.json"),
]
SPEC_JSON = next((p for p in _SPEC_CANDIDATES if p is not None and p.exists()), None)
if SPEC_JSON is None:
    raise FileNotFoundError(
        "Cannot locate improved_sofle_v21_spec.json; set SOFLE_SPEC_JSON env var."
    )

BOARD_W_MM = 143.3702
BOARD_H_MM = 111.7500

# ==============================================================================
# Palette Lock: anime-palettes `ichika-leoneed` (星乃一歌 · 电光蓝, Grade A 6/6, distinct)
# ==============================================================================
PAL = {
    "blue":    (0x3C, 0x50, 0xD7),  # #3C50D7 - Modifiers / Layer Triggers / BT Slots / CODE Mode
    "cyan":    (0x00, 0x96, 0xD8),  # #0096D8 - Navigation / macOS Shortcuts / Media / AI Mode
    "amber":   (0xD9, 0xB3, 0x0D),  # #D9B30D - Symbols / OLED & Screen / IME (⌃SPC) / Themes
    "coral":   (0xD6, 0x4F, 0x52),  # #D64F52 - Danger Long-Press (*) / CAPS LED / Soft-Off & Reboot
    "emerald": (0x31, 0xCE, 0x95),  # #31CE95 - RGB & 9-LED Ring / Primary Confirm / Encoders
    "silver":  (0xB4, 0xB7, 0xC1),  # #B4B7C1 - Standard Alpha / Digits / Neutral / Pass-through
}

# Neutrals (dark anodized hardware aesthetic matching sofle_shell & dongle previews)
BG_CANVAS   = (18, 22, 31)
BG_BOARD    = (27, 33, 46)
BG_PANEL    = (23, 28, 40)
BG_BEZEL    = (31, 38, 52)
BD_BOARD    = (64, 76, 98)
KEY_SHADOW  = (8, 10, 15)
KEY_BASE    = (36, 43, 58)
KEY_DIM     = (26, 31, 42)
TXT_PRIMARY = (242, 246, 252)
TXT_SUB     = (176, 188, 208)
TXT_GHOST   = (168, 182, 204)
TXT_MUTED   = (132, 144, 166)


def blend(c1: tuple[int, int, int], c2: tuple[int, int, int], t: float) -> tuple[int, int, int]:
    return tuple(int(round(a * (1.0 - t) + b * t)) for a, b in zip(c1, c2))


# ==============================================================================
# Cross-platform CJK + Mac Symbol font detection with strict cmap verification
# (guarantees ZERO tofu boxes across CJK, ASCII, and ⌘⌥⌃⇧←→↑↓⇄▁▃▅● symbols)
# ==============================================================================
_FONT_CACHE: dict[tuple[str, int], ImageFont.FreeTypeFont] = {}
_CMAP_CACHE: dict[str, set[int]] = {}
_FONT_PATH_MAP: dict[str, tuple[str, int]] = {}

CJK_BOLD_CANDIDATES = [
    ("/System/Library/Fonts/PingFang.ttc", 2),
    ("/System/Library/Fonts/STHeiti Medium.ttc", 0),
    ("/System/Library/Fonts/Hiragino Sans GB.ttc", 1),
    ("/usr/share/fonts/opentype/noto/NotoSansCJK-Bold.ttc", 2),
    ("/usr/share/fonts/truetype/noto/NotoSansCJK-Bold.ttc", 0),
]
CJK_REG_CANDIDATES = [
    ("/System/Library/Fonts/PingFang.ttc", 0),
    ("/System/Library/Fonts/Hiragino Sans GB.ttc", 0),
    ("/System/Library/Fonts/STHeiti Light.ttc", 0),
    ("/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc", 2),
]
MONO_CANDIDATES = [
    ("/System/Library/Fonts/Menlo.ttc", 1),
    ("/System/Library/Fonts/Menlo.ttc", 0),
    ("/System/Library/Fonts/SFNSMono.ttf", 0),
    ("/System/Library/Fonts/PingFang.ttc", 2),
]
SYM_CANDIDATES = [
    ("/System/Library/Fonts/Menlo.ttc", 1),
    ("/System/Library/Fonts/Menlo.ttc", 0),
    ("/System/Library/Fonts/Apple Symbols.ttf", 0),
]


def _resolve_font_spec(style: str) -> tuple[str, int]:
    if style in _FONT_PATH_MAP:
        return _FONT_PATH_MAP[style]
    candidates = {
        "bold": CJK_BOLD_CANDIDATES,
        "reg": CJK_REG_CANDIDATES,
        "mono": MONO_CANDIDATES,
        "sym": SYM_CANDIDATES,
    }[style]
    for path, idx in candidates:
        if Path(path).exists():
            try:
                ImageFont.truetype(path, 20, index=idx)
                tt = TTFont(path, fontNumber=idx)
                _CMAP_CACHE[style] = set(tt.getBestCmap().keys())
                tt.close()
                _FONT_PATH_MAP[style] = (path, idx)
                return path, idx
            except Exception:
                continue
    raise RuntimeError(f"No usable font found for style={style!r} — aborting to prevent tofu boxes.")


def load_font(style: str, size: int) -> ImageFont.FreeTypeFont:
    size = max(6, int(round(size)))
    key = (style, size)
    if key in _FONT_CACHE:
        return _FONT_CACHE[key]
    path, idx = _resolve_font_spec(style)
    f = ImageFont.truetype(path, size, index=idx)
    _FONT_CACHE[key] = f
    return f


def _split_runs(text: str, primary_style: str) -> list[tuple[str, str]]:
    """Split text into contiguous runs with strict zero-tofu fallback (primary -> sym -> reg)."""
    _resolve_font_spec(primary_style)
    _resolve_font_spec("sym")
    _resolve_font_spec("reg")
    prim_cmap = _CMAP_CACHE[primary_style]
    sym_cmap = _CMAP_CACHE["sym"]
    reg_cmap = _CMAP_CACHE["reg"]
    runs: list[tuple[str, str]] = []
    cur_style = None
    cur_chars: list[str] = []
    for ch in text:
        cp = ord(ch)
        if cp in prim_cmap:
            st = primary_style
        elif cp in sym_cmap:
            st = "sym"
        elif cp in reg_cmap:
            st = "reg"
        else:
            raise RuntimeError(f"Character {ch!r} (U+{cp:04X}) missing in {primary_style}, sym, and reg fonts!")
        if st != cur_style:
            if cur_chars:
                runs.append((cur_style, "".join(cur_chars)))
            cur_style = st
            cur_chars = [ch]
        else:
            cur_chars.append(ch)
    if cur_chars:
        runs.append((cur_style, "".join(cur_chars)))
    return runs


def measure_text(draw: ImageDraw.ImageDraw, text: str, style: str, size: int) -> tuple[float, float]:
    runs = _split_runs(text, style)
    total_w = 0.0
    max_h = 0.0
    for st, seg in runs:
        f = load_font(st, size)
        total_w += draw.textlength(seg, font=f)
        bb = draw.textbbox((0, 0), seg, font=f)
        max_h = max(max_h, bb[3] - bb[1])
    return total_w, max_h


def fit_font_size(draw: ImageDraw.ImageDraw, text: str, style: str, max_size: int, min_size: int, max_w: float) -> int:
    sz = max_size
    while sz > min_size:
        tw, _ = measure_text(draw, text, style, sz)
        if tw <= max_w:
            break
        sz -= 1
    return sz


def draw_text_left(draw: ImageDraw.ImageDraw, x: float, y: float, text: str,
                   style: str, size: int, fill: tuple[int, int, int]):
    cx = x
    f_ref = load_font(style, size)
    ref_bb = draw.textbbox((0, 0), "Ag中", font=f_ref)
    ref_mid = (ref_bb[1] + ref_bb[3]) / 2.0
    for st, seg in _split_runs(text, style):
        f = load_font(st, size)
        if st != style:
            bb = draw.textbbox((0, 0), seg, font=f)
            seg_mid = (bb[1] + bb[3]) / 2.0
            y_adj = y + (ref_mid - seg_mid)
        else:
            y_adj = y
        draw.text((cx, y_adj), seg, font=f, fill=fill)
        cx += draw.textlength(seg, font=f)


def draw_text_right(draw: ImageDraw.ImageDraw, right_x: float, y: float, text: str,
                    style: str, size: int, fill: tuple[int, int, int]):
    tw, _ = measure_text(draw, text, style, size)
    draw_text_left(draw, right_x - tw, y, text, style, size, fill)


def draw_centered_text(draw: ImageDraw.ImageDraw, cx: float, cy: float, text: str,
                       style: str, size: int, fill: tuple[int, int, int]):
    runs = _split_runs(text, style)
    total_w = sum(draw.textlength(seg, font=load_font(st, size)) for st, seg in runs)
    f_ref = load_font(style, size)
    ref_bb = draw.textbbox((0, 0), "Ag中", font=f_ref)
    ref_h = ref_bb[3] - ref_bb[1]
    base_y = cy - ref_h / 2 - ref_bb[1]
    x = cx - total_w / 2
    for st, seg in runs:
        f = load_font(st, size)
        bb = draw.textbbox((0, 0), seg, font=f)
        seg_y = cy - (bb[3] - bb[1]) / 2 - bb[1] if len(runs) == 1 else base_y
        draw.text((x, seg_y), seg, font=f, fill=fill)
        x += draw.textlength(seg, font=f)


def draw_pill(draw: ImageDraw.ImageDraw, x0: float, y0: float, x1: float, y1: float,
              text: str, bg: tuple[int, int, int], fg: tuple[int, int, int],
              style: str = "bold", size: int = 12, radius: float = 6,
              outline: tuple[int, int, int] | None = None, width: int = 0):
    draw.rounded_rectangle([x0, y0, x1, y1], radius=radius, fill=(*bg, 255),
                           outline=(*outline, 255) if outline else None, width=width)
    draw_centered_text(draw, (x0 + x1) / 2, (y0 + y1) / 2, text, style, size, fg)


def dark_text_on(cat: str) -> tuple[int, int, int]:
    return (16, 20, 28) if cat in ("amber", "emerald", "silver") else (255, 255, 255)


# ==============================================================================
# Physical Switch Reference Grid (verified against improved_sofle_v21_spec.json)
# ==============================================================================
LEFT_GRID = [
    ["SW6",  "SW5",  "SW4",  "SW3",  "SW2",  "SW1"],   # Row 0: ESC 1 2 3 4 5
    ["SW12", "SW11", "SW10", "SW9",  "SW8",  "SW7"],   # Row 1: TAB Q W E R T
    ["SW18", "SW17", "SW16", "SW15", "SW14", "SW13"],  # Row 2: CAPS A S D F G
    ["SW24", "SW23", "SW22", "SW21", "SW20", "SW19"],  # Row 3: SHFT Z X C V B
    ["SW30", "SW29", "SW28", "SW27", "SW26"],          # Row 4: CTL OPT CMD FUNC SPC
]

RIGHT_GRID = [
    ["SW1",  "SW2",  "SW3",  "SW4",  "SW5",  "SW6"],   # Row 0: 6 7 8 9 0 BSPC
    ["SW7",  "SW8",  "SW9",  "SW10", "SW11", "SW12"],  # Row 1: Y U I O P \
    ["SW13", "SW14", "SW15", "SW16", "SW17", "SW18"],  # Row 2: H J K L ; '
    ["SW19", "SW20", "SW21", "SW22", "SW23", "SW24"],  # Row 3: N M , . / RET
    ["SW26", "SW27", "SW28", "SW29", "SW30"],          # Row 4: RET RAISE CMD OPT SHFT
]

BASE_HINTS_L = {
    "SW6": "ESC", "SW5": "1", "SW4": "2", "SW3": "3", "SW2": "4", "SW1": "5",
    "SW12": "TAB", "SW11": "Q", "SW10": "W", "SW9": "E", "SW8": "R", "SW7": "T",
    "SW18": "CAPS", "SW17": "A", "SW16": "S", "SW15": "D", "SW14": "F", "SW13": "G",
    "SW24": "SHFT", "SW23": "Z", "SW22": "X", "SW21": "C", "SW20": "V", "SW19": "B",
    "SW30": "CTL", "SW29": "OPT", "SW28": "CMD", "SW27": "FUNC", "SW26": "SPC",
}
BASE_HINTS_R = {
    "SW1": "6", "SW2": "7", "SW3": "8", "SW4": "9", "SW5": "0", "SW6": "BSPC",
    "SW7": "Y", "SW8": "U", "SW9": "I", "SW10": "O", "SW11": "P", "SW12": "\\",
    "SW13": "H", "SW14": "J", "SW15": "K", "SW16": "L", "SW17": ";", "SW18": "'",
    "SW19": "N", "SW20": "M", "SW21": ",", "SW22": ".", "SW23": "/", "SW24": "RET",
    "SW26": "RET", "SW27": "RAIS", "SW28": "CMD", "SW29": "OPT", "SW30": "SHFT",
}


def K(main: str, sub: str = "", cat: str = "silver", badge: str = "", held: bool = False) -> dict:
    return {"main": main, "sub": sub, "cat": cat, "badge": badge, "held": held}


def trans_grid(side_grid: list[list[str]], hints: dict[str, str]) -> list[list[dict]]:
    """Build 60-key &trans pass-through rows for Layer 4 (CODE)."""
    rows = []
    for row in side_grid:
        out_row = []
        for ref in row:
            h = hints[ref]
            if h in ("FUNC", "RAIS"):
                out_row.append(K("↓", f"照常{h}", "trans_hi"))
            else:
                out_row.append(K("↓", "透传", "trans"))
        rows.append(out_row)
    return rows


# ==============================================================================
# Authoritative Dongle Dual-Mode Definitions (1:1 with config/sofle_dongle.keymap)
# ==============================================================================
DONGLE_MODES = {
    "base": {
        "pill": "BASE · L0",
        "accent": "emerald",
        "header_title": "正常桌面模式（默认开机）",
        "header_badge": "单键常用控 + 双键安全组合",
        "screen_layer": "BASE",
        "screen_title": "DASH / 22 套全彩高清主题",
        "screen_sub": "WPM 78 · 360° 9 灯环联动",
        "hud_row1": ["K1 RT/TH", "K2 OL/AU", "K3 RG/RB", "K4 PG/CD"],
        "hud_row2": ["2+3 OUT", "2+4 SLP", "3+4 SOF", "1+4 RST"],
        "spec_title": "2.0\" ST7789V 彩屏 · 正常桌面控制",
        "spec_lines": [
            "• 机身布局：左侧 K2/K3 上微动 + K4 主微动，右侧 K1 软驱矮轴",
            "• 防误触设计：高频控制放单键，休眠/软关机/重启放双键组合",
            "• 进入 Coding：长按下方 K4 (450 ms) 无缝切入 Layer 4 看板娘",
            "• Studio 同步：pos 60..67 全改键，彩屏等比键位与剪影图元即时刷新",
        ],
        "keys": {
            "K1": {
                "pos": "pos 60", "label": "K1 · 软驱 Choc 矮轴", "cat": "emerald",
                "tap": "RET 回车", "tap_sub": "机械回车手感 · 与 CODE 统一",
                "hold": "切彩屏主题", "hold_ms": "320ms", "hold_sub": "循环 22 套高清舞台 (THM+)",
                "hold_cat": "amber",
            },
            "K2": {
                "pos": "pos 61", "label": "K2 · 上左微动", "cat": "amber",
                "tap": "切双屏 OLED", "hold": "轮播 RAND/SEQ/LOCK", "hold_ms": "320ms",
                "hold_cat": "cyan",
            },
            "K3": {
                "pos": "pos 62", "label": "K3 · 上右微动", "cat": "emerald",
                "tap": "切 9 灯环效", "hold": "开关键盘 RGB", "hold_ms": "320ms",
                "hold_cat": "emerald",
            },
            "K4": {
                "pos": "pos 63", "label": "K4 · 下方长条主微动 (1.7u)", "cat": "blue",
                "tap": "切彩屏页 (PAGE+)", "hold": "进入 Vibe Coding (L4)", "hold_ms": "450ms",
                "hold_cat": "blue", "glow_hold": True,
            },
        },
        "combos": [
            {"id": "C1", "pair": "2+3", "mask": (0, 1, 1, 0), "pos": "pos 64", "cat": "blue",
             "main": "切 USB / BLE", "sub": "主机输出通道切换", "hud_short": "OUT"},
            {"id": "C2", "pair": "2+4", "mask": (0, 1, 0, 1), "pos": "pos 65", "cat": "cyan",
             "main": "立即休眠熄屏", "sub": "电池息屏 / USB 进屏保", "hud_short": "SLP"},
            {"id": "C3", "pair": "3+4", "mask": (0, 0, 1, 1), "pos": "pos 66", "cat": "coral",
             "main": "键盘双半软关机", "sub": "3×重发广播关 L/R · Dongle 常驻", "hud_short": "SOF"},
            {"id": "C4", "pair": "1+4", "mask": (1, 0, 0, 1), "pos": "pos 67", "cat": "coral",
             "main": "Dongle 软重启", "sub": "落盘 NVS + 热复位接收器", "hud_short": "RST"},
        ],
    },
    "code": {
        "pill": "CODE · L4",
        "accent": "blue",
        "header_title": "Vibe Coding 看板娘模式",
        "header_badge": "60 键默认 &trans 透传打字",
        "screen_layer": "CODE",
        "screen_title": "AI 看板娘 · 5 角色 × 10 表情",
        "screen_sub": "Gemini / Codex / Claude / Grok / DeepSeek",
        "hud_row1": ["K1 OK/AL", "K2 ES/^C", "K3 MC/MD", "K4 FC/EX"],
        "hud_row2": ["2+3 AI+", "2+4 AI-", "3+4 ⌘⇧P", "1+4 PG+"],
        "spec_title": "专属 Vibe Coding 显示器 · 全程免离手",
        "spec_lines": [
            "• 零打断敲代码：60 键默认 &trans，FUNC / RAISE / ADJUST 照常可用",
            "• 5×10 真实表情：Gemini / Codex白龙 / Claude / Grok / DeepSeek鲸鱼娘",
            "• 单手审批听写：K1 确认/全接受 · K2 取消/^C · K3 语音/⇧TAB",
            "• 退出回正常：长按 K4 (450 ms) 即刻退出 L4 并恢复正常模式",
        ],
        "keys": {
            "K1": {
                "pos": "pos 60", "label": "K1 · 软驱 Choc 矮轴", "cat": "emerald",
                "tap": "OK 确认 (RET)", "tap_sub": "一键批准 / 接受建议",
                "hold": "ALL 全部接受", "hold_ms": "320ms", "hold_sub": "发送 ⌘RET 批量确认",
                "hold_cat": "emerald",
            },
            "K2": {
                "pos": "pos 61", "label": "K2 · 上左微动", "cat": "coral",
                "tap": "取消 (ESC)", "hold": "强制中断 (^C)", "hold_ms": "320ms",
                "hold_cat": "coral",
            },
            "K3": {
                "pos": "pos 62", "label": "K3 · 上右微动", "cat": "cyan",
                "tap": "语音听写 (MIC)", "hold": "切 AI 模式 (⇧TAB)", "hold_ms": "320ms",
                "hold_cat": "cyan",
            },
            "K4": {
                "pos": "pos 63", "label": "K4 · 下方长条主微动 (1.7u)", "cat": "blue",
                "tap": "聚焦等待 AI (FOCUS)", "hold": "退出 Coding 回 BASE", "hold_ms": "450ms",
                "hold_cat": "coral", "glow_hold": True,
            },
        },
        "combos": [
            {"id": "C1", "pair": "2+3", "mask": (0, 1, 1, 0), "pos": "pos 64", "cat": "emerald",
             "main": "下一位看板娘", "sub": "Gemini/Codex/Claude/Grok/DeepSeek", "hud_short": "AI+"},
            {"id": "C2", "pair": "2+4", "mask": (0, 1, 0, 1), "pos": "pos 65", "cat": "cyan",
             "main": "上一位看板娘", "sub": "逆序切换 AI 看板娘", "hud_short": "AI-"},
            {"id": "C3", "pair": "3+4", "mask": (0, 0, 1, 1), "pos": "pos 66", "cat": "amber",
             "main": "命令面板 ⌘⇧P", "sub": "IDE / 编辑器快捷指令", "hud_short": "⌘⇧P"},
            {"id": "C4", "pair": "1+4", "mask": (1, 0, 0, 1), "pos": "pos 67", "cat": "blue",
             "main": "巡检切彩屏页", "sub": "Coding 中查看仪表盘/主题", "hud_short": "PG+"},
        ],
    },
}


# ==============================================================================
# Exact 5-Layer Definitions (1:1 synced with firmware/config/sofle_dongle.keymap)
# ==============================================================================
LAYERS = [
    {
        "id": 0,
        "slug": "keymap_layer0_base.png",
        "pill": "BASE",
        "accent": "emerald",
        "title": "Layer 0 · BASE 主打字层 + Dongle 正常控制（1 拖 2 默认层）",
        "subtitle": "日常输入层 · 左小指 CAPS 与右 ' 键带独立大小写对称指示灯 · 双旋钮控音量/翻页及左右 OLED · 下方 Dongle 单键日常控 + 双键安全组合",
        "enc_left":  ("左旋钮 (EC11)", "旋转：音量 +/-", "按压：切左屏 OLED"),
        "enc_right": ("右旋钮 (EC11)", "旋转：翻页 PgUp/Dn", "按压：切右屏 OLED"),
        "left": [
            [K("ESC", "", "coral"), K("1", "!", "silver"), K("2", "@", "silver"), K("3", "#", "silver"), K("4", "$", "silver"), K("5", "%", "silver")],
            [K("TAB", "", "blue"), K("Q"), K("W"), K("E"), K("R"), K("T")],
            [K("CAPS", "指示灯", "coral", badge="LED"), K("A"), K("S"), K("D"), K("F"), K("G")],
            [K("SHIFT", "", "blue"), K("Z"), K("X"), K("C"), K("V"), K("B")],
            [K("CTRL", "⌃", "blue"), K("OPT", "⌥", "blue"), K("CMD", "⌘", "blue"), K("FUNC", "按住切L1", "cyan"), K("SPACE", "空格", "emerald")],
        ],
        "right": [
            [K("6", "^", "silver"), K("7", "&", "silver"), K("8", "*", "silver"), K("9", "(", "silver"), K("0", ")", "silver"), K("BSPC", "退格", "coral")],
            [K("Y"), K("U"), K("I"), K("O"), K("P"), K("\\", "|", "amber")],
            [K("H"), K("J"), K("K"), K("L"), K(";", ":", "amber"), K("'", "CAPS灯", "amber", badge="LED")],
            [K("N"), K("M"), K(",", "<", "amber"), K(".", ">", "amber"), K("/", "?", "amber"), K("RET", "回车", "emerald")],
            [K("RET", "回车", "emerald"), K("RAISE", "按住切L2", "cyan"), K("CMD", "⌘", "blue"), K("OPT", "⌥", "blue"), K("SHIFT", "", "blue")],
        ],
        "dongle": {
            "mode_title": "Dongle · BASE 正常模式",
            "mode_sub": "高频控放单键 (320ms) · 危险控放组合 (75ms)",
            "mode_tip": "长按 K4 450 ms 进入 Layer 4 Vibe Coding 模式",
            "highlight": False,
            "keys": {
                "K1": {"split": True, "pos": "pos 60", "cat": "emerald", "tap": "RET 回车", "hold": "切彩屏主题", "hold_ms": "320ms", "hold_cat": "amber"},
                "K2": {"split": True, "pos": "pos 61", "cat": "amber",   "tap": "切双屏 OLED", "hold": "自动轮播", "hold_ms": "320ms", "hold_cat": "cyan"},
                "K3": {"split": True, "pos": "pos 62", "cat": "emerald", "tap": "切 9 灯环效", "hold": "开关 RGB", "hold_ms": "320ms", "hold_cat": "emerald"},
                "K4": {"split": True, "pos": "pos 63", "cat": "blue",    "tap": "切彩屏页 (PAGE+)", "hold": "进入 Coding 模式 (L4)", "hold_ms": "450ms", "hold_cat": "blue"},
            },
            "combos": [
                {"id": "C1", "pair": "2+3", "pos": "pos 64", "cat": "blue",  "main": "切 USB / BLE", "sub": "VIBE_OUT_TOG"},
                {"id": "C2", "pair": "2+4", "pos": "pos 65", "cat": "cyan",  "main": "立即休眠熄屏", "sub": "VIBE_SLEEP_NOW"},
                {"id": "C3", "pair": "3+4", "pos": "pos 66", "cat": "coral", "main": "左右键盘软关机", "sub": "VIBE_SOFT_OFF_HALVES"},
                {"id": "C4", "pair": "1+4", "pos": "pos 67", "cat": "coral", "main": "Dongle 软重启", "sub": "VIBE_DONGLE_RESET"},
            ],
        },
        "notes": "提示：FUNC(L1) / RAISE(L2) / FUNC+RAISE(L3 ADJUST) · 长按 Dongle K4 450ms 进/出 L4(CODE) · BASE 层含 9 组 7 秒全彩/OLED 联动彩蛋组合键",
    },
    {
        "id": 1,
        "slug": "keymap_layer1_func.png",
        "pill": "FUNC",
        "accent": "cyan",
        "title": "Layer 1 · FUNC 功能与编程符号层（按住左拇指 FUNC 激活）",
        "subtitle": "完整 F1–F12 + ESDF 左手方向键 + 编程全套括号/运算符 + TAB 位 ⌃SPC 切输入法 · Dongle 四键覆写为 ⌘RET / ^C / ⌘SPC / 上一彩屏页",
        "enc_left":  ("左旋钮 (FUNC)", "旋转：屏幕亮度 +/-", "按压：播放 / 暂停"),
        "enc_right": ("右旋钮 (FUNC)", "旋转：切歌 下一/上一", "按压：OLED 上一页"),
        "left": [
            [K("`", "反引号", "amber"), K("F1", "", "cyan"), K("F2", "", "cyan"), K("F3", "", "cyan"), K("F4", "", "cyan"), K("F5", "", "cyan")],
            [K("⌃SPC", "中英切换", "amber", badge="IME"), K("F11", "", "cyan"), K("F12", "", "cyan"), K("↑", "上", "cyan"), K("PGUP", "上翻", "cyan"), K("-", "减号", "amber")],
            [K("~", "波浪号", "amber"), K("HOME", "行首", "cyan"), K("←", "左", "cyan"), K("↓", "下", "cyan"), K("→", "右", "cyan"), K("_", "下划线", "amber")],
            [K("RET", "回车", "emerald"), K("END", "行尾", "cyan"), K("PGDN", "下翻", "cyan"), K("[", "左方括号", "amber"), K("{", "左花括号", "amber"), K("[", "左方括号", "amber")],
            [K("CTRL", "⌃", "blue"), K("OPT", "⌥", "blue"), K("CMD", "⌘", "blue"), K("FUNC", "按住中", "blue", held=True), K("RET", "回车", "emerald")],
        ],
        "right": [
            [K("F6", "", "cyan"), K("F7", "", "cyan"), K("F8", "", "cyan"), K("F9", "", "cyan"), K("F10", "", "cyan"), K("DEL", "前删", "coral")],
            [K("+", "加号", "amber"), K("+", "加号", "amber"), K("[", "左方括号", "amber"), K("{", "左花括号", "amber"), K("}", "右花括号", "amber"), K("]", "右方括号", "amber")],
            [K("=", "等号", "amber"), K("=", "等号", "amber"), K("(", "左圆括号", "amber"), K(")", "右圆括号", "amber"), K(":", "冒号", "amber"), K("|", "竖线", "amber")],
            [K("]", "右方括号", "amber"), K("}", "右花括号", "amber"), K("<", "小于", "amber"), K(">", "大于", "amber"), K("?", "问号", "amber"), K("~", "波浪号", "amber")],
            [K("SPACE", "空格", "emerald"), K("↓", "透传", "silver"), K("CMD", "⌘", "blue"), K("OPT", "⌥", "blue"), K("SHIFT", "", "blue")],
        ],
        "dongle": {
            "mode_title": "Dongle · FUNC 快捷覆写",
            "mode_sub": "按住左拇指 FUNC 时生效（单按直出）",
            "mode_tip": "4 组虚拟组合槽 C1–C4 保持 &trans 透传",
            "highlight": False,
            "keys": {
                "K1": {"split": False, "pos": "pos 60", "cat": "emerald", "main": "⌘RET", "sub": "提交 / 全部接受"},
                "K2": {"split": False, "pos": "pos 61", "cat": "coral",   "main": "^C", "sub": "强制中断 (Ctrl+C)"},
                "K3": {"split": False, "pos": "pos 62", "cat": "cyan",    "main": "⌘SPC", "sub": "Spotlight 聚焦搜索"},
                "K4": {"split": False, "pos": "pos 63", "cat": "amber",   "main": "上一彩屏页 (PG-)", "sub": "VIBE_PAGE_PREV"},
            },
            "combos": [
                {"id": "C1", "pair": "2+3", "pos": "pos 64", "cat": "trans", "main": "↓ 透传 (&trans)", "sub": "继承 BASE 切USB/BLE 或 CODE AI+"},
                {"id": "C2", "pair": "2+4", "pos": "pos 65", "cat": "trans", "main": "↓ 透传 (&trans)", "sub": "继承 BASE 休眠 或 CODE AI-"},
                {"id": "C3", "pair": "3+4", "pos": "pos 66", "cat": "trans", "main": "↓ 透传 (&trans)", "sub": "继承 BASE 软关机 或 CODE ⌘⇧P"},
                {"id": "C4", "pair": "1+4", "pos": "pos 67", "cat": "trans", "main": "↓ 透传 (&trans)", "sub": "继承 BASE 重启 或 CODE 巡检切页"},
            ],
        },
        "notes": "左上角小字为原物理键帽位 · FUNC + TAB = ⌃SPC 切换 macOS 中英文 · 对称中区：T/Y = -/+，G/H = _/=，V/B/N/M = { [ ] } · 组合槽 C1–C4 透传",
    },
    {
        "id": 2,
        "slug": "keymap_layer2_raise.png",
        "pill": "RAIS",
        "accent": "amber",
        "title": "Layer 2 · RAISE 导航与 macOS 效率层（按住右拇指 RAISE 激活）",
        "subtitle": "双手方向键 (ESDF + IJKL) + 单手编辑 (⌘A/Z/X/C/V) + macOS 截图/Spotlight/切桌面/锁屏 · Dongle 四键覆写为 PLAY / MUTE / ⌘⇧4 / USB-BLE",
        "enc_left":  ("左旋钮 (RAISE)", "旋转：音量 +/-", "按压：一键静音"),
        "enc_right": ("右旋钮 (RAISE)", "旋转：光标 右/左", "按压：透传切右屏"),
        "left": [
            [K("`", "反引号", "amber"), K("⌘⇧3", "全屏截图", "cyan"), K("⌘⇧4", "选区截图", "cyan"), K("⌘⇧5", "录屏工具", "cyan"), K("⌘SPC", "聚焦搜索", "cyan"), K("⌘`", "同应用切窗", "cyan")],
            [K("⌃SPC", "中英切换", "amber", badge="IME"), K("⌘TAB", "切应用", "cyan"), K("⌘←", "Mac行首", "cyan"), K("↑", "上", "cyan"), K("⌘→", "Mac行尾", "cyan"), K("DEL", "前删", "coral")],
            [K("⌃SPC", "中英切换", "amber", badge="IME"), K("⌘A", "全选", "emerald"), K("←", "左", "cyan"), K("↓", "下", "cyan"), K("→", "右", "cyan"), K("BSPC", "退格", "coral")],
            [K("SHIFT", "", "blue"), K("⌘Z", "撤销", "emerald"), K("⌘X", "剪切", "emerald"), K("⌘C", "复制", "emerald"), K("⌘V", "粘贴", "emerald"), K("⌘⇧Z", "重做", "emerald")],
            [K("CTRL", "⌃", "blue"), K("OPT", "⌥", "blue"), K("CMD", "⌘", "blue"), K("↓", "透传", "silver"), K("RET", "回车", "emerald")],
        ],
        "right": [
            [K("⌃←", "左桌面", "cyan"), K("⌃↑", "调度中心", "cyan"), K("⌃→", "右桌面", "cyan"), K("F9", "", "cyan"), K("F10", "", "cyan"), K("DEL", "前删", "coral")],
            [K("PGUP", "上翻", "cyan"), K("HOME", "行首", "cyan"), K("↑", "上", "cyan"), K("END", "行尾", "cyan"), K("BSPC", "退格", "coral"), K("\\", "", "amber")],
            [K("PGDN", "下翻", "cyan"), K("←", "左", "cyan"), K("↓", "下", "cyan"), K("→", "右", "cyan"), K("DEL", "前删", "coral"), K("MENU", "右键菜单", "cyan")],
            [K("BRI-", "暗", "cyan"), K("BRI+", "亮", "cyan"), K("PREV", "上一曲", "cyan"), K("PLAY", "播放/停", "cyan"), K("NEXT", "下一曲", "cyan"), K("⌃⌘Q", "一键锁屏", "coral")],
            [K("SPACE", "空格", "emerald"), K("RAISE", "按住中", "blue", held=True), K("CMD", "⌘", "blue"), K("OPT", "⌥", "blue"), K("SHIFT", "", "blue")],
        ],
        "dongle": {
            "mode_title": "Dongle · RAISE 媒体截图",
            "mode_sub": "按住右拇指 RAISE 时生效（单按直出）",
            "mode_tip": "4 组虚拟组合槽 C1–C4 保持 &trans 透传",
            "highlight": False,
            "keys": {
                "K1": {"split": False, "pos": "pos 60", "cat": "emerald", "main": "PLAY", "sub": "播放 / 暂停 (C_PP)"},
                "K2": {"split": False, "pos": "pos 61", "cat": "coral",   "main": "MUTE", "sub": "一键静音 (C_MUTE)"},
                "K3": {"split": False, "pos": "pos 62", "cat": "cyan",    "main": "⌘⇧4", "sub": "macOS 选区截图"},
                "K4": {"split": False, "pos": "pos 63", "cat": "blue",    "main": "切 USB / BLE", "sub": "VIBE_OUT_TOG"},
            },
            "combos": [
                {"id": "C1", "pair": "2+3", "pos": "pos 64", "cat": "trans", "main": "↓ 透传 (&trans)", "sub": "继承 BASE 切USB/BLE 或 CODE AI+"},
                {"id": "C2", "pair": "2+4", "pos": "pos 65", "cat": "trans", "main": "↓ 透传 (&trans)", "sub": "继承 BASE 休眠 或 CODE AI-"},
                {"id": "C3", "pair": "3+4", "pos": "pos 66", "cat": "trans", "main": "↓ 透传 (&trans)", "sub": "继承 BASE 软关机 或 CODE ⌘⇧P"},
                {"id": "C4", "pair": "1+4", "pos": "pos 67", "cat": "trans", "main": "↓ 透传 (&trans)", "sub": "继承 BASE 重启 或 CODE 巡检切页"},
            ],
        },
        "notes": "RAISE + TAB / CAPS 均可发送 ⌃SPC 切换 macOS 中英文拼音 · 右小指 RET 位 (⌃⌘Q) 一键锁屏 · 左手下排 ⌘Z/X/C/V/⌘⇧Z 单手编辑无需离开鼠标",
    },
    {
        "id": 3,
        "slug": "keymap_layer3_adjust.png",
        "pill": "ADJ",
        "accent": "coral",
        "title": "Layer 3 · ADJUST 三端硬件控制台（同时按住 FUNC + RAISE 激活）",
        "subtitle": "蓝牙 5 槽（短切/长清）· OS 标签 (9) · 键盘 RGB 与 20 页 OLED · Dongle 9 灯环细调 · 双半齐刷 (C) / 三端可靠刷机重启与 3× 重发软关机 (\\|/K4)",
        "enc_left":  ("左旋钮 (ADJ)", "旋转：RGB 亮度 +/-", "按压：RGB 开关"),
        "enc_right": ("右旋钮 (ADJ)", "旋转：RGB 色相 +/-", "按压：OLED 下一页"),
        "left": [
            [K("BTCLR*", "清当前1.5s", "coral", badge="1.5s"), K("BT 1*", "短切/长清", "blue", badge="1.5s"), K("BT 2*", "短切/长清", "blue", badge="1.5s"), K("BT 3*", "短切/长清", "blue", badge="1.5s"), K("BT 4*", "短切/长清", "blue", badge="1.5s"), K("BT 5*", "短切/长清", "blue", badge="1.5s")],
            [K("RGB开", "氛围开关", "emerald"), K("EFF+", "下个灯效", "emerald"), K("HUE+", "色相+", "emerald"), K("SAT+", "饱和+", "emerald"), K("BRI+", "亮度+", "emerald"), K("SPD+", "速度+", "emerald")],
            [K("BOOST", "电池解锁", "emerald"), K("EFF-", "上个灯效", "emerald"), K("HUE-", "色相-", "emerald"), K("SAT-", "饱和-", "emerald"), K("BRI-", "亮度-", "emerald"), K("SPD-", "速度-", "emerald")],
            [K("IND", "指示灯开关", "emerald"), K("DECAY", "余晖衰减", "emerald"), K("BATT", "数字查电", "emerald"), K("BOOT*", "双边齐刷", "coral", badge="1.5s"), K("BOOT L*", "左刷机1.5s", "coral", badge="1.5s"), K("RST L*", "左重启1.5s", "coral", badge="1.5s")],
            [K("—", "", "none"), K("—", "", "none"), K("—", "", "none"), K("FUNC", "按住中", "blue", held=True), K("—", "", "none")],
        ],
        "right": [
            [K("OUT", "USB/BLE", "blue"), K("RING开", "开关9灯环", "emerald"), K("RING效", "切7档环效", "emerald"), K("OS", "5档/AUTO", "amber"), K("RST D*", "Dongle重启", "coral", badge="1.5s"), K("BOOT D*", "Dongle刷机", "coral", badge="1.5s")],
            [K("O_PRV", "OLED上页", "amber"), K("O_NXT", "OLED下页", "amber"), K("O_LEFT", "切左屏", "amber"), K("O_RGHT", "切右屏", "amber"), K("O_EGG", "随机彩蛋", "amber"), K("OFF*", "双半软关", "coral", badge="1.0s")],
            [K("O_AUTO", "自动轮播", "amber"), K("O_SPD-", "轮播变慢", "amber"), K("O_SPD+", "轮播变快", "amber"), K("O_RAND", "随机/顺序", "amber"), K("R_BRT-", "环灯暗5%", "emerald"), K("R_BRT+", "环灯亮5%", "emerald")],
            [K("RST R*", "右重启1.5s", "coral", badge="1.5s"), K("BOOT R*", "右刷机1.5s", "coral", badge="1.5s"), K("R_HUE-", "环灯色相-", "emerald"), K("R_HUE+", "环灯色相+", "emerald"), K("R_SPD-", "环灯变慢", "emerald"), K("R_SPD+", "环灯变快", "emerald")],
            [K("—", "", "none"), K("RAISE", "按住中", "blue", held=True), K("—", "", "none"), K("—", "", "none"), K("—", "", "none")],
        ],
        "dongle": {
            "mode_title": "Dongle · ADJUST 硬件维护",
            "mode_sub": "切通道 / BT1-2 / 3×重发原子双半软关机",
            "mode_tip": "K4 长按 1.0s 防误触 · C1–C4 透传",
            "highlight": False,
            "keys": {
                "K1": {"split": False, "pos": "pos 60", "cat": "blue",  "main": "OUT_TOG", "sub": "切 USB / BLE"},
                "K2": {"split": False, "pos": "pos 61", "cat": "blue",  "main": "BT 1", "sub": "切蓝牙通道 1"},
                "K3": {"split": False, "pos": "pos 62", "cat": "blue",  "main": "BT 2", "sub": "切蓝牙通道 2"},
                "K4": {"split": False, "pos": "pos 63", "cat": "coral", "main": "OFF*", "sub": "长按 1.0s 原子双半软关机 (3×重发)", "badge": "1.0s"},
            },
            "combos": [
                {"id": "C1", "pair": "2+3", "pos": "pos 64", "cat": "trans", "main": "↓ 透传 (&trans)", "sub": "继承 BASE 切USB/BLE 或 CODE AI+"},
                {"id": "C2", "pair": "2+4", "pos": "pos 65", "cat": "trans", "main": "↓ 透传 (&trans)", "sub": "继承 BASE 休眠 或 CODE AI-"},
                {"id": "C3", "pair": "3+4", "pos": "pos 66", "cat": "trans", "main": "↓ 透传 (&trans)", "sub": "继承 BASE 软关机 或 CODE ⌘⇧P"},
                {"id": "C4", "pair": "1+4", "pos": "pos 67", "cat": "trans", "main": "↓ 透传 (&trans)", "sub": "继承 BASE 重启 或 CODE 巡检切页"},
            ],
        },
        "notes": "防死锁单手长按1.5s（Dongle离线/刷机中照常生效）：左 CTRL+FUNC+V/B/C/ESC=左刷/左重/双齐刷/软关 ｜ 右 SHFT+RAISE+M/N/\\|=右刷/右重/软关 ｜ 右下角 ;/'/,/.///RET 细调 9 灯环",
    },
    {
        "id": 4,
        "slug": "keymap_layer4_code.png",
        "pill": "CODE",
        "accent": "blue",
        "title": "Layer 4 · CODE Vibe Coding 看板娘模式（长按 Dongle K4 450 ms 进/出）",
        "subtitle": "60 键默认 &trans 透传不打断正常写代码（FUNC/RAISE/ADJUST 全部照常）· 下方 Dongle 8 槽切换为 AI 审批/语音/看板娘专属控制台",
        "enc_left":  ("左旋钮 (CODE)", "旋转：音量 +/-", "按压：透传切左屏 OLED"),
        "enc_right": ("右旋钮 (CODE)", "旋转：翻页 PgUp/Dn", "按压：透传切右屏 OLED"),
        "left":  trans_grid(LEFT_GRID, BASE_HINTS_L),
        "right": trans_grid(RIGHT_GRID, BASE_HINTS_R),
        "dongle": {
            "mode_title": "Dongle · CODE 看板娘主控 (激活)",
            "mode_sub": "AI 审批 / 强停 / 听写 / 5 角色看板娘切换",
            "mode_tip": "长按 K4 450 ms 退出回 BASE · 彩屏 HUD 实时同步",
            "highlight": True,
            "keys": {
                "K1": {"split": True, "pos": "pos 60", "cat": "emerald", "tap": "OK 确认 (RET)", "hold": "ALL (⌘RET)", "hold_ms": "320ms", "hold_cat": "emerald"},
                "K2": {"split": True, "pos": "pos 61", "cat": "coral",   "tap": "取消 (ESC)", "hold": "强停 (^C)", "hold_ms": "320ms", "hold_cat": "coral"},
                "K3": {"split": True, "pos": "pos 62", "cat": "cyan",    "tap": "语音 (MIC)", "hold": "模式 (⇧TAB)", "hold_ms": "320ms", "hold_cat": "cyan"},
                "K4": {"split": True, "pos": "pos 63", "cat": "blue",    "tap": "聚焦等待 AI (FOCUS)", "hold": "退出 Coding 回 BASE", "hold_ms": "450ms", "hold_cat": "coral"},
            },
            "combos": [
                {"id": "C1", "pair": "2+3", "pos": "pos 64", "cat": "emerald", "main": "下一位看板娘 (AI+)", "sub": "Gemini/Codex/Claude/Grok/DeepSeek"},
                {"id": "C2", "pair": "2+4", "pos": "pos 65", "cat": "cyan",    "main": "上一位看板娘 (AI-)", "sub": "逆序切换 AI 看板娘"},
                {"id": "C3", "pair": "3+4", "pos": "pos 66", "cat": "amber",   "main": "命令面板 (⌘⇧P)", "sub": "IDE / 编辑器快捷指令"},
                {"id": "C4", "pair": "1+4", "pos": "pos 67", "cat": "blue",    "main": "巡检切彩屏页 (PG+)", "sub": "VIBE_PAGE_NEXT"},
            ],
        },
        "notes": "全部 68 键（含 60 键 &trans 位与 pos 60..67）均可在 ZMK Studio 免锁在线改键；修改 Dongle 键或 C1–C4 后，彩屏底部 2×4 HUD 提示即时刷新",
    },
]


# ==============================================================================
# Sofle v2.1 CAD Geometry Loader
# ==============================================================================
def load_geometry() -> dict:
    spec = json.loads(SPEC_JSON.read_text(encoding="utf-8"))
    comp_by_ref = {c["ref"]: c for c in spec["components"]}
    outline_r = [seg["start_cad_mm"] for seg in spec["board_outline"]["outer_loop_cad"]]
    outline_l = [[BOARD_W_MM - x, y] for x, y in reversed(outline_r)]

    def extract_half(is_left: bool) -> dict:
        def tx(x: float) -> float:
            return (BOARD_W_MM - x) if is_left else x

        sws = {}
        for c in spec["components"]:
            if c["category"] == "switch_and_perkey_led":
                x, y = c["cad_xy_mm"]
                if c["ref"] == "SW26":
                    tilt = -30.0 if is_left else 30.0
                    size_u = (1.0, 1.5)
                elif c["ref"] == "SW27":
                    tilt = 15.0 if is_left else -15.0
                    size_u = (1.0, 1.0)
                else:
                    tilt = 0.0
                    size_u = (1.0, 1.0)
                sws[c["ref"]] = {
                    "xy": (tx(x), y),
                    "tilt_deg": tilt,
                    "size_u": size_u,
                }
        enc = comp_by_ref["SW25"]
        u1 = comp_by_ref["U1"]
        return {
            "outline": outline_l if is_left else outline_r,
            "switches": sws,
            "encoder_xy": (tx(enc["cad_xy_mm"][0]), enc["cad_xy_mm"][1]),
            "oled_xy": (tx(u1["cad_xy_mm"][0]), u1["cad_xy_mm"][1] - 6.0),
        }

    return {"left": extract_half(True), "right": extract_half(False)}


# ==============================================================================
# Shared UI Primitives: Keycaps, OLED Bezel, EC11 Encoder, Footer Legend
# ==============================================================================
def draw_keycap_patch(
    w_px: int,
    h_px: int,
    key: dict,
    hint: str,
    show_hint: bool,
    ss: int = 2,
) -> Image.Image:
    W = w_px * ss
    H = h_px * ss
    pad = 8 * ss
    img = Image.new("RGBA", (W + pad * 2, H + pad * 2), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)

    cat = key["cat"]
    held = key.get("held", False)
    is_none = (cat == "none")
    is_trans = (cat in ("trans", "trans_hi"))

    x0, y0 = pad, pad
    x1, y1 = pad + W, pad + H
    r_outer = 11 * ss
    r_inner = 8 * ss

    # Drop shadow
    d.rounded_rectangle(
        [x0 + 2 * ss, y0 + 5 * ss, x1 + 2 * ss, y1 + 6 * ss],
        radius=r_outer,
        fill=(*KEY_SHADOW, 175),
    )

    if is_none:
        d.rounded_rectangle(
            [x0, y0, x1, y1],
            radius=r_outer,
            fill=(*KEY_DIM, 230),
            outline=(48, 56, 72, 200),
            width=2 * ss,
        )
        draw_centered_text(d, (x0 + x1) / 2, (y0 + y1) / 2, "—", "reg", 18 * ss, (72, 82, 100))
        return img

    if is_trans:
        hi = (cat == "trans_hi")
        acc = PAL["cyan"] if hi else PAL["silver"]
        body_col = blend(KEY_DIM, acc, 0.14 if hi else 0.05)
        dish_col = blend(KEY_DIM, acc, 0.20 if hi else 0.09)
        border_col = blend((60, 70, 90), acc, 0.45 if hi else 0.12)
        d.rounded_rectangle(
            [x0, y0, x1, y1],
            radius=r_outer,
            fill=(*body_col, 240),
            outline=(*border_col, 235),
            width=2 * ss,
        )
        inset = 5 * ss
        d.rounded_rectangle(
            [x0 + inset, y0 + inset - 1 * ss, x1 - inset, y1 - inset - 3 * ss],
            radius=r_inner,
            fill=(*dish_col, 240),
        )
        if show_hint and hint:
            draw_text_left(d, x0 + 9 * ss, y0 + 10 * ss, hint, "mono", 10 * ss,
                           blend(TXT_PRIMARY, acc, 0.25) if hi else (182, 194, 214))
        cx = (x0 + x1) / 2
        draw_centered_text(d, cx, (y0 + y1) / 2 + 1 * ss, "↓", "bold", 16 * ss,
                           blend(TXT_PRIMARY, acc, 0.35) if hi else (112, 126, 150))
        sub_txt = key.get("sub", "透传")
        if sub_txt:
            s_sz = fit_font_size(d, sub_txt, "reg", 10 * ss, 8 * ss, W - 14 * ss)
            draw_centered_text(d, cx, (y0 + y1) / 2 + 18 * ss, sub_txt, "reg", s_sz,
                               blend(TXT_SUB, acc, 0.35) if hi else (106, 118, 140))
        return img

    acc = PAL[cat]
    if held:
        body_col = blend(KEY_BASE, acc, 0.55)
        dish_col = blend(KEY_BASE, acc, 0.72)
        border_col = blend(acc, (255, 255, 255), 0.35)
        border_w = 3 * ss
    elif cat == "silver":
        body_col = (44, 52, 68)
        dish_col = (54, 63, 82)
        border_col = (88, 98, 118)
        border_w = 2 * ss
    else:
        body_col = blend(KEY_BASE, acc, 0.20)
        dish_col = blend(KEY_BASE, acc, 0.32)
        border_col = blend(acc, (235, 240, 250), 0.15)
        border_w = 2 * ss

    d.rounded_rectangle(
        [x0, y0, x1, y1],
        radius=r_outer,
        fill=(*body_col, 255),
        outline=(*border_col, 255),
        width=border_w,
    )

    inset = 5 * ss
    d.rounded_rectangle(
        [x0 + inset, y0 + inset - 1 * ss, x1 - inset, y1 - inset - 3 * ss],
        radius=r_inner,
        fill=(*dish_col, 255),
    )

    if cat != "silver":
        bar_h = 4 * ss
        d.rounded_rectangle(
            [x0 + inset + 5 * ss, y0 + inset, x1 - inset - 5 * ss, y0 + inset + bar_h],
            radius=2 * ss,
            fill=(*acc, 255),
        )

    if show_hint and hint:
        draw_text_left(d, x0 + 9 * ss, y0 + 12 * ss, hint, "mono", 10 * ss, (*TXT_GHOST, 240))

    badge = key.get("badge", "")
    if badge:
        bw_raw, bh_raw = measure_text(d, badge, "bold", 9 * ss)
        bw = bw_raw + 8 * ss
        bh = bh_raw + 5 * ss
        bx1 = x1 - 7 * ss
        bx0 = bx1 - bw
        by0 = y0 + 11 * ss
        b_bg = acc if cat in ("coral", "amber") else blend(acc, (255, 255, 255), 0.15)
        b_fg = dark_text_on(cat)
        d.rounded_rectangle([bx0, by0, bx1, by0 + bh], radius=4 * ss, fill=(*b_bg, 255))
        draw_centered_text(d, (bx0 + bx1) / 2, by0 + bh / 2, badge, "bold", 9 * ss, b_fg)

    main_txt = key["main"]
    sub_txt = key["sub"]
    max_w = W - 16 * ss
    if len(main_txt) <= 1:
        m_max = 24 * ss
    elif len(main_txt) <= 2:
        m_max = 21 * ss
    elif len(main_txt) <= 4:
        m_max = 17 * ss
    elif len(main_txt) <= 5:
        m_max = 15 * ss
    else:
        m_max = 13 * ss
    m_size = fit_font_size(d, main_txt, "bold", m_max, 11 * ss, max_w)

    cx = (x0 + x1) / 2
    top_bias = 6 * ss if (show_hint or badge) else 0
    if sub_txt:
        s_size = fit_font_size(d, sub_txt, "reg", 11 * ss, 8 * ss, max_w + 2 * ss)
        main_y = (y0 + y1) / 2 - 6 * ss + top_bias
        sub_y = (y0 + y1) / 2 + 14 * ss + top_bias * 0.45
        draw_centered_text(d, cx, main_y, main_txt, "bold", m_size, TXT_PRIMARY)
        sub_col = blend(TXT_PRIMARY, acc, 0.25) if held else TXT_SUB
        draw_centered_text(d, cx, sub_y, sub_txt, "reg", s_size, sub_col)
    else:
        draw_centered_text(d, cx, (y0 + y1) / 2 + top_bias * 0.5, main_txt, "bold", m_size, TXT_PRIMARY)

    return img


def draw_oled_bezel(draw: ImageDraw.ImageDraw, cx: float, cy: float, w: float, h: float,
                    pill_text: str, accent_rgb: tuple[int, int, int], is_left: bool, ss: int):
    """Scheme B complementary peripheral OLED preview (host USB/BT lives on Dongle 2.0\" IPS)."""
    x0, y0 = cx - w / 2, cy - h / 2
    x1, y1 = cx + w / 2, cy + h / 2
    draw.rounded_rectangle([x0, y0, x1, y1], radius=8 * ss, fill=(14, 17, 24), outline=(82, 94, 118), width=2 * ss)
    m = 6 * ss
    draw.rounded_rectangle([x0 + m, y0 + m, x1 - m, y1 - m], radius=4 * ss, fill=(4, 7, 12), outline=(36, 48, 66), width=1 * ss)
    draw_centered_text(draw, cx, y0 + m + 16 * ss, "L96 ▁▃▅" if is_left else "R92 ▁▃▅", "mono", 10 * ss, (165, 225, 245))
    draw_centered_text(draw, cx, y0 + m + 34 * ss, "WPM 78" if is_left else "RBM 45%", "mono", 9 * ss, (140, 200, 225))
    px0, py0 = x0 + m + 6 * ss, y0 + m + 48 * ss
    px1, py1 = x1 - m - 6 * ss, y0 + m + 72 * ss
    draw.rounded_rectangle([px0, py0, px1, py1], radius=4 * ss, fill=(215, 245, 255))
    draw_centered_text(draw, cx, (py0 + py1) / 2, pill_text, "bold", 14 * ss, (10, 14, 22))
    draw_centered_text(draw, cx, y1 - m - 28 * ss, "0.91\" OLED", "mono", 9 * ss, (105, 130, 155))
    draw_centered_text(draw, cx, y1 - m - 14 * ss, "左从机屏" if is_left else "右从机屏", "reg", 10 * ss, accent_rgb)


def draw_encoder(draw: ImageDraw.ImageDraw, cx: float, cy: float, r: float, ss: int):
    draw.ellipse([cx - r + 2 * ss, cy - r + 4 * ss, cx + r + 2 * ss, cy + r + 4 * ss], fill=(8, 10, 15))
    draw.ellipse([cx - r, cy - r, cx + r, cy + r], fill=(42, 52, 68), outline=PAL["emerald"], width=3 * ss)
    ri = r * 0.72
    draw.ellipse([cx - ri, cy - ri, cx + ri, cy + ri], fill=(56, 68, 88), outline=(110, 128, 152), width=2 * ss)
    for deg in range(0, 360, 24):
        rad = math.radians(deg)
        x_a = cx + (r - 2 * ss) * math.cos(rad)
        y_a = cy + (r - 2 * ss) * math.sin(rad)
        x_b = cx + (ri + 2 * ss) * math.cos(rad)
        y_b = cy + (ri + 2 * ss) * math.sin(rad)
        draw.line([(x_a, y_a), (x_b, y_b)], fill=(120, 140, 165), width=2 * ss)
    draw_centered_text(draw, cx, cy, "EC11", "bold", 11 * ss, TXT_PRIMARY)


def draw_footer_legend(d: ImageDraw.ImageDraw, W: int, H: int, foot_y: int, notes: str, ss: int):
    d.rectangle([0, foot_y * ss, W * ss, H * ss], fill=(22, 27, 38, 255))
    d.line([(0, foot_y * ss), (W * ss, foot_y * ss)], fill=(48, 58, 76), width=2 * ss)

    legend_items = [
        ("silver",  "常规按键 / 透传"),
        ("blue",    "修饰 / 切层 / 蓝牙 / CODE"),
        ("cyan",    "导航 / macOS / 媒体 / AI"),
        ("amber",   "符号 / OLED / 彩屏 / ⌃SPC"),
        ("emerald", "RGB / 9灯环 / 确认 / 旋钮"),
        ("coral",   "长按防误触(*) / 软关重启 / 取消"),
    ]
    lx = 44 * ss
    ly = (foot_y + 20) * ss
    for cat_key, label in legend_items:
        d.rounded_rectangle([lx, ly + 2 * ss, lx + 18 * ss, ly + 19 * ss], radius=4 * ss, fill=PAL[cat_key])
        draw_text_left(d, lx + 25 * ss, ly, label, "bold", 14 * ss, TXT_PRIMARY)
        lw, _ = measure_text(d, label, "bold", 14 * ss)
        lx += lw + 48 * ss

    n_sz = fit_font_size(d, notes, "reg", 15 * ss, 12 * ss, (W - 88) * ss)
    draw_text_left(d, 44 * ss, (foot_y + 62) * ss, notes, "reg", n_sz, TXT_SUB)


def draw_mac_rainbow_badge(d: ImageDraw.ImageDraw, x0: float, y0: float, w: float, h: float, ss: int):
    """Subtle retro Macintosh 128K 6-stripe rainbow badge inlay."""
    stripes = [
        (0x61, 0xBB, 0x46),
        (0xFD, 0xB8, 0x27),
        (0xF5, 0x82, 0x1F),
        (0xE0, 0x3A, 0x3E),
        (0x96, 0x3D, 0x97),
        (0x00, 0x9D, 0xDC),
    ]
    d.rounded_rectangle([x0 - 3 * ss, y0 - 3 * ss, x0 + w + 3 * ss, y0 + h + 3 * ss],
                        radius=6 * ss, fill=(20, 24, 34, 255), outline=(72, 84, 108, 255), width=1 * ss)
    sh = h / len(stripes)
    for i, col in enumerate(stripes):
        sy0 = y0 + i * sh
        sy1 = y0 + (i + 1) * sh
        d.rectangle([x0 + 1 * ss, sy0, x0 + w - 1 * ss, sy1], fill=(*col, 235))


def draw_usb_trident_icon(d: ImageDraw.ImageDraw, cx: float, cy: float, fg: tuple[int, int, int], ss: int):
    """Crisp miniature USB trident pixel/vector logo."""
    lw = max(1, int(round(1.6 * ss)))
    # Horizontal central stem
    d.line([(cx - 8 * ss, cy), (cx + 7 * ss, cy)], fill=fg, width=lw)
    # Left base circle
    d.ellipse([cx - 10 * ss, cy - 2.3 * ss, cx - 5.4 * ss, cy + 2.3 * ss], fill=fg)
    # Right arrowhead
    d.polygon([(cx + 10 * ss, cy), (cx + 6 * ss, cy - 2.8 * ss), (cx + 6 * ss, cy + 2.8 * ss)], fill=fg)
    # Upper branch -> circle node
    d.line([(cx - 4 * ss, cy), (cx - 1 * ss, cy - 4 * ss), (cx + 3 * ss, cy - 4 * ss)], fill=fg, width=lw)
    d.ellipse([cx + 2 * ss, cy - 5.8 * ss, cx + 5.6 * ss, cy - 2.2 * ss], fill=fg)
    # Lower branch -> square node
    d.line([(cx - 2 * ss, cy), (cx + 1 * ss, cy + 4 * ss), (cx + 4 * ss, cy + 4 * ss)], fill=fg, width=lw)
    d.rectangle([cx + 3.2 * ss, cy + 2.4 * ss, cx + 6.4 * ss, cy + 5.6 * ss], fill=fg)


def draw_apple_logo_icon(d: ImageDraw.ImageDraw, cx: float, cy: float,
                         fg: tuple[int, int, int], bg: tuple[int, int, int], ss: int):
    """Crisp miniature Apple silhouette logo (MAC OS pill)."""
    # Twin overlapping apple lobes
    d.ellipse([cx - 5.2 * ss, cy - 2.8 * ss, cx + 0.8 * ss, cy + 5.6 * ss], fill=fg)
    d.ellipse([cx - 0.8 * ss, cy - 2.8 * ss, cx + 5.2 * ss, cy + 5.6 * ss], fill=fg)
    # Right bite cutout
    d.ellipse([cx + 2.8 * ss, cy - 1.6 * ss, cx + 7.2 * ss, cy + 2.8 * ss], fill=bg)
    # Tiny tilted leaf on top
    d.polygon([
        (cx - 0.2 * ss, cy - 3.0 * ss),
        (cx + 2.4 * ss, cy - 6.0 * ss),
        (cx + 3.4 * ss, cy - 4.4 * ss),
        (cx + 1.0 * ss, cy - 2.4 * ss),
    ], fill=fg)


def draw_chord_silhouette_icon(d: ImageDraw.ImageDraw, x0: float, y0: float, w: float, h: float,
                               mask: tuple[int, int, int, int], ss: int,
                               hi_col: tuple[int, int, int] = (0xF2, 0xC6, 0x3A)):
    """Miniature proportional [K2 K3 / K4 | K1] hardware-chord silhouette icon (mask = k1,k2,k3,k4)."""
    k1_on, k2_on, k3_on, k4_on = mask
    dim = (66, 78, 102)
    g = max(1, int(round(1.4 * ss)))
    left_w = (w - g) * 0.65
    k1_w = w - left_w - g
    k23_w = (left_w - g) / 2.0
    row_h = (h - g) / 2.0
    r = max(1, int(round(1.2 * ss)))

    # K2 (top-left), K3 (top-mid), K4 (bottom-left wide), K1 (right tall)
    d.rounded_rectangle([x0, y0, x0 + k23_w, y0 + row_h], radius=r, fill=(*(hi_col if k2_on else dim), 255))
    d.rounded_rectangle([x0 + k23_w + g, y0, x0 + left_w, y0 + row_h], radius=r, fill=(*(hi_col if k3_on else dim), 255))
    d.rounded_rectangle([x0, y0 + row_h + g, x0 + left_w, y0 + h], radius=r, fill=(*(hi_col if k4_on else dim), 255))
    d.rounded_rectangle([x0 + left_w + g, y0, x0 + w, y0 + h], radius=r, fill=(*(hi_col if k1_on else dim), 255))


def draw_mini_ips_screen(d: ImageDraw.ImageDraw, x0: float, y0: float, w: float, h: float,
                         mode_cfg: dict, is_code: bool, ss: int):
    """Render a detailed miniature 2.0\" ST7789V 320x240 IPS bezel with pixel logos, 3px bars & proportional key deck."""
    acc = PAL[mode_cfg["accent"]]
    # Outer CRT bezel recess
    d.rounded_rectangle([x0, y0, x0 + w, y0 + h], radius=12 * ss,
                        fill=(14, 18, 26, 255), outline=(88, 100, 124, 255), width=2 * ss)
    m = 8 * ss
    sx0, sy0, sx1, sy1 = x0 + m, y0 + m, x0 + w - m, y0 + h - m
    sw = sx1 - sx0
    d.rounded_rectangle([sx0, sy0, sx1, sy1], radius=6 * ss, fill=(8, 11, 18, 255),
                        outline=(44, 56, 78, 255), width=1 * ss)

    # Top status bar inside IPS screen: direct USB trident + Apple OS pixel logos (zero USB/MAC text!)
    tb_h = 22 * ss
    d.rounded_rectangle([sx0 + 2 * ss, sy0 + 2 * ss, sx1 - 2 * ss, sy0 + tb_h],
                        radius=4 * ss, fill=(18, 24, 36, 255))
    # USB trident logo pill
    u_x0, u_y0, u_x1, u_y1 = sx0 + 6 * ss, sy0 + 4 * ss, sx0 + 38 * ss, sy0 + tb_h - 2 * ss
    d.rounded_rectangle([u_x0, u_y0, u_x1, u_y1], radius=3 * ss, fill=(*PAL["emerald"], 255))
    draw_usb_trident_icon(d, (u_x0 + u_x1) / 2, (u_y0 + u_y1) / 2, (14, 20, 28), ss)

    # Apple OS pixel logo pill + subtle cyan AUTO indicator dot
    o_x0, o_y0, o_x1, o_y1 = sx0 + 42 * ss, sy0 + 4 * ss, sx0 + 66 * ss, sy0 + tb_h - 2 * ss
    os_bg = (42, 49, 64)
    d.rounded_rectangle([o_x0, o_y0, o_x1, o_y1], radius=3 * ss, fill=(*os_bg, 255),
                        outline=(*PAL["cyan"], 220), width=1 * ss)
    draw_apple_logo_icon(d, (o_x0 + o_x1) / 2, (o_y0 + o_y1) / 2 + 0.5 * ss, (236, 240, 248), os_bg, ss)
    d.ellipse([o_x1 - 4.5 * ss, o_y1 - 4.5 * ss, o_x1 - 1.5 * ss, o_y1 - 1.5 * ss], fill=PAL["cyan"])

    draw_centered_text(d, (o_x1 + sx1 - 54 * ss) / 2, sy0 + tb_h / 2 + 1 * ss,
                       "D+100 L94 R92", "mono", 9 * ss, TXT_SUB)
    draw_pill(d, sx1 - 52 * ss, sy0 + 4 * ss, sx1 - 6 * ss, sy0 + tb_h - 2 * ss,
              mode_cfg["screen_layer"], acc, dark_text_on(mode_cfg["accent"]), "bold", 9 * ss, radius=3 * ss)

    # Middle stage content (compact, visual-first, ultra-slim 3px progress hairlines)
    st_y0 = sy0 + tb_h + 5 * ss
    st_y1 = sy1 - 56 * ss
    d.rounded_rectangle([sx0 + 5 * ss, st_y0, sx1 - 5 * ss, st_y1],
                        radius=5 * ss, fill=(14, 19, 30, 255),
                        outline=(*blend(acc, (60, 72, 96), 0.45), 220), width=1 * ss)

    if not is_code:
        # Normal Mode: WPM wave + expanded 2-row telemetry + ultra-slim 3px [Theme | OLED | Sleep] bars
        bars = [12, 22, 18, 30, 38, 26, 42, 48, 34, 40, 50, 44]
        bx = sx0 + 14 * ss
        bar_base_y = st_y1 - 18 * ss
        for idx, bh in enumerate(bars):
            bc = PAL["emerald"] if idx < 9 else PAL["amber"]
            bh_px = bh * 0.66 * ss
            d.rounded_rectangle([bx, bar_base_y - bh_px, bx + 7.5 * ss, bar_base_y], radius=1.5 * ss, fill=(*bc, 235))
            bx += 10.5 * ss
        draw_text_left(d, sx0 + 150 * ss, st_y0 + 8 * ss, "W78 PK104 K5.0K", "mono", 10 * ss, TXT_PRIMARY)
        draw_text_left(d, sx0 + 150 * ss, st_y0 + 25 * ss, "KB RBM 50% USB+", "mono", 9 * ss, PAL["emerald"])
        draw_text_left(d, sx0 + 150 * ss, st_y0 + 41 * ss, "RG THM 25% H205", "mono", 9 * ss, PAL["amber"])

        # Ultra-slim 3px themed progress strip: [dot + Theme | dot + OLED | Sleep]
        by_bar = st_y1 - 9 * ss
        bw_seg = (sw - 28 * ss - 12 * ss) / 3.0
        seg_specs = [
            (PAL["cyan"], PAL["emerald"], 0.68, True),
            (PAL["blue"], PAL["cyan"],    0.45, True),
            (PAL["amber"], PAL["coral"],  0.24, False),
        ]
        for si, (dot_c, bar_c, frac, has_dot) in enumerate(seg_specs):
            seg_x0 = sx0 + 14 * ss + si * (bw_seg + 6 * ss)
            bar_x0 = seg_x0
            if has_dot:
                d.ellipse([seg_x0, by_bar - 1 * ss, seg_x0 + 5 * ss, by_bar + 4 * ss], fill=dot_c)
                bar_x0 = seg_x0 + 8 * ss
            bar_x1 = seg_x0 + bw_seg
            d.rounded_rectangle([bar_x0, by_bar, bar_x1, by_bar + 3 * ss], radius=1.5 * ss, fill=(34, 42, 60))
            d.rounded_rectangle([bar_x0, by_bar, bar_x0 + (bar_x1 - bar_x0) * frac, by_bar + 3 * ss],
                                radius=1.5 * ss, fill=bar_c)
    else:
        # CODE Mode: Companion portrait + 5 expanding pips + state LED + 12-bar live EQ + 3px gradient hairline
        px0, py0 = sx0 + 12 * ss, st_y0 + 6 * ss
        px1, py1 = px0 + 78 * ss, st_y1 - 6 * ss
        d.rounded_rectangle([px0, py0, px1, py1], radius=5 * ss,
                            fill=blend((20, 26, 42), PAL["blue"], 0.35),
                            outline=(*PAL["cyan"], 240), width=max(1, int(round(1.5 * ss))))
        draw_centered_text(d, (px0 + px1) / 2, (py0 + py1) / 2 - 4 * ss, "AI 看板娘", "bold", 11 * ss, TXT_PRIMARY)
        draw_centered_text(d, (px0 + px1) / 2, py1 - 12 * ss, "5×10 表情", "mono", 8 * ss, PAL["cyan"])

        tx = px1 + 10 * ss
        # State LED + CODE + USB/CJK pills
        d.ellipse([tx, st_y0 + 10 * ss, tx + 7 * ss, st_y0 + 17 * ss], fill=PAL["emerald"])
        draw_text_left(d, tx + 11 * ss, st_y0 + 8 * ss, "CODE", "mono", 10 * ss, TXT_PRIMARY)
        draw_pill(d, tx + 52 * ss, st_y0 + 7 * ss, tx + 80 * ss, st_y0 + 19 * ss, "USB", (36, 48, 70), PAL["cyan"], "mono", 7 * ss, 3 * ss)
        draw_pill(d, tx + 84 * ss, st_y0 + 7 * ss, tx + 112 * ss, st_y0 + 19 * ss, "CJK", (28, 56, 46), PAL["emerald"], "mono", 7 * ss, 3 * ss)

        # 5 expanding companion color pips (5th active elongated pill)
        pip_cols = [PAL["blue"], PAL["cyan"], PAL["amber"], PAL["coral"], (0x4D, 0x6B, 0xFE)]
        px_p = tx
        py_p = st_y0 + 25 * ss
        for pi, pc in enumerate(pip_cols):
            pw_p = (18 if pi == 4 else 6) * ss
            d.rounded_rectangle([px_p, py_p, px_p + pw_p, py_p + 5 * ss], radius=2.5 * ss, fill=(*pc, 255))
            px_p += pw_p + 4 * ss

        # 12-bar live typing/voice visual equalizer (zero verbose prose!)
        eq_vals = [10, 18, 14, 22, 26, 20, 28, 24, 16, 21, 15, 11]
        ex = tx
        ey_base = st_y1 - 15 * ss
        for ei, eh in enumerate(eq_vals):
            ec = blend(PAL["blue"], PAL["cyan"], ei / 11.0)
            d.rounded_rectangle([ex, ey_base - eh * 0.8 * ss, ex + 6 * ss, ey_base], radius=1.5 * ss, fill=(*ec, 240))
            ex += 8.5 * ss
        draw_pill(d, sx1 - 36 * ss, st_y0 + 24 * ss, sx1 - 10 * ss, st_y0 + 38 * ss,
                  "OK", PAL["emerald"], (14, 20, 28), "mono", 8 * ss, 3 * ss)

        # Ultra-slim 3px companion-gradient progress bar
        by_p = st_y1 - 9 * ss
        d.rounded_rectangle([tx, by_p, sx1 - 12 * ss, by_p + 3 * ss], radius=1.5 * ss, fill=(34, 42, 60))
        d.rounded_rectangle([tx, by_p, tx + 138 * ss, by_p + 3 * ss], radius=1.5 * ss, fill=PAL["cyan"])

    # Bottom Proportional Abstract Hardware Key/Combo Deck ([K2 K3 / K4 | K1] + 2x2 silhouette chord tiles)
    dk_x0 = sx0 + 5 * ss
    dk_y0 = sy1 - 51 * ss
    dk_w = sw - 10 * ss
    dk_h = 46 * ss
    d.rounded_rectangle([dk_x0, dk_y0, dk_x0 + dk_w, dk_y0 + dk_h], radius=4 * ss,
                        fill=(14, 19, 30, 255), outline=(44, 56, 76, 255), width=1 * ss)

    # Left hardware cluster (x=dk_x0+4..+196)
    g = 3 * ss
    k23_w = 60 * ss
    k4_w = k23_w * 2 + g
    k1_w = 56 * ss
    row_h = 19 * ss
    k1_h = row_h * 2 + g
    hx0 = dk_x0 + 4 * ss
    hy0 = dk_y0 + 3 * ss

    k2_lbl, k3_lbl, k4_lbl, k1_top, k1_bot = (
        ("ES/^C", "MC/MD", "FC/EX", "OK", "AL") if is_code else ("OL/AU", "RG/RB", "PG/CD", "RET", "TH+")
    )
    # K2 (top-left)
    draw_pill(d, hx0, hy0, hx0 + k23_w, hy0 + row_h, k2_lbl, (24, 31, 46), TXT_PRIMARY,
              "mono", 7.5 * ss, radius=3 * ss, outline=(62, 74, 98), width=1 * ss)
    # K3 (top-mid)
    draw_pill(d, hx0 + k23_w + g, hy0, hx0 + k4_w, hy0 + row_h, k3_lbl, (24, 31, 46), TXT_PRIMARY,
              "mono", 7.5 * ss, radius=3 * ss, outline=(62, 74, 98), width=1 * ss)
    # K4 (bottom-left wide bar)
    k4_hi = not is_code
    draw_pill(d, hx0, hy0 + row_h + g, hx0 + k4_w, hy0 + k1_h, k4_lbl,
              blend((24, 31, 46), acc, 0.36 if k4_hi else 0.08), TXT_PRIMARY,
              "mono", 8 * ss, radius=3 * ss, outline=acc if k4_hi else (62, 74, 98), width=1 * ss)
    # K1 (right tall mechanical Choc keycap with inner bevel!)
    k1_x0 = hx0 + k4_w + g + 1 * ss
    k1_hi = is_code
    d.rounded_rectangle([k1_x0, hy0, k1_x0 + k1_w, hy0 + k1_h], radius=3.5 * ss,
                        fill=(*blend((26, 33, 48), acc, 0.38 if k1_hi else 0.14), 255),
                        outline=(*(acc if k1_hi else (78, 92, 118)), 255), width=max(1, int(round(1.2 * ss))))
    d.rounded_rectangle([k1_x0 + 3 * ss, hy0 + 3 * ss, k1_x0 + k1_w - 3 * ss, hy0 + k1_h - 3 * ss],
                        radius=2 * ss, outline=(*blend(acc if k1_hi else (96, 112, 140), TXT_PRIMARY, 0.2), 180), width=1 * ss)
    draw_centered_text(d, k1_x0 + k1_w / 2, hy0 + 13 * ss, k1_top, "bold", 8.5 * ss, TXT_PRIMARY)
    draw_centered_text(d, k1_x0 + k1_w / 2, hy0 + 28 * ss, k1_bot, "mono", 7.5 * ss, TXT_SUB)

    # Right 2x2 visual combo cluster with miniature 4-key chord silhouette icons (ZERO "2+3" text!)
    cx0_base = k1_x0 + k1_w + 5 * ss
    ct_w = (dk_x0 + dk_w - 4 * ss - cx0_base - g) / 2.0
    for ci, cb in enumerate(mode_cfg["combos"]):
        col_i = ci % 2
        row_i = ci // 2
        tx0 = cx0_base + col_i * (ct_w + g)
        ty0 = hy0 + row_i * (row_h + g)
        d.rounded_rectangle([tx0, ty0, tx0 + ct_w, ty0 + row_h], radius=3 * ss,
                            fill=(22, 28, 42, 255), outline=(56, 68, 90, 255), width=1 * ss)
        draw_chord_silhouette_icon(d, tx0 + 3 * ss, ty0 + 3.5 * ss, 16 * ss, 12 * ss, cb["mask"], ss)
        lbl = cb["hud_short"]
        l_sz = fit_font_size(d, lbl, "mono", 8 * ss, 6 * ss, ct_w - 24 * ss)
        draw_centered_text(d, tx0 + 21 * ss + (ct_w - 23 * ss) / 2, ty0 + row_h / 2, lbl, "mono", l_sz, TXT_PRIMARY)


# ==============================================================================
# Hero Card Renderer: keymap_dongle_controls.png (Side-by-Side BASE vs CODE)
# ==============================================================================
def render_dongle_controls_hero() -> Image.Image:
    ss = 2
    W, H = 2200, 1180
    img = Image.new("RGBA", (W * ss, H * ss), (*BG_CANVAS, 255))
    d = ImageDraw.Draw(img)

    # --- Top Header Bar ---
    acc_top = PAL["blue"]
    d.rectangle([0, 0, W * ss, 114 * ss], fill=(22, 27, 38, 255))
    d.rectangle([0, 114 * ss, W * ss, 117 * ss], fill=(*acc_top, 255))

    draw_pill(d, 44 * ss, 24 * ss, 210 * ss, 90 * ss, "DONGLE", acc_top, (255, 255, 255), "bold", 28 * ss, 14 * ss)
    draw_text_left(d, 232 * ss, 24 * ss, "Sofle-Dongle v1 · 机身 4 键与 4 组组合键双模速查（BASE 正常 / CODE 看板娘）", "bold", 26 * ss, TXT_PRIMARY)
    draw_text_left(d, 232 * ss, 64 * ss, "长按下方长条主微动 K4 (450 ms) 一键进/出 Vibe Coding 模式 · 全部 8 槽 (pos 60..67) 支持 ZMK Studio 改键并同步彩屏等比键位/剪影 HUD", "reg", 17 * ss, TXT_SUB)

    draw_text_left(d, (W - 360) * ss, 26 * ss, "SOFLE-DONGLE v1 · FW 2.5.0", "mono", 15 * ss, TXT_MUTED)
    draw_text_left(d, (W - 360) * ss, 52 * ss, "ZMK 4.1 · ichika-leoneed (A)", "mono", 14 * ss, blend(acc_top, TXT_PRIMARY, 0.35))

    # --- Side-by-Side Panels ---
    panel_w = 1022
    panel_h = 912
    panel_y = 134
    panels = [
        ("base", 44,   False),
        ("code", 1134, True),
    ]

    for mode_key, px0_u, is_code in panels:
        mcfg = DONGLE_MODES[mode_key]
        acc = PAL[mcfg["accent"]]
        px0, py0 = px0_u * ss, panel_y * ss
        pw, ph = panel_w * ss, panel_h * ss

        # Outer mode panel shadow + body
        d.rounded_rectangle([px0 + 4 * ss, py0 + 6 * ss, px0 + pw + 4 * ss, py0 + ph + 6 * ss],
                            radius=18 * ss, fill=(8, 10, 15, 190))
        d.rounded_rectangle([px0, py0, px0 + pw, py0 + ph], radius=18 * ss,
                            fill=(*BG_PANEL, 255), outline=(*blend(acc, BD_BOARD, 0.45), 255), width=2 * ss)

        # Panel Header Strip
        hdr_h = 58 * ss
        d.rounded_rectangle([px0 + 2 * ss, py0 + 2 * ss, px0 + pw - 2 * ss, py0 + hdr_h],
                            radius=16 * ss, fill=(*blend(BG_PANEL, acc, 0.16), 255))
        d.rectangle([px0 + 2 * ss, py0 + hdr_h - 14 * ss, px0 + pw - 2 * ss, py0 + hdr_h],
                    fill=(*blend(BG_PANEL, acc, 0.16), 255))
        d.line([(px0 + 2 * ss, py0 + hdr_h), (px0 + pw - 2 * ss, py0 + hdr_h)], fill=(*acc, 230), width=2 * ss)

        draw_pill(d, px0 + 18 * ss, py0 + 13 * ss, px0 + 148 * ss, py0 + 45 * ss,
                  mcfg["pill"], acc, dark_text_on(mcfg["accent"]), "bold", 15 * ss, 8 * ss)
        draw_text_left(d, px0 + 164 * ss, py0 + 17 * ss, mcfg["header_title"], "bold", 20 * ss, TXT_PRIMARY)
        draw_pill(d, px0 + pw - 260 * ss, py0 + 15 * ss, px0 + pw - 18 * ss, py0 + 43 * ss,
                  mcfg["header_badge"], (32, 40, 56), blend(acc, TXT_PRIMARY, 0.45), "reg", 13 * ss, 7 * ss,
                  outline=blend(acc, BD_BOARD, 0.5), width=1 * ss)

        # --- Mini Macintosh 128K Hardware Bezel Mockup ---
        bx0 = px0 + 24 * ss
        by0 = py0 + 72 * ss
        bw = 974 * ss
        bh = 502 * ss
        d.rounded_rectangle([bx0, by0, bx0 + bw, by0 + bh], radius=16 * ss,
                            fill=(*BG_BEZEL, 255), outline=(74, 88, 114, 255), width=2 * ss)

        # Subtle 9-LED perimeter halo dots (top 5 + chin 4)
        ring_cols = [PAL["coral"], PAL["amber"], PAL["emerald"], PAL["cyan"], PAL["blue"]]
        for idx, rc in enumerate(ring_cols):
            lx = bx0 + (140 + idx * 174) * ss
            ly = by0 + 8 * ss
            d.ellipse([lx - 5 * ss, ly - 3 * ss, lx + 5 * ss, ly + 3 * ss], fill=(*rc, 210))

        # Miniature 2.0" ST7789V IPS Screen (left) + Mode Spec Summary Card (right)
        draw_mini_ips_screen(d, bx0 + 22 * ss, by0 + 20 * ss, 344 * ss, 184 * ss, mcfg, is_code, ss)

        sp_x0, sp_y0 = bx0 + 384 * ss, by0 + 20 * ss
        sp_w, sp_h = 568 * ss, 184 * ss
        d.rounded_rectangle([sp_x0, sp_y0, sp_x0 + sp_w, sp_y0 + sp_h], radius=12 * ss,
                            fill=(22, 27, 39, 245), outline=(56, 68, 90, 255), width=1 * ss)
        draw_text_left(d, sp_x0 + 16 * ss, sp_y0 + 13 * ss, mcfg["spec_title"], "bold", 16 * ss, blend(acc, TXT_PRIMARY, 0.30))
        d.line([(sp_x0 + 16 * ss, sp_y0 + 40 * ss), (sp_x0 + sp_w - 16 * ss, sp_y0 + 40 * ss)], fill=(46, 56, 74), width=1 * ss)
        for li, line in enumerate(mcfg["spec_lines"]):
            lsz = fit_font_size(d, line, "reg", 13 * ss, 11 * ss, sp_w - 30 * ss)
            draw_text_left(d, sp_x0 + 16 * ss, sp_y0 + (50 + li * 31) * ss, line, "reg", lsz, TXT_SUB)

        # Macintosh 128K Chin Seam Groove
        seam_y = by0 + 216 * ss
        d.line([(bx0 + 18 * ss, seam_y), (bx0 + bw - 18 * ss, seam_y)], fill=(18, 22, 31), width=3 * ss)
        d.line([(bx0 + 18 * ss, seam_y + 2 * ss), (bx0 + bw - 18 * ss, seam_y + 2 * ss)], fill=(66, 78, 102), width=1 * ss)

        # Far-left Retro Macintosh Rainbow Badge
        draw_mac_rainbow_badge(d, bx0 + 22 * ss, by0 + 332 * ss, 34 * ss, 44 * ss, ss)

        # --- Physical 4-Key Cluster inside Chin (K2, K3 above K4; K1 tall Choc on right) ---
        # Careful gutter geometry for ZERO-crossing PCB combo traces:
        #   - Left routing gutter: bx0 + 66..96 (30px)
        #   - K2: bx0 + 98 .. 362 (w=264), y: by0 + 230 .. 340 (h=110)
        #   - K3: bx0 + 382 .. 646 (w=264), y: by0 + 230 .. 340 (h=110)
        #   - Horizontal inter-row trace channel between K2/K3 and K4: y = by0 + 340 .. 364 (24px!)
        #   - K4: bx0 + 98 .. 646 (w=548), y: by0 + 364 .. 474 (h=110)
        #   - Right-center gutter between K3/K4 and K1: bx0 + 646 .. 678 (32px!)
        #   - K1: bx0 + 678 .. 952 (w=274), y: by0 + 230 .. 474 (h=244, exact 1.0u x 1.5u!)
        k2_rect = (bx0 + 98 * ss,  by0 + 230 * ss, bx0 + 362 * ss, by0 + 340 * ss)
        k3_rect = (bx0 + 382 * ss, by0 + 230 * ss, bx0 + 646 * ss, by0 + 340 * ss)
        k4_rect = (bx0 + 98 * ss,  by0 + 364 * ss, bx0 + 646 * ss, by0 + 474 * ss)
        k1_rect = (bx0 + 678 * ss, by0 + 230 * ss, bx0 + 952 * ss, by0 + 474 * ss)

        def draw_hero_microswitch(rect, kinfo: dict, wide: bool = False):
            x0, y0, x1, y1 = rect
            kacc = PAL[kinfo["cat"]]
            hacc = PAL[kinfo.get("hold_cat", kinfo["cat"])]
            d.rounded_rectangle([x0 + 2 * ss, y0 + 5 * ss, x1 + 2 * ss, y1 + 6 * ss],
                                radius=12 * ss, fill=(*KEY_SHADOW, 190))
            d.rounded_rectangle([x0, y0, x1, y1], radius=12 * ss,
                                fill=(*blend(KEY_BASE, kacc, 0.20), 255),
                                outline=(*blend(kacc, (240, 244, 252), 0.22), 255), width=2 * ss)
            # Top accent bar
            d.rounded_rectangle([x0 + 10 * ss, y0 + 4 * ss, x1 - 10 * ss, y0 + 8 * ss],
                                radius=2 * ss, fill=(*kacc, 255))
            # Header meta: key label + pos tag
            draw_text_left(d, x0 + 12 * ss, y0 + 13 * ss, kinfo["label"], "bold", 12 * ss, blend(kacc, TXT_PRIMARY, 0.45))
            draw_text_right(d, x1 - 12 * ss, y0 + 14 * ss, kinfo["pos"], "mono", 11 * ss, TXT_MUTED)

            if not wide:
                # Tap row
                tap_y0 = y0 + 36 * ss
                draw_pill(d, x0 + 12 * ss, tap_y0, x0 + 56 * ss, tap_y0 + 24 * ss,
                          "短按", kacc, dark_text_on(kinfo["cat"]), "bold", 11 * ss, 5 * ss)
                t_sz = fit_font_size(d, kinfo["tap"], "bold", 16 * ss, 12 * ss, (x1 - x0) - 78 * ss)
                draw_text_left(d, x0 + 64 * ss, tap_y0 + 3 * ss, kinfo["tap"], "bold", t_sz, TXT_PRIMARY)
                # Hold band
                hy0 = y0 + 68 * ss
                d.rounded_rectangle([x0 + 8 * ss, hy0, x1 - 8 * ss, y1 - 8 * ss],
                                    radius=7 * ss, fill=(*blend(KEY_DIM, hacc, 0.22), 255),
                                    outline=(*blend(hacc, BD_BOARD, 0.35), 220), width=1 * ss)
                draw_pill(d, x0 + 12 * ss, hy0 + 5 * ss, x0 + 84 * ss, hy0 + 29 * ss,
                          f"长 {kinfo['hold_ms']}", hacc, dark_text_on(kinfo.get("hold_cat", kinfo["cat"])), "bold", 10 * ss, 5 * ss)
                h_sz = fit_font_size(d, kinfo["hold"], "bold", 14 * ss, 10 * ss, (x1 - x0) - 104 * ss)
                draw_text_left(d, x0 + 91 * ss, hy0 + 8 * ss, kinfo["hold"], "bold", h_sz, TXT_PRIMARY)
            else:
                # Wide K4 bar: side-by-side Tap (left) | Glowing Hold 450ms (right)
                mid_x = x0 + (x1 - x0) * 0.425
                box_y0, box_y1 = y0 + 38 * ss, y1 - 10 * ss
                # Left tap box
                d.rounded_rectangle([x0 + 10 * ss, box_y0, mid_x - 6 * ss, box_y1],
                                    radius=8 * ss, fill=(*blend(KEY_BASE, kacc, 0.14), 255),
                                    outline=(*blend(kacc, BD_BOARD, 0.45), 220), width=1 * ss)
                draw_pill(d, x0 + 16 * ss, box_y0 + 18 * ss, x0 + 58 * ss, box_y0 + 44 * ss,
                          "短按", kacc, dark_text_on(kinfo["cat"]), "bold", 11 * ss, 5 * ss)
                t_sz = fit_font_size(d, kinfo["tap"], "bold", 15 * ss, 11 * ss, (mid_x - x0) - 78 * ss)
                draw_text_left(d, x0 + 65 * ss, box_y0 + 21 * ss, kinfo["tap"], "bold", t_sz, TXT_PRIMARY)

                # Right hold box (450ms mode toggle highlighted)
                d.rounded_rectangle([mid_x + 6 * ss, box_y0, x1 - 10 * ss, box_y1],
                                    radius=8 * ss, fill=(*blend(KEY_BASE, hacc, 0.34), 255),
                                    outline=(*blend(hacc, (255, 255, 255), 0.25), 255), width=2 * ss)
                draw_pill(d, mid_x + 14 * ss, box_y0 + 18 * ss, mid_x + 98 * ss, box_y0 + 44 * ss,
                          f"长按 {kinfo['hold_ms']}", hacc, dark_text_on(kinfo.get("hold_cat", kinfo["cat"])), "bold", 11 * ss, 5 * ss)
                h_sz = fit_font_size(d, kinfo["hold"], "bold", 15 * ss, 11 * ss, (x1 - mid_x) - 122 * ss)
                draw_text_left(d, mid_x + 106 * ss, box_y0 + 21 * ss, kinfo["hold"], "bold", h_sz, TXT_PRIMARY)

        def draw_hero_choc_k1(rect, kinfo: dict):
            x0, y0, x1, y1 = rect
            kacc = PAL[kinfo["cat"]]
            hacc = PAL[kinfo.get("hold_cat", kinfo["cat"])]
            d.rounded_rectangle([x0 + 3 * ss, y0 + 6 * ss, x1 + 3 * ss, y1 + 7 * ss],
                                radius=14 * ss, fill=(*KEY_SHADOW, 200))
            d.rounded_rectangle([x0, y0, x1, y1], radius=14 * ss,
                                fill=(*blend(KEY_BASE, kacc, 0.22), 255),
                                outline=(*blend(kacc, (240, 246, 255), 0.28), 255), width=3 * ss)
            # Top floppy accent bar + subtle tactile floppy-slot bar
            d.rounded_rectangle([x0 + 12 * ss, y0 + 5 * ss, x1 - 12 * ss, y0 + 10 * ss],
                                radius=2 * ss, fill=(*kacc, 255))
            draw_text_left(d, x0 + 14 * ss, y0 + 16 * ss, kinfo["label"], "bold", 12 * ss, blend(kacc, TXT_PRIMARY, 0.45))
            draw_text_right(d, x1 - 14 * ss, y0 + 17 * ss, kinfo["pos"], "mono", 11 * ss, TXT_MUTED)

            cx = (x0 + x1) / 2
            # Upper Tap Zone
            tap_box_y0, tap_box_y1 = y0 + 42 * ss, y0 + 140 * ss
            d.rounded_rectangle([x0 + 10 * ss, tap_box_y0, x1 - 10 * ss, tap_box_y1],
                                radius=9 * ss, fill=(*blend(KEY_BASE, kacc, 0.30), 255))
            draw_pill(d, cx - 54 * ss, tap_box_y0 + 9 * ss, cx + 54 * ss, tap_box_y0 + 31 * ss,
                      "短按 · 矮轴直出", kacc, dark_text_on(kinfo["cat"]), "bold", 10 * ss, 5 * ss)
            t_sz = fit_font_size(d, kinfo["tap"], "bold", 24 * ss, 17 * ss, (x1 - x0) - 28 * ss)
            draw_centered_text(d, cx, tap_box_y0 + 56 * ss, kinfo["tap"], "bold", t_sz, TXT_PRIMARY)
            ts_sz = fit_font_size(d, kinfo["tap_sub"], "reg", 12 * ss, 10 * ss, (x1 - x0) - 26 * ss)
            draw_centered_text(d, cx, tap_box_y0 + 82 * ss, kinfo["tap_sub"], "reg", ts_sz, TXT_SUB)

            # Lower Hold Zone
            hold_box_y0, hold_box_y1 = y0 + 149 * ss, y1 - 10 * ss
            d.rounded_rectangle([x0 + 10 * ss, hold_box_y0, x1 - 10 * ss, hold_box_y1],
                                radius=9 * ss, fill=(*blend(KEY_DIM, hacc, 0.25), 255),
                                outline=(*blend(hacc, BD_BOARD, 0.35), 230), width=1 * ss)
            draw_pill(d, cx - 44 * ss, hold_box_y0 + 9 * ss, cx + 44 * ss, hold_box_y0 + 31 * ss,
                      f"长按 {kinfo['hold_ms']}", hacc, dark_text_on(kinfo.get("hold_cat", kinfo["cat"])), "bold", 10 * ss, 5 * ss)
            h_sz = fit_font_size(d, kinfo["hold"], "bold", 19 * ss, 14 * ss, (x1 - x0) - 28 * ss)
            draw_centered_text(d, cx, hold_box_y0 + 50 * ss, kinfo["hold"], "bold", h_sz, TXT_PRIMARY)
            hs_sz = fit_font_size(d, kinfo["hold_sub"], "reg", 11 * ss, 10 * ss, (x1 - x0) - 26 * ss)
            draw_centered_text(d, cx, hold_box_y0 + 72 * ss, kinfo["hold_sub"], "reg", hs_sz, TXT_SUB)

        draw_hero_microswitch(k2_rect, mcfg["keys"]["K2"], wide=False)
        draw_hero_microswitch(k3_rect, mcfg["keys"]["K3"], wide=False)
        draw_hero_microswitch(k4_rect, mcfg["keys"]["K4"], wide=True)
        draw_hero_choc_k1(k1_rect, mcfg["keys"]["K1"])

        # --- Bottom 4 Virtual Combo Slot Cards (C1..C4, pos 64..67) ---
        card_y0 = py0 + 692 * ss
        card_h = 198 * ss
        card_gap = 14 * ss
        card_w = (bw - 3 * card_gap) / 4
        card_rects = []
        for ci in range(4):
            cx0 = bx0 + ci * (card_w + card_gap)
            card_rects.append((cx0, card_y0, cx0 + card_w, card_y0 + card_h))

        # --- Visual Color-Coded Orthogonal Combo Bridge Traces (ZERO keycap overlap!) ---
        # Dedicated bridge routing zone: y = by0 + 502 (= py0 + 574) .. py0 + 692 (118 px tall!)
        # 4 non-overlapping horizontal rails in bridge zone:
        rail_y = [py0 + 594 * ss, py0 + 616 * ss, py0 + 638 * ss, py0 + 660 * ss]
        ch_y1 = by0 + 349 * ss  # upper lane inside 24px gap between K2/K3 and K4
        ch_y2 = by0 + 356 * ss  # lower lane inside 24px gap between K2/K3 and K4
        gut_l1 = bx0 + 72 * ss  # left gutter lane 1 (for C1 2+3)
        gut_l2 = bx0 + 84 * ss  # left gutter lane 2 (for C2 2+4)
        gut_r  = bx0 + 662 * ss # right-center gutter between K3/K4 and K1 (for C3 3+4)

        def dot(x, y, col):
            r = 5 * ss
            d.ellipse([x - r, y - r, x + r, y + r], fill=(*col, 255), outline=(18, 22, 31, 255), width=2 * ss)

        def trace(pts, col):
            d.line(pts, fill=(*col, 230), width=3 * ss, joint="curve")

        combos = mcfg["combos"]
        # C1 (2+3): K2 bottom-right + K3 bottom-left -> channel -> left gutter 1 -> Rail 0 -> C1 top
        c1_col = PAL[combos[0]["cat"]]
        c1_cx = (card_rects[0][0] + card_rects[0][2]) / 2
        p_k2_c1 = (k2_rect[2] - 28 * ss, k2_rect[3])
        p_k3_c1 = (k3_rect[0] + 28 * ss, k3_rect[3])
        trace([p_k3_c1, (p_k3_c1[0], ch_y1), (gut_l1, ch_y1), (gut_l1, rail_y[0]), (c1_cx, rail_y[0]), (c1_cx, card_y0)], c1_col)
        trace([p_k2_c1, (p_k2_c1[0], ch_y1)], c1_col)
        dot(*p_k2_c1, c1_col); dot(*p_k3_c1, c1_col); dot(c1_cx, card_y0, c1_col)

        # C2 (2+4): K2 bottom-left -> channel lane 2 -> left gutter 2 -> Rail 1 + K4 bottom-left -> C2 top
        c2_col = PAL[combos[1]["cat"]]
        c2_cx = (card_rects[1][0] + card_rects[1][2]) / 2
        p_k2_c2 = (k2_rect[0] + 34 * ss, k2_rect[3])
        p_k4_c2 = (k4_rect[0] + 92 * ss, k4_rect[3])
        trace([p_k2_c2, (p_k2_c2[0], ch_y2), (gut_l2, ch_y2), (gut_l2, rail_y[1]), (c2_cx, rail_y[1]), (c2_cx, card_y0)], c2_col)
        trace([p_k4_c2, (p_k4_c2[0], rail_y[1])], c2_col)
        dot(*p_k2_c2, c2_col); dot(*p_k4_c2, c2_col); dot(c2_cx, card_y0, c2_col)

        # C3 (3+4): K3 bottom-right -> channel lane 2 -> center-right gutter -> Rail 2 + K4 bottom-right -> C3 top
        c3_col = PAL[combos[2]["cat"]]
        c3_cx = (card_rects[2][0] + card_rects[2][2]) / 2
        p_k3_c3 = (k3_rect[2] - 32 * ss, k3_rect[3])
        p_k4_c3 = (k4_rect[2] - 96 * ss, k4_rect[3])
        trace([p_k3_c3, (p_k3_c3[0], ch_y2), (gut_r, ch_y2), (gut_r, rail_y[2]), (c3_cx, rail_y[2]), (c3_cx, card_y0)], c3_col)
        trace([p_k4_c3, (p_k4_c3[0], rail_y[2])], c3_col)
        dot(*p_k3_c3, c3_col); dot(*p_k4_c3, c3_col); dot(c3_cx, card_y0, c3_col)

        # C4 (1+4): K4 bottom-far-right + K1 bottom-center -> Rail 3 -> C4 top
        c4_col = PAL[combos[3]["cat"]]
        c4_cx = (card_rects[3][0] + card_rects[3][2]) / 2
        p_k4_c4 = (k4_rect[2] - 28 * ss, k4_rect[3])
        p_k1_c4 = ((k1_rect[0] + k1_rect[2]) / 2, k1_rect[3])
        trace([p_k4_c4, (p_k4_c4[0], rail_y[3]), (c4_cx, rail_y[3]), (c4_cx, card_y0)], c4_col)
        trace([p_k1_c4, (p_k1_c4[0], rail_y[3])], c4_col)
        dot(*p_k4_c4, c4_col); dot(*p_k1_c4, c4_col); dot(c4_cx, card_y0, c4_col)

        # Crisp pair pill sitting right above each combo card's anchor
        for ci, (cr, cb) in enumerate(zip(card_rects, combos)):
            ccx = (cr[0] + cr[2]) / 2
            ccol = PAL[cb["cat"]]
            draw_pill(d, ccx - 36 * ss, card_y0 - 24 * ss, ccx + 36 * ss, card_y0 - 4 * ss,
                      f"{cb['pair']} 同按", ccol, dark_text_on(cb["cat"]), "bold", 10 * ss, 6 * ss)

        # Render the 4 Combo Cards
        for cr, cb in zip(card_rects, combos):
            cx0, cy0, cx1, cy1 = cr
            ccol = PAL[cb["cat"]]
            d.rounded_rectangle([cx0 + 2 * ss, cy0 + 4 * ss, cx1 + 2 * ss, cy1 + 5 * ss],
                                radius=12 * ss, fill=(*KEY_SHADOW, 180))
            d.rounded_rectangle([cx0, cy0, cx1, cy1], radius=12 * ss,
                                fill=(*blend(KEY_BASE, ccol, 0.18), 255),
                                outline=(*blend(ccol, (235, 240, 250), 0.18), 255), width=2 * ss)
            # Top strip inside card
            d.rounded_rectangle([cx0 + 2 * ss, cy0 + 2 * ss, cx1 - 2 * ss, cy0 + 36 * ss],
                                radius=10 * ss, fill=(*blend(KEY_DIM, ccol, 0.28), 255))
            draw_pill(d, cx0 + 10 * ss, cy0 + 8 * ss, cx0 + 84 * ss, cy0 + 30 * ss,
                      f"{cb['id']} · {cb['pair']}", ccol, dark_text_on(cb["cat"]), "bold", 11 * ss, 5 * ss)
            draw_text_right(d, cx1 - 10 * ss, cy0 + 11 * ss, f"{cb['pos']}", "mono", 11 * ss, TXT_SUB)

            # Main + sub text
            ccx = (cx0 + cx1) / 2
            draw_pill(d, ccx - 42 * ss, cy0 + 47 * ss, ccx + 42 * ss, cy0 + 67 * ss,
                      "75 ms 组合", (28, 35, 48), TXT_SUB, "reg", 10 * ss, 4 * ss)
            m_sz = fit_font_size(d, cb["main"], "bold", 20 * ss, 14 * ss, (cx1 - cx0) - 20 * ss)
            draw_centered_text(d, ccx, cy0 + 96 * ss, cb["main"], "bold", m_sz, TXT_PRIMARY)
            s_sz = fit_font_size(d, cb["sub"], "reg", 12 * ss, 10 * ss, (cx1 - cx0) - 18 * ss)
            draw_centered_text(d, ccx, cy0 + 126 * ss, cb["sub"], "reg", s_sz, TXT_SUB)

            # Bottom HUD sync badge with real miniature hardware-chord silhouette icon
            d.rounded_rectangle([cx0 + 12 * ss, cy1 - 40 * ss, cx1 - 12 * ss, cy1 - 10 * ss],
                                radius=6 * ss, fill=(16, 20, 30, 255),
                                outline=(*blend(ccol, BD_BOARD, 0.45), 220), width=1 * ss)
            icon_w, icon_h = 24 * ss, 18 * ss
            lbl_txt = f"HUD  {cb['hud_short']}"
            lw_txt, _ = measure_text(d, lbl_txt, "mono", 12 * ss)
            tot_w = icon_w + 10 * ss + lw_txt
            start_x = ccx - tot_w / 2
            draw_chord_silhouette_icon(d, start_x, cy1 - 34 * ss, icon_w, icon_h, cb["mask"], ss)
            draw_text_left(d, start_x + icon_w + 10 * ss, cy1 - 32 * ss, lbl_txt, "mono", 12 * ss,
                           blend(ccol, TXT_PRIMARY, 0.45))

    # --- Center Mode-Switch Bridge Pill between BASE and CODE panels ---
    mid_x = (W * ss) / 2
    mid_y = (panel_y + 390) * ss
    d.rounded_rectangle([mid_x - 28 * ss, mid_y - 68 * ss, mid_x + 28 * ss, mid_y + 68 * ss],
                        radius=14 * ss, fill=(24, 30, 44, 255), outline=(*PAL["blue"], 255), width=2 * ss)
    draw_centered_text(d, mid_x, mid_y - 42 * ss, "长按", "bold", 13 * ss, TXT_SUB)
    draw_centered_text(d, mid_x, mid_y - 20 * ss, "K4", "bold", 16 * ss, TXT_PRIMARY)
    draw_centered_text(d, mid_x, mid_y + 4 * ss, "⇄", "bold", 22 * ss, PAL["cyan"])
    draw_centered_text(d, mid_x, mid_y + 30 * ss, "450", "mono", 13 * ss, PAL["emerald"])
    draw_centered_text(d, mid_x, mid_y + 48 * ss, "ms", "mono", 11 * ss, TXT_MUTED)

    # --- Bottom Legend Strip ---
    draw_footer_legend(
        d, W, H, 1066,
        "时序说明：短按/长按默认 320 ms (tap-preferred，快速双击 175 ms 连发) · K4 进/出 Vibe Coding 模式 450 ms · 组合键 75 ms 同按窗口 · 全 8 槽支持 ZMK Studio 免锁改键",
        ss,
    )

    return img.convert("RGB").resize((W, H), Image.Resampling.LANCZOS)


# ==============================================================================
# Integrated Bottom Dongle Control Dock (for Layers 0..4 cards)
# ==============================================================================
def draw_dongle_dock(d: ImageDraw.ImageDraw, layer: dict, dock_y: int, W: int, ss: int):
    dcfg = layer["dongle"]
    acc = PAL[layer["accent"]]
    x0, y0 = 44 * ss, dock_y * ss
    w, h = (W - 88) * ss, 238 * ss
    x1, y1 = x0 + w, y0 + h

    # Dock panel body
    hi = dcfg.get("highlight", False)
    bg_dock = blend(BG_PANEL, acc, 0.12 if hi else 0.04)
    bd_dock = acc if hi else blend(acc, BD_BOARD, 0.45)
    d.rounded_rectangle([x0 + 3 * ss, y0 + 5 * ss, x1 + 3 * ss, y1 + 6 * ss],
                        radius=16 * ss, fill=(8, 10, 15, 185))
    d.rounded_rectangle([x0, y0, x1, y1], radius=16 * ss,
                        fill=(*bg_dock, 255), outline=(*bd_dock, 255), width=(3 if hi else 2) * ss)

    # --- Left Info Column (x0 + 18 .. x0 + 382) ---
    ix0 = x0 + 18 * ss
    iw = 364 * ss
    d.rounded_rectangle([ix0, y0 + 16 * ss, ix0 + iw, y1 - 16 * ss], radius=12 * ss,
                        fill=(20, 25, 36, 255), outline=(52, 64, 86, 255), width=1 * ss)
    # Mini Macintosh icon badge on top-left
    mx0, my0 = ix0 + 14 * ss, y0 + 30 * ss
    d.rounded_rectangle([mx0, my0, mx0 + 48 * ss, my0 + 54 * ss], radius=6 * ss,
                        fill=(38, 46, 64, 255), outline=(*acc, 240), width=2 * ss)
    d.rounded_rectangle([mx0 + 6 * ss, my0 + 6 * ss, mx0 + 42 * ss, my0 + 30 * ss], radius=3 * ss,
                        fill=(10, 14, 22, 255), outline=(*PAL["cyan"], 210), width=1 * ss)
    draw_centered_text(d, mx0 + 24 * ss, my0 + 18 * ss, layer["pill"], "mono", 9 * ss, TXT_PRIMARY)
    # Tiny K2/K3/K4/K1 silhouette dots inside mini icon
    d.rectangle([mx0 + 8 * ss, my0 + 36 * ss, mx0 + 16 * ss, my0 + 41 * ss], fill=PAL["amber"])
    d.rectangle([mx0 + 19 * ss, my0 + 36 * ss, mx0 + 27 * ss, my0 + 41 * ss], fill=PAL["emerald"])
    d.rectangle([mx0 + 8 * ss, my0 + 44 * ss, mx0 + 27 * ss, my0 + 49 * ss], fill=PAL["blue"])
    d.rectangle([mx0 + 31 * ss, my0 + 36 * ss, mx0 + 41 * ss, my0 + 49 * ss], fill=PAL["emerald"])

    t_sz = fit_font_size(d, dcfg["mode_title"], "bold", 17 * ss, 14 * ss, iw - 82 * ss)
    draw_text_left(d, mx0 + 60 * ss, y0 + 32 * ss, dcfg["mode_title"], "bold", t_sz, TXT_PRIMARY)
    draw_pill(d, mx0 + 60 * ss, y0 + 60 * ss, mx0 + 276 * ss, y0 + 82 * ss,
              "ZMK Studio · pos 60..67", blend((28, 35, 50), acc, 0.25), blend(acc, TXT_PRIMARY, 0.45),
              "mono", 11 * ss, 5 * ss)

    s_sz = fit_font_size(d, dcfg["mode_sub"], "reg", 13 * ss, 11 * ss, iw - 28 * ss)
    draw_text_left(d, ix0 + 14 * ss, y0 + 104 * ss, dcfg["mode_sub"], "reg", s_sz, TXT_SUB)
    p_sz = fit_font_size(d, dcfg["mode_tip"], "reg", 13 * ss, 11 * ss, iw - 28 * ss)
    draw_text_left(d, ix0 + 14 * ss, y0 + 132 * ss, dcfg["mode_tip"], "reg", p_sz, blend(acc, TXT_PRIMARY, 0.35))

    # Micro legend inside info box
    d.rounded_rectangle([ix0 + 14 * ss, y1 - 62 * ss, ix0 + iw - 14 * ss, y1 - 28 * ss],
                        radius=7 * ss, fill=(26, 33, 47, 255))
    draw_centered_text(d, ix0 + iw / 2, y1 - 45 * ss,
                       "左：K2/K3+K4 微动 · 中：K1 矮轴 · 右：C1–C4 组合槽",
                       "reg", 11 * ss, TXT_MUTED)

    # --- Center Physical 4-Key Mini-Mac Cluster (x0 + 402 .. x0 + 1272, w = 870) ---
    kx_base = x0 + 402 * ss
    ky_top = y0 + 18 * ss
    k_h = 95 * ss
    k_gap = 12 * ss
    k23_w = 266 * ss
    k4_w = k23_w * 2 + k_gap
    k1_w = 304 * ss
    k1_h = k_h * 2 + k_gap

    dock_key_rects = {
        "K2": (kx_base, ky_top, kx_base + k23_w, ky_top + k_h),
        "K3": (kx_base + k23_w + k_gap, ky_top, kx_base + k4_w, ky_top + k_h),
        "K4": (kx_base, ky_top + k_h + k_gap, kx_base + k4_w, ky_top + k1_h),
        "K1": (kx_base + k4_w + 22 * ss, ky_top, kx_base + k4_w + 22 * ss + k1_w, ky_top + k1_h),
    }
    key_titles = {"K1": "K1 · 软驱 Choc", "K2": "K2 · 上左微动", "K3": "K3 · 上右微动", "K4": "K4 · 长条主微动"}

    for kname, rect in dock_key_rects.items():
        rx0, ry0, rx1, ry1 = rect
        ki = dcfg["keys"][kname]
        kacc = PAL[ki["cat"]]
        d.rounded_rectangle([rx0 + 2 * ss, ry0 + 4 * ss, rx1 + 2 * ss, ry1 + 5 * ss],
                            radius=10 * ss, fill=(*KEY_SHADOW, 180))
        d.rounded_rectangle([rx0, ry0, rx1, ry1], radius=10 * ss,
                            fill=(*blend(KEY_BASE, kacc, 0.22), 255),
                            outline=(*blend(kacc, (238, 242, 250), 0.22), 255), width=2 * ss)
        d.rounded_rectangle([rx0 + 8 * ss, ry0 + 4 * ss, rx1 - 8 * ss, ry0 + 8 * ss],
                            radius=2 * ss, fill=(*kacc, 255))
        draw_text_left(d, rx0 + 11 * ss, ry0 + 12 * ss, key_titles[kname], "bold", 11 * ss, blend(kacc, TXT_PRIMARY, 0.45))
        draw_text_right(d, rx1 - 11 * ss, ry0 + 13 * ss, ki["pos"], "mono", 10 * ss, TXT_MUTED)

        if ki.get("split"):
            hacc = PAL[ki.get("hold_cat", ki["cat"])]
            if kname == "K1":
                cx = (rx0 + rx1) / 2
                # Upper tap box
                d.rounded_rectangle([rx0 + 10 * ss, ry0 + 36 * ss, rx1 - 10 * ss, ry0 + 112 * ss],
                                    radius=8 * ss, fill=(*blend(KEY_BASE, kacc, 0.30), 255))
                draw_pill(d, cx - 32 * ss, ry0 + 43 * ss, cx + 32 * ss, ry0 + 63 * ss,
                          "短按", kacc, dark_text_on(ki["cat"]), "bold", 10 * ss, 5 * ss)
                t_sz = fit_font_size(d, ki["tap"], "bold", 20 * ss, 14 * ss, (rx1 - rx0) - 28 * ss)
                draw_centered_text(d, cx, ry0 + 88 * ss, ki["tap"], "bold", t_sz, TXT_PRIMARY)
                # Lower hold box
                d.rounded_rectangle([rx0 + 10 * ss, ry0 + 120 * ss, rx1 - 10 * ss, ry1 - 10 * ss],
                                    radius=8 * ss, fill=(*blend(KEY_DIM, hacc, 0.24), 255),
                                    outline=(*blend(hacc, BD_BOARD, 0.4), 220), width=1 * ss)
                draw_pill(d, cx - 42 * ss, ry0 + 128 * ss, cx + 42 * ss, ry0 + 148 * ss,
                          f"长按 {ki['hold_ms']}", hacc, dark_text_on(ki.get("hold_cat", ki["cat"])), "bold", 10 * ss, 5 * ss)
                h_sz = fit_font_size(d, ki["hold"], "bold", 17 * ss, 13 * ss, (rx1 - rx0) - 28 * ss)
                draw_centered_text(d, cx, ry0 + 170 * ss, ki["hold"], "bold", h_sz, TXT_PRIMARY)
            elif kname == "K4":
                mid_x = rx0 + (rx1 - rx0) * 0.46
                by0, by1 = ry0 + 34 * ss, ry1 - 9 * ss
                d.rounded_rectangle([rx0 + 9 * ss, by0, mid_x - 5 * ss, by1], radius=7 * ss,
                                    fill=(*blend(KEY_BASE, kacc, 0.14), 255))
                draw_pill(d, rx0 + 15 * ss, by0 + 14 * ss, rx0 + 55 * ss, by0 + 38 * ss,
                          "短按", kacc, dark_text_on(ki["cat"]), "bold", 10 * ss, 5 * ss)
                t_sz = fit_font_size(d, ki["tap"], "bold", 15 * ss, 12 * ss, (mid_x - rx0) - 70 * ss)
                draw_text_left(d, rx0 + 62 * ss, by0 + 17 * ss, ki["tap"], "bold", t_sz, TXT_PRIMARY)

                d.rounded_rectangle([mid_x + 5 * ss, by0, rx1 - 9 * ss, by1], radius=7 * ss,
                                    fill=(*blend(KEY_BASE, hacc, 0.34), 255), outline=(*hacc, 235), width=2 * ss)
                draw_pill(d, mid_x + 12 * ss, by0 + 14 * ss, mid_x + 86 * ss, by0 + 38 * ss,
                          f"长 {ki['hold_ms']}", hacc, dark_text_on(ki.get("hold_cat", ki["cat"])), "bold", 10 * ss, 5 * ss)
                h_sz = fit_font_size(d, ki["hold"], "bold", 15 * ss, 12 * ss, (rx1 - mid_x) - 104 * ss)
                draw_text_left(d, mid_x + 93 * ss, by0 + 17 * ss, ki["hold"], "bold", h_sz, TXT_PRIMARY)
            else:
                # K2 / K3 compact split
                draw_pill(d, rx0 + 11 * ss, ry0 + 33 * ss, rx0 + 51 * ss, ry0 + 55 * ss,
                          "短按", kacc, dark_text_on(ki["cat"]), "bold", 10 * ss, 4 * ss)
                t_sz = fit_font_size(d, ki["tap"], "bold", 15 * ss, 12 * ss, (rx1 - rx0) - 68 * ss)
                draw_text_left(d, rx0 + 58 * ss, ry0 + 35 * ss, ki["tap"], "bold", t_sz, TXT_PRIMARY)

                hy0 = ry0 + 61 * ss
                d.rounded_rectangle([rx0 + 8 * ss, hy0, rx1 - 8 * ss, ry1 - 7 * ss],
                                    radius=6 * ss, fill=(*blend(KEY_DIM, hacc, 0.24), 255))
                draw_pill(d, rx0 + 11 * ss, hy0 + 3 * ss, rx0 + 79 * ss, hy0 + 23 * ss,
                          f"长 {ki['hold_ms']}", hacc, dark_text_on(ki.get("hold_cat", ki["cat"])), "bold", 9 * ss, 4 * ss)
                h_sz = fit_font_size(d, ki["hold"], "bold", 13 * ss, 10 * ss, (rx1 - rx0) - 96 * ss)
                draw_text_left(d, rx0 + 85 * ss, hy0 + 5 * ss, ki["hold"], "bold", h_sz, TXT_PRIMARY)
        else:
            # Single-action Dongle override (Layers 1, 2, 3)
            cx = (rx0 + rx1) / 2
            cy_mid = (ry0 + 26 * ss + ry1) / 2
            if ki.get("badge"):
                draw_pill(d, rx1 - 62 * ss, ry0 + 30 * ss, rx1 - 12 * ss, ry0 + 50 * ss,
                          ki["badge"], kacc, dark_text_on(ki["cat"]), "bold", 10 * ss, 5 * ss)
            m_max = 26 * ss if kname == "K1" else 20 * ss
            m_sz = fit_font_size(d, ki["main"], "bold", m_max, 14 * ss, (rx1 - rx0) - 28 * ss)
            draw_centered_text(d, cx, cy_mid - 10 * ss, ki["main"], "bold", m_sz, TXT_PRIMARY)
            s_sz = fit_font_size(d, ki["sub"], "reg", 13 * ss, 10 * ss, (rx1 - rx0) - 24 * ss)
            draw_centered_text(d, cx, cy_mid + 16 * ss, ki["sub"], "reg", s_sz, TXT_SUB)

    # --- Right 2x2 Virtual Combo Slots Grid (pos 64..67) ---
    cx_base = x0 + 1298 * ss
    c_gap_x = 12 * ss
    c_gap_y = 12 * ss
    c_w = (x1 - 18 * ss - cx_base - c_gap_x) / 2
    c_h = k_h

    for idx, cb in enumerate(dcfg["combos"]):
        col_i = idx % 2
        row_i = idx // 2
        rx0 = cx_base + col_i * (c_w + c_gap_x)
        ry0 = ky_top + row_i * (c_h + c_gap_y)
        rx1, ry1 = rx0 + c_w, ry0 + c_h
        is_tr = (cb["cat"] == "trans")

        if is_tr:
            d.rounded_rectangle([rx0, ry0, rx1, ry1], radius=10 * ss,
                                fill=(26, 31, 43, 240), outline=(56, 66, 86, 225), width=1 * ss)
            draw_pill(d, rx0 + 10 * ss, ry0 + 10 * ss, rx0 + 82 * ss, ry0 + 31 * ss,
                      f"{cb['id']} · {cb['pair']}", (44, 53, 70), TXT_SUB, "bold", 10 * ss, 5 * ss)
            draw_text_right(d, rx1 - 10 * ss, ry0 + 12 * ss, cb["pos"], "mono", 10 * ss, TXT_MUTED)
            draw_text_left(d, rx0 + 12 * ss, ry0 + 40 * ss, cb["main"], "bold", 14 * ss, (160, 174, 198))
            s_sz = fit_font_size(d, cb["sub"], "reg", 11 * ss, 9 * ss, c_w - 24 * ss)
            draw_text_left(d, rx0 + 12 * ss, ry0 + 66 * ss, cb["sub"], "reg", s_sz, TXT_MUTED)
        else:
            ccol = PAL[cb["cat"]]
            d.rounded_rectangle([rx0 + 2 * ss, ry0 + 4 * ss, rx1 + 2 * ss, ry1 + 5 * ss],
                                radius=10 * ss, fill=(*KEY_SHADOW, 170))
            d.rounded_rectangle([rx0, ry0, rx1, ry1], radius=10 * ss,
                                fill=(*blend(KEY_BASE, ccol, 0.20), 255),
                                outline=(*blend(ccol, (235, 240, 250), 0.20), 255), width=2 * ss)
            draw_pill(d, rx0 + 10 * ss, ry0 + 10 * ss, rx0 + 84 * ss, ry0 + 32 * ss,
                      f"{cb['id']} · {cb['pair']}", ccol, dark_text_on(cb["cat"]), "bold", 11 * ss, 5 * ss)
            draw_text_right(d, rx1 - 10 * ss, ry0 + 12 * ss, f"75ms · {cb['pos']}", "mono", 10 * ss, TXT_SUB)
            m_sz = fit_font_size(d, cb["main"], "bold", 17 * ss, 13 * ss, c_w - 24 * ss)
            draw_text_left(d, rx0 + 12 * ss, ry0 + 41 * ss, cb["main"], "bold", m_sz, TXT_PRIMARY)
            sub_style = "reg" if any(ord(ch) > 127 for ch in cb["sub"]) else "mono"
            s_sz = fit_font_size(d, cb["sub"], sub_style, 11 * ss, 9 * ss, c_w - 24 * ss)
            draw_text_left(d, rx0 + 12 * ss, ry0 + 69 * ss, cb["sub"], sub_style, s_sz, TXT_SUB)


# ==============================================================================
# Full 68-Key Layer Card Renderer (Sofle 60 keys + Integrated Dongle Dock)
# ==============================================================================
def render_layer(layer: dict, geom: dict) -> Image.Image:
    ss = 2
    W, H = 2200, 1320
    img = Image.new("RGBA", (W * ss, H * ss), (*BG_CANVAS, 255))
    d = ImageDraw.Draw(img)

    acc = PAL[layer["accent"]]

    # --- Top Header Bar ---
    d.rectangle([0, 0, W * ss, 114 * ss], fill=(22, 27, 38, 255))
    d.rectangle([0, 114 * ss, W * ss, 117 * ss], fill=(*acc, 255))

    bx0, by0, bx1, by1 = 44 * ss, 24 * ss, 174 * ss, 90 * ss
    d.rounded_rectangle([bx0, by0, bx1, by1], radius=14 * ss, fill=(*acc, 255))
    draw_centered_text(d, (bx0 + bx1) / 2, (by0 + by1) / 2, layer["pill"], "bold", 30 * ss, dark_text_on(layer["accent"]))

    t_sz = fit_font_size(d, layer["title"], "bold", 27 * ss, 21 * ss, 1580 * ss)
    draw_text_left(d, 196 * ss, 24 * ss, layer["title"], "bold", t_sz, TXT_PRIMARY)
    s_sz = fit_font_size(d, layer["subtitle"], "reg", 17 * ss, 14 * ss, 1600 * ss)
    draw_text_left(d, 196 * ss, 64 * ss, layer["subtitle"], "reg", s_sz, TXT_SUB)

    draw_text_left(d, (W - 360) * ss, 26 * ss, "SOFLE-DONGLE v1 · 1-TO-2", "mono", 15 * ss, TXT_MUTED)
    draw_text_left(d, (W - 360) * ss, 52 * ss, "ZMK 4.1 · ichika-leoneed (A)", "mono", 14 * ss, blend(acc, TXT_PRIMARY, 0.35))

    # --- Coordinate Transform: CAD mm -> High-DPI canvas pixels ---
    px_per_mm = 6.20
    gap_mm = 32.0
    total_mm_w = BOARD_W_MM * 2 + gap_mm
    origin_x_l = (W - total_mm_w * px_per_mm) / 2.0
    origin_x_r = origin_x_l + (BOARD_W_MM + gap_mm) * px_per_mm
    top_y_px = 148.0

    def cad_to_px(x_mm: float, y_mm: float, is_left: bool) -> tuple[float, float]:
        ox = origin_x_l if is_left else origin_x_r
        px = (ox + x_mm * px_per_mm) * ss
        py = (top_y_px + (BOARD_H_MM - y_mm) * px_per_mm) * ss
        return px, py

    # --- Draw Both PCB/Case Outlines + Scheme B OLED Bezels ---
    for side_name, is_left in (("left", True), ("right", False)):
        pts = [cad_to_px(x, y, is_left) for x, y in geom[side_name]["outline"]]
        pts_sh = [(x + 4 * ss, y + 8 * ss) for x, y in pts]
        d.polygon(pts_sh, fill=(10, 13, 19, 210))
        d.polygon(pts, fill=(*BG_BOARD, 255), outline=(*BD_BOARD, 255))
        d.line(pts + [pts[0]], fill=(*BD_BOARD, 255), width=3 * ss)

        ox_mm, oy_mm = geom[side_name]["oled_xy"]
        ocx, ocy = cad_to_px(ox_mm, oy_mm, is_left)
        draw_oled_bezel(d, ocx, ocy, 108 * ss, 206 * ss, layer["pill"], acc, is_left, ss)

    # --- Draw Sofle 60 Keys ---
    show_hint = (layer["id"] != 0)
    key_1u_px = int(round(17.8 * px_per_mm))

    for side_name, is_left, grid, hints in (
        ("left", True, LEFT_GRID, BASE_HINTS_L),
        ("right", False, RIGHT_GRID, BASE_HINTS_R),
    ):
        sw_map = geom[side_name]["switches"]
        key_rows = layer[side_name]
        for r_idx, row_refs in enumerate(grid):
            for c_idx, ref in enumerate(row_refs):
                kdesc = key_rows[r_idx][c_idx]
                sw = sw_map[ref]
                cx, cy = cad_to_px(sw["xy"][0], sw["xy"][1], is_left)
                wu, hu = sw["size_u"]
                kw = int(round(key_1u_px * wu))
                kh = int(round(key_1u_px * hu))
                patch = draw_keycap_patch(kw, kh, kdesc, hints[ref], show_hint, ss=ss)
                tilt = sw["tilt_deg"]
                if abs(tilt) > 0.1:
                    patch = patch.rotate(tilt, resample=Image.Resampling.BICUBIC, expand=True)
                pw, ph = patch.size
                img.alpha_composite(patch, (int(round(cx - pw / 2)), int(round(cy - ph / 2))))

    # --- Draw Rotary Encoders + Clean Inward-Routed Callout Cards ---
    center_x = (W * ss) / 2
    for side_name, is_left, enc_info in (
        ("left", True, layer["enc_left"]),
        ("right", False, layer["enc_right"]),
    ):
        ex_mm, ey_mm = geom[side_name]["encoder_xy"]
        ecx, ecy = cad_to_px(ex_mm, ey_mm, is_left)
        draw_encoder(d, ecx, ecy, 37 * ss, ss)

        card_w, card_h = 268 * ss, 86 * ss
        cx0 = (center_x - card_w - 18 * ss) if is_left else (center_x + 18 * ss)
        cy0 = 846 * ss

        aisle_x = (center_x - 36 * ss) if is_left else (center_x + 36 * ss)
        start_x = (ecx + 37 * ss) if is_left else (ecx - 37 * ss)
        d.line([(start_x, ecy), (aisle_x, ecy), (aisle_x, cy0)],
               fill=(*PAL["emerald"], 210), width=2 * ss)
        d.ellipse([aisle_x - 4 * ss, cy0 - 4 * ss, aisle_x + 4 * ss, cy0 + 4 * ss], fill=PAL["emerald"])

        d.rounded_rectangle(
            [cx0, cy0, cx0 + card_w, cy0 + card_h],
            radius=10 * ss,
            fill=(26, 33, 46, 248),
            outline=(*PAL["emerald"], 225),
            width=2 * ss,
        )
        draw_text_left(d, cx0 + 14 * ss, cy0 + 8 * ss, enc_info[0], "bold", 15 * ss, PAL["emerald"])
        draw_text_left(d, cx0 + 14 * ss, cy0 + 34 * ss, enc_info[1], "reg", 14 * ss, TXT_PRIMARY)
        draw_text_left(d, cx0 + 14 * ss, cy0 + 57 * ss, enc_info[2], "reg", 14 * ss, TXT_SUB)

    # --- Integrated Bottom Mini-Mac Dongle Control Dock ---
    draw_dongle_dock(d, layer, 954, W, ss)

    # --- Bottom Legend & Notes Strip ---
    draw_footer_legend(d, W, H, 1206, layer["notes"], ss)

    return img.convert("RGB").resize((W, H), Image.Resampling.LANCZOS)


def main():
    geom = load_geometry()

    hero = render_dongle_controls_hero()
    hero_path = OUT_DIR / "keymap_dongle_controls.png"
    hero.save(hero_path, optimize=True)
    print(f"Saved {hero_path} ({hero.size[0]}x{hero.size[1]})")

    rendered_layers = []
    for layer in LAYERS:
        im = render_layer(layer, geom)
        out_path = OUT_DIR / layer["slug"]
        im.save(out_path, optimize=True)
        print(f"Saved {out_path} ({im.size[0]}x{im.size[1]})")
        rendered_layers.append(im)

    # Build combined 6-card vertical cheat-sheet poster (Dongle Hero + Layers 0..4)
    all_cards = [hero, *rendered_layers]
    pad = 24
    pw = all_cards[0].size[0]
    ph = sum(im.size[1] for im in all_cards) + pad * (len(all_cards) - 1)
    poster = Image.new("RGB", (pw, ph), BG_CANVAS)
    y = 0
    for im in all_cards:
        poster.paste(im, (0, y))
        y += im.size[1] + pad
    poster_path = OUT_DIR / "keymap_all_layers.png"
    poster.save(poster_path, optimize=True)
    print(f"Saved {poster_path} ({poster.size[0]}x{poster.size[1]})")


if __name__ == "__main__":
    main()
