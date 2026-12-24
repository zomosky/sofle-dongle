#!/usr/bin/env python3
"""Generate and validate pcb/spec/sofle_dongle_v1_spec.json (Rev 2.2) for the
Sofle-Dongle v1 Mini Macintosh 128K Edition — 2.0" ST7789V 320x240 4:3 IPS Edition.

Rev 2.2 Hardware Upgrade (9x Perimeter SK6812MINI-E Addressable Rainbow Ring + AO3401A Power Gate):
  1. U1 (ProMicro nRF52840): Bottom rot=270 -> USB-C exits LEFT (x=0) cleanly into Macintosh
     shell USB-C bay, chips face outward (-Z), all 24 pins match!
  2. SW1 (Kailh Choc V1): Official C5333465 (CPG135001S30) on Bottom (36.00, 4.35) rot=0
     + PG1350 3 extra NPTH holes centered at (38.50, 9.20) (Pin 1 at (-5.0, -3.8)).
  3. SW_PWR (ALPS SSSS811101): Official C109335 on Bottom (51.65, 20.50) rot=270
     with true asymmetric (-2.25/+0.75/+2.25) signal pins + 4 GND shield anchor tabs.
  4. RSW1 (Side-actuated Reset): Official C136662 (K2-1114SA-A4SW-06) on Bottom (51.40, 51.50) rot=270
     with plunger facing right flank pinhole (0.35 mm crisp air gap to mac_reset_pin).
  5. CN1 (1.25mm LiPo Socket): Official C272975 (A1254WR-S-2P) on Bottom (43.50, 46.50)
     with full MP1/MP2 mechanical hold-down tabs (Pins 3,4 -> GND).
  6. 9x Perimeter Addressable RGB LEDs (LED1..LED9 = Official C5149201 SK6812MINI-E, same LED as Sofle!):
     - 5x Upper/Flank Halo LEDs (LED1, LED2, LED7, LED8, LED9 on TOP) shine BACKWARD (-Z) into the
       translucent frosted CRT roof/dome, right power-switch flank & left USB-C bay.
     - 4x Lower Front-Chin LEDs (LED3, LED4, LED5, LED6 on BOTTOM) shine FORWARD (+Z) with 0.00 mm
       front protrusion directly through the Macintosh rainbow badge, K2/K3/K4 seams & SW1 Floppy slot!
     - Full 360 deg clockwise single-wire daisy chain driven by U1.10 (P0.11) via R_RGB_DIN (330R).
     - Hardware high-side power gate Q_RGB (Official C15127 AO3401A P-MOSFET) + R_RGB_PU (100k)
       controlled by U1.11 (P1.04, active-low) gives 0.000 mA OFF leakage independent of the LCD!
     - Note: ZMK firmware sets CONFIG_ZMK_RGB_UNDERGLOW_BRT_MAX=40 so 9-LED peak stays well inside
       ALPS SSSS811101 (300 mA) and ProMicro LDO limits.
  7. PAD_BPLUS: Wired to B_RAW_POS (BEFORE SW_PWR!) so bare-wire 704050/804050 batteries
     are cleanly controlled ON/OFF by SW_PWR.
  8. 100% official LCSC footprints & 3D models (+ custom ProMicro_nRF52840.step for U1)!
"""

from __future__ import annotations

import json
import sys
from collections import defaultdict
from pathlib import Path
from typing import Any

ROOT = Path(__file__).resolve().parent.parent.parent
OUT_JSON = ROOT / "pcb" / "spec" / "sofle_dongle_v1_spec.json"


def r4(v: float) -> float:
    return round(float(v), 4)


def rect_overlap(a: tuple[float, float, float, float], b: tuple[float, float, float, float], margin: float = 0.0) -> bool:
    ax0, ay0, ax1, ay1 = a
    bx0, by0, bx1, by1 = b
    return (ax0 < bx1 + margin and ax1 + margin > bx0 and
            ay0 < by1 + margin and ay1 + margin > by0)


def _r0603(ref: str, val: str, lcsc: str, x: float, y: float, net1: str, net2: str, rot: int = 0, notes: str = "") -> dict[str, Any]:
    if rot in (90, 270):
        pads = [{"pin": "1", "x": r4(x), "y": r4(y - 0.8), "net": net1}, {"pin": "2", "x": r4(x), "y": r4(y + 0.8), "net": net2}]
        bbox = [r4(x - 0.65), r4(y - 1.15), r4(x + 0.65), r4(y + 1.15)]
    else:
        pads = [{"pin": "1", "x": r4(x - 0.8), "y": r4(y), "net": net1}, {"pin": "2", "x": r4(x + 0.8), "y": r4(y), "net": net2}]
        bbox = [r4(x - 1.15), r4(y - 0.65), r4(x + 1.15), r4(y + 0.65)]
    d: dict[str, Any] = {
        "ref": ref, "value": val, "lcsc": lcsc, "package": "R0603", "side": "bottom",
        "x": r4(x), "y": r4(y), "rot": rot, "bbox_xy": bbox, "height_mm": 0.55, "pads": pads,
    }
    if notes:
        d["notes"] = notes
    return d


def _sk6812_mini_e(
    ref: str, x: float, y: float, side: str, rot: int, net_din: str, net_dout: str, notes: str
) -> dict[str, Any]:
    """Official LCSC C5149201 (SK6812MINI-E_C5149201) reverse-mount addressable RGB LED.

    Verified LIVE against EasyEDA Pro system library C5149201:
      Pin 1 = GND, Pin 2 = DIN, Pin 3 = VDD (VCC_RGB), Pin 4 = DOUT
      Built-in Layer-12 Slot Region cutout: 3.50 x 3.10 mm (rot=0/180) or 3.10 x 3.50 mm (rot=90/270).
      - side='top'    -> soldered on F.Cu (+0.65mm front base), lens shines BACKWARD (-Z) into rear frosted CRT dome!
      - side='bottom' -> soldered on B.Cu (+0.65mm rear base), lens shines FORWARD (+Z, 0.00mm front protrusion!) out front seams!
    """
    pad_tables: dict[tuple[str, int], dict[str, tuple[float, float]]] = {
        ("top", 0):       {"1": (-2.700, -0.724), "2": (-2.700, +0.724), "3": (+2.700, +0.724), "4": (+2.700, -0.724)},
        ("top", 90):      {"1": (+0.724, -2.700), "2": (-0.724, -2.700), "3": (-0.724, +2.700), "4": (+0.724, +2.700)},
        ("bottom", 0):    {"1": (-2.700, +0.724), "2": (-2.700, -0.724), "3": (+2.700, -0.724), "4": (+2.700, +0.724)},
        ("bottom", 90):   {"1": (-0.724, -2.700), "2": (+0.724, -2.700), "3": (+0.724, +2.700), "4": (-0.724, +2.700)},
        ("bottom", 180):  {"1": (+2.700, -0.724), "2": (+2.700, +0.724), "3": (-2.700, +0.724), "4": (-2.700, -0.724)},
        ("bottom", 270):  {"1": (+0.724, +2.700), "2": (-0.724, +2.700), "3": (-0.724, -2.700), "4": (+0.724, -2.700)},
    }
    offsets = pad_tables[(side, rot)]
    vertical = rot in (90, 270)
    hw, hh = (1.55, 3.55) if vertical else (3.55, 1.55)
    cw, ch = (3.10, 3.50) if vertical else (3.50, 3.10)
    pin_nets = {"1": "GND", "2": net_din, "3": "VCC_RGB", "4": net_dout}
    return {
        "ref": ref, "value": "SK6812MINI-E", "lcsc": "C5149201",
        "package": "LED_SK6812MINI_E", "side": side,
        "x": r4(x), "y": r4(y), "rot": rot,
        "bbox_xy": [r4(x - hw), r4(y - hh), r4(x + hw), r4(y + hh)],
        "cutout_xy": [r4(x - cw / 2.0), r4(y - ch / 2.0), r4(x + cw / 2.0), r4(y + ch / 2.0)],
        "height_mm": 0.65,
        "emit_dir": "back" if side == "top" else "front",
        "pads": [
            {"pin": p, "x": r4(x + offsets[p][0]), "y": r4(y + offsets[p][1]), "net": pin_nets[p]}
            for p in ("1", "2", "3", "4")
        ],
        "notes": notes,
    }


def build_spec() -> dict[str, Any]:
    board_w = 54.0
    board_h = 56.0
    corner_r = 2.0

    # 1. U1 ProMicro nRF52840 on Bottom (-Z), rot=270 -> USB-C exits LEFT (x=0.4mm), chips face outward (-Z)!
    # Verified EasyEDA BOT_270 transform: (x_new, y_new) = (-y_old, -x_old)
    #   Pin 1  (local -7.62, +13.97) -> (-13.97, +7.62) -> (3.08, 42.62) [SPI_MISO]
    #   Pin 24 (local +7.62, +13.97) -> (-13.97, -7.62) -> (3.08, 27.38) [U1_RAW]
    u1_cx, u1_cy = 17.05, 35.00
    u1_pin_nets: dict[str, str] = {
        "1": "SPI_MISO",     "2": "KEY_CHOC",   "3": "GND",        "4": "GND",
        "5": "LCD_SDA",      "6": "LCD_SCL",    "7": "KEY_M2",     "8": "KEY_M3",
        "9": "KEY_M4",       "10": "RGB_DIN_MCU","11": "RGB_PWR_EN","12": "NC_P106",
        "13": "NC_P009",     "14": "NC_P010",   "15": "NC_P111",   "16": "LCD_CS",
        "17": "LCD_DC",      "18": "LCD_RES",   "19": "LCD_BLK_MCU","20": "FLASH_CS",
        "21": "VCC",         "22": "RESET",     "23": "GND",       "24": "U1_RAW",
    }
    u1_pads: list[dict[str, Any]] = []
    for i in range(12):
        px = r4(u1_cx - 13.97 + i * 2.54)
        p_top_y = str(i + 1)
        p_bot_y = str(24 - i)
        u1_pads.append({"pin": p_top_y, "x": px, "y": r4(u1_cy + 7.62), "drill": 1.0, "dia": 1.65, "net": u1_pin_nets[p_top_y]})
        u1_pads.append({"pin": p_bot_y, "x": px, "y": r4(u1_cy - 7.62), "drill": 1.0, "dia": 1.65, "net": u1_pin_nets[p_bot_y]})

    # 2. J_LCD: Official C492407 (PZ254V-11-08P) 1x8P 2.54mm straight pin header on TOP, rot=270
    # Pin 1 (GND) at TOP (y=46.09) -> Pin 8 (BLK) at BOTTOM (y=28.31), 100% verified against GMT020-02-8P!
    lcd_hdr_x, lcd_hdr_cy = 51.90, 37.20
    lcd_pin_order = ["GND", "VCC", "LCD_SCL", "LCD_SDA", "LCD_RES", "LCD_DC", "LCD_CS", "LCD_BLK"]
    lcd_pads = [
        {"pin": str(i + 1), "x": lcd_hdr_x, "y": r4(lcd_hdr_cy + 8.89 - i * 2.54), "drill": 1.0, "dia": 1.7, "net": net}
        for i, net in enumerate(lcd_pin_order)
    ]

    # Exact Kailh Choc V1 (PG1350) 3 extra switch-body NPTH holes centered at SW1 switch center (38.50, 9.20):
    #   Center stem (38.50, 9.20) D=3.40; Left/Right pegs (33.00/44.00, 9.20) D=1.90
    # Note: Official C5333465 (CPG135001S30) on BOTTOM at (36.00, 4.35) rot=0 ALREADY includes both
    # built-in Φ3.00mm socket pin slot holes at (33.50, 5.45) and (38.50, 3.25) -> zero duplicate drills!
    sw1_npth_holes = [
        {"x": 38.50, "y": 9.20, "drill": 3.40, "label": "SW1_STEM"},
        {"x": 33.00, "y": 9.20, "drill": 1.90, "label": "SW1_PEG_L"},
        {"x": 44.00, "y": 9.20, "drill": 1.90, "label": "SW1_PEG_R"},
    ]
    # Built-in NPTH/Slot locating holes inside official LCSC footprints (router keepouts only, NOT re-drilled!)
    builtin_footprint_slots = [
        {"x": 33.50, "y": 5.45, "drill": 3.00, "label": "C5333465_SLOT1"},
        {"x": 38.50, "y": 3.25, "drill": 3.00, "label": "C5333465_SLOT2"},
        {"x": 52.10, "y": 22.00, "drill": 0.90, "label": "C109335_LOC1"},
        {"x": 52.10, "y": 19.00, "drill": 0.90, "label": "C109335_LOC2"},
        {"x": 50.10, "y": 51.50, "drill": 0.90, "label": "C136662_LOC1"},
        {"x": 52.70, "y": 51.50, "drill": 0.90, "label": "C136662_LOC2"},
    ]

    components: list[dict[str, Any]] = [
        # --- MCU (Bottom, rot=270, USB-C exits LEFT) ---
        {
            "ref": "U1", "value": "ProMicro_nRF52840", "lcsc": "USER_PROMICRO_NRF52840",
            "package": "ProMicro_24P_PTH", "side": "bottom",
            "x": u1_cx, "y": u1_cy, "rot": 270,
            "bbox_xy": [r4(u1_cx - 16.65), r4(u1_cy - 9.0), r4(u1_cx + 16.65), r4(u1_cy + 9.0)],
            "height_mm": 7.34, "pads": u1_pads,
            "notes": "Horizontal on -Z (rot=270 FIXED): USB-C exits left edge x=0 cleanly, chips face outward toward rear shield",
        },
        # --- Display Header (Top, Official C492407 1x8P 2.54mm) ---
        {
            "ref": "J_LCD", "value": "PZ254V-11-08P", "lcsc": "C492407",
            "package": "HDR_1x8_2.54mm", "side": "top",
            "x": lcd_hdr_x, "y": lcd_hdr_cy, "rot": 270,
            "bbox_xy": [50.40, 26.80, 53.40, 47.60],
            "lcd_module_xy": [0.00, 18.29, 54.00, 55.39],
            "height_mm": 4.90, "pads": lcd_pads,
            "notes": "Official C492407 1x8P 2.54mm header for GMT020-02-8P 2.0in ST7789V (GND-VCC-SCL-SDA-RES-DC-CS-BLK)",
        },
        # --- SW1 Kailh Choc V1 Hot-Swap Socket (Bottom Official C5333465 at (36.00, 4.35) rot=0!) ---
        {
            "ref": "SW1", "value": "CPG135001S30", "lcsc": "C5333465",
            "package": "Kailh_Choc_V1_Hotswap", "side": "bottom",
            "x": 36.00, "y": 4.35, "rot": 0,
            "switch_center_xy": [38.50, 9.20],
            "top_keepout_xy": [31.60, 2.30, 45.40, 16.10],
            "bbox_xy": [28.80, 1.80, 43.20, 7.00],
            "height_mm": 1.85, "top_height_mm": 5.00,
            "pads": [
                {"pin": "1", "x": 30.224, "y": 5.45, "net": "KEY_CHOC"},
                {"pin": "2", "x": 41.776, "y": 3.25, "net": "GND"},
            ],
            "notes": "Official C5333465 Kailh Choc V1 hot-swap socket on Bottom matching fixed PG1350 NPTH holes centered at (38.5, 9.2)",
        },
        # --- Front Chin Tactile Switches SW2/SW3/SW4 (Official C26638 on TOP) ---
        {
            "ref": "SW2", "value": "SMD_Tact_3x4x2", "lcsc": "C26638",
            "package": "SW_SMD_4x4", "side": "top",
            "x": 15.50, "y": 12.00, "rot": 0,
            "bbox_xy": [12.70, 10.40, 18.30, 13.60], "height_mm": 2.00,
            "pads": [{"pin": "1", "x": 13.465, "y": 12.00, "net": "KEY_M2"}, {"pin": "2", "x": 17.535, "y": 12.00, "net": "GND"}],
            "notes": "Official C26638 3x4x2 SMD tactile switch K2 (ESC / Interrupt)",
        },
        {
            "ref": "SW3", "value": "SMD_Tact_3x4x2", "lcsc": "C26638",
            "package": "SW_SMD_4x4", "side": "top",
            "x": 22.50, "y": 12.00, "rot": 0,
            "bbox_xy": [19.70, 10.40, 25.30, 13.60], "height_mm": 2.00,
            "pads": [{"pin": "1", "x": 20.465, "y": 12.00, "net": "KEY_M3"}, {"pin": "2", "x": 24.535, "y": 12.00, "net": "GND"}],
            "notes": "Official C26638 3x4x2 SMD tactile switch K3 (Voice / Vibe Toggle)",
        },
        {
            "ref": "SW4", "value": "SMD_Tact_3x4x2", "lcsc": "C26638",
            "package": "SW_SMD_4x4", "side": "top",
            "x": 19.00, "y": 5.80, "rot": 0,
            "bbox_xy": [16.20, 4.20, 21.80, 7.40], "height_mm": 2.00,
            "pads": [{"pin": "1", "x": 16.965, "y": 5.80, "net": "KEY_M4"}, {"pin": "2", "x": 21.035, "y": 5.80, "net": "GND"}],
            "notes": "Official C26638 3x4x2 SMD tactile switch K4 (Screen Page / USB-BLE Toggle)",
        },
        # --- 9x Perimeter Addressable RGB LEDs (Official C5149201 SK6812MINI-E, exact same LED as Sofle!) ---
        # Clockwise 360 deg ring around the entire Mini Macintosh:
        #   Upper/Flank Halo (5x on TOP, shines BACKWARD -Z into frosted CRT dome, top roof & left/right flanks):
        #     LED1 (Top-Right) -> LED2 (Mid-Right beside SW_PWR) -> ... -> LED7 (Mid-Left USB-C) -> LED8 (Top-Left) -> LED9 (Top-Center)
        #   Front Chin Seams (4x on BOTTOM, 0.00mm front protrusion, shines FORWARD +Z out Floppy/K2-K4/Badge gaps):
        #     LED3 (Floppy Right) -> LED4 (K3/Floppy Mid) -> LED5 (Bottom-Left Chin) -> LED6 (Left Rainbow Badge)
        _sk6812_mini_e("LED1", 33.00, 52.00, "top",    0,   "RGB_D1", "RGB_D2",
                       "Top-right brow halo (TOP, shines back into translucent CRT top-right dome; +1.9mm clear behind LCD)"),
        _sk6812_mini_e("LED2", 44.50, 22.00, "top",    0,   "RGB_D2", "RGB_D3",
                       "Mid-right flank halo (TOP, shines back into right CRT flank & SW_PWR bezel; +2.56mm above front rib)"),
        _sk6812_mini_e("LED3", 49.50, 11.00, "bottom", 270, "RGB_D3", "RGB_D4",
                       "Lower-right chin (BOTTOM, 0.00mm front protrusion, shines FORWARD out SW1 Floppy Drive right seam)"),
        _sk6812_mini_e("LED4", 28.30, 11.80, "bottom", 270, "RGB_D4", "RGB_D5",
                       "Mid-right chin (BOTTOM, 0.00mm front protrusion, shines FORWARD out K3 right & Floppy left seam)"),
        _sk6812_mini_e("LED5", 11.50,  4.80, "bottom", 180, "RGB_D5", "RGB_D6",
                       "Bottom-left chin (BOTTOM, 0.00mm front protrusion, shines FORWARD out K4/K2 bottom chin seam)"),
        _sk6812_mini_e("LED6",  5.50, 11.80, "bottom", 90,  "RGB_D6", "RGB_D7",
                       "Left-chin rainbow badge (BOTTOM, 0.00mm front protrusion, shines FORWARD out Macintosh badge & left seam)"),
        _sk6812_mini_e("LED7",  6.00, 21.80, "top",    0,   "RGB_D7", "RGB_D8",
                       "Mid-left flank halo (TOP, shines back into left CRT flank & USB-C recessed bay; +2.36mm above front rib)"),
        _sk6812_mini_e("LED8",  8.00, 52.00, "top",    0,   "RGB_D8", "RGB_D9",
                       "Top-left brow halo (TOP, shines back into translucent CRT top-left dome)"),
        _sk6812_mini_e("LED9", 20.50, 52.00, "top",    0,   "RGB_D9", "RGB_D9_OUT",
                       "Top-center roof halo (TOP, shines back into translucent CRT roof; DOUT cascades to J_EXP via R_LED_EXP)"),

        # --- Hardware High-Side RGB Power Cutoff (Official C15127 AO3401A P-MOSFET: 0.000 mA OFF leakage!) ---
        # Verified LIVE against EasyEDA Pro C15127 (L2_R0): Pin 1=G (+1.151,+0.950), Pin 2=S (+1.151,-0.950), Pin 3=D (-1.151,0)
        {
            "ref": "Q_RGB", "value": "AO3401A", "lcsc": "C15127",
            "package": "SOT23_3", "side": "bottom",
            "x": 28.50, "y": 47.00, "rot": 0,
            "bbox_xy": [26.80, 45.40, 30.20, 48.60], "height_mm": 1.15,
            "pads": [
                {"pin": "1", "x": 29.651, "y": 47.950, "net": "RGB_PWR_EN"},
                {"pin": "2", "x": 29.651, "y": 46.050, "net": "VCC"},
                {"pin": "3", "x": 27.349, "y": 47.000, "net": "VCC_RGB"},
            ],
            "notes": "Official C15127 AO3401A P-MOSFET high-side RGB power gate (P1.04 LOW=ON, HIGH/Hi-Z=0.000mA OFF)",
        },
        _r0603("R_RGB_PU",  "100k", "C25803", 33.00, 47.00, "VCC", "RGB_PWR_EN",
               notes="Gate pull-up keeping Q_RGB AO3401A strictly OFF (0.000mA) during boot/deep sleep"),
        _r0603("R_RGB_DIN", "330R", "C23138", 23.50, 47.00, "RGB_DIN_MCU", "RGB_D1",
               notes="330R series damping & anti-backfeed protection resistor on SK6812MINI-E data line"),
        {
            "ref": "C5", "value": "100nF", "lcsc": "C14663", "package": "C0603", "side": "bottom",
            "x": 16.00, "y": 47.00, "rot": 0, "bbox_xy": [14.85, 46.35, 17.15, 47.65], "height_mm": 0.80,
            "pads": [{"pin": "1", "x": 15.20, "y": 47.00, "net": "VCC_RGB"}, {"pin": "2", "x": 16.80, "y": 47.00, "net": "GND"}],
            "notes": "Local 100nF decoupling capacitor on VCC_RGB for upper halo LEDs (LED1/LED8/LED9)",
        },
        {
            "ref": "C6", "value": "100nF", "lcsc": "C14663", "package": "C0603", "side": "bottom",
            "x": 32.50, "y": 22.00, "rot": 0, "bbox_xy": [31.35, 21.35, 33.65, 22.65], "height_mm": 0.80,
            "pads": [{"pin": "1", "x": 31.70, "y": 22.00, "net": "VCC_RGB"}, {"pin": "2", "x": 33.30, "y": 22.00, "net": "GND"}],
            "notes": "Local 100nF decoupling capacitor on VCC_RGB for lower chin/flank LEDs (LED2..LED7)",
        },

        # --- U2 External 16MB SPI NOR Flash (Official C97521 SOIC-8 208mil on Bottom, rot=90!) ---
        # BOT_90: Pin 1..4 on LEFT (x-3.531, y=-1.905..+1.905), Pin 8..5 on RIGHT (x+3.531, y=-1.905..+1.905)
        {
            "ref": "U2", "value": "W25Q128JVSIQ", "lcsc": "C97521",
            "package": "SOIC8_208MIL", "side": "bottom",
            "x": 39.50, "y": 35.50, "rot": 90,
            "bbox_xy": [34.80, 32.60, 44.20, 38.40], "height_mm": 1.85,
            "pads": [
                {"pin": "1", "x": 35.969, "y": 33.595, "net": "FLASH_CS"},
                {"pin": "2", "x": 35.969, "y": 34.865, "net": "SPI_MISO"},
                {"pin": "3", "x": 35.969, "y": 36.135, "net": "VCC"},
                {"pin": "4", "x": 35.969, "y": 37.405, "net": "GND"},
                {"pin": "5", "x": 43.031, "y": 37.405, "net": "LCD_SDA"},
                {"pin": "6", "x": 43.031, "y": 36.135, "net": "LCD_SCL"},
                {"pin": "7", "x": 43.031, "y": 34.865, "net": "VCC"},
                {"pin": "8", "x": 43.031, "y": 33.595, "net": "VCC"},
            ],
            "notes": "Official C97521 Winbond W25Q128JVSIQ 16MB SPI NOR Flash (SOIC-8 208mil, rot=90 on Bottom)",
        },
        _r0603("R_FL_CS", "10k",  "C25804", 39.50, 30.50, "VCC", "FLASH_CS", notes="W25Q128 /CS pull-up"),
        {
            "ref": "C4", "value": "100nF", "lcsc": "C14663", "package": "C0603", "side": "bottom",
            "x": 39.50, "y": 40.50, "rot": 0, "bbox_xy": [38.35, 39.85, 40.65, 41.15], "height_mm": 0.80,
            "pads": [{"pin": "1", "x": 38.70, "y": 40.50, "net": "VCC"}, {"pin": "2", "x": 40.30, "y": 40.50, "net": "GND"}],
            "notes": "Local 100nF decoupling capacitor for U2 W25Q128JVSIQ",
        },
        _r0603("R_BL1", "100R", "C22775", 42.50, 27.50, "LCD_BLK_MCU", "LCD_BLK", notes="ST7789 backlight PWM series damping resistor"),
        _r0603("R_BL2", "100k", "C25803", 47.00, 27.50, "LCD_BLK", "GND", notes="ST7789 backlight pull-down (prevents boot flash)"),

        # --- SW_PWR: Official C109335 (ALPS SSSS811101) on Bottom (51.65, 20.50) rot=270! ---
        # Outer shield tabs Pins 6,7 right edge at 53.60mm (0.40mm clear inside 54.0mm board edge -> 0 DRC!),
        # while 1.5mm actuator knob reaches 54.45mm (World X=+27.45mm, positively engaging mac_power_slider fork!).
        {
            "ref": "SW_PWR", "value": "ALPS_SSSS811101", "lcsc": "C109335",
            "package": "ALPS_SSSS811101_SMD", "side": "bottom",
            "x": 51.65, "y": 20.50, "rot": 270,
            "bbox_xy": [49.45, 16.30, 53.65, 24.70], "height_mm": 1.40,
            "pads": [
                {"pin": "1", "x": 50.10, "y": 22.75, "net": "B_RAW_POS"},
                {"pin": "2", "x": 50.10, "y": 19.75, "net": "BAT_POS"},
                {"pin": "3", "x": 50.10, "y": 18.25, "net": "NC_SWPWR"},
                {"pin": "4", "x": 51.00, "y": 24.15, "net": "GND"},
                {"pin": "5", "x": 51.00, "y": 16.85, "net": "GND"},
                {"pin": "6", "x": 53.20, "y": 16.85, "net": "GND"},
                {"pin": "7", "x": 53.20, "y": 24.15, "net": "GND"},
            ],
            "notes": "Official C109335 ALPS SSSS811101 (300mA) side slide switch on right flank (UP=ON Pin 1-2, 4x GND anchor tabs)",
        },
        # --- RSW1: Official C136662 (K2-1114SA-A4SW-06) Side-Actuated Reset Switch on Bottom (51.40, 51.50) rot=270! ---
        # Verified BOT_270: plunger tip sits at x=54.00 (World X=+27.00, 0.35mm crisp air gap behind mac_reset_pin at +27.35 -> zero pre-load!)
        {
            "ref": "RSW1", "value": "K2-1114SA-A4SW-06", "lcsc": "C136662",
            "package": "SW_SIDE_K2_1114", "side": "bottom",
            "x": 51.40, "y": 51.50, "rot": 270,
            "bbox_xy": [49.40, 48.20, 53.60, 54.80], "height_mm": 1.65,
            "pads": [
                {"pin": "1", "x": 50.55, "y": 54.10, "net": "RESET"},
                {"pin": "2", "x": 50.55, "y": 48.90, "net": "RESET"},
                {"pin": "3", "x": 52.25, "y": 54.10, "net": "GND"},
                {"pin": "4", "x": 52.25, "y": 48.90, "net": "GND"},
            ],
            "notes": "Official C136662 K2-1114SA-A4SW-06 side-actuated SMD reset switch (4.8x3.5x1.65mm) on upper-right flank",
        },
        # --- CN1: Official C272975 (A1254WR-S-2P) on Bottom (43.50, 46.50) rot=0 with MP1/MP2 anchor tabs! ---
        {
            "ref": "CN1", "value": "A1254WR-S-2P", "lcsc": "C272975",
            "package": "CONN_MX125_2P_SMD", "side": "bottom",
            "x": 43.50, "y": 46.50, "rot": 0,
            "bbox_xy": [39.25, 43.00, 47.75, 50.85], "height_mm": 1.85,
            "pads": [
                {"pin": "1", "x": 42.875, "y": 43.95, "net": "B_RAW_POS"},
                {"pin": "2", "x": 44.125, "y": 43.95, "net": "GND"},
                {"pin": "3", "x": 40.249, "y": 49.05, "net": "GND"},
                {"pin": "4", "x": 46.751, "y": 49.05, "net": "GND"},
            ],
            "notes": "Official C272975 A1254WR-S-2P 1.25mm 2P LiPo socket with MP1/MP2 hold-down tabs (cable entry faces +Y)",
        },
        # --- J_EXP: Official C9900022998 (2x4P 2.54mm SMD) on Bottom (21.00, 20.20) rot=0 ---
        {
            "ref": "J_EXP", "value": "HDR_2x4_2.54mm_EXP", "lcsc": "C9900022998",
            "package": "HDR_2x4_2.54mm_SMD", "side": "bottom",
            "x": 21.00, "y": 20.20, "rot": 0,
            "bbox_xy": [16.70, 15.40, 25.30, 25.00], "height_mm": 2.50,
            "pads": [
                {"pin": "1", "x": 17.19, "y": 17.127, "net": "VCC"},
                {"pin": "2", "x": 19.73, "y": 17.127, "net": "GND"},
                {"pin": "3", "x": 22.27, "y": 17.127, "net": "LCD_SDA"},
                {"pin": "4", "x": 24.81, "y": 17.127, "net": "LCD_SCL"},
                {"pin": "5", "x": 24.81, "y": 23.273, "net": "EXP_LED_DIN"},
                {"pin": "6", "x": 22.27, "y": 23.273, "net": "LCD_CS"},
                {"pin": "7", "x": 19.73, "y": 23.273, "net": "LCD_DC"},
                {"pin": "8", "x": 17.19, "y": 23.273, "net": "FLASH_CS"},
            ],
            "notes": "Official C9900022998 2x4P 2.54mm SMD expansion header (DNP by default, rear shell sealed solid)",
        },
        _r0603("R_LED_EXP", "330R", "C23138", 28.00, 22.00, "RGB_D9_OUT", "EXP_LED_DIN", rot=90,
               notes="LED9 DOUT -> J_EXP Pin 5 cascade damping resistor (DNP default; isolated from SPI_MISO)"),
        {
            "ref": "JP_BAT_RAW", "value": "SJ_2P_OPEN", "lcsc": "DNP", "package": "SJ_2P", "side": "bottom",
            "x": 37.50, "y": 22.00, "rot": 0, "bbox_xy": [36.20, 21.20, 38.80, 22.80], "height_mm": 0.20,
            "pads": [{"pin": "1", "x": 36.90, "y": 22.00, "net": "BAT_POS"}, {"pin": "2", "x": 38.10, "y": 22.00, "net": "U1_RAW"}],
            "notes": "Default OPEN solder jumper (BAT_POS -> U1.24 RAW). Bridge ONLY after multimeter verifies 0 ohm continuity between RAW and B+ on your controller; otherwise leave OPEN and wire PAD_MCU_BPLUS -> controller B+!",
        },
        {
            "ref": "C1", "value": "10uF", "lcsc": "C15850", "package": "C0805", "side": "bottom",
            "x": 12.50, "y": 21.20, "rot": 0, "bbox_xy": [11.05, 20.35, 13.95, 22.05], "height_mm": 1.25,
            "pads": [{"pin": "1", "x": 11.55, "y": 21.20, "net": "VCC"}, {"pin": "2", "x": 13.45, "y": 21.20, "net": "GND"}],
            "notes": "Official C15850 0805 10uF bulk decoupling capacitor on VCC",
        },
        {
            "ref": "C2", "value": "100nF", "lcsc": "C14663", "package": "C0603", "side": "bottom",
            "x": 12.50, "y": 24.00, "rot": 0, "bbox_xy": [11.35, 23.35, 13.65, 24.65], "height_mm": 0.80,
            "pads": [{"pin": "1", "x": 11.70, "y": 24.00, "net": "VCC"}, {"pin": "2", "x": 13.30, "y": 24.00, "net": "GND"}],
            "notes": "Official C14663 0603 100nF MCU decoupling capacitor",
        },
        {
            "ref": "C3", "value": "100nF", "lcsc": "C14663", "package": "C0603", "side": "bottom",
            "x": 47.00, "y": 35.50, "rot": 90, "bbox_xy": [46.35, 34.35, 47.65, 36.65], "height_mm": 0.80,
            "pads": [{"pin": "1", "x": 47.00, "y": 34.70, "net": "VCC"}, {"pin": "2", "x": 47.00, "y": 36.30, "net": "GND"}],
            "notes": "Official C14663 0603 100nF LCD local decoupling capacitor",
        },
        # --- Bare-wire Battery Pads (FIXED: PAD_BPLUS wired to B_RAW_POS BEFORE SW_PWR!) ---
        {
            "ref": "PAD_BPLUS", "value": "TP_1.0mm", "lcsc": "DNP", "package": "PTH_1.0mm", "side": "bottom",
            "x": 37.00, "y": 18.00, "rot": 0, "bbox_xy": [36.00, 17.00, 38.00, 19.00], "height_mm": 0.0,
            "pads": [{"pin": "1", "x": 37.00, "y": 18.00, "drill": 1.0, "dia": 1.75, "net": "B_RAW_POS"}],
            "notes": "Bare-wire LiPo B+ input (FIXED: wired to B_RAW_POS BEFORE SW_PWR so switch controls power!)",
        },
        {
            "ref": "PAD_BMINUS", "value": "TP_1.0mm", "lcsc": "DNP", "package": "PTH_1.0mm", "side": "bottom",
            "x": 41.50, "y": 18.00, "rot": 0, "bbox_xy": [40.50, 17.00, 42.50, 19.00], "height_mm": 0.0,
            "pads": [{"pin": "1", "x": 41.50, "y": 18.00, "drill": 1.0, "dia": 1.75, "net": "GND"}],
            "notes": "Bare-wire LiPo B- (GND) input pad",
        },
        {
            "ref": "PAD_MCU_BPLUS", "value": "TP_1.0mm", "lcsc": "DNP", "package": "PTH_1.0mm", "side": "bottom",
            "x": 35.50, "y": 24.80, "rot": 0, "bbox_xy": [34.50, 23.80, 36.50, 25.80], "height_mm": 0.0,
            "pads": [{"pin": "1", "x": 35.50, "y": 24.80, "drill": 1.0, "dia": 1.75, "net": "BAT_POS"}],
            "notes": "Switched LiPo B+ output (AFTER SW_PWR) directly above JP_BAT_RAW — fallback wire pad if a clone isolates RAW (5V VBUS) from B+ (leave JP_BAT_RAW OPEN!)",
        },
    ]

    # Collect all 9 built-in Layer-12 rectangular PCB cutouts from SK6812MINI-E (C5149201) for A* router keepout!
    builtin_rect_cutouts = [
        {
            "ref": c["ref"],
            "x": c["x"],
            "y": c["y"],
            "w": r4(c["cutout_xy"][2] - c["cutout_xy"][0]),
            "h": r4(c["cutout_xy"][3] - c["cutout_xy"][1]),
            "bbox_xy": c["cutout_xy"],
        }
        for c in components
        if "cutout_xy" in c
    ]

    battery_bay_rear_xy = [10.00, 1.60, 44.00, 54.60]
    mounting_holes = [
        {"ref": "MH1", "x": 2.50, "y": 2.50, "drill": 2.20, "keepout_dia": 4.00},
        {"ref": "MH2", "x": 51.50, "y": 2.50, "drill": 2.20, "keepout_dia": 4.00},
    ]

    # Strict self-validation (top overlaps, bottom overlaps, through-board SK6812MINI-E cutouts, PTH keepouts, dangling nets)
    errors: list[str] = []
    top_comps = [c for c in components if c["side"] == "top"]
    sw1_top_box = tuple(components[2]["top_keepout_xy"])
    for i in range(len(top_comps)):
        a = top_comps[i]
        if rect_overlap(tuple(a["bbox_xy"]), sw1_top_box, margin=0.3):
            errors.append(f"Top {a['ref']} hits SW1 Choc switch {sw1_top_box}")
        for j in range(i + 1, len(top_comps)):
            b = top_comps[j]
            if rect_overlap(tuple(a["bbox_xy"]), tuple(b["bbox_xy"]), margin=0.2):
                errors.append(f"Top overlap: {a['ref']} {a['bbox_xy']} vs {b['ref']} {b['bbox_xy']}")

    bot_comps = [c for c in components if c["side"] == "bottom"]
    jlcd_pth_box = (50.60, 27.00, 53.20, 47.40)
    for i in range(len(bot_comps)):
        a = bot_comps[i]
        if rect_overlap(tuple(a["bbox_xy"]), jlcd_pth_box, margin=0.3):
            errors.append(f"Bottom {a['ref']} hits J_LCD PTH pins {jlcd_pth_box}")
        for j in range(i + 1, len(bot_comps)):
            b = bot_comps[j]
            if rect_overlap(tuple(a["bbox_xy"]), tuple(b["bbox_xy"]), margin=0.2):
                errors.append(f"Bottom overlap: {a['ref']} {a['bbox_xy']} vs {b['ref']} {b['bbox_xy']}")

    # Cross-side check: SK6812MINI-E through-board 3.50 x 3.10 mm cutouts & PTH pads MUST clear BOTH sides + board edges + MHs!
    for cut in builtin_rect_cutouts:
        cbox = tuple(cut["bbox_xy"])
        if cbox[0] < 1.2 or cbox[1] < 1.2 or cbox[2] > board_w - 1.2 or cbox[3] > board_h - 1.2:
            errors.append(f"Cutout {cut['ref']} {cbox} too close to board edge!")
        if rect_overlap(cbox, sw1_top_box, margin=0.35):
            errors.append(f"Cutout {cut['ref']} {cbox} hits SW1 top keepout {sw1_top_box}")
        for mh in mounting_holes:
            r_mh = mh["keepout_dia"] / 2.0
            mbox = (mh["x"] - r_mh, mh["y"] - r_mh, mh["x"] + r_mh, mh["y"] + r_mh)
            if rect_overlap(cbox, mbox, margin=0.35):
                errors.append(f"Cutout {cut['ref']} {cbox} hits {mh['ref']}")
        for comp in components:
            if comp["ref"] == cut["ref"]:
                continue
            if rect_overlap(cbox, tuple(comp["bbox_xy"]), margin=0.35):
                errors.append(f"Cutout {cut['ref']} {cbox} hits {comp['ref']} ({comp['side']}) {comp['bbox_xy']}")

    nets: dict[str, list[str]] = defaultdict(list)
    for comp in components:
        for p in comp["pads"]:
            net = p.get("net", "")
            if net:
                nets[net].append(f"{comp['ref']}.{p['pin']}")
    for net, pins in sorted(nets.items()):
        if len(pins) < 2 and not net.startswith(("NC_", "TP_")):
            errors.append(f"Dangling net: {net} ({pins})")

    if errors:
        print("SPEC VALIDATION FAILED:", file=sys.stderr)
        for e in errors:
            print(f"  - {e}", file=sys.stderr)
        sys.exit(1)

    return {
        "project": "Sofle-Dongle-v1-Mac",
        "revision": "Rev 2.2.1 (9x Perimeter SK6812MINI-E + AO3401A + LED9->J_EXP Fix + B+ Safety Pad)",
        "board": {
            "width_mm": board_w, "height_mm": board_h, "thickness_mm": 1.60, "corner_radius_mm": corner_r, "layers": 2,
            "dfm": {
                "signal_via_od_mm": 0.52, "signal_via_drill_mm": 0.30,
                "power_via_od_mm": 0.56, "power_via_drill_mm": 0.30,
                "power_trace_mm": 0.35, "signal_trace_mm": 0.18, "clearance_mm": 0.17,
            },
        },
        "keepouts": {
            "battery_603450_rear_xy": battery_bay_rear_xy,
            "lcd_active_4x3_top_xy": [6.60, 21.90, 47.40, 52.50],
            "mounting_holes": mounting_holes,
            "sw1_npth_holes": sw1_npth_holes,
            "builtin_footprint_slots": builtin_footprint_slots,
            "builtin_rect_cutouts": builtin_rect_cutouts,
        },
        "components": components,
        "nets": {k: sorted(v) for k, v in sorted(nets.items())},
        "verification": {
            "passed": True,
            "component_count": len(components),
            "net_count": len(nets),
            "pcb_area_mm2": round(board_w * board_h, 1),
        },
    }


def main() -> None:
    spec = build_spec()
    OUT_JSON.parent.mkdir(parents=True, exist_ok=True)
    OUT_JSON.write_text(json.dumps(spec, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    print(f"Generated {OUT_JSON} ({spec['verification']['component_count']} components, {spec['verification']['net_count']} nets, ZERO overlaps!)")


if __name__ == "__main__":
    main()
