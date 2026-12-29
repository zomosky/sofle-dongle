"""Parametric build123d CAD generator for the Sofle-Dongle v1 Mini Apple Macintosh 128K
Rev 4 Printability & Exact Hardware Overhaul:
  - Slim 68.8 x 35.8 x 67.5 mm silhouette; BOTH `mac_front` & `mac_back` print UPRIGHT on Z=0!
  - 45-deg self-supporting chamfered Macintosh plinth waist (Z=0..2.20 foot -> Z=2.20..4.60 loft -> ZERO plinth overhang!)
  - 45-deg flat-capped FDM teardrop crowns on ALL horizontal bores (MH1..MH4 tunnels, Φ3.25 brass standoff sockets, Φ6.25 rear magnets!)
  - 50/50 split USB-C bay at front_depth = 17.40 mm (= usbc_y) -> ZERO thin seam bridge!
  - Monolithic `mac_front` electronics datum: LCD + K2/K3/K4 + SW1 + Carrier PCB + Unbroken SW_PWR & Keyed RSW1!
  - Thicker 4.0mm Floppy Choc Keycap (+3.0mm proud -> +0.20mm proud at FULL +2.8mm travel!) & +1.0mm proud K2/K3/K4
  - Native fit for user's exact hardware: 4x M2x6mm 90-deg KM countersunk screws + 2x M2x12xΦ3.0mm round brass standoffs!
  - Anti-puncture 704050 (1800 mAh) / 604050 / 603450 vertical battery bay.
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
    and a tiny 0.6..2.2 mm crisp horizontal top bridge!).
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


def _loft_xy_rect(
    x0_a: float, x1_a: float, y0_a: float, y1_a: float, r_a: float, z_a: float,
    x0_b: float, x1_b: float, y0_b: float, y1_b: float, r_b: float, z_b: float,
):
    """Loft smoothly between two horizontal XY rounded rectangles from z_a to z_b."""
    with BuildPart() as p:
        with BuildSketch(Plane.XY.offset(z_a)):
            with Locations((0.5 * (x0_a + x1_a), 0.5 * (y0_a + y1_a))):
                RectangleRounded(x1_a - x0_a, y1_a - y0_a, r_a)
        with BuildSketch(Plane.XY.offset(z_b)):
            with Locations((0.5 * (x0_b + x1_b), 0.5 * (y0_b + y1_b))):
                RectangleRounded(x1_b - x0_b, y1_b - y0_b, r_b)
        loft()
    return p.part


def _build_usbc_cutout(cfg: MacDongleConfig):
    """Shared 50/50 seam-split left-flank USB-C tunnel & symmetric outer bezel (centered at usbc_y = front_depth = 17.40!).

    Splits cleanly 50/50 across `mac_front` (13.30..17.40) and `mac_back` (17.40..21.50):
      - ZERO thin seam bridge on EITHER half!
      - 8.20(Y) x 14.20(Z) tunnel clears 6.4-7.0 mm plug boots symmetrically BOTH sides!
      - 0.90 mm deep outer bezel (9.60 Y x 15.60 Z -> 0.70 mm symmetric frame on all 4 sides, >=1.30 mm inner wall!)
    """
    usbc_tunnel = Box(13.6, cfg.usbc_h, cfg.usbc_w, align=(Align.MIN, Align.CENTER, Align.CENTER)).translate(
        (cfg.body_x0 - 0.6, cfg.usbc_y, cfg.usbc_z)
    )
    usbc_sweep = Box(1.40, 9.6, 15.6, align=(Align.MIN, Align.CENTER, Align.CENTER)).translate(
        (cfg.body_x0 - 0.50, cfg.usbc_y, cfg.usbc_z)
    )
    return usbc_tunnel + usbc_sweep


def _build_power_cutout(cfg: MacDongleConfig):
    """Monolithic right-flank ergonomic thumb scallop + unbroken sliding slot + tight captive raceway inside `mac_front`.

    100% UNBROKEN inside `mac_front`'s 3.40 mm right wall (X = +28.20 .. +31.60; ZERO protrusion into oled_cav!):
      - Outer chamfered oval thumb dish: 6.20(Y) x 10.60(Z) -> 4.60(Y) x 9.00(Z), 0.95 mm deep (Y in [11.10, 17.30] < 17.38!)
      - Unbroken through-slot in 1.65 mm solid wall: 3.36(Y) x 5.70(Z) (Y in [12.52, 15.88] -> 1.50 mm wall before seam!)
      - Tight captive flange raceway (X = 28.00 .. 29.00): 3.88(Y) x 10.40(Z) (Y in [11.96, 15.84] -> ONLY 0.28 mm Y-play!)
    """
    x_outer = cfg.body_x1           # +31.60 mm
    x_floor = x_outer - 0.95        # +30.65 mm
    x_inner = x_outer - 2.60        # +29.00 mm (1.65 mm solid guide wall under scallop!)
    x_pocket = 27.10                # Merges cleanly past pcb_cav (+27.25) & oled_cav (+28.20) -> ZERO thin slivers!
    ty = cfg.sw_pwr_track_y         # 14.00 mm

    scallop = _loft_yz(
        ty, cfg.sw_pwr_z, 4.20, 9.00, 1.80, x_floor,
        ty, cfg.sw_pwr_z, 5.40, 10.60, 2.30, x_outer + 0.12,
    )
    # Unbroken through-slot: Y in [12.32, 15.68] (3.36 mm -> 0.18 mm/side around 3.00 mm paddle, 1.70 mm wall before 17.38!)
    slot = Box(
        (x_floor + 0.25) - (x_inner - 0.10), 3.36, 5.70,
        align=(Align.MIN, Align.CENTER, Align.CENTER),
    ).translate((x_inner - 0.10, ty, cfg.sw_pwr_z))
    # Tight internal captive flange raceway: Y in [11.76, 15.64] (3.88 mm -> 0.14 mm/side around 3.60 mm T-flange!)
    flange_cav = Box(
        x_inner - x_pocket, 3.88, 10.40,
        align=(Align.MIN, Align.MIN, Align.CENTER),
    ).translate((x_pocket, ty - 2.24, cfg.sw_pwr_z))
    return scallop + slot + flange_cav


def _build_reset_cutout(cfg: MacDongleConfig):
    """Monolithic right-flank protective finger crater + keyed non-rotating bore + 45-deg captive seat inside `mac_front`.

    100% UNBROKEN inside `mac_front`'s 3.40 mm right wall (X = +28.20 .. +31.60; ZERO protrusion into oled_cav!):
      - Outer anti-accidental-press finger crater: Φ7.00 -> Φ5.60 mm, 0.80 mm deep (Y in [10.30, 17.30] < 17.38 seam!)
      - Keyed non-rotating rounded-rect guide bore: 4.16(Y) x 4.96(Z), R=1.53 (Y in [11.72, 15.88] -> 1.50 mm rear wall!)
      - Internal 45-deg self-centering captive loft: 4.16x4.96 -> 5.36x6.16 (X = 28.95 .. 29.55) + collar pocket (0.90 mm rear wall!)
    """
    x_outer = cfg.body_x1             # +31.60 mm
    x_crater_floor = x_outer - 0.80   # +30.80 mm
    x_seat_out = x_outer - 2.05       # +29.55 mm (1.25 mm straight keyed guide + 0.60 mm 45-deg seat + 0.75 mm collar = 2.60 mm guided!)
    x_seat_in = x_seat_out - 0.60     # +28.95 mm
    x_clear_in = 27.60                # Opens cleanly into oled_cav right wall @ +28.20
    ry = cfg.rsw1_bore_y              # 13.80 mm

    # Outer circular finger crater (Φ7.00 at X=31.60 -> Φ5.60 at X=30.80; extends +0.15 mm past outer face)
    crater = Cone(2.80, 3.63, 0.95, align=(Align.CENTER, Align.CENTER, Align.MIN)).rotate(
        Axis.Y, 90
    ).translate((x_crater_floor, ry, cfg.rsw1_z))
    # Keyed non-rotating guide through-bore (dy=4.16, dz=4.96, r=1.53)
    bore = _yz_prism(ry, cfg.rsw1_z, 4.16, 4.96, 1.53, x_seat_out - 0.02, x_crater_floor + 0.20)
    # Internal 45-deg self-centering keyed captive seat loft
    seat_loft = _loft_yz(
        ry, cfg.rsw1_z, 5.36, 6.16, 1.75, x_seat_in,
        ry, cfg.rsw1_z, 4.16, 4.96, 1.53, x_seat_out,
    )
    # Internal keyed captive collar clearance pocket (Y in [11.12, 16.48] -> 0.90 mm solid wall before 17.38 seam!)
    collar_pocket = _yz_prism(ry, cfg.rsw1_z, 5.36, 6.16, 1.75, x_clear_in, x_seat_in + 0.05)
    return crater + bore + seat_loft + collar_pocket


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
    """Self-supporting vertical alignment tongue protruding +Y from y0..y1 with a 45-deg bottom lead-in bevel (upright print!)."""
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


def build_mac_front(cfg: MacDongleConfig):
    """Macintosh 128K Monolithic Front CRT Shell (Y = 0.0 .. 17.38 mm, UPRIGHT Z=0 print!).

    Houses ALL electronics on ONE single monolithic datum:
      - 45-deg self-supporting chamfered plinth waist (Z=0..2.20 foot -> Z=2.20..4.60 loft -> ZERO plinth overhang!)
      - Zero-trim 62.0 x 37.1 mm GMT020-02-8P IPS cavity w/ 45-deg upright-printable top acrylic transition bevel
      - Carrier PCB (11.60..13.20) + 50/50 split USB-C U-notch (13.30..17.38) + 100% UNBROKEN SW_PWR & keyed RSW1
      - Floor-fused 8.80 mm integral button guide block behind K2/K3/K4 (0-support upright bridges!)
      - Bottom MH1/MH2 teardrop M2 pilot bosses + rear clearance pockets for mac_back clamping sleeves
      - Upper MH3/MH4 roof-fused Φ3.25 mm teardrop blind sockets (12.18 mm deep) for M2x12xΦ3.0 brass standoffs!
      - 5 self-supporting stepped perimeter alignment tongues at Y = 17.40 mm!
    """
    front_y1 = cfg.front_depth - 0.02   # 17.38 mm

    # 1. Main front shell block + crisp 0.85 mm front perimeter chamfer
    front = _front_prism(cfg.body_cx, cfg.body_cz, cfg.body_w, cfg.body_h, cfg.outer_r, 0.0, front_y1)
    front_edges = front.edges().filter_by(lambda e: abs(e.center().Y) < 0.05)
    front = chamfer(front_edges, length=cfg.front_chamfer)

    # 1b. 45-deg Self-Supporting Chamfered Macintosh Plinth Waist (Z = 0.00 .. 4.40 mm loft + 0.20 mm vertical weld -> 0.00 mm^2 overhang!)
    px0_f, px1_f = cfg.body_x0 + cfg.plinth_inset, cfg.body_x1 - cfg.plinth_inset   # [-34.60, +29.00]
    px0_t, px1_t = cfg.body_x0 + 1.60, cfg.body_x1 - 1.60                           # [-35.60, +30.00]
    py0_f = 2.20
    py0_t = cfg.front_chamfer                                                        # 0.85 (blends flush with 45-deg front chamfer @ Z=4.40!)
    plinth_foot = Box(px1_f - px0_f, front_y1 - py0_f, cfg.plinth_foot_h, align=(Align.MIN, Align.MIN, Align.MIN)).translate(
        (px0_f, py0_f, 0.0)
    )
    with BuildPart() as p_plinth_loft:
        with BuildSketch(Plane.XY.offset(cfg.plinth_foot_h)):
            with BuildLine():
                Polyline([
                    (px0_f, py0_f), (px1_f, py0_f), (px1_f, front_y1), (px0_f, front_y1), (px0_f, py0_f),
                ])
            make_face()
        with BuildSketch(Plane.XY.offset(cfg.body_z0)):
            with BuildLine():
                Polyline([
                    (px0_t, py0_t), (px1_t, py0_t), (px1_t, front_y1), (px0_t, front_y1), (px0_t, py0_t),
                ])
            make_face()
        loft()
        with BuildSketch(Plane.XY.offset(cfg.body_z0)):
            with BuildLine():
                Polyline([
                    (px0_t, py0_t), (px1_t, py0_t), (px1_t, front_y1), (px0_t, front_y1), (px0_t, py0_t),
                ])
            make_face()
        extrude(amount=0.25)
    front = front + plinth_foot + p_plinth_loft.part

    # 2. Deep stepped CRT bezel hood centered on exact active 4:3 CRT screen + 45-deg top upright bevel into oled_cav
    glass_cz = cfg.oled_cz + cfg.oled_glass_offset_z
    crt_hood = _loft_xz(
        cfg.oled_cx, glass_cz, cfg.crt_hood_w, cfg.crt_hood_h, 3.2, -0.10,
        cfg.oled_cx, glass_cz, cfg.oled_win_w, cfg.oled_win_h, 1.5, cfg.crt_hood_depth,
    )
    crt_aperture = _front_prism(
        cfg.oled_cx, glass_cz, cfg.oled_win_w, cfg.oled_win_h, 1.4,
        cfg.crt_hood_depth - 0.1, cfg.front_depth + 0.2,
    )
    acrylic_pocket = _front_prism(
        cfg.oled_cx, glass_cz, cfg.oled_acrylic_w + 0.50, cfg.oled_acrylic_h + 0.50, 2.2,
        2.40, 4.30,
    )
    # 45-deg self-supporting upright ceiling transition from acrylic_pocket top (60.09 @ Y=2.40) up to oled_cav top (61.89 @ Y=4.20)
    ap_z1 = glass_cz + 0.5 * (cfg.oled_acrylic_h + 0.50)   # 60.09
    oc_z1 = cfg.oled_cz + 0.5 * (cfg.oled_mod_h + 1.00)    # 61.89
    with BuildPart() as p_ap_bevel:
        with BuildSketch(Plane.YZ.offset(cfg.oled_cx - 0.5 * (cfg.oled_acrylic_w + 0.50) + 1.8)):
            with BuildLine():
                Polyline([
                    (2.40, ap_z1 - 0.15),
                    (4.30, ap_z1 - 0.15),
                    (4.30, oc_z1),
                    (4.20, oc_z1),
                    (2.40, ap_z1),
                    (2.40, ap_z1 - 0.15),
                ])
            make_face()
        extrude(amount=(cfg.oled_acrylic_w + 0.50) - 3.6)
    front = front - crt_hood - crt_aperture - acrylic_pocket - p_ap_bevel.part

    # 3. Main interior LCD, Carrier PCB & lower chin cavities (open to front_depth = 17.40 for PCBA+LCD drop-in!)
    oled_cav = _front_prism(
        cfg.oled_mod_cx, cfg.oled_cz, cfg.oled_mod_w + 1.00, cfg.oled_mod_h + 1.00, 1.0,
        4.10, cfg.front_depth + 0.2,
    )
    # Precision Carrier PCB pocket (Y = 11.45 .. 17.60): locates 54x56mm PCB cleanly in X (±27.25) & Z (5.75..62.15)!
    pcb_cav = _front_prism(
        0.0, 0.5 * (5.75 + 62.15), cfg.pcb_w + 0.50, 62.15 - 5.75, 1.8,
        cfg.pcb_front_y - 0.15, cfg.front_depth + 0.2,
    )
    lower_cav = _front_prism(
        0.0, 14.50, cfg.pcb_w + 0.40, 16.00, 1.2,
        4.10, cfg.front_depth + 0.2,
    )
    front = front - oled_cav - pcb_cav - lower_cav

    # 3b. Clearance pockets in `mac_front` lower-rear corners (Y = 13.10 .. 17.60) for `mac_back`'s forward MH1/MH2 sleeves!
    #     R = 3.35 mm around (±24.50, 8.50) -> 0.20 mm radial clearance around mac_back R=3.15 sleeve, 5.15 mm solid plinth below!
    for mx in cfg.mh_xs:
        sleeve_clear = _teardrop_y(mx, cfg.mh_z, 3.35, cfg.pcb_back_y - 0.10, cfg.front_depth + 0.25)
        front = front - sleeve_clear

    # 4. Iconic Macintosh front chin details:
    badge_cut = _front_prism(cfg.badge_x, cfg.badge_z, cfg.badge_w, cfg.badge_h, 0.5, -0.1, 0.65)
    front = front - badge_cut

    chin_line = Box(cfg.body_w - 6.0, 0.55, 0.55, align=(Align.CENTER, Align.CENTER, Align.CENTER)).translate(
        (cfg.body_cx, 0.20, 23.60)
    )
    front = front - chin_line

    # Right chin: SW1 Kailh Choc V1 Floppy-Slot button aperture + internal 5.0mm switch pocket
    floppy_well = _front_prism(
        cfg.sw1_x, cfg.sw1_z, cfg.floppy_cap_w + 0.80, cfg.floppy_cap_h + 0.80, 1.0,
        -0.1, cfg.pcb_front_y - 4.90,
    )
    choc_pocket = _front_prism(
        cfg.sw1_x, cfg.sw1_z, 15.20, 15.20, 0.8,
        cfg.pcb_front_y - 5.15, cfg.front_depth + 0.2,
    )
    front = front - floppy_well - choc_pocket

    # 4b. Left chin: FLOOR-FUSED SOLID INTEGRAL PRISMATIC BUTTON GUIDE BLOCK (Y = 1.00 .. 8.80, Z = 4.40 .. 21.70)!
    #     Starts at Y = 1.00 (cleanly behind 0.85 mm front bottom chamfer -> ZERO front bulge & ZERO 90-deg overhang!)
    #     Fused solidly down to Z = 4.40 -> ZERO bottom overhang when printing upright!
    #     Leaves >= 1.22 mm walls around every pocket & 2.04 mm K2-K3 septum while leaving LED4/5/6 wide open!
    guide_y1 = cfg.pcb_front_y - 2.80   # 8.80 mm (0.75 mm clear of C26638 switches at Y = 9.55 mm!)
    guide_block = Box(14.40, guide_y1 - 1.00, 21.70 - cfg.body_z0, align=(Align.CENTER, Align.MIN, Align.MIN)).translate(
        (-8.00, 1.00, cfg.body_z0)
    )
    front = front + guide_block

    # Carve 3 two-stage 45-deg-stepped prismatic linear-bearing button chutes (0.18 mm/side; 45-deg ramps self-supporting upright!)
    for (bx, bz), bw, bh in (
        (cfg.sw2_xz, cfg.k23_w, cfg.k23_h),
        (cfg.sw3_xz, cfg.k23_w, cfg.k23_h),
        (cfg.sw4_xz, cfg.k4_w, cfg.k4_h),
    ):
        sw_chute = bw + 2.0 * cfg.btn_clear
        sh_chute = bh + 2.0 * cfg.btn_clear
        sh_rear = bh + 1.20 + 2.0 * cfg.btn_clear
        chute_front = _front_prism(bx, bz, sw_chute, sh_chute, 0.88, -0.10, 4.62)
        chute_ramp = _loft_xz(
            bx, bz, sw_chute, sh_chute, 0.88, 4.60,
            bx, bz, sw_chute, sh_rear, 0.88, 5.20,
        )
        chute_rear = _front_prism(bx, bz, sw_chute, sh_rear, 0.88, 5.18, guide_y1 + 0.15)
        front = front - chute_front - chute_ramp - chute_rear

    # 4c. 50/50 Split USB-C Left Bay + 100% UNBROKEN Right-Flank SW_PWR & Keyed RSW1 inside `mac_front`!
    front = front - _build_usbc_cutout(cfg) - _build_power_cutout(cfg) - _build_reset_cutout(cfg)

    # 5. Bottom MH1/MH2 M2 Self-Tapping Bosses (X = ±24.50, Z = 8.50, Y = 2.10 .. 11.50):
    #    Floor-fused pedestal down to Z = 4.40 (ZERO overhang upright!) + 45-deg teardrop Ø1.70mm pilot bore!
    #    M2x6mm KM countersunk/pan screw passes through mac_back flange & Carrier PCB and threads 2.40..2.50mm (6+ threads)!
    for mx in cfg.mh_xs:
        boss_len = (cfg.pcb_front_y - 0.10) - 2.10  # 9.40 mm (Y = 2.10 .. 11.50)
        boss = _teardrop_y(mx, cfg.mh_z, 2.65, 2.10, cfg.pcb_front_y - 0.10)
        gusset = Box(5.30, boss_len, cfg.mh_z - cfg.body_z0, align=(Align.CENTER, Align.MIN, Align.MIN)).translate(
            (mx, 2.10, cfg.body_z0)
        )
        bore = _teardrop_y(mx, cfg.mh_z, 0.85, 3.80, cfg.pcb_front_y + 0.10)
        front = front + boss + gusset - bore

    # 6. NEW Upper MH3/MH4 Roof-Fused Brass Standoff Bosses (X = -24.80 / +21.80, Z = 64.45, Y = 2.00 .. 17.38):
    #    Holds glued M2 x 12 x Φ3.0 mm round brass standoff flush at Y = 17.38 inside Φ3.25 mm teardrop blind socket (Y=5.20..17.38)!
    #    Flat bottom at Z = 62.15 (0.15mm clear of Carrier PCB, 0.26mm above oled_cav) -> 0.675mm bottom wall, 0.975mm side walls, 1.34mm roof!
    for mx in cfg.mh_top_xs:
        so_boss = Box(5.20, front_y1 - 2.00, cfg.body_z1 - 62.15, align=(Align.CENTER, Align.MIN, Align.MIN)).translate(
            (mx, 2.00, 62.15)
        )
        so_socket = _teardrop_y(mx, cfg.mh_top_z, cfg.standoff_hole_dia / 2.0, 5.20, front_y1 + 0.25)
        front = front + so_boss - so_socket

    # 7. Self-Supporting Stepped Perimeter Alignment Tongues at Y = 17.40 mm (1.00 mm thick, protruding to Y = 18.70 mm):
    #    Vertical tongues include 45-deg bottom lead-in bevels (0-support upright!); cleanly avoid USB-C, MH3/MH4, SW_PWR & RSW1!
    t_y0 = cfg.front_depth - 0.20   # 17.20
    t_y1 = cfg.front_depth + 1.30   # 18.70
    t_len = t_y1 - t_y0
    tongue_top = Box(35.00, t_len, 1.00, align=(Align.MIN, Align.MIN, Align.MIN)).translate((-19.00, t_y0, cfg.body_z1 - 2.20))
    tongue_left_lo = _vertical_tongue(-36.00, -35.00, t_y0, t_y1, 12.00, 31.00)
    tongue_left_hi = _vertical_tongue(-36.00, -35.00, t_y0, t_y1, 51.00, 60.00)
    tongue_right_lo = _vertical_tongue(29.40, 30.40, t_y0, t_y1, 12.00, 21.00)
    tongue_right_mid = _vertical_tongue(29.40, 30.40, t_y0, t_y1, 34.00, 52.00)
    front = front + tongue_top + tongue_left_lo + tongue_left_hi + tongue_right_lo + tongue_right_mid

    return front


def build_mac_back(cfg: MacDongleConfig):
    """Multi-Pose Macintosh 128K Rear CRT Housing (Y = 17.42 .. 35.80 mm, UPRIGHT Z=0 print!).

    Features:
      - Matching 45-deg self-supporting chamfered plinth waist (Z=0..2.20 foot -> Z=2.20..4.60 loft!)
      - 50/50 split USB-C open U-notch at Y=17.42..21.50 (ZERO thin seam bridge!)
      - Matching 5 perimeter rabbet alignment grooves (0.20 mm clearance, 1.00 mm outer rim!)
      - 4-corner M2 x 6 mm KM countersunk deep-countersunk teardrop access tunnels (Ø4.40 mm teardrop -> ZERO top-arch sag!):
          * Bottom MH1/MH2 forward clamping sleeves (Y = 13.30..32.05, y_seat = 15.10, 90-deg KM cone!)
          * Upper  MH3/MH4 roof-fused clamping tunnels (Y = 17.42..32.10, y_seat = 19.60, 90-deg KM cone -> 9.5 metal threads into brass!)
      - 4 rear hidden Φ6x2 mm N52 magnets in 45-deg teardrop-crowned blind pockets + 2 bottom plinth magnets
      - Dedicated 1.20 mm slide-in anti-puncture battery shield rails (shield_y0 = 20.80) + 704050 LiPo bay!
    """
    seam_y = cfg.front_depth + 0.02     # 17.42 mm
    pcb_back_y = cfg.pcb_back_y         # 13.20 mm
    wall = 2.20
    inner_x0 = cfg.body_x0 + wall       # -35.00 mm
    inner_x1 = cfg.body_x1 - wall       # +29.40 mm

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

    # 1b. Matching 45-deg Self-Supporting Chamfered Plinth Waist (Z = 0.00 .. 4.40 mm loft + 0.20 mm vertical weld -> 0.00 mm^2 overhang!)
    px0_f, px1_f = cfg.body_x0 + cfg.plinth_inset, cfg.body_x1 - cfg.plinth_inset   # [-34.60, +29.00]
    px0_t, px1_t = cfg.body_x0 + 1.60, cfg.body_x1 - 1.60                           # [-35.60, +30.00]
    py1_f = cfg.bot_rear_depth - cfg.plinth_rear_inset                              # 30.20 mm
    py1_t = cfg.bot_rear_depth                                                      # 32.20 mm (47.7 deg loft @ Z=4.40!)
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

    # 2. Matching 2-facet interior cavity (constant 2.20 mm wall thickness)
    with BuildPart() as p_cav:
        with BuildSketch(Plane.YZ):
            with BuildLine():
                Polyline([
                    (cfg.front_depth - 0.2, cfg.body_z0 + wall),
                    (cfg.bot_rear_depth - wall, cfg.body_z0 + wall),
                    (cfg.mid_depth - wall, cfg.pivot_z),
                    (cfg.top_rear_depth - wall, cfg.body_z1 - wall),
                    (cfg.front_depth - 0.2, cfg.body_z1 - wall),
                    (cfg.front_depth - 0.2, cfg.body_z0 + wall),
                ])
            make_face()
        extrude(amount=(cfg.body_w - 2 * wall) / 2.0, both=True)
    back = back - p_cav.part.translate((cfg.body_cx, 0.0, 0.0))

    # 2b. Matching 5 Stepped Perimeter Rabbet Grooves (0.20 mm clearance around mac_front tongues, 1.00 mm outer rim!)
    g_y0 = cfg.front_depth - 0.10       # 17.30
    g_y1 = cfg.front_depth + 1.50       # 18.90 (clears battery shield front rail @ 19.25 by 0.35 mm!)
    g_len = g_y1 - g_y0
    groove_top = Box(35.40, g_len, 1.40, align=(Align.MIN, Align.MIN, Align.MIN)).translate((-19.20, g_y0, cfg.body_z1 - 2.40))
    groove_left_lo = Box(1.40, g_len, 21.00, align=(Align.MIN, Align.MIN, Align.MIN)).translate((-36.20, g_y0, 10.20))
    groove_left_hi = Box(1.40, g_len, 11.00, align=(Align.MIN, Align.MIN, Align.MIN)).translate((-36.20, g_y0, 49.20))
    groove_right_lo = Box(1.40, g_len, 11.00, align=(Align.MIN, Align.MIN, Align.MIN)).translate((29.20, g_y0, 10.20))
    groove_right_mid = Box(1.40, g_len, 20.00, align=(Align.MIN, Align.MIN, Align.MIN)).translate((29.20, g_y0, 32.20))
    back = back - groove_top - groove_left_lo - groove_left_hi - groove_right_lo - groove_right_mid

    # 3. Iconic Top Carrying Handle Recess (1.0 mm deep -> leaves rock-solid 1.20 mm sealed roof above battery PCM!)
    handle_y = 0.5 * (cfg.front_depth + cfg.top_rear_depth) + 0.50   # 25.30 mm (Y in [22.40, 28.20])
    handle_cut = Box(24.0, 5.8, 1.0, align=(Align.CENTER, Align.CENTER, Align.MAX)).translate(
        (cfg.body_cx, handle_y, cfg.body_z1 + 0.1)
    )
    back = back - handle_cut

    # 4. Iconic Horizontal Side Cooling Louvers on upper CRT shoulders (0.90 mm deep -> 1.30 mm solid inner wall!)
    louver_y = 25.80
    for side_x, sign in ((cfg.body_x0, 1.0), (cfg.body_x1, -1.0)):
        for i in range(5):
            lz = 50.2 + i * 2.4
            louver = Box(1.20, 6.4, 1.05, align=(Align.CENTER, Align.CENTER, Align.CENTER)).translate(
                (side_x + sign * 0.30, louver_y, lz)
            )
            back = back - louver

    # 5. Shared 50/50 Split Left-Flank USB-C Bay (open U-notch Y = 17.42 .. 21.50 -> ZERO thin seam wall!)
    back = back - _build_usbc_cutout(cfg)

    # 6. Dedicated Anti-Puncture Battery Compartment: sturdy 1.40 mm vertical slide-in retention rails (shield_y0 = 20.80)
    for rx, z_spans in (
        (inner_x0 + 1.40, ((22.0, 31.5), (50.5, 58.0))),  # Left rail splits around USB-C bay & stops below MH3!
        (inner_x1 - 1.40, ((22.0, 58.0),)),               # Right rail full height (SW_PWR & RSW1 now in mac_front!)
    ):
        for z0_r, z1_r in z_spans:
            rail_h = z1_r - z0_r
            rail_cz = 0.5 * (z0_r + z1_r)
            rail_f = Box(2.8, 1.40, rail_h, align=(Align.CENTER, Align.MIN, Align.CENTER)).translate(
                (rx, cfg.shield_y0 - 1.55, rail_cz)
            )
            rail_b = Box(2.8, 1.40, rail_h, align=(Align.CENTER, Align.MIN, Align.CENTER)).translate(
                (rx, cfg.shield_y0 + cfg.shield_thick + 0.15, rail_cz)
            )
            back = back + rail_f + rail_b

    # 7. Rear 8-pin J_EXP hatch (sealed completely solid by default)
    if cfg.expose_jexp_hatch:
        exp_cut = _front_prism(cfg.jexp_x, cfg.jexp_z, cfg.jexp_w, cfg.jexp_h, 1.0, cfg.front_depth + 4.0, cfg.mid_depth + 1.0)
        back = back - exp_cut

    # 8. Two hidden Φ6x2 mm magnet drop-in wells inside plinth — open straight UP into interior floor (0 print pause!)
    well_h = (cfg.body_z0 + wall + 0.25) - cfg.magnet_skin
    for mx in cfg.magnet_xs:
        mag_cav = Cylinder(cfg.magnet_dia / 2.0, well_h, align=(Align.CENTER, Align.CENTER, Align.MIN)).translate(
            (mx, cfg.magnet_y, cfg.magnet_skin)
        )
        back = back - mag_cav

    # 8b. Four hidden Φ6x2 mm rear magnets in outer side columns (X=-29.30 / +23.70) w/ 45-deg FDM TEARDROP crowns!
    #     Eliminates top-arch collapse in horizontal blind magnet sockets when mac_back prints upright!
    dy_back = cfg.top_rear_depth - cfg.mid_depth
    dz_back = cfg.body_z1 - cfg.pivot_z
    l_back = math.hypot(dy_back, dz_back)
    ty, tz = dy_back / l_back, dz_back / l_back
    ny, nz = dz_back / l_back, -dy_back / l_back
    # Rotate local +Z -> inward normal (-ny, -nz); local +Y -> (+ty, +tz) pointing UP along sloped rear wall!
    inward_rot_x = 90.0 + math.degrees(math.atan2(nz, ny))
    for mx in cfg.rear_mag_xs:
        for s in cfg.rear_mag_s:
            py = cfg.mid_depth + s * ty
            pz = cfg.pivot_z + s * tz
            boss_pos = (mx, py - 0.80 * ny, pz - 0.80 * nz)
            boss = _teardrop_z(cfg.magnet_dia / 2.0 + 1.125, 2.75).rotate(Axis.X, inward_rot_x).translate(boss_pos)
            sock_pos = (mx, py - cfg.rear_mag_skin * ny, pz - cfg.rear_mag_skin * nz)
            sock = _teardrop_z(cfg.magnet_dia / 2.0, 3.15).rotate(Axis.X, inward_rot_x).translate(sock_pos)
            back = back + boss - sock

    # 9. Bottom MH1/MH2 Forward-Clamping M2 x 6 mm KM Countersunk Teardrop Tunnels (X = ±24.50, Z = 8.50):
    #    - Extends forward to pcb_back_y + 0.10 = 13.30 mm to clamp Carrier PCB cleanly against mac_front boss!
    #    - y_seat_bot = 15.10 mm (1.80 mm clamping flange w/ 0.80 mm 90-deg KM cone 14.30..15.10 + Ø4.40 teardrop tunnel!)
    #    - Floor pedestal spans strictly inside mac_back (Y >= seam_y = 17.42); forward sleeve (13.30..17.42) rides
    #      inside mac_front's R=3.35 clearance pocket with 0.20 mm radial gap!
    y_seat_bot = 15.10                  # M2x6 KM/pan threads 2.40..2.50mm (6+ full threads!) into mac_front pilot!
    tube_y1_bot = cfg.bot_rear_depth - 0.15  # 32.05 mm
    for mx in cfg.mh_xs:
        boss = _teardrop_y(mx, cfg.mh_z, 3.15, pcb_back_y + 0.10, tube_y1_bot)
        pedestal = Box(6.30, tube_y1_bot - seam_y, cfg.mh_z - cfg.body_z0, align=(Align.CENTER, Align.MIN, Align.MIN)).translate(
            (mx, seam_y, cfg.body_z0)
        )
        bore = _teardrop_y(mx, cfg.mh_z, 1.15, pcb_back_y - 0.20, y_seat_bot - 0.70)
        # Exact 90-deg KM countersink cone (Y = 14.30 .. 15.15, flaring r = 1.15 -> 2.00 mm)
        km_cone = Cone(1.15, 2.05, 0.90, align=(Align.CENTER, Align.CENTER, Align.MIN)).rotate(Axis.X, -90).translate(
            (mx, y_seat_bot - 0.85, cfg.mh_z)
        )
        csk = _teardrop_y(mx, cfg.mh_z, 2.20, y_seat_bot, cfg.bot_rear_depth + 5.0)
        back = back + boss + pedestal - bore - km_cone - csk

    # 10. Upper MH3/MH4 Roof-Fused M2 x 6 mm KM Countersunk Teardrop Tunnels (X = -24.80 / +21.80, Z = 64.45):
    #     - Mates directly onto glued M2 x 12 x Φ3.0 mm brass standoff flush at Y = 17.38!
    #     - y_seat_top = 19.60 mm (2.18 mm flange w/ 0.90 mm 90-deg KM cone 18.70..19.60 + Ø4.40 teardrop tunnel!)
    #     - M2 x 6 mm KM countersunk (and pan-head) engages 3.78 mm (~9.5 full metal threads!) into solid brass!
    #     - Roof wall above Ø4.40 teardrop crown (66.77..67.50) = 0.73 mm; radial walls = 0.90 mm; 0.95 mm above battery shield!
    y_seat_top = 19.60
    tube_y1_top = cfg.top_rear_depth - 0.10  # 32.10 mm
    for mx in cfg.mh_top_xs:
        # Chamfered roof-fused beam from seam_y (17.42) to rear wall (32.10), Z in [61.35, body_z1] (ZERO round sagging underside!)
        tube_box = Box(6.20, tube_y1_top - seam_y, cfg.body_z1 - 61.35, align=(Align.CENTER, Align.MIN, Align.MIN)).translate(
            (mx, seam_y, 61.35)
        )
        # 45-deg lower side bevels on the roof-fused beam so underside prints crisp and sleek!
        bot_edges = tube_box.edges().filter_by(lambda e: abs(e.center().Z - 61.35) < 0.05 and abs(e.center().X - mx) > 2.5)
        tube_box = chamfer(bot_edges, length=1.10)
        bore_top = _teardrop_y(mx, cfg.mh_top_z, 1.15, seam_y - 0.30, y_seat_top - 0.80)
        km_cone_top = Cone(1.15, 2.10, 0.95, align=(Align.CENTER, Align.CENTER, Align.MIN)).rotate(Axis.X, -90).translate(
            (mx, y_seat_top - 0.90, cfg.mh_top_z)
        )
        csk_top = _teardrop_y(mx, cfg.mh_top_z, 2.20, y_seat_top, cfg.top_rear_depth + 5.0)
        back = back + tube_box - bore_top - km_cone_top - csk_top

    return back


def build_battery_shield(cfg: MacDongleConfig):
    """Dedicated 1.20 mm Solid Anti-Puncture PETG Battery Isolation Bulkhead (`mac_battery_shield`).

    Prints 100% flat on the build plate (mirror-smooth face against 704050 LiPo pouch).
    Local X = 0 corresponds to World X = cfg.body_cx (-2.80 mm).
    Height spans Z = 7.20 .. 60.40 mm (protects 100% of battery cell & clears upper M2 beams Z >= 61.35!).
    """
    inner_w = cfg.body_w - 2.0 * 2.20   # 64.40 mm
    sw_upper = inner_w - 1.00           # 63.40 mm (World X in [-34.50, +28.90])
    top_z = 60.40                       # 0.95 mm clear below upper MH3/MH4 beams (Z_min = 61.35), 2.80mm above battery cell!
    plate_upper = Box(sw_upper, top_z - 12.0, cfg.shield_thick, align=(Align.CENTER, Align.MIN, Align.MIN)).translate(
        (0.0, 12.0, 0.0)
    )
    # Lower tongue centered on X_world = 0 (local X = -cfg.body_cx = +2.80) between R3.15 bottom M2 tunnels (±21.35)
    plate_lower = Box(41.40, 5.2, cfg.shield_thick, align=(Align.CENTER, Align.MIN, Align.MIN)).translate(
        (-cfg.body_cx, 7.2, 0.0)
    )
    plate = plate_upper + plate_lower
    # Upper-right JST cable notch aligned with World X=+17.5 (local X = 17.5 - body_cx) above CN1!
    cable_notch = Box(7.6, 5.0, cfg.shield_thick + 0.4, align=(Align.CENTER, Align.CENTER, Align.MIN)).translate(
        (17.5 - cfg.body_cx, 58.6, -0.2)
    )
    # Left-edge USB-C cable-bay relief (reaches World X=-25.70 clear of USB-C plug & wider left wall)
    usbc_relief_w = (cfg.u1_x0 + 0.90) - (cfg.body_cx - sw_upper / 2.0) + 0.30
    usbc_relief = Box(usbc_relief_w, 16.0, cfg.shield_thick + 0.4, align=(Align.MIN, Align.CENTER, Align.MIN)).translate(
        (-sw_upper / 2.0 - 0.3, cfg.usbc_z, -0.2)
    )
    return plate - cable_notch - usbc_relief


def build_floppy_choc_keycap(cfg: MacDongleConfig):
    """Sculpted Thick Macintosh 3.5" Floppy Drive Slot Keycap for Kailh Choc V1!
    4.00 mm thick cap sitting +3.00 mm proud (Y = -3.00 .. +1.00) -> at FULL +2.80 mm Choc V1 bottom-out travel,
    cap front face stops at Y = -0.20 mm (+0.20 mm proud — NEVER sinks inside the shell!).
    Preserves exact 3.80 mm pure Choc V1 dual-bar engagement legs + rigid 1.50 mm root bridge!"""
    cap_t = cfg.floppy_cap_thick        # 4.00 mm
    cap = Box(cfg.floppy_cap_w, cfg.floppy_cap_h, cap_t, align=(Align.CENTER, Align.CENTER, Align.MIN))
    bot_edges = cap.edges().filter_by(lambda e: abs(e.center().Z) < 0.05)
    cap = chamfer(bot_edges, length=0.45)
    slot = Box(12.2, 1.25, 0.85, align=(Align.CENTER, Align.CENTER, Align.MIN)).translate((-0.4, 0.0, -0.05))
    notch = Box(2.6, 2.6, 0.85, align=(Align.CENTER, Align.CENTER, Align.MIN)).translate((4.4, 0.0, -0.05))
    stem_z0 = cap_t - 0.10              # 3.90 mm (fuses 0.10 mm into 4.00 mm cap)
    # At rest (Y = -floppy_cap_proud = -3.00): Y_tip = -3.00 + 3.90 + stem_len = pcb_front_y - 5.40 (= 6.20 mm, 0.40 mm before Choc!)
    stem_len = (cfg.pcb_front_y - 5.40) - (stem_z0 - cfg.floppy_cap_proud)  # 5.30 mm!
    bridge_h = max(0.0, stem_len - 3.80)                                    # 1.50 mm rigid root bridge above 3.80 mm Choc legs!
    stem_l = Box(1.15, 2.95, stem_len, align=(Align.CENTER, Align.CENTER, Align.MIN)).translate((-2.85, 0.0, stem_z0))
    stem_r = Box(1.15, 2.95, stem_len, align=(Align.CENTER, Align.CENTER, Align.MIN)).translate((2.85, 0.0, stem_z0))
    res = cap - slot - notch + stem_l + stem_r
    if bridge_h > 0.40:
        bridge = Box(8.20, 3.80, bridge_h, align=(Align.CENTER, Align.CENTER, Align.MIN)).translate((0.0, 0.0, stem_z0))
        res = res + bridge
    return res


def build_chin_pill(w: float, h: float, cfg: MacDongleConfig | None = None):
    """Deep-Guided Anti-Misalignment Chin Pill Button (`mac_chin_k23` / `mac_chin_k4`, +1.00 mm proud, 0-support flat print!).

    Print frame (Z_local=0 is outer fingertip face on PEI bed; mounts at Y = -chin_btn_proud = -1.00, rot=(-90, 0, 0) -> Y_w = Z_l - 1.00):
      - Z_l = 0.00 .. 5.75: Continuous prismatic guide barrel (w x h, R=0.72) riding in 4.60 mm front chute (0.18 mm/side!)
      - Z_l = 5.75 .. 6.35: Exact 45-deg self-supporting Z-flange ramp (Y_w = 4.75..5.35 -> 0.15 mm gap to shell 45-deg ramp!)
      - Z_l = 6.33 .. 7.95: Guided captive rear flange (w x (h + 1.20), 1.62 mm thick) riding inside rear chamber
      - Z_l = 7.90 .. total_len: Stubby rigid 3.60 x 2.80 mm flat anvil foot (Y_tip = 9.25 mm -> 0.30 mm rest gap before C26638!).
    """
    cfg = cfg or MacDongleConfig()
    proud = cfg.chin_btn_proud          # 1.00 mm
    # Y_w = Z_l - proud; SW2/3/4 front dome face at pcb_front_y - 2.05 (= 9.55 mm); 0.30 mm rest gap -> Y_tip = pcb_front_y - 2.35 (9.25)
    total_len = (cfg.pcb_front_y - 2.35) + proud   # 10.25 mm at pcb_front_y = 11.60, proud = 1.00
    z_ramp0 = 4.75 + proud                         # 5.75 mm (Y_w = 4.75)
    z_ramp1 = z_ramp0 + 0.60                       # 6.35 mm (Y_w = 5.35)
    z_flange1 = z_ramp1 + 1.60                     # 7.95 mm (Y_w = 6.95)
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
            RectangleRounded(w, h + 1.20, r_cap)
        loft()

    with BuildPart() as p_flange:
        with BuildSketch(Plane.XY.offset(z_ramp1 - 0.02)):
            RectangleRounded(w, h + 1.20, r_cap)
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
    """Tight Captive Drop-In-From-Inside ALPS SSSS811101 Thumb Power Slider (0-support flat side print!).

    Drops straight in from INSIDE `mac_front` (100% unbroken slot & raceway BEFORE inserting Carrier PCB!):
      - Mount transform: rotate (+90, 0, 0) around X, translate (body_x1, sw_pwr_track_y + 1.50, sw_pwr_z)
        so X_w = body_x1 + X_l, Y_w = (sw_pwr_track_y + 1.50) - Z_l (= 15.70 - Z_l), Z_w = sw_pwr_z + Y_l.
      - Ribbed thumb paddle (3.80 Z x 3.00 Y mm -> Y_w in [12.70, 15.70], passes cleanly through 3.36 x 5.70 mm unbroken slot!)
      - Captive internal T-flange (8.20 Z x 3.60 Y x 0.85 X mm -> Y_w in [12.10, 15.70], rides in 3.88 mm raceway: ONLY 0.28 mm Y-play!)
      - Widened 2.35 mm Y-thick ALPS fork (Y_w in [13.35, 15.70] -> 0.15 mm clear of Carrier PCB) with 1.65 mm U-slot & 45-deg lead-in!
      - Twin 45-deg-supported PCB-edge hard-stop pads (X_w = +27.20, Y_w in [12.10, 13.10]): stops solidly on rigid FR-4 PCB edge at -0.20 mm!
    """
    fork_tip_x = 26.35 - cfg.body_x1       # World X = +26.35 (0.40 mm clear of ALPS body @ +25.95!)
    flange_in_x = 28.05 - cfg.body_x1      # World X = +28.05 (0.60 mm clear of ALPS nub tip @ +27.45!)
    flange_out_x = 28.90 - cfg.body_x1     # World X = +28.90 (0.10 mm clear of mac_front inner guide wall @ +29.00!)
    stop_tip_x = 27.20 - cfg.body_x1       # World X = +27.20 (0.20 mm clear of Carrier PCB edge @ +27.00!)

    # 1. Unified ribbed thumb paddle + guided sliding neck (X_l in [-2.75, +1.25], 3.80 Z x 3.00 Y mm)
    paddle = Box(1.25 - (flange_out_x - 0.05), 3.80, 3.00, align=(Align.MIN, Align.CENTER, Align.MIN)).translate(
        (flange_out_x - 0.05, 0.0, 0.0)
    )
    # 2 crisp tactile thumb-grip grooves leaving robust 0.90 mm outer ridges & 1.00 mm center ridge (zero <0.60 mm features!)
    for gy in (-0.75, 0.75):
        groove = Box(0.50, 0.50, 3.20, align=(Align.MAX, Align.CENTER, Align.MIN)).translate((1.32, gy, -0.10))
        paddle = paddle - groove

    # 2. Captive internal T-retention flange (X_l in [-3.55, -2.70], 8.20 Z x 3.60 Y mm -> Y_w in [12.10, 15.70])
    flange = Box(flange_out_x - flange_in_x, 8.20, 3.60, align=(Align.MIN, Align.CENTER, Align.MIN)).translate(
        (flange_in_x, 0.0, 0.0)
    )

    # 3. Widened rigid ALPS switch-nub fork (2.15 mm thick in Y -> Y_w in [13.35, 15.50], clears PCB 13.20 by 0.15 mm!)
    fork = Box((flange_in_x + 0.05) - fork_tip_x, 3.80, 2.15, align=(Align.MIN, Align.CENTER, Align.MIN)).translate(
        (fork_tip_x, 0.0, 0.0)
    )
    # Precision 1.65 mm U-notch (0.075 mm/side fit on 1.50 mm ALPS nub, 0.60 mm axial clearance to nub tip!)
    notch = Box(flange_in_x - (fork_tip_x - 0.10), 1.65, 2.35, align=(Align.MIN, Align.CENTER, Align.MIN)).translate(
        (fork_tip_x - 0.10, 0.0, -0.10)
    )
    # 0.35 mm 45-deg self-centering lead-in chamfers on fork mouth
    with BuildPart() as p_lead:
        with BuildSketch(Plane.XY.offset(-0.10)):
            with BuildLine():
                Polyline([
                    (fork_tip_x - 0.10, -1.20),
                    (fork_tip_x + 0.38, -0.825),
                    (fork_tip_x + 0.38, +0.825),
                    (fork_tip_x - 0.10, +1.20),
                    (fork_tip_x - 0.10, -1.20),
                ])
            make_face()
        extrude(amount=2.35)
    res = paddle + flange + fork - notch - p_lead.part

    # 4. Twin 45-deg self-supporting PCB-edge inward-push hard-stop pads (Y_l in ±[2.30, 4.10], Y_w in [12.10, 13.10]):
    #    Supported by exact 45-deg ramp from Z_l = 1.75 .. 2.60 (0.85 mm X step over 0.85 mm Z rise -> ZERO overhang!)
    for sy in (-1.0, +1.0):
        y0_s, y1_s = (2.30, 4.10) if sy > 0 else (-4.10, -2.30)
        with BuildPart() as p_stop:
            with BuildSketch(Plane.XZ.offset(-y0_s)):
                with BuildLine():
                    Polyline([
                        (flange_in_x + 0.05, 1.75),
                        (stop_tip_x, 2.60),
                        (stop_tip_x, 3.60),
                        (flange_in_x + 0.05, 3.60),
                        (flange_in_x + 0.05, 1.75),
                    ])
                make_face()
            extrude(amount=-(y1_s - y0_s))
        res = res + p_stop.part

    return res


def build_reset_pin(cfg: MacDongleConfig):
    """Non-Rotating Keyed Fingertip Reset Button with Wide Flat Anvil for RSW1 (0-support cap-down print!).

    Drops straight in from INSIDE `mac_front` (100% unbroken keyed bore & crater BEFORE inserting Carrier PCB!):
      - Mount transform: rotate (0, -90, 0) around Y, translate (body_x1 - 0.25, rsw1_bore_y, rsw1_z)
        so X_w = (body_x1 - 0.25) - Z_l, Y_w = rsw1_bore_y + Y_l, Z_w = rsw1_z + X_l.
      - Non-rotating 4.60(Z) x 3.80(Y) mm keyed rounded-rect shaft (0.18 mm/side fit inside unbroken mac_front bore!)
      - Sits 0.25 mm recessed below outer wall yet +0.55 mm proud of Φ7.0 mm finger crater floor
      - Exact 45-deg self-supporting flare -> 5.80(Z) x 5.00(Y) x 0.90 mm captive collar (stays 0.35 mm clear of PCB at full press!)
      - Wide rigid offset 3.20(Z) x 2.00(Y) mm flat anvil spanning Y_w in [pcb_back_y + 0.20, pcb_back_y + 2.20]!
    """
    x_outer_cap = cfg.body_x1 - 0.25       # +31.35 mm
    x_plunger_rest = 27.25                 # 0.25 mm air gap before RSW1 plunger (+27.00) -> zero pre-load!
    total_len = x_outer_cap - x_plunger_rest  # 4.10 mm

    # 1. Keyed rounded-rect fingertip barrel (X_l = 4.60 -> Z_w, Y_l = 3.80 -> Y_w, Z_l = 0.00 .. 1.95)
    with BuildPart() as p_barrel:
        with BuildSketch(Plane.XY):
            RectangleRounded(4.60, 3.80, 1.35)
        extrude(amount=1.97)
    barrel = p_barrel.part
    cap_edges = barrel.edges().filter_by(lambda e: abs(e.center().Z) < 0.05)
    barrel = chamfer(cap_edges, length=0.30)

    # 2. Exact 45-deg self-supporting keyed captive flare (Z_l = 1.95 .. 2.55)
    with BuildPart() as p_flare:
        with BuildSketch(Plane.XY.offset(1.95)):
            RectangleRounded(4.60, 3.80, 1.35)
        with BuildSketch(Plane.XY.offset(2.55)):
            RectangleRounded(5.80, 5.00, 1.60)
        loft()

    # 3. Reinforced 0.90 mm keyed captive collar (Z_l = 2.53 .. 3.45 -> X_w = 28.82 .. 27.90)
    with BuildPart() as p_collar:
        with BuildSketch(Plane.XY.offset(2.53)):
            RectangleRounded(5.80, 5.00, 1.60)
        extrude(amount=0.92)

    # 4. Wide rigid offset flat anvil (3.20 Z x 2.00 Y mm, Y_w in [pcb_back_y + 0.20, pcb_back_y + 2.20], Z_l = 3.40 .. 4.10)
    anvil_y_w = cfg.pcb_back_y + 1.20      # 14.40 mm -> Y_w in [13.40, 15.40] (0.20 mm clear of PCB back 13.20!)
    anvil_y_l = anvil_y_w - cfg.rsw1_bore_y  # +0.60 mm (Y_l in [-0.40, +1.60], strictly inside collar Y_l in [-2.50, +2.50]!)
    with BuildPart() as p_anvil:
        with BuildSketch(Plane.XY.offset(3.40)):
            with Locations((0.0, anvil_y_l)):
                RectangleRounded(3.20, 2.00, 0.50)
        extrude(amount=total_len - 3.40)

    return barrel + p_flare.part + p_collar.part + p_anvil.part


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

    # Sleek oval lightening window centered in deep arch belly (clears both magnet sockets by >=3.5mm!)
    with BuildPart() as p_slot:
        with BuildSketch(Plane.YZ):
            with Locations((25.5, -4.4)):
                RectangleRounded(9.6, 2.4, 1.10)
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

    # Blunt the razor-sharp front feather-edge tip (Y < 4.0mm) so wedge sticks cleanly to PEI with >=1.8mm tip thickness!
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

    # Four coaxial Φ6x2 mm flush press-fit magnet sockets on mating face A-B (local X = rear_mag_xs - body_cx = ±26.50)
    n_py = ny * uy + nz * uz
    n_pz = ny * vy + nz * vz
    sock_rot_x = math.degrees(math.atan2(-n_py, n_pz))
    for mx_w in cfg.rear_mag_xs:
        mx_local = mx_w - cfg.body_cx
        for s in cfg.rear_mag_s:
            wy = cfg.mid_depth + s * ty - 0.10 * ny
            wz = cfg.pivot_z + s * tz - 0.10 * nz
            py_p, pz_p = to_print(wy, wz)
            sock = Cylinder(cfg.magnet_dia / 2.0, cfg.magnet_depth + 0.15, align=(Align.CENTER, Align.CENTER, Align.MIN)).rotate(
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
      - GMT020-02-8P VER:1.21 2.0" ST7789V (62.0 x 37.1 x 4.0..6.0 mm)
      - 捷兴泰 13-pin ProMicro nRF52840 on standard 2.54 mm header with MID-MOUNT USB-C (Y = pcb_back_y + 2.60..5.80)
      - 704050 (1800 mAh: 40 x 50 x 7.4 mm incl. swell + 3.0 mm PCM) vertical LiPo battery
      - 2x M2 x 12 x Φ3.0 mm round brass standoffs seated inside upper MH3/MH4 blind sockets!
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

    # 2. REAL Goldenmorning GMT020-02-8P VER:1.21 2.0" ST7789V 320x240 4:3 IPS Module:
    lcd_pcb = _front_prism(cfg.oled_mod_cx, cfg.oled_cz, cfg.oled_mod_w, cfg.oled_mod_h, 0.8, 7.05, 8.25)
    lcd_front_pins = Box(1.80, 2.20, 20.0, align=(Align.CENTER, Align.MAX, Align.CENTER)).translate((24.90, 7.05, 43.20))
    lcd_hdr = Box(2.54, (cfg.pcb_front_y - 0.05) - 8.25, 20.4, align=(Align.CENTER, Align.MIN, Align.CENTER)).translate((24.90, 8.25, 43.20))
    lcd_rear_smd = Box(16.0, 2.00, 14.0, align=(Align.CENTER, Align.MIN, Align.CENTER)).translate((13.0, 8.25, cfg.oled_cz))
    lcd_rear_tails = Box(1.80, 2.50, 20.0, align=(Align.CENTER, Align.MIN, Align.CENTER)).translate((24.90, pcb_back_y + 0.05, 43.20))
    parts["ref_oled_pcb"] = lcd_pcb + lcd_front_pins + lcd_hdr + lcd_rear_smd + lcd_rear_tails

    parts["ref_oled_glass"] = _front_prism(cfg.oled_mod_cx, cfg.oled_cz, cfg.oled_bl_w, cfg.oled_bl_h, 0.4, 4.25, 7.05)
    parts["ref_oled_active"] = Box(40.80, 0.12, 30.60, align=(Align.CENTER, Align.MIN, Align.CENTER)).translate(
        (cfg.oled_cx, 4.18, cfg.oled_cz)
    )

    # 3. Internal acrylic lens (clean integer 44 x 34 x 1.5 mm, R2, Y = 2.45 .. 3.95, 0.30 mm clear of glass!)
    parts["ref_oled_acrylic"] = _front_prism(
        cfg.oled_cx, cfg.oled_cz + cfg.oled_glass_offset_z,
        cfg.oled_acrylic_w, cfg.oled_acrylic_h, 2.0,
        2.45, 2.45 + cfg.oled_acrylic_thick,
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
    domes_top = Box(29.8, 1.20, 1.50, align=(Align.CENTER, Align.MAX, Align.CENTER)).translate((u1_cx, cfg.pcb_front_y - 0.05, u1_cz + 7.62))
    domes_bot = Box(29.8, 1.20, 1.50, align=(Align.CENTER, Align.MAX, Align.CENTER)).translate((u1_cx, cfg.pcb_front_y - 0.05, u1_cz - 7.62))
    rear_tail_len = (pcb_back_y + 6.20) - u1_pcb_y1
    rear_pins_top = Box(29.8, rear_tail_len, 1.20, align=(Align.CENTER, Align.MIN, Align.CENTER)).translate((u1_cx, u1_pcb_y1, u1_cz + 7.62))
    rear_pins_bot = Box(29.8, rear_tail_len, 1.20, align=(Align.CENTER, Align.MIN, Align.CENTER)).translate((u1_cx, u1_pcb_y1, u1_cz - 7.62))
    parts["ref_u1_headers"] = hdr_top + hdr_bot + domes_top + domes_bot + rear_pins_top + rear_pins_bot

    parts["ref_u1_usbc"] = Box(7.50, 3.20, 9.00, align=(Align.MIN, Align.CENTER, Align.CENTER)).translate(
        (cfg.u1_x0 - 1.20, cfg.usbc_y, cfg.usbc_z)
    )
    parts["ref_usbc_plug_inserted"] = Box(22.0, 7.00, 12.20, align=(Align.MAX, Align.CENTER, Align.CENTER)).translate(
        (cfg.u1_x0 - 1.35, cfg.usbc_y, cfg.usbc_z)
    )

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

    # 7. VERTICAL 704050 (1800 mAh) BATTERY ENVELOPE (40 x 50 x 7.4 mm incl. swell + 3.0mm PCM!)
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
    cable_exit = Box(2.4, cable_len_y, 2.2, align=(Align.CENTER, Align.MIN, Align.CENTER)).translate((16.5, cable_y0, 58.60))
    cable_drop = Box(2.2, 2.2, 6.1, align=(Align.CENTER, Align.MIN, Align.MIN)).translate((16.5, cable_y0, 53.00))
    cn1_plug = Box(7.8, 1.85, 5.6, align=(Align.CENTER, Align.MIN, Align.CENTER)).translate((43.50 - 27.0, pcb_back_y + 0.05, 46.50 + 6.0))
    parts["ref_battery_pcm_cable"] = pcm + cable_exit + cable_drop + cn1_plug

    # 8. Two hidden Φ6x2 mm magnets inside plinth
    mags = None
    for mx in cfg.magnet_xs:
        m = Cylinder(3.0, 2.0, align=(Align.CENTER, Align.CENTER, Align.MIN)).translate((mx, cfg.magnet_y, cfg.magnet_skin + 0.05))
        mags = m if mags is None else (mags + m)
    parts["ref_magnets"] = mags

    # 8b. Four hidden Φ6x2 mm magnets inside mac_back rear side columns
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
            rm = Cylinder(3.0, 2.0, align=(Align.CENTER, Align.CENTER, Align.MIN)).rotate(
                Axis.X, inward_rot_x
            ).translate((mx, py, pz))
            rmags = rm if rmags is None else (rmags + rm)
    parts["ref_rear_magnets"] = rmags

    # 9. Two M2 x 12 x Φ3.0 mm Round Double-Female Brass Standoffs glued inside upper MH3/MH4 sockets (Y = 5.38 .. 17.38)!
    standoffs = None
    so_y0 = (cfg.front_depth - 0.02) - cfg.standoff_len   # 5.38 mm (0.18 mm glue gap from blind bottom 5.20!)
    for mx in cfg.mh_top_xs:
        outer_c = Cylinder(cfg.standoff_dia / 2.0, cfg.standoff_len, align=(Align.CENTER, Align.CENTER, Align.MIN)).rotate(
            Axis.X, -90
        ).translate((mx, so_y0, cfg.mh_top_z))
        inner_c = Cylinder(0.85, cfg.standoff_len + 0.2, align=(Align.CENTER, Align.CENTER, Align.MIN)).rotate(
            Axis.X, -90
        ).translate((mx, so_y0 - 0.1, cfg.mh_top_z))
        so = outer_c - inner_c
        standoffs = so if standoffs is None else (standoffs + so)
    parts["ref_standoffs"] = standoffs

    return parts
