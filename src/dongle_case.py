"""Parametric build123d CAD generator for the Sofle-Dongle v1 Mini Apple Macintosh 128K
Rev 5.2 Zero-Deadlock, Blind-Plug & Forgiving DIY Build:
  - Slim 68.8 x 36.6 x 68.3 mm silhouette; BOTH standard & opaque shells print UPRIGHT on Z=0!
  - Exact 45-deg tangent plinth waist (0.00 mm^2 >45-deg plinth overhang!) & 45-deg teardrop crowns on ALL horizontal bores
  - Real 2.54 mm flush J_LCD header stackup + opened 42.2 x 32.0 mm (R0.70) zero-clip CRT window + 1.60 mm widened LCD cavity
  - Separate 0-support drop-in 360-deg blind-plug USB-C guide funnel (`mac_usbc_funnel`: 8.0x14.0 R2.2 well, 5.2x11.2 R1.7 backstop
    at X=-27.85..-27.05, rear-only retention wings -> 100% straight -Y LCD drop-in, fits Apple/Anker/100W boots, 100% poke-yoke!)
  - Open-rear drop-in `mac_power_slider` (2.10 mm fork U-notch + Z=0 chamfer + 6.50 mm slot) & poke-yoke `mac_reset_pin`
    (0.50 mm anti-preload gap + top-only key tab) -> ZERO assembly deadlock!
  - Fused "品" K2/K3/K4 guide block + one-sided bottom-only anti-stick chin buttons (0.28 mm PETG clearance)
  - Light-tight 5.20 mm Floppy Choc Keycap w/ solid 1.40 mm stem stop bridge, 1.05x2.85 mm chamfered PETG legs & 0.38 mm/side bezel
  - ALL 4 corners full-metal hardware: 4x M2x6 mm 90-deg KM countersunk screws (Ø4.90 mm tunnels fit 4 mm hex bits!)
    + 4x M2x12xΦ3.0 mm brass standoffs (Ø3.38 mm teardrop sockets, >=0.82 mm surrounding walls!)
  - Optional Opaque Shell + Seam-Clean Translucent PETG Light-Diffuser Ring Edition (`mac_front_opaque` untouched front body
    with 3 inboard shear tabs, `mac_back_opaque` >=1.25 mm M2 flange & 0-undercut buttresses, `mac_light_ring` 0.22 mm slip fit)
  - Generous anti-puncture 704050 battery bay (fits swelled 8.0 mm cell + tape!) with gentle 0.20 mm/side dual-bevel snap-nubs & pull notch.
"""

from __future__ import annotations

import math
from typing import Any

from build123d import (
    Align,
    Axis,
    Box,
    BuildLine,
    BuildPart,
    BuildSketch,
    CenterArc,
    Cone,
    Cylinder,
    Line,
    Locations,
    Plane,
    Polyline,
    RectangleRounded,
    chamfer,
    extrude,
    loft,
    make_face,
)

from dongle_config import MacDongleConfig


def _front_prism(cx: float, cz: float, w: float, h: float, r: float, y0: float, y1: float):
    """Extrude a rounded rectangle on the XZ plane along +Y from y0 to y1."""
    with BuildPart() as p:
        with BuildSketch(Plane.XZ.offset(-y0)):
            with Locations((cx, cz)):
                RectangleRounded(w, h, r)
        extrude(amount=-(y1 - y0))
    return p.part


def _loft_xz(
    cx0: float, cz0: float, w0: float, h0: float, r0: float, y0: float,
    cx1: float, cz1: float, w1: float, h1: float, r1: float, y1: float,
):
    """Loft smoothly between two XZ rounded rectangles from y0 to y1."""
    with BuildPart() as p:
        with BuildSketch(Plane.XZ.offset(-y0)):
            with Locations((cx0, cz0)):
                RectangleRounded(w0, h0, r0)
        with BuildSketch(Plane.XZ.offset(-y1)):
            with Locations((cx1, cz1)):
                RectangleRounded(w1, h1, r1)
        loft()
    return p.part


def _loft_yz(
    cy0: float, cz0: float, dy0: float, dz0: float, r0: float, x0: float,
    cy1: float, cz1: float, dy1: float, dz1: float, r1: float, x1: float,
):
    """Loft smoothly between two YZ rounded rectangles from x0 to x1 (Plane.YZ local X=+Y_w, Y=+Z_w, normal=+X_w)."""
    with BuildPart() as p:
        with BuildSketch(Plane.YZ.offset(x0)):
            with Locations((cy0, cz0)):
                RectangleRounded(dy0, dz0, r0)
        with BuildSketch(Plane.YZ.offset(x1)):
            with Locations((cy1, cz1)):
                RectangleRounded(dy1, dz1, r1)
        loft()
    return p.part


def _yz_prism(cy: float, cz: float, dy: float, dz: float, r: float, x0: float, x1: float):
    """Extrude a rounded rectangle on the YZ plane along +X from x0 to x1."""
    with BuildPart() as p:
        with BuildSketch(Plane.YZ.offset(x0)):
            with Locations((cy, cz)):
                RectangleRounded(dy, dz, r)
        extrude(amount=(x1 - x0))
    return p.part


def _teardrop_y(cx: float, cz: float, r: float, y0: float, y1: float, cap_w: float | None = None):
    """Horizontal cylinder along +Y with exact 45-deg flat-capped FDM teardrop crown (+Z up, ZERO top-arch sag!).

    Uses cap_w = 0.72 * r by default -> h_top = 1.054 * r (guaranteed > r with exact 45-deg side tangents
    and a tiny crisp horizontal top bridge!).
    """
    cw = (0.72 * r) if cap_w is None else cap_w
    s = r / math.sqrt(2.0)
    h_top = r * math.sqrt(2.0) - 0.5 * cw
    p_l = (cx - s, cz + s)
    p_r = (cx + s, cz + s)
    t_l = (cx - 0.5 * cw, cz + h_top)
    t_r = (cx + 0.5 * cw, cz + h_top)
    with BuildPart() as p:
        with BuildSketch(Plane.XZ.offset(-y0)):
            with BuildLine():
                CenterArc((cx, cz), r, 135.0, 270.0)
                Line(p_r, t_r)
                Line(t_r, t_l)
                Line(t_l, p_l)
            make_face()
        extrude(amount=-(y1 - y0))
    return p.part


def _teardrop_z(r: float, length: float, cap_w: float | None = None):
    """Teardrop cylinder extruded along +Z from Z=0..length (crown points along +Y_local; for rotated rear magnets!)."""
    cw = (0.72 * r) if cap_w is None else cap_w
    s = r / math.sqrt(2.0)
    h_top = r * math.sqrt(2.0) - 0.5 * cw
    with BuildPart() as p:
        with BuildSketch(Plane.XY):
            with BuildLine():
                CenterArc((0.0, 0.0), r, 135.0, 270.0)
                Line((s, s), (0.5 * cw, h_top))
                Line((0.5 * cw, h_top), (-0.5 * cw, h_top))
                Line((-0.5 * cw, h_top), (-s, s))
            make_face()
        extrude(amount=length)
    return p.part


def _build_usbc_shell_cutout(cfg: MacDongleConfig, side: str):
    """Clean outer-wall-only 50/50 U-window & stepped bezel seat for drop-in `mac_usbc_funnel` (ZERO inward boss!).

    Keeps `mac_front` left interior 100% clear past X = -35.00 mm (straight -Y drop-in for 2.0" LCD!)
    and keeps `mac_back` left interior 100% clear for left rear magnet pockets!
    """
    c = cfg.usbc_funnel_clear                           # 0.25 mm slip fit per side
    c_bez = c + 0.10                                    # 0.35 mm generous clearance on 45-deg mating bezel cones!
    barrel_h = cfg.usbc_h + 2.0 * cfg.usbc_funnel_wall  # 10.40 mm (Y in [12.20, 22.60])
    barrel_w = cfg.usbc_w + 2.0 * cfg.usbc_funnel_wall  # 16.40 mm (Z in [32.80, 49.20])
    flange_add = 0.80                                   # Outer stop lip +0.80 mm/side (12.00 x 18.00 mm)
    x_out = cfg.body_x0                                 # -37.20 mm
    x_step = x_out + 0.75                               # -36.45 mm (leaves >=0.85mm solid outer wall seat behind 45-deg loft!)
    x_ramp_in = x_step + flange_add                     # -35.65 mm (45-deg self-centering bezel loft!)
    x_wall_in = cfg.body_x0 + 2.50                      # -34.70 mm (clears 2.20 mm outer wall cleanly)

    # Full barrel through-cut + stepped 45-deg outer bezel counterbore (cut cleanly by side)
    barrel_cut = _yz_prism(
        cfg.usbc_y, cfg.usbc_z, barrel_h + 2.0 * c, barrel_w + 2.0 * c, 2.40 + c,
        x_out - 0.20, x_wall_in,
    )
    bezel_outer = _yz_prism(
        cfg.usbc_y, cfg.usbc_z, barrel_h + 2.0 * (flange_add + c_bez), barrel_w + 2.0 * (flange_add + c_bez), 2.40 + flange_add + c_bez,
        x_out - 0.20, x_step + 0.05,
    )
    bezel_loft = _loft_yz(
        cfg.usbc_y, cfg.usbc_z, barrel_h + 2.0 * (flange_add + c_bez), barrel_w + 2.0 * (flange_add + c_bez), 2.40 + flange_add + c_bez, x_step,
        cfg.usbc_y, cfg.usbc_z, barrel_h + 2.0 * c, barrel_w + 2.0 * c, 2.40 + c, x_ramp_in,
    )
    cut = barrel_cut + bezel_outer + bezel_loft
    if side == "front":
        clip = Box(6.0, 20.0, 30.0, align=(Align.CENTER, Align.MAX, Align.CENTER)).translate(
            (x_out + 1.0, cfg.front_depth + 0.20, cfg.usbc_z)
        )
    else:
        clip = Box(6.0, 20.0, 30.0, align=(Align.CENTER, Align.MIN, Align.CENTER)).translate(
            (x_out + 1.0, cfg.front_depth - 0.20, cfg.usbc_z)
        )
    return cut & clip


def build_usbc_funnel(cfg: MacDongleConfig):
    """Separate 0-Support Flat-Printable 360-deg Recessed Blind-Plug USB-C Guide Funnel (`mac_usbc_funnel`).

    Slides straight +X from the outside into `mac_front`'s left U-window AFTER PCBA+LCD is seated, then gets
    captured axially in BOTH ±X directions when `mac_back` closes:
      - Outer flush 45-deg stepped stop bezel (`X=-37.20..-35.45`) stops inward +X cable push against shell!
      - Rear-half ±Z inner retention wings (`Y=17.75..22.50, X=-34.75..-33.55`) sit inside `mac_back` left wall
        -> stop outward -X pull-out AND act as a 100% poke-yoke against 180-deg reversed installation!
      - Deep 8.00 x 14.00 mm (R2.20) enclosed recessed well reaches `X=-27.85` (0.05 mm before USB-C mouth -27.80
        -> FULL 6.55-6.60 mm latch depth on Apple, Generic, Anker R1.8, Braided/100W 7.0x13.0 & 7.4x13.4 boots!)
      - Solid 0.80 mm (5 Z-layers flat-printed) 360-deg closed backstop (`X=-27.85..-27.05`) w/ 5.20 x 11.20 mm (R1.70)
        socket aperture -> IMPOSSIBLE to push a plug tip astray into hollow shell cavity!
      - Prints inner-backstop DOWN (`Z_print = 0` at `X_w = usbc_backstop_x1 = -27.05`, `Z_print = (-27.05) - X_w`)
        with ALL transitions >=45-deg -> ZERO overhangs, ZERO supports!
      - Mount transform (Print -> World): rot=(0, -90, 0), loc=(usbc_backstop_x1, usbc_y, usbc_z).
    """
    wall = cfg.usbc_funnel_wall                         # 1.20 mm
    barrel_h = cfg.usbc_h + 2.0 * wall                  # 10.40 mm (Y in [12.20, 22.60])
    barrel_w = cfg.usbc_w + 2.0 * wall                  # 16.40 mm (Z in [32.80, 49.20])
    flange_add = 0.80                                   # Outer stop lip +0.80 mm/side (12.00 x 18.00 mm)
    x_back = cfg.usbc_backstop_x1                       # -27.20 mm (Z_print = 0.00; 0.60 mm clear of ProMicro -26.60!)
    x_well = cfg.usbc_well_end_x                        # -27.85 mm (Z_print = 0.65)
    x_outer = cfg.body_x0                               # -37.20 mm (Z_print = 10.00)
    x_step = x_outer + 0.75                             # -36.45 mm (Z_print = 9.25)
    x_ramp_in = x_step + flange_add                     # -35.65 mm (Z_print = 8.45)

    # 1. Main barrel (`X_w = -36.45 .. -27.20`) + 45-deg front-inner Carrier PCB clearance bevel on `-Y` corner!
    #    At `X_w = -27.20`, outer `-Y` starts at `Y_w = 13.70` (0.50 mm clear behind Carrier PCB -> survives (-0.20,+0.20) float!)
    barrel = _yz_prism(cfg.usbc_y, cfg.usbc_z, barrel_h, barrel_w, 2.40, x_step, x_back)
    y_bar_lo = cfg.usbc_y - 0.5 * barrel_h              # 12.20 mm
    y_pcb_clear = cfg.pcb_back_y + 0.50                 # 13.70 mm (0.50 mm clear behind Carrier PCB -> clears full (-0.20,+0.20) float!)
    dy_bev = y_pcb_clear - y_bar_lo                     # 1.50 mm
    with BuildPart() as p_pcb_bev:
        with BuildSketch(Plane.XY.offset(cfg.usbc_z - 0.5 * barrel_w - 1.0)):
            with BuildLine():
                Polyline([
                    (x_back + 0.20, y_bar_lo - 0.20),
                    (x_back + 0.20, y_pcb_clear),
                    (x_back - dy_bev, y_bar_lo - 0.20),
                    (x_back + 0.20, y_bar_lo - 0.20),
                ])
            make_face()
        extrude(amount=barrel_w + 2.0)
    barrel = barrel - p_pcb_bev.part

    # 2. Outer flush 45-deg stepped stop flange (`X_w = -37.20 .. -35.65`)
    flange_loft = _loft_yz(
        cfg.usbc_y, cfg.usbc_z, barrel_h + 2.0 * flange_add, barrel_w + 2.0 * flange_add, 2.40 + flange_add, x_step,
        cfg.usbc_y, cfg.usbc_z, barrel_h, barrel_w, 2.40, x_ramp_in,
    )
    flange_lip = _yz_prism(
        cfg.usbc_y, cfg.usbc_z, barrel_h + 2.0 * flange_add, barrel_w + 2.0 * flange_add, 2.40 + flange_add,
        x_outer, x_step + 0.04,
    )

    # 3. Rear-half ±Z inner pull-out retention wings (`Y_w = 17.75 .. 22.05`, `X_w = -34.75 .. -33.55` + EXACT 45-deg print ramp!):
    wy0, wy1 = cfg.front_depth + 0.35, 22.05            # [17.75, 22.05] -> 0.35 mm clear ahead of rail_b (22.40)!
    wx_out = cfg.body_x0 + 2.45                         # -34.75 mm (0.25 mm inside mac_back inner wall -35.00!)
    wx_in = wx_out + 1.20                               # -33.55 mm (1.20 mm solid wing thickness)
    wing_h = 1.40                                       # Protrudes 1.40 mm above/below barrel -> locks solidly behind mac_back!
    wing_embed = 0.60
    wx_ramp = wx_in + (wing_h + wing_embed)             # Exact 45.0-deg print ramp across full (wing_h + wing_embed) = 2.00 mm Z!
    wings = None
    for sz in (-1.0, +1.0):
        z_base = cfg.usbc_z + sz * (0.5 * barrel_w - wing_embed)
        z_tip = cfg.usbc_z + sz * (0.5 * barrel_w + wing_h)
        with BuildPart() as p_w:
            with BuildSketch(Plane.XZ.offset(-wy0)):
                with BuildLine():
                    Polyline([
                        (wx_out, z_base),
                        (wx_out, z_tip),
                        (wx_in, z_tip),
                        (wx_ramp, z_base),
                        (wx_out, z_base),
                    ])
                make_face()
            extrude(amount=-(wy1 - wy0))
        wings = p_w.part if wings is None else (wings + p_w.part)

    body = barrel + flange_loft + flange_lip + wings

    # 4. Inner 8.00 x 14.00 mm (R2.20) recessed plug-boot guide well + 1.00 mm 45-deg outer entry bevel
    ch = cfg.usbc_chamfer                               # 1.00 mm
    ext = 0.15
    outer_bevel = _loft_yz(
        cfg.usbc_y, cfg.usbc_z, cfg.usbc_h + 2.0 * (ch + ext), cfg.usbc_w + 2.0 * (ch + ext), cfg.usbc_r + ch + ext, x_outer - ext,
        cfg.usbc_y, cfg.usbc_z, cfg.usbc_h, cfg.usbc_w, cfg.usbc_r, x_outer + ch,
    )
    boot_well = _yz_prism(
        cfg.usbc_y, cfg.usbc_z, cfg.usbc_h, cfg.usbc_w, cfg.usbc_r,
        x_outer + ch - 0.05, x_well,
    )

    # 5. Closed 0.65 mm inner backstop aperture (`5.20 x 11.20 R1.70`) w/ 0.16 mm Z_print=0 elephant-foot relief chamfer!
    sock_cut = _yz_prism(
        cfg.usbc_y, cfg.usbc_z, cfg.usbc_socket_h, cfg.usbc_socket_w, cfg.usbc_socket_r,
        x_well - 0.05, x_back + 0.25,
    )
    ef = 0.16
    sock_ef = _loft_yz(
        cfg.usbc_y, cfg.usbc_z, cfg.usbc_socket_h, cfg.usbc_socket_w, cfg.usbc_socket_r, x_back - ef,
        cfg.usbc_y, cfg.usbc_z, cfg.usbc_socket_h + 2.0 * (ef + 0.05), cfg.usbc_socket_w + 2.0 * (ef + 0.05), cfg.usbc_socket_r + ef + 0.05, x_back + 0.05,
    )
    world_part = body - outer_bevel - boot_well - sock_cut - sock_ef

    # Transform World -> Print frame (`Z_print = 0` at `X_w = usbc_backstop_x1`, `Z_print = (-27.05) - X_w >= 0`):
    return world_part.translate((-x_back, -cfg.usbc_y, -cfg.usbc_z)).rotate(Axis.Y, 90)


def _build_power_cutout(cfg: MacDongleConfig):
    """Open-rear drop-in right-flank thumb scallop + widened sliding U-slot + forgiving raceway inside `mac_front`.

    Opens straight out the rear seam (`Y = 17.38`) so PCBA+LCD drops straight `-Y` into `mac_front` FIRST,
    then `mac_power_slider` drops straight `-Y` onto the visible ALPS nub, and `mac_back` (or `mac_light_ring`)
    positively retains it rearward at `Y = 17.42`! Eliminates the Catch-22 assembly deadlock & thin rear rims!
      - Widened Z slot: `6.50 mm` (`±1.35 mm` travel for 3.80 mm paddle vs `±0.75 mm` ALPS stroke -> `0.60 mm` margin!)
      - Widened Z raceway: `11.40 mm` (`±1.60 mm` travel for 8.20 mm captive T-flange!)
    """
    x_outer = cfg.body_x1           # +31.60 mm
    x_floor = x_outer - 0.95        # +30.65 mm
    x_inner = x_outer - 2.60        # +29.00 mm (1.65 mm solid guide wall under scallop!)
    x_pocket = 27.10                # Clears pcb_cav (+27.25) & oled_cav (+28.50) cleanly
    y_open = cfg.front_depth + 2.50  # +19.90 mm (> max R=2.20 -> rear U-mouth opens 100% straight parallel w/ ZERO slivers!)

    # Outer ergonomic beveled thumb dish open cleanly to rear seam (Y = 12.10 .. 17.70, Z = 26.50 ± 5.50)
    sc_cy = 0.5 * (12.10 + y_open)
    sc_dy = y_open - 12.10
    scallop = _loft_yz(
        sc_cy, cfg.sw_pwr_z, sc_dy - 1.20, 9.40, 1.60, x_floor,
        sc_cy + 0.60, cfg.sw_pwr_z, sc_dy + 0.40, 11.20, 2.20, x_outer + 0.14,
    )
    # Open-rear through-slot (Y = 12.90 .. 17.70, Z = 26.50 ± 3.25 = 6.50 mm tall -> +0.60 mm stroke margin!)
    slot = Box(
        (x_floor + 0.25) - (x_inner - 0.10), y_open - 12.90, 6.50,
        align=(Align.MIN, Align.MIN, Align.CENTER),
    ).translate((x_inner - 0.10, 12.90, cfg.sw_pwr_z))
    # Open-rear forgiving captive flange raceway (Y = 11.95 .. 17.70, Z = 26.50 ± 5.70 = 11.40 mm tall!)
    flange_cav = Box(
        x_inner - x_pocket, y_open - 11.95, 11.40,
        align=(Align.MIN, Align.MIN, Align.CENTER),
    ).translate((x_pocket, 11.95, cfg.sw_pwr_z))
    return scallop + slot + flange_cav


def _build_reset_cutout(cfg: MacDongleConfig):
    """Open-rear drop-in right-flank protective finger recess + forgiving U-slot + top-keyed poke-yoke pocket in `mac_front`.

    Opens straight out the rear seam (`Y = 17.38`) so PCBA+LCD drops straight `-Y` into `mac_front` FIRST,
    then `mac_reset_pin` drops straight `-Y` in ONE orientation only (top-only `+Z` poke-yoke keyway!),
    and `mac_back` (or `mac_light_ring`) positively retains it rearward at `Y = 17.42`!
    """
    x_outer = cfg.body_x1             # +31.60 mm
    x_recess = x_outer - 0.85         # +30.75 mm (0.85 mm protective finger recess!)
    x_seat_out = x_outer - 1.75       # +29.85 mm (+0.15 mm outward play before flare hits 45-deg seat!)
    x_seat_in = x_seat_out - 0.60     # +29.25 mm
    x_clear_in = 27.60                # Opens cleanly into oled_cav right wall @ +28.50
    y_open = cfg.front_depth + 2.50   # +19.90 mm (> max R=1.90 -> 100% straight parallel rear U-mouth, ZERO pinch or slivers!)

    # 1. Outer protective beveled finger recess open to rear seam (`Y = 12.40 .. 17.70, Z = 57.50 ± 3.60`)
    rc_cy = 0.5 * (12.40 + y_open)
    rc_dy = y_open - 12.40
    recess = _loft_yz(
        rc_cy, cfg.rsw1_z, rc_dy - 1.00, 5.80, 1.40, x_recess,
        rc_cy + 0.50, cfg.rsw1_z, rc_dy + 0.40, 7.40, 1.90, x_outer + 0.14,
    )
    # 2. Forgiving open-rear guide U-slot (`Y = 13.25 .. 17.70`, `Z = 57.50 ± 2.55` = 5.10 mm -> 0.30 mm/side!)
    y_sl0 = 13.25
    sl_cy = 0.5 * (y_sl0 + y_open)
    sl_dy = y_open - y_sl0
    slot = _yz_prism(sl_cy, cfg.rsw1_z, sl_dy, 5.10, 1.35, x_seat_out - 0.03, x_recess + 0.20)
    # 3. Internal 45-deg self-centering captive seat loft (`5.10 -> 6.30 mm` tall in Z)
    seat_loft = _loft_yz(
        sl_cy, cfg.rsw1_z, sl_dy, 6.30, 1.55, x_seat_in,
        sl_cy, cfg.rsw1_z, sl_dy, 5.10, 1.35, x_seat_out,
    )
    # 4. Captive collar U-pocket (`Z = 57.50 ± 3.15` = 6.30 mm -> 0.30 mm/side around 5.70 mm collar!)
    collar_cav = _yz_prism(sl_cy, cfg.rsw1_z, sl_dy, 6.30, 1.55, x_clear_in, x_seat_in + 0.05)
    # 5. Asymmetric TOP-ONLY (+Z) poke-yoke keyway (`Z = 60.10 .. 61.45`, `Y = 14.20 .. 17.70`, `X = 27.10 .. 29.75`):
    #    Accepts `mac_reset_pin`'s top key tab (+0.70 mm) ONLY right-side up (0.30+ mm clear at rest & full -0.75 press!);
    #    blocks 180-deg flip completely!
    pokeyoke_keyway = Box(
        x_seat_out - 27.10, y_open - 14.20, 1.35,
        align=(Align.MIN, Align.MIN, Align.MIN),
    ).translate((27.10, 14.20, cfg.rsw1_z + 2.60))
    return recess + slot + seat_loft + collar_cav + pokeyoke_keyway


def compute_wedge_frame(cfg: MacDongleConfig) -> dict[str, Any]:
    """Compute exact world-frame & print-frame transform for the sculpted hollow floating arch stand."""
    dy_back = cfg.top_rear_depth - cfg.mid_depth
    dz_back = cfg.body_z1 - cfg.pivot_z
    l_back = math.hypot(dy_back, dz_back)
    ty, tz = dy_back / l_back, dz_back / l_back       # Tangent UP along rear CRT plane
    ny, nz = dz_back / l_back, -dy_back / l_back      # Outward normal (+Y, +Z)

    ay, az = cfg.mid_depth + 0.05 * ny, cfg.pivot_z + 0.05 * nz
    by, bz = cfg.mid_depth + cfg.wedge_ab_len * ty + 0.05 * ny, cfg.pivot_z + cfg.wedge_ab_len * tz + 0.05 * nz

    # Exact coplanar heel C1-C2 for -30 deg reclined Desk Console (coplanar with 45-deg plinth rear edge (plinth_y1, 0.0)):
    plinth_y1 = cfg.bot_rear_depth - cfg.plinth_rear_inset
    c1z, c2z = 11.00, 14.00
    c1y = plinth_y1 + math.sqrt(3.0) * c1z
    c2y = plinth_y1 + math.sqrt(3.0) * c2z

    sy, sz = c2y - by, c2z - bz
    spine_len = math.hypot(sy, sz)
    uy, uz = sy / spine_len, sz / spine_len           # Unit vector along B -> C2 (+Y_print)
    vy, vz = -uz, uy                                  # Normal vector (Z_print <= 0)
    mount_rot_x_deg = math.degrees(math.atan2(uz, uy))
    macro_screen_deg = 90.0 + mount_rot_x_deg
    return {
        "ty": ty, "tz": tz, "ny": ny, "nz": nz,
        "A": (ay, az), "B": (by, bz), "C1": (c1y, c1z), "C2": (c2y, c2z),
        "uy": uy, "uz": uz, "vy": vy, "vz": vz,
        "spine_len": spine_len,
        "mount_loc": (cfg.body_cx, by, bz),
        "mount_rot_x_deg": mount_rot_x_deg,
        "macro_screen_deg": macro_screen_deg,
    }


def _vertical_tongue(x0: float, x1: float, y0: float, y1: float, z0: float, z1: float):
    """Self-supporting alignment tongue protruding +Y from y0..y1 with an exact 45-deg bottom bevel (upright print!)."""
    dy = y1 - y0
    with BuildPart() as p:
        with BuildSketch(Plane.YZ.offset(x0)):
            with BuildLine():
                Polyline([
                    (y0, z0 - dy),
                    (y1, z0),
                    (y1, z1),
                    (y0, z1),
                    (y0, z0 - dy),
                ])
            make_face()
        extrude(amount=(x1 - x0))
    return p.part


def _beveled_groove(x0: float, x1: float, y0: float, y1: float, z0: float, z1: float):
    """Vertical/horizontal rabbet alignment groove with exact 45-deg top ceiling bevel (ZERO trapped internal supports!)."""
    dy = y1 - y0
    with BuildPart() as p:
        with BuildSketch(Plane.YZ.offset(x0)):
            with BuildLine():
                Polyline([
                    (y0, z0),
                    (y1, z0),
                    (y1, z1),
                    (y0, z1 + dy),
                    (y0, z0),
                ])
            make_face()
        extrude(amount=(x1 - x0))
    return p.part


def _build_mac_front_core(cfg: MacDongleConfig, *, include_outer_tongues: bool):
    """Core Macintosh 128K Monolithic Front CRT Shell (Y = 0.0 .. 17.38 mm, UPRIGHT Z=0 print!).

    100% shared between standard translucent `mac_front` and opaque `mac_front_opaque` (ZERO cuts into Y <= 17.38
    on opaque edition -> zero socket breaches, zero thin side-switch rims, zero corner slivers!).
    """
    front_y1 = cfg.front_depth - 0.02   # 17.38 mm

    # 1. Main front shell block + crisp 0.85 mm front perimeter chamfer
    front = _front_prism(cfg.body_cx, cfg.body_cz, cfg.body_w, cfg.body_h, cfg.outer_r, 0.0, front_y1)
    front_edges = front.edges().filter_by(lambda e: abs(e.center().Y) < 0.05)
    front = chamfer(front_edges, length=cfg.front_chamfer)

    # 1b. Exact 45-deg Tangent Self-Supporting Macintosh Plinth Waist (0.00 mm^2 >45-deg plinth overhang & 0.00 mm flat lip!):
    #     Two-stage loft: Z=2.20..4.50 blends front Y cleanly to front_chamfer (0.85), Z=4.50..5.21 finishes X to R2.40 45-deg tangent!
    px0_f, px1_f = cfg.body_x0 + cfg.plinth_inset, cfg.body_x1 - cfg.plinth_inset   # [-34.80, +29.20]
    px0_m, px1_m = cfg.body_x0 + 1.15, cfg.body_x1 - 1.15                           # [-36.05, +30.45] @ Z=4.50
    px0_t, px1_t = cfg.body_x0 + 0.70, cfg.body_x1 - 0.70                           # [-36.50, +30.90] (45-deg tangent of R2.40!)
    py0_f = 2.20
    py0_t = cfg.front_chamfer                                                        # 0.85 (exact flush at Z=4.50!)
    z_loft_top = cfg.body_z0 + 0.71                                                  # 5.21 mm
    plinth_foot = Box(px1_f - px0_f, front_y1 - py0_f, cfg.plinth_foot_h, align=(Align.MIN, Align.MIN, Align.MIN)).translate(
        (px0_f, py0_f, 0.0)
    )
    with BuildPart() as p_plinth_loft1:
        with BuildSketch(Plane.XY.offset(cfg.plinth_foot_h)):
            with BuildLine():
                Polyline([
                    (px0_f, py0_f), (px1_f, py0_f), (px1_f, front_y1), (px0_f, front_y1), (px0_f, py0_f),
                ])
            make_face()
        with BuildSketch(Plane.XY.offset(cfg.body_z0)):
            with BuildLine():
                Polyline([
                    (px0_m, py0_t), (px1_m, py0_t), (px1_m, front_y1), (px0_m, front_y1), (px0_m, py0_t),
                ])
            make_face()
        loft()
    with BuildPart() as p_plinth_loft2:
        with BuildSketch(Plane.XY.offset(cfg.body_z0)):
            with BuildLine():
                Polyline([
                    (px0_m, py0_t), (px1_m, py0_t), (px1_m, front_y1), (px0_m, front_y1), (px0_m, py0_t),
                ])
            make_face()
        with BuildSketch(Plane.XY.offset(z_loft_top)):
            with BuildLine():
                Polyline([
                    (px0_t, py0_t), (px1_t, py0_t), (px1_t, front_y1), (px0_t, front_y1), (px0_t, py0_t),
                ])
            make_face()
        loft()
    front = front + plinth_foot + p_plinth_loft1.part + p_plinth_loft2.part

    # 2. Deep stepped CRT bezel hood + ZERO-CLIP 42.20 x 32.00 mm (R0.70) active screen aperture + 45-deg upright top bevel
    glass_cz = cfg.oled_cz + cfg.oled_glass_offset_z
    crt_hood = _loft_xz(
        cfg.oled_cx, glass_cz, cfg.crt_hood_w, cfg.crt_hood_h, 2.6, -0.10,
        cfg.oled_cx, glass_cz, cfg.oled_win_w, cfg.oled_win_h, cfg.oled_win_r, cfg.crt_hood_depth,
    )
    crt_aperture = _front_prism(
        cfg.oled_cx, glass_cz, cfg.oled_win_w, cfg.oled_win_h, cfg.oled_win_r,
        cfg.crt_hood_depth - 0.10, cfg.front_depth + 0.20,
    )
    # Widened 44.70 x 34.70 mm (0.35 mm/side) acrylic/PETG lens pocket (Y = 2.25 .. 3.95 -> 0.90 mm bezel lip behind hood!)
    acrylic_pocket = _front_prism(
        cfg.oled_cx, glass_cz, cfg.oled_acrylic_w + 0.70, cfg.oled_acrylic_h + 0.70, 2.2,
        2.25, 3.95,
    )
    # 45-deg self-supporting upright ceiling transition from acrylic_pocket top (60.19 @ Y=2.25) up to oled_cav top (62.19 @ Y=4.25)
    ap_z1 = glass_cz + 0.5 * (cfg.oled_acrylic_h + 0.70)   # 60.19
    oc_z1 = cfg.oled_cz + 0.5 * (cfg.oled_mod_h + 1.60)    # 62.19
    dy_ap = oc_z1 - ap_z1                                  # 2.00 mm (exact 45-deg!)
    with BuildPart() as p_ap_bevel:
        with BuildSketch(Plane.YZ.offset(cfg.oled_cx - 0.5 * (cfg.oled_acrylic_w + 0.70) + 1.8)):
            with BuildLine():
                Polyline([
                    (2.25, ap_z1 - 0.15),
                    (2.25 + dy_ap + 0.10, ap_z1 - 0.15),
                    (2.25 + dy_ap + 0.10, oc_z1),
                    (2.25 + dy_ap, oc_z1),
                    (2.25, ap_z1),
                    (2.25, ap_z1 - 0.15),
                ])
            make_face()
        extrude(amount=(cfg.oled_acrylic_w + 0.70) - 3.6)
    front = front - crt_hood - crt_aperture - acrylic_pocket - p_ap_bevel.part

    # 3. Widened interior LCD (+1.60 mm = 0.80 mm/side, starting at Y=3.85!), Carrier PCB & lower chin cavities
    oled_cav = _front_prism(
        cfg.oled_mod_cx, cfg.oled_cz, cfg.oled_mod_w + 1.60, cfg.oled_mod_h + 1.60, 1.0,
        3.85, cfg.front_depth + 0.20,
    )
    # Precision Carrier PCB pocket (Y = 11.45 .. 17.60): locates 54x56mm PCB cleanly in X (±27.25) & Z (5.83..62.30)!
    pcb_cav = _front_prism(
        0.0, 0.5 * (5.83 + 62.30), cfg.pcb_w + 0.50, 62.30 - 5.83, 1.8,
        cfg.pcb_front_y - 0.15, cfg.front_depth + 0.20,
    )
    lower_cav = _front_prism(
        0.0, 14.50, cfg.pcb_w + 0.40, 16.00, 1.2,
        3.85, cfg.front_depth + 0.20,
    )
    front = front - oled_cav - pcb_cav - lower_cav

    # 4. Iconic Macintosh front chin details:
    badge_cut = _front_prism(cfg.badge_x, cfg.badge_z, cfg.badge_w, cfg.badge_h, 0.5, -0.1, 0.65)
    front = front - badge_cut

    chin_line = Box(cfg.body_w - 6.0, 0.55, 0.55, align=(Align.CENTER, Align.CENTER, Align.CENTER)).translate(
        (cfg.body_cx, 0.20, 23.60)
    )
    front = front - chin_line

    # Right chin: SW1 Kailh Choc V1 Floppy-Slot button aperture (forgiving 0.38 mm/side bezel -> zero wobble rub, zero PCB peek!)
    floppy_well = _front_prism(
        cfg.sw1_x, cfg.sw1_z,
        cfg.floppy_cap_w + 2.0 * cfg.floppy_well_clear,
        cfg.floppy_cap_h + 2.0 * cfg.floppy_well_clear,
        0.98, -0.1, cfg.pcb_front_y - 4.90,
    )
    choc_pocket = _front_prism(
        cfg.sw1_x, cfg.sw1_z, 14.80, 14.60, 0.8,
        cfg.pcb_front_y - 5.15, cfg.front_depth + 0.2,
    )
    front = front - floppy_well - choc_pocket

    # 4b. Left chin: FLOOR-TO-SCREEN MONOLITHIC PRISMATIC BUTTON GUIDE BLOCK (Y = 1.00 .. 8.80, Z = body_z0 .. screen_shelf_z)!
    guide_y1 = cfg.pcb_front_y - 2.80   # 8.80 mm (0.75 mm clear of C26638 switches at Y = 9.55 mm!)
    screen_shelf_z = cfg.oled_cz - 0.5 * (cfg.oled_mod_h + 1.60)  # 23.49 mm (exact oled_cav bottom face!)
    guide_block = Box(14.40, guide_y1 - 1.00, screen_shelf_z - cfg.body_z0, align=(Align.CENTER, Align.MIN, Align.MIN)).translate(
        (-8.00, 1.00, cfg.body_z0)
    )
    front = front + guide_block

    # Carve 3 ONE-SIDED (-Z bottom retention ONLY, 100% DEAD-FLAT +Z top bridge!) prismatic button chutes (0.28 mm/side!):
    for (bx, bz), bw, bh in (
        (cfg.sw2_xz, cfg.k23_w, cfg.k23_h),
        (cfg.sw3_xz, cfg.k23_w, cfg.k23_h),
        (cfg.sw4_xz, cfg.k4_w, cfg.k4_h),
    ):
        sw_chute = bw + 2.0 * cfg.btn_clear
        sh_chute = bh + 2.0 * cfg.btn_clear
        sh_rear = sh_chute + 1.00          # +1.00 mm retention drop on -Z BOTTOM ONLY (top stays flush!)
        bz_rear = bz - 0.50                # Keeps top face dead-flat at bz + sh_chute/2!
        chute_front = _front_prism(bx, bz, sw_chute, sh_chute, 0.88, -0.10, 4.62)
        chute_ramp = _loft_xz(
            bx, bz, sw_chute, sh_chute, 0.88, 4.60,
            bx, bz_rear, sw_chute, sh_rear, 0.88, 5.60,  # Exact 45-deg downward step on bottom, 0-deg flat on top!
        )
        chute_rear = _front_prism(bx, bz_rear, sw_chute, sh_rear, 0.88, 5.58, guide_y1 + 0.15)
        front = front - chute_front - chute_ramp - chute_rear

    # 4c. Clean Outer-Wall USB-C U-Window (for drop-in `mac_usbc_funnel`, ZERO inward boss!) + Open-Rear SW_PWR & RSW1!
    front = front - _build_usbc_shell_cutout(cfg, "front") - _build_power_cutout(cfg) - _build_reset_cutout(cfg)

    # 5. Carrier PCB MH1/MH2 Locating Bosses & 45-deg Self-Supporting Ø1.80 mm Alignment Pegs (X = ±24.50, Z = 8.50):
    #    - Narrowed Ø1.80 mm (0.20 mm/side clear inside Ø2.20 mm MH1/MH2) + 45-deg underside support rib -> ZERO droop!
    for mx in cfg.mh_xs:
        boss_len = (cfg.pcb_front_y - 0.10) - 2.10  # 9.40 mm (Y = 2.10 .. 11.50)
        boss = _teardrop_y(mx, cfg.mh_z, 2.40, 2.10, cfg.pcb_front_y - 0.10)
        gusset = Box(4.80, boss_len, cfg.mh_z - 5.80, align=(Align.CENTER, Align.MIN, Align.MIN)).translate(
            (mx, 2.10, 5.80)
        )
        # Ø1.80 mm PCB alignment peg (Y = 11.45 .. 12.85) + conical lead-in tip + 45-deg underside print support fin!
        peg = Cylinder(0.90, 1.40, align=(Align.CENTER, Align.CENTER, Align.MIN)).rotate(Axis.X, -90).translate(
            (mx, cfg.pcb_front_y - 0.15, cfg.mh_z)
        )
        peg_tip = Cone(0.90, 0.55, 0.25, align=(Align.CENTER, Align.CENTER, Align.MIN)).rotate(Axis.X, -90).translate(
            (mx, cfg.pcb_front_y + 1.23, cfg.mh_z)
        )
        # 45-deg underside print bracket strictly inside Ø1.80 cylinder width (only 1.20 mm wide -> clears Ø2.20 PCB hole!)
        with BuildPart() as p_peg_rib:
            with BuildSketch(Plane.YZ.offset(mx - 0.45)):
                with BuildLine():
                    Polyline([
                        (cfg.pcb_front_y - 0.15, cfg.mh_z - 2.00),
                        (cfg.pcb_front_y - 0.15, cfg.mh_z - 0.30),
                        (cfg.pcb_front_y + 1.45, cfg.mh_z - 0.30),
                        (cfg.pcb_front_y + 1.45, cfg.mh_z - 0.70),
                        (cfg.pcb_front_y - 0.15, cfg.mh_z - 2.00),
                    ])
                make_face()
            extrude(amount=0.90)
        # Keep rib strictly ahead of PCB front face (Y <= 11.50) so it supports peg root without hitting PCB!
        peg_root_rib = p_peg_rib.part & Box(4.0, 2.0, 6.0, align=(Align.CENTER, Align.MAX, Align.CENTER)).translate(
            (mx, cfg.pcb_front_y - 0.08, cfg.mh_z)
        )
        front = front + boss + gusset + peg + peg_tip + peg_root_rib

    # 5b. Bottom Plinth Brass Standoff Sockets (X = -21.20 / +15.60, Z = 3.25 mm, Y = 5.20 .. 17.38 mm):
    #     12.18 mm deep Φ3.38 mm teardrop blind sockets (>=0.80 mm top wall, >=1.56 mm bottom wall!)
    for mx in cfg.mh_bot_xs:
        bot_so_socket = _teardrop_y(mx, cfg.mh_bot_z, cfg.standoff_hole_dia / 2.0, 5.20, front_y1 + 0.25)
        front = front - bot_so_socket

    # 5c. Front Pair of Unified Bottom Φ4x2 mm N52 Magnet Pockets (X = -29.30 / +23.70, Y = 6.20, Z_ceil = 2.23 mm + 0.25 mm Z=0 chamfer!):
    for mx in cfg.magnet_xs:
        mag_f = Cylinder(cfg.magnet_dia / 2.0, cfg.magnet_depth + 0.18, align=(Align.CENTER, Align.CENTER, Align.MIN)).translate(
            (mx, cfg.magnet_ys[0], -0.10)
        )
        mag_ef = Cone(cfg.magnet_dia / 2.0 + 0.30, cfg.magnet_dia / 2.0, 0.30, align=(Align.CENTER, Align.CENTER, Align.MIN)).translate(
            (mx, cfg.magnet_ys[0], -0.05)
        )
        front = front - mag_f - mag_ef

    # 6. Upper MH3/MH4 Roof-Fused Brass Standoff Bosses (X = -24.80 / +21.80, Z = 64.90, Y = 2.00 .. 17.38):
    #    5.60 mm wide boss, Z = 62.35 .. 68.30 -> 0.86 mm bottom wall, 1.11 mm side walls, 1.62 mm roof above Φ3.38 teardrop socket!
    for mx in cfg.mh_top_xs:
        so_boss = Box(5.60, front_y1 - 2.00, cfg.body_z1 - 62.35, align=(Align.CENTER, Align.MIN, Align.MIN)).translate(
            (mx, 2.00, 62.35)
        )
        so_socket = _teardrop_y(mx, cfg.mh_top_z, cfg.standoff_hole_dia / 2.0, 5.20, front_y1 + 0.25)
        front = front + so_boss - so_socket

    # 7. Self-Supporting Alignment Indexing:
    #    - Standard edition: 5 outer perimeter tongues (ALL 5 with exact 45-deg underside bevels -> 0-support upright!)
    #    - Opaque edition: 3 sturdy inboard shear-indexing tabs strictly inside the 2.20 mm light-ring channel!
    t_y0 = cfg.front_depth - 0.20   # 17.20
    t_y1 = cfg.front_depth + 1.30   # 18.70
    if include_outer_tongues:
        tongue_top = _vertical_tongue(-19.00, 16.00, t_y0, t_y1, cfg.body_z1 - 2.20, cfg.body_z1 - 1.20)
        tongue_left_lo = _vertical_tongue(-36.00, -35.00, t_y0, t_y1, 12.00, 23.60)
        tongue_left_hi = _vertical_tongue(-36.00, -35.00, t_y0, t_y1, 52.00, 60.50)
        tongue_right_lo = _vertical_tongue(29.40, 30.40, t_y0, t_y1, 12.00, 20.50)
        tongue_right_mid = _vertical_tongue(29.40, 30.40, t_y0, t_y1, 34.50, 51.50)
        front = front + tongue_top + tongue_left_lo + tongue_left_hi + tongue_right_lo + tongue_right_mid
    else:
        # 3 inboard shear-indexing tabs strictly inside inner walls (-35.00 / +29.40 / Z=66.10) with 0.30 mm slip fit!
        tab_top = _vertical_tongue(-14.00, 8.00, t_y0, t_y1, cfg.body_z1 - 3.60, cfg.body_z1 - 2.50)
        tab_left_lo = _vertical_tongue(-34.70, -33.60, t_y0, t_y1, 12.00, 22.00)
        tab_right_mid = _vertical_tongue(28.00, 29.10, t_y0, t_y1, 35.00, 50.00)
        front = front + tab_top + tab_left_lo + tab_right_mid

    return front


def build_mac_front(cfg: MacDongleConfig):
    """Standard Translucent Frosted PETG Front CRT Shell (Y = 0.0 .. 17.38 mm, UPRIGHT Z=0 print!)."""
    return _build_mac_front_core(cfg, include_outer_tongues=True)


def build_mac_front_opaque(cfg: MacDongleConfig):
    """Opaque-Shell Edition Front Housing: 100% full-strength untouched front body + 3 inboard shear-indexing tabs!
    Light-ring channel lives strictly in `mac_back_opaque` (Y=17.42..19.35) -> ZERO thin walls or socket breaches!"""
    return _build_mac_front_core(cfg, include_outer_tongues=False)


def _build_mac_back_core(cfg: MacDongleConfig, *, opaque_mode: bool):
    """Core Multi-Pose Macintosh 128K Rear CRT Housing (Y = 17.42 .. 36.60 mm, UPRIGHT Z=0 print!)."""
    seam_y = cfg.front_depth + 0.02     # 17.42 mm
    pcb_back_y = cfg.pcb_back_y         # 13.20 mm
    wall = 2.20
    inner_x0 = cfg.body_x0 + wall       # -35.00 mm
    inner_x1 = cfg.body_x1 - wall       # +29.40 mm
    inner_z0 = cfg.body_z0 + wall       # 6.70 mm

    with BuildPart() as p_outer:
        with BuildSketch(Plane.YZ):
            with BuildLine():
                Polyline([
                    (seam_y, cfg.body_z0),
                    (cfg.bot_rear_depth, cfg.body_z0),
                    (cfg.mid_depth, cfg.pivot_z),
                    (cfg.top_rear_depth, cfg.body_z1),
                    (seam_y, cfg.body_z1),
                    (seam_y, cfg.body_z0),
                ])
            make_face()
        extrude(amount=cfg.body_w / 2.0, both=True)
    back = p_outer.part.translate((cfg.body_cx, 0.0, 0.0))
    side_edges = back.edges().filter_by(
        lambda e: (abs(e.center().X - cfg.body_x0) < 0.1 or abs(e.center().X - cfg.body_x1) < 0.1)
        and e.center().Y > cfg.front_depth + 0.5
    )
    back = chamfer(side_edges, length=1.60)

    # 1b. Matching 45-deg Self-Supporting Chamfered Plinth Waist (matches mac_back 1.60 mm side chamfer seamlessly!)
    px0_f, px1_f = cfg.body_x0 + cfg.plinth_inset, cfg.body_x1 - cfg.plinth_inset   # [-34.80, +29.20]
    px0_t, px1_t = cfg.body_x0 + 1.60, cfg.body_x1 - 1.60                           # [-35.60, +30.00]
    py1_f = cfg.bot_rear_depth - cfg.plinth_rear_inset                              # 31.20 mm
    py1_t = cfg.bot_rear_depth                                                      # 33.20 mm (48.9 deg loft @ Z=4.50!)
    plinth_foot = Box(px1_f - px0_f, py1_f - seam_y, cfg.plinth_foot_h, align=(Align.MIN, Align.MIN, Align.MIN)).translate(
        (px0_f, seam_y, 0.0)
    )
    with BuildPart() as p_plinth_loft:
        with BuildSketch(Plane.XY.offset(cfg.plinth_foot_h)):
            with BuildLine():
                Polyline([
                    (px0_f, seam_y), (px1_f, seam_y), (px1_f, py1_f), (px0_f, py1_f), (px0_f, seam_y),
                ])
            make_face()
        with BuildSketch(Plane.XY.offset(cfg.body_z0)):
            with BuildLine():
                Polyline([
                    (px0_t, seam_y), (px1_t, seam_y), (px1_t, py1_t), (px0_t, py1_t), (px0_t, seam_y),
                ])
            make_face()
        loft()
        with BuildSketch(Plane.XY.offset(cfg.body_z0)):
            with BuildLine():
                Polyline([
                    (px0_t, seam_y), (px1_t, seam_y), (px1_t, py1_t), (px0_t, py1_t), (px0_t, seam_y),
                ])
            make_face()
        extrude(amount=0.25)
    back = back + plinth_foot + p_plinth_loft.part

    # 2. Matching 2-facet interior cavity (constant 2.20 mm wall thickness -> >=9.15 mm lower battery bay!)
    with BuildPart() as p_cav:
        with BuildSketch(Plane.YZ):
            with BuildLine():
                Polyline([
                    (cfg.front_depth - 0.2, inner_z0),
                    (cfg.bot_rear_depth - wall, inner_z0),
                    (cfg.mid_depth - wall, cfg.pivot_z),
                    (cfg.top_rear_depth - wall, cfg.body_z1 - wall),
                    (cfg.front_depth - 0.2, cfg.body_z1 - wall),
                    (cfg.front_depth - 0.2, inner_z0),
                ])
            make_face()
        extrude(amount=(cfg.body_w - 2 * wall) / 2.0, both=True)
    back = back - p_cav.part.translate((cfg.body_cx, 0.0, 0.0))

    # 2b. Standard Edition: 5 Stepped Perimeter Rabbet Grooves (forgiving 0.28 mm/side clearance; flat top groove keeps 0.92mm roof!)
    if not opaque_mode:
        g_y0 = cfg.front_depth - 0.10       # 17.30
        g_y1 = cfg.front_depth + 1.55       # 18.95 (clears battery shield snap-nubs @ 19.45 by 0.50 mm!)
        c_g = 0.28
        # Top groove uses plain Box (ZERO upward bevel so 0.92 mm top roof Z=67.38..68.30 stays 100% solid!)
        groove_top = Box(
            35.00 + 2.0 * c_g, g_y1 - g_y0, 1.00 + 2.0 * c_g,
            align=(Align.MIN, Align.MIN, Align.MIN),
        ).translate((-19.00 - c_g, g_y0, cfg.body_z1 - 2.20 - c_g))
        groove_left_lo = _beveled_groove(-36.00 - c_g, -35.00 + c_g, g_y0, g_y1, 10.20, 23.60 + c_g)
        groove_left_hi = _beveled_groove(-36.00 - c_g, -35.00 + c_g, g_y0, g_y1, 50.20, 60.50 + c_g)
        groove_right_lo = _beveled_groove(29.40 - c_g, 30.40 + c_g, g_y0, g_y1, 10.20, 20.50 + c_g)
        groove_right_mid = _beveled_groove(29.40 - c_g, 30.40 + c_g, g_y0, g_y1, 32.70, 51.50 + c_g)
        back = back - groove_top - groove_left_lo - groove_left_hi - groove_right_lo - groove_right_mid

    # 3. Iconic Top Carrying Handle Recess (1.0 mm deep -> leaves rock-solid 1.20 mm sealed roof above battery PCM!)
    handle_y = 0.5 * (cfg.front_depth + cfg.top_rear_depth) + 0.50   # 25.80 mm
    handle_cut = Box(24.0, 5.8, 1.0, align=(Align.CENTER, Align.CENTER, Align.MAX)).translate(
        (cfg.body_cx, handle_y, cfg.body_z1 + 0.1)
    )
    back = back - handle_cut

    # 4. Iconic Horizontal Side Cooling Louvers on upper CRT shoulders (shifted cleanly above USB-C bezel Z<=50.25!)
    louver_y = 26.60
    for side_x, sign in ((cfg.body_x0, 1.0), (cfg.body_x1, -1.0)):
        for i in range(5):
            lz = 51.8 + i * 2.3
            louver = Box(1.20, 6.2, 1.05, align=(Align.CENTER, Align.CENTER, Align.CENTER)).translate(
                (side_x + sign * 0.30, louver_y, lz)
            )
            back = back - louver

    # 5. Clean Outer-Wall USB-C U-Window (for drop-in `mac_usbc_funnel` — ZERO inward boss -> 100% clear left magnet access!)
    back = back - _build_usbc_shell_cutout(cfg, "back")

    # 6. Dedicated Anti-Puncture Battery Compartment: 45-deg bottom-beveled rear stop rails (`rail_b`) + gentle dual-bevel snap-nubs (`rail_f`):
    #    - Widened Y slot: 1.70 mm (`nub_y1 = 20.70` .. `rail_b_y0 = 22.40` around 1.20 mm shield `20.95..22.15`!)
    #    - `rail_b` has exact 45-deg underside ramps -> ZERO unsupported 90-deg ledges!
    #    - `rail_f` reduced to 0.70 mm protrusion (`0.20 mm/side` gentle click!) with BOTH 45-deg front entry AND rear release bevels!
    rail_b_y0 = cfg.shield_y0 + cfg.shield_thick + 0.25   # 22.40 mm
    rail_b_y1 = rail_b_y0 + 1.40                          # 23.80 mm
    for x_wall, sign, z_spans in (
        (inner_x0, +1.0, ((20.5, 29.0), (53.6, 58.2))),  # Left rear stop rails cleanly clear of USB-C funnel & wings (53.6-2.6=51.0)!
        (inner_x1, -1.0, ((20.5, 58.2),)),               # Right continuous rear stop rail
    ):
        for z0_r, z1_r in z_spans:
            rw = 2.60
            with BuildPart() as p_rb:
                with BuildSketch(Plane.XZ.offset(-rail_b_y0)):
                    with BuildLine():
                        Polyline([
                            (x_wall - sign * 0.25, z0_r - rw),
                            (x_wall + sign * rw, z0_r),
                            (x_wall + sign * rw, z1_r),
                            (x_wall - sign * 0.25, z1_r),
                            (x_wall - sign * 0.25, z0_r - rw),
                        ])
                    make_face()
                extrude(amount=-(rail_b_y1 - rail_b_y0))
            back = back + p_rb.part

    # Four 0.70 mm upright-printable dual-bevel snap-retention nubs (`0.20 mm/side` gentle click + serviceable release bevel!)
    nub_y0 = cfg.shield_y0 - 1.45   # 19.50 mm (strictly behind light_ring_y1=19.35!)
    nub_y1 = cfg.shield_y0 - 0.25   # 20.70 mm (0.25 mm clear ahead of shield @ 20.95!)
    nub_w = 0.70                    # 63.00 mm throat vs 63.40 mm shield = gentle 0.20 mm/side click (easy install & removal!)
    for x_wall, sign, z_spans in (
        (inner_x0, +1.0, ((20.5, 28.5), (52.2, 58.0))),
        (inner_x1, -1.0, ((20.8, 28.0), (52.2, 58.0))),
    ):
        for z0_n, z1_n in z_spans:
            with BuildPart() as p_nub:
                with BuildSketch(Plane.XZ.offset(-nub_y0)):
                    with BuildLine():
                        Polyline([
                            (x_wall - sign * 0.25, z0_n - nub_w),
                            (x_wall + sign * nub_w, z0_n),
                            (x_wall + sign * nub_w, z1_n),
                            (x_wall - sign * 0.25, z1_n),
                            (x_wall - sign * 0.25, z0_n - nub_w),
                        ])
                    make_face()
                extrude(amount=-(nub_y1 - nub_y0))
            nub = p_nub.part
            # Dual 45-deg front (-Y entry) AND rear (+Y serviceable release!) bevels!
            try:
                lead_e = nub.edges().filter_by(
                    lambda e: (abs(e.center().Y - nub_y0) < 0.08 or abs(e.center().Y - nub_y1) < 0.08)
                    and abs(e.center().X - (x_wall + sign * nub_w)) < 0.08
                )
                nub = chamfer(lead_e, length=0.35)
            except Exception:
                pass
            back = back + nub

    # 7. Rear 8-pin J_EXP hatch (sealed completely solid by default)
    if cfg.expose_jexp_hatch:
        exp_cut = _front_prism(cfg.jexp_x, cfg.jexp_z, cfg.jexp_w, cfg.jexp_h, 1.0, cfg.front_depth + 4.0, cfg.mid_depth + 1.0)
        back = back - exp_cut

    # 8. Rear Pair of Unified Bottom Φ4x2 mm N52 Magnet Pockets (X = -29.30 / +23.70, Y = 26.20, Z_ceil = 2.23 mm + 0.25 mm chamfer!):
    for mx in cfg.magnet_xs:
        mag_cav = Cylinder(cfg.magnet_dia / 2.0, cfg.magnet_depth + 0.18, align=(Align.CENTER, Align.CENTER, Align.MIN)).translate(
            (mx, cfg.magnet_ys[1], -0.10)
        )
        mag_ef = Cone(cfg.magnet_dia / 2.0 + 0.30, cfg.magnet_dia / 2.0, 0.30, align=(Align.CENTER, Align.CENTER, Align.MIN)).translate(
            (mx, cfg.magnet_ys[1], -0.05)
        )
        back = back - mag_cav - mag_ef

    # 8b. Four hidden Φ4x2 mm rear magnets in outer side columns (X=-29.30 / +23.70, Δs=20.00 -> 53x20 grid!)
    #     Thickened 0.85 mm 2-perimeter rear skin + Ø4.38 mm 45-deg teardrop pockets (ZERO pinholes, easy glue-in!)
    dy_back = cfg.top_rear_depth - cfg.mid_depth
    dz_back = cfg.body_z1 - cfg.pivot_z
    l_back = math.hypot(dy_back, dz_back)
    ty, tz = dy_back / l_back, dz_back / l_back
    ny, nz = dz_back / l_back, -dy_back / l_back
    inward_rot_x = 90.0 + math.degrees(math.atan2(nz, ny))
    for mx in cfg.rear_mag_xs:
        for s in cfg.rear_mag_s:
            py = cfg.mid_depth + s * ty
            pz = cfg.pivot_z + s * tz
            boss_pos = (mx, py - 0.80 * ny, pz - 0.80 * nz)
            boss = _teardrop_z(cfg.magnet_dia / 2.0 + 1.15, 2.95).rotate(Axis.X, inward_rot_x).translate(boss_pos)
            sock_pos = (mx, py - cfg.rear_mag_skin * ny, pz - cfg.rear_mag_skin * nz)
            sock = _teardrop_z(cfg.magnet_dia / 2.0, 3.30).rotate(Axis.X, inward_rot_x).translate(sock_pos)
            back = back + boss - sock

    # 9. Bottom Plinth Brass-Standoff M2 x 6 mm KM Countersunk Teardrop Tunnels (X = -21.20 / +15.60, Z = 3.25):
    #    - Widened Ø2.50 mm through-bore + Ø4.90 mm teardrop tunnel (accepts standard 4mm hex precision bits!)
    #    - y_seat = 20.60 mm -> 3.18 mm flange (>=1.25 mm solid behind light_ring_y1=19.35, ~8.1 full steel-into-brass threads!)
    y_seat = cfg.m2_y_seat                  # 20.60 mm
    r_bore = cfg.m2_bore_dia / 2.0          # 1.25 mm (Ø2.50)
    r_csk = cfg.m2_csk_dia / 2.0            # 2.45 mm (Ø4.90)
    cone_len = r_csk - r_bore               # 1.20 mm (exact 90-deg KM countersink!)
    for mx in cfg.mh_bot_xs:
        bore_bot = _teardrop_y(mx, cfg.mh_bot_z, r_bore, seam_y - 0.30, y_seat - cone_len + 0.10)
        km_cone_bot = Cone(r_bore, r_csk, cone_len + 0.05, align=(Align.CENTER, Align.CENTER, Align.MIN)).rotate(Axis.X, -90).translate(
            (mx, y_seat - cone_len, cfg.mh_bot_z)
        )
        csk_bot = _teardrop_y(mx, cfg.mh_bot_z, r_csk, y_seat, cfg.bot_rear_depth + 5.0)
        back = back - bore_bot - km_cone_bot - csk_bot

    # 9b. Twin Floor-and-Wall-Fused Heavy-Duty 45-deg Rear PCB Clamping Buttresses:
    #     - Outer X inset to ±26.35 mm (was ±26.90 -> +0.90 mm clearance from mac_front R1.80 pcb_cav corners, ZERO clash!)
    #     - Standard edition ramps smoothly from seam_y (17.42, Z=6.70);
    #       Opaque edition starts its 45-deg ramp cleanly behind `light_ring_y1=19.35` at (Y=19.45, Z=7.85) so the light-ring
    #       channel NEVER undercuts the buttresses (ZERO 90-deg mid-air ledges, full 1.30 mm deep floor+side-wall root!).
    clamp_y0 = pcb_back_y + 0.20            # 13.40 mm (0.20 mm clear of Carrier PCB @ 13.20)
    clamp_y_root = cfg.shield_y0 - 0.20     # 20.75 mm (0.20 mm clear of battery shield @ 20.95)
    clamp_z0 = inner_z0                     # 6.70 mm
    clamp_z_mid = 13.50                     # Clears LED3 (Z_min=14.05) & LED6 (Z_min=14.85)!
    clamp_z_top = 19.00                     # Clears SW_PWR (Z_min=23.15)!
    wing_y0 = cfg.light_ring_y1 + 0.10      # 19.45 mm (strictly behind light_ring channel & alignment grooves!)

    for (x_lo, x_hi), (sx_lo, sx_hi), (wx_lo, wx_hi) in (
        ((-26.35, -21.50), (-26.35, -23.60), (inner_x0 - 0.20, -21.50)),   # Left buttress + spine + left-wall anchor
        ((21.20, 26.35),   (24.40, 26.35),   (21.20, inner_x1 + 0.20)),    # Right buttress + spine + right-wall anchor
    ):
        if opaque_mode:
            # Start 45-deg forward ramp strictly behind light_ring_y1 (Y=19.45) and above light_ring bottom bar (Z=7.85)!
            z_step = 7.85
            z_ramp_end = z_step + (wing_y0 - clamp_y0)  # 7.85 + 6.05 = 13.90 mm (45-deg!)
            with BuildPart() as p_wide:
                with BuildSketch(Plane.YZ.offset(x_lo)):
                    with BuildLine():
                        Polyline([
                            (clamp_y_root, clamp_z0 - 0.10),
                            (wing_y0, clamp_z0 - 0.10),
                            (wing_y0, z_step),
                            (wing_y0 - (clamp_z_mid - z_step), clamp_z_mid),
                            (clamp_y_root, clamp_z_mid),
                            (clamp_y_root, clamp_z0 - 0.10),
                        ])
                    make_face()
                extrude(amount=(x_hi - x_lo))
            with BuildPart() as p_spine:
                with BuildSketch(Plane.YZ.offset(sx_lo)):
                    with BuildLine():
                        Polyline([
                            (clamp_y_root, clamp_z0 - 0.10),
                            (wing_y0, clamp_z0 - 0.10),
                            (wing_y0, z_step),
                            (clamp_y0, z_ramp_end),
                            (clamp_y0, clamp_z_top),
                            (clamp_y_root, clamp_z_top),
                            (clamp_y_root, clamp_z0 - 0.10),
                        ])
                    make_face()
                extrude(amount=(sx_hi - sx_lo))
        else:
            clamp_z_ramp = clamp_z0 + (seam_y - clamp_y0)  # 10.72 mm (exact 45-deg rise!)
            with BuildPart() as p_wide:
                with BuildSketch(Plane.YZ.offset(x_lo)):
                    with BuildLine():
                        Polyline([
                            (clamp_y_root, clamp_z0 - 0.10),
                            (seam_y, clamp_z0 - 0.10),
                            (clamp_y0, clamp_z_ramp),
                            (clamp_y0, clamp_z_mid),
                            (clamp_y_root, clamp_z_mid),
                            (clamp_y_root, clamp_z0 - 0.10),
                        ])
                    make_face()
                extrude(amount=(x_hi - x_lo))
            with BuildPart() as p_spine:
                with BuildSketch(Plane.YZ.offset(sx_lo)):
                    with BuildLine():
                        Polyline([
                            (clamp_y_root, clamp_z0 - 0.10),
                            (seam_y, clamp_z0 - 0.10),
                            (clamp_y0, clamp_z_ramp),
                            (clamp_y0, clamp_z_top),
                            (clamp_y_root, clamp_z_top),
                            (clamp_y_root, clamp_z0 - 0.10),
                        ])
                    make_face()
                extrude(amount=(sx_hi - sx_lo))
        wall_wing = Box(
            wx_hi - wx_lo, clamp_y_root - wing_y0, clamp_z_top - (clamp_z0 - 0.10),
            align=(Align.MIN, Align.MIN, Align.MIN),
        ).translate((wx_lo, wing_y0, clamp_z0 - 0.10))
        back = back + p_wide.part + p_spine.part + wall_wing

    # 10. Upper MH3/MH4 Roof-Fused M2 x 6 mm KM Countersunk Teardrop Tunnels (X = -24.80 / +21.80, Z = 64.90):
    #     - 6.60 mm wide roof-fused beam (`Z = 61.60 .. 68.30` -> >=0.85 mm side/bottom walls, >=0.82 mm roof above Ø4.90!)
    #     - y_seat = 20.60 mm -> km_cone starts at 19.40 mm (STRICTLY behind light_ring_y1=19.35 -> ZERO knife-edge breach!)
    tube_y1_top = cfg.top_rear_depth - 0.10  # 33.10 mm
    for mx in cfg.mh_top_xs:
        tube_box = Box(6.60, tube_y1_top - seam_y, cfg.body_z1 - 61.60, align=(Align.CENTER, Align.MIN, Align.MIN)).translate(
            (mx, seam_y, 61.60)
        )
        bot_edges = tube_box.edges().filter_by(lambda e: abs(e.center().Z - 61.60) < 0.05 and abs(e.center().X - mx) > 2.8)
        tube_box = chamfer(bot_edges, length=1.10)
        bore_top = _teardrop_y(mx, cfg.mh_top_z, r_bore, seam_y - 0.30, y_seat - cone_len + 0.10)
        km_cone_top = Cone(r_bore, r_csk, cone_len + 0.05, align=(Align.CENTER, Align.CENTER, Align.MIN)).rotate(Axis.X, -90).translate(
            (mx, y_seat - cone_len, cfg.mh_top_z)
        )
        csk_top = _teardrop_y(mx, cfg.mh_top_z, r_csk, y_seat, cfg.top_rear_depth + 5.0)
        back = back + tube_box - bore_top - km_cone_top - csk_top

    return back


def build_mac_back(cfg: MacDongleConfig):
    """Standard Translucent Frosted PETG Rear CRT Housing (Y = 17.42 .. 36.60 mm, UPRIGHT Z=0 print!)."""
    return _build_mac_back_core(cfg, opaque_mode=False)


def build_battery_shield(cfg: MacDongleConfig):
    """Dedicated 1.20 mm Solid Anti-Puncture PETG Battery Isolation Bulkhead (`mac_battery_shield`).

    Prints 100% flat on the build plate (mirror-smooth face against 704050 LiPo pouch).
    Includes top-center thumb-pull finger notch for safe tool-free battery replacement!
    Local X = 0 corresponds to World X = cfg.body_cx (-2.80 mm).
    Height spans Z = 7.30 .. 60.60 mm (protects 100% of battery cell & clears upper M2 beams Z >= 61.60!).
    """
    inner_w = cfg.body_w - 2.0 * 2.20   # 64.40 mm
    sw_upper = inner_w - 1.00           # 63.40 mm (World X in [-34.50, +28.90])
    bot_z = 7.30
    top_z = 60.60                       # 1.00 mm clear below upper MH3/MH4 beams (Z_min = 61.60)!
    plate = Box(sw_upper, top_z - bot_z, cfg.shield_thick, align=(Align.CENTER, Align.MIN, Align.MIN)).translate(
        (0.0, bot_z, 0.0)
    )
    # Upper-right JST cable notch aligned with World X=+17.5 (local X = 17.5 - body_cx) above CN1!
    cable_notch = Box(7.8, 5.2, cfg.shield_thick + 0.4, align=(Align.CENTER, Align.CENTER, Align.MIN)).translate(
        (17.5 - cfg.body_cx, 58.8, -0.2)
    )
    # Top-center serviceable thumb-pull notch (11.0 x 2.6 mm, rounded) for safe battery swap without prying near LiPo!
    with BuildPart() as p_pull:
        with BuildSketch(Plane.XY.offset(-0.2)):
            with Locations((0.0, top_z)):
                RectangleRounded(11.0, 5.2, 2.2)
        extrude(amount=cfg.shield_thick + 0.4)
    # Left-edge USB-C drop-in funnel & rear retention wing relief (`Z = 30.8 .. 51.2`, clears barrel & wings by >=0.60 mm!)
    left_edge_w = cfg.body_cx - sw_upper / 2.0      # -34.50 mm
    usbc_relief_w = (-26.40 - left_edge_w) + 0.30   # clears funnel backstop (-27.05) by 0.65 mm!
    usbc_relief = Box(usbc_relief_w, 51.20 - 30.80, cfg.shield_thick + 0.4, align=(Align.MIN, Align.MIN, Align.MIN)).translate(
        (-sw_upper / 2.0 - 0.3, 30.80, -0.2)
    )
    # Lower-left & lower-right PCB-buttress straight-drop-in notches (`Z = 7.10 .. 19.40`, clears buttresses & shields battery!)
    right_edge_w = cfg.body_cx + sw_upper / 2.0     # +28.90 mm
    bot_l_w = (-21.30 - left_edge_w) + 0.30         # clears left buttress (X <= -21.50) by 0.20 mm!
    bot_r_w = (right_edge_w - 21.00) + 0.30         # clears right buttress (X >= +21.20) by 0.20 mm!
    bot_l_notch = Box(bot_l_w, 19.40 - 7.10, cfg.shield_thick + 0.4, align=(Align.MIN, Align.MIN, Align.MIN)).translate(
        (-sw_upper / 2.0 - 0.30, 7.10, -0.2)
    )
    bot_r_notch = Box(bot_r_w, 19.40 - 7.10, cfg.shield_thick + 0.4, align=(Align.MAX, Align.MIN, Align.MIN)).translate(
        (sw_upper / 2.0 + 0.30, 7.10, -0.2)
    )
    return plate - cable_notch - p_pull.part - usbc_relief - bot_l_notch - bot_r_notch


def _build_light_ring_channel(cfg: MacDongleConfig, y0: float, y1: float, shrink: float = 0.0, for_cut: bool = False):
    """Exact 3D perimeter light-pipe profile for the Opaque + Translucent Light-Diffuser Ring Edition.

    Sits STRICTLY inside `mac_back_opaque` (`Y = 17.42 .. 19.35`) so `mac_front_opaque` is 100% untouched!
    Features:
      - Bottom bar cleanly raised to `Z = 6.00 .. 7.75` (above side chamfers -> ZERO corner slivers; >=1.21 mm wide on ring!)
      - 45-deg self-supporting upper ceiling bevel at left USB-C gap (`Z = 29.60 .. 31.60`) -> ZERO unsupported 90-deg step!
      - Upper MH3/MH4 keepout raised to `Z = 66.95` -> >=0.73 mm wall above Ø2.50 M2 bore & 1.35 mm glowing roof bridge!
    """
    wall = 2.65 if for_cut else 2.20
    out_exp = 0.60 if for_cut else -0.10    # Ring outer perimeter inset 0.10 mm flush; cut expanded +0.60 mm (zero whiskers!)
    inner_z0 = 7.75 if for_cut else (7.65 - shrink)
    outer = _front_prism(
        cfg.body_cx, cfg.body_cz, cfg.body_w + 2.0 * out_exp, cfg.body_h + 2.0 * out_exp,
        max(0.4, cfg.outer_r - 0.10), y0, y1,
    )
    inner_w = (cfg.body_w - 2.0 * wall) + (0.0 if for_cut else 0.10)
    inner_z1 = (cfg.body_z1 - wall) + (0.0 if for_cut else 0.10)
    inner = _front_prism(
        cfg.body_cx, 0.5 * (inner_z0 + inner_z1),
        inner_w, inner_z1 - inner_z0,
        1.2, y0 - 0.2, y1 + 0.2,
    )
    ring = outer - inner

    # Raise bottom connecting bar cleanly above bottom side chamfer (`Z >= 6.00 + shrink` -> ZERO corner slivers!)
    bot_z = 6.00 + shrink
    bot_trim = Box(cfg.body_w + 4.0, (y1 - y0) + 1.0, bot_z - (cfg.body_z0 - 2.0), align=(Align.CENTER, Align.MIN, Align.MIN)).translate(
        (cfg.body_cx, y0 - 0.5, cfg.body_z0 - 2.0)
    )
    ring = ring - bot_trim

    # Left USB-C funnel gap (`Z in [31.60, 50.35]`, flush-open w/ USB-C bezel top 50.35 -> ZERO 0.15 mm floating wafer!)
    # WITH exact 45-deg bottom ramp (`Z = 29.60..31.60`) so `mac_back_opaque` prints self-supporting above Z=31.60!
    z_g0 = 31.60 - shrink
    z_g1 = (50.35 if for_cut else 50.35 + shrink)
    usbc_gap = Box(10.0, (y1 - y0) + 1.0, z_g1 - z_g0, align=(Align.MIN, Align.MIN, Align.MIN)).translate(
        (cfg.body_x0 - 2.0, y0 - 0.5, z_g0)
    )
    # 45-deg ramp across Y in [y0, y1] sloping UP toward +Y (so at Y=y1 the cut ends at z_g0, while at Y=y0 it drops by (y1-y0)):
    # Wait: in upright print (+Z up), the wall of `mac_back_opaque` sits at Y > y1 and rises OVER the channel (Y=y0..y1) at Z=z_g0!
    # Therefore, to make `mac_back_opaque`'s ceiling at Z=z_g0 self-supporting from Y=y1 toward Y=y0, the cut must slope
    # DOWN toward +Y (`(y1, z_g0 - dy) -> (y0, z_g0)`), so `mac_back_opaque`'s solid material starts at `(y1, z_g0 - dy)` and
    # cantilevers outward along -Y at exact 45-deg up to `(y0, z_g0)`!
    dy_ch = cfg.light_ring_y1 - cfg.light_ring_y0  # 1.93 mm
    with BuildPart() as p_usbc_ramp:
        with BuildSketch(Plane.YZ.offset(cfg.body_x0 - 2.0)):
            with BuildLine():
                Polyline([
                    (cfg.light_ring_y0 - 0.30, z_g0),
                    (cfg.light_ring_y1 + 0.30, z_g0),
                    (cfg.light_ring_y1 + 0.30, z_g0 - dy_ch - 0.60),
                    (cfg.light_ring_y0 - 0.30, z_g0),
                ])
            make_face()
        extrude(amount=10.0)
    ring = ring - usbc_gap - p_usbc_ramp.part

    # Clearance pockets over upper MH3/MH4 bosses (`Z <= 66.95 + shrink` -> >=0.73 mm over Ø2.50 bore, 1.35 mm top bridge!)
    for mx in cfg.mh_top_xs:
        mh_keepout = Box(6.80 + 2.0 * shrink, (y1 - y0) + 1.0, (66.95 + shrink) - 60.0, align=(Align.CENTER, Align.MIN, Align.MIN)).translate(
            (mx, y0 - 0.5, 60.0)
        )
        ring = ring - mh_keepout

    return ring


def build_mac_back_opaque(cfg: MacDongleConfig):
    """Opaque-Shell Edition Rear Housing: carves seam-clean 1.93 mm light-ring channel (`Y = 17.42 .. 19.35`).
    >=1.25 mm solid screw flange behind channel, 0-undercut buttresses, 45-deg USB-C step ramp, 0 corner slivers!"""
    back = _build_mac_back_core(cfg, opaque_mode=True)
    ch = _build_light_ring_channel(cfg, cfg.light_ring_y0 - 0.15, cfg.light_ring_y1, shrink=0.0, for_cut=True)
    return back - ch


def build_light_ring(cfg: MacDongleConfig):
    """Single-Piece Flat-Printable Translucent PETG 360-deg Light-Diffuser Ring (`mac_light_ring`, 0-support!).

    Sits inside `mac_back_opaque`'s seam channel (`World Y = 17.60 .. 19.17` -> 1.57 mm thick flat ring, 0.18 mm/side Y slip fit,
    0.22 mm XZ clearance, >=1.21 mm sturdy bottom bar, + 0.25 mm PEI-bed chamfer to eliminate elephant's foot!).
    Mount transform (Print -> World): rot=(+90, 0, 0), loc=(0.0, light_ring_y1 - light_ring_clear, 0.0).
    """
    c = cfg.light_ring_clear          # 0.18 mm slip fit on Y
    y0_r = cfg.light_ring_y0 + c      # 17.60 mm
    y1_r = cfg.light_ring_y1 - c      # 19.17 mm (1.57 mm thick flat ring!)
    ring_world = _build_light_ring_channel(cfg, y0_r, y1_r, shrink=cfg.light_ring_shrink, for_cut=False)
    ring_flat = ring_world.translate((0.0, -y1_r, 0.0)).rotate(Axis.X, -90)
    # 0.25 mm 45-deg chamfer on Z=0 PEI bed edges to completely eliminate PETG elephant-foot bind!
    try:
        z0_edges = ring_flat.edges().filter_by(lambda e: abs(e.center().Z) < 0.05)
        ring_flat = chamfer(z0_edges, length=0.22)
    except Exception:
        pass
    return ring_flat


def build_floppy_choc_keycap(cfg: MacDongleConfig):
    """Sculpted Thick Light-Tight Macintosh 3.5" Floppy Drive Slot Keycap for Kailh Choc V1!
      - 5.20 mm deep cap (`R0.60`, `+3.00 mm` proud -> `Y = -3.00 .. +2.20`, blocks all PCB sightlines!)
      - Explicit 1.40 mm solid stem stop bridge (`Z_l = 5.10 .. 6.60`, `Y = 2.10 .. 3.60`) w/ 45-deg gusseted root ->
        automatically seats cap at EXACT `+3.00 mm` proud against real Choc V1 stem top (`Y = 3.60`)!
      - Forgiving PETG stem legs (`1.05 x 2.85 mm`, `3.30 mm` insertion below stop bridge) w/ 0.30 mm tip lead-in chamfers!
    """
    cap_t = cfg.floppy_cap_thick        # 5.20 mm
    with BuildPart() as p_cap:
        with BuildSketch(Plane.XY):
            RectangleRounded(cfg.floppy_cap_w, cfg.floppy_cap_h, 0.60)
        extrude(amount=cap_t)
    cap = p_cap.part
    bot_edges = cap.edges().filter_by(lambda e: abs(e.center().Z) < 0.05)
    cap = chamfer(bot_edges, length=0.45)
    slot = Box(12.2, 1.25, 0.85, align=(Align.CENTER, Align.CENTER, Align.MIN)).translate((-0.4, 0.0, -0.05))
    notch = Box(2.6, 2.6, 0.85, align=(Align.CENTER, Align.CENTER, Align.MIN)).translate((4.4, 0.0, -0.05))

    # Solid stem stop bridge/pedestal (`Z_l = 5.10 .. 6.60` -> World `Y = 2.10 .. 3.60` = exact Choc V1 stem top!)
    # Includes 0.50 mm 45-deg gusset flare at cap root so stems NEVER shear off on press-fit or off-center presses!
    stop_z = (cfg.pcb_front_y - 8.00) + cfg.floppy_cap_proud  # 3.60 + 3.00 = 6.60 mm!
    with BuildPart() as p_gus:
        with BuildSketch(Plane.XY.offset(cap_t - 0.10)):
            RectangleRounded(9.80, 5.20, 0.60)
        with BuildSketch(Plane.XY.offset(cap_t + 0.40)):
            RectangleRounded(8.80, 4.20, 0.50)
        loft()
    bridge = Box(8.80, 4.20, stop_z - (cap_t + 0.35), align=(Align.CENTER, Align.CENTER, Align.MIN)).translate(
        (0.0, 0.0, cap_t + 0.35)
    )

    # Narrowed PETG-calibrated Choc V1 legs (`1.05 x 2.85 mm`, `3.30 mm` long below stop shoulder, 0.30 mm tip lead-in!)
    leg_len = 3.30                      # Z_l = 6.60 .. 9.90 -> World Y = 3.60 .. 6.90 (clean fit in 3.80 mm Choc slot!)
    leg_tip_ch = 0.30
    legs = None
    for sx in (-2.85, +2.85):
        leg_shaft = Box(1.05, 2.85, leg_len - leg_tip_ch + 0.15, align=(Align.CENTER, Align.CENTER, Align.MIN)).translate(
            (sx, 0.0, stop_z - 0.15)
        )
        with BuildPart() as p_tip:
            with BuildSketch(Plane.XY.offset(stop_z + leg_len - leg_tip_ch - 0.02)):
                with Locations((sx, 0.0)):
                    RectangleRounded(1.05, 2.85, 0.15)
            with BuildSketch(Plane.XY.offset(stop_z + leg_len)):
                with Locations((sx, 0.0)):
                    RectangleRounded(0.55, 2.25, 0.12)
            loft()
        leg_one = leg_shaft + p_tip.part
        legs = leg_one if legs is None else (legs + leg_one)

    return cap - slot - notch + p_gus.part + bridge + legs


def build_chin_pill(w: float, h: float, cfg: MacDongleConfig | None = None):
    """Deep-Guided Anti-Stick One-Sided Chin Pill Button (`mac_chin_k23` / `mac_chin_k4`, +1.00 mm proud, 0-support!).

    Print frame (Z_local=0 is outer fingertip face on PEI bed; mounts at Y = -chin_btn_proud = -1.00, rot=(-90, 0, 0)).
    """
    cfg = cfg or MacDongleConfig()
    proud = cfg.chin_btn_proud          # 1.00 mm
    total_len = (cfg.pcb_front_y - 2.35) + proud   # 10.25 mm at pcb_front_y = 11.60, proud = 1.00
    z_ramp0 = 4.75 + proud                         # 5.75 mm
    z_ramp1 = z_ramp0 + 1.00                       # 6.75 mm
    z_flange1 = z_ramp1 + 1.20                     # 7.95 mm
    r_cap = 0.72

    with BuildPart() as p_barrel:
        with BuildSketch(Plane.XY):
            RectangleRounded(w, h, r_cap)
        extrude(amount=z_ramp0 + 0.02)
    barrel = p_barrel.part
    cap_edges = barrel.edges().filter_by(lambda e: abs(e.center().Z) < 0.05)
    barrel = chamfer(cap_edges, length=0.25)

    with BuildPart() as p_ramp:
        with BuildSketch(Plane.XY.offset(z_ramp0)):
            RectangleRounded(w, h, r_cap)
        with BuildSketch(Plane.XY.offset(z_ramp1)):
            with Locations((0.0, +0.50)):
                RectangleRounded(w, h + 1.00, r_cap)
        loft()

    with BuildPart() as p_flange:
        with BuildSketch(Plane.XY.offset(z_ramp1 - 0.02)):
            with Locations((0.0, +0.50)):
                RectangleRounded(w, h + 1.00, r_cap)
        extrude(amount=z_flange1 - (z_ramp1 - 0.02))

    with BuildPart() as p_plunger:
        with BuildSketch(Plane.XY.offset(z_flange1 - 0.05)):
            RectangleRounded(3.60, 2.80, 0.70)
        extrude(amount=total_len - (z_flange1 - 0.05))

    return barrel + p_ramp.part + p_flange.part + p_plunger.part


def build_mac_badge_inlay(cfg: MacDongleConfig):
    """Miniature Macintosh front-left multi-color accent badge inlay (prints flat)."""
    with BuildPart() as p:
        with BuildSketch(Plane.XY):
            RectangleRounded(cfg.badge_w - 0.25, cfg.badge_h - 0.25, 0.4)
        extrude(amount=0.60)
    return p.part


def build_power_slider(cfg: MacDongleConfig):
    """Open-Rear Drop-In Forgiving ALPS SSSS811101 Thumb Power Slider (0-support flat side print!).

    Drops straight `-Y` into `mac_front`'s open-rear U-channel AFTER PCBA+LCD is already seated, then
    gets positively retained rearward by `mac_back` (`Y=17.42`) or `mac_light_ring` (`Y=17.60`)!
      - Mount transform: rotate (+90, 0, 0) around X, translate (body_x1, 17.10, sw_pwr_z)
        so X_w = body_x1 + X_l, Y_w = 17.10 - Z_l, Z_w = sw_pwr_z + Y_l.
      - Widened 2.10 mm fork U-notch (+0.30 mm/side around 1.50 mm ALPS nub!) + 0.45 mm lead-in + 0.25 mm Z=0 chamfer!
      - Fork front face pulled back to `Y_w = 13.55 mm` (`+0.35 mm` clear of nominal PCB `13.20`, `+0.15 mm` at +0.20 float!)
      - Flange X clearance widened `0.10 -> 0.22 mm`, raceway & slot widened for zero PETG bind!
    """
    y_rear = 17.10                         # 0.32 mm clear of mac_back (17.42) & 0.50 mm clear of mac_light_ring (17.60)!
    fork_tip_x = 26.25 - cfg.body_x1       # World X = +26.25 (0.30 mm clear of ALPS body @ +25.95!)
    flange_in_x = 27.95 - cfg.body_x1      # World X = +27.95 (0.50 mm clear of ALPS nub tip @ +27.45!)
    flange_out_x = 28.78 - cfg.body_x1     # World X = +28.78 (0.22 mm clear of mac_front inner guide wall @ +29.00!)
    stop_tip_x = 27.20 - cfg.body_x1       # World X = +27.20 (0.20 mm clear of Carrier PCB edge @ +27.00!)

    # 1. Unified ribbed thumb paddle + guided sliding neck (`Y_w = 13.30 .. 17.10`, `3.80 Z x 3.80 Y mm`)
    paddle_h = y_rear - 13.30              # 3.80 mm
    paddle = Box(1.25 - (flange_out_x - 0.05), 3.80, paddle_h, align=(Align.MIN, Align.CENTER, Align.MIN)).translate(
        (flange_out_x - 0.05, 0.0, 0.0)
    )
    for gy in (-0.75, 0.75):
        groove = Box(0.50, 0.50, paddle_h + 0.20, align=(Align.MAX, Align.CENTER, Align.MIN)).translate((1.32, gy, -0.10))
        paddle = paddle - groove

    # 2. Captive internal T-retention flange (`Y_w = 12.35 .. 17.10`, `8.20 Z x 4.75 Y mm`)
    flange_h = y_rear - 12.35              # 4.75 mm
    flange = Box(flange_out_x - flange_in_x, 8.20, flange_h, align=(Align.MIN, Align.CENTER, Align.MIN)).translate(
        (flange_in_x, 0.0, 0.0)
    )

    # 3. Heavy-duty ALPS switch-nub fork (`Y_w = 13.55 .. 17.10`, `4.30 Z x 3.55 Y mm`, 0.35 mm clear of Carrier PCB!)
    fork_h = y_rear - 13.55                # 3.55 mm
    fork = Box((flange_in_x + 0.05) - fork_tip_x, 4.30, fork_h, align=(Align.MIN, Align.CENTER, Align.MIN)).translate(
        (fork_tip_x, 0.0, 0.0)
    )
    # Widened 2.10 mm U-notch (+0.30 mm/side around 1.50 mm ALPS nub!)
    notch_w = 2.10
    notch = Box(flange_in_x - (fork_tip_x - 0.10), notch_w, fork_h + 0.20, align=(Align.MIN, Align.CENTER, Align.MIN)).translate(
        (fork_tip_x - 0.10, 0.0, -0.10)
    )
    # 0.45 mm 45-deg self-centering lead-in chamfers on fork mouth
    with BuildPart() as p_lead:
        with BuildSketch(Plane.XY.offset(-0.10)):
            with BuildLine():
                Polyline([
                    (fork_tip_x - 0.10, -(0.5 * notch_w + 0.48)),
                    (fork_tip_x + 0.48, -0.5 * notch_w),
                    (fork_tip_x + 0.48, +0.5 * notch_w),
                    (fork_tip_x - 0.10, +(0.5 * notch_w + 0.48)),
                    (fork_tip_x - 0.10, -(0.5 * notch_w + 0.48)),
                ])
            make_face()
        extrude(amount=fork_h + 0.20)
    # 0.25 mm 45-deg elephant-foot relief bevel along Z_l = 0 inside the U-notch!
    with BuildPart() as p_ef:
        with BuildSketch(Plane.XY.offset(-0.05)):
            with BuildLine():
                Polyline([
                    (fork_tip_x - 0.15, -(0.5 * notch_w + 0.30)),
                    (flange_in_x + 0.30, -(0.5 * notch_w + 0.30)),
                    (flange_in_x + 0.30, +(0.5 * notch_w + 0.30)),
                    (fork_tip_x - 0.15, +(0.5 * notch_w + 0.30)),
                    (fork_tip_x - 0.15, -(0.5 * notch_w + 0.30)),
                ])
            make_face()
        with BuildSketch(Plane.XY.offset(0.28)):
            with BuildLine():
                Polyline([
                    (fork_tip_x - 0.15, -0.5 * notch_w),
                    (flange_in_x, -0.5 * notch_w),
                    (flange_in_x, +0.5 * notch_w),
                    (fork_tip_x - 0.15, +0.5 * notch_w),
                    (fork_tip_x - 0.15, -0.5 * notch_w),
                ])
            make_face()
        loft()
    res = paddle + flange + fork - notch - p_lead.part - p_ef.part

    # 4. Twin 45-deg self-supporting PCB-edge inward-push hard-stop pads (`Y_l in ±[2.50, 4.10]`, `Y_w in [12.35, 13.10]`):
    #    Supported by exact 45-deg ramp from Z_l = 3.25 .. 4.00 (`0.75 mm` X step over `0.75 mm` Z rise -> ZERO overhang!)
    for sy in (-1.0, +1.0):
        y0_s, y1_s = (2.50, 4.10) if sy > 0 else (-4.10, -2.50)
        with BuildPart() as p_stop:
            with BuildSketch(Plane.XZ.offset(-y0_s)):
                with BuildLine():
                    Polyline([
                        (flange_in_x + 0.05, 3.25),
                        (stop_tip_x, 4.00),
                        (stop_tip_x, flange_h),
                        (flange_in_x + 0.05, flange_h),
                        (flange_in_x + 0.05, 3.25),
                    ])
                make_face()
            extrude(amount=-(y1_s - y0_s))
        res = res + p_stop.part

    return res


def build_reset_pin(cfg: MacDongleConfig):
    """Open-Rear Drop-In Poke-Yoke Fingertip Reset Button for RSW1 (0-support cap-down print!).

    Drops straight `-Y` into `mac_front`'s open-rear U-channel AFTER PCBA+LCD is already seated!
      - Mount transform: rotate (0, -90, 0) around Y, translate (body_x1 - 0.25, rsw1_bore_y, rsw1_z)
        so X_w = (body_x1 - 0.25) - Z_l, Y_w = rsw1_bore_y + Y_l, Z_w = rsw1_z + X_l.
      - Anti-preload 0.50 mm rest gap to RSW1 (`x_plunger_rest = 27.50` vs `+27.00` plunger -> ZERO boot-bricking!).
      - Anvil `Y_w in [13.55, 15.55]` (`0.35 mm` clear of nominal PCB `13.20`, `0.15 mm` clear at +0.20 float!).
      - Double 100% poke-yoke: asymmetric flat rear face (`Y_w = 17.10`) + top-only `+0.70 mm` `+Z` key tab (45-deg printed!).
      - `p_collar` starts flush at `Z_l = 2.25` (exact flare top -> ZERO 0.02 mm step overhang!).
    """
    x_outer_cap = cfg.body_x1 - 0.25       # +31.35 mm (0.25 mm recessed below outer wall, +0.60 mm proud of recess floor!)
    x_plunger_rest = 27.50                 # 0.50 mm anti-preload gap before RSW1 plunger (+27.00)!
    total_len = x_outer_cap - x_plunger_rest  # 3.85 mm

    # Y_w spans [13.55, 17.10] (width = 3.55 mm; center Y_w = 15.325 -> Y_l = +1.275 relative to rsw1_bore_y = 14.05!)
    y_body_w = 3.55
    y_body_l = 0.5 * (13.55 + 17.10) - cfg.rsw1_bore_y  # +1.275 mm

    # 1. Guided fingertip barrel (`Z_l = 0.00 .. 1.65`, `X_w = 29.70 .. 31.35`, `4.50 Z x 3.55 Y`)
    with BuildPart() as p_barrel:
        with BuildSketch(Plane.XY):
            with Locations((0.0, y_body_l)):
                RectangleRounded(4.50, y_body_w, 1.10)
        extrude(amount=1.67)
    barrel = p_barrel.part
    cap_edges = barrel.edges().filter_by(lambda e: abs(e.center().Z) < 0.05)
    barrel = chamfer(cap_edges, length=0.30)

    # 2. Exact 45-deg self-supporting captive flare (`Z_l = 1.65 .. 2.25`, `4.50 -> 5.70` in Z)
    with BuildPart() as p_flare:
        with BuildSketch(Plane.XY.offset(1.65)):
            with Locations((0.0, y_body_l)):
                RectangleRounded(4.50, y_body_w, 1.10)
        with BuildSketch(Plane.XY.offset(2.25)):
            with Locations((0.0, y_body_l)):
                RectangleRounded(5.70, y_body_w, 1.30)
        loft()

    # 3. Reinforced 0.90 mm captive collar starting cleanly at `Z_l = 2.25` (ZERO step overhang!)
    with BuildPart() as p_collar:
        with BuildSketch(Plane.XY.offset(2.25)):
            with Locations((0.0, y_body_l)):
                RectangleRounded(5.70, y_body_w, 1.30)
        extrude(amount=0.90)

    # 3b. Asymmetric TOP-ONLY (`+Z_w` / `+X_l`) poke-yoke key tab (`X_l = +2.25 .. +3.55`, `Y_w = 14.55 .. 17.10`)
    #     Exact 45-deg continuous ramp from Z_l = 1.65 (barrel top) to Z_l = 2.95 -> ZERO 90-deg step & sturdy >=0.90 mm collar!
    ky0 = 14.55 - cfg.rsw1_bore_y          # +0.50 mm
    ky1 = 17.10 - cfg.rsw1_bore_y          # +3.05 mm
    with BuildPart() as p_key:
        with BuildSketch(Plane.XZ.offset(-ky0)):
            with BuildLine():
                Polyline([
                    (2.20, 1.65),
                    (2.25, 1.65),
                    (3.55, 2.95),
                    (3.55, 3.15),
                    (2.20, 3.15),
                    (2.20, 1.65),
                ])
            make_face()
        extrude(amount=-(ky1 - ky0))

    # 4. Wide rigid flat anvil (`3.40 Z x 2.00 Y mm`, `Y_w = 13.55 .. 15.55`, `Z_l = 3.10 .. 3.85`)
    anvil_y_l = 0.5 * (13.55 + 15.55) - cfg.rsw1_bore_y  # +0.50 mm (strictly inside collar Y_l in [-0.50, +3.05]!)
    with BuildPart() as p_anvil:
        with BuildSketch(Plane.XY.offset(3.10)):
            with Locations((0.0, anvil_y_l)):
                RectangleRounded(3.40, 2.00, 0.50)
        extrude(amount=total_len - 3.10)

    return barrel + p_flare.part + p_collar.part + p_key.part + p_anvil.part


def build_exp_plug(cfg: MacDongleConfig):
    with BuildPart() as p:
        with BuildSketch(Plane.XY):
            RectangleRounded(cfg.jexp_w - 0.20, cfg.jexp_h - 0.20, 0.85)
        extrude(amount=2.4)
        with BuildSketch(Plane.XY):
            RectangleRounded(cfg.jexp_w + 0.80, cfg.jexp_h + 0.80, 1.0)
        extrude(amount=0.55)
    return p.part


def build_mag_wedge(cfg: MacDongleConfig):
    """Sculpted Hollow Floating-Arch Dual-Angle Magnetic Stand (`mac_mag_wedge`, 62.0 mm wide).

    Centered at local X=0 (mounts at World X = cfg.body_cx = -2.80 mm), coaxially aligned with
    `mac_back`'s 4 hidden rear magnets (local X = ±26.50 mm). Zero-support flat print!
    Uses 45-deg hexagonal-arch side lightening windows (ZERO 9.26 mm flat roof bridges!) & flush 2.02 mm magnet seats!
    """
    wf = compute_wedge_frame(cfg)
    ty, tz = wf["ty"], wf["tz"]
    ny, nz = wf["ny"], wf["nz"]
    uy, uz = wf["uy"], wf["uz"]
    vy, vz = wf["vy"], wf["vz"]
    by, bz = wf["B"]

    def to_print(wy: float, wz: float) -> tuple[float, float]:
        dy, dz = wy - by, wz - bz
        return (dy * uy + dz * uz, dy * vy + dz * vz)

    pB = to_print(*wf["B"])
    pC2 = to_print(*wf["C2"])
    pC1 = to_print(*wf["C1"])
    pA = to_print(*wf["A"])

    pts_p = [pB, pC2, pC1, pA, pB]
    with BuildPart() as p:
        with BuildSketch(Plane.YZ):
            with BuildLine():
                Polyline(pts_p)
            make_face()
        extrude(amount=cfg.wedge_w / 2.0, both=True)
    wedge = p.part

    # Graceful sweeping concave C-arch under lower leg (A -> C1)
    arch_y = 0.5 * (pA[0] + pC1[0]) - 0.5
    arch_z = pA[1] - 0.5
    arch_cut = Cylinder(6.20, cfg.wedge_w + 4.0, align=(Align.CENTER, Align.CENTER, Align.CENTER)).rotate(
        Axis.Y, 90
    ).translate((0.0, arch_y, arch_z))
    wedge = wedge - arch_cut

    # Sleek self-supporting 45-deg hexagonal-arch lightening window (prints flipped 180-deg around X -> -Z_local is UP!):
    # Top roof (at Z_local = -6.0 .. -3.2) tapers at exact 45-deg into a tiny 2.4 mm crest -> ZERO 9.26 mm sagging bridge!
    sy_c, sz_c = 25.5, -4.4
    with BuildPart() as p_slot:
        with BuildSketch(Plane.YZ):
            with BuildLine():
                Polyline([
                    (sy_c - 4.0, sz_c + 1.0),
                    (sy_c + 4.0, sz_c + 1.0),
                    (sy_c + 4.0, sz_c - 0.2),
                    (sy_c + 1.2, sz_c - 3.0),
                    (sy_c - 1.2, sz_c - 3.0),
                    (sy_c - 4.0, sz_c - 0.2),
                    (sy_c - 4.0, sz_c + 1.0),
                ])
            make_face()
        extrude(amount=cfg.wedge_w / 2.0 + 2.0, both=True)
    wedge = wedge - p_slot.part

    # Hollow 42.4 mm wide center window leaving Twin 9.8 mm Sculpted Side Arches + 2 sturdy cross-beams
    center_w = cfg.wedge_w - 19.60  # 42.40 mm wide hollow window!
    heel_y0 = pC2[0] - 6.8
    center_mid_cut = Box(center_w, heel_y0 - 12.0, 20.0, align=(Align.CENTER, Align.MIN, Align.CENTER)).translate(
        (0.0, 12.0, -6.5)
    )
    center_top_trim = Box(center_w, 13.5, 12.0, align=(Align.CENTER, Align.MIN, Align.MAX)).translate(
        (0.0, -0.5, -3.0)
    )
    center_bot_trim = Box(center_w, 10.0, 12.0, align=(Align.CENTER, Align.MIN, Align.MAX)).translate(
        (0.0, heel_y0 - 1.0, -4.4)
    )
    wedge = wedge - center_mid_cut - center_top_trim - center_bot_trim

    # Blunt the razor-sharp front feather-edge tip (Y < 4.0 mm) so wedge sticks cleanly to PEI with >=1.8 mm tip thickness!
    tip_trim = Box(cfg.wedge_w + 4.0, 6.0, 20.0, align=(Align.CENTER, Align.MAX, Align.CENTER)).translate(
        (0.0, 4.00, -5.0)
    )
    wedge = wedge - tip_trim

    try:
        outer_x_edges = wedge.edges().filter_by(lambda e: abs(abs(e.center().X) - cfg.wedge_w / 2.0) < 0.08)
        wedge = chamfer(outer_x_edges, length=0.85)
    except Exception:
        pass
    try:
        inner_x_edges = wedge.edges().filter_by(lambda e: abs(abs(e.center().X) - center_w / 2.0) < 0.08)
        wedge = chamfer(inner_x_edges, length=0.55)
    except Exception:
        pass

    # Four coaxial Φ4x2 mm flush glue-fit magnet sockets on mating face A-B (53.00 x 20.00 mm grid, 2.02 mm flush depth!)
    n_py = ny * uy + nz * uz
    n_pz = ny * vy + nz * vz
    sock_rot_x = math.degrees(math.atan2(-n_py, n_pz))
    for mx_w in cfg.rear_mag_xs:
        mx_local = mx_w - cfg.body_cx
        for s in cfg.rear_mag_s:
            wy = cfg.mid_depth + s * ty - 0.10 * ny
            wz = cfg.pivot_z + s * tz - 0.10 * nz
            py_p, pz_p = to_print(wy, wz)
            sock = Cylinder(cfg.magnet_dia / 2.0, cfg.wedge_magnet_depth + 0.10, align=(Align.CENTER, Align.CENTER, Align.MIN)).rotate(
                Axis.X, sock_rot_x
            ).translate((mx_local, py_p, pz_p))
            wedge = wedge - sock

    return wedge


def build_petg_lens_0p6mm(cfg: MacDongleConfig):
    """Printable 0.60 mm transparent PETG drop-in screen lens (44 x 34 x 0.60 mm, R2)."""
    with BuildPart() as p:
        with BuildSketch(Plane.XY):
            RectangleRounded(cfg.oled_acrylic_w, cfg.oled_acrylic_h, 2.0)
        extrude(amount=0.60)
    return p.part


def build_reference_components(cfg: MacDongleConfig) -> dict[str, Any]:
    """High-fidelity real-hardware 3D reference solids calibrated to user's real hardware + Sofle BOM:
      - GMT020-02-8P VER:1.21 2.0" ST7789V on REAL flush 2.54 mm J_LCD header (Y_pcb=7.86..9.06, Y_glass=5.06..7.86!)
      - 捷兴泰 13-pin ProMicro nRF52840 on standard 2.54 mm header with MID-MOUNT USB-C (Y = 15.80..19.00, mouth X=-27.80)
      - Realistic chunky 6.6 x 12.4 mm (R2.0) USB-C plug boot + 6.65 mm metal tongue penetrating full latch depth!
      - 704050 (1800 mAh: 40 x 50 x 7.4 mm + 3.0 mm PCM) vertical LiPo battery
      - 4x M2 x 12 x Φ3.0 mm round brass standoffs seated inside all 4 corner blind sockets!
    """
    parts: dict[str, Any] = {}
    pcb_back_y = cfg.pcb_back_y

    # 1. Vertical 54 x 56 x 1.60 mm Ordered Carrier PCB (Y = 11.60 .. 13.20) with MH1/MH2 holes
    pcb_solid = _front_prism(
        0.0, cfg.pcb_z0 + cfg.pcb_h / 2.0, cfg.pcb_w, cfg.pcb_h, 2.0,
        cfg.pcb_front_y, pcb_back_y,
    )
    for mx in cfg.mh_xs:
        pcb_solid = pcb_solid - Cylinder(1.10, cfg.pcb_thick + 0.4, align=(Align.CENTER, Align.CENTER, Align.MIN)).rotate(
            Axis.X, -90
        ).translate((mx, cfg.pcb_front_y - 0.2, cfg.mh_z))
    parts["ref_pcb"] = pcb_solid

    # 2. REAL Goldenmorning GMT020-02-8P VER:1.21 2.0" ST7789V on REAL flush 2.54 mm 1x8P header!
    #    lcd_pcb_y1 = pcb_front_y - 2.54 = 9.06; lcd_pcb_y0 = 7.86; lcd_glass = 5.06..7.86 (1.21 mm clear of mac_front 3.85!)
    lcd_pcb_y1 = cfg.pcb_front_y - cfg.lcd_hdr_h        # 9.06 mm
    lcd_pcb_y0 = lcd_pcb_y1 - 1.20                      # 7.86 mm
    lcd_glass_y0 = lcd_pcb_y0 - 2.80                    # 5.06 mm
    lcd_pcb = _front_prism(cfg.oled_mod_cx, cfg.oled_cz, cfg.oled_mod_w, cfg.oled_mod_h, 0.8, lcd_pcb_y0, lcd_pcb_y1)
    lcd_front_pins = Box(1.80, 2.00, 20.0, align=(Align.CENTER, Align.MAX, Align.CENTER)).translate((24.90, lcd_pcb_y0, 43.20))
    lcd_hdr = Box(2.54, cfg.lcd_hdr_h - 0.05, 20.4, align=(Align.CENTER, Align.MIN, Align.CENTER)).translate((24.90, lcd_pcb_y1, 43.20))
    # Real SOT-23 LDO & 0603 passives on right rear of GMT020-02-8P (`X = +8.0 .. +21.0`, <=1.50 mm tall -> Y = 9.06..10.56!)
    lcd_rear_smd = Box(13.0, 1.50, 14.0, align=(Align.CENTER, Align.MIN, Align.CENTER)).translate((14.5, lcd_pcb_y1, cfg.oled_cz))
    lcd_rear_tails = Box(1.80, 2.20, 20.0, align=(Align.CENTER, Align.MIN, Align.CENTER)).translate((24.90, pcb_back_y + 0.05, 43.20))
    parts["ref_oled_pcb"] = lcd_pcb + lcd_front_pins + lcd_hdr + lcd_rear_smd + lcd_rear_tails

    parts["ref_oled_glass"] = _front_prism(cfg.oled_mod_cx, cfg.oled_cz, cfg.oled_bl_w, cfg.oled_bl_h, 0.4, lcd_glass_y0, lcd_pcb_y0)
    parts["ref_oled_active"] = Box(40.80, 0.12, 30.60, align=(Align.CENTER, Align.MIN, Align.CENTER)).translate(
        (cfg.oled_cx, lcd_glass_y0 - 0.06, cfg.oled_cz)
    )

    # 3. Internal acrylic lens (clean integer 44 x 34 x 1.5 mm, R2, Y = 2.30 .. 3.80, 1.26 mm clear of glass!)
    parts["ref_oled_acrylic"] = _front_prism(
        cfg.oled_cx, cfg.oled_cz + cfg.oled_glass_offset_z,
        cfg.oled_acrylic_w, cfg.oled_acrylic_h, 2.0,
        2.30, 2.30 + cfg.oled_acrylic_thick,
    )

    # 4. REAL Kailh Choc V1 5.0 mm switch body + Rev 2.0 rear C5333465 hot-swap socket
    sw1_body = _front_prism(cfg.sw1_x, cfg.sw1_z, 13.8, 13.8, 0.4, cfg.pcb_front_y - 5.00, cfg.pcb_front_y - 0.05)
    sw1_hs = _front_prism(36.00 - 27.0, 4.35 + 6.0, 14.4, 5.2, 0.4, pcb_back_y + 0.05, pcb_back_y + 1.85)
    parts["ref_sw1_choc"] = sw1_body + sw1_hs

    # 5. REAL C26638 (4.0 x 2.9 x 2.0 mm) SMD tactile switches
    for name, (bx, bz) in (("ref_sw2", cfg.sw2_xz), ("ref_sw3", cfg.sw3_xz), ("ref_sw4", cfg.sw4_xz)):
        parts[name] = Box(4.0, 2.0, 2.9, align=(Align.CENTER, Align.MAX, Align.CENTER)).translate((bx, cfg.pcb_front_y - 0.05, bz))

    # 5b. Rev 2.2 9x Perimeter Addressable SK6812MINI-E (C5149201) + Q_RGB (AO3401A) Real Protruding Bodies
    rgb_ring = None
    sk6812_list = (
        (33.00, 52.00, "top",    0),    # LED1 Top-Right Brow
        (44.50, 22.00, "top",    0),    # LED2 Mid-Right Flank
        (49.50, 11.00, "bottom", 270),  # LED3 Right-Chin Floppy
        (28.30, 11.80, "bottom", 270),  # LED4 Mid-Right Chin
        (11.50,  4.80, "bottom", 180),  # LED5 Bottom-Left Chin
        ( 5.50, 11.80, "bottom", 90),   # LED6 Left-Chin Badge
        ( 6.00, 21.80, "top",    0),    # LED7 Mid-Left USB-C Flank
        ( 8.00, 52.00, "top",    0),    # LED8 Top-Left Brow
        (20.50, 52.00, "top",    0),    # LED9 Top-Center Roof
    )
    for lx_pcb, ly_pcb, lside, lrot in sk6812_list:
        vert = lrot in (90, 270)
        bx, bz = (2.80, 3.20) if vert else (3.20, 2.80)
        wx, wz = (2.25, 5.90) if vert else (5.90, 2.25)
        if lside == "top":
            body = Box(bx, 0.70, bz, align=(Align.CENTER, Align.MAX, Align.CENTER)).translate(
                (lx_pcb - 27.0, cfg.pcb_front_y - 0.02, ly_pcb + 6.0)
            )
            wings = Box(wx, 0.30, wz, align=(Align.CENTER, Align.MAX, Align.CENTER)).translate(
                (lx_pcb - 27.0, cfg.pcb_front_y - 0.02, ly_pcb + 6.0)
            )
        else:
            body = Box(bx, 0.70, bz, align=(Align.CENTER, Align.MIN, Align.CENTER)).translate(
                (lx_pcb - 27.0, pcb_back_y + 0.02, ly_pcb + 6.0)
            )
            wings = Box(wx, 0.30, wz, align=(Align.CENTER, Align.MIN, Align.CENTER)).translate(
                (lx_pcb - 27.0, pcb_back_y + 0.02, ly_pcb + 6.0)
            )
        led_b = body + wings
        rgb_ring = led_b if rgb_ring is None else (rgb_ring + led_b)
    q_rgb = Box(3.00, 1.15, 2.60, align=(Align.CENTER, Align.MIN, Align.CENTER)).translate(
        (28.50 - 27.0, pcb_back_y + 0.02, 47.00 + 6.0)
    )
    parts["ref_front_leds"] = rgb_ring + q_rgb

    # 6. Photogrammetry-Calibrated 捷兴泰 13-Pin ProMicro nRF52840 Assembly:
    u1_cx = 0.5 * (cfg.u1_x0 + cfg.u1_x1)
    u1_cz = 0.5 * (cfg.u1_z0 + cfg.u1_z1)
    u1_pcb_y0 = pcb_back_y + cfg.u1_header_h        # 15.74 mm
    u1_pcb_y1 = u1_pcb_y0 + cfg.u1_pcb_thick        # 17.34 mm

    u1_pcb = Box(cfg.u1_x1 - cfg.u1_x0, cfg.u1_pcb_thick, cfg.u1_z1 - cfg.u1_z0, align=(Align.CENTER, Align.MIN, Align.CENTER)).translate(
        (u1_cx, u1_pcb_y0, u1_cz)
    )
    u1_mcu_ic = Box(7.0, 0.90, 7.0, align=(Align.CENTER, Align.MIN, Align.CENTER)).translate((u1_cx + 3.5, u1_pcb_y1, u1_cz))
    u1_charger = Box(4.0, 0.85, 6.0, align=(Align.CENTER, Align.MIN, Align.CENTER)).translate((u1_cx - 6.5, u1_pcb_y1, u1_cz + 3.5))
    parts["ref_u1_promicro_pcb"] = u1_pcb + u1_mcu_ic + u1_charger

    hdr_top = Box(30.48, cfg.u1_header_h - 0.06, 2.54, align=(Align.CENTER, Align.MIN, Align.CENTER)).translate((u1_cx, pcb_back_y + 0.03, u1_cz + 7.62))
    hdr_bot = Box(30.48, cfg.u1_header_h - 0.06, 2.54, align=(Align.CENTER, Align.MIN, Align.CENTER)).translate((u1_cx, pcb_back_y + 0.03, u1_cz - 7.62))
    # Flush-trimmed front solder pin domes (<=0.85 mm per INSTALL_GUIDE.md Step 6 -> >=0.20 mm clear of LCD rear SMD!)
    domes_top = Box(29.8, 0.85, 1.50, align=(Align.CENTER, Align.MAX, Align.CENTER)).translate((u1_cx, cfg.pcb_front_y - 0.05, u1_cz + 7.62))
    domes_bot = Box(29.8, 0.85, 1.50, align=(Align.CENTER, Align.MAX, Align.CENTER)).translate((u1_cx, cfg.pcb_front_y - 0.05, u1_cz - 7.62))
    # Trimmed rear pin tails (<=1.50 mm above ProMicro per INSTALL_GUIDE.md Step 6 -> Y_max = 18.84, >=2.11 mm clear of shield!)
    rear_tail_len = 1.50
    rear_pins_top = Box(29.8, rear_tail_len, 1.20, align=(Align.CENTER, Align.MIN, Align.CENTER)).translate((u1_cx, u1_pcb_y1, u1_cz + 7.62))
    rear_pins_bot = Box(29.8, rear_tail_len, 1.20, align=(Align.CENTER, Align.MIN, Align.CENTER)).translate((u1_cx, u1_pcb_y1, u1_cz - 7.62))
    parts["ref_u1_headers"] = hdr_top + hdr_bot + domes_top + domes_bot + rear_pins_top + rear_pins_bot

    parts["ref_u1_usbc"] = Box(7.50, 3.20, 9.00, align=(Align.MIN, Align.CENTER, Align.CENTER)).translate(
        (cfg.u1_x0 - 1.20, cfg.usbc_y, cfg.usbc_z)
    )
    # Realistic chunky braided/100W USB-C plug boot (7.00 Y x 13.00 Z, R=2.00 mm) + real metal tongue (2.56 x 8.34 mm)!
    plug_boot = _yz_prism(
        cfg.usbc_y, cfg.usbc_z, 7.00, 13.00, 2.00,
        cfg.u1_x0 - 23.35, cfg.usbc_well_end_x - 0.10,
    )
    plug_tongue = _yz_prism(
        cfg.usbc_y, cfg.usbc_z, 2.56, 8.34, 1.00,
        cfg.usbc_well_end_x - 0.12, cfg.usbc_well_end_x + 0.04,
    )
    parts["ref_usbc_plug_inserted"] = plug_boot + plug_tongue

    parts["ref_u2_w25q128"] = Box(8.00, 1.95, 5.30, align=(Align.CENTER, Align.MIN, Align.CENTER)).translate(
        (39.50 - 27.0, pcb_back_y + 0.02, 35.50 + 6.0)
    )

    # Official C109335 ALPS SSSS811101 at (51.65, 20.50) -> World X=+24.65, body 2.60mm + 1.50mm knob to X=+27.45
    sw_pwr_body = Box(2.60, 1.40, 6.70, align=(Align.CENTER, Align.MIN, Align.CENTER)).translate((51.65 - 27.0, pcb_back_y + 0.02, cfg.sw_pwr_z))
    sw_pwr_nub = Box(1.50, 1.00, 1.50, align=(Align.MIN, Align.CENTER, Align.CENTER)).translate((51.65 - 27.0 + 1.30, cfg.sw_pwr_y, cfg.sw_pwr_z))
    parts["ref_sw_pwr"] = sw_pwr_body + sw_pwr_nub

    # Official C136662 K2-1114SA-A4SW-06 side-actuated reset at (51.40, 51.50) -> World X=+24.40, plunger tip X=+27.00
    rsw1_body = Box(3.50, 1.65, 4.80, align=(Align.CENTER, Align.MIN, Align.CENTER)).translate((51.40 - 27.0, pcb_back_y + 0.02, cfg.rsw1_z))
    rsw1_nub = Box(0.85, 1.15, 2.00, align=(Align.MIN, Align.CENTER, Align.CENTER)).translate((51.40 - 27.0 + 1.75, cfg.rsw1_y, cfg.rsw1_z))
    parts["ref_rsw1"] = rsw1_body + rsw1_nub

    parts["ref_j_exp"] = Box(8.80, 2.50, 9.60, align=(Align.CENTER, Align.MIN, Align.CENTER)).translate(
        (21.00 - 27.0, pcb_back_y + 0.02, 20.20 + 6.0)
    )

    # 7. VERTICAL 704050 (1800 mAh) BATTERY ENVELOPE (40 x 50 x 7.4 mm + 3.0mm PCM; bay fits up to 8.0mm swelled + tape!)
    parts["ref_battery_603450_cell"] = Box(
        cfg.bat_w, cfg.bat_thick, cfg.bat_h,
        align=(Align.CENTER, Align.MIN, Align.MIN),
    ).translate((cfg.bat_cx, cfg.bat_y0, cfg.bat_z0))

    pcm_z0 = cfg.bat_z0 + cfg.bat_h + 0.05
    pcm = Box(cfg.bat_w - 0.8, 6.20, cfg.bat_pcm_h, align=(Align.CENTER, Align.MIN, Align.MIN)).translate(
        (cfg.bat_cx, cfg.bat_y0 + 0.50, pcm_z0)
    )
    cable_y0 = pcb_back_y + 1.80
    cable_len_y = (cfg.bat_y0 + 2.20) - cable_y0
    cable_exit = Box(2.4, cable_len_y, 2.2, align=(Align.CENTER, Align.MIN, Align.CENTER)).translate((16.5, cable_y0, 58.80))
    cable_drop = Box(2.2, 2.2, 6.3, align=(Align.CENTER, Align.MIN, Align.MIN)).translate((16.5, cable_y0, 53.00))
    cn1_plug = Box(7.8, 1.85, 5.6, align=(Align.CENTER, Align.MIN, Align.CENTER)).translate((43.50 - 27.0, pcb_back_y + 0.05, 46.50 + 6.0))
    parts["ref_battery_pcm_cable"] = pcm + cable_exit + cable_drop + cn1_plug

    # 8. Four unified Φ4x2 mm N52 magnets in bottom plinth (53.00 x 20.00 mm grid, recessed 0.15 mm above Z=0!)
    mags = None
    for mx in cfg.magnet_xs:
        for my in cfg.magnet_ys:
            m = Cylinder(2.0, 2.0, align=(Align.CENTER, Align.CENTER, Align.MIN)).translate((mx, my, 0.15))
            mags = m if mags is None else (mags + m)
    parts["ref_magnets"] = mags

    # 8b. Four hidden Φ4x2 mm N52 magnets inside mac_back rear side columns (IDENTICAL 53.00 x 20.00 mm grid, 0.85 mm skin!)
    dy_back = cfg.top_rear_depth - cfg.mid_depth
    dz_back = cfg.body_z1 - cfg.pivot_z
    l_back = math.hypot(dy_back, dz_back)
    ty, tz = dy_back / l_back, dz_back / l_back
    ny, nz = dz_back / l_back, -dy_back / l_back
    inward_rot_x = 90.0 + math.degrees(math.atan2(nz, ny))
    rmags = None
    for mx in cfg.rear_mag_xs:
        for s in cfg.rear_mag_s:
            py = cfg.mid_depth + s * ty - (cfg.rear_mag_skin + 0.05) * ny
            pz = cfg.pivot_z + s * tz - (cfg.rear_mag_skin + 0.05) * nz
            rm = Cylinder(2.0, 2.0, align=(Align.CENTER, Align.CENTER, Align.MIN)).rotate(
                Axis.X, inward_rot_x
            ).translate((mx, py, pz))
            rmags = rm if rmags is None else (rmags + rm)
    parts["ref_rear_magnets"] = rmags

    # 9. ALL FOUR M2 x 12 x Φ3.0 mm Round Double-Female Brass Standoffs glued inside 4 corner sockets (Y = 5.38 .. 17.38)!
    standoffs = None
    so_y0 = (cfg.front_depth - 0.02) - cfg.standoff_len   # 5.38 mm (0.18 mm glue gap from blind bottom 5.20!)
    for mx, mz in (
        *((x, cfg.mh_bot_z) for x in cfg.mh_bot_xs),
        *((x, cfg.mh_top_z) for x in cfg.mh_top_xs),
    ):
        outer_c = Cylinder(cfg.standoff_dia / 2.0, cfg.standoff_len, align=(Align.CENTER, Align.CENTER, Align.MIN)).rotate(
            Axis.X, -90
        ).translate((mx, so_y0, mz))
        inner_c = Cylinder(0.85, cfg.standoff_len + 0.2, align=(Align.CENTER, Align.CENTER, Align.MIN)).rotate(
            Axis.X, -90
        ).translate((mx, so_y0 - 0.1, mz))
        so = outer_c - inner_c
        standoffs = so if standoffs is None else (standoffs + so)
    parts["ref_standoffs"] = standoffs

    return parts
