/*
 * Copyright (c) 2026 Sofle RGB v2.1 Improved — Sofle-Dongle v1
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Shared RGB telemetry for OLED Dashboard & Toast popups (13 effects -> 4 bits) */
enum sofle_rgb_effect {
    SOFLE_RGB_EFF_RIPPLE = 0,     /* Per-key reactive ripple glow */
    SOFLE_RGB_EFF_CROSS = 1,      /* Per-key reactive crosshair laser (row + col) */
    SOFLE_RGB_EFF_SPLASH = 2,     /* QMK Multisplash: full-board rainbow shockwave on keypress */
    SOFLE_RGB_EFF_RAINBOW = 3,    /* QMK Cycle Left-Right: horizontal rainbow wave */
    SOFLE_RGB_EFF_PINWHEEL = 4,   /* QMK Pinwheel: rotating 360-deg rainbow vortex */
    SOFLE_RGB_EFF_BEACON = 5,     /* QMK Cycle Out-In: expanding concentric rainbow rings */
    SOFLE_RGB_EFF_AURORA = 6,     /* Dual-tone aurora wave along columns */
    SOFLE_RGB_EFF_SWIRL = 7,      /* Strip-order rainbow ribbon */
    SOFLE_RGB_EFF_RAIN = 8,       /* QMK Digital Rain: falling glowing columns */
    SOFLE_RGB_EFF_STAR = 9,       /* Starlight firefly twinkle (naturally low-density) */
    SOFLE_RGB_EFF_BREATHE = 10,   /* Smooth breathing */
    SOFLE_RGB_EFF_SOLID = 11,     /* Solid color (SAT=0 for pure white!) */
    SOFLE_RGB_EFF_UNDERGLOW = 12, /* Bottom underglow LEDs only */
    SOFLE_RGB_EFF_COUNT = 13,
};

struct sofle_rgb_status {
    bool ambient_on;
    bool indicators_on;
    bool battery_boost; /* True when user unlocked full RGB power on battery */
    uint8_t effect;
    uint8_t brightness;    /* 5..100 user level */
    uint8_t saturation;    /* 0..100 user level */
    uint16_t hue;          /* 0..350 */
    bool usb_powered;
    bool peer_usb_powered; /* Central only: Right half has USB 5V VBUS */
    uint16_t est_ma;       /* Estimated ambient + indicator mA */
    uint8_t active_layer;  /* Synced active layer index (0=BASE, 1=FUNC, 2=RAIS, 3=ADJ, 4=CODE) */
};

void sofle_rgb_get_status(struct sofle_rgb_status *out);
bool sofle_split_is_connected(void);

/* OLED screen toast & page control hooks (implemented in sofle_oled_screen.c)
 *   Solo Bank (0..9):     PET, WPM, DASH, LUNA, MTRX, RADR, HELIX, CUBE, GRID, GLOBE
 *   Linked Bank (10..19): EYES, WALK, FISH, DUEL, WAVE, STRM, MESH, TRNCH, DONUT, WARP */
enum sofle_oled_page {
    SOFLE_OLED_PAGE_PET   = 0,
    SOFLE_OLED_PAGE_WPM   = 1,
    SOFLE_OLED_PAGE_DASH  = 2,
    SOFLE_OLED_PAGE_LUNA  = 3,
    SOFLE_OLED_PAGE_MTRX  = 4,
    SOFLE_OLED_PAGE_RADR  = 5,
    SOFLE_OLED_PAGE_HELIX = 6,
    SOFLE_OLED_PAGE_CUBE  = 7,
    SOFLE_OLED_PAGE_GRID  = 8,
    SOFLE_OLED_PAGE_GLOBE = 9,
    SOFLE_OLED_PAGE_EYES  = 10,
    SOFLE_OLED_PAGE_WALK  = 11,
    SOFLE_OLED_PAGE_FISH  = 12,
    SOFLE_OLED_PAGE_DUEL  = 13,
    SOFLE_OLED_PAGE_WAVE  = 14,
    SOFLE_OLED_PAGE_STRM  = 15,
    SOFLE_OLED_PAGE_MESH  = 16,
    SOFLE_OLED_PAGE_TRNCH = 17,
    SOFLE_OLED_PAGE_DONUT = 18,
    SOFLE_OLED_PAGE_WARP  = 19,
    SOFLE_OLED_PAGE_COUNT = 20,
};

#if IS_ENABLED(CONFIG_SOFLE_OLED_HUB) || IS_ENABLED(CONFIG_SOFLE_DONGLE_HUB)
void sofle_oled_notify_toast(const char *line1, const char *line2);
void sofle_oled_notify_system(const char *line1, const char *line2);
uint8_t sofle_oled_get_page(void);
void sofle_oled_set_page(uint8_t page);
#else
static inline void sofle_oled_notify_toast(const char *line1, const char *line2) {
    (void)line1;
    (void)line2;
}
static inline void sofle_oled_notify_system(const char *line1, const char *line2) {
    (void)line1;
    (void)line2;
}
static inline uint8_t sofle_oled_get_page(void) { return 0; }
static inline void sofle_oled_set_page(uint8_t page) { (void)page; }
#endif

#if IS_ENABLED(CONFIG_SOFLE_OLED_HUB)
void sofle_oled_sync_peer(void);
void sofle_oled_note_peer_activity(void);
void sofle_oled_set_peer_battery(uint8_t pct, bool valid);
void sofle_oled_flush_nvs_now(void);
#else
static inline void sofle_oled_sync_peer(void) {}
static inline void sofle_oled_note_peer_activity(void) {}
static inline void sofle_oled_set_peer_battery(uint8_t pct, bool valid) {
    (void)pct;
    (void)valid;
}
static inline void sofle_oled_flush_nvs_now(void) {}
#endif

/* Vibe Coding / Dongle status state machine (V1 local + V2 USB/BLE host push API) */
enum sofle_vibe_state {
    SOFLE_VIBE_IDLE = 0,
    SOFLE_VIBE_VOICE = 1,    /* Local dictation / mic active (cyan breathe) */
    SOFLE_VIBE_THINKING = 2, /* V2 host push: AI thinking (blue breathe) */
    SOFLE_VIBE_WAITING = 3,  /* V2 host push: awaiting approval (amber double-pulse) */
    SOFLE_VIBE_DONE = 4,     /* V2 host push: task complete (green steady 5s) */
    SOFLE_VIBE_ERROR = 5,    /* V2 host push: error / alert (red fast pulse) */
};

enum sofle_dongle_page {
    SOFLE_DONGLE_PAGE_DASH = 0, /* WPM waveform, odometer, power/FPS, sleep countdown */
    SOFLE_DONGLE_PAGE_PET = 1,  /* FW 2.4 10-theme Macintosh / Pixel Pet / Effect stage */
    SOFLE_DONGLE_PAGE_STAT = 2, /* L/R 4-row split map + twin live OLED mirrors + telemetry */
    SOFLE_DONGLE_PAGE_VIBE = 3, /* Vibe Coding status & active control deck */
    SOFLE_DONGLE_PAGE_COUNT = 4,
};

enum sofle_art_theme {
    SOFLE_ART_MAC84 = 0,     /* 1984 System 1.0 Finder desktop simulation */
    SOFLE_ART_HELLO84 = 1,   /* 1984 keynote cursive hello. + 6-color Apple rainbow */
    SOFLE_ART_TOASTERS = 2,  /* 1989 Mac After Dark Flying Toasters screensaver */
    SOFLE_ART_BONGO = 3,     /* Cozy desk Bongo Cat w/ 180-deg rotated Sofle split */
    SOFLE_ART_LUNA = 4,      /* Shiba/Corgi pixel pup sprinting across dusk parallax */
    SOFLE_ART_WALK = 5,      /* Night city rooftop orange tabby chasing golden fish */
    SOFLE_ART_EYES = 6,      /* Layered neon cyber visor eyes w/ gaze & expressions */
    SOFLE_ART_EQ = 7,        /* Retro 6-color Apple rainbow typing spectrum + scope */
    SOFLE_ART_MATRIX = 8,    /* Full-color emerald/cyan digital rain + HEX keys */
    SOFLE_ART_SYNTH = 9,     /* 1984 Outrun striped sunset + 3D perspective grid */
    SOFLE_ART_RADAR = 10,    /* HD tactical emerald sonar radar w/ phosphor sweep & blips */
    SOFLE_ART_AQUARIUM = 11, /* HD sunlit coral reef aquarium w/ clownfish & angelfish */
    SOFLE_ART_DUEL = 12,     /* HD deep-space starfighter laser dogfight w/ shields */
    SOFLE_ART_STORM = 13,    /* HD coastal thunderstorm horizon + lighthouse beam */
    SOFLE_ART_HELIX = 14,    /* HD 3D depth-shaded cyan/magenta rotating DNA double helix */
    SOFLE_ART_CUBE = 15,     /* HD 3D rotating neon hypercube / polyhedron wireframe */
    SOFLE_ART_GLOBE = 16,    /* HD 3D rotating ringed Saturn hologram globe + moon */
    SOFLE_ART_TERRAIN = 17,  /* HD 3D altitude-colored holographic topo mountain valley */
    SOFLE_ART_TRENCH = 18,   /* HD 3D banking sci-fi canyon flight trench run + HUD */
    SOFLE_ART_DONUT = 19,    /* HD full-res Z-buffer 3D shaded iridescent holo torus */
    SOFLE_ART_WARP = 20,     /* HD 3D blazing warp starfield + sleek NCC starship */
    SOFLE_ART_UNICORN = 21,  /* HD RX-0 Unicorn Gundam transforming NT-D + 4 variants */
    SOFLE_ART_THEME_COUNT = 22,
};

enum sofle_dongle_ring_mode {
    SOFLE_RING_RAINBOW = 0, /* 360-deg independent flowing rainbow across all 9 LEDs */
    SOFLE_RING_MAC84 = 1,   /* Classic 1984 6-color Apple Macintosh rainbow shimmer */
    SOFLE_RING_COMET = 2,   /* Smooth angular-interpolated user-hue perimeter comet */
    SOFLE_RING_BREATHE = 3, /* Silky CIE-gamma raised-cosine breathing in user hue */
    SOFLE_RING_THEME = 4,   /* Representative active screen theme / AI Companion / keyboard RGB aura */
    SOFLE_RING_SOLID = 5,   /* Steady user-hue ambient glow (adjustable hue & brightness) */
    SOFLE_RING_OFF = 6,     /* Ambient ring OFF (AO3401A hardware cutoff = 0.000 mA) */
    SOFLE_RING_MODE_COUNT = 7,
};

enum sofle_vibe_companion {
    SOFLE_COMP_GEMINI = 0,   /* Google DeepMind Gemini (Blue-Violet Star Cat) */
    SOFLE_COMP_CODEX = 1,    /* OpenAI Codex (Celestial Ice White Dragon) */
    SOFLE_COMP_CLAUDE = 2,   /* Anthropic Claude (Warm Terracotta Daisy Lady) */
    SOFLE_COMP_GROK = 3,     /* xAI Grok (Obsidian-Crimson Gothic Rebel) */
    SOFLE_COMP_DEEPSEEK = 4, /* DeepSeek Whale Maid (Deep-Ocean Cobalt Whale Girl) */
    SOFLE_COMP_COUNT = 5,
};

enum sofle_milestone_egg {
    SOFLE_EGG_NONE      = 0,
    SOFLE_EGG_FIREWORKS = 1, /* 1. Grand Harbor Fireworks over Lit Skyline & Water Reflection */
    SOFLE_EGG_TORNADO   = 2, /* 2. Towering Supercell Funnel Vortex + Forked Cloud Lightning */
    SOFLE_EGG_DRAGON    = 3, /* 3. Round-Trip Cosmic Armored Dragon + Volumetric Plasma Breath */
    SOFLE_EGG_UFO       = 4, /* 4. 4-Act Alien Mothership Tractor Beam Abduction + Warp Jump */
    SOFLE_EGG_METEORS   = 5, /* 5. Blazing Diagonal Meteor Storm + Molten Lunar Crater Impacts */
    SOFLE_EGG_ROCKET    = 6, /* 6. Heavy Rocket Liftoff + Stage Separation + Orbital Burn */
    SOFLE_EGG_WHALE     = 7, /* 7. Bioluminescent Moonlit Ocean Whale Double Breach + Spray */
    SOFLE_EGG_SUPERNOVA = 8, /* 8. Black Hole Accretion Implosion -> Relativistic Supernova */
    SOFLE_EGG_COUNT     = 8,
};

#if IS_ENABLED(CONFIG_SOFLE_DONGLE_HUB)
struct sofle_vibe_snapshot {
    enum sofle_vibe_state state;
    char agent[12];    /* e.g., "AGY", "CLAUDE", "CODEX", "TERM", "LOCAL" */
    char title[48];    /* UTF-8 headline (supports CJK via W25Q128 SFNT font) */
    char detail[80];   /* UTF-8 tool/command/prompt snippet */
    uint8_t run_count;
    uint8_t wait_count;
    uint32_t elapsed_sec;
    int8_t progress;   /* -1 = indeterminate, 0..100 = percentage */
    bool host_managed; /* True when driven by USB/BLE host bridge */
    bool usb_link;     /* True if host spoke over USB CDC-ACM recently */
    bool ble_link;     /* True if BLE GATT Vibe notifications/writes active */
    int64_t updated_ms;
};

struct sofle_ext_font_info {
    bool flash_ready;
    bool font_valid;
    bool flash_busy;
    uint32_t flash_size_bytes;
    uint32_t glyph_count;
    uint16_t version;
    uint8_t line_height;
    uint8_t bpp;
};

void sofle_dongle_vibe_set_state(enum sofle_vibe_state state, const char *label);
void sofle_dongle_vibe_set_rich(enum sofle_vibe_state state, const char *agent,
                                uint8_t run_count, uint8_t wait_count,
                                uint32_t elapsed_sec, int8_t progress,
                                const char *title, const char *detail,
                                bool from_host, bool via_ble);
enum sofle_vibe_state sofle_dongle_vibe_get_state(char *label_out, size_t label_sz);
void sofle_dongle_vibe_get_snapshot(struct sofle_vibe_snapshot *out);
void sofle_dongle_led_key_pulse(uint8_t key_idx);
void sofle_dongle_led_notify_pulse(uint8_t r, uint8_t g, uint8_t b, uint32_t duration_ms);
void sofle_dongle_led_channel_pulse(bool is_usb, uint8_t bt_profile, bool connected);
void sofle_dongle_led_wake_sweep(uint8_t wake_style, uint32_t duration_ms);
void sofle_dongle_led_set_theme_hint(uint8_t theme_id, uint32_t accent_rgb24,
                                     uint32_t border_rgb24, bool on_pet_page);
void sofle_dongle_led_set_coding_hint(bool coding_mode, uint8_t companion,
                                      uint32_t accent_rgb24, uint32_t border_rgb24);
void sofle_dongle_led_force_sleep(void);
bool sofle_dongle_led_toggle_ring(void);
uint8_t sofle_dongle_led_next_mode(void);
void sofle_dongle_led_set_ring_mode(uint8_t mode);
void sofle_dongle_led_get_ring_status(bool *ambient_on, uint8_t *mode, bool *rail_active);
uint8_t sofle_dongle_led_adjust_brightness(int8_t delta_pct);
uint8_t sofle_dongle_led_set_brightness(uint8_t pct);
uint16_t sofle_dongle_led_adjust_hue(int16_t delta_deg);
uint16_t sofle_dongle_led_set_hue(uint16_t hue_deg);
uint8_t sofle_dongle_led_adjust_speed(int8_t delta);
uint8_t sofle_dongle_led_set_speed(uint8_t speed);
void sofle_dongle_led_get_prefs(uint8_t *brt_pct, uint16_t *hue_deg, uint8_t *speed);
void sofle_dongle_led_flush_save(void);
const char *sofle_dongle_ring_mode_name(uint8_t mode);
void sofle_dongle_screen_next_page(int8_t delta);
void sofle_dongle_screen_next_theme(void);
void sofle_dongle_screen_prev_theme(void);
void sofle_dongle_screen_set_theme(int8_t theme, bool auto_cycle);
void sofle_dongle_screen_cycle_theme_mode(void);
void sofle_dongle_screen_set_theme_mode(bool auto_cycle, bool auto_random);
uint8_t sofle_dongle_screen_get_companion(void);
uint8_t sofle_dongle_screen_step_companion(int8_t delta);
void sofle_dongle_screen_set_companion(uint8_t comp, bool notify);
const char *sofle_dongle_companion_name(uint8_t comp);
uint32_t sofle_dongle_companion_accent_hex(uint8_t comp);
uint32_t sofle_dongle_companion_border_hex(uint8_t comp);
bool sofle_dongle_screen_is_coding_mode(void);
bool sofle_dongle_coding_mode_toggle(void);
void sofle_dongle_coding_mode_set(bool on);
void sofle_dongle_screen_force_sleep(void);
void sofle_dongle_screen_flush_save(void);
void sofle_dongle_set_host_os_hint(uint8_t os_id, bool manual_lock);
void sofle_dongle_set_host_os_auto(void);
void sofle_dongle_screen_note_combo_hit(uint8_t combo_idx);
void sofle_dongle_screen_note_action(const char *label);
void sofle_dongle_screen_on_vibe_update(enum sofle_vibe_state prev, enum sofle_vibe_state next,
                                        bool from_host);
void sofle_dongle_screen_on_milestone(uint8_t kind, int64_t start_ms, int64_t until_ms,
                                      uint32_t key_count, bool is_auto_milestone);
void sofle_dongle_screen_cancel_milestone(void);
uint8_t sofle_dongle_get_connected_peers(void);
void sofle_dongle_get_rgb_summary(bool *ambient_on, uint8_t *effect, bool *usb_plus, bool *boost);
void sofle_dongle_get_kbd_oled_state(uint8_t *kbd_page_l, uint8_t *kbd_page_r, bool *auto_cycle,
                                     bool *auto_random, uint8_t *eye_gaze, uint8_t *eye_mood,
                                     int16_t *pet_world_x, bool *pet_dir_left,
                                     bool *easter_egg_active);
void sofle_dongle_get_half_telemetry(uint8_t half_idx, bool *connected, bool *usb_powered,
                                     uint8_t *batt_pct, bool *batt_valid);

struct sofle_dongle_hub_telemetry {
    bool rgb_ambient_on;
    uint8_t rgb_effect;
    uint8_t rgb_brightness;
    uint16_t rgb_hue;
    bool rgb_usb_plus;
    bool rgb_boost;
    uint32_t lifetime_keys;
    uint8_t connected_peers;
    bool oled_auto_cycle;
    bool oled_auto_random;
    uint8_t oled_cycle_pct;
    uint16_t oled_cycle_sec;
    uint16_t oled_rem_sec;
    uint8_t host_os;      /* Active output channel OS: 0=MAC, 1=WIN, 2=IOS, 3=LNX */
    bool host_os_auto;    /* True when active channel uses auto-detection (not manually locked) */
};

void sofle_dongle_get_hub_telemetry(struct sofle_dongle_hub_telemetry *out);

/* FW 2.5 Shared Pixel-Art Stage, Dual-OLED Sofle Map & Macintosh Boot/Wake Splash */
#include <lvgl.h>

#define SOFLE_ART_STAGE_W  150U
#define SOFLE_ART_STAGE_H  76U
#define SOFLE_ART_SOFLE_H  44U
#define SOFLE_ART_SPLASH_W 160U
#define SOFLE_ART_SPLASH_H 120U
#define SOFLE_ART_COMP_W   124U
#define SOFLE_ART_COMP_H   116U

struct sofle_art_comp_ctx {
    uint8_t companion; /* enum sofle_vibe_companion (0..4) */
    enum sofle_vibe_state vibe_state;
    uint32_t frame;
    int64_t now_ms;
    uint8_t wpm;
    bool coding_mode;
    bool typing_hit;
    bool caps_on;
};

struct sofle_art_splash_ctx {
    int64_t elapsed_ms;
    int64_t total_ms;
    uint8_t kbd_page_l;
    uint8_t kbd_page_r;
    uint8_t batt_dongle;
    uint8_t batt_l;
    uint8_t batt_r;
    bool batt_l_valid;
    bool batt_r_valid;
    bool half_usb_l;
    bool half_usb_r;
    bool usb_powered;
    bool is_usb_transport;
    uint8_t bt_profile;
    bool bt_connected;
    uint8_t wake_style; /* 0 = Apple cursive "hello.", 1 = Apple calligraphy "你好" */
};

struct sofle_art_egg_ctx {
    uint8_t kind;           /* 1..8 (enum sofle_milestone_egg) */
    int64_t elapsed_ms;     /* 0..7000 ms */
    int64_t total_ms;       /* 7000 ms */
    uint32_t key_count;     /* Lifetime key odometer at trigger */
    bool is_auto_milestone; /* True on automatic 1000-key hit; false on manual trigger */
};

/* Live held modifier bitmask for Page 1 & Page 2 key feedback */
#define SOFLE_MOD_SHIFT (1U << 0)
#define SOFLE_MOD_CTRL  (1U << 1)
#define SOFLE_MOD_ALT   (1U << 2)
#define SOFLE_MOD_GUI   (1U << 3)

/* Expressive special-key pulse IDs (mirroring Sofle OLED key feedback) */
enum sofle_art_key_fx {
    SOFLE_ART_FX_NONE  = 0,
    SOFLE_ART_FX_SPACE = 1,
    SOFLE_ART_FX_ENTER = 2,
    SOFLE_ART_FX_TAB   = 3,
    SOFLE_ART_FX_CAPS  = 4,
    SOFLE_ART_FX_BSPC  = 5,
    SOFLE_ART_FX_ESC   = 6,
};

struct sofle_art_ctx {
    uint32_t frame;
    int64_t now_ms;
    uint8_t wpm;
    uint8_t wpm_peak;
    uint32_t key_count;
    bool caps_on;
    bool left_hit;
    bool right_hit;
    uint8_t last_half;
    uint8_t bongo_paw;
    bool bongo_tapping;
    bool theme_auto;
    uint8_t kbd_page;   /* Left OLED page (and shared page on linked modes 10..19) */
    uint8_t kbd_page_r; /* Right OLED page (distinct from kbd_page on solo modes 0..9) */
    bool kbd_auto;
    bool kbd_rand;
    bool easter_egg_active;
    uint8_t eye_gaze;
    uint8_t eye_mood;
    int16_t pet_world_x;
    bool pet_dir_left;
    bool usb_powered;
    bool ring_on;
    bool peer_valid[2];
    bool col_hit[12];
    uint8_t col_row[12];
    bool thumb_hit[2];
    bool enc_hit[2];
    uint8_t mods_held;   /* Bitmask of SOFLE_MOD_* currently held */
    uint8_t key_fx;      /* Active enum sofle_art_key_fx */
    uint8_t key_fx_prog; /* 0..15 decay progress (0 = fresh impact, 15 = faded) */
};

const lv_image_dsc_t *sofle_art_get_stage_dsc(void);
const lv_image_dsc_t *sofle_art_get_sofle_dsc(void);
const lv_image_dsc_t *sofle_art_get_splash_dsc(void);
const lv_image_dsc_t *sofle_art_get_companion_dsc(void);
const char *sofle_art_theme_name(uint8_t theme);
const char *sofle_art_oled_name(uint8_t kbd_page);
const char *sofle_art_egg_title(uint8_t kind);
uint32_t sofle_art_egg_accent_hex(uint8_t kind);
void sofle_art_render_theme(uint8_t theme, const struct sofle_art_ctx *ctx, char *foot_l,
                            size_t fl_sz, char *foot_r, size_t fr_sz, uint32_t *foot_col_hex,
                            uint32_t *border_hex);
void sofle_art_render_sofle_map(const struct sofle_art_ctx *ctx);
void sofle_art_render_boot_splash(const struct sofle_art_splash_ctx *ctx);
void sofle_art_render_wake_splash(const struct sofle_art_splash_ctx *ctx);
void sofle_art_render_milestone_egg(const struct sofle_art_egg_ctx *ctx);
void sofle_art_render_companion(const struct sofle_art_comp_ctx *ctx);

/* Dual-channel Vibe link (USB CDC-ACM + BLE GATT) */
#if IS_ENABLED(CONFIG_SOFLE_DONGLE_VIBE_LINK)
void sofle_vibe_link_emit_key(const char *action);
void sofle_vibe_link_emit_state(enum sofle_vibe_state state);
bool sofle_vibe_link_is_connected(bool *usb_active, bool *ble_active);
#else
static inline void sofle_vibe_link_emit_key(const char *action) { (void)action; }
static inline void sofle_vibe_link_emit_state(enum sofle_vibe_state state) { (void)state; }
static inline bool sofle_vibe_link_is_connected(bool *usb_active, bool *ble_active) {
    if (usb_active) *usb_active = false;
    if (ble_active) *ble_active = false;
    return false;
}
#endif

/* W25Q128JV External SPI NOR Flash 16px CJK Font (LVGL 9) */
#if IS_ENABLED(CONFIG_SOFLE_DONGLE_EXT_FONT)
#include <lvgl.h>
const lv_font_t *sofle_ext_font_16(void);
bool sofle_ext_font_reload(void);
void sofle_ext_font_set_busy(bool busy);
void sofle_ext_font_get_info(struct sofle_ext_font_info *out);
#endif
#endif
