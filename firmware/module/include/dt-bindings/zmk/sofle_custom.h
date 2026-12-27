/*
 * Copyright (c) 2026 Sofle RGB v2.1 Improved — Sofle-Dongle v1
 * SPDX-License-Identifier: MIT
 */

#pragma once

/* Power-safe RGB commands (&sofle_rgb <cmd>) */
#define SRGB_TOG   0  /* Toggle ambient RGB on/off */
#define SRGB_ON    1  /* Force ambient RGB on */
#define SRGB_OFF   2  /* Force ambient RGB off */
#define SRGB_EFF   3  /* Next ambient effect (13 modes) */
#define SRGB_EFR   4  /* Previous ambient effect */
#define SRGB_HUI   5  /* Hue up (+10 deg fine step) */
#define SRGB_HUD   6  /* Hue down (-10 deg fine step) */
#define SRGB_BRI   7  /* Brightness up (+5% fine step) */
#define SRGB_BRD   8  /* Brightness down (-5% fine step) */
#define SRGB_IND   9  /* Toggle independent status indicators (Caps/Layer/BLE/Batt) */
#define SRGB_BATT  10 /* Show 1..0 gradient + 6-LED underglow battery gauge bar for 2.6s */
#define SRGB_SPI   11 /* Effect speed up (1..5) */
#define SRGB_SPD   12 /* Effect speed down (1..5) */
#define SRGB_DEC   13 /* Cycle reactive afterglow decay (SHRT / MID / LONG) */
#define SRGB_SAI   14 /* Saturation up (+10% fine step, 0%=white, 100%=vivid) */
#define SRGB_SAD   15 /* Saturation down (-10% fine step) */
#define SRGB_BOOST 16 /* Toggle battery RGB full-power unlock (bypass 20mA/density cap) */

/* Internal absolute sync commands used across split halves */
#define SRGB_SYNC_STATE 17
#define SRGB_SYNC_LAYER 18
#define SRGB_SYNC_WAKE  19
#define SRGB_SOFT_OFF   20 /* Broadcast soft-off to keyboard peripherals (Dongle stays awake) */

/* Dongle Vibe Coding & control commands (&sofle_vibe <cmd>) */
#define VIBE_DICTATION       0  /* Toggle Vibe/Voice dictation state on 9-LED ring + emit host event */
#define VIBE_PAGE_NEXT       1  /* Cycle Dongle 2.0" ST7789V IPS to next page */
#define VIBE_PAGE_PREV       2  /* Cycle Dongle 2.0" ST7789V IPS to previous page */
#define VIBE_OUT_TOG         3  /* Toggle Dongle USB/BLE output channel */
#define VIBE_SOFT_OFF_HALVES 4  /* Broadcast soft-off to Left & Right keyboard halves */
#define VIBE_RING_TOG        5  /* Toggle Dongle 9x SK6812MINI-E ring on/off (AO3401A 0.000 mA cutoff) */
#define VIBE_RING_MODE       6  /* Cycle Dongle 9-LED ring effect (RAINBOW/MAC84/COMET/BREATHE/OFF) */
#define VIBE_ACCEPT          7  /* Emit ACCEPT event + clear local WAIT alert flash (paired w/ RET) */
#define VIBE_ACCEPT_ALL      8  /* Emit ACCEPT_ALL event (paired w/ Cmd+RET) */
#define VIBE_ABORT           9  /* Emit ABORT event (paired w/ ESC) */
#define VIBE_KILL            10 /* Emit KILL event (paired w/ Ctrl+C) */
#define VIBE_MODE_CYCLE      11 /* Emit MODE_CYCLE event (paired w/ Shift+Tab) */
#define VIBE_FOCUS_WAIT      12 /* Request host bridge to focus waiting AI window (fallback: OUT_TOG) */
#define VIBE_DONGLE_RESET    13 /* Safe Central-locality warm reset of the Dongle itself */
#define VIBE_DONGLE_BOOT     14 /* Safe Central-locality UF2 bootloader entry on the Dongle itself */
#define VIBE_THEME_PREV      15 /* Previous HD theme & jump to Page 1 stage from any page */
#define VIBE_THEME_NEXT      16 /* Next HD theme & jump to Page 1 stage from any page */
#define VIBE_THEME_AUTO      17 /* Cycle Dongle theme auto-mode: RAND -> SEQ -> LOCK */

/* OLED page switching commands (&sofle_oled <cmd>) */
#define OLED_NEXT      0  /* Cycle both halves to next page (keeps L/R complementary) */
#define OLED_PREV      1  /* Cycle both halves to previous page */
#define OLED_SET_PET   2  /* Jump to Page 1: Bongo Cat Pet */
#define OLED_SET_WPM   3  /* Jump to Page 2: WPM Waveform + Odometer */
#define OLED_SET_DASH  4  /* Jump to Page 3: Dashboard + Screensaver */
#define OLED_L_NEXT    5  /* Cycle ONLY Left OLED page (auto-links on P11..P20) */
#define OLED_R_NEXT    6  /* Cycle ONLY Right OLED page (auto-links on P11..P20) */
#define OLED_SET_LUNA  7  /* Jump to Page 4: Luna Pixel Dog (Sit/Walk/Run/Bark) */
#define OLED_SET_MTRX  8  /* Jump to Page 5: Matrix Rain + Hex Odometer */
#define OLED_SET_RADR  9  /* Jump to Page 6: Doppler Weather Radar + Dynamic Sky */
#define OLED_SET_EYES  10 /* Jump to Page 11: Dual-Screen Linked Cyber Eyes (L+R) */
#define OLED_SET_WALK  11 /* Jump to Page 12: Cross-Screen Walking Pet (68px Stage) */

/* Internal split phase/state sync command (Central -> Peripheral) */
#define OLED_SYNC_LINK 12

/* Toggle automatic cycling across all 20 OLED effects (synced L+R) */
#define OLED_AUTO      13
#define OLED_SPI       14 /* Auto-cycle faster (shorter interval: 4h->1h->30m->15m->5m->1m) */
#define OLED_SPD       15 /* Auto-cycle slower (longer interval: 1m->5m->15m->30m->1h->4h) */
#define OLED_OS        16 /* Cycle active host device OS tag (MAC / WIN / IOS / LNX) */
#define OLED_SET_FISH  17 /* Jump to Page 13: Dual-Screen Split Aquarium */
#define OLED_SET_DUEL  18 /* Jump to Page 14: Cross-Screen Starfighter Laser Duel */
#define OLED_SET_WAVE  19 /* Jump to Page 15: Dual-Screen ECG & Energy Pulse Wave */
#define OLED_SET_STRM  20 /* Jump to Page 16: Dual-Screen Panoramic Weather Storm */
#define OLED_SYNC_META 21 /* Internal split auto-cycle, speed, L/R pages & FX sync */
#define OLED_RAND      22 /* Toggle random vs sequential OLED auto-cycle order (default random ON) */
#define OLED_EGG       23 /* Trigger random unseen 7s dual-screen easter egg spectacle */
#define OLED_EGG_FW    24 /* Easter egg 1: Full-sky fireworks + city skyline */
#define OLED_EGG_TORN  25 /* Easter egg 2: Supercell spinning tornado */
#define OLED_EGG_DRGN  26 /* Easter egg 3: Dual-screen round-trip alien dragon */
#define OLED_EGG_UFO   27 /* Easter egg 4: UFO tractor beam abduction */
#define OLED_EGG_METR  28 /* Easter egg 5: 68px diagonal meteor shower */
#define OLED_EGG_RCKT  29 /* Easter egg 6: Twin rocket liftoff & stage separation */
#define OLED_EGG_WHAL  30 /* Easter egg 7: Dual-ocean whale double breach */
#define OLED_EGG_NOVA  31 /* Easter egg 8: Dual-screen black-hole supernova shockwave */
#define OLED_SET_HELIX 32 /* Jump to Page 7: 3D DNA Double Helix */
#define OLED_SET_CUBE  33 /* Jump to Page 8: 3D Rotating Polyhedra (CUBE/OCTA/TESS/PYRA) */
#define OLED_SET_GRID  34 /* Jump to Page 9: 3D Synthwave Outrun Horizon Grid */
#define OLED_SET_GLOBE 35 /* Jump to Page 10: 3D Ringed Wireframe Planet */
#define OLED_SET_MESH  36 /* Jump to Page 17: Dual-Screen 3D Low-Altitude Topo Contour */
#define OLED_SET_TRNCH 37 /* Jump to Page 18: Dual-Screen 3D Rolling Flight Trench */
#define OLED_SET_DONUT 38 /* Jump to Page 19: Dual-Screen 3D Bayer-Dithered Torus (Donut) */
#define OLED_SET_WARP  39 /* Jump to Page 20: Dual-Screen 3D Hyperspace Starfield Warp */
