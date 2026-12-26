#!/usr/bin/env python3
"""Generate 4K PBR texture maps for Sofle-Dongle v1 PCBA & Retro Macintosh 2.0" IPS UI.

Outputs in `out/textures/`:
  - pcb_top_{color,metallic,roughness,bump}.png  (2700 x 2800 px, 50 px/mm)
  - pcb_bot_{color,metallic,roughness,bump}.png  (2700 x 2800 px, 50 px/mm, rear-viewer U-flipped so text reads L->R)
  - mac_screen_ui.png                            (1280 x 960 px, 4x pixel-crisp 320x240 Retro Mac IPS UI)
  - promicro_top.png                             (1665 x 900 px, ProMicro nRF52840 PCB artwork & BLE antenna)
  - ic_w25q128.png                               (512 x 512 px, Winbond W25Q128JVSIQ laser marking)
  - ic_nrf52840.png                              (512 x 512 px, Nordic nRF52840 QFN-73 laser marking)
"""

from __future__ import annotations

import json
import math
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

ROOT = Path(__file__).resolve().parent.parent
SPEC_PATH = ROOT / "pcb" / "spec" / "sofle_dongle_v1_spec.json"
LAYOUT_PATH = ROOT / "pcb" / "spec" / "routed_layout.json"
TEX_DIR = ROOT / "out" / "textures"

PX_PER_MM = 50  # 54mm -> 2700 px, 56mm -> 2800 px


def load_font(size: int, mono: bool = True) -> ImageFont.FreeTypeFont | ImageFont.ImageFont:
    candidates = (
        [
            "/System/Library/Fonts/Menlo.ttc",
            "/System/Library/Fonts/Monaco.ttf",
            "/System/Library/Fonts/SFNSMono.ttf",
            "/Library/Fonts/Courier New.ttf",
            "/usr/share/fonts/truetype/dejavu/DejaVuSansMono-Bold.ttf",
            "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf",
        ]
        if mono
        else [
            "/System/Library/Fonts/HelveticaNeue.ttc",
            "/System/Library/Fonts/SFNS.ttf",
            "/System/Library/Fonts/Arial.ttf",
            "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf",
            "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        ]
    )
    for fp in candidates:
        if Path(fp).exists():
            try:
                return ImageFont.truetype(fp, size)
            except Exception:
                continue
    return ImageFont.load_default()


def generate_pcb_side(
    side: str,
    spec: dict,
    layout: dict,
) -> None:
    """Render 4K PBR maps (color, metallic, roughness, bump) for 'top' (layer 1) or 'bot' (layer 2)."""
    bw = float(spec["board"]["width_mm"])
    bh = float(spec["board"]["height_mm"])
    W = int(round(bw * PX_PER_MM))
    H = int(round(bh * PX_PER_MM))
    target_layer = 1 if side == "top" else 2
    flip_x = side == "bot"  # Rear viewer sees +X on left, -X on right -> flip X so silkscreen reads naturally!

    def pt(x_mm: float, y_mm: float) -> tuple[float, float]:
        ux = (bw - x_mm) if flip_x else x_mm
        return (ux * PX_PER_MM, (bh - y_mm) * PX_PER_MM)

    def px_len(mm: float) -> float:
        return mm * PX_PER_MM

    # Authentic JLC Matte-Black soldermask + ENIG immersion gold + crisp titanium-white silkscreen:
    # - Deep charcoal FR-4 under matte-black soldermask (moats/clearings): #111317
    # - Matte-black soldermask over 1oz copper ground pour:                #1b1f25
    # - Slightly lifted matte-black soldermask over routed copper traces:  #242a33
    # - Bright metallic gold ENIG immersion pads & via rings:              #e8c264
    # - Crisp titanium-white silkscreen:                                   #f6f8fa
    # - Deep dark drill / slot holes:                                      #08090c
    col_fr4 = (15, 17, 21)
    col_pour = (23, 27, 33)
    col_trace = (35, 41, 50)
    col_gold = (232, 194, 100)
    col_silk = (246, 248, 250)
    col_drill = (7, 8, 10)

    img_col = Image.new("RGB", (W, H), col_fr4)
    img_met = Image.new("L", (W, H), 0)
    img_rgh = Image.new("L", (W, H), 152)  # Matte-black FR-4 moat roughness (~0.60)
    img_bmp = Image.new("L", (W, H), 80)   # Base FR-4 substrate trough

    d_col = ImageDraw.Draw(img_col)
    d_met = ImageDraw.Draw(img_met)
    d_rgh = ImageDraw.Draw(img_rgh)
    d_bmp = ImageDraw.Draw(img_bmp)

    # 1. Copper GND pour area (inset 0.45 mm from board edge, rounded corners)
    inset = int(px_len(0.45))
    rad = int(px_len(1.6))
    d_col.rounded_rectangle([inset, inset, W - inset, H - inset], radius=rad, fill=col_pour)
    d_rgh.rounded_rectangle([inset, inset, W - inset, H - inset], radius=rad, fill=120)  # Satin-matte over pour (~0.47)
    d_bmp.rounded_rectangle([inset, inset, W - inset, H - inset], radius=rad, fill=126)

    # Subtle fiberglass weave + fine JLC matte-black micro-grain in bump & roughness
    rng = np.random.default_rng(42 if side == "top" else 99)
    yy = np.arange(H, dtype=np.float32)[:, None]
    xx = np.arange(W, dtype=np.float32)[None, :]
    weave = (np.sin(xx * 0.42) * np.sin(yy * 0.42) * 3.0 + rng.normal(0, 1.8, (H, W))).astype(np.int16)
    bmp_arr = np.clip(np.array(img_bmp, dtype=np.int16) + weave, 0, 255).astype(np.uint8)
    img_bmp = Image.fromarray(bmp_arr, mode="L")
    d_bmp = ImageDraw.Draw(img_bmp)

    rgh_grain = rng.normal(0, 4.5, (H, W)).astype(np.int16)
    rgh_arr = np.clip(np.array(img_rgh, dtype=np.int16) + rgh_grain, 0, 255).astype(np.uint8)
    img_rgh = Image.fromarray(rgh_arr, mode="L")
    d_rgh = ImageDraw.Draw(img_rgh)

    # 2. Routed Copper Traces on this layer: first carve isolation moat (bare FR-4), then draw raised satin copper trace!
    layer_tracks = [t for t in layout.get("tracks", []) if int(t["layer"]) == target_layer]
    # First pass: isolation moats
    for t in layer_tracks:
        p1 = pt(t["x1"], t["y1"])
        p2 = pt(t["x2"], t["y2"])
        moat_w = max(4, int(round(px_len(float(t["w"]) + 0.42))))
        r_m = moat_w / 2.0
        d_col.line([p1, p2], fill=col_fr4, width=moat_w)
        d_bmp.line([p1, p2], fill=82, width=moat_w)
        d_rgh.line([p1, p2], fill=152, width=moat_w)
        for p in (p1, p2):
            d_col.ellipse([p[0] - r_m, p[1] - r_m, p[0] + r_m, p[1] + r_m], fill=col_fr4)
            d_bmp.ellipse([p[0] - r_m, p[1] - r_m, p[0] + r_m, p[1] + r_m], fill=82)
            d_rgh.ellipse([p[0] - r_m, p[1] - r_m, p[0] + r_m, p[1] + r_m], fill=152)

    # Second pass: strongly raised copper traces with satin roughness contrast so traces gleam subtly under studio light
    for t in layer_tracks:
        p1 = pt(t["x1"], t["y1"])
        p2 = pt(t["x2"], t["y2"])
        tw = max(3, int(round(px_len(float(t["w"])))))
        r_t = tw / 2.0
        d_col.line([p1, p2], fill=col_trace, width=tw)
        d_bmp.line([p1, p2], fill=186, width=tw)
        d_rgh.line([p1, p2], fill=82, width=tw)
        for p in (p1, p2):
            d_col.ellipse([p[0] - r_t, p[1] - r_t, p[0] + r_t, p[1] + r_t], fill=col_trace)
            d_bmp.ellipse([p[0] - r_t, p[1] - r_t, p[0] + r_t, p[1] + r_t], fill=186)
            d_rgh.ellipse([p[0] - r_t, p[1] - r_t, p[0] + r_t, p[1] + r_t], fill=82)

    # 3. Pad isolation clearings (around non-GND pads so pour doesn't touch signal pads visually)
    pads_on_side = [p for p in layout.get("pads", []) if int(p["layer"]) in (target_layer, 11, 12)]
    for p in pads_on_side:
        cx, cy = pt(p["x"], p["y"])
        pw = px_len(float(p["w"]))
        ph = px_len(float(p["h"]))
        rot = float(p.get("rot", 0)) % 180
        if abs(rot - 90) < 15:
            pw, ph = ph, pw
        pad_moat = px_len(0.24)
        hw, hh = pw / 2.0 + pad_moat, ph / 2.0 + pad_moat
        if p.get("shape", "").upper() == "RECT":
            d_col.rectangle([cx - hw, cy - hh, cx + hw, cy + hh], fill=col_fr4)
            d_bmp.rectangle([cx - hw, cy - hh, cx + hw, cy + hh], fill=80)
            d_rgh.rectangle([cx - hw, cy - hh, cx + hw, cy + hh], fill=152)
        else:
            d_col.ellipse([cx - hw, cy - hh, cx + hw, cy + hh], fill=col_fr4)
            d_bmp.ellipse([cx - hw, cy - hh, cx + hw, cy + hh], fill=80)
            d_rgh.ellipse([cx - hw, cy - hh, cx + hw, cy + hh], fill=152)

    # 3b. Pre-draw NPTH / slot / 9x LED cutout FR-4 isolation moats BEFORE ENIG gold pads so moats never clip pads!
    for npth in (spec["keepouts"].get("sw1_npth_holes", []) + spec["keepouts"].get("builtin_footprint_slots", [])):
        cx, cy = pt(npth["x"], npth["y"])
        rm = px_len(npth["drill"] / 2.0 + 0.25)
        d_col.ellipse([cx - rm, cy - rm, cx + rm, cy + rm], fill=col_fr4)
        d_bmp.ellipse([cx - rm, cy - rm, cx + rm, cy + rm], fill=80)
        d_rgh.ellipse([cx - rm, cy - rm, cx + rm, cy + rm], fill=152)

    for rc in spec["keepouts"].get("builtin_rect_cutouts", []):
        x0, y0, x1, y1 = rc["bbox_xy"]
        p0 = pt(x0, y0)
        p1 = pt(x1, y1)
        bx0, bx1 = min(p0[0], p1[0]), max(p0[0], p1[0])
        by0, by1 = min(p0[1], p1[1]), max(p0[1], p1[1])
        moat = px_len(0.22)
        rad_c = px_len(0.35)
        d_col.rounded_rectangle([bx0 - moat, by0 - moat, bx1 + moat, by1 + moat], radius=rad_c, fill=col_fr4)
        d_bmp.rounded_rectangle([bx0 - moat, by0 - moat, bx1 + moat, by1 + moat], radius=rad_c, fill=80)
        d_rgh.rounded_rectangle([bx0 - moat, by0 - moat, bx1 + moat, by1 + moat], radius=rad_c, fill=152)

    # 4. All Vias (ENIG gold ring + dark drilled center; slight inset on painted drill prevents 3D rim bleed)
    for v in layout.get("vias", []):
        cx, cy = pt(v["x"], v["y"])
        ro = px_len(float(v["od"]) / 2.0)
        rd = px_len(max(0.08, float(v["drill"]) / 2.0 - 0.03))
        rm = ro + px_len(0.18)
        if v.get("net") != "GND":
            d_col.ellipse([cx - rm, cy - rm, cx + rm, cy + rm], fill=col_fr4)
            d_bmp.ellipse([cx - rm, cy - rm, cx + rm, cy + rm], fill=80)
            d_rgh.ellipse([cx - rm, cy - rm, cx + rm, cy + rm], fill=152)
        d_col.ellipse([cx - ro, cy - ro, cx + ro, cy + ro], fill=col_gold)
        d_met.ellipse([cx - ro, cy - ro, cx + ro, cy + ro], fill=246)
        d_rgh.ellipse([cx - ro, cy - ro, cx + ro, cy + ro], fill=52)
        d_bmp.ellipse([cx - ro, cy - ro, cx + ro, cy + ro], fill=200)
        # Drill center
        d_col.ellipse([cx - rd, cy - rd, cx + rd, cy + rd], fill=col_drill)
        d_met.ellipse([cx - rd, cy - rd, cx + rd, cy + rd], fill=10)
        d_rgh.ellipse([cx - rd, cy - rd, cx + rd, cy + rd], fill=230)
        d_bmp.ellipse([cx - rd, cy - rd, cx + rd, cy + rd], fill=15)

    # 5. All ENIG Gold Pads (exact shapes & drills)
    for p in pads_on_side:
        cx, cy = pt(p["x"], p["y"])
        pw = px_len(float(p["w"]))
        ph = px_len(float(p["h"]))
        rot = float(p.get("rot", 0)) % 180
        if abs(rot - 90) < 15:
            pw, ph = ph, pw
        hw, hh = pw / 2.0, ph / 2.0
        is_rect = p.get("shape", "").upper() == "RECT"
        if is_rect:
            r_c = min(hw, hh) * 0.20
            d_col.rounded_rectangle([cx - hw, cy - hh, cx + hw, cy + hh], radius=r_c, fill=col_gold)
            d_met.rounded_rectangle([cx - hw, cy - hh, cx + hw, cy + hh], radius=r_c, fill=248)
            d_rgh.rounded_rectangle([cx - hw, cy - hh, cx + hw, cy + hh], radius=r_c, fill=50)
            d_bmp.rounded_rectangle([cx - hw, cy - hh, cx + hw, cy + hh], radius=r_c, fill=204)
        else:
            d_col.ellipse([cx - hw, cy - hh, cx + hw, cy + hh], fill=col_gold)
            d_met.ellipse([cx - hw, cy - hh, cx + hw, cy + hh], fill=248)
            d_rgh.ellipse([cx - hw, cy - hh, cx + hw, cy + hh], fill=50)
            d_bmp.ellipse([cx - hw, cy - hh, cx + hw, cy + hh], fill=204)
        hd = float(p.get("hole_d", 0.0))
        if hd > 0.05:
            rd = px_len(max(0.10, hd / 2.0 - 0.04))
            d_col.ellipse([cx - rd, cy - rd, cx + rd, cy + rd], fill=col_drill)
            d_met.ellipse([cx - rd, cy - rd, cx + rd, cy + rd], fill=10)
            d_rgh.ellipse([cx - rd, cy - rd, cx + rd, cy + rd], fill=235)
            d_bmp.ellipse([cx - rd, cy - rd, cx + rd, cy + rd], fill=12)

    # 6. Mounting Holes (MH1, MH2: 2.2mm drill + 3.7mm ENIG ground ring) + SW1 PG1350 NPTH & built-in slot holes
    for mh in spec["keepouts"]["mounting_holes"]:
        cx, cy = pt(mh["x"], mh["y"])
        ro = px_len(1.85)
        rd = px_len(max(0.10, mh["drill"] / 2.0 - 0.04))
        d_col.ellipse([cx - ro, cy - ro, cx + ro, cy + ro], fill=col_gold)
        d_met.ellipse([cx - ro, cy - ro, cx + ro, cy + ro], fill=248)
        d_rgh.ellipse([cx - ro, cy - ro, cx + ro, cy + ro], fill=52)
        d_bmp.ellipse([cx - ro, cy - ro, cx + ro, cy + ro], fill=202)
        d_col.ellipse([cx - rd, cy - rd, cx + rd, cy + rd], fill=col_drill)
        d_met.ellipse([cx - rd, cy - rd, cx + rd, cy + rd], fill=0)
        d_rgh.ellipse([cx - rd, cy - rd, cx + rd, cy + rd], fill=238)
        d_bmp.ellipse([cx - rd, cy - rd, cx + rd, cy + rd], fill=10)

    for npth in (spec["keepouts"].get("sw1_npth_holes", []) + spec["keepouts"].get("builtin_footprint_slots", [])):
        cx, cy = pt(npth["x"], npth["y"])
        rd = px_len(max(0.10, npth["drill"] / 2.0 - 0.04))
        d_col.ellipse([cx - rd, cy - rd, cx + rd, cy + rd], fill=col_drill)
        d_met.ellipse([cx - rd, cy - rd, cx + rd, cy + rd], fill=0)
        d_rgh.ellipse([cx - rd, cy - rd, cx + rd, cy + rd], fill=238)
        d_bmp.ellipse([cx - rd, cy - rd, cx + rd, cy + rd], fill=10)

    # 6b. Built-in rectangular PCB cutouts for all 9x SK6812MINI-E (C5149201) reverse-mount LEDs (both sides!)
    for rc in spec["keepouts"].get("builtin_rect_cutouts", []):
        x0, y0, x1, y1 = rc["bbox_xy"]
        p0 = pt(x0, y0)
        p1 = pt(x1, y1)
        bx0, bx1 = min(p0[0], p1[0]), max(p0[0], p1[0])
        by0, by1 = min(p0[1], p1[1]), max(p0[1], p1[1])
        inset_c = px_len(0.04)
        rad_c = px_len(0.35)
        d_col.rounded_rectangle([bx0 + inset_c, by0 + inset_c, bx1 - inset_c, by1 - inset_c], radius=max(2, rad_c - inset_c), fill=col_drill)
        d_met.rounded_rectangle([bx0 + inset_c, by0 + inset_c, bx1 - inset_c, by1 - inset_c], radius=max(2, rad_c - inset_c), fill=0)
        d_rgh.rounded_rectangle([bx0 + inset_c, by0 + inset_c, bx1 - inset_c, by1 - inset_c], radius=max(2, rad_c - inset_c), fill=240)
        d_bmp.rounded_rectangle([bx0 + inset_c, by0 + inset_c, bx1 - inset_c, by1 - inset_c], radius=max(2, rad_c - inset_c), fill=10)

    # 7. Crisp Titanium-White Silkscreen (rendered to dedicated layer then CAM-clipped off ENIG gold pads & cutouts!)
    f_lg = load_font(56, mono=True)
    f_md = load_font(40, mono=True)
    f_sm = load_font(30, mono=True)
    f_xs = load_font(24, mono=True)

    img_silk = Image.new("L", (W, H), 0)
    d_silk = ImageDraw.Draw(img_silk)

    def silk_rect(x0: float, y0: float, x1: float, y1: float, lw: int = 6) -> None:
        p0 = pt(x0, y0)
        p1 = pt(x1, y1)
        box = [min(p0[0], p1[0]), min(p0[1], p1[1]), max(p0[0], p1[0]), max(p0[1], p1[1])]
        d_silk.rectangle(box, outline=255, width=lw)

    def silk_text(x_mm: float, y_mm: float, txt: str, font, anchor: str = "mm") -> None:
        px, py = pt(x_mm, y_mm)
        d_silk.text((px, py), txt, fill=255, font=font, anchor=anchor)

    def silk_dot(x_mm: float, y_mm: float, r_mm: float = 0.45) -> None:
        cx, cy = pt(x_mm, y_mm)
        r = px_len(r_mm)
        d_silk.ellipse([cx - r, cy - r, cx + r, cy + r], fill=255)

    # Border hairline silkscreen frame
    silk_rect(0.9, 0.9, bw - 0.9, bh - 0.9, lw=4)

    if side == "top":
        # LCD outline + active viewport guide
        silk_rect(2.9, 19.35, 53.5, 55.05, lw=6)
        silk_rect(50.4, 26.8, 53.4, 47.6, lw=7)
        silk_text(48.8, 49.0, "J_LCD (2.0\" ST7789V)", f_sm, anchor="rm")
        lcd_labels = ["GND", "VCC", "SCL", "SDA", "RES", "DC", "CS", "BLK"]
        for i, lbl in enumerate(lcd_labels):
            py_mm = 46.09 - i * 2.54
            silk_text(49.5, py_mm, lbl, f_xs, anchor="rm")
        silk_dot(51.9, 47.8, 0.50)

        # SW1 Choc outline & label (placed cleanly inside top edge of SW1 courtyard, clear of PAD_B+/B-)
        silk_rect(31.6, 2.3, 45.4, 16.1, lw=7)
        silk_text(38.5, 15.0, "SW1 CHOC V1", f_sm, anchor="mm")

        # SW2/SW3/SW4 chin switches
        for ref, cx, cy, lbl in (("SW2", 15.5, 12.0, "K2"), ("SW3", 22.5, 12.0, "K3"), ("SW4", 19.0, 5.8, "K4")):
            silk_rect(cx - 2.3, cy - 2.3, cx + 2.3, cy + 2.3, lw=5)
            silk_text(cx, cy + 3.1, f"{ref}/{lbl}", f_xs, anchor="mm")

        # 9x Perimeter SK6812MINI-E (C5149201) silkscreen outlines & designators on TOP
        for c_led in spec["components"]:
            if c_led["package"] == "LED_SK6812MINI_E":
                lx, ly = float(c_led["x"]), float(c_led["y"])
                vert = int(c_led.get("rot", 0)) in (90, 270)
                hw, hh = (1.65, 2.00) if vert else (2.00, 1.65)
                if c_led["side"] == "top":
                    silk_rect(lx - hw, ly - hh, lx + hw, ly + hh, lw=5)
                    p1 = next(p for p in c_led["pads"] if p["pin"] == "1")
                    silk_dot(float(p1["x"]), float(p1["y"]) - 0.85, 0.35)
                ty_off = -(hh + 1.05) if ly > 45.0 else (hh + 1.15)
                silk_text(lx, ly + ty_off, c_led["ref"], f_xs, anchor="mm")

        # Title block on Top
        silk_text(24.0, 39.5, "SOFLE-DONGLE v1 · REV 2.2.1", f_lg, anchor="mm")
        silk_text(24.0, 36.2, "MINI MACINTOSH 2.0\" 4:3 IPS", f_md, anchor="mm")
        silk_text(24.0, 33.2, "9x SK6812MINI-E · W25Q128 16MB", f_sm, anchor="mm")
        silk_text(24.0, 30.4, "DESIGNED BY ZOMOSKY", f_xs, anchor="mm")
        silk_text(10.5, 17.5, "TOP (+Z)", f_sm, anchor="lm")
    else:
        # Rear (Bottom) side: ALL Rev 2.0 bottom components derived dynamically from spec + routed_layout!
        rl_pad_map = {(p["ref"], str(p["num"])): (float(p["x"]), float(p["y"])) for p in layout.get("pads", []) if p.get("num")}
        spec_by_ref = {c["ref"]: c for c in spec["components"]}

        # U1 ProMicro courtyard + Pin 1 / Pin 24 labels aligned to actual routed pads
        u1_p1 = rl_pad_map.get(("U1", "1"), (3.08, 42.62))
        u1_p24 = rl_pad_map.get(("U1", "24"), (3.08, 27.38))
        u1_usb_inward = u1_p1[0] > 17.0
        silk_rect(0.5, 26.0, 33.6, 44.0, lw=7)
        silk_text(17.0, 36.4, "U1 ProMicro nRF52840", f_sm, anchor="mm")
        silk_text(17.0, 33.6, "(<- P1/P24)" if u1_usb_inward else "(USB-C ->)", f_xs, anchor="mm")
        silk_dot(u1_p1[0] + (1.1 if u1_usb_inward else -1.1), u1_p1[1] + 1.3, 0.55)
        silk_text(u1_p1[0] + 1.5, u1_p1[1] + 2.4, "P1:MISO", f_xs, anchor="mm")
        silk_text(u1_p24[0] + 1.5, u1_p24[1] - 2.4, "P24:RAW", f_xs, anchor="mm")

        # U2 W25Q128JVSIQ 16MB Flash (dynamic from spec + routed Pin 1)
        u2_c = spec_by_ref["U2"]
        u2x, u2y = float(u2_c["x"]), float(u2_c["y"])
        u2_p1 = rl_pad_map.get(("U2", "1"), (u2x - 3.53, u2y - 1.90))
        silk_rect(u2x - 3.3, u2y - 2.9, u2x + 3.3, u2y + 2.9, lw=7)
        silk_dot(u2_p1[0] - 0.6, u2_p1[1] - 0.5, 0.50)
        silk_text(u2x, u2y + 0.9, "U2", f_sm, anchor="mm")
        silk_text(u2x, u2y - 1.0, "W25Q128", f_xs, anchor="mm")

        # All Bottom SMD passives (R1..R12, R_FL_CS, R_BL1, R_BL2, R_LED_EXP, C1..C4) directly from spec!
        for c_p in spec["components"]:
            if c_p["side"] != "bottom" or c_p["package"] not in ("R0603", "C0603", "C0805"):
                continue
            ref = c_p["ref"]
            cx, cy = float(c_p["x"]), float(c_p["y"])
            is_vert = int(c_p.get("rot", 0)) in (90, 270)
            hw = 1.35 if c_p["package"] == "C0805" else 1.10
            hh = 0.85 if c_p["package"] == "C0805" else 0.65
            if is_vert:
                hw, hh = hh, hw
            silk_rect(cx - hw, cy - hh, cx + hw, cy + hh, lw=4)
            lbl = ref.replace("R_FL_CS", "R_FL").replace("R_LED_EXP", "R_EXP").replace("R_RGB_PU", "R_PU").replace("R_RGB_DIN", "R_DIN")
            silk_text(cx, cy + (hh + 1.15), lbl, f_xs, anchor="mm")

        # Q_RGB (AO3401A SOT-23) + Bottom-mounted SK6812MINI-E (LED3..LED6) silkscreen
        if "Q_RGB" in spec_by_ref:
            qc = spec_by_ref["Q_RGB"]
            qx, qy = float(qc["x"]), float(qc["y"])
            silk_rect(qx - 1.65, qy - 1.55, qx + 1.65, qy + 1.55, lw=5)
            silk_text(qx, qy + 2.45, "Q_RGB", f_xs, anchor="mm")
        for c_led in spec["components"]:
            if c_led["package"] == "LED_SK6812MINI_E" and c_led["side"] == "bottom":
                lx, ly = float(c_led["x"]), float(c_led["y"])
                vert = int(c_led.get("rot", 0)) in (90, 270)
                hw, hh = (1.65, 2.00) if vert else (2.00, 1.65)
                silk_rect(lx - hw, ly - hh, lx + hw, ly + hh, lw=5)
                ty_off = 4.35 if vert else 2.55
                silk_text(lx, ly + ty_off, c_led["ref"], f_xs, anchor="mm")

        # CN1 Battery Socket (Official C272975 w/ MP1/MP2 anchor tabs, cable entry +Y)
        cn1_c = spec_by_ref["CN1"]
        cnx, cny = float(cn1_c["x"]), float(cn1_c["y"])
        silk_rect(cnx - 4.0, cny - 3.2, cnx + 4.0, cny + 3.6, lw=6)
        silk_text(cnx, cny + 4.7, "CN1 BAT", f_xs, anchor="mm")
        silk_text(cnx - 1.5, cny - 4.0, "+", f_sm, anchor="mm")
        silk_text(cnx + 1.5, cny - 4.0, "-", f_sm, anchor="mm")

        # SW_PWR & RSW1 on right flank
        swp_c = spec_by_ref["SW_PWR"]
        swpx, swpy = float(swp_c["x"]), float(swp_c["y"])
        swp1 = rl_pad_map.get(("SW_PWR", "1"), (swpx - 1.55, swpy + 2.25))
        silk_rect(swpx - 2.1, swpy - 4.3, swpx + 2.1, swpy + 4.3, lw=6)
        silk_text(swpx - 3.0, swpy, "SW_PWR", f_xs, anchor="lm")
        silk_text(swpx - 3.0, swpy + (2.3 if swp1[1] > swpy else -2.3), "ON", f_xs, anchor="lm")
        silk_text(swpx - 3.0, swpy + (-2.3 if swp1[1] > swpy else 2.3), "OFF", f_xs, anchor="lm")

        rsw_c = spec_by_ref["RSW1"]
        rswx, rswy = float(rsw_c["x"]), float(rsw_c["y"])
        silk_rect(rswx - 1.9, rswy - 3.2, rswx + 1.9, rswy + 3.2, lw=6)
        silk_text(rswx - 2.6, rswy, "RSW1", f_xs, anchor="lm")

        # J_EXP 2x4P expansion header
        jexp_c = spec_by_ref["J_EXP"]
        jx, jy = float(jexp_c["x"]), float(jexp_c["y"])
        jexp1 = rl_pad_map.get(("J_EXP", "1"), (jx - 3.81, jy - 3.07))
        silk_rect(jx - 4.5, jy - 4.2, jx + 4.5, jy + 4.2, lw=6)
        silk_dot(jexp1[0] - 0.8, jexp1[1] - 0.8, 0.45)
        silk_text(jx, jy - 5.4, "J_EXP 8P SPI+PWR", f_xs, anchor="mm")

        # SW1 rear Choc hot-swap outline (Official C5333465 centered at (36.0, 4.35))
        sw1_c = spec_by_ref["SW1"]
        s1x, s1y = float(sw1_c["x"]), float(sw1_c["y"])
        silk_rect(s1x - 7.0, s1y - 2.5, s1x + 7.0, s1y + 2.6, lw=6)
        silk_text(s1x + 2.5, 1.38, "SW1 CHOC C5333465", f_xs, anchor="mm")

        # JP_BAT_RAW & PAD_B+/B-/MCU B+
        jp_c = spec_by_ref["JP_BAT_RAW"]
        silk_rect(jp_c["x"] - 1.4, jp_c["y"] - 0.9, jp_c["x"] + 1.4, jp_c["y"] + 0.9, lw=4)
        silk_text(jp_c["x"], jp_c["y"] + 1.9, "JP_BAT", f_xs, anchor="mm")
        bp_c = spec_by_ref["PAD_BPLUS"]
        bm_c = spec_by_ref["PAD_BMINUS"]
        silk_text(bp_c["x"], bp_c["y"] - 1.9, "B+", f_xs, anchor="mm")
        silk_text(bm_c["x"], bm_c["y"] - 1.9, "B-", f_xs, anchor="mm")
        if "PAD_MCU_BPLUS" in spec_by_ref:
            mbp_c = spec_by_ref["PAD_MCU_BPLUS"]
            silk_text(mbp_c["x"], mbp_c["y"] + 2.0, "MCU B+", f_xs, anchor="mm")

        # Bottom title block in open upper-center strip
        silk_text(27.0, 54.6, "SOFLE-DONGLE v1 · REV 2.2.1 · BOT (-Z)", f_sm, anchor="mm")

    # Authentic JLCPCB CAM silkscreen clipping: never print silkscreen ink over ENIG gold pads or drill cutouts!
    keepout_mask = Image.new("L", (W, H), 0)
    d_ko = ImageDraw.Draw(keepout_mask)
    ko_pad = px_len(0.10)  # Standard 0.10 mm silkscreen-to-pad clearance
    for p in pads_on_side:
        cx, cy = pt(p["x"], p["y"])
        pw = px_len(float(p["w"]))
        ph = px_len(float(p["h"]))
        rot = float(p.get("rot", 0)) % 180
        if abs(rot - 90) < 15:
            pw, ph = ph, pw
        hw, hh = pw / 2.0 + ko_pad, ph / 2.0 + ko_pad
        if p.get("shape", "").upper() == "RECT":
            d_ko.rectangle([cx - hw, cy - hh, cx + hw, cy + hh], fill=255)
        else:
            d_ko.ellipse([cx - hw, cy - hh, cx + hw, cy + hh], fill=255)
    for mh in spec["keepouts"]["mounting_holes"]:
        cx, cy = pt(mh["x"], mh["y"])
        ro = px_len(1.85) + ko_pad
        d_ko.ellipse([cx - ro, cy - ro, cx + ro, cy + ro], fill=255)
    for rc in spec["keepouts"].get("builtin_rect_cutouts", []):
        x0, y0, x1, y1 = rc["bbox_xy"]
        p0, p1 = pt(x0, y0), pt(x1, y1)
        bx0, bx1 = min(p0[0], p1[0]), max(p0[0], p1[0])
        by0, by1 = min(p0[1], p1[1]), max(p0[1], p1[1])
        d_ko.rounded_rectangle([bx0 - ko_pad, by0 - ko_pad, bx1 + ko_pad, by1 + ko_pad], radius=px_len(0.35), fill=255)

    silk_arr = np.array(img_silk, dtype=np.uint8)
    ko_arr = np.array(keepout_mask, dtype=np.uint8)
    silk_arr[ko_arr > 0] = 0
    silk_alpha = silk_arr.astype(np.float32) / 255.0

    # Composite CAM-clipped silkscreen cleanly onto color, metallic, roughness & bump maps
    col_arr = np.array(img_col, dtype=np.float32)
    col_arr = col_arr * (1.0 - silk_alpha[..., None]) + np.array(col_silk, dtype=np.float32) * silk_alpha[..., None]
    img_col = Image.fromarray(np.clip(col_arr, 0, 255).astype(np.uint8), mode="RGB")

    met_arr = np.array(img_met, dtype=np.float32)
    met_arr = met_arr * (1.0 - silk_alpha)
    img_met = Image.fromarray(np.clip(met_arr, 0, 255).astype(np.uint8), mode="L")

    rgh_arr2 = np.array(img_rgh, dtype=np.float32)
    rgh_arr2 = rgh_arr2 * (1.0 - silk_alpha) + 158.0 * silk_alpha
    img_rgh = Image.fromarray(np.clip(rgh_arr2, 0, 255).astype(np.uint8), mode="L")

    bmp_arr2 = np.array(img_bmp, dtype=np.float32)
    bmp_arr2 = bmp_arr2 * (1.0 - silk_alpha) + 236.0 * silk_alpha
    img_bmp = Image.fromarray(np.clip(bmp_arr2, 0, 255).astype(np.uint8), mode="L")

    # Slight smoothing on bump map so beveled copper trace edges catch realistic grazing studio highlights
    img_bmp = img_bmp.filter(ImageFilter.GaussianBlur(radius=1.05))

    img_col.save(TEX_DIR / f"pcb_{side}_color.png")
    img_met.save(TEX_DIR / f"pcb_{side}_metallic.png")
    img_rgh.save(TEX_DIR / f"pcb_{side}_roughness.png")
    img_bmp.save(TEX_DIR / f"pcb_{side}_bump.png")
    print(f"[TEX] Saved 4K PBR maps for PCB {side} ({W}x{H}, {len(layer_tracks)} traces, {len(pads_on_side)} pads)")


def generate_mac_screen_ui() -> None:
    """Generate crisp 1280x960 (4x scaled 320x240) Retro Macintosh 128K + Vibe Coding IPS UI."""
    W, H = 1280, 960
    img = Image.new("RGB", (W, H), (206, 214, 224))
    d = ImageDraw.Draw(img)

    # Classic Macintosh subtle stipple desktop background
    arr = np.array(img, dtype=np.uint8)
    arr[::4, ::4] = np.clip(arr[::4, ::4].astype(np.int16) - 16, 0, 255)
    arr[2::4, 2::4] = np.clip(arr[2::4, 2::4].astype(np.int16) - 16, 0, 255)
    img = Image.fromarray(arr)
    d = ImageDraw.Draw(img)

    f_menu = load_font(34, mono=False)
    f_title = load_font(34, mono=True)
    f_med = load_font(30, mono=True)
    f_sm = load_font(24, mono=True)
    f_big = load_font(54, mono=True)

    # 1. Classic Top Menu Bar
    d.rectangle([0, 0, W, 76], fill=(248, 250, 252))
    d.line([(0, 76), (W, 76)], fill=(24, 28, 34), width=4)
    # Six-color retro Apple badge stripes on left
    stripes = [(97, 187, 70), (253, 184, 39), (245, 130, 31), (224, 58, 62), (150, 61, 151), (0, 157, 220)]
    for i, sc in enumerate(stripes):
        d.rectangle([30, 16 + i * 7, 66, 23 + i * 7], fill=sc)
    d.text((92, 38), "Sofle   BLE   Vibe   Deck", fill=(20, 24, 30), font=f_menu, anchor="lm")
    # Right status: USB pill + Battery 94%
    d.rounded_rectangle([900, 16, 1020, 60], radius=10, fill=(22, 138, 92))
    d.text((960, 38), "USB", fill=(255, 255, 255), font=f_sm, anchor="mm")
    d.rounded_rectangle([1044, 18, 1236, 58], radius=8, outline=(24, 28, 34), width=4, fill=(244, 248, 250))
    d.rectangle([1052, 26, 1218, 50], fill=(38, 188, 114))
    d.rectangle([1236, 30, 1246, 46], fill=(24, 28, 34))
    d.text((1138, 38), "94%", fill=(14, 20, 24), font=f_sm, anchor="mm")

    # 2. Main Classic Macintosh Window with Drop Shadow
    wx0, wy0, wx1, wy1 = 44, 108, W - 44, H - 40
    d.rectangle([wx0 + 12, wy0 + 12, wx1 + 12, wy1 + 12], fill=(42, 48, 58))
    d.rectangle([wx0, wy0, wx1, wy1], fill=(246, 248, 251), outline=(22, 26, 32), width=5)

    # Classic horizontal pinstripe title bar
    ty1 = wy0 + 68
    d.rectangle([wx0 + 5, wy0 + 5, wx1 - 5, ty1], fill=(242, 245, 249))
    for py in range(wy0 + 14, ty1 - 8, 8):
        d.line([(wx0 + 18, py), (wx1 - 18, py)], fill=(40, 46, 56), width=3)
    # Close box on left
    d.rectangle([wx0 + 26, wy0 + 16, wx0 + 66, wy0 + 56], fill=(246, 248, 251), outline=(22, 26, 32), width=4)
    # Center title badge
    d.rectangle([420, wy0 + 10, 860, ty1 - 6], fill=(246, 248, 251))
    d.text((640, (wy0 + ty1) // 2), "Sofle-Dongle v1", fill=(18, 22, 28), font=f_title, anchor="mm")
    d.line([(wx0, ty1), (wx1, ty1)], fill=(22, 26, 32), width=4)

    # 3. Left Pane: Happy Mac Desktop Pet + WPM Sparkline
    lx0, ly0, lx1, ly1 = wx0 + 30, ty1 + 28, 600, wy1 - 28
    d.rounded_rectangle([lx0, ly0, lx1, ly1], radius=16, fill=(22, 32, 44), outline=(30, 44, 62), width=4)

    # Pixel Happy Mac icon (retro bright phosphor cyan + warm amber accents)
    mx, my = (lx0 + lx1) // 2, ly0 + 185
    # Mini Mac bezel
    d.rounded_rectangle([mx - 108, my - 118, mx + 108, my + 126], radius=14, fill=(226, 222, 208), outline=(14, 18, 24), width=5)
    # Mini CRT screen inside Happy Mac
    d.rounded_rectangle([mx - 82, my - 94, mx + 82, my + 32], radius=8, fill=(24, 198, 220), outline=(18, 24, 30), width=4)
    # Happy eyes & smile
    d.rectangle([mx - 42, my - 56, mx - 24, my - 24], fill=(16, 26, 34))
    d.rectangle([mx + 24, my - 56, mx + 42, my - 24], fill=(16, 26, 34))
    d.rectangle([mx - 6, my - 38, mx + 6, my - 14], fill=(16, 26, 34))
    d.arc([mx - 36, my - 18, mx + 36, my + 20], start=15, end=165, fill=(16, 26, 34), width=7)
    # Mini floppy slot on Happy Mac
    d.rectangle([mx + 14, my + 62, mx + 74, my + 74], fill=(32, 36, 42))
    d.rectangle([mx - 74, my + 58, mx - 54, my + 78], fill=(235, 92, 54))

    # WPM Counter + Live Sparkline Bar Chart
    d.text((lx0 + 28, ly0 + 360), "TYPING WPM", fill=(138, 174, 206), font=f_sm, anchor="lm")
    d.text((lx1 - 28, ly0 + 360), "78", fill=(66, 232, 186), font=f_big, anchor="rm")
    bars = [28, 44, 52, 68, 60, 74, 86, 78, 92, 82, 76, 88]
    bx_start = lx0 + 30
    bw_bar = 30
    for i, bv in enumerate(bars):
        bh_px = int(bv * 1.45)
        bx = bx_start + i * 38
        bc = (54, 214, 196) if i < len(bars) - 2 else (250, 178, 56)
        d.rounded_rectangle([bx, ly1 - 30 - bh_px, bx + bw_bar, ly1 - 30], radius=5, fill=bc)

    # 4. Right Pane: Split Keyboard Battery + Layer + Vibe Coding Status
    rx0, ry0, rx1, ry1 = 626, ty1 + 28, wx1 - 30, wy1 - 28

    # Split Battery Card
    d.rounded_rectangle([rx0, ry0, rx1, ry0 + 286], radius=16, fill=(255, 255, 255), outline=(28, 34, 42), width=4)
    d.text((rx0 + 26, ry0 + 38), "SOFLE SPLIT LINK · 2.4G", fill=(24, 30, 38), font=f_med, anchor="lm")
    d.line([(rx0 + 20, ry0 + 68), (rx1 - 20, ry0 + 68)], fill=(210, 218, 228), width=3)

    bat_rows = [
        ("LEFT  HALF", 92, (36, 184, 112)),
        ("RIGHT HALF", 88, (36, 184, 112)),
        ("DONGLE BAT", 96, (26, 152, 226)),
    ]
    for i, (lbl, pct, col) in enumerate(bat_rows):
        by = ry0 + 106 + i * 62
        d.text((rx0 + 26, by), lbl, fill=(38, 46, 56), font=f_sm, anchor="lm")
        bar_x0, bar_x1 = rx0 + 216, rx1 - 92
        d.rounded_rectangle([bar_x0, by - 14, bar_x1, by + 14], radius=7, fill=(228, 234, 242), outline=(140, 150, 165), width=2)
        fill_x1 = bar_x0 + int((bar_x1 - bar_x0) * pct / 100.0)
        d.rounded_rectangle([bar_x0 + 2, by - 12, fill_x1, by + 12], radius=6, fill=col)
        d.text((rx1 - 24, by), f"{pct}%", fill=(22, 28, 36), font=f_sm, anchor="rm")

    # Active Layer Card
    ly_c0, ly_c1 = ry0 + 308, ry0 + 462
    d.rounded_rectangle([rx0, ly_c0, rx1, ly_c1], radius=16, fill=(255, 255, 255), outline=(28, 34, 42), width=4)
    d.text((rx0 + 26, ly_c0 + 38), "ACTIVE LAYER", fill=(90, 102, 118), font=f_sm, anchor="lm")
    d.rounded_rectangle([rx0 + 24, ly_c0 + 68, rx0 + 240, ly_c1 - 22], radius=10, fill=(32, 92, 216))
    d.text((rx0 + 132, ly_c0 + 100), "L0 QWERTY", fill=(255, 255, 255), font=f_med, anchor="mm")
    d.rounded_rectangle([rx0 + 258, ly_c0 + 68, rx1 - 24, ly_c1 - 22], radius=10, fill=(238, 242, 248), outline=(160, 170, 185), width=2)
    d.text(((rx0 + 258 + rx1 - 24) // 2, ly_c0 + 100), "HOST: MAC", fill=(32, 38, 46), font=f_sm, anchor="mm")

    # Vibe Coding Status Banner
    vb0, vb1 = ry0 + 484, ry1
    d.rounded_rectangle([rx0, vb0, rx1, vb1], radius=16, fill=(24, 34, 54), outline=(56, 178, 242), width=4)
    d.ellipse([rx0 + 28, (vb0 + vb1) // 2 - 14, rx0 + 56, (vb0 + vb1) // 2 + 14], fill=(56, 232, 148))
    d.text((rx0 + 76, vb0 + 52), "VIBE CODING · READY", fill=(242, 248, 255), font=f_med, anchor="lm")
    d.text((rx0 + 76, vb0 + 100), "FLOPPY: ACCEPT  ·  K2: ESC", fill=(140, 212, 248), font=f_sm, anchor="lm")

    img.save(TEX_DIR / "mac_screen_ui.png")
    print(f"[TEX] Saved 2.0in ST7789V Retro Macintosh UI ({W}x{H})")


def generate_promicro_and_ic_textures() -> None:
    """Generate dark matte-black ENIG ProMicro nRF52840 board texture & laser-etched IC markings."""
    # 1. ProMicro nRF52840 (33.3 x 18.0 mm -> 1665 x 900 px; drawn in REAR-VIEWER orientation:
    #    left = BLE antenna end (+X), right = USB-C end (-X), so silkscreen reads L->R naturally!)
    W, H = 1665, 900
    img = Image.new("RGB", (W, H), (22, 25, 31))
    d = ImageDraw.Draw(img)
    f_md = load_font(38, mono=True)
    f_sm = load_font(26, mono=True)

    # Subtle matte-black copper border over dark charcoal FR-4
    d.rectangle([18, 18, W - 18, H - 18], outline=(38, 44, 54), width=4)
    # 2x12 ENIG gold castellated edge pads along top (y=72) & bottom (y=H-72)
    # Rear view: x_pcb=3.08 (Pin1/24 near USB-C) is on RIGHT; Pin 1..12 (006..106) sit on TOP row (y=42.62),
    # Pin 24..13 (RAW..009) sit on BOTTOM row (y=27.38) matching fixed U1 Bottom rot=270!
    top_names = ["006", "008", "GND", "GND", "017", "020", "022", "024", "100", "011", "104", "106"]
    bot_names = ["RAW", "GND", "RST", "VCC", "031", "029", "002", "115", "113", "111", "010", "009"]
    for i in range(12):
        cx = int(W - (2.68 + i * 2.54) * 50)
        for row_y, lbl, ly_off in ((72, top_names[i], 148), (H - 72, bot_names[i], H - 148)):
            d.ellipse([cx - 44, row_y - 44, cx + 44, row_y + 44], fill=(232, 194, 100))
            d.ellipse([cx - 24, row_y - 24, cx + 24, row_y + 24], fill=(10, 12, 16))
            d.text((cx, ly_off), lbl, fill=(246, 248, 250), font=f_sm, anchor="mm")

    # 2.4 GHz Meander PCB BLE Antenna on LEFT edge of rear view (+X end of ProMicro)
    ax0 = 42
    d.rectangle([24, 175, ax0 + 188, H - 175], fill=(13, 15, 19))
    pts = [
        (ax0 + 165, 620), (ax0 + 110, 620), (ax0 + 110, 260), (ax0 + 60, 260),
        (ax0 + 60, 560), (ax0 + 10, 560), (ax0 + 10, 240),
    ]
    d.line(pts, fill=(232, 194, 100), width=22, joint="curve")
    d.text((W // 2 + 20, H // 2 - 140), "ProMicro nRF52840", fill=(246, 248, 250), font=f_md, anchor="mm")
    d.text((W // 2 + 20, H // 2 + 160), "SuperMini · 2.4G BLE", fill=(195, 204, 218), font=f_sm, anchor="mm")
    img.save(TEX_DIR / "promicro_top.png")

    # 2. Winbond W25Q128JVSIQ SOIC-8 top laser marking
    ic = Image.new("RGB", (512, 512), (26, 28, 32))
    di = ImageDraw.Draw(ic)
    di.ellipse([44, 44, 108, 108], fill=(46, 48, 54), outline=(72, 76, 84), width=4)  # Pin-1 dimple
    di.text((256, 175), "winbond", fill=(188, 194, 202), font=load_font(62, mono=False), anchor="mm")
    di.text((256, 275), "25Q128JVSIQ", fill=(198, 204, 212), font=load_font(52, mono=True), anchor="mm")
    di.text((256, 360), "2514   16MB", fill=(156, 162, 170), font=load_font(38, mono=True), anchor="mm")
    ic.save(TEX_DIR / "ic_w25q128.png")

    # 3. Nordic nRF52840 QFN-73 top laser marking
    ic2 = Image.new("RGB", (512, 512), (24, 26, 30))
    d2 = ImageDraw.Draw(ic2)
    d2.ellipse([48, 48, 92, 92], fill=(165, 170, 178))
    d2.text((256, 165), "NORDIC", fill=(188, 194, 204), font=load_font(54, mono=False), anchor="mm")
    d2.text((256, 262), "nRF52840", fill=(204, 210, 218), font=load_font(60, mono=True), anchor="mm")
    d2.text((256, 352), "QIAA  2508", fill=(154, 160, 170), font=load_font(38, mono=True), anchor="mm")
    ic2.save(TEX_DIR / "ic_nrf52840.png")
    print("[TEX] Saved ProMicro & IC laser-marking textures")


def main() -> int:
    TEX_DIR.mkdir(parents=True, exist_ok=True)
    spec = json.loads(SPEC_PATH.read_text(encoding="utf-8"))
    layout = json.loads(LAYOUT_PATH.read_text(encoding="utf-8"))
    generate_pcb_side("top", spec, layout)
    generate_pcb_side("bot", spec, layout)
    generate_mac_screen_ui()
    generate_promicro_and_ic_textures()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
