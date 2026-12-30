"""Centralized parametric configuration for the Sofle-Dongle v1 Mini Macintosh 128K Edition (Rev 5.2 Zero-Deadlock, Blind-Plug & Forgiving DIY Build)
— Real GMT020-02-8P 2.0" ST7789V (62.0 x 37.1 mm, zero-trim, real 2.54mm flush header stackup, 42.2x32.0 R0.70 zero-clip window)
+ Slim 68.8 x 36.6 x 68.3 mm Upright-Print Silhouette w/ 0-overhang 45-deg plinth & 45-deg teardrop bores
+ Separate 0-Support Drop-In 360-deg Blind-Plug USB-C Guide Funnel (`mac_usbc_funnel`: 8.0x14.0 R2.2 well + 5.2x11.2 R1.7 closed backstop, 100% straight -Y LCD drop-in!)
+ Open-Rear Drop-In `mac_power_slider` & Poke-Yoke `mac_reset_pin` (ZERO assembly deadlock, widened non-binding tolerances, >=0.50mm RSW1 anti-preload gap!)
+ Unified 12x Φ4x2 mm N52 Magnet Ecosystem on IDENTICAL 53.0 x 20.0 mm 2x2 Grid (0.85mm rear skin, Ø4.38mm glue-in pockets, flush 2.02mm wedge seats)
+ Anti-Stick One-Sided Chin Buttons (K2/K3/K4, 0.28mm PETG clearance) & Monolithic Screen-Shelf Guide Block
+ Light-Tight 5.20 mm Floppy Choc Keycap w/ Solid 1.40 mm Stem Stop Bridge, 1.05x2.85mm PETG Legs & 0.38mm/side Bezel Clearance
+ ALL 4 Corners Metal-to-Metal: 4x M2x6mm 90-deg KM Countersunk Screws (Ø4.90mm tunnels fit 4mm hex bits!) + 4x M2x12xΦ3.0mm Brass Standoffs (Ø3.38mm sockets)
+ Optional Opaque Shell + Seam-Clean Translucent PETG Light-Diffuser Ring Edition (`mac_front_opaque` untouched front body + inboard shear tabs, `mac_back_opaque` >=1.1mm M2 flange, `mac_light_ring` 0.22mm slip fit).

World coordinate system (standing upright on desk):
    X: Carrier PCB centered at X = 0.0 (X in [-27.0, +27.0]);
       Shell spans X in [-37.20, +31.60] (body_w = 68.80 mm, body_cx = -2.80 mm)
    Y: Front CRT face (0.0) -> Rear tapered CRT back (+36.60 mm), depth = 36.60 mm
    Z: Desk surface (0.0) -> Macintosh roof (+68.30 mm), height = 68.30 mm

PCB local -> World mapping (vertical 54.0 x 56.0 x 1.60 mm carrier PCB — UNCHANGED for ordered PCB!):
    X_world = x_pcb - 27.00
    Z_world = y_pcb + 6.00
    PCB front (+Z_pcb) sits at Y = 11.60 mm (facing -Y toward user);
    PCB back  (-Z_pcb) sits at Y = 13.20 mm (facing +Y inside monolithic `mac_front`, 4.20 mm ahead of front_depth = 17.40 mm!).
"""

from __future__ import annotations

from dataclasses import dataclass
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PCB_SPEC_PATH = ROOT / "pcb" / "spec" / "sofle_dongle_v1_spec.json"


@dataclass
class MacDongleConfig:
    # Vertical Carrier PCB dimensions (100% locked to ordered 54.0 x 56.0 mm PCB!)
    pcb_w: float = 54.00
    pcb_h: float = 56.00
    pcb_thick: float = 1.60
    pcb_front_y: float = 11.60         # Real 2.54mm flush J_LCD header -> LCD PCB 7.86..9.06, glass 5.06..7.86 (1.21mm clear of mac_front 3.85!)
    pcb_z0: float = 6.00

    # Mini Macintosh 128K Precision Slim Upright-Print Shell (68.8 W x 36.6 D x 68.3 H mm)
    # X spans [-37.20, +31.60] -> body_cx = -2.80 mm, body_w = 68.80 mm
    body_w: float = 68.80
    body_cx: float = -2.80
    body_z0: float = 4.50              # Top of 45-deg self-supporting chamfered plinth waist (leaves >=0.80mm wall around Ø4.90 bottom M2 tunnels!)
    body_z1: float = 68.30             # Clean >=0.82mm roof above Ø4.90 teardrop upper M2 tunnels & >=0.86mm wall below Ø3.38 upper brass sockets!
    front_depth: float = 17.40         # EXACT 50/50 split through mid-mount USB-C (usbc_y = 17.40)
    mid_depth: float = 36.60           # CRT rear apex at Z = 21.5 mm (comfortably fits 8.0mm swelled 704050 + 0.30mm tape + PETG!)
    top_rear_depth: float = 33.20      # Tapered CRT top-rear depth (>=1.15mm clear behind 704050 cell & PCM!)
    bot_rear_depth: float = 33.20      # Lower-rear depth (>=9.15mm bottom bay behind shield -> fits 8.0mm swelled cell + tape!)
    pivot_z: float = 21.50             # Height of the CRT rear belly ridge
    total_depth: float = 36.60
    rear_taper: float = 2.00
    outer_r: float = 2.40              # Classic Macintosh rounded front perimeter (blends cleanly with plinth loft @ 45-deg tangent!)
    front_chamfer: float = 0.85

    # 45-deg Self-Supporting Chamfered Macintosh Plinth + UNIFIED 12x Φ4x2 mm N52 Magnet Ecosystem (EXACT 53.0 x 20.0 mm Grid!)
    #   - Bottom plinth (4x Φ4x2 mm, flush-recessed 0.15 mm on Z=0 desk face, Z_ceil=2.15mm + 0.25mm entry chamfer):
    #     X = (-29.30, +23.70) [ΔX=53.00] x Y = (6.20, 26.20) [ΔY=20.00]
    #   - Rear CRT wall (4x Φ4x2 mm, hidden behind sturdy 0.85 mm 2-perimeter skin, 45-deg teardrop pockets):
    #     X = (-29.30, +23.70) [ΔX=53.00] x s = (8.00, 28.00) [Δs=20.00]
    #   - Magnetic wedge (4x Φ4x2 mm, flush 2.02 mm pockets on mating face): EXACT same 53.00 x 20.00 mm 2x2 grid!
    plinth_inset: float = 2.40         # Left/Right foot inset -> lofts at <=33 deg from vertical to exact 45-deg tangent of outer_r=2.40!
    plinth_rear_inset: float = 2.00    # Rear foot inset -> plinth_y1 = bot_rear_depth - 2.00 = 31.20 mm (48.9 deg loft, zero support!)
    plinth_foot_h: float = 2.20
    magnet_dia: float = 4.38           # Unified Φ4.0 x 2.0 mm N52 drop-in glue-fit pocket diameter (+0.19mm/side PETG tolerance!)
    magnet_depth: float = 2.15         # Bottom pocket ceiling at Z = 2.23 mm (+0.08 mm bridge-droop margin for 2.00mm N52 magnet!)
    wedge_magnet_depth: float = 2.10   # True 2.05 mm flush mating pocket depth in mac_mag_wedge (never proud!)
    magnet_skin: float = 0.85          # Sturdy 2-perimeter rear hidden skin (zero sloped-wall pinholes!)
    magnet_xs: tuple[float, float] = (-29.30, 23.70)   # EXACT match with rear_mag_xs (body_cx ± 26.50 -> ΔX = 53.00 mm!)
    magnet_ys: tuple[float, float] = (6.20, 26.20)     # EXACT match with rear Δs = 20.00 mm (front pair in mac_front, rear pair in mac_back!)
    rear_mag_xs: tuple[float, float] = (-29.30, 23.70) # ΔX = 53.00 mm (identical to bottom!)
    rear_mag_s: tuple[float, float] = (8.00, 28.00)    # Δs = 20.00 mm along sloped rear CRT plane (identical to bottom ΔY = 20.00 mm!)
    rear_mag_skin: float = 0.85        # 2 full 0.42mm perimeters on sloped rear CRT wall (zero pinholes or glue punch-through!)
    wedge_w: float = 62.00             # Matches ±26.50 rear magnets cleanly around body_cx = -2.80
    wedge_ab_len: float = 42.50

    # REAL Goldenmorning GMT020-02-8P VER:1.21 2.0" ST7789V 320x240 4:3 IPS Module (official mechanical drawing):
    #   - Active pixel area: 40.80 x 30.60 mm centered at (-0.54, 42.84)
    #   - Window opened to 42.20 x 32.00 mm (R0.70) -> +0.70mm/side margin, ZERO corner clipping even at ±0.50mm shift!
    #   - Real flush 2.54 mm J_LCD header -> LCD PCB Y=7.86..9.06, LCD glass Y=5.06..7.86 (1.21mm clear of oled_cav 3.85!)
    oled_cx: float = -0.54
    oled_cz: float = 42.84
    oled_mod_cx: float = -3.30
    oled_mod_w: float = 62.00
    oled_mod_h: float = 37.10
    oled_bl_w: float = 51.20
    oled_bl_h: float = 35.70
    oled_glass_offset_z: float = 0.00
    oled_win_w: float = 42.20          # +0.70 mm/side around 40.80 mm active pixels (zero clip!)
    oled_win_h: float = 32.00          # +0.70 mm/side around 30.60 mm active pixels (zero clip!)
    oled_win_r: float = 0.70           # Crisp small corner radius (+0.495 mm diagonal margin at all 4 active pixel corners!)
    crt_hood_w: float = 47.60
    crt_hood_h: float = 36.20
    crt_hood_depth: float = 1.35       # Leaves 0.90 mm solid bezel lip ahead of acrylic_pocket (Y = 2.25..3.90)
    oled_acrylic_w: float = 44.00      # Clean integer dimensions for laser-cut acrylic (44 x 34 x 1.5 mm, R2)
    oled_acrylic_h: float = 34.00
    oled_acrylic_thick: float = 1.50
    lcd_hdr_h: float = 2.54            # Real 1x8P 2.54 mm pin header spacer height (matches INSTALL_GUIDE.md!)

    # Right chin: Floppy Drive Slot = SW1 Kailh Choc V1 low-profile switch (LOCKED to ordered PCB!)
    # 5.20 mm deep light-tight cap sitting +3.00 mm proud w/ explicit 1.40 mm stem stop bridge (seats exact at Y=3.60 Choc stem top!)
    sw1_x: float = 11.50
    sw1_z: float = 15.20
    choc_cutout: float = 14.10
    floppy_cap_w: float = 17.00
    floppy_cap_h: float = 8.60
    floppy_cap_thick: float = 5.20
    floppy_cap_proud: float = 3.00
    floppy_well_clear: float = 0.38    # Forgiving 0.38 mm/side PETG bezel clearance (zero wobble rub, still zero PCB peek!)

    # Left chin: Classic Mac mini rainbow badge + 3 deep-guided one-sided anti-stick pill buttons (+1.00 mm proud!)
    badge_x: float = -25.00
    badge_z: float = 15.20
    badge_w: float = 4.20
    badge_h: float = 5.00

    sw2_xz: tuple[float, float] = (-11.50, 18.00)
    sw3_xz: tuple[float, float] = (-4.50, 18.00)
    sw4_xz: tuple[float, float] = (-8.00, 11.80)
    k23_w: float = 4.40                # Sturdy 2.04 mm septum between K2 & K3 at 0.28 mm/side clearance!
    k23_h: float = 3.40
    k4_w: float = 11.60
    k4_h: float = 3.40
    btn_clear: float = 0.28            # Forgiving silky-smooth PETG upright sliding clearance
    chin_btn_proud: float = 1.00       # +1.00 mm proud of front face Y=0 for crisp tactile press!

    # Translucent PETG internal RGB diffuser positions (locked to ordered PCB!)
    led1_xz: tuple[float, float] = (-19.00, 57.50)
    led2_xz: tuple[float, float] = (19.00, 57.50)

    # Rear electronics & ports — Photogrammetry-Calibrated 捷兴泰 13-Pin ProMicro nRF52840 on standard 2.54 mm header:
    #   pcb_back_y = 13.20; 2.54mm header = 13.20..15.74; ProMicro PCB = 15.74..17.34;
    #   Mid-mount/sunken USB-C metal shell sits at Y = 15.80..19.00 (center = 17.40 = front_depth!), mouth at X = -27.80.
    #   Separate 0-support drop-in `mac_usbc_funnel` provides an 8.0x14.0 R2.20 recessed well reaching X = -27.85
    #   + 0.80 mm solid 360-deg backstop (X = -27.85..-27.05) w/ 5.20x11.20 R1.70 aperture -> fits Apple/Anker/100W boots & NEVER blocks LCD drop-in!
    u1_x0: float = -26.60
    u1_x1: float = 6.70
    u1_z0: float = 32.00
    u1_z1: float = 50.00
    u1_header_h: float = 2.54
    u1_pcb_thick: float = 1.60
    usbc_z: float = 41.00
    usbc_y: float = 17.40              # Exact photogrammetry mid-mount USB-C center (= front_depth)
    usbc_w: float = 14.00              # Widened recessed boot well height (fits 13.4mm 100W/braided boots cleanly!)
    usbc_h: float = 8.00               # Widened recessed boot well width (fits 7.4mm chunky boots + tolerance!)
    usbc_r: float = 2.20               # Smaller corner radius -> accepts square-corner Anker R1.8 & braided boots!
    usbc_chamfer: float = 1.00         # Continuous 45-deg sculpted outer entry bevel inside `mac_usbc_funnel`
    usbc_well_end_x: float = -27.85    # Stops just 0.05mm before USB-C metal mouth (-27.80) -> FULL 6.50-6.60mm plug latch depth!
    usbc_backstop_x1: float = -27.20   # Solid 0.65mm (4 Z-layers flat-printed) closed inner backstop wall (+0.60mm ProMicro X margin!)
    usbc_socket_w: float = 11.20       # Inner socket aperture height framing 9.0mm metal shell (+1.10mm/side tolerance!)
    usbc_socket_h: float = 5.20        # Inner socket aperture width framing 3.2mm metal shell (+1.00mm/side tolerance!)
    usbc_socket_r: float = 1.70        # Rounded inner socket aperture corners (IMPOSSIBLE to miss into hollow shell cavity!)
    usbc_funnel_wall: float = 1.20     # Solid 3-perimeter barrel wall around 8.0x14.0 well (10.40 x 16.40 mm barrel)
    usbc_funnel_clear: float = 0.25    # Easy slip fit of `mac_usbc_funnel` into `mac_front` & `mac_back` U-cutouts

    # Dedicated 1.20 mm slide-in PETG Anti-Puncture Battery Isolation Bulkhead
    shield_y0: float = 20.95           # pcb_back_y + 7.75 -> >=1.55mm clear of rear ProMicro pin tails & clears light_ring_y1=19.35!
    shield_thick: float = 1.20         # Solid PETG barrier plate (Y = 20.95 .. 22.15, printed flat -> mirror smooth!)

    # Slim Anti-Puncture Battery Bay — Sized generously for swelled 704050 (1800 mAh: up to 41 x 53 x 8.0 mm + tape!)
    # Also drop-in compatible with 603450 (1200 mAh) & 604050 (1500 mAh)!
    bat_cx: float = -1.40              # Shifted -0.50mm left -> generous clearance from upper-right M2 beam & PCM!
    bat_w: float = 40.00               # 704050 nominal width (X in [-21.40, +18.60])
    bat_h: float = 50.00               # Vertical bare cell length along Z (Z in [7.70, 57.70])
    bat_pcm_h: float = 3.00            # Real top PCM protection PCB + Kapton wrap (Z in [57.75, 60.75])
    bat_thick: float = 7.40            # Nominal 704050 + margin (Y in [22.50, 29.90]; bay holds up to 8.0mm + 0.3mm tape!)
    bat_y0: float = 22.50              # 0.35 mm behind smooth back of 1.20 mm anti-puncture shield (Y = 22.15)
    bat_z0: float = 7.70               # Seated on 1.0 mm floor pad above 6.7 mm inner floor

    # Right flank ALPS SSSS811101 power switch & RSW1 reset (OPEN-REAR drop-in U-channels in mac_front -> ZERO deadlock!)
    sw_pwr_z: float = 26.50
    sw_pwr_y: float = 13.90            # Exact ALPS SSSS811101 actuator nub Y center (pcb_back_y + 0.70 = 13.90)
    sw_pwr_track_y: float = 14.00      # Retained rearward at Y = 17.42 by mac_back (or mac_light_ring @ 17.58)
    rsw1_z: float = 57.50
    rsw1_y: float = 14.05              # Exact C136662 K2-1114SA-A4SW-06 plunger Y center (pcb_back_y + 0.85 = 14.05)
    rsw1_bore_y: float = 14.05         # Centered directly on RSW1 plunger; open-rear drop-in + top-only poke-yoke key!

    # Rear 8-pin J_EXP remains on PCB; shell stays sealed cleanly by default
    expose_jexp_hatch: bool = False
    jexp_x: float = -12.00
    jexp_z: float = 16.50
    jexp_w: float = 11.40
    jexp_h: float = 6.40

    # ALL 4-Corner Metal-to-Metal Fastening: 4x M2 x 6 mm KM Countersunk + 4x M2 x 12 x Φ3.0 mm Round Brass Standoffs!
    #   - Bottom plinth corners (X = -21.20 / +15.60, Z = 3.25): symmetric body_cx ± 18.40 -> clears 53mm bottom magnets!
    #   - Upper roof corners   (X = -24.80 / +21.80, Z = 64.90): roof-fused Φ3.38 teardrop blind sockets (>=0.82mm walls!)
    #   - ALL 4 rear tunnels widened to Ø4.90 mm -> accepts standard 4 mm hex precision bits (iFixit/Wiha/MiJia Ø4.62mm)!
    #   - y_seat = 20.60 mm -> 1.25mm solid flange behind opaque light-ring (19.35) & ~8.1 full metal threads into brass!
    mh_xs: tuple[float, float] = (-24.50, 24.50)       # Carrier PCB MH1/MH2 locating peg X (Ø1.80mm teardrop-supported!)
    mh_z: float = 8.50
    mh_bot_xs: tuple[float, float] = (-21.20, 15.60)   # Bottom plinth brass standoff X (body_cx ± 18.40)
    mh_bot_z: float = 3.25                             # >=0.80mm above Z=0, >=0.87mm below mac_back inner floor Z=6.70!
    mh_top_xs: tuple[float, float] = (-24.80, 21.80)
    mh_top_z: float = 64.90                            # >=0.82mm roof above Ø4.90 tunnel, >=0.86mm wall below Ø3.38 socket!
    standoff_dia: float = 3.00
    standoff_len: float = 12.00
    standoff_hole_dia: float = 3.38    # Forgiving PETG glue-in blind socket diameter (+0.19mm/side, teardrop-crowned!)
    m2_bore_dia: float = 2.50          # Free-running M2 clearance through-bore in mac_back (+0.25mm/side!)
    m2_csk_dia: float = 4.90           # Widened rear access tunnel fitting standard 4mm hex precision bits (Ø4.62mm OD)!
    m2_y_seat: float = 20.60           # 3.18mm clamping flange (>=1.25mm solid behind light_ring_y1=19.35; ~8.1 M2x6 threads!)

    # Optional Opaque Shell + Center Translucent PETG Light-Diffuser Ring Edition (ONLY carves mac_back_opaque!)
    #   - Starts cleanly at seam Y = 17.42 -> mac_front_opaque keeps 100% full wall strength (ZERO thin rims or socket breaches!)
    #   - Channel in mac_back_opaque spans Y = 17.42 .. 19.35 (1.93 mm); ring prints flat at 1.57 mm thick (0.18mm/side Y slip fit!)
    light_ring_y0: float = 17.42       # Strictly starts at mac_back_opaque seam (ZERO cut into mac_front_opaque!)
    light_ring_y1: float = 19.35       # 1.93 mm deep channel (clears km_cone >=19.50 & buttress floor root >=19.45!)
    light_ring_clear: float = 0.18     # Forgiving PETG slip fit on Y (0.18mm/side -> 1.57 mm flat ring!)
    light_ring_shrink: float = 0.22    # Forgiving XZ PETG clearance (+ 0.25mm PEI bed chamfer!)

    @property
    def pcb_back_y(self) -> float:
        return self.pcb_front_y + self.pcb_thick

    @property
    def body_h(self) -> float:
        return self.body_z1 - self.body_z0

    @property
    def body_cz(self) -> float:
        return 0.5 * (self.body_z0 + self.body_z1)

    @property
    def body_x0(self) -> float:
        return self.body_cx - 0.5 * self.body_w

    @property
    def body_x1(self) -> float:
        return self.body_cx + 0.5 * self.body_w
