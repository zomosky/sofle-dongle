"""Centralized parametric configuration for the Sofle-Dongle v1 Mini Macintosh 128K Edition (Rev 4 Printability & Exact Hardware Overhaul)
— Real GMT020-02-8P 2.0" ST7789V (62.0 x 37.1 mm, zero-trim) + Slimmer 68.8 x 35.8 x 67.5 mm Silhouette
+ Both `mac_front` & `mac_back` Upright Print Orientation (Z=0) w/ 45-deg Chamfered Plinth Waist & 45-deg Teardrop Horizontal Bores
+ 50/50 Split USB-C Cutout at Seam (front_depth = 17.40 mm = usbc_y -> ZERO thin seam bridge!)
+ Monolithic `mac_front` Electronics Datum (LCD + K2/K3/K4 + SW1 + Carrier PCB + Unbroken SW_PWR & Keyed RSW1!)
+ Thicker 4.0mm Floppy Choc Keycap (+3.0mm proud -> +0.20mm proud even at full +2.8mm bottom-out!) & +1.0mm proud K2/K3/K4
+ Native Fit for User's Exact Sofle Hardware: 4x M2x6mm 90-deg KM Countersunk Screws + 2x M2x12xΦ3.0mm Round Brass Standoffs
+ Anti-Puncture Battery Bay sized cleanly for 704050 (1800 mAh) / 604050 / 603450 LiPo.

World coordinate system (standing upright on desk):
    X: Carrier PCB centered at X = 0.0 (X in [-27.0, +27.0]);
       Shell spans X in [-37.20, +31.60] (body_w = 68.80 mm, body_cx = -2.80 mm)
    Y: Front CRT face (0.0) -> Rear tapered CRT back (+35.80 mm), depth = 35.80 mm
    Z: Desk surface (0.0) -> Macintosh roof (+67.50 mm), height = 67.50 mm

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
    pcb_front_y: float = 11.60         # Clears 4.0mm LCD stack (4.25..8.25) + 2.54mm 8P header + 2.0mm LCD SMD + <=1.2mm front tails
    pcb_z0: float = 6.00

    # Mini Macintosh 128K Precision Slim Upright-Print Shell (68.8 W x 35.8 D x 67.5 H mm)
    # X spans [-37.20, +31.60] -> body_cx = -2.80 mm, body_w = 68.80 mm (-2.80 mm slimmer width vs 71.6!)
    body_w: float = 68.80
    body_cx: float = -2.80
    body_z0: float = 4.40              # Top of 45-deg self-supporting chamfered plinth waist (Z = 0..2.20 foot -> 2.20..4.60 loft!)
    body_z1: float = 67.50             # Clean >=0.73mm roof above Ø4.40 teardrop upper M2 tunnels & >=0.675mm bottom wall under Ø3.25 brass standoff sockets!
    front_depth: float = 17.40         # EXACT 50/50 split through mid-mount USB-C (usbc_y = 17.40): ZERO thin bridge, monolithic mac_front electronics datum!
    mid_depth: float = 35.80           # CRT rear apex at Z = 21.5 mm (-6.50 mm slimmer depth vs 42.30!)
    top_rear_depth: float = 32.20      # Tapered CRT top-rear depth (>=0.97mm clear behind 704050 cell & PCM!)
    bot_rear_depth: float = 32.20      # Lower-rear depth (>=0.97mm clear behind 704050 cell!)
    pivot_z: float = 21.50             # Height of the CRT rear belly ridge
    total_depth: float = 35.80
    rear_taper: float = 2.00
    outer_r: float = 2.40              # Classic Macintosh rounded front perimeter (blends seamlessly with 45-deg plinth waist & mac_back side chamfers!)
    front_chamfer: float = 0.85

    # 45-deg Self-Supporting Chamfered Macintosh Plinth (Z=0..2.20 foot -> Z=2.20..4.60 loft) + 6 host Φ6x2mm N52 magnets
    plinth_inset: float = 2.60         # Left/Right foot inset (2.60 -> 1.60 @ 67.4 deg); Front Y=2.20->0.85 @ 60.6 deg; Rear Y=30.20->32.20 @ 50.2 deg!
    plinth_rear_inset: float = 2.00    # Rear foot inset -> plinth_y1 = bot_rear_depth - 2.00 = 30.20 mm (50.2 deg loft, zero support!)
    plinth_foot_h: float = 2.20
    magnet_dia: float = 6.25
    magnet_depth: float = 2.15
    magnet_skin: float = 0.64          # Exact 4 layers @ 0.16mm -> zero slicer pinholes, strong N52 grip
    magnet_xs: tuple[float, float] = (-16.80, 11.20)   # Symmetric around body_cx (-2.80 ± 14.00); clears R3.15 bottom M2 tunnels by 1.42mm!
    magnet_y: float = 23.80            # Dead-centered in mac_back plinth (Y=17.42..30.20 -> >=3.25mm wall front & rear!)
    # 4 rear hidden magnets in outer side columns (body_cx ± 26.50, 45-deg teardrop-crowned pockets -> zero top sag!)
    rear_mag_xs: tuple[float, float] = (-29.30, 23.70)
    rear_mag_s: tuple[float, float] = (7.00, 31.14)    # Distance along sloped upper-rear CRT plane (Δs = 24.14 mm)
    rear_mag_skin: float = 0.64        # Exact 4 layers @ 0.16mm -> zero pinholes!
    wedge_w: float = 62.00             # Matches ±26.50 rear magnets cleanly around body_cx = -2.80
    wedge_ab_len: float = 42.50

    # REAL Goldenmorning GMT020-02-8P VER:1.21 2.0" ST7789V 320x240 4:3 IPS Module (official mechanical drawing):
    oled_cx: float = -0.54
    oled_cz: float = 42.84
    oled_mod_cx: float = -3.30
    oled_mod_w: float = 62.00
    oled_mod_h: float = 37.10
    oled_bl_w: float = 51.20
    oled_bl_h: float = 35.70
    oled_glass_offset_z: float = 0.00
    oled_win_w: float = 41.00
    oled_win_h: float = 30.80
    crt_hood_w: float = 47.00
    crt_hood_h: float = 35.40
    crt_hood_depth: float = 1.55
    oled_acrylic_w: float = 44.00      # Clean integer dimensions for laser-cut acrylic (44 x 34 x 1.5 mm, R2)
    oled_acrylic_h: float = 34.00
    oled_acrylic_thick: float = 1.50

    # Right chin: Floppy Drive Slot = SW1 Kailh Choc V1 low-profile switch (LOCKED to ordered PCB!)
    # Upgraded 4.00 mm thick cap sitting +3.00 mm proud -> stops at +0.20 mm proud even at FULL +2.80 mm bottom-out!
    sw1_x: float = 11.50
    sw1_z: float = 15.20
    choc_cutout: float = 14.10
    floppy_cap_w: float = 17.00
    floppy_cap_h: float = 8.60
    floppy_cap_thick: float = 4.00
    floppy_cap_proud: float = 3.00

    # Left chin: Classic Mac mini rainbow badge + 3 deep-guided anti-misalignment pill buttons (+1.00 mm proud!)
    badge_x: float = -25.00
    badge_z: float = 15.20
    badge_w: float = 4.20
    badge_h: float = 5.00

    sw2_xz: tuple[float, float] = (-11.50, 18.00)
    sw3_xz: tuple[float, float] = (-4.50, 18.00)
    sw4_xz: tuple[float, float] = (-8.00, 11.80)
    k23_w: float = 4.60
    k23_h: float = 3.40
    k4_w: float = 11.60
    k4_h: float = 3.40
    btn_clear: float = 0.18
    chin_btn_proud: float = 1.00       # +1.00 mm proud of front face Y=0 for crisp tactile press!

    # Translucent PETG internal RGB diffuser positions (locked to ordered PCB!)
    led1_xz: tuple[float, float] = (-19.00, 57.50)
    led2_xz: tuple[float, float] = (19.00, 57.50)

    # Rear electronics & ports — Photogrammetry-Calibrated 捷兴泰 13-Pin ProMicro nRF52840 on standard 2.54 mm header:
    #   pcb_back_y = 13.20; 2.54mm header = 13.20..15.74; ProMicro PCB = 15.74..17.34;
    #   Mid-mount/sunken USB-C metal shell sits at Y = pcb_back_y + 2.60 .. +5.80 (15.80..19.00), center = 17.40 (= front_depth!)
    #   Real rear pin tails end around Y = pcb_back_y + 6.20 (19.40 mm).
    u1_x0: float = -26.60
    u1_x1: float = 6.70
    u1_z0: float = 32.00
    u1_z1: float = 50.00
    u1_header_h: float = 2.54
    u1_pcb_thick: float = 1.60
    usbc_z: float = 41.00
    usbc_y: float = 17.40              # Exact photogrammetry mid-mount USB-C center (= front_depth -> 50/50 split, ZERO thin seam wall!)
    usbc_w: float = 14.20              # Clears 12.2mm USB-C plug overmolds with 1.0mm/side clearance
    usbc_h: float = 8.20               # ±4.10mm symmetric around 17.40 (13.30..21.50), plus symmetric 0.70mm outer bezel (12.60..22.20)!

    # Dedicated 1.20 mm slide-in PETG Anti-Puncture Battery Isolation Bulkhead
    shield_y0: float = 20.80           # pcb_back_y + 7.60 -> 1.40mm clear of real 6.2mm rear ProMicro pin tails & clears seam grooves!
    shield_thick: float = 1.20         # Solid PETG barrier plate (Y = 20.80 .. 22.00, printed flat -> mirror smooth!)

    # Slim Anti-Puncture Battery Bay — Sized cleanly for 704050 (1800 mAh: 40 x 50 x 7.0-7.4 mm + 3.0mm PCM)
    # Also drop-in compatible with 603450 (1200 mAh) & 604050 (1500 mAh)!
    bat_cx: float = -0.90              # Centered cleanly between R3.15 left M2 tunnel (-21.35) & right rear magnet boss (+19.45)!
    bat_w: float = 40.00               # 704050 width (X in [-20.90, +19.10])
    bat_h: float = 50.00               # Vertical bare cell length along Z (Z in [7.60, 57.60])
    bat_pcm_h: float = 3.00            # Real top PCM protection PCB + Kapton wrap (Z in [57.65, 60.65])
    bat_thick: float = 7.40            # Verified against 704050 (7.0mm nominal + 0.40mm swell/tape margin -> Y in [22.30, 29.70])
    bat_y0: float = 22.30              # 0.30 mm behind smooth back of 1.20 mm anti-puncture shield (Y = 22.00)
    bat_z0: float = 7.60               # Seated on 1.0 mm floor pad above 6.6 mm inner floor

    # Right flank ALPS SSSS811101 power switch & RSW1 reset (100% UNBROKEN inside monolithic mac_front!)
    sw_pwr_z: float = 26.50
    sw_pwr_y: float = 13.90            # Exact ALPS SSSS811101 actuator nub Y center (pcb_back_y + 0.70 = 13.90)
    sw_pwr_track_y: float = 14.00      # Unbroken mac_front slider slot & scallop center (0.68mm rim, 1.70mm slot wall before 17.38!)
    rsw1_z: float = 57.50
    rsw1_y: float = 14.05              # Exact C136662 K2-1114SA-A4SW-06 plunger Y center (pcb_back_y + 0.85 = 14.05)
    rsw1_bore_y: float = 13.15         # Unbroken mac_front keyed bore & crater center (0.73mm crater rim, 1.55mm collar wall before 17.38!)

    # Rear 8-pin J_EXP remains on PCB; shell stays sealed cleanly by default
    expose_jexp_hatch: bool = False
    jexp_x: float = -12.00
    jexp_z: float = 16.50
    jexp_w: float = 11.40
    jexp_h: float = 6.40

    # 4-Corner M2 x 6 mm KM Countersunk (or Pan) Fastening + 2x M2 x 12 x Φ3.0 mm Round Brass Standoffs:
    #   Bottom MH1/MH2 locked to ordered PCB holes (X = ±24.50, Z = 8.50), M2x6 threads 2.40mm into mac_front pilot!
    #   Upper  MH3/MH4 roof-fused (X = -24.80 / +21.80, Z = 64.45), M2x12xΦ3.0 brass standoffs glued into Φ3.25 teardrop sockets;
    #          M2x6 engages 3.78mm (~9.5 full metal threads!) into solid brass!
    mh_xs: tuple[float, float] = (-24.50, 24.50)
    mh_z: float = 8.50
    mh_top_xs: tuple[float, float] = (-24.80, 21.80)
    mh_top_z: float = 64.45
    standoff_dia: float = 3.00
    standoff_len: float = 12.00
    standoff_hole_dia: float = 3.25    # Proven Sofle glue-in blind socket diameter (teardrop-crowned!)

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
