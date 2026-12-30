/*
 * Copyright (c) 2026 Sofle RGB v2.1 Improved — Sofle-Dongle v1
 * SPDX-License-Identifier: MIT
 *
 * 2.0" ST7789V 320x240 4:3 Color IPS Macintosh Console UI on LVGL 9:
 *   - Zero full-screen canvas allocation (pure LVGL 9 widgets -> ~15 KB VDB strip)
 *   - Adaptive refresh rate & PWM backlight (P0.29 / PWM2 Ch0):
 *       * USB active:    ~18 FPS + 85% backlight
 *       * USB idle 10m:  4 FPS floating dark Macintosh screensaver + 25% backlight
 *                        (NEVER deep-sleeps or permanently blanks on USB)
 *       * Bat active:    8 FPS + 45% backlight
 *       * Bat quiet 5s:  ~1.6 FPS + 18% dimmed backlight
 *       * Bat idle 10m:  0% backlight + display_blanking_on() (ST7789 SLPIN < 50 uA)
 *       * Bat idle 1h:   System OFF + EXT_POWER cut (0.000 mA display)
 *   - Classic Macintosh Top Menu Bar (320x32):
 *       USB/BT1..5 pill + D/L/R color battery gauges + Layer badge + CAPS badge
 *   - 4 Switchable Full-Color 4:3 Pages (320x208 stage):
 *       0 (DASH): Large WPM readout, 24-bar live color waveform, peak/odometer, power/sleep
 *       1 (PET):  Animated Retro-Mac Bongo Cat desk pet reacting to every keypress & WPM
 *       2 (STAT): L/R split telemetry cards, active layer, RGB effect/tier, K1-K4 legend
 *       3 (VIBE): Vibe Coding status hero card (local Voice + V2 host serial push ready)
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <zephyr/device.h>
#include <zephyr/drivers/display.h>
#include <zephyr/drivers/pwm.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#if IS_ENABLED(CONFIG_SETTINGS)
#include <zephyr/settings/settings.h>
#endif

#include <lvgl.h>

#include <dt-bindings/zmk/hid_indicators.h>
#include <dt-bindings/zmk/hid_usage.h>
#include <dt-bindings/zmk/hid_usage_pages.h>
#include <dt-bindings/zmk/keys.h>
#include <dt-bindings/zmk/sofle_custom.h>
#include <zmk/activity.h>
#include <zmk/battery.h>
#include <zmk/behavior.h>
#include <zmk/ble.h>
#include <zmk/display.h>
#include <zmk/display/status_screen.h>
#include <zmk/endpoints.h>
#include <zmk/event_manager.h>
#include <zmk/events/activity_state_changed.h>
#include <zmk/events/battery_state_changed.h>
#include <zmk/events/ble_active_profile_changed.h>
#include <zmk/events/endpoint_changed.h>
#include <zmk/events/hid_indicators_changed.h>
#include <zmk/events/keycode_state_changed.h>
#include <zmk/events/layer_state_changed.h>
#include <zmk/events/position_state_changed.h>
#include <zmk/events/wpm_state_changed.h>
#if IS_ENABLED(CONFIG_USB_DEVICE_STACK)
#include <zmk/events/usb_conn_state_changed.h>
#include <zmk/usb.h>
#endif
#include <zmk/hid_indicators.h>
#include <zmk/keymap.h>
#include <zmk/workqueue.h>
#include <zmk/wpm.h>

#include <sofle_features.h>

LV_FONT_DECLARE(sofle_font_wpm_28);

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

#define SCREEN_W 320
#define SCREEN_H 240
#define TOPBAR_H 32
#define WPM_BARS 24
#define VIBE_EQ_BARS 12
#define TOAST_MS 900
#define TOAST_SYS_MS 1500
#define BAT_SLOWDOWN_MS 5000
#define DONGLE_THEME_CYCLE_MS 30000LL
#define DONGLE_THEME_BAG_ALL ((1UL << SOFLE_ART_THEME_COUNT) - 1UL)

#define USB_FRAME_MS (1000U / CONFIG_SOFLE_DONGLE_USB_FPS)
#define USB_SAVER_MS 250U /* 4 FPS calm screensaver on USB idle */
#define BAT_FAST_MS  (1000U / CONFIG_SOFLE_DONGLE_BAT_FAST_FPS)
#define BAT_SLOW_MS  625U /* ~1.6 FPS quiet battery refresh */

#define DONGLE_SPLASH_MS      64U  /* ~15.6 FPS smooth Macintosh boot & shallow-wake splash */
#define DONGLE_BOOT_SPLASH_MS 3600 /* 3.6s cold boot / deep-sleep wake (synced w/ Sofle OLEDs) */
#define DONGLE_WAKE_SPLASH_MS 1650 /* 1.65s Apple cursive hello / 你好 shallow-sleep wake */
#define DONGLE_BOOT_WIPE_MS   220  /* Final 220ms top-to-bottom scanline reveal */
#define DONGLE_WAKE_WIPE_MS   230  /* Final 230ms center-out CRT visor iris reveal */
#define DONGLE_EGG_WIPE_MS    220  /* Final 220ms smooth scanline exit after 7.0s celebration */

enum dongle_splash_kind {
    DONGLE_SPLASH_NONE = 0,
    DONGLE_SPLASH_BOOT = 1,
    DONGLE_SPLASH_WAKE = 2,
};

/* Retro-Modern Macintosh Dark Graphite Palette */
#define COL_BG         lv_color_hex(0x0D1117)
#define COL_TOPBAR     lv_color_hex(0x161B22)
#define COL_CARD       lv_color_hex(0x1B222C)
#define COL_CARD_ALT   lv_color_hex(0x212936)
#define COL_BORDER     lv_color_hex(0x303A4A)
#define COL_TEXT       lv_color_hex(0xF0F4F8)
#define COL_MUTED      lv_color_hex(0x8B98A9)
#define COL_CYAN       lv_color_hex(0x38BDF8)
#define COL_BLUE       lv_color_hex(0x60A5FA)
#define COL_GREEN      lv_color_hex(0x34D399)
#define COL_AMBER      lv_color_hex(0xFBBF24)
#define COL_CORAL      lv_color_hex(0xFB7185)
#define COL_PURPLE     lv_color_hex(0xA78BFA)
#define COL_INDIGO     lv_color_hex(0x818CF8)
#define COL_MAC_CREAM  lv_color_hex(0xF3EED9)

static const struct pwm_dt_spec lcd_bl_pwm = PWM_DT_SPEC_GET_OR(DT_NODELABEL(dongle_lcd_bl), {0});
static const struct device *disp_dev;
static bool screen_ready;

struct dongle_ui_state {
    uint8_t page;
    bool awake;
    bool disp_blanked;
    bool usb_powered;
    uint8_t bl_pct;

    enum zmk_transport transport;
    uint8_t bt_profile;
    bool bt_connected;
    bool bt_bonded;

    uint8_t batt_dongle;
    uint8_t batt_peer[2];
    bool batt_peer_valid[2];

    uint8_t layer_idx;
    char layer_name[12];
    bool caps_on;

    /* Live held modifier & expressive special-key pulse state (Page 1 & Page 2) */
    uint8_t mod_raw_mask;         /* Raw 8-bit HID L/R explicit modifiers (0xE0..0xE7) */
    uint8_t implicit_mods_mask;   /* Recent implicit modifiers from combo keycodes */
    int64_t implicit_mods_until_ms;
    uint8_t key_fx;               /* Active enum sofle_art_key_fx */
    int64_t key_fx_start_ms;
    int64_t key_fx_until_ms;

    uint32_t key_count;
    uint8_t wpm_curr;
    uint8_t wpm_peak;
    uint8_t wpm_hist[WPM_BARS];
    int64_t last_wpm_ms;
    int64_t last_activity_ms;
    int64_t bongo_tap_until_ms;
    uint8_t bongo_paw;

    /* Live Sofle split-keyboard visual hit timers (0..5 = L cols, 6..11 = R cols) */
    int64_t sofle_col_until[12];
    uint8_t sofle_col_row[12];
    int64_t sofle_thumb_until[2];
    int64_t sofle_enc_until[2];
    int64_t sofle_half_until[2];
    uint8_t last_half;

    /* Page 1 22-theme HD stage auto-cycle (OLED-parity RAND / SEQ / LOCK) */
    uint8_t pet_theme;
    bool pet_theme_auto;
    bool pet_theme_random;
    uint32_t pet_rand_bag;
    uint32_t pet_rng_state;
    int64_t pet_theme_last_ms;

    char toast_l1[40];
    char toast_l2[48];
    int64_t toast_until_ms;

    /* Auto-attention page switching when host pushes WAIT / ERR */
    uint8_t auto_return_page;
    bool auto_switched_vibe;

    /* Dedicated Vibe Coding Mode (Layer 4 CODE) & 4 AI Companion state */
    bool coding_mode;
    uint8_t companion; /* enum sofle_vibe_companion: 0=Gemini, 1=Codex, 2=Claude, 3=Grok */
    uint8_t pre_coding_page;
    int64_t key_hit_until_ms[4];
    int64_t combo_hit_until_ms[4];
    char last_action[24];
    int64_t last_action_until_ms;

    /* Classic Macintosh 3.6s boot & Apple cursive hello/你好 shallow-wake splash state */
    uint8_t splash_kind;
    uint8_t wake_count;
    int64_t splash_start_ms;
    int64_t splash_until_ms;

    /* 1000-key milestone 7.0s full-screen HD celebration state */
    uint8_t egg_kind;
    int64_t egg_start_ms;
    int64_t egg_until_ms;
    uint32_t egg_keys;
    bool egg_is_auto;

    uint32_t frame;
    uint32_t curr_period_ms;
};

static struct dongle_ui_state dui = {
    .page = CONFIG_SOFLE_DONGLE_SCREEN_DEFAULT_PAGE,
    .awake = true,
    .layer_name = "BASE",
    .bl_pct = 255,
    .pet_theme = SOFLE_ART_MAC84,
    .pet_theme_auto = true,
    .pet_theme_random = IS_ENABLED(CONFIG_SOFLE_OLED_AUTO_RANDOM_DEFAULT),
    .pet_rand_bag = DONGLE_THEME_BAG_ALL & ~(1UL << SOFLE_ART_MAC84),
};

static K_MUTEX_DEFINE(dui_lock);

/* LVGL Widget Handles */
static lv_obj_t *top_conn_pill;
static lv_obj_t *top_conn_img;
static lv_obj_t *top_conn_lbl;
static lv_obj_t *top_os_pill;
static lv_obj_t *top_os_img;
static lv_obj_t *top_os_dot;
static lv_obj_t *top_batt_lbl;
static lv_obj_t *top_vibe_pill;
static lv_obj_t *top_vibe_lbl;
static lv_obj_t *top_layer_pill;
static lv_obj_t *top_layer_lbl;
static lv_obj_t *top_caps_pill;
static lv_obj_t *top_sleep_bar;

static lv_obj_t *page_cont[SOFLE_DONGLE_PAGE_COUNT];
static lv_obj_t *saver_cont;
static lv_obj_t *saver_badge;
static lv_obj_t *saver_sub;
static lv_obj_t *splash_cont;
static lv_obj_t *splash_img;
static lv_obj_t *splash_iris_top;
static lv_obj_t *splash_iris_bot;
static lv_obj_t *egg_hud_cont;
static lv_obj_t *egg_pill_l;
static lv_obj_t *egg_lbl_l;
static lv_obj_t *egg_pill_r;
static lv_obj_t *egg_lbl_r;
static lv_obj_t *egg_prog_bar;
static lv_obj_t *toast_box;
static lv_obj_t *toast_pill;
static lv_obj_t *toast_lbl1;
static lv_obj_t *toast_lbl2;

/* Page 0: DASH */
static lv_obj_t *dash_wpm_lbl;
static lv_obj_t *dash_peak_lbl;
static lv_obj_t *dash_up_lbl;
static lv_obj_t *dash_keys_lbl;
static lv_obj_t *dash_pwr_lbl;
static lv_obj_t *dash_rgb_lbl;
static lv_obj_t *dash_ring_lbl;
static lv_obj_t *dash_sleep_bar;
static lv_obj_t *dash_thm_dot;
static lv_obj_t *dash_thm_bar;
static lv_obj_t *dash_oled_dot;
static lv_obj_t *dash_oled_bar;
static lv_obj_t *dash_bars[WPM_BARS];
static lv_obj_t *dash_sofle_l[3];
static lv_obj_t *dash_sofle_r[3];

/* Page 1: ART (22-Theme 300x152 Pixel-Art Stage + Slim Themed 3px Progress Strip + Rich 2-Row HUD) */
static lv_obj_t *pet_stage_card;
static lv_obj_t *pet_stage_img;
static lv_obj_t *pet_thm_dot;
static lv_obj_t *pet_thm_bar;
static lv_obj_t *pet_oled_dot;
static lv_obj_t *pet_oled_bar;
static lv_obj_t *pet_slp_bar;
static lv_obj_t *pet_row1_l_lbl;
static lv_obj_t *pet_row1_r_lbl;
static lv_obj_t *pet_row2_l_lbl;
static lv_obj_t *pet_row2_r_lbl;

/* Page 2: MAP (Expanded 136px Sofle Split + Twin OLEDs + Unified Slim Telemetry Card) */
static lv_obj_t *sofle_map_img;
static lv_obj_t *stat_l_led;
static lv_obj_t *stat_r_led;
static lv_obj_t *stat_l_lbl;
static lv_obj_t *stat_l_bar;
static lv_obj_t *stat_r_lbl;
static lv_obj_t *stat_r_bar;
static lv_obj_t *stat_d_lbl;
static lv_obj_t *stat_d_bar;
static lv_obj_t *stat_rgb_lbl;
static lv_obj_t *stat_ring_lbl;
static lv_obj_t *stat_wpm_lbl;
static lv_obj_t *stat_up_lbl;
static lv_obj_t *stat_layer_lbl;
static lv_obj_t *stat_oled_dot;
static lv_obj_t *stat_oled_bar;
static lv_obj_t *stat_slp_bar;

/* Page 3: CODE (AI Companion Monitor + Proportional Physical Key & 2x2 Chord Silhouette Deck) */
static lv_obj_t *vibe_card;
static lv_obj_t *vibe_comp_box;
static lv_obj_t *vibe_comp_img;
static lv_obj_t *vibe_agent_pill;
static lv_obj_t *vibe_agent_lbl;
static lv_obj_t *vibe_mode_pill;
static lv_obj_t *vibe_mode_lbl;
static lv_obj_t *vibe_queue_lbl;
static lv_obj_t *vibe_state_led;
static lv_obj_t *vibe_state_lbl;
static lv_obj_t *vibe_timer_lbl;
static lv_obj_t *vibe_comp_pip[SOFLE_COMP_COUNT];
static lv_obj_t *vibe_link_pill;
static lv_obj_t *vibe_link_lbl;
static lv_obj_t *vibe_cjk_pill;
static lv_obj_t *vibe_cjk_lbl;
static lv_obj_t *vibe_title_lbl;
static lv_obj_t *vibe_detail_lbl;
static lv_obj_t *vibe_eq_bars[VIBE_EQ_BARS];
static lv_obj_t *vibe_act_pill;
static lv_obj_t *vibe_act_lbl;
static lv_obj_t *vibe_prog_bar;
static lv_obj_t *vibe_deck_card;
static lv_obj_t *vibe_key_pill[4];
static lv_obj_t *vibe_key_lbl[4];
static lv_obj_t *vibe_k1_bevel;
static lv_obj_t *vibe_k1_sub_lbl;
static lv_obj_t *vibe_combo_pill[4];
static lv_obj_t *vibe_combo_img[4];
static lv_obj_t *vibe_combo_lbl[4];

static inline const lv_font_t *vibe_utf8_font(void) {
#if IS_ENABLED(CONFIG_SOFLE_DONGLE_EXT_FONT)
    return sofle_ext_font_16();
#else
    return &lv_font_montserrat_16;
#endif
}

static const char *const rgb_eff_short[SOFLE_RGB_EFF_COUNT] = {
    "RIP", "CRS", "SPL", "RBM", "PIN", "BCN", "AUR",
    "SWL", "DRN", "STR", "BRH", "SLD", "UDG",
};

static const char *const ring_mode_short[SOFLE_RING_MODE_COUNT] = {
    "RBM", "MAC", "CMT", "BRH", "THM", "SLD", "OFF",
};

/* ============================================================================
 * Flash-Resident Native RGB565 Pixel Logos & Chord Silhouette Icons (0 B RAM!)
 *   - Uses native unswapped RGB565 matching LV_COLOR_FORMAT_RGB565 (LVGL 9)
 *     and stage_fb in sofle_dongle_art.c; Zephyr flush swaps VDB on SPI DMA.
 * ============================================================================ */
#define ICON_RGB565(r, g, b)                                                                       \
    ((uint16_t)((((uint16_t)(r) & 0xF8U) << 8) | (((uint16_t)(g) & 0xFCU) << 3) |                  \
                (((uint16_t)(b) & 0xF8U) >> 3)))

#define IC_BG  ICON_RGB565(0x0D, 0x11, 0x17)
#define IC_TOP ICON_RGB565(0x16, 0x1B, 0x22)
#define IC_CAL ICON_RGB565(0x21, 0x29, 0x36)
#define IC_CYN ICON_RGB565(0x38, 0xBD, 0xF8)
#define IC_BLU ICON_RGB565(0x60, 0xA5, 0xFA)
#define IC_AMB ICON_RGB565(0xFB, 0xBF, 0x24)
#define IC_CRM ICON_RGB565(0xF3, 0xEE, 0xD9)
#define IC_CR2 ICON_RGB565(0xCE, 0xC8, 0xB4)
#define IC_IND ICON_RGB565(0x81, 0x8C, 0xF8)
#define IC_SCR ICON_RGB565(0x17, 0x20, 0x3A)
#define IC_WHT ICON_RGB565(0xF0, 0xF4, 0xF8)
#define IC_TUX ICON_RGB565(0x0B, 0x0F, 0x17)
#define IC_RIM ICON_RGB565(0x8B, 0x98, 0xA9)
#define IC_DIM ICON_RGB565(0x47, 0x55, 0x69)

#define MAKE_ICON_DSC(sym_name, px_arr, width, height)                                             \
    static const lv_image_dsc_t sym_name = {                                                       \
        .header = {                                                                                \
            .magic = LV_IMAGE_HEADER_MAGIC,                                                        \
            .cf = LV_COLOR_FORMAT_RGB565,                                                          \
            .flags = 0,                                                                            \
            .w = (width),                                                                          \
            .h = (height),                                                                         \
            .stride = (width) * 2U,                                                                \
        },                                                                                         \
        .data_size = (width) * (height) * 2U,                                                      \
        .data = (const uint8_t *)(px_arr),                                                         \
    }

/* 14x12 USB Trident Logo (COL_BG ink on COL_CYAN pill) */
static const uint16_t icon_usb_px[14U * 12U] = {
    IC_CYN, IC_CYN, IC_CYN, IC_CYN, IC_CYN, IC_CYN, IC_CYN, IC_CYN, IC_CYN, IC_CYN, IC_CYN, IC_CYN, IC_CYN, IC_CYN,
    IC_CYN, IC_CYN, IC_CYN, IC_CYN, IC_CYN, IC_CYN, IC_CYN, IC_BG,  IC_BG,  IC_CYN, IC_CYN, IC_CYN, IC_CYN, IC_CYN,
    IC_CYN, IC_CYN, IC_CYN, IC_CYN, IC_CYN, IC_CYN, IC_BG,  IC_BG,  IC_BG,  IC_BG,  IC_CYN, IC_CYN, IC_CYN, IC_CYN,
    IC_CYN, IC_CYN, IC_CYN, IC_CYN, IC_CYN, IC_BG,  IC_BG,  IC_CYN, IC_CYN, IC_CYN, IC_CYN, IC_CYN, IC_CYN, IC_CYN,
    IC_CYN, IC_BG,  IC_BG,  IC_CYN, IC_BG,  IC_BG,  IC_CYN, IC_CYN, IC_CYN, IC_CYN, IC_BG,  IC_BG,  IC_CYN, IC_CYN,
    IC_BG,  IC_BG,  IC_BG,  IC_BG,  IC_BG,  IC_BG,  IC_BG,  IC_BG,  IC_BG,  IC_BG,  IC_BG,  IC_BG,  IC_BG,  IC_CYN,
    IC_BG,  IC_BG,  IC_BG,  IC_BG,  IC_BG,  IC_BG,  IC_BG,  IC_BG,  IC_BG,  IC_BG,  IC_BG,  IC_BG,  IC_BG,  IC_CYN,
    IC_CYN, IC_BG,  IC_BG,  IC_CYN, IC_CYN, IC_BG,  IC_BG,  IC_CYN, IC_CYN, IC_CYN, IC_BG,  IC_BG,  IC_CYN, IC_CYN,
    IC_CYN, IC_CYN, IC_CYN, IC_CYN, IC_CYN, IC_CYN, IC_BG,  IC_BG,  IC_CYN, IC_CYN, IC_CYN, IC_CYN, IC_CYN, IC_CYN,
    IC_CYN, IC_CYN, IC_CYN, IC_CYN, IC_CYN, IC_CYN, IC_CYN, IC_BG,  IC_BG,  IC_BG,  IC_BG,  IC_CYN, IC_CYN, IC_CYN,
    IC_CYN, IC_CYN, IC_CYN, IC_CYN, IC_CYN, IC_CYN, IC_CYN, IC_CYN, IC_CYN, IC_BG,  IC_BG,  IC_CYN, IC_CYN, IC_CYN,
    IC_CYN, IC_CYN, IC_CYN, IC_CYN, IC_CYN, IC_CYN, IC_CYN, IC_CYN, IC_CYN, IC_CYN, IC_CYN, IC_CYN, IC_CYN, IC_CYN,
};
MAKE_ICON_DSC(icon_usb_dsc, icon_usb_px, 14U, 12U);

/* 10x12 Bluetooth Bind-Rune Logo (Blue connected / Amber bonding) */
#define ICON_BT_ROWS(B, F)                                                                         \
    B, B, B, B, F, F, B, B, B, B,                                                                  \
    B, B, B, B, F, F, F, B, B, B,                                                                  \
    B, F, B, B, F, B, F, F, B, B,                                                                  \
    B, F, F, B, F, B, B, F, F, B,                                                                  \
    B, B, F, F, F, B, F, F, B, B,                                                                  \
    B, B, B, F, F, F, F, B, B, B,                                                                  \
    B, B, B, F, F, F, F, B, B, B,                                                                  \
    B, B, F, F, F, B, F, F, B, B,                                                                  \
    B, F, F, B, F, B, B, F, F, B,                                                                  \
    B, F, B, B, F, B, F, F, B, B,                                                                  \
    B, B, B, B, F, F, F, B, B, B,                                                                  \
    B, B, B, B, F, F, B, B, B, B

static const uint16_t icon_bt_conn_px[10U * 12U] = { ICON_BT_ROWS(IC_BLU, IC_BG) };
static const uint16_t icon_bt_bond_px[10U * 12U] = { ICON_BT_ROWS(IC_AMB, IC_BG) };
MAKE_ICON_DSC(icon_bt_conn_dsc, icon_bt_conn_px, 10U, 12U);
MAKE_ICON_DSC(icon_bt_bond_dsc, icon_bt_bond_px, 10U, 12U);

/* 12x12 Host OS Pixel Logos on COL_CARD_ALT pill background */
static const uint16_t icon_os_mac_px[12U * 12U] = {
    IC_CAL, IC_CAL, IC_CAL, IC_CAL, IC_CAL, IC_CAL, IC_CR2, IC_CRM, IC_CAL, IC_CAL, IC_CAL, IC_CAL,
    IC_CAL, IC_CAL, IC_CAL, IC_CAL, IC_CAL, IC_CR2, IC_CRM, IC_CAL, IC_CAL, IC_CAL, IC_CAL, IC_CAL,
    IC_CAL, IC_CAL, IC_CAL, IC_CAL, IC_CAL, IC_CAL, IC_CAL, IC_CAL, IC_CAL, IC_CAL, IC_CAL, IC_CAL,
    IC_CAL, IC_CAL, IC_CRM, IC_CRM, IC_CRM, IC_CAL, IC_CAL, IC_CRM, IC_CRM, IC_CRM, IC_CAL, IC_CAL,
    IC_CAL, IC_CRM, IC_CRM, IC_CRM, IC_CRM, IC_CRM, IC_CRM, IC_CRM, IC_CRM, IC_CRM, IC_CAL, IC_CAL,
    IC_CAL, IC_CRM, IC_CRM, IC_CRM, IC_CRM, IC_CRM, IC_CRM, IC_CRM, IC_CRM, IC_CAL, IC_CAL, IC_CAL,
    IC_CAL, IC_CRM, IC_CRM, IC_CRM, IC_CRM, IC_CRM, IC_CRM, IC_CRM, IC_CRM, IC_CAL, IC_CAL, IC_CAL,
    IC_CAL, IC_CRM, IC_CRM, IC_CRM, IC_CRM, IC_CRM, IC_CRM, IC_CRM, IC_CRM, IC_CRM, IC_CAL, IC_CAL,
    IC_CAL, IC_CRM, IC_CRM, IC_CRM, IC_CRM, IC_CRM, IC_CRM, IC_CRM, IC_CRM, IC_CRM, IC_CR2, IC_CAL,
    IC_CAL, IC_CAL, IC_CRM, IC_CRM, IC_CRM, IC_CRM, IC_CRM, IC_CRM, IC_CRM, IC_CR2, IC_CAL, IC_CAL,
    IC_CAL, IC_CAL, IC_CRM, IC_CRM, IC_CR2, IC_CAL, IC_CAL, IC_CR2, IC_CRM, IC_CR2, IC_CAL, IC_CAL,
    IC_CAL, IC_CAL, IC_CAL, IC_CAL, IC_CAL, IC_CAL, IC_CAL, IC_CAL, IC_CAL, IC_CAL, IC_CAL, IC_CAL,
};

static const uint16_t icon_os_win_px[12U * 12U] = {
    IC_CAL, IC_CAL, IC_CAL, IC_CAL, IC_CAL, IC_CAL, IC_CAL, IC_CAL, IC_CAL, IC_CAL, IC_CAL, IC_CAL,
    IC_CAL, IC_CYN, IC_CYN, IC_CYN, IC_CYN, IC_CAL, IC_CAL, IC_BLU, IC_BLU, IC_BLU, IC_BLU, IC_CAL,
    IC_CAL, IC_CYN, IC_CYN, IC_CYN, IC_CYN, IC_CAL, IC_CAL, IC_BLU, IC_BLU, IC_BLU, IC_BLU, IC_CAL,
    IC_CAL, IC_CYN, IC_CYN, IC_CYN, IC_CYN, IC_CAL, IC_CAL, IC_BLU, IC_BLU, IC_BLU, IC_BLU, IC_CAL,
    IC_CAL, IC_CYN, IC_CYN, IC_CYN, IC_CYN, IC_CAL, IC_CAL, IC_BLU, IC_BLU, IC_BLU, IC_BLU, IC_CAL,
    IC_CAL, IC_CAL, IC_CAL, IC_CAL, IC_CAL, IC_CAL, IC_CAL, IC_CAL, IC_CAL, IC_CAL, IC_CAL, IC_CAL,
    IC_CAL, IC_CAL, IC_CAL, IC_CAL, IC_CAL, IC_CAL, IC_CAL, IC_CAL, IC_CAL, IC_CAL, IC_CAL, IC_CAL,
    IC_CAL, IC_BLU, IC_BLU, IC_BLU, IC_BLU, IC_CAL, IC_CAL, IC_CYN, IC_CYN, IC_CYN, IC_CYN, IC_CAL,
    IC_CAL, IC_BLU, IC_BLU, IC_BLU, IC_BLU, IC_CAL, IC_CAL, IC_CYN, IC_CYN, IC_CYN, IC_CYN, IC_CAL,
    IC_CAL, IC_BLU, IC_BLU, IC_BLU, IC_BLU, IC_CAL, IC_CAL, IC_CYN, IC_CYN, IC_CYN, IC_CYN, IC_CAL,
    IC_CAL, IC_BLU, IC_BLU, IC_BLU, IC_BLU, IC_CAL, IC_CAL, IC_CYN, IC_CYN, IC_CYN, IC_CYN, IC_CAL,
    IC_CAL, IC_CAL, IC_CAL, IC_CAL, IC_CAL, IC_CAL, IC_CAL, IC_CAL, IC_CAL, IC_CAL, IC_CAL, IC_CAL,
};

static const uint16_t icon_os_ios_px[12U * 12U] = {
    IC_CAL, IC_CAL, IC_CAL, IC_IND, IC_IND, IC_IND, IC_IND, IC_IND, IC_IND, IC_CAL, IC_CAL, IC_CAL,
    IC_CAL, IC_CAL, IC_IND, IC_SCR, IC_WHT, IC_WHT, IC_WHT, IC_WHT, IC_SCR, IC_IND, IC_CAL, IC_CAL,
    IC_CAL, IC_CAL, IC_IND, IC_SCR, IC_SCR, IC_SCR, IC_SCR, IC_SCR, IC_SCR, IC_IND, IC_CAL, IC_CAL,
    IC_CAL, IC_CAL, IC_IND, IC_SCR, IC_SCR, IC_CYN, IC_SCR, IC_SCR, IC_SCR, IC_IND, IC_CAL, IC_CAL,
    IC_CAL, IC_CAL, IC_IND, IC_SCR, IC_CYN, IC_SCR, IC_SCR, IC_SCR, IC_SCR, IC_IND, IC_CAL, IC_CAL,
    IC_CAL, IC_CAL, IC_IND, IC_SCR, IC_SCR, IC_SCR, IC_SCR, IC_SCR, IC_SCR, IC_IND, IC_CAL, IC_CAL,
    IC_CAL, IC_CAL, IC_IND, IC_SCR, IC_SCR, IC_SCR, IC_SCR, IC_SCR, IC_SCR, IC_IND, IC_CAL, IC_CAL,
    IC_CAL, IC_CAL, IC_IND, IC_SCR, IC_SCR, IC_SCR, IC_SCR, IC_SCR, IC_SCR, IC_IND, IC_CAL, IC_CAL,
    IC_CAL, IC_CAL, IC_IND, IC_SCR, IC_SCR, IC_SCR, IC_SCR, IC_SCR, IC_SCR, IC_IND, IC_CAL, IC_CAL,
    IC_CAL, IC_CAL, IC_IND, IC_SCR, IC_SCR, IC_SCR, IC_SCR, IC_SCR, IC_SCR, IC_IND, IC_CAL, IC_CAL,
    IC_CAL, IC_CAL, IC_IND, IC_SCR, IC_WHT, IC_WHT, IC_WHT, IC_WHT, IC_SCR, IC_IND, IC_CAL, IC_CAL,
    IC_CAL, IC_CAL, IC_CAL, IC_IND, IC_IND, IC_IND, IC_IND, IC_IND, IC_IND, IC_CAL, IC_CAL, IC_CAL,
};

static const uint16_t icon_os_lnx_px[12U * 12U] = {
    IC_CAL, IC_CAL, IC_CAL, IC_CAL, IC_RIM, IC_RIM, IC_RIM, IC_RIM, IC_CAL, IC_CAL, IC_CAL, IC_CAL,
    IC_CAL, IC_CAL, IC_CAL, IC_RIM, IC_TUX, IC_TUX, IC_TUX, IC_TUX, IC_RIM, IC_CAL, IC_CAL, IC_CAL,
    IC_CAL, IC_CAL, IC_CAL, IC_TUX, IC_WHT, IC_TUX, IC_TUX, IC_WHT, IC_TUX, IC_CAL, IC_CAL, IC_CAL,
    IC_CAL, IC_CAL, IC_CAL, IC_TUX, IC_TUX, IC_AMB, IC_AMB, IC_TUX, IC_TUX, IC_CAL, IC_CAL, IC_CAL,
    IC_CAL, IC_CAL, IC_RIM, IC_TUX, IC_TUX, IC_TUX, IC_TUX, IC_TUX, IC_TUX, IC_RIM, IC_CAL, IC_CAL,
    IC_CAL, IC_RIM, IC_TUX, IC_WHT, IC_WHT, IC_WHT, IC_WHT, IC_WHT, IC_WHT, IC_TUX, IC_RIM, IC_CAL,
    IC_CAL, IC_RIM, IC_TUX, IC_WHT, IC_WHT, IC_WHT, IC_WHT, IC_WHT, IC_WHT, IC_TUX, IC_RIM, IC_CAL,
    IC_CAL, IC_RIM, IC_TUX, IC_WHT, IC_WHT, IC_WHT, IC_WHT, IC_WHT, IC_WHT, IC_TUX, IC_RIM, IC_CAL,
    IC_CAL, IC_CAL, IC_TUX, IC_TUX, IC_WHT, IC_WHT, IC_WHT, IC_WHT, IC_TUX, IC_TUX, IC_CAL, IC_CAL,
    IC_CAL, IC_CAL, IC_CAL, IC_TUX, IC_WHT, IC_WHT, IC_WHT, IC_WHT, IC_TUX, IC_CAL, IC_CAL, IC_CAL,
    IC_CAL, IC_CAL, IC_AMB, IC_AMB, IC_AMB, IC_CAL, IC_CAL, IC_AMB, IC_AMB, IC_AMB, IC_CAL, IC_CAL,
    IC_CAL, IC_CAL, IC_CAL, IC_CAL, IC_CAL, IC_CAL, IC_CAL, IC_CAL, IC_CAL, IC_CAL, IC_CAL, IC_CAL,
};

MAKE_ICON_DSC(icon_os_mac_dsc, icon_os_mac_px, 12U, 12U);
MAKE_ICON_DSC(icon_os_win_dsc, icon_os_win_px, 12U, 12U);
MAKE_ICON_DSC(icon_os_ios_dsc, icon_os_ios_px, 12U, 12U);
MAKE_ICON_DSC(icon_os_lnx_dsc, icon_os_lnx_px, 12U, 12U);

static const lv_image_dsc_t *const icon_os_dscs[4] = {
    &icon_os_mac_dsc, &icon_os_win_dsc, &icon_os_ios_dsc, &icon_os_lnx_dsc,
};

/* 14x12 Miniature Physical Dongle Hardware-Chord Silhouettes ([K2 K3 / K4 | K1]) */
#define ICON_CHORD_ROWS(K2, K3, K4, K1)                                                            \
    IC_TOP, IC_TOP, IC_TOP, IC_TOP, IC_TOP, IC_TOP, IC_TOP, IC_TOP, IC_TOP, IC_TOP, IC_TOP, IC_TOP, IC_TOP, IC_TOP, \
    K2,     K2,     K2,     K2,     IC_TOP, K3,     K3,     K3,     K3,     IC_TOP, K1,     K1,     K1,     K1,     \
    K2,     K2,     K2,     K2,     IC_TOP, K3,     K3,     K3,     K3,     IC_TOP, K1,     K1,     K1,     K1,     \
    K2,     K2,     K2,     K2,     IC_TOP, K3,     K3,     K3,     K3,     IC_TOP, K1,     K1,     K1,     K1,     \
    K2,     K2,     K2,     K2,     IC_TOP, K3,     K3,     K3,     K3,     IC_TOP, K1,     K1,     K1,     K1,     \
    K2,     K2,     K2,     K2,     IC_TOP, K3,     K3,     K3,     K3,     IC_TOP, K1,     K1,     K1,     K1,     \
    IC_TOP, IC_TOP, IC_TOP, IC_TOP, IC_TOP, IC_TOP, IC_TOP, IC_TOP, IC_TOP, IC_TOP, K1,     K1,     K1,     K1,     \
    K4,     K4,     K4,     K4,     K4,     K4,     K4,     K4,     K4,     IC_TOP, K1,     K1,     K1,     K1,     \
    K4,     K4,     K4,     K4,     K4,     K4,     K4,     K4,     K4,     IC_TOP, K1,     K1,     K1,     K1,     \
    K4,     K4,     K4,     K4,     K4,     K4,     K4,     K4,     K4,     IC_TOP, K1,     K1,     K1,     K1,     \
    K4,     K4,     K4,     K4,     K4,     K4,     K4,     K4,     K4,     IC_TOP, K1,     K1,     K1,     K1,     \
    IC_TOP, IC_TOP, IC_TOP, IC_TOP, IC_TOP, IC_TOP, IC_TOP, IC_TOP, IC_TOP, IC_TOP, IC_TOP, IC_TOP, IC_TOP, IC_TOP

static const uint16_t icon_chord_c1_px[14U * 12U] = { ICON_CHORD_ROWS(IC_AMB, IC_AMB, IC_DIM, IC_DIM) }; /* K2+K3 */
static const uint16_t icon_chord_c2_px[14U * 12U] = { ICON_CHORD_ROWS(IC_AMB, IC_DIM, IC_AMB, IC_DIM) }; /* K2+K4 */
static const uint16_t icon_chord_c3_px[14U * 12U] = { ICON_CHORD_ROWS(IC_DIM, IC_AMB, IC_AMB, IC_DIM) }; /* K3+K4 */
static const uint16_t icon_chord_c4_px[14U * 12U] = { ICON_CHORD_ROWS(IC_DIM, IC_DIM, IC_AMB, IC_AMB) }; /* K1+K4 */
MAKE_ICON_DSC(icon_chord_c1_dsc, icon_chord_c1_px, 14U, 12U);
MAKE_ICON_DSC(icon_chord_c2_dsc, icon_chord_c2_px, 14U, 12U);
MAKE_ICON_DSC(icon_chord_c3_dsc, icon_chord_c3_px, 14U, 12U);
MAKE_ICON_DSC(icon_chord_c4_dsc, icon_chord_c4_px, 14U, 12U);

static const lv_image_dsc_t *const icon_chord_dscs[4] = {
    &icon_chord_c1_dsc, &icon_chord_c2_dsc, &icon_chord_c3_dsc, &icon_chord_c4_dsc,
};

/* Per-Theme Ultra-Slim (3 px) Progress Bar Visual Styles (all 22 Page 1 themes) */
struct theme_bar_style {
    uint32_t col_start;
    uint32_t col_end;
    uint32_t track_bg;
    uint8_t radius;
};

static const struct theme_bar_style theme_bar_styles[SOFLE_ART_THEME_COUNT] = {
    /*  0 MAC84    */ { 0xE8E3D0U, 0xFFFFFFU, 0x2A2D32U, 0U },
    /*  1 HELLO84  */ { 0xFBBF24U, 0x34D399U, 0x232018U, 2U },
    /*  2 TOASTERS */ { 0xF59E0BU, 0xFDE68AU, 0x241B12U, 2U },
    /*  3 BONGO    */ { 0xF59E0BU, 0x38BDF8U, 0x161E2BU, 2U },
    /*  4 LUNA     */ { 0xFB923CU, 0xFBBF24U, 0x1D1926U, 2U },
    /*  5 WALK     */ { 0xFB923CU, 0xFDE047U, 0x151B2EU, 2U },
    /*  6 EYES     */ { 0x0EA5E9U, 0x67E8F9U, 0x0D1B2AU, 1U },
    /*  7 EQ       */ { 0x61BB46U, 0x38BDF8U, 0x121A24U, 0U },
    /*  8 MATRIX   */ { 0x10B981U, 0x6EE7B7U, 0x071C14U, 0U },
    /*  9 SYNTH    */ { 0xF472B6U, 0x38BDF8U, 0x1E122BU, 1U },
    /* 10 RADAR    */ { 0x10B981U, 0x34D399U, 0x081C18U, 0U },
    /* 11 AQUARIUM */ { 0x06B6D4U, 0x67E8F9U, 0x0A1F2BU, 2U },
    /* 12 DUEL     */ { 0x38BDF8U, 0xFB7185U, 0x141728U, 0U },
    /* 13 STORM    */ { 0x38BDF8U, 0xA78BFAU, 0x0F172AU, 2U },
    /* 14 HELIX    */ { 0x38BDF8U, 0xF472B6U, 0x16142AU, 1U },
    /* 15 CUBE     */ { 0x818CF8U, 0x38BDF8U, 0x12182CU, 1U },
    /* 16 GLOBE    */ { 0xA78BFAU, 0x38BDF8U, 0x14162BU, 1U },
    /* 17 TERRAIN  */ { 0x34D399U, 0xFBBF24U, 0x0E1D1CU, 1U },
    /* 18 TRENCH   */ { 0x38BDF8U, 0xFB923CU, 0x141822U, 0U },
    /* 19 DONUT    */ { 0xA78BFAU, 0x34D399U, 0x131726U, 1U },
    /* 20 WARP     */ { 0x60A5FAU, 0xE0F2FEU, 0x0D1528U, 1U },
    /* 21 UNICORN  */ { 0xEF4444U, 0x34D399U, 0x220E14U, 0U },
};

/* ============================================================================
 * AI Companion Metadata & Live ZMK Studio Keymap Label Decoder
 * ============================================================================ */

static const char *const companion_names[SOFLE_COMP_COUNT] = {
    "GEMINI", "CODEX", "CLAUDE", "GROK", "DEEPSEEK",
};

static const char *const companion_short[SOFLE_COMP_COUNT] = {
    "GEM", "CDX", "CLD", "GRK", "DSK",
};

static const uint32_t companion_accent_rgb[SOFLE_COMP_COUNT] = {
    0x6366F1U, /* Gemini:   Electric Indigo-Violet */
    0x7DD3FCU, /* Codex:    White-Dragon Ice Sky */
    0xEA733DU, /* Claude:   Warm Daisy Terracotta */
    0xF43F5EU, /* Grok:     Gothic Vampire Crimson */
    0x4D6BFEU, /* DeepSeek: Deep-Ocean Cobalt Blue */
};

static const uint32_t companion_border_rgb[SOFLE_COMP_COUNT] = {
    0xC084FCU, /* Gemini:   Starlight Lavender */
    0xC4B5FDU, /* Codex:    Dragon Crystal Violet */
    0xFBBF24U, /* Claude:   Sunburst Amber Gold */
    0xFBBF24U, /* Grok:     Blonde Gothic Gold */
    0x38BDF8U, /* DeepSeek: Bioluminescent Ocean Cyan */
};

const char *sofle_dongle_companion_name(uint8_t comp) {
    return companion_names[comp % SOFLE_COMP_COUNT];
}

uint32_t sofle_dongle_companion_accent_hex(uint8_t comp) {
    return companion_accent_rgb[comp % SOFLE_COMP_COUNT];
}

uint32_t sofle_dongle_companion_border_hex(uint8_t comp) {
    return companion_border_rgb[comp % SOFLE_COMP_COUNT];
}

static const char *vibe_cmd_tag(uint32_t cmd, bool compact) {
    switch (cmd) {
    case VIBE_DICTATION:       return compact ? "MC" : "MIC";
    case VIBE_PAGE_NEXT:       return compact ? "PG" : "PG+";
    case VIBE_PAGE_PREV:       return compact ? "PP" : "PG-";
    case VIBE_OUT_TOG:         return compact ? "OU" : "OUT";
    case VIBE_SOFT_OFF_HALVES: return compact ? "OF" : "SOF";
    case VIBE_RING_TOG:        return compact ? "RT" : "RNG";
    case VIBE_RING_MODE:       return compact ? "RG" : "RNG";
    case VIBE_ACCEPT:          return "OK";
    case VIBE_ACCEPT_ALL:      return compact ? "AL" : "ALL";
    case VIBE_ABORT:           return compact ? "ES" : "ESC";
    case VIBE_KILL:            return "^C";
    case VIBE_MODE_CYCLE:      return compact ? "MD" : "MOD";
    case VIBE_FOCUS_WAIT:      return compact ? "FC" : "FCS";
    case VIBE_DONGLE_RESET:    return compact ? "RS" : "RST";
    case VIBE_DONGLE_BOOT:     return compact ? "BT" : "BOT";
    case VIBE_THEME_PREV:      return compact ? "T-" : "TH-";
    case VIBE_THEME_NEXT:      return compact ? "T+" : "TH+";
    case VIBE_THEME_AUTO:      return compact ? "AU" : "AUT";
    case VIBE_MODE_TOG:        return compact ? "CD" : "COD";
    case VIBE_AGENT_NEXT:      return compact ? "A+" : "AI+";
    case VIBE_AGENT_PREV:      return compact ? "A-" : "AI-";
    case VIBE_AGENT_GEMINI:    return compact ? "GM" : "GEM";
    case VIBE_AGENT_CODEX:     return compact ? "CX" : "CDX";
    case VIBE_AGENT_CLAUDE:    return compact ? "CL" : "CLD";
    case VIBE_AGENT_GROK:      return compact ? "GK" : "GRK";
    case VIBE_AGENT_DEEPSEEK:  return compact ? "DS" : "DSK";
    case VIBE_SLEEP_NOW:       return compact ? "SL" : "SLP";
    case VIBE_RING_BRI:        return compact ? "B+" : "RB+";
    case VIBE_RING_BRD:        return compact ? "B-" : "RB-";
    case VIBE_RING_HUI:        return compact ? "H+" : "RH+";
    case VIBE_RING_HUD:        return compact ? "H-" : "RH-";
    case VIBE_RING_SPI:        return compact ? "S+" : "RS+";
    case VIBE_RING_SPD:        return compact ? "S-" : "RS-";
    default:                   return "VB";
    }
}

static void format_kp_short(uint32_t encoded, bool compact, char *out, size_t sz) {
    uint8_t mods = (uint8_t)SELECT_MODS(encoded);
    uint8_t page = (uint8_t)((encoded >> 16) & 0xFFU);
    uint16_t id = (uint16_t)(encoded & 0xFFFFU);

    char m[6];
    int mi = 0;
    if ((mods & (MOD_LGUI | MOD_RGUI)) != 0U) m[mi++] = 'M';
    if ((mods & (MOD_LCTL | MOD_RCTL)) != 0U) m[mi++] = '^';
    if ((mods & (MOD_LALT | MOD_RALT)) != 0U) m[mi++] = 'A';
    if ((mods & (MOD_LSFT | MOD_RSFT)) != 0U) m[mi++] = 'S';
    m[mi] = '\0';

    char k[8] = {0};
    if (page == HID_USAGE_CONSUMER) {
        if (id == HID_USAGE_CONSUMER_PLAY_PAUSE) {
            snprintf(k, sizeof(k), compact ? "PP" : "PLY");
        } else if (id == HID_USAGE_CONSUMER_MUTE) {
            snprintf(k, sizeof(k), compact ? "MT" : "MUT");
        } else if (id == HID_USAGE_CONSUMER_VOLUME_INCREMENT) {
            snprintf(k, sizeof(k), "V+");
        } else if (id == HID_USAGE_CONSUMER_VOLUME_DECREMENT) {
            snprintf(k, sizeof(k), "V-");
        } else {
            snprintf(k, sizeof(k), "MD");
        }
    } else if (id >= HID_USAGE_KEY_KEYBOARD_A && id <= HID_USAGE_KEY_KEYBOARD_Z) {
        k[0] = (char)('A' + (id - HID_USAGE_KEY_KEYBOARD_A));
        k[1] = '\0';
    } else if (id >= HID_USAGE_KEY_KEYBOARD_1_AND_EXCLAMATION &&
               id <= HID_USAGE_KEY_KEYBOARD_9_AND_LEFT_PARENTHESIS) {
        k[0] = (char)('1' + (id - HID_USAGE_KEY_KEYBOARD_1_AND_EXCLAMATION));
        k[1] = '\0';
    } else if (id == HID_USAGE_KEY_KEYBOARD_0_AND_RIGHT_PARENTHESIS) {
        snprintf(k, sizeof(k), "0");
    } else if (id >= HID_USAGE_KEY_KEYBOARD_F1 && id <= HID_USAGE_KEY_KEYBOARD_F12) {
        snprintf(k, sizeof(k), "F%u", (unsigned)(1U + (id - HID_USAGE_KEY_KEYBOARD_F1)));
    } else {
        switch (id) {
        case HID_USAGE_KEY_KEYBOARD_RETURN_ENTER:
        case HID_USAGE_KEY_KEYPAD_ENTER:         snprintf(k, sizeof(k), compact ? "RT" : "RET"); break;
        case HID_USAGE_KEY_KEYBOARD_ESCAPE:      snprintf(k, sizeof(k), compact ? "ES" : "ESC"); break;
        case HID_USAGE_KEY_KEYBOARD_DELETE_BACKSPACE: snprintf(k, sizeof(k), "BS"); break;
        case HID_USAGE_KEY_KEYBOARD_TAB:         snprintf(k, sizeof(k), compact ? "TB" : "TAB"); break;
        case HID_USAGE_KEY_KEYBOARD_SPACEBAR:    snprintf(k, sizeof(k), compact ? "SP" : "SPC"); break;
        case HID_USAGE_KEY_KEYBOARD_DELETE_FORWARD: snprintf(k, sizeof(k), "DL"); break;
        case HID_USAGE_KEY_KEYBOARD_RIGHTARROW:  snprintf(k, sizeof(k), "RT"); break;
        case HID_USAGE_KEY_KEYBOARD_LEFTARROW:   snprintf(k, sizeof(k), "LT"); break;
        case HID_USAGE_KEY_KEYBOARD_DOWNARROW:   snprintf(k, sizeof(k), "DN"); break;
        case HID_USAGE_KEY_KEYBOARD_UPARROW:     snprintf(k, sizeof(k), "UP"); break;
        case HID_USAGE_KEY_KEYBOARD_SLASH_AND_QUESTION_MARK: snprintf(k, sizeof(k), "/"); break;
        case HID_USAGE_KEY_KEYBOARD_GRAVE_ACCENT_AND_TILDE:  snprintf(k, sizeof(k), "`"); break;
        default:                                 snprintf(k, sizeof(k), "K%02X", (unsigned)(id & 0xFFU)); break;
        }
    }

    if (mi > 0) {
        snprintf(out, sz, "%s%s", m, k);
    } else {
        snprintf(out, sz, "%s", k);
    }
}

static void format_dongle_slot_label(zmk_keymap_layer_id_t layer_id, uint16_t pos,
                                     const char *prefix, char *out, size_t sz) {
    const struct zmk_behavior_binding *b = NULL;
    if (layer_id < ZMK_KEYMAP_LAYERS_LEN) {
        b = zmk_keymap_get_layer_binding_at_idx(layer_id, pos);
    }
    if (b && b->behavior_dev && strcmp(b->behavior_dev, "transparent") == 0) {
        b = zmk_keymap_get_layer_binding_at_idx(0U, pos);
    }
    if (!b || !b->behavior_dev) {
        if (prefix && prefix[0]) {
            snprintf(out, sz, "%s ---", prefix);
        } else {
            snprintf(out, sz, "---");
        }
        return;
    }

    const char *dev = b->behavior_dev;
    char body[16] = {0};

    if (strcmp(dev, "svibe") == 0) {
        snprintf(body, sizeof(body), "%s", vibe_cmd_tag(b->param1, false));
    } else if (strcmp(dev, "vibe_ht") == 0 || strcmp(dev, "vibe_exit_ht") == 0 ||
               strcmp(dev, "ht_vibe_safe") == 0) {
        const char *h = (b->param1 == VIBE_MODE_TOG && layer_id == 4U) ? "EX"
                                                                        : vibe_cmd_tag(b->param1, true);
        snprintf(body, sizeof(body), "%s/%s", vibe_cmd_tag(b->param2, true), h);
    } else if (strcmp(dev, "ht_theme_ret") == 0 || strcmp(dev, "vibe_mode_ht") == 0) {
        char tap_s[8];
        format_kp_short(b->param2, true, tap_s, sizeof(tap_s));
        const char *h = (b->param1 == VIBE_MODE_TOG && layer_id == 4U) ? "EX"
                                                                        : vibe_cmd_tag(b->param1, true);
        snprintf(body, sizeof(body), "%s/%s", tap_s, h);
    } else if (strcmp(dev, "ht_oled_auto") == 0) {
        snprintf(body, sizeof(body), "OL/%s", vibe_cmd_tag(b->param1, true));
    } else if (strcmp(dev, "ht_rgb_ring") == 0) {
        snprintf(body, sizeof(body), "%s/RB", vibe_cmd_tag(b->param2, true));
    } else if (strcmp(dev, "ht_safe_oled") == 0) {
        snprintf(body, sizeof(body), "OL/%s", vibe_cmd_tag(b->param1, true));
    } else if (strcmp(dev, "ht_safe_rgb") == 0) {
        snprintf(body, sizeof(body), "RG/%s", vibe_cmd_tag(b->param1, true));
    } else if (strcmp(dev, "key_press") == 0) {
        format_kp_short(b->param1, false, body, sizeof(body));
    } else if (strcmp(dev, "soled") == 0) {
        snprintf(body, sizeof(body), "OLD");
    } else if (strcmp(dev, "srgb") == 0) {
        snprintf(body, sizeof(body), "RGB");
    } else if (strcmp(dev, "toggle_layer") == 0 || strcmp(dev, "to_layer") == 0 ||
               strcmp(dev, "momentary_layer") == 0) {
        snprintf(body, sizeof(body), "L%u", (unsigned)b->param1);
    } else if (strcmp(dev, "bluetooth") == 0) {
        snprintf(body, sizeof(body), "BT%u", (unsigned)(b->param2 + 1U));
    } else if (strcmp(dev, "outputs") == 0) {
        snprintf(body, sizeof(body), "OUT");
    } else if (strcmp(dev, "none") == 0) {
        snprintf(body, sizeof(body), "---");
    } else if (strcmp(dev, "mod_tap") == 0 || strcmp(dev, "layer_tap") == 0) {
        format_kp_short(b->param2, false, body, sizeof(body));
    } else {
        snprintf(body, sizeof(body), "%.4s", dev);
    }

    if (prefix && prefix[0]) {
        snprintf(out, sz, "%.4s %.8s", prefix, body);
    } else {
        snprintf(out, sz, "%.8s", body);
    }
}

static void split_slash_pair(const char *src, char *top_out, size_t top_sz, char *bot_out,
                             size_t bot_sz) {
    const char *sl = src ? strchr(src, '/') : NULL;
    if (sl) {
        size_t n = (size_t)(sl - src);
        if (n >= top_sz) {
            n = top_sz - 1U;
        }
        memcpy(top_out, src, n);
        top_out[n] = '\0';
        snprintf(bot_out, bot_sz, "%.*s", (int)(bot_sz - 1U), sl + 1);
    } else {
        snprintf(top_out, top_sz, "%.*s", (int)(top_sz - 1U), src ? src : "---");
        if (bot_sz > 0U) {
            bot_out[0] = '\0';
        }
    }
}

static uint8_t dongle_pick_next_random_theme_locked(int64_t now) {
    uint32_t bag = dui.pet_rand_bag & DONGLE_THEME_BAG_ALL;
    bag &= ~(1UL << dui.pet_theme);
    if (bag == 0U) {
        bag = DONGLE_THEME_BAG_ALL & ~(1UL << dui.pet_theme);
    }
    uint8_t cands[SOFLE_ART_THEME_COUNT];
    uint8_t n = 0U;
    for (uint8_t i = 0; i < SOFLE_ART_THEME_COUNT; i++) {
        if ((bag & (1UL << i)) != 0U) {
            cands[n++] = i;
        }
    }
    if (n == 0U) {
        return (uint8_t)((dui.pet_theme + 1U) % SOFLE_ART_THEME_COUNT);
    }
    uint32_t x = dui.pet_rng_state;
    if (x == 0U) {
        x = 0x9E3779B9U;
    }
    x ^= (uint32_t)k_cycle_get_32() ^ ((uint32_t)dui.key_count * 2654435761U) ^ (uint32_t)now;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    dui.pet_rng_state = x;
    uint8_t pick = cands[x % n];
    dui.pet_rand_bag = bag & ~(1UL << pick);
    return pick;
}

static lv_color_t sleep_progress_color(uint8_t pct) {
    if (pct >= 90U) {
        return COL_CORAL;
    }
    if (pct >= 70U) {
        return COL_AMBER;
    }
    return COL_GREEN;
}

static void format_compact_keys(uint32_t v, char *out, size_t sz) {
    if (v >= 10000000U) {
        snprintf(out, sz, "%uM", (unsigned)MIN(v / 1000000U, 999U));
    } else if (v >= 1000000U) {
        uint32_t tenths = (v % 1000000U) / 100000U;
        if (tenths == 0U) {
            snprintf(out, sz, "%uM", (unsigned)(v / 1000000U));
        } else {
            snprintf(out, sz, "%u.%uM", (unsigned)(v / 1000000U), (unsigned)tenths);
        }
    } else if (v >= 10000U) {
        snprintf(out, sz, "%uK", (unsigned)(v / 1000U));
    } else if (v >= 1000U) {
        uint32_t tenths = (v % 1000U) / 100U;
        if (tenths == 0U) {
            snprintf(out, sz, "%uK", (unsigned)(v / 1000U));
        } else {
            snprintf(out, sz, "%u.%uK", (unsigned)(v / 1000U), (unsigned)tenths);
        }
    } else {
        snprintf(out, sz, "%u", (unsigned)v);
    }
}

static void format_action_badge(const char *src, char *out, size_t sz) {
    if (!src || !src[0]) {
        if (sz > 0U) {
            out[0] = '\0';
        }
        return;
    }
    if (strstr(src, "ALL") != NULL) {
        snprintf(out, sz, "ALL");
    } else if (strncmp(src, "ACCEPT", 6) == 0 || strcmp(src, "OK") == 0) {
        snprintf(out, sz, "OK");
    } else if (strstr(src, "ESC") != NULL || strncmp(src, "ABORT", 5) == 0) {
        snprintf(out, sz, "ESC");
    } else if (strstr(src, "^C") != NULL || strncmp(src, "STOP", 4) == 0 ||
               strncmp(src, "KILL", 4) == 0) {
        snprintf(out, sz, "^C");
    } else if (strncmp(src, "MODE", 4) == 0 || strcmp(src, "MOD") == 0) {
        snprintf(out, sz, "MOD");
    } else if (strstr(src, "MIC") != NULL || strstr(src, "VOICE") != NULL) {
        snprintf(out, sz, "MIC");
    } else if (strncmp(src, "FOCUS", 5) == 0 || strcmp(src, "FCS") == 0) {
        snprintf(out, sz, "FCS");
    } else if (strstr(src, "GEM") != NULL) {
        snprintf(out, sz, "GEM");
    } else if (strstr(src, "CODEX") != NULL || strstr(src, "CDX") != NULL) {
        snprintf(out, sz, "CDX");
    } else if (strstr(src, "CLAUDE") != NULL || strstr(src, "CLD") != NULL) {
        snprintf(out, sz, "CLD");
    } else if (strstr(src, "GROK") != NULL || strstr(src, "GRK") != NULL) {
        snprintf(out, sz, "GRK");
    } else if (strstr(src, "DEEP") != NULL || strstr(src, "DSK") != NULL) {
        snprintf(out, sz, "DSK");
    } else {
        snprintf(out, sz, "%.4s", src);
    }
}

static lv_color_t cycle_mode_dot_color(bool online, bool auto_on, bool is_rand) {
    if (!online) {
        return COL_BORDER;
    }
    if (!auto_on) {
        return COL_AMBER;
    }
    return is_rand ? COL_CYAN : COL_BLUE;
}

static lv_color_t host_os_color(uint8_t os_id) {
    switch (os_id & 3U) {
    case 1U:  return COL_CYAN;      /* WIN: sky blue */
    case 2U:  return COL_INDIGO;    /* IOS: indigo */
    case 3U:  return COL_AMBER;     /* LNX: amber */
    default:  return COL_MAC_CREAM; /* MAC: cream/silver */
    }
}

static inline uint8_t dongle_hid_mods_to_art(uint8_t raw) {
    uint8_t out = 0U;
    if ((raw & ((1U << 1) | (1U << 5))) != 0U) { /* LSHIFT | RSHIFT */
        out |= SOFLE_MOD_SHIFT;
    }
    if ((raw & ((1U << 0) | (1U << 4))) != 0U) { /* LCTRL | RCTRL */
        out |= SOFLE_MOD_CTRL;
    }
    if ((raw & ((1U << 2) | (1U << 6))) != 0U) { /* LALT | RALT */
        out |= SOFLE_MOD_ALT;
    }
    if ((raw & ((1U << 3) | (1U << 7))) != 0U) { /* LGUI | RGUI */
        out |= SOFLE_MOD_GUI;
    }
    return out;
}

static inline int64_t dongle_key_fx_duration_ms(uint8_t fx) {
    switch (fx) {
    case SOFLE_ART_FX_SPACE:
        return 700LL;
    case SOFLE_ART_FX_ENTER:
        return 900LL;
    case SOFLE_ART_FX_TAB:
        return 750LL;
    case SOFLE_ART_FX_CAPS:
        return 950LL;
    case SOFLE_ART_FX_BSPC:
        return 600LL;
    case SOFLE_ART_FX_ESC:
        return 600LL;
    default:
        return 0LL;
    }
}

static void populate_art_key_fx(struct sofle_art_ctx *actx, const struct dongle_ui_state *snap,
                                int64_t now) {
    uint8_t raw_mods = snap->mod_raw_mask;
    if (snap->implicit_mods_mask != 0U && now < snap->implicit_mods_until_ms) {
        raw_mods |= snap->implicit_mods_mask;
    }
    actx->mods_held = dongle_hid_mods_to_art(raw_mods);
    if (snap->key_fx != SOFLE_ART_FX_NONE && now < snap->key_fx_until_ms) {
        int64_t span = MAX(1LL, snap->key_fx_until_ms - snap->key_fx_start_ms);
        int64_t prog = ((now - snap->key_fx_start_ms) * 15LL) / span;
        actx->key_fx = snap->key_fx;
        actx->key_fx_prog = (uint8_t)CLAMP(prog, 0LL, 15LL);
    } else {
        actx->key_fx = SOFLE_ART_FX_NONE;
        actx->key_fx_prog = 0U;
    }
}

static void set_backlight_pct(uint8_t pct) {
    if (pct > 100U) {
        pct = 100U;
    }
    if (dui.bl_pct == pct) {
        return;
    }
    dui.bl_pct = pct;
    if (lcd_bl_pwm.dev && device_is_ready(lcd_bl_pwm.dev)) {
        uint32_t pulse = (uint32_t)(((uint64_t)lcd_bl_pwm.period * pct) / 100ULL);
        (void)pwm_set_dt(&lcd_bl_pwm, lcd_bl_pwm.period, pulse);
    }
}

static lv_color_t batt_color(uint8_t pct, bool valid) {
    if (!valid) {
        return COL_MUTED;
    }
    if (pct <= 20U) {
        return COL_CORAL;
    }
    if (pct <= 45U) {
        return COL_AMBER;
    }
    return COL_GREEN;
}

static uint32_t compute_period_ms_locked(int64_t now) {
    bool in_splash = (dui.splash_kind != DONGLE_SPLASH_NONE && now < dui.splash_until_ms);
    bool in_egg = (dui.egg_kind != SOFLE_EGG_NONE && now < dui.egg_until_ms);
    if ((in_splash || in_egg) && dui.awake) {
        return dui.usb_powered ? MIN(USB_FRAME_MS, DONGLE_SPLASH_MS) : DONGLE_SPLASH_MS;
    }
    if (dui.usb_powered) {
        return dui.awake ? USB_FRAME_MS : USB_SAVER_MS;
    }
    if (!dui.awake) {
        return BAT_SLOW_MS;
    }
    return ((now - dui.last_activity_ms) < BAT_SLOWDOWN_MS) ? BAT_FAST_MS : BAT_SLOW_MS;
}

static uint8_t compute_backlight_pct_locked(int64_t now) {
    bool in_splash = (dui.splash_kind != DONGLE_SPLASH_NONE && now < dui.splash_until_ms);
    bool in_egg = (dui.egg_kind != SOFLE_EGG_NONE && now < dui.egg_until_ms);
    if (dui.usb_powered) {
        return dui.awake ? (uint8_t)CONFIG_SOFLE_DONGLE_BL_USB_PCT : 25U;
    }
    if (!dui.awake) {
        return 0U;
    }
    if (in_splash || in_egg) {
        return (uint8_t)CONFIG_SOFLE_DONGLE_BL_BAT_PCT;
    }
    return ((now - dui.last_activity_ms) < BAT_SLOWDOWN_MS)
               ? (uint8_t)CONFIG_SOFLE_DONGLE_BL_BAT_PCT
               : (uint8_t)CONFIG_SOFLE_DONGLE_BL_BAT_DIM_PCT;
}

static void refresh_ui_work_handler(struct k_work *work);
static K_WORK_DEFINE(dongle_ui_work, refresh_ui_work_handler);
static void dongle_ui_timer_cb(struct k_timer *timer);
static K_TIMER_DEFINE(dongle_ui_timer, dongle_ui_timer_cb, NULL);

/* ============================================================================
 * Flash NVS Persistence (sofle_dscr/prefs) — runs on lowprio workqueue
 * ============================================================================ */
#if IS_ENABLED(CONFIG_SETTINGS)
struct dscr_saved_prefs {
    uint8_t ver;
    uint8_t page;
    uint8_t pet_theme;
    uint8_t pet_theme_auto;
    uint8_t pet_theme_random;
    uint8_t companion;
    uint8_t pad[2];
};

static struct dscr_saved_prefs last_saved_dscr;
static bool has_saved_dscr;

static void dscr_build_prefs_locked(struct dscr_saved_prefs *out) {
    memset(out, 0, sizeof(*out));
    out->ver = 1U;
    out->page = dui.page % SOFLE_DONGLE_PAGE_COUNT;
    out->pet_theme = dui.pet_theme % SOFLE_ART_THEME_COUNT;
    out->pet_theme_auto = dui.pet_theme_auto ? 1U : 0U;
    out->pet_theme_random = dui.pet_theme_random ? 1U : 0U;
    out->companion = dui.companion % SOFLE_COMP_COUNT;
}

static void dscr_save_work_fn(struct k_work *work) {
    ARG_UNUSED(work);
    struct dscr_saved_prefs prefs;
    k_mutex_lock(&dui_lock, K_FOREVER);
    dscr_build_prefs_locked(&prefs);
    k_mutex_unlock(&dui_lock);

    if (!has_saved_dscr || memcmp(&prefs, &last_saved_dscr, sizeof(prefs)) != 0) {
        if (settings_save_one("sofle_dscr/prefs", &prefs, sizeof(prefs)) == 0) {
            last_saved_dscr = prefs;
            has_saved_dscr = true;
        }
    }
}
static K_WORK_DELAYABLE_DEFINE(dscr_save_work, dscr_save_work_fn);

static void dscr_queue_save(void) {
    k_work_reschedule_for_queue(zmk_workqueue_lowprio_work_q(), &dscr_save_work,
                                K_MSEC(CONFIG_ZMK_SETTINGS_SAVE_DEBOUNCE));
}

void sofle_dongle_screen_flush_save(void) {
    if (k_work_delayable_is_pending(&dscr_save_work)) {
        k_work_cancel_delayable(&dscr_save_work);
    }
    dscr_save_work_fn(NULL);
}

static int dscr_settings_set(const char *name, size_t len, settings_read_cb read_cb,
                             void *cb_arg) {
    const char *next;
    if (settings_name_steq(name, "prefs", &next) && !next &&
        len == sizeof(struct dscr_saved_prefs)) {
        struct dscr_saved_prefs p;
        if (read_cb(cb_arg, &p, sizeof(p)) == (ssize_t)sizeof(p) && p.ver == 1U) {
            k_mutex_lock(&dui_lock, K_FOREVER);
            dui.page = p.page % SOFLE_DONGLE_PAGE_COUNT;
            dui.pet_theme = p.pet_theme % SOFLE_ART_THEME_COUNT;
            dui.pet_theme_auto = (p.pet_theme_auto != 0U);
            dui.pet_theme_random = (p.pet_theme_random != 0U);
            dui.companion = p.companion % SOFLE_COMP_COUNT;
            dui.pet_rand_bag = DONGLE_THEME_BAG_ALL & ~(1UL << dui.pet_theme);
            last_saved_dscr = p;
            has_saved_dscr = true;
            bool ready = screen_ready;
            k_mutex_unlock(&dui_lock);
            if (ready) {
                k_work_submit_to_queue(zmk_display_work_q(), &dongle_ui_work);
            }
            return 0;
        }
    }
    return -ENOENT;
}

SETTINGS_STATIC_HANDLER_DEFINE(sofle_dscr, "sofle_dscr", NULL, dscr_settings_set, NULL, NULL);
#else
static inline void dscr_queue_save(void) {}
void sofle_dongle_screen_flush_save(void) {}
#endif

static void dongle_ui_timer_cb(struct k_timer *timer) {
    ARG_UNUSED(timer);
    if (screen_ready) {
        k_work_submit_to_queue(zmk_display_work_q(), &dongle_ui_work);
    }
}

static void reschedule_timer_locked(int64_t now) {
    uint32_t want = compute_period_ms_locked(now);
    if (want != dui.curr_period_ms && screen_ready) {
        dui.curr_period_ms = want;
        k_timer_start(&dongle_ui_timer, K_MSEC(want), K_MSEC(want));
    }
}

static void set_obj_visible(lv_obj_t *obj, bool vis) {
    if (!obj) {
        return;
    }
    bool hidden = lv_obj_has_flag(obj, LV_OBJ_FLAG_HIDDEN);
    if (vis && hidden) {
        lv_obj_remove_flag(obj, LV_OBJ_FLAG_HIDDEN);
    } else if (!vis && !hidden) {
        lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
    }
}

static void set_label_text_if_changed(lv_obj_t *lbl, const char *txt) {
    if (!lbl || !txt) {
        return;
    }
    const char *cur = lv_label_get_text(lbl);
    if (cur && strcmp(cur, txt) == 0) {
        return;
    }
    lv_label_set_text(lbl, txt);
}

static void set_bar_val_if_changed(lv_obj_t *bar, int32_t val) {
    if (!bar) {
        return;
    }
    if (lv_bar_get_value(bar) == val) {
        return;
    }
    lv_bar_set_value(bar, val, LV_ANIM_OFF);
}

static void set_bg_color_if_changed(lv_obj_t *obj, lv_color_t col, lv_style_selector_t sel) {
    if (!obj) {
        return;
    }
    if (lv_color_eq(lv_obj_get_style_bg_color(obj, sel), col)) {
        return;
    }
    lv_obj_set_style_bg_color(obj, col, sel);
}

static void set_border_color_if_changed(lv_obj_t *obj, lv_color_t col, lv_style_selector_t sel) {
    if (!obj) {
        return;
    }
    if (lv_color_eq(lv_obj_get_style_border_color(obj, sel), col)) {
        return;
    }
    lv_obj_set_style_border_color(obj, col, sel);
}

static void set_text_color_if_changed(lv_obj_t *obj, lv_color_t col, lv_style_selector_t sel) {
    if (!obj) {
        return;
    }
    if (lv_color_eq(lv_obj_get_style_text_color(obj, sel), col)) {
        return;
    }
    lv_obj_set_style_text_color(obj, col, sel);
}

static void set_img_src_if_changed(lv_obj_t *img, const void *src) {
    if (!img || !src) {
        return;
    }
    if (lv_image_get_src(img) == src) {
        return;
    }
    lv_image_set_src(img, src);
}

static void apply_bar_grad(lv_obj_t *bar, lv_color_t col_start, lv_color_t col_end,
                           lv_color_t track_bg, int32_t radius) {
    if (!bar) {
        return;
    }
    lv_obj_set_style_bg_color(bar, track_bg, LV_PART_MAIN);
    lv_obj_set_style_radius(bar, radius, LV_PART_MAIN);
    lv_obj_set_style_bg_color(bar, col_start, LV_PART_INDICATOR);
    lv_obj_set_style_bg_grad_color(bar, col_end, LV_PART_INDICATOR);
    lv_obj_set_style_bg_grad_dir(bar, LV_GRAD_DIR_HOR, LV_PART_INDICATOR);
    lv_obj_set_style_radius(bar, radius, LV_PART_INDICATOR);
}

static lv_obj_t *make_card(lv_obj_t *parent, int32_t x, int32_t y, int32_t w, int32_t h,
                           lv_color_t bg, lv_color_t border) {
    lv_obj_t *c = lv_obj_create(parent);
    lv_obj_remove_style_all(c);
    lv_obj_set_pos(c, x, y);
    lv_obj_set_size(c, w, h);
    lv_obj_set_style_bg_color(c, bg, 0);
    lv_obj_set_style_bg_opa(c, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(c, border, 0);
    lv_obj_set_style_border_width(c, 1, 0);
    lv_obj_set_style_radius(c, 8, 0);
    lv_obj_clear_flag(c, LV_OBJ_FLAG_SCROLLABLE);
    return c;
}

static lv_obj_t *make_label(lv_obj_t *parent, const lv_font_t *font, lv_color_t col,
                            const char *txt) {
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, col, 0);
    lv_label_set_text(l, txt);
    return l;
}

static lv_obj_t *make_mini_bar(lv_obj_t *parent, int32_t x, int32_t y, int32_t w, int32_t h,
                               lv_color_t ind_col) {
    lv_obj_t *b = lv_bar_create(parent);
    lv_obj_set_pos(b, x, y);
    lv_obj_set_size(b, w, h);
    lv_bar_set_range(b, 0, 100);
    lv_bar_set_value(b, 0, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(b, COL_BG, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(b, (h >= 4) ? 2 : 0, LV_PART_MAIN);
    lv_obj_set_style_bg_color(b, ind_col, LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_radius(b, (h >= 4) ? 2 : 0, LV_PART_INDICATOR);
    return b;
}

static lv_obj_t *make_dot(lv_obj_t *parent, int32_t x, int32_t y, int32_t sz, lv_color_t col) {
    lv_obj_t *d = lv_obj_create(parent);
    lv_obj_remove_style_all(d);
    lv_obj_set_pos(d, x, y);
    lv_obj_set_size(d, sz, sz);
    lv_obj_set_style_bg_color(d, col, 0);
    lv_obj_set_style_bg_opa(d, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(d, sz / 2, 0);
    lv_obj_clear_flag(d, LV_OBJ_FLAG_SCROLLABLE);
    return d;
}

static void build_top_bar(lv_obj_t *scr) {
    lv_obj_t *bar = make_card(scr, 0, 0, SCREEN_W, TOPBAR_H, COL_TOPBAR, COL_BORDER);
    lv_obj_set_style_radius(bar, 0, 0);
    lv_obj_set_style_border_width(bar, 0, 0);

    /* Direct pixel-logo Transport pill (x=4, w=34): USB trident or BT rune + channel 1..5 */
    top_conn_pill = make_card(bar, 4, 4, 34, 22, COL_CYAN, COL_CYAN);
    lv_obj_set_style_radius(top_conn_pill, 6, 0);
    top_conn_img = lv_image_create(top_conn_pill);
    lv_image_set_src(top_conn_img, &icon_usb_dsc);
    lv_obj_set_pos(top_conn_img, 9, 4);
    top_conn_lbl = make_label(top_conn_pill, &lv_font_montserrat_12, COL_BG, "1");
    lv_obj_align(top_conn_lbl, LV_ALIGN_RIGHT_MID, -5, 0);
    set_obj_visible(top_conn_lbl, false);

    /* Direct pixel-logo Host OS pill (x=40, w=24): Apple / Win / iPhone / Tux + AUTO/LOCK dot */
    top_os_pill = make_card(bar, 40, 4, 24, 22, COL_CARD_ALT, COL_MAC_CREAM);
    lv_obj_set_style_radius(top_os_pill, 6, 0);
    top_os_img = lv_image_create(top_os_pill);
    lv_image_set_src(top_os_img, &icon_os_mac_dsc);
    lv_obj_set_pos(top_os_img, 5, 4);
    top_os_dot = make_dot(top_os_pill, 18, 16, 3, COL_CYAN);

    /* 126px dedicated battery budget (x=68..194) clears worst-case "D+100 LCHG RCHG" easily */
    top_batt_lbl = make_label(bar, &lv_font_montserrat_12, COL_TEXT, "D-- L-- R--");
    lv_obj_set_pos(top_batt_lbl, 68, 8);
    lv_obj_set_width(top_batt_lbl, 126);
    lv_label_set_long_mode(top_batt_lbl, LV_LABEL_LONG_CLIP);

    /* Multi-Agent live status badge (or held modifier pill C/S/A/G when Vibe is idle) */
    top_vibe_pill = make_card(bar, 197, 4, 36, 22, COL_BLUE, COL_BLUE);
    lv_obj_set_style_radius(top_vibe_pill, 6, 0);
    top_vibe_lbl = make_label(top_vibe_pill, &lv_font_montserrat_12, COL_BG, "R:1");
    lv_obj_center(top_vibe_lbl);
    set_obj_visible(top_vibe_pill, false);

    top_caps_pill = make_card(bar, 235, 4, 32, 22, COL_CORAL, COL_CORAL);
    lv_obj_set_style_radius(top_caps_pill, 6, 0);
    lv_obj_t *cl = make_label(top_caps_pill, &lv_font_montserrat_12, COL_BG, "CAP");
    lv_obj_center(cl);
    set_obj_visible(top_caps_pill, false);

    top_layer_pill = make_card(bar, 269, 4, 47, 22, COL_CARD_ALT, COL_BLUE);
    lv_obj_set_style_radius(top_layer_pill, 6, 0);
    top_layer_lbl = make_label(top_layer_pill, &lv_font_montserrat_12, COL_BLUE, "BASE");
    lv_obj_center(top_layer_lbl);

    /* Global 2px idle/sleep progress hairline along bottom edge of Top Menu Bar */
    top_sleep_bar = make_mini_bar(bar, 0, TOPBAR_H - 2, SCREEN_W, 2, COL_CYAN);
    lv_obj_set_style_bg_color(top_sleep_bar, COL_BORDER, LV_PART_MAIN);
}

static void build_page_dash(lv_obj_t *parent) {
    /* Left hero WPM card + Mini Abstract Sofle Split-Wing Emblem */
    lv_obj_t *wcard = make_card(parent, 8, 6, 126, 86, COL_CARD, COL_BORDER);
    lv_obj_t *wt = make_label(wcard, &lv_font_montserrat_12, COL_MUTED, "WPM");
    lv_obj_set_pos(wt, 10, 5);

    /* Tiny abstract Sofle split emblem (3 staggered bars per wing, lights up with typing!) */
    static const int32_t mini_y[3] = {9, 5, 7};
    for (int i = 0; i < 3; i++) {
        dash_sofle_l[i] = make_card(wcard, 78 + i * 5, mini_y[i], 4, 11, COL_BORDER, COL_BORDER);
        lv_obj_set_style_radius(dash_sofle_l[i], 1, 0);
        dash_sofle_r[i] = make_card(wcard, 99 + i * 5, mini_y[2 - i], 4, 11, COL_BORDER, COL_BORDER);
        lv_obj_set_style_radius(dash_sofle_r[i], 1, 0);
    }

    dash_wpm_lbl = make_label(wcard, &sofle_font_wpm_28, COL_CYAN, "000");
    lv_obj_set_pos(dash_wpm_lbl, 10, 20);
    dash_peak_lbl = make_label(wcard, &lv_font_montserrat_12, COL_AMBER, "PK 0");
    lv_obj_set_pos(dash_peak_lbl, 10, 52);
    dash_up_lbl = make_label(wcard, &lv_font_montserrat_12, COL_MUTED, "00:00  BL85");
    lv_obj_set_pos(dash_up_lbl, 10, 68);

    /* Right Telemetry Card: Lifetime Keys + Keyboard RGB + Dongle 9-LED Ring + Slim 3px Sleep */
    lv_obj_t *tcard = make_card(parent, 140, 6, 172, 86, COL_CARD, COL_BORDER);
    lv_obj_t *kt = make_label(tcard, &lv_font_montserrat_12, COL_MUTED, "KEYS");
    lv_obj_set_pos(kt, 10, 5);
    dash_pwr_lbl = make_label(tcard, &lv_font_montserrat_12, COL_GREEN, "USB+ 18F");
    lv_obj_align(dash_pwr_lbl, LV_ALIGN_TOP_RIGHT, -10, 5);
    dash_keys_lbl = make_label(tcard, &lv_font_montserrat_16, COL_TEXT, "0");
    lv_obj_set_pos(dash_keys_lbl, 10, 20);
    dash_rgb_lbl = make_label(tcard, &lv_font_montserrat_12, COL_PURPLE, "KB RBM 50% H190");
    lv_obj_set_pos(dash_rgb_lbl, 10, 40);
    dash_ring_lbl = make_label(tcard, &lv_font_montserrat_12, COL_CYAN, "RG THM 25% H205");
    lv_obj_set_pos(dash_ring_lbl, 10, 56);
    dash_sleep_bar = make_mini_bar(tcard, 10, 76, 152, 3, COL_GREEN);

    /* Bottom 24-Bar Expanded Live WPM Wave (+10px taller!) + Ultra-Slim 3px [Theme | OLED] */
    lv_obj_t *ccard = make_card(parent, 8, 98, 304, 106, COL_CARD, COL_BORDER);
    lv_obj_t *ct = make_label(ccard, &lv_font_montserrat_12, COL_MUTED, "WAVE");
    lv_obj_set_pos(ct, 10, 5);

    for (int i = 0; i < WPM_BARS; i++) {
        lv_obj_t *b = lv_obj_create(ccard);
        lv_obj_remove_style_all(b);
        lv_obj_set_style_bg_color(b, COL_CYAN, 0);
        lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(b, 2, 0);
        lv_obj_set_size(b, 8, 4);
        lv_obj_set_pos(b, 12 + i * 12, 88);
        dash_bars[i] = b;
    }

    dash_thm_dot = make_dot(ccard, 12, 96, 5, COL_CYAN);
    dash_thm_bar = make_mini_bar(ccard, 20, 97, 130, 3, COL_CYAN);
    dash_oled_dot = make_dot(ccard, 158, 96, 5, COL_BORDER);
    dash_oled_bar = make_mini_bar(ccard, 166, 97, 126, 3, COL_PURPLE);
}

static void build_page_pet(lv_obj_t *parent) {
    /* 22-Theme Pixel-Art Stage: 150x76 RGB565 scaled 2x nearest -> 300x152 px.
     * Keep clip_corner OFF so LVGL 9 never allocates an ARGB8888 corner-mask layer. */
    pet_stage_card = make_card(parent, 8, 4, 304, 156, COL_BG, COL_BORDER);
    lv_obj_set_style_border_width(pet_stage_card, 2, 0);
    lv_obj_set_style_radius(pet_stage_card, 2, 0);

    pet_stage_img = lv_image_create(pet_stage_card);
    lv_obj_set_pos(pet_stage_img, 0, 0);
    lv_obj_set_size(pet_stage_img, 300, 152);
    lv_image_set_src(pet_stage_img, sofle_art_get_stage_dsc());
    lv_image_set_inner_align(pet_stage_img, LV_IMAGE_ALIGN_STRETCH);
    lv_image_set_antialias(pet_stage_img, false);

    /* Ultra-Slim 3px Theme-Styled Progress Strip directly beneath stage: [Theme | OLED | Sleep] */
    pet_thm_dot = make_dot(parent, 8, 163, 5, COL_CYAN);
    pet_thm_bar = make_mini_bar(parent, 16, 164, 88, 3, COL_CYAN);

    pet_oled_dot = make_dot(parent, 110, 163, 5, COL_BORDER);
    pet_oled_bar = make_mini_bar(parent, 118, 164, 88, 3, COL_PURPLE);

    pet_slp_bar = make_mini_bar(parent, 212, 164, 100, 3, COL_GREEN);

    /* Reclaimed Rich 2-Row Compact Data Footer (zero progress percentage text!) */
    lv_obj_t *foot = make_card(parent, 8, 171, 304, 34, COL_CARD, COL_BORDER);
    lv_obj_set_style_radius(foot, 6, 0);

    /* Row 1: WPM / Peak / Keys (left) | Uptime + FPS (right) */
    pet_row1_l_lbl = make_label(foot, &lv_font_montserrat_12, COL_CYAN, "W0 PK0 K0");
    lv_obj_set_pos(pet_row1_l_lbl, 8, 3);
    pet_row1_r_lbl = make_label(foot, &lv_font_montserrat_12, COL_MAC_CREAM, "00:00  18F");
    lv_obj_align(pet_row1_r_lbl, LV_ALIGN_TOP_RIGHT, -8, 3);

    /* Row 2: Keyboard RGB Effect+Brt+Tier (left) | Dongle 9-LED Ring Live Status (right) */
    pet_row2_l_lbl = make_label(foot, &lv_font_montserrat_12, COL_PURPLE, "KB RBM 50% ECO");
    lv_obj_set_pos(pet_row2_l_lbl, 8, 18);
    pet_row2_r_lbl = make_label(foot, &lv_font_montserrat_12, COL_CYAN, "RG THM 25%");
    lv_obj_align(pet_row2_r_lbl, LV_ALIGN_TOP_RIGHT, -8, 18);
}

static lv_obj_t *make_batt_bar(lv_obj_t *parent, int32_t x, int32_t y, int32_t w) {
    lv_obj_t *b = lv_bar_create(parent);
    lv_obj_set_pos(b, x, y);
    lv_obj_set_size(b, w, 3);
    lv_bar_set_range(b, 0, 100);
    lv_bar_set_value(b, 0, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(b, COL_BG, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(b, 1, LV_PART_MAIN);
    lv_obj_set_style_bg_color(b, COL_GREEN, LV_PART_INDICATOR);
    lv_obj_set_style_radius(b, 1, LV_PART_INDICATOR);
    return b;
}

static void build_page_stat(lv_obj_t *parent) {
    /* Expanded 136px Interactive 4-Row Sofle Split + Twin Live OLEDs Card */
    lv_obj_t *bp = make_card(parent, 8, 4, 304, 136, COL_CARD, COL_BORDER);

    sofle_map_img = lv_image_create(bp);
    lv_obj_set_pos(sofle_map_img, 1, 24);
    lv_obj_set_size(sofle_map_img, 300, 88);
    lv_image_set_src(sofle_map_img, sofle_art_get_sofle_dsc());
    lv_image_set_inner_align(sofle_map_img, LV_IMAGE_ALIGN_STRETCH);
    lv_image_set_antialias(sofle_map_img, false);

    /* Compact header + twin 6x6 live L/R RF link status LEDs */
    lv_obj_t *hdr = make_label(bp, &lv_font_montserrat_12, COL_CYAN, "SOFLE");
    lv_obj_set_pos(hdr, 10, 5);
    stat_l_led = make_dot(bp, 56, 8, 6, COL_BORDER);
    stat_r_led = make_dot(bp, 66, 8, 6, COL_BORDER);
    stat_layer_lbl = make_label(bp, &lv_font_montserrat_12, COL_BLUE, "L0 BASE");
    lv_obj_align(stat_layer_lbl, LV_ALIGN_TOP_RIGHT, -10, 5);

    stat_l_lbl = make_label(bp, &lv_font_montserrat_12, COL_MUTED, "L --");
    lv_obj_set_pos(stat_l_lbl, 10, 117);
    stat_d_lbl = make_label(bp, &lv_font_montserrat_12, COL_CYAN, "D 100%");
    lv_obj_align(stat_d_lbl, LV_ALIGN_BOTTOM_MID, 0, -5);
    stat_r_lbl = make_label(bp, &lv_font_montserrat_12, COL_MUTED, "R --");
    lv_obj_align(stat_r_lbl, LV_ALIGN_BOTTOM_RIGHT, -10, -5);

    /* Unified Sleek Telemetry Card (y=144..205, 61px): 3px L/D/R bars + 2 rich rows + 3px OLED/Sleep */
    lv_obj_t *mc = make_card(parent, 8, 144, 304, 61, COL_CARD, COL_BORDER);
    stat_l_bar = make_batt_bar(mc, 10, 6, 88);
    stat_d_bar = make_batt_bar(mc, 108, 6, 88);
    stat_r_bar = make_batt_bar(mc, 206, 6, 88);

    stat_rgb_lbl = make_label(mc, &lv_font_montserrat_12, COL_PURPLE, "KB OFF ECO");
    lv_obj_set_pos(stat_rgb_lbl, 10, 14);
    stat_ring_lbl = make_label(mc, &lv_font_montserrat_12, COL_CYAN, "RG 1D");
    lv_obj_align(stat_ring_lbl, LV_ALIGN_TOP_RIGHT, -10, 14);

    stat_wpm_lbl = make_label(mc, &lv_font_montserrat_12, COL_TEXT, "W0 PK0 K0");
    lv_obj_set_pos(stat_wpm_lbl, 10, 31);
    stat_up_lbl = make_label(mc, &lv_font_montserrat_12, COL_MUTED, "00:00  18F");
    lv_obj_align(stat_up_lbl, LV_ALIGN_TOP_RIGHT, -10, 31);

    stat_oled_dot = make_dot(mc, 10, 50, 5, COL_BORDER);
    stat_oled_bar = make_mini_bar(mc, 18, 51, 132, 3, COL_PURPLE);
    stat_slp_bar = make_mini_bar(mc, 158, 51, 136, 3, COL_GREEN);
}

static void build_page_vibe(lv_obj_t *parent) {
    vibe_card = make_card(parent, 6, 4, 308, 128, COL_CARD, COL_CYAN);
    lv_obj_set_style_border_width(vibe_card, 2, 0);

    /* Left 1:1 Native 124x116 Pixel-Art AI Companion Stage (Gemini/Codex/Claude/Grok/DeepSeek)
     * Keep clip_corner OFF (like pet_stage_card) so LVGL 9 never allocates an ARGB8888 mask layer. */
    vibe_comp_box = make_card(vibe_card, 4, 5, (int32_t)SOFLE_ART_COMP_W + 2,
                              (int32_t)SOFLE_ART_COMP_H + 2, COL_BG, COL_CYAN);
    lv_obj_set_style_radius(vibe_comp_box, 2, 0);
    lv_obj_set_style_border_width(vibe_comp_box, 1, 0);

    vibe_comp_img = lv_image_create(vibe_comp_box);
    lv_image_set_src(vibe_comp_img, sofle_art_get_companion_dsc());
    lv_obj_set_pos(vibe_comp_img, 1, 1);

    /* Row 1: Companion Pill + Mode Pill + Optional Multi-Agent Queue Count */
    vibe_agent_pill = make_card(vibe_card, 135, 6, 78, 20, COL_CARD_ALT, COL_CYAN);
    lv_obj_set_style_radius(vibe_agent_pill, 5, 0);
    vibe_agent_lbl = make_label(vibe_agent_pill, &lv_font_montserrat_12, COL_CYAN, "GEMINI");
    lv_obj_center(vibe_agent_lbl);

    vibe_mode_pill = make_card(vibe_card, 216, 6, 44, 20, COL_TOPBAR, COL_BORDER);
    lv_obj_set_style_radius(vibe_mode_pill, 5, 0);
    vibe_mode_lbl = make_label(vibe_mode_pill, &lv_font_montserrat_12, COL_MUTED, "NORM");
    lv_obj_center(vibe_mode_lbl);

    vibe_queue_lbl = make_label(vibe_card, &lv_font_montserrat_12, COL_MUTED, "");
    lv_obj_set_pos(vibe_queue_lbl, 262, 9);
    lv_obj_set_width(vibe_queue_lbl, 40);
    lv_obj_set_style_text_align(vibe_queue_lbl, LV_TEXT_ALIGN_RIGHT, 0);

    /* Row 2: Visual Animated State LED + Crisp 2-4 Char State Code + Timer/WPM */
    vibe_state_led = make_dot(vibe_card, 136, 34, 10, COL_CYAN);
    vibe_state_lbl = make_label(vibe_card, &lv_font_montserrat_16, COL_CYAN, "IDLE");
    lv_obj_set_pos(vibe_state_lbl, 150, 30);
    lv_obj_set_width(vibe_state_lbl, 96);
    lv_label_set_long_mode(vibe_state_lbl, LV_LABEL_LONG_CLIP);

    vibe_timer_lbl = make_label(vibe_card, &lv_font_montserrat_12, COL_TEXT, "0W");
    lv_obj_set_pos(vibe_timer_lbl, 248, 33);
    lv_obj_set_width(vibe_timer_lbl, 54);
    lv_obj_set_style_text_align(vibe_timer_lbl, LV_TEXT_ALIGN_RIGHT, 0);

    /* Row 3: 5 Visual Companion Color-Pip Dots + Link/CJK Status LED Pills */
    int32_t pip_x = 136;
    for (int i = 0; i < SOFLE_COMP_COUNT; i++) {
        lv_color_t c_acc = lv_color_hex(companion_accent_rgb[i]);
        lv_color_t c_brd = lv_color_hex(companion_border_rgb[i]);
        int32_t pw = (i == 0) ? 18 : 7;
        lv_obj_t *pip = lv_obj_create(vibe_card);
        lv_obj_remove_style_all(pip);
        lv_obj_set_size(pip, pw, 7);
        lv_obj_set_pos(pip, pip_x, 56);
        lv_obj_set_style_bg_color(pip, c_acc, 0);
        lv_obj_set_style_bg_opa(pip, (i == 0) ? LV_OPA_COVER : LV_OPA_40, 0);
        lv_obj_set_style_border_color(pip, c_brd, 0);
        lv_obj_set_style_border_width(pip, (i == 0) ? 1 : 0, 0);
        lv_obj_set_style_radius(pip, 3, 0);
        lv_obj_clear_flag(pip, LV_OBJ_FLAG_SCROLLABLE);
        vibe_comp_pip[i] = pip;
        pip_x += pw + 4;
    }

    vibe_link_pill = make_card(vibe_card, 234, 51, 32, 16, COL_TOPBAR, COL_BORDER);
    lv_obj_set_style_radius(vibe_link_pill, 4, 0);
    vibe_link_lbl = make_label(vibe_link_pill, &lv_font_montserrat_12, COL_MUTED, "LOC");
    lv_obj_center(vibe_link_lbl);

    vibe_cjk_pill = make_card(vibe_card, 270, 51, 32, 16, COL_BG, COL_BORDER);
    lv_obj_set_style_radius(vibe_cjk_pill, 4, 0);
    vibe_cjk_lbl = make_label(vibe_cjk_pill, &lv_font_montserrat_12, COL_BORDER, "CJK");
    lv_obj_center(vibe_cjk_lbl);

    /* Row 4A (Host-Managed): UTF-8 CJK Title & Detail (hidden when local!) */
    vibe_title_lbl = make_label(vibe_card, vibe_utf8_font(), COL_TEXT, "");
    lv_obj_set_pos(vibe_title_lbl, 136, 70);
    lv_obj_set_width(vibe_title_lbl, 166);
    lv_label_set_long_mode(vibe_title_lbl, LV_LABEL_LONG_CLIP);
    set_obj_visible(vibe_title_lbl, false);

    vibe_detail_lbl = make_label(vibe_card, vibe_utf8_font(), COL_MUTED, "");
    lv_obj_set_pos(vibe_detail_lbl, 136, 90);
    lv_obj_set_width(vibe_detail_lbl, 166);
    lv_label_set_long_mode(vibe_detail_lbl, LV_LABEL_LONG_CLIP);
    set_obj_visible(vibe_detail_lbl, false);

    /* Row 4B (Local): 12-Bar Live Typing/Energy Visual Equalizer + Recent-Action Badge */
    for (int i = 0; i < VIBE_EQ_BARS; i++) {
        lv_obj_t *b = lv_obj_create(vibe_card);
        lv_obj_remove_style_all(b);
        lv_obj_set_style_bg_color(b, COL_CYAN, 0);
        lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(b, 2, 0);
        lv_obj_set_size(b, 10, 4);
        lv_obj_set_pos(b, 136 + i * 14, 103);
        lv_obj_clear_flag(b, LV_OBJ_FLAG_SCROLLABLE);
        vibe_eq_bars[i] = b;
    }

    vibe_act_pill = make_card(vibe_card, 262, 71, 40, 17, COL_BG, COL_CYAN);
    lv_obj_set_style_radius(vibe_act_pill, 4, 0);
    vibe_act_lbl = make_label(vibe_act_pill, &lv_font_montserrat_12, COL_TEXT, "OK");
    lv_obj_center(vibe_act_lbl);
    set_obj_visible(vibe_act_pill, false);

    /* Row 5: Ultra-Slim 3px Companion-Gradient Progress / Energy Bar */
    vibe_prog_bar = lv_bar_create(vibe_card);
    lv_obj_set_pos(vibe_prog_bar, 136, 115);
    lv_obj_set_size(vibe_prog_bar, 166, 3);
    lv_bar_set_range(vibe_prog_bar, 0, 100);
    lv_bar_set_value(vibe_prog_bar, 0, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(vibe_prog_bar, COL_TOPBAR, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(vibe_prog_bar, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(vibe_prog_bar, 1, LV_PART_MAIN);
    lv_obj_set_style_bg_color(vibe_prog_bar, COL_CYAN, LV_PART_INDICATOR);
    lv_obj_set_style_bg_grad_color(vibe_prog_bar, COL_PURPLE, LV_PART_INDICATOR);
    lv_obj_set_style_bg_grad_dir(vibe_prog_bar, LV_GRAD_DIR_HOR, LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(vibe_prog_bar, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_radius(vibe_prog_bar, 1, LV_PART_INDICATOR);

    /* Lower Proportional Physical Dongle Key & 2x2 Visual Chord Deck ([K2 K3 / K4 | K1] + C1..C4) */
    vibe_deck_card = make_card(parent, 6, 136, 308, 68, COL_CARD_ALT, COL_BORDER);

    /* Left hardware cluster: K2 (top-left), K3 (top-mid), K4 (wide bottom bar), K1 (tall Choc) */
    vibe_key_pill[1] = make_card(vibe_deck_card, 5, 4, 62, 28, COL_CARD, COL_BORDER);
    lv_obj_set_style_radius(vibe_key_pill[1], 5, 0);
    vibe_key_lbl[1] = make_label(vibe_key_pill[1], &lv_font_montserrat_12, COL_TEXT, "ES/^C");
    lv_obj_center(vibe_key_lbl[1]);

    vibe_key_pill[2] = make_card(vibe_deck_card, 71, 4, 62, 28, COL_CARD, COL_BORDER);
    lv_obj_set_style_radius(vibe_key_pill[2], 5, 0);
    vibe_key_lbl[2] = make_label(vibe_key_pill[2], &lv_font_montserrat_12, COL_TEXT, "MC/MD");
    lv_obj_center(vibe_key_lbl[2]);

    vibe_key_pill[3] = make_card(vibe_deck_card, 5, 36, 128, 26, COL_CARD, COL_BORDER);
    lv_obj_set_style_radius(vibe_key_pill[3], 5, 0);
    vibe_key_lbl[3] = make_label(vibe_key_pill[3], &lv_font_montserrat_12, COL_TEXT, "FC/EX");
    lv_obj_center(vibe_key_lbl[3]);

    /* Tall mechanical Choc K1 keycap spanning full height with subtle inner bevel rectangle */
    vibe_key_pill[0] = make_card(vibe_deck_card, 137, 4, 56, 58, COL_CARD, COL_BORDER);
    lv_obj_set_style_radius(vibe_key_pill[0], 6, 0);
    vibe_k1_bevel = make_card(vibe_key_pill[0], 4, 4, 46, 48, COL_CARD_ALT, COL_BORDER);
    lv_obj_set_style_radius(vibe_k1_bevel, 4, 0);
    vibe_key_lbl[0] = make_label(vibe_k1_bevel, &lv_font_montserrat_16, COL_TEXT, "OK");
    lv_obj_align(vibe_key_lbl[0], LV_ALIGN_TOP_MID, 0, 7);
    vibe_k1_sub_lbl = make_label(vibe_k1_bevel, &lv_font_montserrat_12, COL_MUTED, "AL");
    lv_obj_align(vibe_k1_sub_lbl, LV_ALIGN_BOTTOM_MID, 0, -6);

    /* Right 2x2 visual combo cluster: 14x12 miniature hardware-chord silhouette + action label */
    static const int32_t cx_pos[4] = {199, 253, 199, 253};
    static const int32_t cy_pos[4] = {4, 4, 36, 36};
    static const int32_t ch_val[4] = {28, 28, 26, 26};
    for (int i = 0; i < 4; i++) {
        vibe_combo_pill[i] = make_card(vibe_deck_card, cx_pos[i], cy_pos[i], 50, ch_val[i],
                                       COL_TOPBAR, COL_BORDER);
        lv_obj_set_style_radius(vibe_combo_pill[i], 5, 0);

        vibe_combo_img[i] = lv_image_create(vibe_combo_pill[i]);
        lv_image_set_src(vibe_combo_img[i], icon_chord_dscs[i]);
        lv_obj_align(vibe_combo_img[i], LV_ALIGN_LEFT_MID, 3, 0);

        vibe_combo_lbl[i] = make_label(vibe_combo_pill[i], &lv_font_montserrat_12, COL_MUTED, "AI+");
        lv_obj_set_width(vibe_combo_lbl[i], 28);
        lv_obj_set_style_text_align(vibe_combo_lbl[i], LV_TEXT_ALIGN_CENTER, 0);
        lv_label_set_long_mode(vibe_combo_lbl[i], LV_LABEL_LONG_CLIP);
        lv_obj_align(vibe_combo_lbl[i], LV_ALIGN_RIGHT_MID, -2, 0);
    }
}

static void build_screensaver(lv_obj_t *scr) {
    saver_cont = make_card(scr, 0, 0, SCREEN_W, SCREEN_H, lv_color_hex(0x05070B),
                           lv_color_hex(0x05070B));
    lv_obj_set_style_radius(saver_cont, 0, 0);
    lv_obj_set_style_border_width(saver_cont, 0, 0);

    saver_badge = make_card(saver_cont, 80, 78, 158, 82, COL_TOPBAR, COL_CYAN);
    lv_obj_set_style_radius(saver_badge, 12, 0);

    /* Floating abstract Sofle split emblem inside USB standby screensaver */
    static const int32_t sy[3] = {15, 11, 13};
    for (int i = 0; i < 3; i++) {
        lv_obj_t *sl = make_card(saver_badge, 46 + i * 7, sy[i], 5, 13, COL_CYAN, COL_CYAN);
        lv_obj_set_style_radius(sl, 2, 0);
        lv_obj_t *sr = make_card(saver_badge, 91 + i * 7, sy[2 - i], 5, 13, COL_CYAN, COL_CYAN);
        lv_obj_set_style_radius(sr, 2, 0);
    }
    lv_obj_t *sd1 = make_card(saver_badge, 70, 21, 5, 5, COL_GREEN, COL_GREEN);
    lv_obj_set_style_radius(sd1, 3, 0);
    lv_obj_t *sd2 = make_card(saver_badge, 81, 21, 5, 5, COL_GREEN, COL_GREEN);
    lv_obj_set_style_radius(sd2, 3, 0);

    lv_obj_t *t = make_label(saver_badge, &lv_font_montserrat_16, COL_MAC_CREAM, "SOFLE");
    lv_obj_align(t, LV_ALIGN_CENTER, 0, 4);
    saver_sub = make_label(saver_badge, &lv_font_montserrat_12, COL_MUTED, "D-- L-- R--");
    lv_obj_align(saver_sub, LV_ALIGN_BOTTOM_MID, 0, -8);
    set_obj_visible(saver_cont, false);
}

static void build_splash(lv_obj_t *scr) {
    /* Full-screen 160x120 @ 2x = 320x240 Macintosh Boot / Shallow-Wake Splash */
    splash_cont = lv_obj_create(scr);
    lv_obj_remove_style_all(splash_cont);
    lv_obj_set_pos(splash_cont, 0, 0);
    lv_obj_set_size(splash_cont, SCREEN_W, SCREEN_H);
    lv_obj_clear_flag(splash_cont, LV_OBJ_FLAG_SCROLLABLE);

    splash_img = lv_image_create(splash_cont);
    lv_obj_set_pos(splash_img, 0, 0);
    lv_obj_set_size(splash_img, SCREEN_W, SCREEN_H);
    lv_image_set_src(splash_img, sofle_art_get_splash_dsc());
    lv_image_set_inner_align(splash_img, LV_IMAGE_ALIGN_STRETCH);
    lv_image_set_antialias(splash_img, false);
    set_obj_visible(splash_cont, false);

    /* Hardware-clipped CRT shutter curtains for final 220ms boot scan / 230ms wake iris reveal */
    splash_iris_top = lv_obj_create(scr);
    lv_obj_remove_style_all(splash_iris_top);
    lv_obj_set_style_bg_color(splash_iris_top, lv_color_hex(0x06080E), 0);
    lv_obj_set_style_bg_opa(splash_iris_top, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(splash_iris_top, COL_CYAN, 0);
    lv_obj_set_style_border_width(splash_iris_top, 2, 0);
    lv_obj_set_style_border_side(splash_iris_top, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_clear_flag(splash_iris_top, LV_OBJ_FLAG_SCROLLABLE);
    set_obj_visible(splash_iris_top, false);

    splash_iris_bot = lv_obj_create(scr);
    lv_obj_remove_style_all(splash_iris_bot);
    lv_obj_set_style_bg_color(splash_iris_bot, lv_color_hex(0x06080E), 0);
    lv_obj_set_style_bg_opa(splash_iris_bot, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(splash_iris_bot, COL_CYAN, 0);
    lv_obj_set_style_border_width(splash_iris_bot, 3, 0);
    lv_obj_set_style_border_side(splash_iris_bot, LV_BORDER_SIDE_TOP, 0);
    lv_obj_clear_flag(splash_iris_bot, LV_OBJ_FLAG_SCROLLABLE);
    set_obj_visible(splash_iris_bot, false);

    /* Native 320x240 anti-aliased glass HUD floating above 7.0s full-color milestone stage */
    egg_hud_cont = lv_obj_create(scr);
    lv_obj_remove_style_all(egg_hud_cont);
    lv_obj_set_pos(egg_hud_cont, 0, 0);
    lv_obj_set_size(egg_hud_cont, SCREEN_W, SCREEN_H);
    lv_obj_clear_flag(egg_hud_cont, LV_OBJ_FLAG_SCROLLABLE);

    egg_pill_l = lv_obj_create(egg_hud_cont);
    lv_obj_remove_style_all(egg_pill_l);
    lv_obj_set_pos(egg_pill_l, 8, 6);
    lv_obj_set_size(egg_pill_l, LV_SIZE_CONTENT, 24);
    lv_obj_set_style_bg_color(egg_pill_l, lv_color_hex(0x0B101B), 0);
    lv_obj_set_style_bg_opa(egg_pill_l, LV_OPA_80, 0);
    lv_obj_set_style_border_color(egg_pill_l, COL_AMBER, 0);
    lv_obj_set_style_border_width(egg_pill_l, 1, 0);
    lv_obj_set_style_radius(egg_pill_l, 6, 0);
    lv_obj_set_style_pad_left(egg_pill_l, 8, 0);
    lv_obj_set_style_pad_right(egg_pill_l, 8, 0);
    lv_obj_set_style_pad_top(egg_pill_l, 4, 0);
    lv_obj_set_style_pad_bottom(egg_pill_l, 4, 0);
    lv_obj_clear_flag(egg_pill_l, LV_OBJ_FLAG_SCROLLABLE);
    egg_lbl_l = make_label(egg_pill_l, &lv_font_montserrat_12, COL_AMBER, "1K");
    lv_obj_center(egg_lbl_l);

    egg_pill_r = lv_obj_create(egg_hud_cont);
    lv_obj_remove_style_all(egg_pill_r);
    lv_obj_align(egg_pill_r, LV_ALIGN_TOP_RIGHT, -8, 6);
    lv_obj_set_size(egg_pill_r, LV_SIZE_CONTENT, 24);
    lv_obj_set_style_bg_color(egg_pill_r, lv_color_hex(0x0B101B), 0);
    lv_obj_set_style_bg_opa(egg_pill_r, LV_OPA_80, 0);
    lv_obj_set_style_border_color(egg_pill_r, COL_CYAN, 0);
    lv_obj_set_style_border_width(egg_pill_r, 1, 0);
    lv_obj_set_style_radius(egg_pill_r, 6, 0);
    lv_obj_set_style_pad_left(egg_pill_r, 8, 0);
    lv_obj_set_style_pad_right(egg_pill_r, 8, 0);
    lv_obj_set_style_pad_top(egg_pill_r, 4, 0);
    lv_obj_set_style_pad_bottom(egg_pill_r, 4, 0);
    lv_obj_clear_flag(egg_pill_r, LV_OBJ_FLAG_SCROLLABLE);
    egg_lbl_r = make_label(egg_pill_r, &lv_font_montserrat_12, COL_TEXT, "FW");
    lv_obj_center(egg_lbl_r);

    egg_prog_bar = lv_bar_create(egg_hud_cont);
    lv_obj_set_pos(egg_prog_bar, 0, SCREEN_H - 4);
    lv_obj_set_size(egg_prog_bar, SCREEN_W, 4);
    lv_bar_set_range(egg_prog_bar, 0, 100);
    lv_bar_set_value(egg_prog_bar, 100, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(egg_prog_bar, lv_color_hex(0x090D16), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(egg_prog_bar, LV_OPA_70, LV_PART_MAIN);
    lv_obj_set_style_radius(egg_prog_bar, 0, LV_PART_MAIN);
    lv_obj_set_style_bg_color(egg_prog_bar, COL_AMBER, LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(egg_prog_bar, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_radius(egg_prog_bar, 0, LV_PART_INDICATOR);
    set_obj_visible(egg_hud_cont, false);
}

static void format_commas_u32(uint32_t v, char *out, size_t sz) {
    if (v >= 1000000U) {
        snprintf(out, sz, "%u,%03u,%03u", (unsigned)(v / 1000000U),
                 (unsigned)((v / 1000U) % 1000U), (unsigned)(v % 1000U));
    } else if (v >= 1000U) {
        snprintf(out, sz, "%u,%03u", (unsigned)(v / 1000U), (unsigned)(v % 1000U));
    } else {
        snprintf(out, sz, "%u", (unsigned)v);
    }
}

static lv_color_t toast_accent_color(const char *tag) {
    if (!tag || !tag[0]) {
        return COL_CYAN;
    }
    if (strncmp(tag, "RING", 4) == 0 || strncmp(tag, "RNG", 3) == 0 ||
        strncmp(tag, "KBD RGB", 7) == 0 || strncmp(tag, "RGB", 3) == 0) {
        return COL_PURPLE;
    }
    if (strncmp(tag, "LCK", 3) == 0 || strncmp(tag, "AUTO", 4) == 0 ||
        strncmp(tag, "OUT", 3) == 0 || strncmp(tag, "KBD PWR", 7) == 0 ||
        strncmp(tag, "HALVES", 6) == 0 || strncmp(tag, "PWR", 3) == 0 ||
        strncmp(tag, "SYS", 3) == 0 || strncmp(tag, "HOLD", 4) == 0) {
        return COL_AMBER;
    }
    if (strncmp(tag, "ERR", 3) == 0 || strncmp(tag, "DONGLE", 6) == 0 ||
        strncmp(tag, "BOOT", 4) == 0 || strncmp(tag, "ABRT", 4) == 0) {
        return COL_CORAL;
    }
    if (strncmp(tag, "VIBE", 4) == 0) {
        return COL_GREEN;
    }
    if (strncmp(tag, "PAGE", 4) == 0 || strncmp(tag, "SEQ", 3) == 0 ||
        strncmp(tag, "MODE", 4) == 0) {
        return COL_BLUE;
    }
    return COL_CYAN;
}

static bool str_has_non_ascii(const char *s) {
    if (!s) {
        return false;
    }
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        if (*p >= 0x80U) {
            return true;
        }
    }
    return false;
}

static void build_toast(lv_obj_t *scr) {
    /* Slim 320x32 Macintosh Top Menu Bar notification overlay: 0 px obstruction of stage */
    toast_box = make_card(scr, 0, 0, SCREEN_W, TOPBAR_H, lv_color_hex(0x0F172A), COL_CYAN);
    lv_obj_set_style_radius(toast_box, 0, 0);
    lv_obj_set_style_border_width(toast_box, 2, 0);
    lv_obj_set_style_border_side(toast_box, LV_BORDER_SIDE_BOTTOM, 0);

    toast_pill = make_card(toast_box, 6, 4, 76, 22, COL_CYAN, COL_CYAN);
    lv_obj_set_style_radius(toast_pill, 5, 0);
    toast_lbl1 = make_label(toast_pill, &lv_font_montserrat_12, COL_BG, "");
    lv_obj_set_width(toast_lbl1, 72);
    lv_label_set_long_mode(toast_lbl1, LV_LABEL_LONG_CLIP);
    lv_obj_set_style_text_align(toast_lbl1, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_center(toast_lbl1);

    toast_lbl2 = make_label(toast_box, &lv_font_montserrat_16, COL_TEXT, "");
    lv_obj_set_width(toast_lbl2, SCREEN_W - 94);
    lv_label_set_long_mode(toast_lbl2, LV_LABEL_LONG_CLIP);
    lv_obj_align(toast_lbl2, LV_ALIGN_LEFT_MID, 88, -1);
    set_obj_visible(toast_box, false);
}

static void refresh_ui_work_handler(struct k_work *work) {
    ARG_UNUSED(work);
    if (!screen_ready) {
        return;
    }

    int64_t now = k_uptime_get();
    /* Runs exclusively on single-threaded display_work_q: keep snapshot off the thread stack */
    static struct dongle_ui_state snap;
    bool need_blank = false;
    bool need_unblank = false;
    uint8_t want_bl = 0;

    k_mutex_lock(&dui_lock, K_FOREVER);
    dui.frame++;

    if ((now - dui.last_wpm_ms) >= 1000) {
        dui.last_wpm_ms = now;
        memmove(&dui.wpm_hist[0], &dui.wpm_hist[1], WPM_BARS - 1);
        dui.wpm_hist[WPM_BARS - 1] = dui.wpm_curr;
    }

    if (!dui.awake && !dui.usb_powered) {
        if (!dui.disp_blanked) {
            dui.disp_blanked = true;
            need_blank = true;
        }
    } else if (dui.disp_blanked) {
        dui.disp_blanked = false;
        need_unblank = true;
    }

    if (dui.splash_kind != DONGLE_SPLASH_NONE && now >= dui.splash_until_ms) {
        dui.splash_kind = DONGLE_SPLASH_NONE;
        dui.splash_until_ms = 0;
        dui.pet_theme_last_ms = now;
    }
    if (dui.egg_kind != SOFLE_EGG_NONE && now >= dui.egg_until_ms) {
        dui.egg_kind = SOFLE_EGG_NONE;
        dui.egg_until_ms = 0;
        dui.pet_theme_last_ms = now;
    }
    if (dui.key_fx != SOFLE_ART_FX_NONE && now >= dui.key_fx_until_ms) {
        dui.key_fx = SOFLE_ART_FX_NONE;
        dui.key_fx_until_ms = 0;
    }
    if (dui.implicit_mods_mask != 0U && now >= dui.implicit_mods_until_ms) {
        dui.implicit_mods_mask = 0U;
        dui.implicit_mods_until_ms = 0;
    }

    want_bl = compute_backlight_pct_locked(now);
    reschedule_timer_locked(now);
    snap = dui;
    k_mutex_unlock(&dui_lock);

    set_backlight_pct(want_bl);

    if (need_blank && disp_dev && device_is_ready(disp_dev)) {
        display_blanking_on(disp_dev);
        return;
    }
    if (need_unblank && disp_dev && device_is_ready(disp_dev)) {
        display_blanking_off(disp_dev);
    }
    if (snap.disp_blanked) {
        return;
    }

    /* Overlay side-accurate L (0) & R (1) telemetry from 3-byte GATT service so L/R never swap.
     * Always clear batt_peer_valid when a single half disconnects (never keep stale battery!). */
    bool half_conn[2] = {false, false};
    bool half_usb[2] = {false, false};
    for (uint8_t hi = 0; hi < 2U; hi++) {
        uint8_t h_pct = 0;
        bool h_bv = false;
        sofle_dongle_get_half_telemetry(hi, &half_conn[hi], &half_usb[hi], &h_pct, &h_bv);
        if (half_conn[hi]) {
            if (h_bv) {
                snap.batt_peer[hi] = h_pct;
                snap.batt_peer_valid[hi] = true;
            }
        } else {
            snap.batt_peer_valid[hi] = false;
        }
    }

    /* USB 10-min Idle Screensaver */
    if (!snap.awake && snap.usb_powered) {
        set_obj_visible(splash_cont, false);
        set_obj_visible(splash_iris_top, false);
        set_obj_visible(splash_iris_bot, false);
        set_obj_visible(egg_hud_cont, false);
        set_obj_visible(saver_cont, true);
        int32_t sx = 24 + (int32_t)((snap.frame * 5U) % 136U);
        int32_t sy = 36 + (int32_t)((snap.frame * 3U) % 120U);
        lv_obj_set_pos(saver_badge, sx, sy);
        char ls[6], rs[6], sb[24];
        if (half_usb[0]) {
            snprintf(ls, sizeof(ls), "CHG");
        } else if (snap.batt_peer_valid[0]) {
            snprintf(ls, sizeof(ls), "%u", snap.batt_peer[0]);
        } else {
            snprintf(ls, sizeof(ls), "--");
        }
        if (half_usb[1]) {
            snprintf(rs, sizeof(rs), "CHG");
        } else if (snap.batt_peer_valid[1]) {
            snprintf(rs, sizeof(rs), "%u", snap.batt_peer[1]);
        } else {
            snprintf(rs, sizeof(rs), "--");
        }
        snprintf(sb, sizeof(sb), "D%u L%s R%s", snap.batt_dongle, ls, rs);
        set_label_text_if_changed(saver_sub, sb);
        return;
    }
    set_obj_visible(saver_cont, false);

    /* Classic Macintosh 3.6s Cold Boot / 1.05s Shallow-Wake Splash */
    bool splash_active = (snap.splash_kind != DONGLE_SPLASH_NONE && now < snap.splash_until_ms);
    int64_t splash_elapsed = splash_active ? (now - snap.splash_start_ms) : 0;
    bool boot_wipe = splash_active && (snap.splash_kind == DONGLE_SPLASH_BOOT) &&
                     (splash_elapsed >= (DONGLE_BOOT_SPLASH_MS - DONGLE_BOOT_WIPE_MS));
    bool wake_wipe = splash_active && (snap.splash_kind == DONGLE_SPLASH_WAKE) &&
                     (splash_elapsed >= (DONGLE_WAKE_SPLASH_MS - DONGLE_WAKE_WIPE_MS));

    if (splash_active && !boot_wipe && !wake_wipe) {
        uint8_t kpage_l = 0, kpage_r = 0, egaze = 0, emood = 0;
        bool kauto = false, krand = false, pleft = false, egg_on = false;
        int16_t pxw = 0;
        sofle_dongle_get_kbd_oled_state(&kpage_l, &kpage_r, &kauto, &krand, &egaze, &emood, &pxw,
                                        &pleft, &egg_on);

        struct sofle_art_splash_ctx sctx = {0};
        sctx.elapsed_ms = splash_elapsed;
        sctx.total_ms = (snap.splash_kind == DONGLE_SPLASH_BOOT) ? DONGLE_BOOT_SPLASH_MS
                                                                 : DONGLE_WAKE_SPLASH_MS;
        sctx.kbd_page_l = kpage_l;
        sctx.kbd_page_r = kpage_r;
        sctx.batt_dongle = snap.batt_dongle;
        sctx.batt_l = snap.batt_peer[0];
        sctx.batt_r = snap.batt_peer[1];
        sctx.batt_l_valid = snap.batt_peer_valid[0];
        sctx.batt_r_valid = snap.batt_peer_valid[1];
        sctx.half_usb_l = half_usb[0];
        sctx.half_usb_r = half_usb[1];
        sctx.usb_powered = snap.usb_powered;
        sctx.is_usb_transport = (snap.transport == ZMK_TRANSPORT_USB);
        sctx.bt_profile = snap.bt_profile;
        sctx.bt_connected = snap.bt_connected;
        sctx.wake_style = snap.wake_count & 1U;

        if (snap.splash_kind == DONGLE_SPLASH_BOOT) {
            sofle_art_render_boot_splash(&sctx);
        } else {
            sofle_art_render_wake_splash(&sctx);
        }
        set_obj_visible(splash_iris_top, false);
        set_obj_visible(splash_iris_bot, false);
        set_obj_visible(egg_hud_cont, false);
        set_obj_visible(toast_box, false);
        set_obj_visible(splash_cont, true);
        lv_obj_invalidate(splash_img);
        return;
    }

    /* 1000-Key Milestone 7.0s Full-Screen HD Celebration (synced 1:1 w/ Sofle OLEDs) */
    bool egg_active = (!splash_active && snap.egg_kind != SOFLE_EGG_NONE && now < snap.egg_until_ms);
    int64_t egg_total = (snap.egg_until_ms > snap.egg_start_ms)
                            ? (snap.egg_until_ms - snap.egg_start_ms)
                            : 7000LL;
    int64_t egg_elapsed = egg_active ? (now - snap.egg_start_ms) : 0;
    bool egg_wipe = egg_active && (egg_elapsed >= (egg_total - DONGLE_EGG_WIPE_MS));

    if (egg_active && !egg_wipe) {
        struct sofle_art_egg_ctx ectx = {
            .kind = snap.egg_kind,
            .elapsed_ms = egg_elapsed,
            .total_ms = egg_total,
            .key_count = snap.egg_keys,
            .is_auto_milestone = snap.egg_is_auto,
        };
        sofle_art_render_milestone_egg(&ectx);

        lv_color_t acol = lv_color_hex(sofle_art_egg_accent_hex(snap.egg_kind));
        char lbuf[16];
        if (snap.egg_keys > 0U) {
            format_compact_keys(snap.egg_keys, lbuf, sizeof(lbuf));
        } else {
            snprintf(lbuf, sizeof(lbuf), "#%u", (unsigned)snap.egg_kind);
        }
        set_label_text_if_changed(egg_lbl_l, lbuf);
        set_text_color_if_changed(egg_lbl_l, snap.egg_is_auto ? COL_AMBER : acol, 0);
        set_border_color_if_changed(egg_pill_l, snap.egg_is_auto ? COL_AMBER : acol, 0);

        set_label_text_if_changed(egg_lbl_r, sofle_art_egg_title(snap.egg_kind));
        set_border_color_if_changed(egg_pill_r, acol, 0);

        int32_t rem_pct = 100 - (int32_t)((egg_elapsed * 100LL) / MAX(1LL, egg_total - DONGLE_EGG_WIPE_MS));
        if (rem_pct < 0) rem_pct = 0;
        if (rem_pct > 100) rem_pct = 100;
        set_bar_val_if_changed(egg_prog_bar, rem_pct);
        set_bg_color_if_changed(egg_prog_bar, acol, LV_PART_INDICATOR);

        set_obj_visible(splash_iris_top, false);
        set_obj_visible(splash_iris_bot, false);
        set_obj_visible(toast_box, false);
        set_obj_visible(splash_cont, true);
        set_obj_visible(egg_hud_cont, true);
        lv_obj_invalidate(splash_img);
        return;
    }
    set_obj_visible(splash_cont, false);
    set_obj_visible(egg_hud_cont, false);

    /* Fetch unified hub telemetry & Vibe snapshot once per frame */
    struct sofle_dongle_hub_telemetry htel;
    sofle_dongle_get_hub_telemetry(&htel);

    struct sofle_vibe_snapshot vsnap;
    sofle_dongle_vibe_get_snapshot(&vsnap);

    /* Real persistent lifetime keystrokes (synced w/ NVS hub counter) */
    uint32_t total_keys = (htel.lifetime_keys > snap.key_count) ? htel.lifetime_keys : snap.key_count;
    uint32_t up_mins = (uint32_t)(now / 60000LL);
    uint32_t up_hrs = (up_mins / 60U) % 100U;
    up_mins %= 60U;

    const char *pwr_tier = htel.rgb_usb_plus ? "USB+" : (htel.rgb_boost ? "BST" : "ECO");
    const char *eff_s = (htel.rgb_effect < SOFLE_RGB_EFF_COUNT) ? rgb_eff_short[htel.rgb_effect] : "RGB";

    /* Global 22-theme auto-cycle timer (OLED-parity RAND shuffle / SEQ / LOCK) */
    uint8_t theme_now = snap.pet_theme;
    int64_t theme_last_ms = snap.pet_theme_last_ms;
    if (snap.awake && snap.pet_theme_auto && (now - theme_last_ms) >= DONGLE_THEME_CYCLE_MS) {
        k_mutex_lock(&dui_lock, K_FOREVER);
        if (dui.pet_theme_random) {
            dui.pet_theme = dongle_pick_next_random_theme_locked(now);
        } else {
            dui.pet_theme = (dui.pet_theme + 1U) % SOFLE_ART_THEME_COUNT;
        }
        dui.pet_theme_last_ms = now;
        theme_now = dui.pet_theme;
        theme_last_ms = now;
        k_mutex_unlock(&dui_lock);
    }
    uint8_t thm_pct = 0U;
    if (snap.pet_theme_auto) {
        int64_t tel = (theme_last_ms > 0 && now > theme_last_ms) ? (now - theme_last_ms) : 0LL;
        thm_pct = (uint8_t)CLAMP((tel * 100LL) / DONGLE_THEME_CYCLE_MS, 0LL, 100LL);
    }

    /* Global idle / sleep progress percentage */
    uint8_t slp_pct = 0U;
#if CONFIG_ZMK_IDLE_TIMEOUT > 0
    {
        int64_t idle_ms = (snap.last_activity_ms > 0 && now > snap.last_activity_ms)
                              ? (now - snap.last_activity_ms)
                              : 0LL;
        slp_pct = (uint8_t)CLAMP((idle_ms * 100LL) / (int64_t)CONFIG_ZMK_IDLE_TIMEOUT, 0LL, 100LL);
    }
#endif
    lv_color_t slp_col = sleep_progress_color(slp_pct);
    bool oled_online = (htel.connected_peers > 0U);
    uint8_t oled_pct = (oled_online && htel.oled_auto_cycle) ? htel.oled_cycle_pct : 0U;
    lv_color_t thm_dot_col = cycle_mode_dot_color(true, snap.pet_theme_auto, snap.pet_theme_random);
    lv_color_t oled_dot_col =
        cycle_mode_dot_color(oled_online, htel.oled_auto_cycle, htel.oled_auto_random);
    uint32_t fps = snap.curr_period_ms ? (1000U / snap.curr_period_ms) : 0U;

    /* Shared Dongle 9-LED ring live telemetry for DASH / ART / MAP */
    bool ring_on = false, rail_on = false;
    uint8_t rmode = 0U, rbrt = 25U;
    uint16_t rhue = 205U;
    sofle_dongle_led_get_ring_status(&ring_on, &rmode, &rail_on);
    sofle_dongle_led_get_prefs(&rbrt, &rhue, NULL);

    /* Update Top Menu Bar (Direct Pixel Logos: USB/BT + Apple/Win/iOS/Linux) */
    if (snap.transport == ZMK_TRANSPORT_USB) {
        set_bg_color_if_changed(top_conn_pill, COL_CYAN, 0);
        set_border_color_if_changed(top_conn_pill, COL_CYAN, 0);
        if (lv_image_get_src(top_conn_img) != &icon_usb_dsc) {
            lv_image_set_src(top_conn_img, &icon_usb_dsc);
            lv_obj_set_pos(top_conn_img, 9, 4);
        }
        set_obj_visible(top_conn_lbl, false);
    } else {
        lv_color_t conn_col = snap.bt_connected ? COL_BLUE : COL_AMBER;
        const lv_image_dsc_t *bt_dsc = snap.bt_connected ? &icon_bt_conn_dsc : &icon_bt_bond_dsc;
        char ch_buf[4];
        snprintf(ch_buf, sizeof(ch_buf), "%u", (unsigned)(snap.bt_profile + 1U));
        set_bg_color_if_changed(top_conn_pill, conn_col, 0);
        set_border_color_if_changed(top_conn_pill, conn_col, 0);
        if (lv_image_get_src(top_conn_img) != bt_dsc) {
            lv_image_set_src(top_conn_img, bt_dsc);
            lv_obj_set_pos(top_conn_img, 5, 4);
        }
        set_label_text_if_changed(top_conn_lbl, ch_buf);
        set_obj_visible(top_conn_lbl, true);
    }

    uint8_t os_id = htel.host_os & 3U;
    lv_color_t os_col = host_os_color(os_id);
    set_border_color_if_changed(top_os_pill, os_col, 0);
    set_img_src_if_changed(top_os_img, icon_os_dscs[os_id]);
    set_bg_color_if_changed(top_os_dot, htel.host_os_auto ? COL_CYAN : COL_AMBER, 0);

    char bbuf[28];
    char lstr[6], rstr[6];
    if (half_usb[0]) {
        snprintf(lstr, sizeof(lstr), "CHG");
    } else if (snap.batt_peer_valid[0]) {
        snprintf(lstr, sizeof(lstr), "%u", snap.batt_peer[0]);
    } else {
        snprintf(lstr, sizeof(lstr), "--");
    }
    if (half_usb[1]) {
        snprintf(rstr, sizeof(rstr), "CHG");
    } else if (snap.batt_peer_valid[1]) {
        snprintf(rstr, sizeof(rstr), "%u", snap.batt_peer[1]);
    } else {
        snprintf(rstr, sizeof(rstr), "--");
    }
    snprintf(bbuf, sizeof(bbuf), "D%s%u L%s R%s", snap.usb_powered ? "+" : "", snap.batt_dongle,
             lstr, rstr);
    set_label_text_if_changed(top_batt_lbl, bbuf);

    set_label_text_if_changed(top_layer_lbl, snap.layer_name);
    if (snap.coding_mode && snap.layer_idx == 4U) {
        lv_color_t cc = lv_color_hex(sofle_dongle_companion_accent_hex(snap.companion));
        set_bg_color_if_changed(top_layer_pill, cc, 0);
        set_border_color_if_changed(top_layer_pill, cc, 0);
        set_text_color_if_changed(top_layer_lbl, COL_BG, 0);
    } else {
        set_bg_color_if_changed(top_layer_pill, COL_CARD_ALT, 0);
        set_border_color_if_changed(top_layer_pill, COL_BORDER, 0);
        set_text_color_if_changed(top_layer_lbl, COL_CYAN, 0);
    }
    set_obj_visible(top_caps_pill, snap.caps_on);

    /* Top badge: Vibe AI active status OR held keyboard modifiers (S/C/A/G) when Vibe is idle */
    if (vsnap.state != SOFLE_VIBE_IDLE || vsnap.run_count > 0U || vsnap.wait_count > 0U) {
        char vb[12];
        lv_color_t vbc = COL_BLUE;
        if (vsnap.state == SOFLE_VIBE_ERROR) {
            snprintf(vb, sizeof(vb), "ERR");
            vbc = COL_CORAL;
        } else if (vsnap.state == SOFLE_VIBE_WAITING || vsnap.wait_count > 0U) {
            snprintf(vb, sizeof(vb), "W:%u", (unsigned)MAX(1U, vsnap.wait_count));
            vbc = COL_AMBER;
        } else if (vsnap.state == SOFLE_VIBE_VOICE) {
            snprintf(vb, sizeof(vb), "MIC");
            vbc = COL_CYAN;
        } else if (vsnap.state == SOFLE_VIBE_DONE) {
            snprintf(vb, sizeof(vb), "OK");
            vbc = COL_GREEN;
        } else {
            snprintf(vb, sizeof(vb), "R:%u", (unsigned)MAX(1U, vsnap.run_count));
            vbc = COL_BLUE;
        }
        set_bg_color_if_changed(top_vibe_pill, vbc, 0);
        set_border_color_if_changed(top_vibe_pill, vbc, 0);
        set_label_text_if_changed(top_vibe_lbl, vb);
        set_obj_visible(top_vibe_pill, true);
    } else {
        uint8_t raw_mods = snap.mod_raw_mask |
                           ((now < snap.implicit_mods_until_ms) ? snap.implicit_mods_mask : 0U);
        uint8_t mods = dongle_hid_mods_to_art(raw_mods);
        if (mods != 0U) {
            char mb[6];
            int mi = 0;
            if (mods & SOFLE_MOD_CTRL)  mb[mi++] = 'C';
            if (mods & SOFLE_MOD_SHIFT) mb[mi++] = 'S';
            if (mods & SOFLE_MOD_ALT)   mb[mi++] = 'A';
            if (mods & SOFLE_MOD_GUI)   mb[mi++] = 'G';
            mb[mi] = '\0';
            set_bg_color_if_changed(top_vibe_pill, COL_PURPLE, 0);
            set_border_color_if_changed(top_vibe_pill, COL_PURPLE, 0);
            set_label_text_if_changed(top_vibe_lbl, mb);
            set_obj_visible(top_vibe_pill, true);
        } else {
            set_obj_visible(top_vibe_pill, false);
        }
    }

    /* Update global 2px sleep progress hairline across ALL pages */
    set_bar_val_if_changed(top_sleep_bar, slp_pct);
    static uint8_t last_slp_tier = 255U;
    uint8_t slp_tier = (slp_pct >= 90U) ? 2U : ((slp_pct >= 70U) ? 1U : 0U);
    if (slp_tier != last_slp_tier) {
        last_slp_tier = slp_tier;
        lv_color_t top_sc = (slp_tier == 0U) ? COL_CYAN : slp_col;
        lv_obj_set_style_bg_color(top_sleep_bar, top_sc, LV_PART_INDICATOR);
        lv_obj_set_style_bg_color(dash_sleep_bar, slp_col, LV_PART_INDICATOR);
        lv_obj_set_style_bg_color(pet_slp_bar, slp_col, LV_PART_INDICATOR);
        lv_obj_set_style_bg_grad_color(pet_slp_bar, slp_col, LV_PART_INDICATOR);
        lv_obj_set_style_bg_color(stat_slp_bar, slp_col, LV_PART_INDICATOR);
    }

    /* Show Active Page */
    for (int p = 0; p < SOFLE_DONGLE_PAGE_COUNT; p++) {
        set_obj_visible(page_cont[p], p == snap.page);
    }

    if (snap.page != SOFLE_DONGLE_PAGE_PET) {
        sofle_dongle_led_set_theme_hint(theme_now, 0x38BDF8U, 0x305AA0U, false);
    }

    if (snap.page == SOFLE_DONGLE_PAGE_DASH) {
        char buf[40];
        snprintf(buf, sizeof(buf), "%03u", snap.wpm_curr);
        set_label_text_if_changed(dash_wpm_lbl, buf);
        snprintf(buf, sizeof(buf), "PK %u", snap.wpm_peak);
        set_label_text_if_changed(dash_peak_lbl, buf);
        snprintf(buf, sizeof(buf), "%02u:%02u  BL%u", (unsigned)up_hrs, (unsigned)up_mins,
                 (unsigned)want_bl);
        set_label_text_if_changed(dash_up_lbl, buf);

        char kbuf[16];
        format_commas_u32(total_keys, kbuf, sizeof(kbuf));
        set_label_text_if_changed(dash_keys_lbl, kbuf);

        snprintf(buf, sizeof(buf), "%s %uF", pwr_tier, (unsigned)fps);
        set_label_text_if_changed(dash_pwr_lbl, buf);
        set_text_color_if_changed(dash_pwr_lbl,
                                  htel.rgb_usb_plus ? COL_GREEN
                                                    : (htel.rgb_boost ? COL_AMBER : COL_CYAN),
                                  0);

        if (htel.rgb_ambient_on) {
            snprintf(buf, sizeof(buf), "KB %s %u%% H%u", eff_s, (unsigned)htel.rgb_brightness,
                     (unsigned)htel.rgb_hue);
        } else {
            snprintf(buf, sizeof(buf), "KB OFF %s", pwr_tier);
        }
        set_label_text_if_changed(dash_rgb_lbl, buf);
        set_text_color_if_changed(dash_rgb_lbl, htel.rgb_ambient_on ? COL_PURPLE : COL_MUTED, 0);

        if (ring_on) {
            snprintf(buf, sizeof(buf), "RG %s %u%% H%u",
                     ring_mode_short[rmode % SOFLE_RING_MODE_COUNT], (unsigned)rbrt,
                     (unsigned)rhue);
        } else {
            snprintf(buf, sizeof(buf), "RG OFF %s", snap.usb_powered ? "0mA" : "1D");
        }
        set_label_text_if_changed(dash_ring_lbl, buf);
        set_text_color_if_changed(dash_ring_lbl, ring_on ? COL_CYAN : COL_MUTED, 0);
        set_bar_val_if_changed(dash_sleep_bar, slp_pct);

        set_bg_color_if_changed(dash_thm_dot, thm_dot_col, 0);
        set_bg_color_if_changed(dash_thm_bar, thm_dot_col, LV_PART_INDICATOR);
        set_bar_val_if_changed(dash_thm_bar, thm_pct);
        set_bg_color_if_changed(dash_oled_dot, oled_dot_col, 0);
        set_bar_val_if_changed(dash_oled_bar, oled_pct);

        static uint8_t last_wpm_hist[WPM_BARS];
        static bool dash_bars_inited;
        if (!dash_bars_inited || memcmp(last_wpm_hist, snap.wpm_hist, WPM_BARS) != 0) {
            memcpy(last_wpm_hist, snap.wpm_hist, WPM_BARS);
            dash_bars_inited = true;
            uint8_t vmax = 30;
            for (int i = 0; i < WPM_BARS; i++) {
                if (snap.wpm_hist[i] > vmax) {
                    vmax = snap.wpm_hist[i];
                }
            }
            for (int i = 0; i < WPM_BARS; i++) {
                int32_t bh = 4 + ((int32_t)snap.wpm_hist[i] * 66) / vmax;
                lv_obj_set_size(dash_bars[i], 8, bh);
                lv_obj_set_pos(dash_bars[i], 12 + i * 12, 92 - bh);
                lv_color_t bc = (snap.wpm_hist[i] >= 75) ? COL_CORAL
                                : (snap.wpm_hist[i] >= 40) ? COL_GREEN : COL_CYAN;
                lv_obj_set_style_bg_color(dash_bars[i], bc, 0);
            }
        }

        /* Pulse mini abstract Sofle wings in top-right of WPM card */
        lv_color_t lc = (now < snap.sofle_half_until[0]) ? COL_CYAN
                        : (snap.batt_peer_valid[0] ? COL_BLUE : COL_BORDER);
        lv_color_t rc = (now < snap.sofle_half_until[1]) ? COL_GREEN
                        : (snap.batt_peer_valid[1] ? COL_BLUE : COL_BORDER);
        for (int i = 0; i < 3; i++) {
            set_bg_color_if_changed(dash_sofle_l[i], lc, 0);
            set_border_color_if_changed(dash_sofle_l[i], lc, 0);
            set_bg_color_if_changed(dash_sofle_r[i], rc, 0);
            set_border_color_if_changed(dash_sofle_r[i], rc, 0);
        }
    } else if (snap.page == SOFLE_DONGLE_PAGE_PET) {
        uint8_t kpage_l = 0, kpage_r = 0, egaze = 0, emood = 0;
        bool kauto = false, krand = false, pleft = false, egg_on = false;
        int16_t pxw = 0;
        sofle_dongle_get_kbd_oled_state(&kpage_l, &kpage_r, &kauto, &krand, &egaze, &emood, &pxw,
                                        &pleft, &egg_on);

        struct sofle_art_ctx actx = {0};
        actx.frame = snap.frame;
        actx.now_ms = now;
        actx.wpm = snap.wpm_curr;
        actx.wpm_peak = snap.wpm_peak;
        actx.key_count = total_keys;
        actx.caps_on = snap.caps_on;
        actx.left_hit = (now < snap.sofle_half_until[0]);
        actx.right_hit = (now < snap.sofle_half_until[1]);
        actx.last_half = snap.last_half;
        actx.bongo_paw = snap.bongo_paw;
        actx.bongo_tapping = (now < snap.bongo_tap_until_ms) || (snap.wpm_curr >= 10U);
        actx.theme_auto = snap.pet_theme_auto;
        actx.kbd_page = kpage_l;
        actx.kbd_page_r = kpage_r;
        actx.kbd_auto = kauto;
        actx.kbd_rand = krand;
        actx.easter_egg_active = egg_on;
        actx.eye_gaze = egaze;
        actx.eye_mood = emood;
        actx.pet_world_x = pxw;
        actx.pet_dir_left = pleft;
        actx.usb_powered = snap.usb_powered;
        populate_art_key_fx(&actx, &snap, now);

        char fl[4] = {0}, fr[4] = {0};
        uint32_t fcol_hex = 0x38BDF8U, bcol_hex = 0x303A4AU;
        sofle_art_render_theme(theme_now, &actx, fl, sizeof(fl), fr, sizeof(fr),
                               &fcol_hex, &bcol_hex);
        sofle_dongle_led_set_theme_hint(theme_now, fcol_hex, bcol_hex, true);
        set_border_color_if_changed(pet_stage_card, lv_color_hex(bcol_hex), 0);
        lv_obj_invalidate(pet_stage_img);

        /* Apply dynamic per-theme 3px progress bar styling (gradient, track tint, radius) */
        static uint8_t last_styled_theme = 255U;
        uint8_t tid = theme_now % SOFLE_ART_THEME_COUNT;
        if (tid != last_styled_theme) {
            last_styled_theme = tid;
            const struct theme_bar_style *st = &theme_bar_styles[tid];
            lv_color_t cs = lv_color_hex(st->col_start);
            lv_color_t ce = lv_color_hex(st->col_end);
            lv_color_t tr = lv_color_hex(st->track_bg);
            apply_bar_grad(pet_thm_bar, cs, ce, tr, (int32_t)st->radius);
            apply_bar_grad(pet_oled_bar, ce, COL_PURPLE, tr, (int32_t)st->radius);
            apply_bar_grad(pet_slp_bar, slp_col, slp_col, tr, (int32_t)st->radius);
        }

        set_bg_color_if_changed(pet_thm_dot, thm_dot_col, 0);
        set_bar_val_if_changed(pet_thm_bar, thm_pct);
        set_bg_color_if_changed(pet_oled_dot, oled_dot_col, 0);
        set_bar_val_if_changed(pet_oled_bar, oled_pct);
        set_bar_val_if_changed(pet_slp_bar, slp_pct);

        /* Reclaimed 2-Row Rich Telemetry Footer */
        char kstr[10], buf[40];
        format_compact_keys(total_keys, kstr, sizeof(kstr));
        snprintf(buf, sizeof(buf), "W%u PK%u K%s", (unsigned)snap.wpm_curr,
                 (unsigned)snap.wpm_peak, kstr);
        set_label_text_if_changed(pet_row1_l_lbl, buf);

        snprintf(buf, sizeof(buf), "%02u:%02u  %uF", (unsigned)up_hrs, (unsigned)up_mins,
                 (unsigned)fps);
        set_label_text_if_changed(pet_row1_r_lbl, buf);

        if (htel.rgb_ambient_on) {
            snprintf(buf, sizeof(buf), "KB %s %u%% %s", eff_s, (unsigned)htel.rgb_brightness,
                     pwr_tier);
        } else {
            snprintf(buf, sizeof(buf), "KB OFF %s", pwr_tier);
        }
        set_label_text_if_changed(pet_row2_l_lbl, buf);
        set_text_color_if_changed(pet_row2_l_lbl, htel.rgb_ambient_on ? COL_PURPLE : COL_MUTED, 0);

        if (ring_on) {
            snprintf(buf, sizeof(buf), "RG %s %u%%",
                     ring_mode_short[rmode % SOFLE_RING_MODE_COUNT], (unsigned)rbrt);
        } else {
            snprintf(buf, sizeof(buf), "RG %s", snap.usb_powered ? "0mA" : "1D");
        }
        set_label_text_if_changed(pet_row2_r_lbl, buf);
        set_text_color_if_changed(pet_row2_r_lbl, ring_on ? COL_CYAN : COL_MUTED, 0);
    } else if (snap.page == SOFLE_DONGLE_PAGE_STAT) {
        uint8_t kpage_l = 0, kpage_r = 0, egaze = 0, emood = 0;
        bool kauto = false, krand = false, pleft = false, egg_on = false;
        int16_t pxw = 0;
        sofle_dongle_get_kbd_oled_state(&kpage_l, &kpage_r, &kauto, &krand, &egaze, &emood, &pxw,
                                        &pleft, &egg_on);

        struct sofle_art_ctx actx = {0};
        actx.frame = snap.frame;
        actx.now_ms = now;
        actx.wpm = snap.wpm_curr;
        actx.caps_on = snap.caps_on;
        actx.last_half = snap.last_half;
        actx.kbd_page = kpage_l;
        actx.kbd_page_r = kpage_r;
        actx.kbd_auto = kauto;
        actx.kbd_rand = krand;
        actx.easter_egg_active = egg_on;
        actx.eye_gaze = egaze;
        actx.eye_mood = emood;
        actx.pet_world_x = pxw;
        actx.pet_dir_left = pleft;
        actx.usb_powered = snap.usb_powered;
        actx.ring_on = ring_on;
        actx.peer_valid[0] = half_conn[0] || snap.batt_peer_valid[0];
        actx.peer_valid[1] = half_conn[1] || snap.batt_peer_valid[1];
        for (int c = 0; c < 12; c++) {
            actx.col_hit[c] = (now < snap.sofle_col_until[c]);
            actx.col_row[c] = snap.sofle_col_row[c];
        }
        actx.thumb_hit[0] = (now < snap.sofle_thumb_until[0]);
        actx.thumb_hit[1] = (now < snap.sofle_thumb_until[1]);
        actx.enc_hit[0] = (now < snap.sofle_enc_until[0]);
        actx.enc_hit[1] = (now < snap.sofle_enc_until[1]);
        populate_art_key_fx(&actx, &snap, now);

        sofle_art_render_sofle_map(&actx);
        lv_obj_invalidate(sofle_map_img);

        /* Twin live RF link status LEDs: cyan=charging, green=online, muted=offline */
        lv_color_t l_led_col = half_usb[0] ? COL_CYAN : (half_conn[0] ? COL_GREEN : COL_BORDER);
        lv_color_t r_led_col = half_usb[1] ? COL_CYAN : (half_conn[1] ? COL_GREEN : COL_BORDER);
        set_bg_color_if_changed(stat_l_led, l_led_col, 0);
        set_bg_color_if_changed(stat_r_led, r_led_col, 0);

        char buf[52];
        if (half_usb[0]) {
            snprintf(buf, sizeof(buf), "L CHG");
            set_bar_val_if_changed(stat_l_bar,
                                   snap.batt_peer_valid[0] ? snap.batt_peer[0] : 100);
        } else if (snap.batt_peer_valid[0]) {
            snprintf(buf, sizeof(buf), "L %u%%", snap.batt_peer[0]);
            set_bar_val_if_changed(stat_l_bar, snap.batt_peer[0]);
        } else {
            snprintf(buf, sizeof(buf), "L --");
            set_bar_val_if_changed(stat_l_bar, 0);
        }
        set_label_text_if_changed(stat_l_lbl, buf);
        lv_color_t lc_bat =
            half_usb[0] ? COL_CYAN : batt_color(snap.batt_peer[0], snap.batt_peer_valid[0]);
        set_text_color_if_changed(stat_l_lbl, lc_bat, 0);
        set_bg_color_if_changed(stat_l_bar, lc_bat, LV_PART_INDICATOR);

        if (half_usb[1]) {
            snprintf(buf, sizeof(buf), "R CHG");
            set_bar_val_if_changed(stat_r_bar,
                                   snap.batt_peer_valid[1] ? snap.batt_peer[1] : 100);
        } else if (snap.batt_peer_valid[1]) {
            snprintf(buf, sizeof(buf), "R %u%%", snap.batt_peer[1]);
            set_bar_val_if_changed(stat_r_bar, snap.batt_peer[1]);
        } else {
            snprintf(buf, sizeof(buf), "R --");
            set_bar_val_if_changed(stat_r_bar, 0);
        }
        set_label_text_if_changed(stat_r_lbl, buf);
        lv_color_t rc_bat =
            half_usb[1] ? COL_CYAN : batt_color(snap.batt_peer[1], snap.batt_peer_valid[1]);
        set_text_color_if_changed(stat_r_lbl, rc_bat, 0);
        set_bg_color_if_changed(stat_r_bar, rc_bat, LV_PART_INDICATOR);

        snprintf(buf, sizeof(buf), "D %u%%", snap.batt_dongle);
        set_label_text_if_changed(stat_d_lbl, buf);
        set_bar_val_if_changed(stat_d_bar, snap.batt_dongle);
        set_bg_color_if_changed(stat_d_bar, batt_color(snap.batt_dongle, true), LV_PART_INDICATOR);

        snprintf(buf, sizeof(buf), "L%u %s", snap.layer_idx, snap.layer_name);
        set_label_text_if_changed(stat_layer_lbl, buf);

        if (htel.rgb_ambient_on) {
            snprintf(buf, sizeof(buf), "KB %s %u%% %s", eff_s,
                     (unsigned)htel.rgb_brightness, pwr_tier);
        } else {
            snprintf(buf, sizeof(buf), "KB OFF %s", pwr_tier);
        }
        set_label_text_if_changed(stat_rgb_lbl, buf);
        set_text_color_if_changed(stat_rgb_lbl, htel.rgb_ambient_on ? COL_PURPLE : COL_MUTED, 0);

        if (ring_on) {
            snprintf(buf, sizeof(buf), "RG %s %u%%",
                     ring_mode_short[rmode % SOFLE_RING_MODE_COUNT], (unsigned)rbrt);
        } else {
            snprintf(buf, sizeof(buf), "RG %s", snap.usb_powered ? "0mA" : "1D");
        }
        set_label_text_if_changed(stat_ring_lbl, buf);
        set_text_color_if_changed(stat_ring_lbl, ring_on ? COL_CYAN : COL_MUTED, 0);

        char kstr[10];
        format_compact_keys(total_keys, kstr, sizeof(kstr));
        snprintf(buf, sizeof(buf), "W%u PK%u K%s", (unsigned)snap.wpm_curr,
                 (unsigned)snap.wpm_peak, kstr);
        set_label_text_if_changed(stat_wpm_lbl, buf);

        snprintf(buf, sizeof(buf), "%02u:%02u  %uF", (unsigned)up_hrs, (unsigned)up_mins,
                 (unsigned)fps);
        set_label_text_if_changed(stat_up_lbl, buf);

        set_bg_color_if_changed(stat_oled_dot, oled_dot_col, 0);
        set_bar_val_if_changed(stat_oled_bar, oled_pct);
        set_bar_val_if_changed(stat_slp_bar, slp_pct);
    } else if (snap.page == SOFLE_DONGLE_PAGE_VIBE) {
        uint8_t cid = snap.companion % SOFLE_COMP_COUNT;
        lv_color_t comp_acc = lv_color_hex(sofle_dongle_companion_accent_hex(cid));
        lv_color_t comp_brd = lv_color_hex(sofle_dongle_companion_border_hex(cid));

        const char *st = snap.coding_mode ? "CODE" : "IDLE";
        lv_color_t vc = snap.coding_mode ? comp_acc : COL_CYAN;
        lv_color_t led_c = snap.coding_mode ? comp_acc : COL_MUTED;
        switch (vsnap.state) {
        case SOFLE_VIBE_VOICE:
            st = "MIC";
            vc = COL_CYAN;
            led_c = (((snap.frame / 2U) & 1U) == 0U) ? COL_CYAN : COL_BLUE;
            break;
        case SOFLE_VIBE_THINKING:
            st = "RUN";
            vc = comp_acc;
            led_c = (((snap.frame / 3U) & 1U) == 0U) ? comp_acc : comp_brd;
            break;
        case SOFLE_VIBE_WAITING:
            st = "WAIT";
            vc = COL_AMBER;
            led_c = (((snap.frame / 2U) % 3U) != 0U) ? COL_AMBER : COL_CARD_ALT;
            break;
        case SOFLE_VIBE_DONE:
            st = "DONE";
            vc = COL_GREEN;
            led_c = COL_GREEN;
            break;
        case SOFLE_VIBE_ERROR:
            st = "ERR";
            vc = COL_CORAL;
            led_c = ((snap.frame & 1U) == 0U) ? COL_CORAL : COL_TOPBAR;
            break;
        default:
            if (snap.coding_mode && (now < snap.bongo_tap_until_ms)) {
                led_c = comp_brd;
            }
            break;
        }

        /* Render 1:1 Native 124x116 Pixel-Art AI Companion Stage (Gemini/Codex/Claude/Grok/DeepSeek) */
        struct sofle_art_comp_ctx cctx = {
            .companion = cid,
            .vibe_state = vsnap.state,
            .frame = snap.frame,
            .now_ms = now,
            .wpm = snap.wpm_curr,
            .coding_mode = snap.coding_mode,
            .typing_hit = (now < snap.bongo_tap_until_ms),
            .caps_on = snap.caps_on,
        };
        sofle_art_render_companion(&cctx);
        lv_obj_invalidate(vibe_comp_img);

        set_border_color_if_changed(vibe_card, snap.coding_mode ? vc : COL_BORDER, 0);
        set_border_color_if_changed(vibe_comp_box, snap.coding_mode ? comp_brd : vc, 0);
        set_border_color_if_changed(vibe_agent_pill, comp_acc, 0);
        set_bg_color_if_changed(vibe_agent_pill, snap.coding_mode ? comp_acc : COL_CARD_ALT, 0);
        set_text_color_if_changed(vibe_agent_lbl, snap.coding_mode ? COL_BG : comp_acc, 0);
        set_label_text_if_changed(vibe_agent_lbl, sofle_dongle_companion_name(cid));

        set_bg_color_if_changed(vibe_mode_pill, snap.coding_mode ? comp_brd : COL_TOPBAR, 0);
        set_border_color_if_changed(vibe_mode_pill, snap.coding_mode ? comp_brd : COL_BORDER, 0);
        set_text_color_if_changed(vibe_mode_lbl, snap.coding_mode ? COL_BG : COL_MUTED, 0);
        set_label_text_if_changed(vibe_mode_lbl, snap.coding_mode ? "CODE" : "NORM");

        char qbuf[16];
        if (vsnap.run_count > 0U || vsnap.wait_count > 0U) {
            snprintf(qbuf, sizeof(qbuf), "R%uW%u", (unsigned)vsnap.run_count,
                     (unsigned)vsnap.wait_count);
            set_label_text_if_changed(vibe_queue_lbl, qbuf);
            set_text_color_if_changed(vibe_queue_lbl,
                                      (vsnap.wait_count > 0U) ? COL_AMBER : comp_brd, 0);
            set_obj_visible(vibe_queue_lbl, true);
        } else {
            set_obj_visible(vibe_queue_lbl, false);
        }

        char tbuf[12];
        if (vsnap.state == SOFLE_VIBE_THINKING || vsnap.elapsed_sec > 0U) {
            uint32_t el = vsnap.elapsed_sec;
            if (vsnap.state == SOFLE_VIBE_THINKING && vsnap.updated_ms > 0) {
                int64_t dt_s = (now - vsnap.updated_ms) / 1000;
                if (dt_s > 0 && dt_s < 3600) {
                    el += (uint32_t)dt_s;
                }
            }
            snprintf(tbuf, sizeof(tbuf), "%02u:%02u", (unsigned)(el / 60U), (unsigned)(el % 60U));
        } else {
            snprintf(tbuf, sizeof(tbuf), "%uW", (unsigned)snap.wpm_curr);
        }
        set_label_text_if_changed(vibe_timer_lbl, tbuf);

        set_bg_color_if_changed(vibe_state_led, led_c, 0);
        set_label_text_if_changed(vibe_state_lbl, st);
        set_text_color_if_changed(vibe_state_lbl, vc, 0);

        /* 5 Visual Companion Color-Pip Dots (active companion expands into a bright glowing pill!) */
        static uint8_t last_pip_cid = 255U;
        if (last_pip_cid != cid) {
            last_pip_cid = cid;
            int32_t px = 136;
            for (int i = 0; i < SOFLE_COMP_COUNT; i++) {
                bool act = ((uint8_t)i == cid);
                int32_t pw = act ? 18 : 7;
                lv_obj_set_pos(vibe_comp_pip[i], px, 56);
                lv_obj_set_size(vibe_comp_pip[i], pw, 7);
                lv_obj_set_style_bg_opa(vibe_comp_pip[i], act ? LV_OPA_COVER : LV_OPA_40, 0);
                lv_obj_set_style_border_width(vibe_comp_pip[i], act ? 1 : 0, 0);
                px += pw + 4;
            }
        }

        /* 2 Compact Link / Font Status LED Pills */
        struct sofle_ext_font_info fi = {0};
#if IS_ENABLED(CONFIG_SOFLE_DONGLE_EXT_FONT)
        sofle_ext_font_get_info(&fi);
#endif
        const char *lmode = vsnap.usb_link ? "USB" : (vsnap.ble_link ? "BLE" : "LOC");
        lv_color_t lcol = vsnap.usb_link ? COL_CYAN : (vsnap.ble_link ? COL_BLUE : COL_MUTED);
        lv_color_t lbdr = (vsnap.usb_link || vsnap.ble_link) ? lcol : COL_BORDER;
        set_label_text_if_changed(vibe_link_lbl, lmode);
        set_text_color_if_changed(vibe_link_lbl, lcol, 0);
        set_border_color_if_changed(vibe_link_pill, lbdr, 0);

        set_border_color_if_changed(vibe_cjk_pill, fi.font_valid ? COL_GREEN : COL_BORDER, 0);
        set_text_color_if_changed(vibe_cjk_lbl, fi.font_valid ? COL_GREEN : COL_BORDER, 0);
        set_bg_color_if_changed(vibe_cjk_pill, fi.font_valid ? COL_CARD_ALT : COL_BG, 0);

        /* Host-Managed UTF-8 Title/Detail vs Local 12-Bar Visual Equalizer + Action Badge */
        bool show_host_txt = vsnap.host_managed && (vsnap.title[0] != '\0' || vsnap.detail[0] != '\0');
        set_obj_visible(vibe_title_lbl, show_host_txt);
        set_obj_visible(vibe_detail_lbl, show_host_txt);
        if (show_host_txt) {
            set_label_text_if_changed(vibe_title_lbl, vsnap.title);
            set_label_text_if_changed(vibe_detail_lbl, vsnap.detail);
            for (int i = 0; i < VIBE_EQ_BARS; i++) {
                set_obj_visible(vibe_eq_bars[i], false);
            }
            set_obj_visible(vibe_act_pill, false);
        } else {
            static const uint8_t eq_wave[16] = {
                5, 8, 12, 15, 16, 15, 12, 8, 5, 3, 2, 1, 2, 3, 4, 5,
            };
            bool tap_hit = (now < snap.bongo_tap_until_ms);
            int32_t energy = 4 + ((int32_t)snap.wpm_curr * 24) / 90 + (tap_hit ? 8 : 0) +
                             ((vsnap.state == SOFLE_VIBE_VOICE) ? 14 : 0) +
                             (snap.coding_mode ? 3 : 0);
            if (energy > 34) {
                energy = 34;
            }
            static uint8_t last_vibe_eq_h[VIBE_EQ_BARS];
            for (int i = 0; i < VIBE_EQ_BARS; i++) {
                set_obj_visible(vibe_eq_bars[i], true);
                uint8_t widx = (uint8_t)((snap.frame + (uint32_t)i * 2U +
                                          (uint32_t)(snap.bongo_paw * 3U)) &
                                         15U);
                int32_t dist_mid = (i < 6) ? (5 - i) : (i - 6);
                int32_t env = 12 - dist_mid; /* Gentle center-peaked equalizer silhouette */
                int32_t bh = 3 + ((energy * (int32_t)eq_wave[widx] * env) / (16 * 12));
                if (bh < 3) bh = 3;
                if (bh > 34) bh = 34;
                if (last_vibe_eq_h[i] != (uint8_t)bh) {
                    last_vibe_eq_h[i] = (uint8_t)bh;
                    lv_obj_set_size(vibe_eq_bars[i], 10, bh);
                    lv_obj_set_pos(vibe_eq_bars[i], 136 + i * 14, 107 - bh);
                }
                lv_color_t bcol = (vsnap.state == SOFLE_VIBE_VOICE)
                                      ? ((bh >= 20) ? COL_TEXT : COL_CYAN)
                                      : ((bh >= 18) ? comp_brd : comp_acc);
                set_bg_color_if_changed(vibe_eq_bars[i], bcol, 0);
            }

            bool show_act = (now < snap.last_action_until_ms && snap.last_action[0] != '\0');
            set_obj_visible(vibe_act_pill, show_act);
            if (show_act) {
                char abuf[8];
                format_action_badge(snap.last_action, abuf, sizeof(abuf));
                set_label_text_if_changed(vibe_act_lbl, abuf);
                set_border_color_if_changed(vibe_act_pill, comp_brd, 0);
                set_text_color_if_changed(vibe_act_lbl, comp_brd, 0);
            }
        }

        int32_t pval = 0;
        if (vsnap.progress >= 0) {
            pval = vsnap.progress;
        } else if (vsnap.state == SOFLE_VIBE_THINKING) {
            pval = (int32_t)(((snap.frame * 6U) % 85U) + 15U);
        } else if (vsnap.state == SOFLE_VIBE_DONE) {
            pval = 100;
        } else if (vsnap.state == SOFLE_VIBE_WAITING || vsnap.state == SOFLE_VIBE_ERROR) {
            pval = (((snap.frame / 3U) % 2U) == 0U) ? 100 : 25;
        } else {
            pval = MIN(100, (int32_t)snap.wpm_curr);
        }
        set_bar_val_if_changed(vibe_prog_bar, pval);
        {
            static uint16_t last_vibe_grad_key = 0xFFFFU;
            uint16_t gkey = (uint16_t)(((uint16_t)cid << 8) | (uint16_t)vsnap.state |
                                       (snap.coding_mode ? 0x80U : 0U));
            if (gkey != last_vibe_grad_key) {
                last_vibe_grad_key = gkey;
                lv_color_t g_start =
                    (vsnap.state == SOFLE_VIBE_IDLE || vsnap.state == SOFLE_VIBE_THINKING)
                        ? comp_acc
                        : vc;
                lv_color_t g_end =
                    (vsnap.state == SOFLE_VIBE_IDLE || vsnap.state == SOFLE_VIBE_THINKING)
                        ? comp_brd
                        : vc;
                lv_obj_set_style_bg_color(vibe_prog_bar, g_start, LV_PART_INDICATOR);
                lv_obj_set_style_bg_grad_color(vibe_prog_bar, g_end, LV_PART_INDICATOR);
            }
        }

        /* Proportional Physical Dongle Key & 2x2 Chord Deck: live ZMK Studio bindings pos 60..67 */
        zmk_keymap_layer_id_t deck_lyr = snap.coding_mode ? 4U : 0U;
        set_border_color_if_changed(vibe_deck_card, snap.coding_mode ? comp_acc : COL_BORDER, 0);

        for (int i = 0; i < 4; i++) {
            char ktxt[24], ctxt[24];
            format_dongle_slot_label(deck_lyr, (uint16_t)(60 + i), NULL, ktxt, sizeof(ktxt));
            format_dongle_slot_label(deck_lyr, (uint16_t)(64 + i), NULL, ctxt, sizeof(ctxt));

            bool k_hit = (now < snap.key_hit_until_ms[i]);
            bool c_hit = (now < snap.combo_hit_until_ms[i]);
            lv_color_t k_bg = k_hit ? comp_acc : (snap.coding_mode ? COL_CARD : COL_TOPBAR);
            lv_color_t k_bd = k_hit ? comp_brd : (snap.coding_mode ? comp_acc : COL_BORDER);
            lv_color_t k_fg = k_hit ? COL_BG : (snap.coding_mode ? COL_TEXT : COL_MUTED);
            set_bg_color_if_changed(vibe_key_pill[i], k_bg, 0);
            set_border_color_if_changed(vibe_key_pill[i], k_bd, 0);

            if (i == 0) {
                /* Tall Choc K1 keycap: subtle inner bevel + stacked 2-line tap / hold label */
                char top_s[10], bot_s[10];
                split_slash_pair(ktxt, top_s, sizeof(top_s), bot_s, sizeof(bot_s));
                set_label_text_if_changed(vibe_key_lbl[0], top_s);
                set_label_text_if_changed(vibe_k1_sub_lbl, bot_s);
                set_bg_color_if_changed(vibe_k1_bevel,
                                        k_hit ? comp_acc
                                              : (snap.coding_mode ? COL_CARD_ALT : COL_CARD),
                                        0);
                set_border_color_if_changed(vibe_k1_bevel,
                                            k_hit ? COL_BG
                                                  : (snap.coding_mode ? comp_brd : COL_BORDER),
                                            0);
                set_text_color_if_changed(vibe_key_lbl[0], k_fg, 0);
                set_text_color_if_changed(vibe_k1_sub_lbl,
                                          k_hit ? COL_BG
                                                : (snap.coding_mode ? comp_brd : COL_MUTED),
                                          0);
            } else {
                set_label_text_if_changed(vibe_key_lbl[i], ktxt);
                set_text_color_if_changed(vibe_key_lbl[i], k_fg, 0);
            }

            /* Right 2x2 chord tiles keep COL_TOPBAR bg so 14x12 RGB565 silhouette blends seamlessly */
            set_label_text_if_changed(vibe_combo_lbl[i], ctxt);
            lv_color_t c_bd = c_hit ? COL_AMBER : (snap.coding_mode ? comp_brd : COL_BORDER);
            lv_color_t c_fg = c_hit ? COL_AMBER : (snap.coding_mode ? comp_brd : COL_MUTED);
            set_bg_color_if_changed(vibe_combo_pill[i], COL_TOPBAR, 0);
            set_border_color_if_changed(vibe_combo_pill[i], c_bd, 0);
            int32_t want_bw = c_hit ? 2 : 1;
            if (lv_obj_get_style_border_width(vibe_combo_pill[i], 0) != want_bw) {
                lv_obj_set_style_border_width(vibe_combo_pill[i], want_bw, 0);
            }
            set_text_color_if_changed(vibe_combo_lbl[i], c_fg, 0);
        }
    }

    /* Final 220ms Boot/Egg Scanline Reveal / 230ms Wake CRT Visor Iris Reveal over live UI */
    if (boot_wipe || egg_wipe) {
        int64_t wel = boot_wipe ? (splash_elapsed - (DONGLE_BOOT_SPLASH_MS - DONGLE_BOOT_WIPE_MS))
                                : (egg_elapsed - (egg_total - DONGLE_EGG_WIPE_MS));
        int64_t wtot = boot_wipe ? DONGLE_BOOT_WIPE_MS : DONGLE_EGG_WIPE_MS;
        int32_t y_scan = (int32_t)((wel * (int64_t)SCREEN_H) / wtot);
        if (y_scan < 0) y_scan = 0;
        if (y_scan < SCREEN_H) {
            set_obj_visible(splash_iris_top, false);
            lv_obj_set_pos(splash_iris_bot, 0, y_scan);
            lv_obj_set_size(splash_iris_bot, SCREEN_W, SCREEN_H - y_scan);
            set_obj_visible(splash_iris_bot, true);
        } else {
            set_obj_visible(splash_iris_top, false);
            set_obj_visible(splash_iris_bot, false);
        }
        set_obj_visible(toast_box, false);
    } else if (wake_wipe) {
        int64_t wel = splash_elapsed - (DONGLE_WAKE_SPLASH_MS - DONGLE_WAKE_WIPE_MS);
        int32_t half = (int32_t)((wel * (int64_t)(SCREEN_H / 2)) / DONGLE_WAKE_WIPE_MS);
        int32_t top_h = (SCREEN_H / 2) - half;
        if (top_h > 0) {
            lv_obj_set_pos(splash_iris_top, 0, 0);
            lv_obj_set_size(splash_iris_top, SCREEN_W, top_h);
            set_obj_visible(splash_iris_top, true);
            lv_obj_set_pos(splash_iris_bot, 0, (SCREEN_H / 2) + half);
            lv_obj_set_size(splash_iris_bot, SCREEN_W, top_h);
            set_obj_visible(splash_iris_bot, true);
        } else {
            set_obj_visible(splash_iris_top, false);
            set_obj_visible(splash_iris_bot, false);
        }
        set_obj_visible(toast_box, false);
    } else {
        set_obj_visible(splash_iris_top, false);
        set_obj_visible(splash_iris_bot, false);
        /* Slim Top Menu Bar Toast Overlay */
        if (now < snap.toast_until_ms) {
            lv_color_t tac =
                (strncmp(snap.toast_l1, "CODE", 4) == 0 || strcmp(snap.toast_l1, "AI") == 0)
                    ? lv_color_hex(sofle_dongle_companion_accent_hex(snap.companion))
                    : toast_accent_color(snap.toast_l1);
            set_border_color_if_changed(toast_box, tac, 0);
            set_bg_color_if_changed(toast_pill, tac, 0);
            set_border_color_if_changed(toast_pill, tac, 0);
            set_label_text_if_changed(toast_lbl1, snap.toast_l1[0] ? snap.toast_l1 : "INFO");
            const lv_font_t *tf =
                str_has_non_ascii(snap.toast_l2) ? vibe_utf8_font() : &lv_font_montserrat_16;
            if (lv_obj_get_style_text_font(toast_lbl2, 0) != tf) {
                lv_obj_set_style_text_font(toast_lbl2, tf, 0);
            }
            set_label_text_if_changed(toast_lbl2, snap.toast_l2);
            set_obj_visible(toast_box, true);
        } else {
            set_obj_visible(toast_box, false);
        }
    }
}

static void dongle_notify_toast_ms(const char *line1, const char *line2, int64_t duration_ms) {
    int64_t now = k_uptime_get();
    k_mutex_lock(&dui_lock, K_FOREVER);
    snprintf(dui.toast_l1, sizeof(dui.toast_l1), "%s", line1 ? line1 : "");
    snprintf(dui.toast_l2, sizeof(dui.toast_l2), "%s", line2 ? line2 : "");
    dui.toast_until_ms = now + duration_ms;
    dui.last_activity_ms = now;
    reschedule_timer_locked(now);
    bool ready = screen_ready;
    k_mutex_unlock(&dui_lock);
    if (ready) {
        k_work_submit_to_queue(zmk_display_work_q(), &dongle_ui_work);
    }
}

void sofle_oled_notify_toast(const char *line1, const char *line2) {
    dongle_notify_toast_ms(line1, line2, TOAST_MS);
}

void sofle_oled_notify_system(const char *line1, const char *line2) {
    dongle_notify_toast_ms(line1, line2, TOAST_SYS_MS);
}

uint8_t sofle_oled_get_page(void) {
    k_mutex_lock(&dui_lock, K_FOREVER);
    uint8_t p = dui.page;
    k_mutex_unlock(&dui_lock);
    return p;
}

void sofle_oled_set_page(uint8_t page) {
    k_mutex_lock(&dui_lock, K_FOREVER);
    dui.page = page % SOFLE_DONGLE_PAGE_COUNT;
    dui.auto_switched_vibe = false;
    dui.splash_kind = DONGLE_SPLASH_NONE;
    dui.splash_until_ms = 0;
    dui.egg_kind = SOFLE_EGG_NONE;
    dui.egg_until_ms = 0;
    dui.last_activity_ms = k_uptime_get();
    reschedule_timer_locked(dui.last_activity_ms);
    bool ready = screen_ready;
    k_mutex_unlock(&dui_lock);
    dscr_queue_save();
    if (ready) {
        k_work_submit_to_queue(zmk_display_work_q(), &dongle_ui_work);
    }
}

void sofle_dongle_screen_next_page(int8_t delta) {
    static const char *const page_names[SOFLE_DONGLE_PAGE_COUNT] = {
        "1/4 DASH", "2/4 ART", "3/4 MAP", "4/4 CODE",
    };
    k_mutex_lock(&dui_lock, K_FOREVER);
    int next = ((int)dui.page + delta) % SOFLE_DONGLE_PAGE_COUNT;
    if (next < 0) {
        next += SOFLE_DONGLE_PAGE_COUNT;
    }
    dui.page = (uint8_t)next;
    dui.auto_switched_vibe = false;
    dui.splash_kind = DONGLE_SPLASH_NONE;
    dui.splash_until_ms = 0;
    dui.egg_kind = SOFLE_EGG_NONE;
    dui.egg_until_ms = 0;
    dui.last_activity_ms = k_uptime_get();
    reschedule_timer_locked(dui.last_activity_ms);
    uint8_t p = dui.page;
    k_mutex_unlock(&dui_lock);
    dscr_queue_save();
    sofle_oled_notify_toast("PAGE", page_names[p]);
}

static void sofle_dongle_screen_step_theme(int8_t delta, bool jump_to_pet) {
    int64_t now = k_uptime_get();
    k_mutex_lock(&dui_lock, K_FOREVER);
    int next = ((int)dui.pet_theme + (int)delta) % (int)SOFLE_ART_THEME_COUNT;
    if (next < 0) {
        next += (int)SOFLE_ART_THEME_COUNT;
    }
    dui.pet_theme = (uint8_t)next;
    dui.pet_rand_bag &= ~(1UL << dui.pet_theme);
    if (jump_to_pet) {
        dui.page = SOFLE_DONGLE_PAGE_PET;
        dui.auto_switched_vibe = false;
    }
    dui.splash_kind = DONGLE_SPLASH_NONE;
    dui.splash_until_ms = 0;
    dui.egg_kind = SOFLE_EGG_NONE;
    dui.egg_until_ms = 0;
    dui.pet_theme_last_ms = now;
    dui.last_activity_ms = now;
    reschedule_timer_locked(now);
    uint8_t t = dui.pet_theme;
    bool is_auto = dui.pet_theme_auto;
    bool is_rand = dui.pet_theme_random;
    k_mutex_unlock(&dui_lock);
    dscr_queue_save();

    char msg[16];
    snprintf(msg, sizeof(msg), "%02u/%u", (unsigned)(t + 1U), (unsigned)SOFLE_ART_THEME_COUNT);
    sofle_oled_notify_toast(is_auto ? (is_rand ? "RND" : "SEQ") : "LCK", msg);
}

void sofle_dongle_screen_next_theme(void) {
    sofle_dongle_screen_step_theme(1, true);
}

void sofle_dongle_screen_prev_theme(void) {
    sofle_dongle_screen_step_theme(-1, true);
}

void sofle_dongle_screen_set_theme(int8_t theme, bool auto_cycle) {
    int64_t now = k_uptime_get();
    k_mutex_lock(&dui_lock, K_FOREVER);
    dui.pet_theme_auto = auto_cycle;
    if (theme >= 0 && theme < SOFLE_ART_THEME_COUNT) {
        dui.pet_theme = (uint8_t)theme;
        dui.pet_rand_bag &= ~(1UL << dui.pet_theme);
    }
    dui.splash_kind = DONGLE_SPLASH_NONE;
    dui.splash_until_ms = 0;
    dui.egg_kind = SOFLE_EGG_NONE;
    dui.egg_until_ms = 0;
    dui.pet_theme_last_ms = now;
    dui.last_activity_ms = now;
    reschedule_timer_locked(now);
    uint8_t t = dui.pet_theme;
    bool is_rand = dui.pet_theme_random;
    k_mutex_unlock(&dui_lock);
    dscr_queue_save();

    char msg[16];
    snprintf(msg, sizeof(msg), "%02u/%u", (unsigned)(t + 1U), (unsigned)SOFLE_ART_THEME_COUNT);
    sofle_oled_notify_toast(auto_cycle ? (is_rand ? "RND" : "SEQ") : "LCK", msg);
}

void sofle_dongle_screen_set_theme_mode(bool auto_cycle, bool auto_random) {
    int64_t now = k_uptime_get();
    k_mutex_lock(&dui_lock, K_FOREVER);
    dui.pet_theme_auto = auto_cycle;
    dui.pet_theme_random = auto_random;
    if (auto_cycle && auto_random) {
        dui.pet_rand_bag = DONGLE_THEME_BAG_ALL & ~(1UL << dui.pet_theme);
    }
    dui.pet_theme_last_ms = now;
    dui.last_activity_ms = now;
    reschedule_timer_locked(now);
    k_mutex_unlock(&dui_lock);
    dscr_queue_save();

    sofle_oled_notify_toast("THM", auto_cycle ? (auto_random ? "RND" : "SEQ") : "LCK");
}

void sofle_dongle_screen_cycle_theme_mode(void) {
    bool next_auto = true;
    bool next_rand = true;
    k_mutex_lock(&dui_lock, K_FOREVER);
    if (dui.pet_theme_auto && dui.pet_theme_random) {
        next_auto = true;
        next_rand = false;
    } else if (dui.pet_theme_auto && !dui.pet_theme_random) {
        next_auto = false;
        next_rand = false;
    } else {
        next_auto = true;
        next_rand = true;
    }
    k_mutex_unlock(&dui_lock);
    sofle_dongle_screen_set_theme_mode(next_auto, next_rand);
}

void sofle_dongle_screen_on_vibe_update(enum sofle_vibe_state prev, enum sofle_vibe_state next,
                                        bool from_host) {
    int64_t now = k_uptime_get();
    k_mutex_lock(&dui_lock, K_FOREVER);
    if (from_host && (next == SOFLE_VIBE_WAITING || next == SOFLE_VIBE_ERROR)) {
        if (dui.page != SOFLE_DONGLE_PAGE_VIBE) {
            dui.auto_return_page = dui.page;
            dui.auto_switched_vibe = true;
            dui.page = SOFLE_DONGLE_PAGE_VIBE;
        }
        dui.splash_kind = DONGLE_SPLASH_NONE;
        dui.splash_until_ms = 0;
        dui.egg_kind = SOFLE_EGG_NONE;
        dui.egg_until_ms = 0;
        dui.awake = true;
        dui.last_activity_ms = now;
    } else if (next == SOFLE_VIBE_IDLE && dui.auto_switched_vibe &&
               prev != SOFLE_VIBE_IDLE) {
        dui.page = dui.auto_return_page % SOFLE_DONGLE_PAGE_COUNT;
        dui.auto_switched_vibe = false;
    }
    reschedule_timer_locked(now);
    bool ready = screen_ready;
    k_mutex_unlock(&dui_lock);
    if (ready) {
        k_work_submit_to_queue(zmk_display_work_q(), &dongle_ui_work);
    }
}

void sofle_dongle_screen_on_milestone(uint8_t kind, int64_t start_ms, int64_t until_ms,
                                      uint32_t key_count, bool is_auto_milestone) {
    if (kind < SOFLE_EGG_FIREWORKS || kind > SOFLE_EGG_COUNT) {
        return;
    }
    int64_t now = k_uptime_get();
    k_mutex_lock(&dui_lock, K_FOREVER);
    dui.egg_kind = kind;
    dui.egg_start_ms = start_ms;
    dui.egg_until_ms = until_ms;
    dui.egg_keys = key_count;
    dui.egg_is_auto = is_auto_milestone;
    dui.awake = true;
    dui.last_activity_ms = now;
    reschedule_timer_locked(now);
    bool ready = screen_ready;
    k_mutex_unlock(&dui_lock);

    if (ready) {
        k_work_submit_to_queue(zmk_display_work_q(), &dongle_ui_work);
    }
}

void sofle_dongle_screen_cancel_milestone(void) {
    int64_t now = k_uptime_get();
    k_mutex_lock(&dui_lock, K_FOREVER);
    bool was_active = (dui.egg_kind != SOFLE_EGG_NONE);
    dui.egg_kind = SOFLE_EGG_NONE;
    dui.egg_until_ms = 0;
    reschedule_timer_locked(now);
    bool ready = screen_ready;
    k_mutex_unlock(&dui_lock);

    if (was_active && ready) {
        k_work_submit_to_queue(zmk_display_work_q(), &dongle_ui_work);
    }
}

uint8_t sofle_dongle_screen_get_companion(void) {
    k_mutex_lock(&dui_lock, K_FOREVER);
    uint8_t c = dui.companion % SOFLE_COMP_COUNT;
    k_mutex_unlock(&dui_lock);
    return c;
}

bool sofle_dongle_screen_is_coding_mode(void) {
    k_mutex_lock(&dui_lock, K_FOREVER);
    bool on = dui.coding_mode;
    k_mutex_unlock(&dui_lock);
    return on;
}

void sofle_dongle_screen_set_companion(uint8_t comp, bool notify) {
    int64_t now = k_uptime_get();
    uint8_t c = comp % SOFLE_COMP_COUNT;
    k_mutex_lock(&dui_lock, K_FOREVER);
    bool changed = (dui.companion != c);
    dui.companion = c;
    bool cmode = dui.coding_mode;
    if (notify) {
        dui.page = SOFLE_DONGLE_PAGE_VIBE;
        dui.splash_kind = DONGLE_SPLASH_NONE;
        dui.splash_until_ms = 0;
        dui.egg_kind = SOFLE_EGG_NONE;
        dui.egg_until_ms = 0;
        snprintf(dui.last_action, sizeof(dui.last_action), "%s", companion_short[c]);
        dui.last_action_until_ms = now + 2000LL;
    }
    dui.last_activity_ms = now;
    reschedule_timer_locked(now);
    bool ready = screen_ready;
    k_mutex_unlock(&dui_lock);

    if (changed || notify) {
        dscr_queue_save();
    }

    if (cmode) {
        sofle_dongle_led_set_coding_hint(true, c, sofle_dongle_companion_accent_hex(c),
                                         sofle_dongle_companion_border_hex(c));
        if (notify || changed) {
            sofle_dongle_led_wake_sweep((uint8_t)(3U + c), 480U);
        }
    }
    if (notify) {
        sofle_oled_notify_toast("AI", companion_short[c]);
    } else if (ready && changed) {
        k_work_submit_to_queue(zmk_display_work_q(), &dongle_ui_work);
    }
}

uint8_t sofle_dongle_screen_step_companion(int8_t delta) {
    k_mutex_lock(&dui_lock, K_FOREVER);
    int next = ((int)dui.companion + (int)delta) % (int)SOFLE_COMP_COUNT;
    if (next < 0) {
        next += (int)SOFLE_COMP_COUNT;
    }
    k_mutex_unlock(&dui_lock);
    sofle_dongle_screen_set_companion((uint8_t)next, true);
    return (uint8_t)next;
}

void sofle_dongle_screen_force_sleep(void) {
    int64_t now = k_uptime_get();
    k_mutex_lock(&dui_lock, K_FOREVER);
    dui.awake = false;
    dui.splash_kind = DONGLE_SPLASH_NONE;
    dui.splash_until_ms = 0;
    dui.egg_kind = SOFLE_EGG_NONE;
    dui.egg_until_ms = 0;
    dui.toast_until_ms = 0;
    reschedule_timer_locked(now);
    bool ready = screen_ready;
    k_mutex_unlock(&dui_lock);
    if (ready) {
        k_work_submit_to_queue(zmk_display_work_q(), &dongle_ui_work);
    }
}

void sofle_dongle_screen_note_combo_hit(uint8_t combo_idx) {
    if (combo_idx >= 4U) {
        return;
    }
    int64_t now = k_uptime_get();
    k_mutex_lock(&dui_lock, K_FOREVER);
    dui.combo_hit_until_ms[combo_idx] = now + 340LL;
    dui.last_activity_ms = now;
    reschedule_timer_locked(now);
    bool ready = screen_ready;
    k_mutex_unlock(&dui_lock);
    if (ready) {
        k_work_submit_to_queue(zmk_display_work_q(), &dongle_ui_work);
    }
}

void sofle_dongle_screen_note_action(const char *label) {
    if (!label || !label[0]) {
        return;
    }
    int64_t now = k_uptime_get();
    k_mutex_lock(&dui_lock, K_FOREVER);
    snprintf(dui.last_action, sizeof(dui.last_action), "%s", label);
    dui.last_action_until_ms = now + 2600LL;
    dui.last_activity_ms = now;
    bool ready = screen_ready;
    k_mutex_unlock(&dui_lock);
    if (ready) {
        k_work_submit_to_queue(zmk_display_work_q(), &dongle_ui_work);
    }
}

static int dui_event_listener(const zmk_event_t *eh) {
    int64_t now = k_uptime_get();
    k_mutex_lock(&dui_lock, K_FOREVER);

    const struct zmk_position_state_changed *pos = as_zmk_position_state_changed(eh);
    if (pos) {
        if (pos->state) {
            dui.key_count++;
            dui.bongo_paw ^= 1U;
            dui.bongo_tap_until_ms = now + 260;

            /* Map Sofle 60-key matrix position -> live 4-row split-keyboard keycap zone */
            uint32_t p = pos->position;
            if (p <= 35U) {
                uint32_t row = p / 12U;
                uint32_t col = p % 12U;
                dui.sofle_col_until[col] = now + 260;
                dui.sofle_col_row[col] = (uint8_t)row;
                dui.last_half = (col < 6U) ? 0U : 1U;
                dui.sofle_half_until[dui.last_half] = now + 260;
            } else if (p <= 41U) {
                uint32_t col = p - 36U;
                dui.sofle_col_until[col] = now + 260;
                dui.sofle_col_row[col] = 3U;
                dui.last_half = 0U;
                dui.sofle_half_until[0] = now + 260;
            } else if (p == 42U) {
                dui.sofle_enc_until[0] = now + 320;
                dui.last_half = 0U;
                dui.sofle_half_until[0] = now + 260;
            } else if (p == 43U) {
                dui.sofle_enc_until[1] = now + 320;
                dui.last_half = 1U;
                dui.sofle_half_until[1] = now + 260;
            } else if (p <= 49U) {
                uint32_t col = 6U + (p - 44U);
                dui.sofle_col_until[col] = now + 260;
                dui.sofle_col_row[col] = 3U;
                dui.last_half = 1U;
                dui.sofle_half_until[1] = now + 260;
            } else if (p <= 54U) {
                dui.sofle_thumb_until[0] = now + 260;
                dui.last_half = 0U;
                dui.sofle_half_until[0] = now + 260;
            } else if (p <= 59U) {
                dui.sofle_thumb_until[1] = now + 260;
                dui.last_half = 1U;
                dui.sofle_half_until[1] = now + 260;
            } else if (p <= 63U) {
                dui.key_hit_until_ms[p - 60U] = now + 340LL;
            }

            dui.last_activity_ms = now;
            bool trigger_wake_led = false;
            uint8_t wake_style_led = 0U;
            if (!dui.awake) {
                /* Keypress woke Dongle from shallow sleep: alternate Apple hello. / 你好 wake */
                dui.awake = true;
                dui.wake_count++;
                wake_style_led = dui.wake_count & 1U;
                trigger_wake_led = true;
                dui.pet_theme_last_ms = now;
                dui.splash_kind = DONGLE_SPLASH_WAKE;
                dui.splash_start_ms = now;
                dui.splash_until_ms = now + DONGLE_WAKE_SPLASH_MS;
            }
            reschedule_timer_locked(now);
            k_mutex_unlock(&dui_lock);
            if (trigger_wake_led) {
                sofle_dongle_led_wake_sweep(wake_style_led, DONGLE_WAKE_SPLASH_MS);
            }
            return 0;
        }
        k_mutex_unlock(&dui_lock);
        return 0;
    }

    const struct zmk_activity_state_changed *act = as_zmk_activity_state_changed(eh);
    if (act) {
        bool was_awake = dui.awake;
        bool trigger_wake_led = false;
        uint8_t wake_style_led = 0U;
        dui.awake = (act->state == ZMK_ACTIVITY_ACTIVE);
        if (dui.awake) {
            dui.last_activity_ms = now;
            if (!was_awake) {
                dui.wake_count++;
                wake_style_led = dui.wake_count & 1U;
                trigger_wake_led = true;
                dui.pet_theme_last_ms = now;
                dui.splash_kind = DONGLE_SPLASH_WAKE;
                dui.splash_start_ms = now;
                dui.splash_until_ms = now + DONGLE_WAKE_SPLASH_MS;
            }
        } else {
            dui.mod_raw_mask = 0U;
            dui.implicit_mods_mask = 0U;
            dui.implicit_mods_until_ms = 0;
            dui.key_fx = SOFLE_ART_FX_NONE;
            dui.key_fx_until_ms = 0;
            dui.splash_kind = DONGLE_SPLASH_NONE;
            dui.splash_until_ms = 0;
            dui.egg_kind = SOFLE_EGG_NONE;
            dui.egg_until_ms = 0;
        }
        reschedule_timer_locked(now);
        k_mutex_unlock(&dui_lock);
        if (trigger_wake_led) {
            sofle_dongle_led_wake_sweep(wake_style_led, DONGLE_WAKE_SPLASH_MS);
        }
        return 0;
    }

    const struct zmk_keycode_state_changed *kc = as_zmk_keycode_state_changed(eh);
    if (kc) {
        if (kc->usage_page == HID_USAGE_KEY &&
            kc->keycode >= HID_USAGE_KEY_KEYBOARD_LEFTCONTROL &&
            kc->keycode <= HID_USAGE_KEY_KEYBOARD_RIGHT_GUI) {
            uint8_t mod_bit =
                (uint8_t)(1U << (kc->keycode - HID_USAGE_KEY_KEYBOARD_LEFTCONTROL));
            if (kc->state) {
                dui.mod_raw_mask |= (uint8_t)(mod_bit | kc->explicit_modifiers);
                dui.last_activity_ms = now;
                reschedule_timer_locked(now);
            } else {
                dui.mod_raw_mask &= (uint8_t)~(mod_bit | kc->explicit_modifiers);
            }
        } else if (kc->explicit_modifiers != 0U) {
            if (kc->state) {
                dui.mod_raw_mask |= kc->explicit_modifiers;
                dui.last_activity_ms = now;
                reschedule_timer_locked(now);
            } else {
                dui.mod_raw_mask &= (uint8_t)~kc->explicit_modifiers;
            }
        }

        if (kc->state && kc->implicit_modifiers != 0U) {
            if (now >= dui.implicit_mods_until_ms) {
                dui.implicit_mods_mask = kc->implicit_modifiers;
            } else {
                dui.implicit_mods_mask |= kc->implicit_modifiers;
            }
            dui.implicit_mods_until_ms = now + 320LL;
            dui.last_activity_ms = now;
            reschedule_timer_locked(now);
        }

        if (kc->state && kc->usage_page == HID_USAGE_KEY) {
            uint8_t fx = SOFLE_ART_FX_NONE;
            switch (kc->keycode) {
            case HID_USAGE_KEY_KEYBOARD_SPACEBAR:
                fx = SOFLE_ART_FX_SPACE;
                break;
            case HID_USAGE_KEY_KEYBOARD_RETURN_ENTER:
            case HID_USAGE_KEY_KEYPAD_ENTER:
                fx = SOFLE_ART_FX_ENTER;
                break;
            case HID_USAGE_KEY_KEYBOARD_TAB:
                fx = SOFLE_ART_FX_TAB;
                break;
            case HID_USAGE_KEY_KEYBOARD_CAPS_LOCK:
                fx = SOFLE_ART_FX_CAPS;
                break;
            case HID_USAGE_KEY_KEYBOARD_DELETE_BACKSPACE:
            case HID_USAGE_KEY_KEYBOARD_DELETE_FORWARD:
                fx = SOFLE_ART_FX_BSPC;
                break;
            case HID_USAGE_KEY_KEYBOARD_ESCAPE:
                fx = SOFLE_ART_FX_ESC;
                break;
            default:
                break;
            }
            if (fx != SOFLE_ART_FX_NONE) {
                dui.key_fx = fx;
                dui.key_fx_start_ms = now;
                dui.key_fx_until_ms = now + dongle_key_fx_duration_ms(fx);
                dui.last_activity_ms = now;
                reschedule_timer_locked(now);
            }
        }

        k_mutex_unlock(&dui_lock);
        return 0;
    }

#if IS_ENABLED(CONFIG_USB_DEVICE_STACK)
    const struct zmk_usb_conn_state_changed *usb = as_zmk_usb_conn_state_changed(eh);
    if (usb) {
        dui.usb_powered = zmk_usb_is_powered();
        dui.last_activity_ms = now;
        reschedule_timer_locked(now);
        k_mutex_unlock(&dui_lock);
        return 0;
    }
#endif

    const struct zmk_wpm_state_changed *wpm = as_zmk_wpm_state_changed(eh);
    if (wpm) {
        dui.wpm_curr = (uint8_t)(wpm->state > 255 ? 255 : wpm->state);
        if (dui.wpm_curr > dui.wpm_peak) {
            dui.wpm_peak = dui.wpm_curr;
        }
        k_mutex_unlock(&dui_lock);
        return 0;
    }

    const struct zmk_battery_state_changed *bat = as_zmk_battery_state_changed(eh);
    if (bat) {
        dui.batt_dongle = bat->state_of_charge;
        k_mutex_unlock(&dui_lock);
        return 0;
    }

    const struct zmk_peripheral_battery_state_changed *pbat =
        as_zmk_peripheral_battery_state_changed(eh);
    if (pbat && pbat->source < 2U) {
        if (pbat->state_of_charge > 0U) {
            dui.batt_peer[pbat->source] = pbat->state_of_charge;
            dui.batt_peer_valid[pbat->source] = true;
        } else {
            dui.batt_peer[pbat->source] = 0U;
            dui.batt_peer_valid[pbat->source] = false;
        }
        k_mutex_unlock(&dui_lock);
        return 0;
    }

    const struct zmk_layer_state_changed *lyr = as_zmk_layer_state_changed(eh);
    if (lyr) {
        bool coding_now = (ZMK_KEYMAP_LAYERS_LEN > 4) && zmk_keymap_layer_active(4U);
        bool was_coding = dui.coding_mode;
        dui.coding_mode = coding_now;

        /* Show transient thumb layers (ADJ/RAIS/FUNC) while held, else CODE when Coding Mode is ON */
        zmk_keymap_layer_id_t disp_id = 0U;
        if (zmk_keymap_layer_active(3U)) {
            disp_id = 3U;
        } else if (zmk_keymap_layer_active(2U)) {
            disp_id = 2U;
        } else if (zmk_keymap_layer_active(1U)) {
            disp_id = 1U;
        } else if (coding_now) {
            disp_id = 4U;
        }
        const char *name = zmk_keymap_layer_name(disp_id);
        dui.layer_idx = disp_id;
        snprintf(dui.layer_name, sizeof(dui.layer_name), "%s",
                 (name && name[0]) ? name : (coding_now ? "CODE" : "BASE"));

        uint8_t comp_now = dui.companion % SOFLE_COMP_COUNT;
        bool notify_enter = false, notify_exit = false;
        if (coding_now && !was_coding) {
            if (dui.page != SOFLE_DONGLE_PAGE_VIBE) {
                dui.pre_coding_page = dui.page;
            }
            dui.page = SOFLE_DONGLE_PAGE_VIBE;
            dui.awake = true;
            dui.splash_kind = DONGLE_SPLASH_NONE;
            dui.splash_until_ms = 0;
            dui.egg_kind = SOFLE_EGG_NONE;
            dui.egg_until_ms = 0;
            dui.last_activity_ms = now;
            snprintf(dui.last_action, sizeof(dui.last_action), "%s", companion_short[comp_now]);
            dui.last_action_until_ms = now + 2000LL;
            reschedule_timer_locked(now);
            notify_enter = true;
        } else if (!coding_now && was_coding) {
            dui.page = dui.pre_coding_page % SOFLE_DONGLE_PAGE_COUNT;
            dui.last_activity_ms = now;
            reschedule_timer_locked(now);
            notify_exit = true;
        }
        bool ready = screen_ready;
        k_mutex_unlock(&dui_lock);

        if (notify_enter) {
            sofle_dongle_led_set_coding_hint(true, comp_now,
                                             sofle_dongle_companion_accent_hex(comp_now),
                                             sofle_dongle_companion_border_hex(comp_now));
            sofle_dongle_led_wake_sweep((uint8_t)(3U + comp_now), 520U);
            sofle_oled_notify_toast("CODE", companion_short[comp_now]);
        } else if (notify_exit) {
            sofle_dongle_led_set_coding_hint(false, comp_now, 0U, 0U);
            sofle_oled_notify_toast("MODE", "NORM");
        } else if (ready) {
            k_work_submit_to_queue(zmk_display_work_q(), &dongle_ui_work);
        }
        return 0;
    }

    const struct zmk_hid_indicators_changed *hid = as_zmk_hid_indicators_changed(eh);
    if (hid) {
        bool new_caps = (hid->indicators & HID_INDICATOR_CAPS_LOCK) != 0;
        if (new_caps && !dui.caps_on) {
            dui.key_fx = SOFLE_ART_FX_CAPS;
            dui.key_fx_start_ms = now;
            dui.key_fx_until_ms = now + dongle_key_fx_duration_ms(SOFLE_ART_FX_CAPS);
            dui.last_activity_ms = now;
            reschedule_timer_locked(now);
        }
        dui.caps_on = new_caps;
        k_mutex_unlock(&dui_lock);
        return 0;
    }

    const struct zmk_endpoint_changed *ep = as_zmk_endpoint_changed(eh);
    const struct zmk_ble_active_profile_changed *ble = as_zmk_ble_active_profile_changed(eh);
    if (ep || ble) {
        dui.transport = zmk_endpoint_get_selected().transport;
        dui.bt_profile = (uint8_t)zmk_ble_active_profile_index();
        dui.bt_connected = zmk_ble_active_profile_is_connected();
        dui.bt_bonded = !zmk_ble_active_profile_is_open();
        k_mutex_unlock(&dui_lock);
        return 0;
    }

    k_mutex_unlock(&dui_lock);
    return 0;
}

ZMK_LISTENER(sofle_dongle_screen, dui_event_listener);
ZMK_SUBSCRIPTION(sofle_dongle_screen, zmk_position_state_changed);
ZMK_SUBSCRIPTION(sofle_dongle_screen, zmk_keycode_state_changed);
ZMK_SUBSCRIPTION(sofle_dongle_screen, zmk_activity_state_changed);
ZMK_SUBSCRIPTION(sofle_dongle_screen, zmk_wpm_state_changed);
ZMK_SUBSCRIPTION(sofle_dongle_screen, zmk_battery_state_changed);
ZMK_SUBSCRIPTION(sofle_dongle_screen, zmk_peripheral_battery_state_changed);
ZMK_SUBSCRIPTION(sofle_dongle_screen, zmk_layer_state_changed);
ZMK_SUBSCRIPTION(sofle_dongle_screen, zmk_hid_indicators_changed);
ZMK_SUBSCRIPTION(sofle_dongle_screen, zmk_endpoint_changed);
ZMK_SUBSCRIPTION(sofle_dongle_screen, zmk_ble_active_profile_changed);
#if IS_ENABLED(CONFIG_USB_DEVICE_STACK)
ZMK_SUBSCRIPTION(sofle_dongle_screen, zmk_usb_conn_state_changed);
#endif

lv_obj_t *zmk_display_status_screen(void) {
    lv_obj_t *scr = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(scr, COL_BG, 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

    disp_dev = DEVICE_DT_GET(DT_CHOSEN(zephyr_display));

    build_top_bar(scr);
    for (int p = 0; p < SOFLE_DONGLE_PAGE_COUNT; p++) {
        page_cont[p] = lv_obj_create(scr);
        lv_obj_remove_style_all(page_cont[p]);
        lv_obj_set_pos(page_cont[p], 0, TOPBAR_H);
        lv_obj_set_size(page_cont[p], SCREEN_W, SCREEN_H - TOPBAR_H);
        lv_obj_clear_flag(page_cont[p], LV_OBJ_FLAG_SCROLLABLE);
        set_obj_visible(page_cont[p], p == dui.page);
    }

    build_page_dash(page_cont[SOFLE_DONGLE_PAGE_DASH]);
    build_page_pet(page_cont[SOFLE_DONGLE_PAGE_PET]);
    build_page_stat(page_cont[SOFLE_DONGLE_PAGE_STAT]);
    build_page_vibe(page_cont[SOFLE_DONGLE_PAGE_VIBE]);
    build_screensaver(scr);
    build_splash(scr);
    build_toast(scr);

    k_mutex_lock(&dui_lock, K_FOREVER);
    dui.last_activity_ms = k_uptime_get();
    dui.last_wpm_ms = dui.last_activity_ms;
    dui.pet_theme_last_ms = dui.last_activity_ms;
    /* Cold boot / reset / System-OFF deep-sleep wake: play 3.6s classic Macintosh splash */
    dui.splash_kind = DONGLE_SPLASH_BOOT;
    dui.splash_start_ms = dui.last_activity_ms;
    dui.splash_until_ms = dui.last_activity_ms + DONGLE_BOOT_SPLASH_MS;
    dui.batt_dongle = zmk_battery_state_of_charge();
#if IS_ENABLED(CONFIG_USB_DEVICE_STACK)
    dui.usb_powered = zmk_usb_is_powered();
#endif
    dui.transport = zmk_endpoint_get_selected().transport;
    dui.bt_profile = (uint8_t)zmk_ble_active_profile_index();
    dui.bt_connected = zmk_ble_active_profile_is_connected();
    dui.bt_bonded = !zmk_ble_active_profile_is_open();
    dui.caps_on = (zmk_hid_indicators_get_current_profile() & HID_INDICATOR_CAPS_LOCK) != 0;
    dui.curr_period_ms = compute_period_ms_locked(dui.last_activity_ms);
    uint8_t init_bl = compute_backlight_pct_locked(dui.last_activity_ms);
    screen_ready = true;
    k_mutex_unlock(&dui_lock);

    set_backlight_pct(init_bl);
    sofle_dongle_led_wake_sweep(2U, DONGLE_BOOT_SPLASH_MS);
    k_timer_start(&dongle_ui_timer, K_NO_WAIT, K_MSEC(dui.curr_period_ms));
    return scr;
}
