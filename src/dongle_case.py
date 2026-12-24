"""Parametric build123d CAD generator for the Sofle-Dongle v1 Mini Apple Macintosh 128K
Translucent PETG Edition — Adapted for Real GMT020-02-8P (62.0 x 37.1 mm) Zero-Trim
+ Standard 2.54mm 8P Header + Integer 44x34x1.5mm Acrylic + Up-to-2000mAh Battery Bay!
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
    Cylinder,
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


def compute_wedge_frame(cfg: MacDongleConfig) -> dict[str, Any]:
    """Compute exact world-frame & print-frame transform for the sculpted hollow floating arch stand."""
    dy_back = cfg.top_rear_depth - cfg.mid_depth
    dz_back = cfg.body_z1 - cfg.pivot_z
    l_back = math.hypot(dy_back, dz_back)
    ty, tz = dy_back / l_back, dz_back / l_back       # Tangent UP along rear CRT plane
    ny, nz = dz_back / l_back, -dy_back / l_back      # Outward normal (+Y, +Z)

    ay, az = cfg.mid_depth + 0.05 * ny, cfg.pivot_z + 0.05 * nz
    by, bz = cfg.mid_depth + cfg.wedge_ab_len * ty + 0.05 * ny, cfg.pivot_z + cfg.wedge_ab_len * tz + 0.05 * nz

    # Exact coplanar heel C1-C2 for -30 deg reclined Desk Console (coplanar with plinth rear edge (plinth_y1, 0.0)):
    # -0.5 * Y + (sqrt(3)/2) * Z = -0.5 * plinth_y1  =>  Y = plinth_y1 + sqrt(3) * Z
    plinth_y1 = cfg.bot_rear_depth - 0.60
    c1z, c2z = 11.00, 14.00
    c1y = plinth_y1 + math.sqrt(3.0) * c1z
    c2y = plinth_y1 + math.sqrt(3.0) * c2z

    sy, sz = c2y - by, c2z - bz
    spine_len = math.hypot(sy, sz)
    uy, uz = sy / spine_len, sz / spine_len           # Unit vector along B -> C2 (+Y_print)
    vy, vz = -uz, uy                                  # Normal vector (Z_print <= 0)
    # Inverse rotation around X mapping print frame -> world frame:
    # print +Y -> (uy, uz) => rot_x = atan2(uz, uy) (negative ~ -64 deg!)
    mount_rot_x_deg = math.degrees(math.atan2(uz, uy))
    # Mode 2 macro-pad tilt: when B-C2 spine sits flat on Z=0, Mac tilts back by mount_rot_x_deg!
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


def build_mac_front(cfg: MacDongleConfig):
    """Macintosh 128K Front CRT Bezel Shell (Y = 0.0 .. 14.18 mm, zero-trim GMT020-02-8P 62.0 x 37.1 mm!)."""
    # 1. Main front shell block + subtle front perimeter chamfer
    front = _front_prism(cfg.body_cx, cfg.body_cz, cfg.body_w, cfg.body_h, cfg.outer_r, 0.0, cfg.front_depth - 0.02)
    front_edges = front.edges().filter_by(lambda e: abs(e.center().Y) < 0.05)
    front = chamfer(front_edges, length=cfg.front_chamfer)

    # Front half of iconic Macintosh recessed base pedestal (plinth, Z = 0.0 .. 4.4 mm)
    plinth_w = cfg.body_w - 2.0 * cfg.plinth_inset
    plinth_front = _front_prism(
        cfg.body_cx, cfg.body_z0 / 2.0, plinth_w, cfg.body_z0 + 0.4, 2.0,
        cfg.plinth_inset, cfg.front_depth - 0.02,
    )
    front = front + plinth_front

    # 2. Deep stepped CRT bezel hood centered on exact active 4:3 CRT screen (oled_cx=-0.54, oled_cz=42.84)
    glass_cz = cfg.oled_cz + cfg.oled_glass_offset_z
    crt_hood = _loft_xz(
        cfg.oled_cx, glass_cz, cfg.crt_hood_w, cfg.crt_hood_h, 3.2, -0.10,
        cfg.oled_cx, glass_cz, cfg.oled_win_w, cfg.oled_win_h, 1.5, cfg.crt_hood_depth,
    )
    crt_aperture = _front_prism(
        cfg.oled_cx, glass_cz, cfg.oled_win_w, cfg.oled_win_h, 1.4,
        cfg.crt_hood_depth - 0.1, cfg.pcb_front_y,
    )
    # Internal acrylic / 0.6mm PETG lens drop-in pocket (Y = 2.40 .. 4.30 merges seamlessly into oled_cav @ Y=4.10!
    # Eliminates both the 0.10mm floating diaphragm at Y=4.0..4.1 and thin front retaining lip!)
    acrylic_pocket = _front_prism(
        cfg.oled_cx, glass_cz, cfg.oled_acrylic_w + 0.50, cfg.oled_acrylic_h + 0.50, 2.2,
        2.40, 4.30,
    )
    front = front - crt_hood - crt_aperture - acrylic_pocket

    # 3. Main interior PCB & full 62.0 x 37.1 mm GMT020-02-8P LCD cavity (Y = 4.10 .. front_depth)
    oled_cav = _front_prism(
        cfg.oled_mod_cx, cfg.oled_cz, cfg.oled_mod_w + 0.80, cfg.oled_mod_h + 0.80, 1.0,
        4.10, cfg.front_depth + 0.2,
    )
    pcb_cav = _front_prism(
        0.0, cfg.pcb_z0 + cfg.pcb_h / 2.0, cfg.pcb_w + 0.70, cfg.pcb_h + 0.70, 1.8,
        cfg.pcb_front_y - 0.10, cfg.front_depth + 0.2,
    )
    lower_cav = _front_prism(
        0.0, 14.50, cfg.pcb_w - 0.80, 16.00, 1.2,
        4.10, cfg.front_depth + 0.2,
    )
    front = front - oled_cav - pcb_cav - lower_cav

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
        cfg.pcb_front_y - 5.15, cfg.pcb_front_y + 0.2,
    )
    front = front - floppy_well - choc_pocket

    # Left chin: 3 shrunk micro-control button slots (K2, K3, K4) + clean merged rear flange pockets (zero 0.03mm knife slivers!)
    for (bx, bz), bw, bh in (
        (cfg.sw2_xz, cfg.k23_w, cfg.k23_h),
        (cfg.sw3_xz, cfg.k23_w, cfg.k23_h),
        (cfg.sw4_xz, cfg.k4_w, cfg.k4_h),
    ):
        slot = _front_prism(bx, bz, bw + 2 * cfg.btn_clear, bh + 2 * cfg.btn_clear, 0.85, -0.1, 2.15)
        front = front - slot
    # Unified rear flange recess for K2+K3 (X=-11.5 & -4.5 -> center -8.0, width 14.0) & separate clean recess for K4 (leaving >=0.95mm solid rib between rows!)
    k23_flange = _front_prism(-8.00, cfg.sw2_xz[1], 14.00, cfg.k23_h + 1.85, 0.9, 1.95, 4.40)
    k4_flange = _front_prism(cfg.sw4_xz[0], cfg.sw4_xz[1], cfg.k4_w + 2.00, cfg.k4_h + 1.85, 0.9, 1.95, 4.40)
    front = front - k23_flange - k4_flange

    # 5. Right-flank ALPS power slider & recessed RSW1 reset pinhole (at body_x1 = +30.60!)
    # Use clean seam-open U-slots for collar/bore so no 0.11mm circular grazing sliver forms at Y=14.18!
    pwr_slot = Box(6.4, 3.0, 5.8, align=(Align.CENTER, Align.CENTER, Align.CENTER)).translate(
        (cfg.body_x1 - 1.5, cfg.sw_pwr_y, cfg.sw_pwr_z)
    )
    rst_bore = Cylinder(1.65, 6.4, align=(Align.CENTER, Align.CENTER, Align.CENTER)).rotate(Axis.Y, 90).translate(
        (cfg.body_x1 - 1.5, cfg.rsw1_y, cfg.rsw1_z)
    )
    rst_bore_tail = Box(6.4, 2.0, 3.30, align=(Align.CENTER, Align.MIN, Align.CENTER)).translate(
        (cfg.body_x1 - 1.5, cfg.rsw1_y, cfg.rsw1_z)
    )
    rst_collar_cav = _front_prism(
        cfg.body_x1 - 3.35, cfg.rsw1_z, 3.30, 4.60, 0.9,
        cfg.rsw1_y - 2.30, cfg.front_depth + 0.30,
    )
    front = front - pwr_slot - rst_bore - rst_bore_tail - rst_collar_cav

    # 6. Reinforced Front-Chin M2 Self-Tapping Bosses at MH1/MH2 (X = ±24.5, Z = 8.5):
    #    - R=2.65mm outer (Φ5.30mm) + r=0.85mm pilot bore (Φ1.70mm) => 1.80 mm solid radial wall (>4 perimeters!)
    #    - Integral floor gusset pedestal fusing boss straight into bottom shell wall (Z=4.40..8.50) -> tear-proof!
    for mx in cfg.mh_xs:
        boss_len = cfg.pcb_front_y - 2.20
        boss = Cylinder(2.65, boss_len, align=(Align.CENTER, Align.CENTER, Align.MIN)).rotate(Axis.X, -90).translate(
            (mx, 2.10, cfg.mh_z)
        )
        gusset = Box(5.30, boss_len, cfg.mh_z - cfg.body_z0, align=(Align.CENTER, Align.MIN, Align.MIN)).translate(
            (mx, 2.10, cfg.body_z0)
        )
        bore = Cylinder(0.85, boss_len + 0.4, align=(Align.CENTER, Align.CENTER, Align.MIN)).rotate(Axis.X, -90).translate(
            (mx, 2.00, cfg.mh_z)
        )
        front = front + boss + gusset - bore

    return front


def build_mac_back(cfg: MacDongleConfig):
    """Multi-Pose Macintosh 128K Rear CRT Housing with Expanded Anti-Puncture Battery Bay
    (44.95 W x 56.80 H x 9.10..12.90 D mm — supports 603450 1200mAh all the way up to 804050 2000mAh!)."""
    seam_y = cfg.front_depth + 0.02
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

    # Rear half of recessed base pedestal (plinth) with hidden Φ6x2 mm magnets
    plinth_w = cfg.body_w - 2.0 * cfg.plinth_inset
    plinth_back = _front_prism(
        cfg.body_cx, cfg.body_z0 / 2.0, plinth_w, cfg.body_z0 + 0.4, 2.0,
        seam_y, cfg.bot_rear_depth - 0.6,
    )
    back = back + plinth_back

    # 2. Matching 2-facet interior cavity (constant 2.20 mm wall thickness)
    wall = 2.20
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

    # 3. Iconic Top Carrying Handle Recess (1.0 mm deep -> leaves rock-solid 1.20 mm sealed roof above battery PCM!)
    handle_cut = Box(24.0, 5.8, 1.0, align=(Align.CENTER, Align.CENTER, Align.MAX)).translate(
        (cfg.body_cx, 24.7, cfg.body_z1 + 0.1)
    )
    back = back - handle_cut

    # 4. Iconic Horizontal Side Cooling Louvers on upper CRT shoulders (0.90 mm deep -> 1.30 mm solid inner wall!)
    for side_x, sign in ((cfg.body_x0, 1.0), (cfg.body_x1, -1.0)):
        for i in range(5):
            lz = 50.2 + i * 2.4
            louver = Box(1.20, 7.6, 1.05, align=(Align.CENTER, Align.CENTER, Align.CENTER)).translate(
                (side_x + sign * 0.30, 23.7, lz)
            )
            back = back - louver

    # 5. Deep Recessed Left-Flank USB-C Bay (reaches from left outer wall -37.00 right to ProMicro -26.40!)
    # External L-plug relief channel kept 0.90 mm deep (X = -37.0..-36.1) -> 1.30 mm solid left wall (ZERO 0.20mm paper wall/void!)
    usbc_tunnel = Box(11.6, cfg.usbc_h + 1.4, cfg.usbc_w + 1.0, align=(Align.MIN, Align.CENTER, Align.CENTER)).translate(
        (cfg.body_x0 - 0.6, cfg.usbc_y, cfg.usbc_z)
    )
    usbc_sweep = Box(1.40, 11.8, 15.6, align=(Align.MIN, Align.CENTER, Align.CENTER)).translate(
        (cfg.body_x0 - 0.50, cfg.usbc_y + 4.8, cfg.usbc_z)
    )
    back = back - usbc_tunnel - usbc_sweep

    # 5b. Matching right-flank reliefs across seam for ALPS SW_PWR slider & RSW1 reset pin (clean seam-open U-slots!)
    pwr_slot_back = Box(6.4, 3.0, 5.8, align=(Align.CENTER, Align.CENTER, Align.CENTER)).translate(
        (cfg.body_x1 - 1.5, cfg.sw_pwr_y, cfg.sw_pwr_z)
    )
    rst_bore_back = Cylinder(1.65, 6.4, align=(Align.CENTER, Align.CENTER, Align.CENTER)).rotate(Axis.Y, 90).translate(
        (cfg.body_x1 - 1.5, cfg.rsw1_y, cfg.rsw1_z)
    )
    rst_bore_back_tail = Box(6.4, 2.0, 3.30, align=(Align.CENTER, Align.MAX, Align.CENTER)).translate(
        (cfg.body_x1 - 1.5, cfg.rsw1_y, cfg.rsw1_z)
    )
    rst_collar_back = _front_prism(
        cfg.body_x1 - 3.35, cfg.rsw1_z, 3.30, 4.60, 0.9,
        cfg.front_depth - 0.30, cfg.rsw1_y + 2.30,
    )
    back = back - pwr_slot_back - rst_bore_back - rst_bore_back_tail - rst_collar_back

    # 6. Dedicated Anti-Puncture Battery Compartment: sturdy 1.40 mm vertical slide-in retention rails
    inner_x0 = cfg.body_x0 + wall
    inner_x1 = cfg.body_x1 - wall
    for rx, z_spans in (
        (inner_x0 + 1.40, ((22.0, 31.5), (50.5, 59.0))),  # Left rail splits cleanly around deep USB-C bay!
        (inner_x1 - 1.40, ((22.0, 59.0),)),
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

    # 8. Two hidden Φ6x2 mm magnet drop-in wells inside plinth — open straight UP into the interior floor (Z=6.60)
    #    so magnets drop in effortlessly AFTER printing (ZERO print pause, ZERO sealed hollow bubbles, Bodies=1)!
    well_h = (cfg.body_z0 + wall + 0.25) - cfg.magnet_skin
    for mx in cfg.magnet_xs:
        mag_cav = Cylinder(cfg.magnet_dia / 2.0, well_h, align=(Align.CENTER, Align.CENTER, Align.MIN)).translate(
            (mx, cfg.magnet_y, cfg.magnet_skin)
        )
        back = back - mag_cav

    # 8b. Four hidden Φ6x2 mm rear magnets in outer side columns (X=-29.80 / +23.40 -> 44.95 mm clear battery bay!)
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
            boss = Cylinder(cfg.magnet_dia / 2.0 + 1.25, 2.75, align=(Align.CENTER, Align.CENTER, Align.MIN)).rotate(
                Axis.X, inward_rot_x
            ).translate(boss_pos)
            sock_pos = (mx, py - cfg.rear_mag_skin * ny, pz - cfg.rear_mag_skin * nz)
            sock = Cylinder(cfg.magnet_dia / 2.0, 3.15, align=(Align.CENTER, Align.CENTER, Align.MIN)).rotate(
                Axis.X, inward_rot_x
            ).translate(sock_pos)
            back = back + boss - sock

    # 9. Reinforced Rear M2 Countersunk Screw Tunnels (100% Watertight + Zero Countersink Void!):
    #    - R=2.75mm main shaft (r=1.15mm clearance bore => 1.60mm solid radial wall = 4 full perimeters!)
    #    - Full-length integral floor pedestal (Z=4.40..8.50) eliminates the non-manifold tangent at Z=6.60!
    #    - Solid rear countersink shoulder behind Y=30.25 (clear of 804050 battery @ Y<=30.20!) with R=3.50mm collar
    #      and 1.70mm-deep R=2.15mm screw head recess -> >=1.35mm wall around head & >=1.90mm solid seat!
    pcb_back_y = cfg.pcb_front_y + cfg.pcb_thick
    for mx in cfg.mh_xs:
        shaft_len = cfg.bot_rear_depth - pcb_back_y - 0.15
        ped_len = cfg.bot_rear_depth - seam_y - 0.15
        boss = Cylinder(2.75, shaft_len, align=(Align.CENTER, Align.CENTER, Align.MIN)).rotate(Axis.X, -90).translate(
            (mx, pcb_back_y + 0.10, cfg.mh_z)
        )
        # Integral floor pedestal spans strictly inside mac_back (Y >= seam_y) so it never touches mac_front's bottom wall!
        pedestal = Box(5.50, ped_len, cfg.mh_z - cfg.body_z0, align=(Align.CENTER, Align.MIN, Align.MIN)).translate(
            (mx, seam_y, cfg.body_z0)
        )
        # Rear countersink reinforcement block fused into rear wall & floor behind battery plane (Y=30.25..32.55)
        rear_pad = Cylinder(3.50, 2.30, align=(Align.CENTER, Align.CENTER, Align.MIN)).rotate(
            Axis.X, -90
        ).translate((mx, 30.25, cfg.mh_z))
        rear_pad_foot = Box(7.00, 2.30, cfg.mh_z - cfg.body_z0, align=(Align.CENTER, Align.MIN, Align.MIN)).translate(
            (mx, 30.25, cfg.body_z0)
        )
        # Extra inner shoulder around screw seat (Y=29.00..30.35, clipped clear of battery X=-21.35)
        seat_x_clip = 2.75 if mx < 0 else 3.50
        seat_w = 3.50 + seat_x_clip
        seat_cx = mx + 0.5 * (seat_x_clip - 3.50)
        seat_rib = Box(seat_w, 1.35, 7.60, align=(Align.CENTER, Align.MIN, Align.MIN)).translate(
            (seat_cx, 29.00, cfg.body_z0)
        )
        bore = Cylinder(1.15, 25.0, align=(Align.CENTER, Align.CENTER, Align.MIN)).rotate(Axis.X, -90).translate(
            (mx, pcb_back_y - 0.20, cfg.mh_z)
        )
        # Countersink punches cleanly ALL the way through the sloped rear outer face (Y=31.50..37.50, ~2.1mm deep at Z=8.5!)
        csk = Cylinder(2.15, 6.0, align=(Align.CENTER, Align.CENTER, Align.MIN)).rotate(Axis.X, -90).translate(
            (mx, 31.50, cfg.mh_z)
        )
        back = back + boss + pedestal + rear_pad + rear_pad_foot + seat_rib - bore - csk

    return back


def build_battery_shield(cfg: MacDongleConfig):
    """Dedicated 1.20 mm Solid Anti-Puncture PETG Battery Isolation Bulkhead (`mac_battery_shield`).

    Prints 100% flat on the build plate (mirror-smooth face against LiPo pouch).
    Local X = 0 corresponds to World X = cfg.body_cx (-3.20 mm).
    """
    inner_w = cfg.body_w - 2.0 * 2.20   # 63.20 mm
    sw_upper = inner_w - 1.00           # 62.20 mm
    sw_lower = inner_w - 15.00          # Clears both M2 bosses at X=±24.5 (local -21.3 / +27.7) cleanly!
    plate_upper = Box(sw_upper, cfg.body_z1 - 3.0 - 12.0, cfg.shield_thick, align=(Align.CENTER, Align.MIN, Align.MIN)).translate((0.0, 12.0, 0.0))
    # Lower tongue centered on X_world = 0 (local X = -cfg.body_cx = +3.20) between the two M2 bosses (±24.5)
    plate_lower = Box(42.0, 5.2, cfg.shield_thick, align=(Align.CENTER, Align.MIN, Align.MIN)).translate((-cfg.body_cx, 7.2, 0.0))
    plate = plate_upper + plate_lower
    # Smooth upper-right cable notch aligned with World X=+18.5 (local X = 18.5 - body_cx = +21.7) above CN1!
    cable_notch = Box(7.6, 6.5, cfg.shield_thick + 0.4, align=(Align.CENTER, Align.CENTER, Align.MIN)).translate((18.5 - cfg.body_cx, 59.5, -0.2))
    # Left-edge USB-C cable-bay relief
    usbc_relief = Box(8.6, 16.0, cfg.shield_thick + 0.4, align=(Align.MIN, Align.CENTER, Align.MIN)).translate((-sw_upper / 2.0 - 0.3, cfg.usbc_z, -0.2))
    return plate - cable_notch - usbc_relief


def build_floppy_choc_keycap(cfg: MacDongleConfig):
    """Sculpted Macintosh 3.5" Floppy Drive Slot Keycap for Kailh Choc V1!
    Stems extended +1.20 mm to match pcb_front_y=10.80 mm while keeping crisp 2.2 mm rigid low-profile skirt."""
    cap = Box(cfg.floppy_cap_w, cfg.floppy_cap_h, 2.2, align=(Align.CENTER, Align.CENTER, Align.MIN))
    bot_edges = cap.edges().filter_by(lambda e: abs(e.center().Z) < 0.05)
    cap = chamfer(bot_edges, length=0.40)
    slot = Box(12.2, 1.25, 0.80, align=(Align.CENTER, Align.CENTER, Align.MIN)).translate((-0.4, 0.0, -0.05))
    notch = Box(2.6, 2.6, 0.80, align=(Align.CENTER, Align.CENTER, Align.MIN)).translate((4.4, 0.0, -0.05))
    stem_l = Box(1.15, 2.95, 4.5, align=(Align.CENTER, Align.CENTER, Align.MIN)).translate((-2.85, 0.0, 2.1))
    stem_r = Box(1.15, 2.95, 4.5, align=(Align.CENTER, Align.CENTER, Align.MIN)).translate((2.85, 0.0, 2.1))
    return cap - slot - notch + stem_l + stem_r


def build_chin_pill(w: float, h: float):
    """Shrunk precision Macintosh chin pill button with integral SMD switch actuator stem (pcb_front_y=10.80)."""
    with BuildPart() as p:
        with BuildSketch(Plane.XY):
            RectangleRounded(w, h, 0.8)
        extrude(amount=3.3)
        with BuildSketch(Plane.XY.offset(2.6)):
            RectangleRounded(w + 1.4, h + 1.4, 1.0)
        extrude(amount=0.8)
    stem = Cylinder(1.1, 5.6, align=(Align.CENTER, Align.CENTER, Align.MIN)).translate((0, 0, 3.4))
    return p.part + stem


def build_mac_badge_inlay(cfg: MacDongleConfig):
    """Miniature Macintosh front-left multi-color accent badge inlay (prints flat)."""
    with BuildPart() as p:
        with BuildSketch(Plane.XY):
            RectangleRounded(cfg.badge_w - 0.25, cfg.badge_h - 0.25, 0.4)
        extrude(amount=0.60)
    return p.part


def build_power_slider(cfg: MacDongleConfig):
    """Right-flank ALPS SSSS811101 power slider (reinforced 0.90mm fork tines — will not snap on click-fit!)."""
    bar = Box(2.2, 3.2, 2.0, align=(Align.CENTER, Align.CENTER, Align.MIN))
    fork = Box(3.2, 2.9, 1.6, align=(Align.CENTER, Align.CENTER, Align.MIN)).translate((1.9, 0, 0.2))
    notch = Box(1.4, 1.1, 1.8, align=(Align.CENTER, Align.CENTER, Align.MIN)).translate((2.9, 0, 0.1))
    return bar + fork - notch


def build_reset_pin(cfg: MacDongleConfig):
    """Right-flank recessed TS-1088 reset pin (extended +0.80 mm to match body_x1=+30.60 mm, recessed 0.45 mm)."""
    return Cylinder(1.40, 3.40, align=(Align.CENTER, Align.CENTER, Align.MIN)) + Cylinder(2.05, 0.80, align=(Align.CENTER, Align.CENTER, Align.MIN))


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

    Centered at local X=0 (mounts at World X = cfg.body_cx = -3.20 mm), coaxially aligned with
    `mac_back`'s 4 hidden rear magnets (local X = ±26.60 mm). Zero-support flat print!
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
    arch_cut = Cylinder(6.40, cfg.wedge_w + 4.0, align=(Align.CENTER, Align.CENTER, Align.CENTER)).rotate(
        Axis.Y, 90
    ).translate((0.0, arch_y, arch_z))
    wedge = wedge - arch_cut

    # Sleek oval lightening window centered in deep arch belly (clears both magnet sockets by >=3.5mm!)
    with BuildPart() as p_slot:
        with BuildSketch(Plane.YZ):
            with Locations((25.5, -4.6)):
                RectangleRounded(10.0, 2.6, 1.20)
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

    # Four coaxial Φ6x2 mm flush press-fit magnet sockets on mating face A-B (local X = rear_mag_xs - body_cx = ±26.60)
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

    # Clean flat 6.8mm heel bar underside (zero protruding grip-circle crescent slivers; stick any thin pad flush!)
    return wedge


def build_petg_lens_0p6mm(cfg: MacDongleConfig):
    """Printable 0.60 mm transparent PETG drop-in screen lens (44 x 34 x 0.60 mm, R2)."""
    with BuildPart() as p:
        with BuildSketch(Plane.XY):
            RectangleRounded(cfg.oled_acrylic_w, cfg.oled_acrylic_h, 2.0)
        extrude(amount=0.60)
    return p.part


def build_reference_components(cfg: MacDongleConfig) -> dict[str, Any]:
    """High-fidelity real-hardware 3D reference solids matching the EXACT Goldenmorning
    GMT020-02-8P VER:1.21 drawing (62.0 x 37.1 x 4.0..6.0 mm) + 804050 (2000mAh) battery envelope!"""
    parts: dict[str, Any] = {}
    pcb_back_y = cfg.pcb_front_y + cfg.pcb_thick

    # 1. Vertical 54 x 56 x 1.60 mm Ordered Carrier PCB (Y = 10.80 .. 12.40) with MH1/MH2 holes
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
    #    - 62.00 x 37.10 x 1.20 mm blue PCB (Y = 7.05 .. 8.25, centered X=-3.30, Z=42.84)
    #    - Standard 2.54 mm 8P header on RIGHT edge (X=+24.90, Z=43.20, Y = 8.25 .. 10.75)
    #    - Real rear SMD area up to 2.00 mm (Y = 8.25 .. 10.25, on right side X=+14.0 clear of ProMicro domes!)
    lcd_pcb = _front_prism(cfg.oled_mod_cx, cfg.oled_cz, cfg.oled_mod_w, cfg.oled_mod_h, 0.8, 7.05, 8.25)
    lcd_hdr = Box(2.54, 2.50, 20.4, align=(Align.CENTER, Align.MIN, Align.CENTER)).translate((24.90, 8.25, 43.20))
    lcd_rear_smd = Box(16.0, 2.00, 14.0, align=(Align.CENTER, Align.MIN, Align.CENTER)).translate((13.0, 8.25, cfg.oled_cz))
    parts["ref_oled_pcb"] = lcd_pcb + lcd_hdr + lcd_rear_smd

    # Real 2.0" IPS BL metal frame & glass (51.20 x 35.70 x 2.80 mm at Y = 4.25 .. 7.05, centered X=-3.30, Z=42.84)
    parts["ref_oled_glass"] = _front_prism(cfg.oled_mod_cx, cfg.oled_cz, cfg.oled_bl_w, cfg.oled_bl_h, 0.4, 4.25, 7.05)

    # Active glowing 40.80 x 30.60 mm 4:3 Color CRT display surface (X=-0.54, Z=42.84)
    parts["ref_oled_active"] = Box(40.80, 0.12, 30.60, align=(Align.CENTER, Align.MIN, Align.CENTER)).translate(
        (cfg.oled_cx, 4.18, cfg.oled_cz)
    )

    # 3. Internal acrylic lens (clean integer 44 x 34 x 1.5 mm, R2, Y = 2.45 .. 3.95, 0.30 mm clear of glass!)
    parts["ref_oled_acrylic"] = _front_prism(
        cfg.oled_cx, cfg.oled_cz + cfg.oled_glass_offset_z,
        cfg.oled_acrylic_w, cfg.oled_acrylic_h, 2.0,
        2.45, 2.45 + cfg.oled_acrylic_thick,
    )

    # 4. REAL Kailh Choc V1 5.0 mm switch body (Y = 5.80 .. 10.75) + FIXED Rev 2.0 rear C5333465 hot-swap socket at (36.0, 4.35)
    sw1_body = _front_prism(cfg.sw1_x, cfg.sw1_z, 13.8, 13.8, 0.4, cfg.pcb_front_y - 5.00, cfg.pcb_front_y - 0.05)
    sw1_hs = _front_prism(36.00 - 27.0, 4.35 + 6.0, 14.4, 5.2, 0.4, pcb_back_y + 0.05, pcb_back_y + 1.85)
    parts["ref_sw1_choc"] = sw1_body + sw1_hs

    # 5. REAL C26638 (4.0 x 2.9 x 2.0 mm) SMD tactile switches
    for name, (bx, bz) in (("ref_sw2", cfg.sw2_xz), ("ref_sw3", cfg.sw3_xz), ("ref_sw4", cfg.sw4_xz)):
        parts[name] = Box(4.0, 2.0, 2.9, align=(Align.CENTER, Align.MAX, Align.CENTER)).translate((bx, cfg.pcb_front_y - 0.05, bz))

    # 5b. Rev 2.2 9x Perimeter Addressable SK6812MINI-E (C5149201) + Q_RGB (AO3401A) Real Protruding Bodies:
    #     - 5x Upper/Flank Halo on TOP (LED1/2/7/8/9): 0.70mm front protrusion (Y = 10.10..10.78), shines BACKWARD (-Z)
    #     - 4x Lower Front-Chin on BOTTOM (LED3/4/5/6): 0.00mm front protrusion, 0.70mm rear protrusion (Y = 12.42..13.12), shines FORWARD (+Z)
    #     - Q_RGB (AO3401A SOT-23) on BOTTOM at (28.50, 47.00): 2.9 x 1.15 x 2.4 mm (Y = 12.42..13.57)
    rgb_ring = None
    sk6812_list = (
        # (x_pcb, y_pcb, side, rot)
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

    # 6. REAL ProMicro nRF52840 Assembly
    u1_cx = 0.5 * (cfg.u1_x0 + cfg.u1_x1)
    u1_cz = 0.5 * (cfg.u1_z0 + cfg.u1_z1)
    u1_pcb_y0 = pcb_back_y + cfg.u1_header_h        # 12.40 + 2.54 = 14.94 mm
    u1_pcb_y1 = u1_pcb_y0 + cfg.u1_pcb_thick        # 16.54 mm

    u1_pcb = Box(cfg.u1_x1 - cfg.u1_x0, cfg.u1_pcb_thick, cfg.u1_z1 - cfg.u1_z0, align=(Align.CENTER, Align.MIN, Align.CENTER)).translate(
        (u1_cx, u1_pcb_y0, u1_cz)
    )
    u1_mcu_ic = Box(7.0, 0.90, 7.0, align=(Align.CENTER, Align.MIN, Align.CENTER)).translate((u1_cx + 3.5, u1_pcb_y1, u1_cz))
    u1_charger = Box(4.0, 0.85, 6.0, align=(Align.CENTER, Align.MIN, Align.CENTER)).translate((u1_cx - 6.5, u1_pcb_y1, u1_cz + 3.5))
    parts["ref_u1_promicro_pcb"] = u1_pcb + u1_mcu_ic + u1_charger

    hdr_top = Box(30.48, cfg.u1_header_h - 0.06, 2.54, align=(Align.CENTER, Align.MIN, Align.CENTER)).translate((u1_cx, pcb_back_y + 0.03, u1_cz + 7.62))
    hdr_bot = Box(30.48, cfg.u1_header_h - 0.06, 2.54, align=(Align.CENTER, Align.MIN, Align.CENTER)).translate((u1_cx, pcb_back_y + 0.03, u1_cz - 7.62))
    domes_top = Box(29.8, 0.70, 1.50, align=(Align.CENTER, Align.MAX, Align.CENTER)).translate((u1_cx, cfg.pcb_front_y - 0.05, u1_cz + 7.62))
    domes_bot = Box(29.8, 0.70, 1.50, align=(Align.CENTER, Align.MAX, Align.CENTER)).translate((u1_cx, cfg.pcb_front_y - 0.05, u1_cz - 7.62))
    rear_pins_top = Box(29.8, 1.40, 1.20, align=(Align.CENTER, Align.MIN, Align.CENTER)).translate((u1_cx, u1_pcb_y1, u1_cz + 7.62))
    rear_pins_bot = Box(29.8, 1.40, 1.20, align=(Align.CENTER, Align.MIN, Align.CENTER)).translate((u1_cx, u1_pcb_y1, u1_cz - 7.62))
    parts["ref_u1_headers"] = hdr_top + hdr_bot + domes_top + domes_bot + rear_pins_top + rear_pins_bot

    parts["ref_u1_usbc"] = Box(7.50, 3.20, 9.00, align=(Align.MIN, Align.MIN, Align.CENTER)).translate(
        (cfg.u1_x0 - 1.20, u1_pcb_y1, cfg.usbc_z)
    )
    # Inserted USB-C plug overmold (22.0 mm long x 6.4 mm thick x 12.0 mm wide, extending out past X=-37.0 left wall!)
    parts["ref_usbc_plug_inserted"] = Box(22.0, 6.40, 12.00, align=(Align.MAX, Align.CENTER, Align.CENTER)).translate(
        (cfg.u1_x0 - 1.35, cfg.usbc_y, cfg.usbc_z)
    )

    parts["ref_u2_w25q128"] = Box(8.00, 1.95, 5.30, align=(Align.CENTER, Align.MIN, Align.CENTER)).translate(
        (39.50 - 27.0, pcb_back_y + 0.02, 35.50 + 6.0)
    )

    # Rev 2.0 Official C109335 ALPS SSSS811101 at (51.65, 20.50) -> World X=+24.65, body 2.60mm + 1.50mm knob to X=+27.45
    sw_pwr_body = Box(2.60, 1.40, 6.70, align=(Align.CENTER, Align.MIN, Align.CENTER)).translate((51.65 - 27.0, pcb_back_y + 0.02, cfg.sw_pwr_z))
    sw_pwr_nub = Box(1.50, 1.00, 1.50, align=(Align.MIN, Align.CENTER, Align.CENTER)).translate((51.65 - 27.0 + 1.30, cfg.sw_pwr_y - 0.30, cfg.sw_pwr_z))
    parts["ref_sw_pwr"] = sw_pwr_body + sw_pwr_nub

    # Rev 2.0 Official C136662 K2-1114SA-A4SW-06 side-actuated reset at (51.40, 51.50) -> World X=+24.40, plunger tip X=+27.00 (0.35mm clear of mac_reset_pin!)
    rsw1_body = Box(3.50, 1.65, 4.80, align=(Align.CENTER, Align.MIN, Align.CENTER)).translate((51.40 - 27.0, pcb_back_y + 0.02, cfg.rsw1_z))
    rsw1_nub = Box(0.85, 1.15, 2.00, align=(Align.MIN, Align.CENTER, Align.CENTER)).translate((51.40 - 27.0 + 1.75, pcb_back_y + 0.85, cfg.rsw1_z))
    parts["ref_rsw1"] = rsw1_body + rsw1_nub

    parts["ref_j_exp"] = Box(8.80, 2.50, 9.60, align=(Align.CENTER, Align.MIN, Align.CENTER)).translate(
        (21.00 - 27.0, pcb_back_y + 0.02, 20.20 + 6.0)
    )

    # 7. EXPANDED VERTICAL BATTERY ENVELOPE — Verified against WORST-CASE 804050 (2000 mAh: 40 x 50 x 8.2 mm + 3.0mm PCM!)
    #    Guarantees drop-in fit for 603450 (1200mAh), 604050 (1500mAh), 704050 (1800mAh), 803450 & 804050 (2000mAh)!
    parts["ref_battery_603450_cell"] = Box(
        cfg.bat_w, cfg.bat_thick, cfg.bat_h,
        align=(Align.CENTER, Align.MIN, Align.MIN),
    ).translate((cfg.bat_cx, cfg.bat_y0, cfg.bat_z0))

    pcm_z0 = cfg.bat_z0 + cfg.bat_h + 0.05
    pcm = Box(cfg.bat_w - 0.8, 6.40, cfg.bat_pcm_h, align=(Align.CENTER, Align.MIN, Align.MIN)).translate(
        (cfg.bat_cx, cfg.bat_y0 + 0.60, pcm_z0)
    )
    cable_exit = Box(2.4, 10.2, 2.2, align=(Align.CENTER, Align.MIN, Align.CENTER)).translate((16.5, 14.20, 59.50))
    cable_drop = Box(2.2, 2.2, 7.0, align=(Align.CENTER, Align.MIN, Align.MIN)).translate((16.5, 14.20, 53.00))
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

    return parts
