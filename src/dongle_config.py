"""Centralized parametric configuration for the Sofle-Dongle v1 Mini Macintosh 128K Edition
— Real GMT020-02-8P 2.0" ST7789V (62.0 x 37.1 mm, zero-trim!) + Standard 2.54mm 8P Header
+ Integer 44x34x1.5mm Acrylic + Expanded Anti-Puncture Battery Bay (fits 603450 1200mAh up to 804050 2000mAh!).

World coordinate system (standing upright on desk):
    X: Carrier PCB centered at X = 0.0 (X in [-27.0, +27.0]);
       Shell spans X in [-37.00, +30.60] (body_w = 67.60 mm, body_cx = -3.20 mm) so the full
       62.00 x 37.10 mm GMT020-02-8P drops in with ZERO board trimming while keeping the
       right-flank ALPS power switch & reset pin crisp and accessible!
    Y: Front CRT face (0.0) -> Rear tapered CRT back (+36.8 mm), depth = 36.8 mm
    Z: Desk surface (0.0) -> Macintosh roof (+65.6 mm), height = 65.6 mm

PCB local -> World mapping (vertical 54.0 x 56.0 x 1.60 mm carrier PCB — UNCHANGED for ordered PCB!):
    X_world = x_pcb - 27.00
    Z_world = y_pcb + 6.00
    PCB front (+Z_pcb) sits at Y = 10.80 mm (facing -Y toward user; fits standard 2.54mm 8P LCD header!);
    PCB back  (-Z_pcb) sits at Y = 12.40 mm (facing +Y into tapered rear CRT shell).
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
    pcb_front_y: float = 10.80         # Clears 4.0mm LCD stack + 2.54mm standard 8P header spacer + 2.0mm LCD rear SMD!
    pcb_z0: float = 6.00

    # Mini Macintosh 128K Zero-Trim Compact Shell (67.6 W x 36.8 D x 65.6 H mm)
    # X spans [-37.00, +30.60] -> body_cx = -3.20 mm, body_w = 67.60 mm
    body_w: float = 67.60
    body_cx: float = -3.20
    body_z0: float = 4.40              # Base plinth height (floating Macintosh shadow gap)
    body_z1: float = 65.60             # Total height = 65.6 mm
    front_depth: float = 14.20         # Seam between mac_front and mac_back (keeps USB-C 100% inside mac_back!)
    mid_depth: float = 36.80           # CRT rear apex at Z = 21.5 mm
    top_rear_depth: float = 32.50      # Tapered CRT top-rear depth (gives >=0.9mm rear clearance even for 8.2mm 804050!)
    bot_rear_depth: float = 32.60      # Expanded lower-rear depth -> >=0.48mm clear even for fat 8.2mm 804050 (2000mAh)!
    pivot_z: float = 21.50             # Height of the CRT rear belly ridge
    total_depth: float = 36.80
    rear_taper: float = 2.00
    outer_r: float = 3.00
    front_chamfer: float = 0.85

    # Recessed Macintosh base pedestal (plinth) + 4 rear hidden Φ6x2mm N52 magnets (6 total in host!)
    plinth_inset: float = 2.20
    magnet_dia: float = 6.25
    magnet_depth: float = 2.15
    magnet_skin: float = 0.64          # Exact 4+ layers @ 0.16mm -> zero slicer pinholes, strong N52 grip
    magnet_xs: tuple[float, float] = (-17.20, 10.80)   # Symmetric around body_cx (-3.20 ± 14.00); clears R2.75 M2 bosses by 1.43mm!
    magnet_y: float = 22.00
    # 4 rear hidden magnets in empty left/right columns (body_cx ± 26.60 -> clear battery bay width = 44.45 mm!)
    rear_mag_xs: tuple[float, float] = (-29.80, 23.40)
    rear_mag_s: tuple[float, float] = (7.00, 31.14)    # Distance along sloped upper-rear CRT plane (Δs = 24.14 mm)
    rear_mag_skin: float = 0.64        # Exact 4 layers @ 0.16mm -> zero pinholes!
    wedge_w: float = 62.00                             # Matches ±26.60 rear magnets cleanly around body_cx = -3.20!
    wedge_ab_len: float = 42.50                        # Extends +4.5mm up rear slope so upper magnet socket has >=1.6mm solid backing!

    # REAL Goldenmorning GMT020-02-8P VER:1.21 2.0" ST7789V 320x240 4:3 IPS Module (official mechanical drawing):
    #   PCB: 62.00 x 37.10 x 1.20 mm; 8P header 2.80mm from right edge (J_LCD at X=+24.90 -> PCB X in [-34.30, +27.70])
    #   Pin 1 (GND, Z=52.09) is 9.30mm from top edge -> PCB Z in [24.29, 61.39], center Z = 42.84 (clears SW1 by +2.19mm!)
    #   BL metal frame: 51.20 x 35.70 mm (centered on PCB at X=-3.30, Z=42.84); Front-to-PCB-rear = 4.00 mm; Rear SMD <= 2.00 mm
    #   Active 4:3 CRT screen (40.80 x 30.60 mm): X in [-20.94, +19.86] -> center oled_cx = -0.54 mm, oled_cz = 42.84 mm!
    oled_cx: float = -0.54             # Exact active 4:3 CRT screen center X from GMT020-02-8P drawing!
    oled_cz: float = 42.84             # Exact active 4:3 CRT screen center Z from GMT020-02-8P drawing!
    oled_mod_cx: float = -3.30         # Exact 62.00 mm GMT020-02-8P PCB center X (X in [-34.30, +27.70])
    oled_mod_w: float = 62.00
    oled_mod_h: float = 37.10          # Exact 37.10 mm GMT020-02-8P PCB height (Z in [24.29, 61.39])
    oled_bl_w: float = 51.20           # Exact 51.20 mm backlight/metal frame width
    oled_bl_h: float = 35.70           # Exact 35.70 mm backlight/metal frame height
    oled_glass_offset_z: float = 0.00
    oled_win_w: float = 41.00          # Full 40.80 x 30.60 mm 4:3 active window
    oled_win_h: float = 30.80
    crt_hood_w: float = 47.00          # Classic deep-beveled 4:3 Macintosh CRT hood
    crt_hood_h: float = 35.40
    crt_hood_depth: float = 1.55       # Leaves robust >=0.85mm front retaining ledge before acrylic/PETG lens at Y=2.40!
    oled_acrylic_w: float = 44.00      # Clean integer dimensions for Taobao laser-cut acrylic (44 x 34 x 1.5 mm, R2)
    oled_acrylic_h: float = 34.00
    oled_acrylic_thick: float = 1.50   # Standard 1.50 mm acrylic (matches Sofle OLED shield)

    # Right chin: Floppy Drive Slot = SW1 Kailh Choc V1 low-profile switch (LOCKED to ordered PCB!)
    sw1_x: float = 11.50
    sw1_z: float = 15.20
    choc_cutout: float = 14.10
    floppy_cap_w: float = 17.00
    floppy_cap_h: float = 8.60

    # Left chin: Classic Mac mini rainbow badge + 3 tiny refined pill micro-buttons (SW2/3/4 locked to ordered PCB!)
    badge_x: float = -26.50            # Positioned cleanly on far-left chin of 67.6 mm shell
    badge_z: float = 15.20
    badge_w: float = 4.20
    badge_h: float = 5.00

    sw2_xz: tuple[float, float] = (-11.50, 18.00)
    sw3_xz: tuple[float, float] = (-4.50, 18.00)
    sw4_xz: tuple[float, float] = (-8.00, 11.80)
    k23_w: float = 5.00
    k23_h: float = 3.40
    k4_w: float = 12.00
    k4_h: float = 3.40
    btn_clear: float = 0.28

    # Translucent PETG internal RGB diffuser positions (locked to ordered PCB!)
    led1_xz: tuple[float, float] = (-19.00, 57.50)
    led2_xz: tuple[float, float] = (19.00, 57.50)

    # Rear electronics & ports — REAL standard 2.54mm header ProMicro nRF52840 stackup:
    u1_x0: float = -26.60
    u1_x1: float = 6.70
    u1_z0: float = 32.00
    u1_z1: float = 50.00
    u1_header_h: float = 2.54
    u1_pcb_thick: float = 1.60
    usbc_z: float = 41.00
    usbc_y: float = 18.14              # Exact real center of USB-C receptacle (12.40 + 2.54 + 1.60 + 1.60)
    usbc_w: float = 13.60              # Generous recessed tunnel for straight/L-plug USB-C overmolds (12.2mm wide)
    usbc_h: float = 8.00               # Clears 6.5mm tall USB-C overmold cleanly

    # Dedicated 1.20 mm slide-in PETG Anti-Puncture Battery Isolation Bulkhead
    shield_y0: float = 20.50           # 0.76 mm clear behind ProMicro USB-C (19.74) & 2.56 mm behind sharp pin tips!
    shield_thick: float = 1.20         # Solid PETG barrier plate (Y = 20.50 .. 21.70, printed flat -> mirror smooth!)

    # Expanded Anti-Puncture Battery Bay (44.95 W x 56.80 H x 9.10..12.90 D mm!)
    # Verified against worst-case 804050 (2000 mAh: 40 W x 50 H + 3.0 PCM x 8.2 T mm) ->
    # ALSO drop-in compatible with 603450 (1200 mAh), 604050 (1500 mAh), 704050 (1800 mAh), and 803450 (1800 mAh)!
    bat_cx: float = -1.35              # Centered cleanly between reinforced R2.75 M2 bosses (-21.75) & right magnet boss (+19.02)!
    bat_w: float = 40.00               # Envelope verified up to 804050 (40 mm wide; clears 44.95mm bay by ~2.5mm/side!)
    bat_h: float = 50.00               # Vertical bare cell length along Z (Z in [7.6, 57.6])
    bat_pcm_h: float = 3.00            # Real top PCM protection PCB + Kapton wrap (Z in [57.6, 60.6])
    bat_thick: float = 8.20            # Envelope verified up to 8.0mm + 0.2mm swell (804050 2000mAh; 603450 is only 6.2mm!)
    bat_y0: float = 22.00              # 0.30 mm behind smooth back of 1.20 mm anti-puncture shield (Y=21.70)
    bat_z0: float = 7.60               # Seated on 1.0 mm floor pad above 6.6 mm inner floor

    # Right flank ALPS SSSS811101 power switch & RSW1 reset (locked to ordered PCB, shifted +1.20mm in Y!)
    sw_pwr_z: float = 26.50
    sw_pwr_y: float = 13.40
    rsw1_z: float = 57.50
    rsw1_y: float = 13.40

    # Rear 8-pin J_EXP remains on PCB; shell stays sealed cleanly by default
    expose_jexp_hatch: bool = False
    jexp_x: float = -12.00
    jexp_z: float = 16.50
    jexp_w: float = 11.40
    jexp_h: float = 6.40

    # Rear M2 assembly screw positions (LOCKED to ordered PCB MH1/MH2 at (2.5, 2.5)/(51.5, 2.5)!)
    mh_xs: tuple[float, float] = (-24.50, 24.50)
    mh_z: float = 8.50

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
