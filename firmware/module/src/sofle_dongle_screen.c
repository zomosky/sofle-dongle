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

#include <lvgl.h>

#include <dt-bindings/zmk/hid_indicators.h>
#include <dt-bindings/zmk/hid_usage.h>
#include <dt-bindings/zmk/hid_usage_pages.h>
#include <zmk/activity.h>
#include <zmk/battery.h>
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
#include <zmk/wpm.h>

#include <sofle_features.h>

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

#define SCREEN_W 320
#define SCREEN_H 240
#define TOPBAR_H 32
#define WPM_BARS 24
#define TOAST_MS 1400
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
static lv_obj_t *top_conn_lbl;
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
static lv_obj_t *dash_sleep_lbl;
static lv_obj_t *dash_sleep_bar;
static lv_obj_t *dash_prog_lbl;
static lv_obj_t *dash_thm_bar;
static lv_obj_t *dash_oled_bar;
static lv_obj_t *dash_bars[WPM_BARS];
static lv_obj_t *dash_sofle_l[3];
static lv_obj_t *dash_sofle_r[3];

/* Page 1: PET (22-Theme 300x152 Pixel-Art Stage + OLED-Parity Telemetry & Progress HUD) */
static lv_obj_t *pet_stage_card;
static lv_obj_t *pet_stage_img;
static lv_obj_t *pet_stat_l_lbl;
static lv_obj_t *pet_stat_m_lbl;
static lv_obj_t *pet_stat_r_lbl;
static lv_obj_t *pet_thm_lbl;
static lv_obj_t *pet_thm_bar;
static lv_obj_t *pet_oled_lbl;
static lv_obj_t *pet_oled_bar;
static lv_obj_t *pet_slp_lbl;
static lv_obj_t *pet_slp_bar;

/* Page 2: SOFLE (4-Row Keycaps + Twin Live Mini OLED Windows + OLED/Sleep Progress) */
static lv_obj_t *sofle_map_img;
static lv_obj_t *stat_l_lbl;
static lv_obj_t *stat_l_bar;
static lv_obj_t *stat_r_lbl;
static lv_obj_t *stat_r_bar;
static lv_obj_t *stat_d_lbl;
static lv_obj_t *stat_d_bar;
static lv_obj_t *stat_rgb_lbl;
static lv_obj_t *stat_layer_lbl;
static lv_obj_t *stat_oled_lbl;
static lv_obj_t *stat_oled_bar;
static lv_obj_t *stat_slp_lbl;
static lv_obj_t *stat_slp_bar;

/* Page 3: VIBE (1984 Macintosh Cockpit + UTF-8 CJK + Multi-Agent Queue) */
static lv_obj_t *vibe_card;
static lv_obj_t *vibe_icon_box;
static lv_obj_t *vibe_mac_grp;
static lv_obj_t *vibe_mac_crt;
static lv_obj_t *vibe_mac_smile;
static lv_obj_t *vibe_voice_grp;
static lv_obj_t *vibe_voice_bars[5];
static lv_obj_t *vibe_think_grp;
static lv_obj_t *vibe_think_dots[4];
static lv_obj_t *vibe_wait_grp;
static lv_obj_t *vibe_wait_bang;
static lv_obj_t *vibe_bomb_grp;
static lv_obj_t *vibe_bomb_spark;
static lv_obj_t *vibe_agent_pill;
static lv_obj_t *vibe_agent_lbl;
static lv_obj_t *vibe_queue_lbl;
static lv_obj_t *vibe_timer_lbl;
static lv_obj_t *vibe_state_lbl;
static lv_obj_t *vibe_link_lbl;
static lv_obj_t *vibe_title_lbl;
static lv_obj_t *vibe_detail_lbl;
static lv_obj_t *vibe_prog_bar;
static lv_obj_t *vibe_hint_lbl;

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
        snprintf(out, sz, "%u.%uM", (unsigned)(v / 1000000U),
                 (unsigned)((v % 1000000U) / 100000U));
    } else if (v >= 10000U) {
        snprintf(out, sz, "%uK", (unsigned)(v / 1000U));
    } else if (v >= 1000U) {
        snprintf(out, sz, "%u.%uK", (unsigned)(v / 1000U), (unsigned)((v % 1000U) / 100U));
    } else {
        snprintf(out, sz, "%u", (unsigned)v);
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

static void build_top_bar(lv_obj_t *scr) {
    lv_obj_t *bar = make_card(scr, 0, 0, SCREEN_W, TOPBAR_H, COL_TOPBAR, COL_BORDER);
    lv_obj_set_style_radius(bar, 0, 0);
    lv_obj_set_style_border_width(bar, 0, 0);

    top_conn_pill = make_card(bar, 4, 4, 46, 22, COL_CYAN, COL_CYAN);
    lv_obj_set_style_radius(top_conn_pill, 6, 0);
    top_conn_lbl = make_label(top_conn_pill, &lv_font_montserrat_12, COL_BG, "USB");
    lv_obj_center(top_conn_lbl);

    /* 122px dedicated budget (x=54..176) clears worst-case "D+100 LCHG RCHG" w/ 0 overlap */
    top_batt_lbl = make_label(bar, &lv_font_montserrat_12, COL_TEXT, "D-- L-- R--");
    lv_obj_set_pos(top_batt_lbl, 54, 8);
    lv_obj_set_width(top_batt_lbl, 122);
    lv_label_set_long_mode(top_batt_lbl, LV_LABEL_LONG_CLIP);

    /* Multi-Agent live status badge (or held modifier pill C/S/A/G when Vibe is idle) */
    top_vibe_pill = make_card(bar, 178, 4, 44, 22, COL_BLUE, COL_BLUE);
    lv_obj_set_style_radius(top_vibe_pill, 6, 0);
    top_vibe_lbl = make_label(top_vibe_pill, &lv_font_montserrat_12, COL_BG, "R:1");
    lv_obj_center(top_vibe_lbl);
    set_obj_visible(top_vibe_pill, false);

    top_caps_pill = make_card(bar, 226, 4, 36, 22, COL_CORAL, COL_CORAL);
    lv_obj_set_style_radius(top_caps_pill, 6, 0);
    lv_obj_t *cl = make_label(top_caps_pill, &lv_font_montserrat_12, COL_BG, "CAP");
    lv_obj_center(cl);
    set_obj_visible(top_caps_pill, false);

    top_layer_pill = make_card(bar, 266, 4, 50, 22, COL_CARD_ALT, COL_BLUE);
    lv_obj_set_style_radius(top_layer_pill, 6, 0);
    top_layer_lbl = make_label(top_layer_pill, &lv_font_montserrat_12, COL_BLUE, "BASE");
    lv_obj_center(top_layer_lbl);

    /* Global 2px idle/sleep progress hairline along bottom edge of Top Menu Bar */
    top_sleep_bar = make_mini_bar(bar, 0, TOPBAR_H - 2, SCREEN_W, 2, COL_CYAN);
    lv_obj_set_style_bg_color(top_sleep_bar, COL_BORDER, LV_PART_MAIN);
}

static void build_page_dash(lv_obj_t *parent) {
    /* Left hero WPM card + Mini Abstract Sofle Split-Wing Emblem */
    lv_obj_t *wcard = make_card(parent, 8, 6, 126, 92, COL_CARD, COL_BORDER);
    lv_obj_t *wt = make_label(wcard, &lv_font_montserrat_12, COL_MUTED, "LIVE WPM");
    lv_obj_set_pos(wt, 10, 6);

    /* Tiny abstract Sofle split emblem (3 staggered bars per wing, lights up with typing!) */
    static const int32_t mini_y[3] = {10, 6, 8};
    for (int i = 0; i < 3; i++) {
        dash_sofle_l[i] = make_card(wcard, 78 + i * 5, mini_y[i], 4, 11, COL_BORDER, COL_BORDER);
        lv_obj_set_style_radius(dash_sofle_l[i], 1, 0);
        dash_sofle_r[i] = make_card(wcard, 99 + i * 5, mini_y[2 - i], 4, 11, COL_BORDER, COL_BORDER);
        lv_obj_set_style_radius(dash_sofle_r[i], 1, 0);
    }

    dash_wpm_lbl = make_label(wcard, &lv_font_montserrat_28, COL_CYAN, "000");
    lv_obj_set_pos(dash_wpm_lbl, 10, 22);
    dash_peak_lbl = make_label(wcard, &lv_font_montserrat_12, COL_AMBER, "PEAK 0 WPM");
    lv_obj_set_pos(dash_peak_lbl, 10, 56);
    dash_up_lbl = make_label(wcard, &lv_font_montserrat_12, COL_MUTED, "UP 00:00 BL85%");
    lv_obj_set_pos(dash_up_lbl, 10, 72);

    /* Right OLED-parity telemetry card: Lifetime Keys, RGB Detail, Sleep Progress % + Bar */
    lv_obj_t *tcard = make_card(parent, 140, 6, 172, 92, COL_CARD, COL_BORDER);
    lv_obj_t *kt = make_label(tcard, &lv_font_montserrat_12, COL_MUTED, "KEYS");
    lv_obj_set_pos(kt, 10, 6);
    dash_pwr_lbl = make_label(tcard, &lv_font_montserrat_12, COL_GREEN, "USB+ 18F");
    lv_obj_align(dash_pwr_lbl, LV_ALIGN_TOP_RIGHT, -10, 6);
    dash_keys_lbl = make_label(tcard, &lv_font_montserrat_16, COL_TEXT, "0");
    lv_obj_set_pos(dash_keys_lbl, 10, 21);
    dash_rgb_lbl = make_label(tcard, &lv_font_montserrat_12, COL_PURPLE, "R:RBM 50% H190");
    lv_obj_set_pos(dash_rgb_lbl, 10, 41);
    dash_sleep_lbl = make_label(tcard, &lv_font_montserrat_12, COL_GREEN, "SAV 0%  10:00");
    lv_obj_set_pos(dash_sleep_lbl, 10, 58);
    dash_sleep_bar = make_mini_bar(tcard, 10, 76, 152, 6, COL_GREEN);

    /* Bottom 24-bar live WPM chart + Theme/OLED Auto-Cycle Progress Hairlines */
    lv_obj_t *ccard = make_card(parent, 8, 104, 304, 100, COL_CARD, COL_BORDER);
    lv_obj_t *ct = make_label(ccard, &lv_font_montserrat_12, COL_MUTED, "WPM WAVE");
    lv_obj_set_pos(ct, 10, 5);
    dash_prog_lbl = make_label(ccard, &lv_font_montserrat_12, COL_CYAN, "RND 0%  OLED --");
    lv_obj_align(dash_prog_lbl, LV_ALIGN_TOP_RIGHT, -10, 5);

    for (int i = 0; i < WPM_BARS; i++) {
        lv_obj_t *b = lv_obj_create(ccard);
        lv_obj_remove_style_all(b);
        lv_obj_set_style_bg_color(b, COL_CYAN, 0);
        lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(b, 2, 0);
        lv_obj_set_size(b, 8, 4);
        lv_obj_set_pos(b, 12 + i * 12, 80);
        dash_bars[i] = b;
    }

    dash_thm_bar = make_mini_bar(ccard, 12, 90, 136, 4, COL_CYAN);
    dash_oled_bar = make_mini_bar(ccard, 156, 90, 136, 4, COL_PURPLE);
}

static void build_page_pet(lv_obj_t *parent) {
    /* 22-Theme Pixel-Art Stage: 150x76 RGB565 scaled 2x nearest -> 300x152 px.
     * Keep clip_corner OFF so LVGL 9 never allocates a 7.3 KB ARGB8888 corner-mask
     * offscreen layer on Page 1 (which stalls LV_USE_OS=0 when the pool fragments). */
    pet_stage_card = make_card(parent, 8, 4, 304, 156, COL_BG, COL_BORDER);
    lv_obj_set_style_border_width(pet_stage_card, 2, 0);
    lv_obj_set_style_radius(pet_stage_card, 2, 0);

    pet_stage_img = lv_image_create(pet_stage_card);
    lv_obj_set_pos(pet_stage_img, 0, 0);
    lv_obj_set_size(pet_stage_img, 300, 152);
    lv_image_set_src(pet_stage_img, sofle_art_get_stage_dsc());
    lv_image_set_inner_align(pet_stage_img, LV_IMAGE_ALIGN_STRETCH);
    lv_image_set_antialias(pet_stage_img, false);

    /* OLED-Parity Compact Telemetry + Triple Progress Bar HUD (no redundant theme names) */
    lv_obj_t *foot = make_card(parent, 8, 163, 304, 42, COL_CARD, COL_BORDER);
    lv_obj_set_style_radius(foot, 6, 0);

    /* Row 1: WPM/Peak/Keys (x=8..126) | Kbd RGB + Brightness + Tier (x=128..248) | Uptime */
    pet_stat_l_lbl = make_label(foot, &lv_font_montserrat_12, COL_CYAN, "W0 P0 K0");
    lv_obj_set_pos(pet_stat_l_lbl, 8, 3);
    lv_obj_set_width(pet_stat_l_lbl, 118);
    lv_label_set_long_mode(pet_stat_l_lbl, LV_LABEL_LONG_CLIP);

    pet_stat_m_lbl = make_label(foot, &lv_font_montserrat_12, COL_PURPLE, "R:RBM 50% ECO");
    lv_obj_set_pos(pet_stat_m_lbl, 128, 3);
    lv_obj_set_width(pet_stat_m_lbl, 120);
    lv_obj_set_style_text_align(pet_stat_m_lbl, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(pet_stat_m_lbl, LV_LABEL_LONG_CLIP);

    pet_stat_r_lbl = make_label(foot, &lv_font_montserrat_12, COL_MAC_CREAM, "00:00");
    lv_obj_align(pet_stat_r_lbl, LV_ALIGN_TOP_RIGHT, -8, 3);

    /* Row 2: Dongle Theme Progress | Kbd OLED Theme Progress | Sleep/Idle Progress */
    pet_thm_lbl = make_label(foot, &lv_font_montserrat_12, COL_CYAN, "RND 0%");
    lv_obj_set_pos(pet_thm_lbl, 8, 18);
    pet_thm_bar = make_mini_bar(foot, 8, 33, 90, 5, COL_CYAN);

    pet_oled_lbl = make_label(foot, &lv_font_montserrat_12, COL_PURPLE, "OLED --");
    lv_obj_set_pos(pet_oled_lbl, 107, 18);
    pet_oled_bar = make_mini_bar(foot, 107, 33, 90, 5, COL_PURPLE);

    pet_slp_lbl = make_label(foot, &lv_font_montserrat_12, COL_GREEN, "SAV 0%");
    lv_obj_set_pos(pet_slp_lbl, 206, 18);
    pet_slp_bar = make_mini_bar(foot, 206, 33, 90, 5, COL_GREEN);
}

static lv_obj_t *make_batt_bar(lv_obj_t *parent, int32_t x, int32_t y, int32_t w) {
    lv_obj_t *b = lv_bar_create(parent);
    lv_obj_set_pos(b, x, y);
    lv_obj_set_size(b, w, 10);
    lv_bar_set_range(b, 0, 100);
    lv_bar_set_value(b, 0, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(b, COL_BG, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(b, 4, LV_PART_MAIN);
    lv_obj_set_style_bg_color(b, COL_GREEN, LV_PART_INDICATOR);
    lv_obj_set_style_radius(b, 4, LV_PART_INDICATOR);
    return b;
}

static void build_page_stat(lv_obj_t *parent) {
    /* =========================================================================
     * Interactive 4-Row Sofle Split + Twin Live OLEDs
     *   - Shares stage_fb (0 extra RAM!) at 150x44 @ 2x = 300x88 px
     *   - 6x4 individual crisp keycaps per half, curved thumb arcs, EC11 knobs
     *   - Twin vertical 22x52 px mini OLED windows mirroring Sofle's live OLED!
     * ========================================================================= */
    lv_obj_t *bp = make_card(parent, 8, 4, 304, 118, COL_CARD, COL_BORDER);

    /* Pixel-art live split blueprint + twin OLED mirrors inside card */
    sofle_map_img = lv_image_create(bp);
    lv_obj_set_pos(sofle_map_img, 1, 18);
    lv_obj_set_size(sofle_map_img, 300, 88);
    lv_image_set_src(sofle_map_img, sofle_art_get_sofle_dsc());
    lv_image_set_inner_align(sofle_map_img, LV_IMAGE_ALIGN_STRETCH);
    lv_image_set_antialias(sofle_map_img, false);

    /* Crisp native Montserrat headers & battery readouts overlaid cleanly */
    lv_obj_t *hdr = make_label(bp, &lv_font_montserrat_12, COL_CYAN, "SOFLE RGB // LIVE SPLIT + OLED");
    lv_obj_set_pos(hdr, 10, 4);
    stat_layer_lbl = make_label(bp, &lv_font_montserrat_12, COL_BLUE, "L0 BASE");
    lv_obj_align(stat_layer_lbl, LV_ALIGN_TOP_RIGHT, -10, 4);

    stat_l_lbl = make_label(bp, &lv_font_montserrat_12, COL_MUTED, "L WAIT");
    lv_obj_set_pos(stat_l_lbl, 10, 99);
    stat_d_lbl = make_label(bp, &lv_font_montserrat_12, COL_CYAN, "D 100%");
    lv_obj_align(stat_d_lbl, LV_ALIGN_BOTTOM_MID, 0, -4);
    stat_r_lbl = make_label(bp, &lv_font_montserrat_12, COL_MUTED, "R WAIT");
    lv_obj_align(stat_r_lbl, LV_ALIGN_BOTTOM_RIGHT, -10, -4);

    /* Middle Compact RGB + Brightness + Power Tier + Ring & Triple Battery Bars */
    lv_obj_t *mc = make_card(parent, 8, 126, 304, 38, COL_CARD, COL_BORDER);
    stat_rgb_lbl = make_label(mc, &lv_font_montserrat_12, COL_PURPLE,
                              "KB:OFF ECO  RING:BAT-1LED");
    lv_obj_set_pos(stat_rgb_lbl, 10, 4);
    stat_l_bar = make_batt_bar(mc, 10, 22, 88);
    lv_obj_set_height(stat_l_bar, 7);
    stat_d_bar = make_batt_bar(mc, 108, 22, 88);
    lv_obj_set_height(stat_d_bar, 7);
    stat_r_bar = make_batt_bar(mc, 206, 22, 88);
    lv_obj_set_height(stat_r_bar, 7);

    /* Bottom Dual Progress Bar Card: Keyboard OLED Cycle % + Sleep/Idle % */
    lv_obj_t *kc = make_card(parent, 8, 168, 304, 36, COL_CARD_ALT, COL_BORDER);
    stat_oled_lbl = make_label(kc, &lv_font_montserrat_12, COL_PURPLE, "OLED --");
    lv_obj_set_pos(stat_oled_lbl, 10, 4);
    stat_oled_bar = make_mini_bar(kc, 10, 22, 138, 6, COL_PURPLE);

    stat_slp_lbl = make_label(kc, &lv_font_montserrat_12, COL_GREEN, "SAV 0%  10:00");
    lv_obj_set_pos(stat_slp_lbl, 156, 4);
    stat_slp_bar = make_mini_bar(kc, 156, 22, 138, 6, COL_GREEN);
}

static lv_obj_t *make_icon_group(lv_obj_t *parent) {
    lv_obj_t *g = lv_obj_create(parent);
    lv_obj_remove_style_all(g);
    lv_obj_set_pos(g, 12, 12);
    lv_obj_set_size(g, 64, 64);
    lv_obj_clear_flag(g, LV_OBJ_FLAG_SCROLLABLE);
    return g;
}

static void build_page_vibe(lv_obj_t *parent) {
    vibe_card = make_card(parent, 8, 6, 304, 152, COL_CARD, COL_CYAN);
    lv_obj_set_style_border_width(vibe_card, 2, 0);

    /* Left 1984 Macintosh Retro Pixel-Art Status Icon Container (68x68).
     * Keep all icon groups & sub-shapes flat (<= 5 LVGL tree levels total) so
     * LVGL 9 recursive refr_obj() never overflows the dedicated display stack. */
    vibe_icon_box = make_card(vibe_card, 10, 10, 68, 68, COL_TOPBAR, COL_BORDER);
    lv_obj_set_style_radius(vibe_icon_box, 10, 0);

    /* Icon 1: Happy Mac (READY / DONE) */
    vibe_mac_grp = make_icon_group(vibe_card);
    lv_obj_t *mac_shell = make_card(vibe_mac_grp, 10, 6, 44, 52, COL_MAC_CREAM, COL_BORDER);
    lv_obj_set_style_radius(mac_shell, 5, 0);
    vibe_mac_crt = make_card(vibe_mac_grp, 16, 12, 32, 24, COL_BG, COL_CYAN);
    lv_obj_set_style_radius(vibe_mac_crt, 3, 0);
    lv_obj_t *me1 = make_card(vibe_mac_grp, 24, 18, 4, 5, COL_CYAN, COL_CYAN);
    lv_obj_set_style_radius(me1, 1, 0);
    lv_obj_t *me2 = make_card(vibe_mac_grp, 35, 18, 4, 5, COL_CYAN, COL_CYAN);
    lv_obj_set_style_radius(me2, 1, 0);
    vibe_mac_smile = make_card(vibe_mac_grp, 26, 27, 11, 3, COL_GREEN, COL_GREEN);
    lv_obj_set_style_radius(vibe_mac_smile, 1, 0);
    lv_obj_t *mflop = make_card(vibe_mac_grp, 32, 44, 14, 3, COL_BG, COL_BG);
    lv_obj_set_style_radius(mflop, 1, 0);

    /* Icon 2: Voice Cyan EQ Waveform (VOICE) */
    vibe_voice_grp = make_icon_group(vibe_card);
    for (int i = 0; i < 5; i++) {
        vibe_voice_bars[i] = make_card(vibe_voice_grp, 8 + i * 10, 22, 6, 20, COL_CYAN, COL_CYAN);
        lv_obj_set_style_radius(vibe_voice_bars[i], 3, 0);
    }
    set_obj_visible(vibe_voice_grp, false);

    /* Icon 3: Macintosh Thinking Watch / Orbit Spinner (THINKING) */
    vibe_think_grp = make_icon_group(vibe_card);
    lv_obj_t *watch_face = make_card(vibe_think_grp, 12, 12, 40, 40, COL_BG, COL_BLUE);
    lv_obj_set_style_radius(watch_face, 20, 0);
    lv_obj_set_style_border_width(watch_face, 2, 0);
    static const int32_t dot_xy[4][2] = {{29, 17}, {41, 29}, {29, 41}, {17, 29}};
    for (int i = 0; i < 4; i++) {
        vibe_think_dots[i] = make_card(vibe_think_grp, dot_xy[i][0], dot_xy[i][1], 6, 6,
                                       COL_BLUE, COL_BLUE);
        lv_obj_set_style_radius(vibe_think_dots[i], 3, 0);
    }
    set_obj_visible(vibe_think_grp, false);

    /* Icon 4: Attention Approve Badge (WAITING) */
    vibe_wait_grp = make_icon_group(vibe_card);
    lv_obj_t *wring = make_card(vibe_wait_grp, 10, 10, 44, 44, COL_BG, COL_AMBER);
    lv_obj_set_style_radius(wring, 22, 0);
    lv_obj_set_style_border_width(wring, 3, 0);
    vibe_wait_bang = make_label(vibe_wait_grp, &lv_font_montserrat_28, COL_AMBER, "!");
    lv_obj_center(vibe_wait_bang);
    set_obj_visible(vibe_wait_grp, false);

    /* Icon 5: Classic 1984 Macintosh System Error Bomb (ERROR) */
    vibe_bomb_grp = make_icon_group(vibe_card);
    lv_obj_t *bcap = make_card(vibe_bomb_grp, 24, 14, 12, 6, COL_MUTED, COL_MUTED);
    lv_obj_set_style_radius(bcap, 2, 0);
    lv_obj_t *bbody = make_card(vibe_bomb_grp, 13, 18, 34, 34, COL_BG, COL_CORAL);
    lv_obj_set_style_radius(bbody, 17, 0);
    lv_obj_set_style_border_width(bbody, 3, 0);
    lv_obj_t *bglint = make_card(vibe_bomb_grp, 20, 25, 6, 6, COL_TEXT, COL_TEXT);
    lv_obj_set_style_radius(bglint, 3, 0);
    lv_obj_t *bfuse = make_card(vibe_bomb_grp, 34, 9, 10, 3, COL_AMBER, COL_AMBER);
    lv_obj_set_style_radius(bfuse, 1, 0);
    vibe_bomb_spark = make_card(vibe_bomb_grp, 42, 4, 12, 12, COL_CORAL, COL_AMBER);
    lv_obj_set_style_radius(vibe_bomb_spark, 6, 0);
    set_obj_visible(vibe_bomb_grp, false);

    /* Right Header Row: Agent Pill + Queue Counter + Elapsed Stopwatch */
    vibe_agent_pill = make_card(vibe_card, 86, 10, 68, 20, COL_CARD_ALT, COL_CYAN);
    lv_obj_set_style_radius(vibe_agent_pill, 5, 0);
    vibe_agent_lbl = make_label(vibe_agent_pill, &lv_font_montserrat_12, COL_CYAN, "LOCAL");
    lv_obj_center(vibe_agent_lbl);

    vibe_queue_lbl = make_label(vibe_card, &lv_font_montserrat_12, COL_MUTED, "IDLE");
    lv_obj_set_pos(vibe_queue_lbl, 160, 13);

    vibe_timer_lbl = make_label(vibe_card, &lv_font_montserrat_12, COL_TEXT, "00:00");
    lv_obj_set_pos(vibe_timer_lbl, 254, 13);

    vibe_state_lbl = make_label(vibe_card, &lv_font_montserrat_20, COL_CYAN, "READY");
    lv_obj_set_pos(vibe_state_lbl, 86, 36);

    vibe_link_lbl = make_label(vibe_card, &lv_font_montserrat_12, COL_MUTED, "LOCAL // ASCII");
    lv_obj_set_pos(vibe_link_lbl, 86, 60);

    /* UTF-8 CJK Headline & Detail (uses W25Q128 SFNT font w/ auto Montserrat fallback!) */
    vibe_title_lbl = make_label(vibe_card, vibe_utf8_font(), COL_TEXT, "Sofle Vibe Console");
    lv_obj_set_pos(vibe_title_lbl, 12, 84);
    lv_obj_set_width(vibe_title_lbl, 280);
    lv_label_set_long_mode(vibe_title_lbl, LV_LABEL_LONG_CLIP);

    vibe_detail_lbl = make_label(vibe_card, vibe_utf8_font(), COL_MUTED,
                                 "K3:Voice  USB/BLE Host Ready");
    lv_obj_set_pos(vibe_detail_lbl, 12, 106);
    lv_obj_set_width(vibe_detail_lbl, 280);
    lv_label_set_long_mode(vibe_detail_lbl, LV_LABEL_LONG_CLIP);

    /* Progress Bar (determinate 0..100 or animated sweep while THINKING) */
    vibe_prog_bar = lv_bar_create(vibe_card);
    lv_obj_set_pos(vibe_prog_bar, 12, 134);
    lv_obj_set_size(vibe_prog_bar, 280, 8);
    lv_bar_set_range(vibe_prog_bar, 0, 100);
    lv_bar_set_value(vibe_prog_bar, 0, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(vibe_prog_bar, COL_TOPBAR, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(vibe_prog_bar, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(vibe_prog_bar, 4, LV_PART_MAIN);
    lv_obj_set_style_bg_color(vibe_prog_bar, COL_CYAN, LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(vibe_prog_bar, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_radius(vibe_prog_bar, 4, LV_PART_INDICATOR);

    lv_obj_t *fc = make_card(parent, 8, 164, 304, 38, COL_CARD_ALT, COL_BORDER);
    vibe_hint_lbl = make_label(fc, &lv_font_montserrat_12, COL_AMBER,
                               "K1:OK/ALL  K2:ESC/^C  K3:MIC/MD  K4:PG/THM");
    lv_obj_center(vibe_hint_lbl);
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

    lv_obj_t *t = make_label(saver_badge, &lv_font_montserrat_16, COL_MAC_CREAM, "SOFLE MAC");
    lv_obj_align(t, LV_ALIGN_CENTER, 0, 4);
    saver_sub = make_label(saver_badge, &lv_font_montserrat_12, COL_MUTED, "USB STANDBY");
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
    egg_lbl_l = make_label(egg_pill_l, &lv_font_montserrat_12, COL_AMBER, "1,000 KEYS!");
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
    egg_lbl_r = make_label(egg_pill_r, &lv_font_montserrat_12, COL_TEXT, "FIREWORKS");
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
    if (strncmp(tag, "RING", 4) == 0 || strncmp(tag, "KBD RGB", 7) == 0 ||
        strncmp(tag, "RGB", 3) == 0) {
        return COL_PURPLE;
    }
    if (strncmp(tag, "LCK", 3) == 0 || strncmp(tag, "AUTO", 4) == 0 ||
        strncmp(tag, "OUT", 3) == 0 || strncmp(tag, "KBD PWR", 7) == 0 ||
        strncmp(tag, "HALVES", 6) == 0) {
        return COL_AMBER;
    }
    if (strncmp(tag, "ERR", 3) == 0 || strncmp(tag, "DONGLE", 6) == 0) {
        return COL_CORAL;
    }
    if (strncmp(tag, "VIBE", 4) == 0) {
        return COL_GREEN;
    }
    if (strncmp(tag, "PAGE", 4) == 0 || strncmp(tag, "SEQ", 3) == 0) {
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

    toast_lbl2 = make_label(toast_box, &lv_font_montserrat_14, COL_TEXT, "");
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

    /* Overlay side-accurate L (0) & R (1) telemetry from 3-byte GATT service so L/R never swap */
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
        } else if (sofle_dongle_get_connected_peers() == 0U) {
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
        char sb[24];
        snprintf(sb, sizeof(sb), "D%u%% L%u%% R%u%%", snap.batt_dongle,
                 snap.batt_peer_valid[0] ? snap.batt_peer[0] : 0U,
                 snap.batt_peer_valid[1] ? snap.batt_peer[1] : 0U);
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
        char kbuf[16], lbuf[40];
        format_commas_u32(snap.egg_keys, kbuf, sizeof(kbuf));
        if (snap.egg_is_auto && snap.egg_keys > 0U) {
            snprintf(lbuf, sizeof(lbuf), "%s KEYS!", kbuf);
        } else if (snap.egg_keys > 0U) {
            snprintf(lbuf, sizeof(lbuf), "EGG #%u  %s", (unsigned)snap.egg_kind, kbuf);
        } else {
            snprintf(lbuf, sizeof(lbuf), "EGG #%u SHOW", (unsigned)snap.egg_kind);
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
    const char *thm_mode_tag = snap.pet_theme_auto ? (snap.pet_theme_random ? "RND" : "SEQ") : "LCK";

    /* Global idle / sleep progress percentage & remaining mm:ss */
    uint8_t slp_pct = 0U;
    int64_t slp_rem_s = 0LL;
#if CONFIG_ZMK_IDLE_TIMEOUT > 0
    {
        int64_t idle_ms = (snap.last_activity_ms > 0 && now > snap.last_activity_ms)
                              ? (now - snap.last_activity_ms)
                              : 0LL;
        slp_pct = (uint8_t)CLAMP((idle_ms * 100LL) / (int64_t)CONFIG_ZMK_IDLE_TIMEOUT, 0LL, 100LL);
        slp_rem_s = ((int64_t)CONFIG_ZMK_IDLE_TIMEOUT - idle_ms + 999LL) / 1000LL;
        if (slp_rem_s < 0LL) {
            slp_rem_s = 0LL;
        }
    }
#endif
    const char *slp_tag = snap.usb_powered ? "SAV" : "SLP";
    lv_color_t slp_col = sleep_progress_color(slp_pct);
    bool oled_online = (htel.connected_peers > 0U);
    uint8_t oled_pct = (oled_online && htel.oled_auto_cycle) ? htel.oled_cycle_pct : 0U;

    /* Update Top Menu Bar */
    char conn_buf[10];
    lv_color_t conn_col = COL_CYAN;
    if (snap.transport == ZMK_TRANSPORT_USB) {
        snprintf(conn_buf, sizeof(conn_buf), "USB");
        conn_col = COL_CYAN;
    } else {
        snprintf(conn_buf, sizeof(conn_buf), "BT%u%c", snap.bt_profile + 1U,
                 snap.bt_connected ? '*' : (snap.bt_bonded ? '.' : '?'));
        conn_col = snap.bt_connected ? COL_BLUE : COL_AMBER;
    }
    set_bg_color_if_changed(top_conn_pill, conn_col, 0);
    set_border_color_if_changed(top_conn_pill, conn_col, 0);
    set_label_text_if_changed(top_conn_lbl, conn_buf);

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
    set_obj_visible(top_caps_pill, snap.caps_on);

    /* Top badge: Vibe AI active status OR held keyboard modifiers (S/C/A/G) when Vibe is idle */
    if (vsnap.state != SOFLE_VIBE_IDLE || vsnap.run_count > 0U || vsnap.wait_count > 0U) {
        char vb[12];
        lv_color_t vbc = COL_BLUE;
        if (vsnap.state == SOFLE_VIBE_ERROR) {
            snprintf(vb, sizeof(vb), "ERR!");
            vbc = COL_CORAL;
        } else if (vsnap.state == SOFLE_VIBE_WAITING || vsnap.wait_count > 0U) {
            snprintf(vb, sizeof(vb), "W:%u", (unsigned)MAX(1U, vsnap.wait_count));
            vbc = COL_AMBER;
        } else if (vsnap.state == SOFLE_VIBE_VOICE) {
            snprintf(vb, sizeof(vb), "MIC");
            vbc = COL_CYAN;
        } else if (vsnap.state == SOFLE_VIBE_DONE) {
            snprintf(vb, sizeof(vb), "DONE");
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
        lv_obj_set_style_text_color(dash_sleep_lbl, slp_col, 0);
        lv_obj_set_style_bg_color(pet_slp_bar, slp_col, LV_PART_INDICATOR);
        lv_obj_set_style_text_color(pet_slp_lbl, slp_col, 0);
        lv_obj_set_style_bg_color(stat_slp_bar, slp_col, LV_PART_INDICATOR);
        lv_obj_set_style_text_color(stat_slp_lbl, slp_col, 0);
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
        snprintf(buf, sizeof(buf), "PEAK %u WPM", snap.wpm_peak);
        set_label_text_if_changed(dash_peak_lbl, buf);
        snprintf(buf, sizeof(buf), "UP %02u:%02u BL%u%%", (unsigned)up_hrs, (unsigned)up_mins,
                 (unsigned)want_bl);
        set_label_text_if_changed(dash_up_lbl, buf);

        char kbuf[16];
        format_commas_u32(total_keys, kbuf, sizeof(kbuf));
        set_label_text_if_changed(dash_keys_lbl, kbuf);

        uint32_t fps = snap.curr_period_ms ? (1000U / snap.curr_period_ms) : 0U;
        snprintf(buf, sizeof(buf), "%s %uF", pwr_tier, (unsigned)fps);
        set_label_text_if_changed(dash_pwr_lbl, buf);
        set_text_color_if_changed(dash_pwr_lbl,
                                  htel.rgb_usb_plus ? COL_GREEN
                                                    : (htel.rgb_boost ? COL_AMBER : COL_CYAN),
                                  0);

        if (htel.rgb_ambient_on) {
            snprintf(buf, sizeof(buf), "R:%s %u%% H%u", eff_s, (unsigned)htel.rgb_brightness,
                     (unsigned)htel.rgb_hue);
        } else {
            snprintf(buf, sizeof(buf), "R:OFF  %s", snap.usb_powered ? "USB" : "BAT");
        }
        set_label_text_if_changed(dash_rgb_lbl, buf);
        set_text_color_if_changed(dash_rgb_lbl, htel.rgb_ambient_on ? COL_PURPLE : COL_MUTED, 0);

        snprintf(buf, sizeof(buf), "%s %u%%  %02d:%02d", slp_tag, (unsigned)slp_pct,
                 (int)(slp_rem_s / 60LL), (int)(slp_rem_s % 60LL));
        set_label_text_if_changed(dash_sleep_lbl, buf);
        set_bar_val_if_changed(dash_sleep_bar, slp_pct);

        char obuf[16];
        if (!oled_online) {
            snprintf(obuf, sizeof(obuf), "OLED --");
        } else if (htel.oled_auto_cycle) {
            snprintf(obuf, sizeof(obuf), "OLED %u%%", (unsigned)oled_pct);
        } else {
            snprintf(obuf, sizeof(obuf), "OLED LCK");
        }
        if (snap.pet_theme_auto) {
            snprintf(buf, sizeof(buf), "%s %u%%  %s", thm_mode_tag, (unsigned)thm_pct, obuf);
        } else {
            snprintf(buf, sizeof(buf), "THM LCK  %s", obuf);
        }
        set_label_text_if_changed(dash_prog_lbl, buf);
        set_bar_val_if_changed(dash_thm_bar, thm_pct);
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
                int32_t bh = 4 + ((int32_t)snap.wpm_hist[i] * 56) / vmax;
                lv_obj_set_size(dash_bars[i], 8, bh);
                lv_obj_set_pos(dash_bars[i], 12 + i * 12, 84 - bh);
                lv_color_t bc = (snap.wpm_hist[i] >= 75) ? COL_CORAL
                                : (snap.wpm_hist[i] >= 40) ? COL_GREEN : COL_CYAN;
                lv_obj_set_style_bg_color(dash_bars[i], bc, 0);
            }
        }

        /* Pulse mini abstract Sofle wings in top-right of LIVE WPM card */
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

        /* OLED-Parity Row 1: WPM/Peak/Keys | Kbd RGB + Brightness + Tier | Uptime */
        char kstr[10], buf[32];
        format_compact_keys(total_keys, kstr, sizeof(kstr));
        snprintf(buf, sizeof(buf), "W%u P%u K%s", (unsigned)snap.wpm_curr,
                 (unsigned)snap.wpm_peak, kstr);
        set_label_text_if_changed(pet_stat_l_lbl, buf);

        if (htel.rgb_ambient_on) {
            snprintf(buf, sizeof(buf), "R:%s %u%% %s", eff_s, (unsigned)htel.rgb_brightness,
                     pwr_tier);
        } else {
            snprintf(buf, sizeof(buf), "R:OFF %s", pwr_tier);
        }
        set_label_text_if_changed(pet_stat_m_lbl, buf);
        set_text_color_if_changed(pet_stat_m_lbl, htel.rgb_ambient_on ? COL_PURPLE : COL_MUTED, 0);

        snprintf(buf, sizeof(buf), "%02u:%02u", (unsigned)up_hrs, (unsigned)up_mins);
        set_label_text_if_changed(pet_stat_r_lbl, buf);

        /* OLED-Parity Row 2: Triple Live Progress Bars + Percentages (no theme names) */
        if (snap.pet_theme_auto) {
            snprintf(buf, sizeof(buf), "%s %u%%", thm_mode_tag, (unsigned)thm_pct);
        } else {
            snprintf(buf, sizeof(buf), "THM LCK");
        }
        set_label_text_if_changed(pet_thm_lbl, buf);
        set_bar_val_if_changed(pet_thm_bar, thm_pct);

        if (!oled_online) {
            snprintf(buf, sizeof(buf), "OLED --");
        } else if (htel.oled_auto_cycle) {
            snprintf(buf, sizeof(buf), "OLED %u%%", (unsigned)oled_pct);
        } else {
            snprintf(buf, sizeof(buf), "OLED LCK");
        }
        set_label_text_if_changed(pet_oled_lbl, buf);
        set_bar_val_if_changed(pet_oled_bar, oled_pct);

        snprintf(buf, sizeof(buf), "%s %u%%", slp_tag, (unsigned)slp_pct);
        set_label_text_if_changed(pet_slp_lbl, buf);
        set_bar_val_if_changed(pet_slp_bar, slp_pct);
    } else if (snap.page == SOFLE_DONGLE_PAGE_STAT) {
        uint8_t kpage_l = 0, kpage_r = 0, egaze = 0, emood = 0;
        bool kauto = false, krand = false, pleft = false, egg_on = false;
        int16_t pxw = 0;
        sofle_dongle_get_kbd_oled_state(&kpage_l, &kpage_r, &kauto, &krand, &egaze, &emood, &pxw,
                                        &pleft, &egg_on);

        bool ring_on = false, rail_on = false;
        uint8_t rmode = 0;
        sofle_dongle_led_get_ring_status(&ring_on, &rmode, &rail_on);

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

        char buf[52];
        if (snap.batt_peer_valid[0]) {
            snprintf(buf, sizeof(buf), "L %u%%", snap.batt_peer[0]);
            set_bar_val_if_changed(stat_l_bar, snap.batt_peer[0]);
        } else {
            snprintf(buf, sizeof(buf), "L WAIT");
            set_bar_val_if_changed(stat_l_bar, 0);
        }
        set_label_text_if_changed(stat_l_lbl, buf);
        lv_color_t lc_bat = batt_color(snap.batt_peer[0], snap.batt_peer_valid[0]);
        set_text_color_if_changed(stat_l_lbl, lc_bat, 0);
        set_bg_color_if_changed(stat_l_bar, lc_bat, LV_PART_INDICATOR);

        if (snap.batt_peer_valid[1]) {
            snprintf(buf, sizeof(buf), "R %u%%", snap.batt_peer[1]);
            set_bar_val_if_changed(stat_r_bar, snap.batt_peer[1]);
        } else {
            snprintf(buf, sizeof(buf), "R WAIT");
            set_bar_val_if_changed(stat_r_bar, 0);
        }
        set_label_text_if_changed(stat_r_lbl, buf);
        lv_color_t rc_bat = batt_color(snap.batt_peer[1], snap.batt_peer_valid[1]);
        set_text_color_if_changed(stat_r_lbl, rc_bat, 0);
        set_bg_color_if_changed(stat_r_bar, rc_bat, LV_PART_INDICATOR);

        snprintf(buf, sizeof(buf), "D %u%%", snap.batt_dongle);
        set_label_text_if_changed(stat_d_lbl, buf);
        set_bar_val_if_changed(stat_d_bar, snap.batt_dongle);
        set_bg_color_if_changed(stat_d_bar, batt_color(snap.batt_dongle, true), LV_PART_INDICATOR);

        snprintf(buf, sizeof(buf), "L%u %s", snap.layer_idx, snap.layer_name);
        set_label_text_if_changed(stat_layer_lbl, buf);

        const char *rtxt = ring_on ? sofle_dongle_ring_mode_name(rmode)
                                   : (snap.usb_powered ? "0mA" : "BAT-1LED");
        if (htel.rgb_ambient_on) {
            snprintf(buf, sizeof(buf), "KB:%s %u%% %s  R:%s", eff_s,
                     (unsigned)htel.rgb_brightness, pwr_tier, rtxt);
        } else {
            snprintf(buf, sizeof(buf), "KB:OFF %s  RING:%s", pwr_tier, rtxt);
        }
        set_label_text_if_changed(stat_rgb_lbl, buf);
        set_text_color_if_changed(stat_rgb_lbl,
                                  (snap.usb_powered && ring_on) ? COL_CYAN : COL_PURPLE, 0);

        if (!oled_online) {
            snprintf(buf, sizeof(buf), "OLED --");
        } else if (htel.oled_auto_cycle) {
            snprintf(buf, sizeof(buf), "OLED %u%% [%s]", (unsigned)oled_pct,
                     htel.oled_auto_random ? "RND" : "SEQ");
        } else {
            snprintf(buf, sizeof(buf), "OLED LOCK");
        }
        set_label_text_if_changed(stat_oled_lbl, buf);
        set_bar_val_if_changed(stat_oled_bar, oled_pct);

        snprintf(buf, sizeof(buf), "%s %u%%  %02d:%02d", slp_tag, (unsigned)slp_pct,
                 (int)(slp_rem_s / 60LL), (int)(slp_rem_s % 60LL));
        set_label_text_if_changed(stat_slp_lbl, buf);
        set_bar_val_if_changed(stat_slp_bar, slp_pct);
    } else if (snap.page == SOFLE_DONGLE_PAGE_VIBE) {
        const char *st = "READY";
        lv_color_t vc = COL_CYAN;
        switch (vsnap.state) {
        case SOFLE_VIBE_VOICE:
            st = "VOICE ON";
            vc = COL_CYAN;
            break;
        case SOFLE_VIBE_THINKING:
            st = "THINKING";
            vc = COL_BLUE;
            break;
        case SOFLE_VIBE_WAITING:
            st = "APPROVE?";
            vc = COL_AMBER;
            break;
        case SOFLE_VIBE_DONE:
            st = "DONE!";
            vc = COL_GREEN;
            break;
        case SOFLE_VIBE_ERROR:
            st = "SYS ERROR!";
            vc = COL_CORAL;
            break;
        default:
            st = "READY";
            vc = COL_MUTED;
            break;
        }

        /* Switch & animate 1984 Macintosh status icon */
        bool show_mac = (vsnap.state == SOFLE_VIBE_IDLE || vsnap.state == SOFLE_VIBE_DONE);
        set_obj_visible(vibe_mac_grp, show_mac);
        set_obj_visible(vibe_voice_grp, vsnap.state == SOFLE_VIBE_VOICE);
        set_obj_visible(vibe_think_grp, vsnap.state == SOFLE_VIBE_THINKING);
        set_obj_visible(vibe_wait_grp, vsnap.state == SOFLE_VIBE_WAITING);
        set_obj_visible(vibe_bomb_grp, vsnap.state == SOFLE_VIBE_ERROR);

        if (show_mac) {
            lv_color_t mc = (vsnap.state == SOFLE_VIBE_DONE) ? COL_GREEN : COL_CYAN;
            set_border_color_if_changed(vibe_mac_crt, mc, 0);
            set_bg_color_if_changed(vibe_mac_smile, mc, 0);
        } else if (vsnap.state == SOFLE_VIBE_VOICE) {
            for (int i = 0; i < 5; i++) {
                uint32_t ph = (snap.frame + (uint32_t)i * 3U) % 10U;
                uint32_t amp = (ph < 5U) ? ph : (9U - ph);
                int32_t bh = 10 + (int32_t)(amp * 8U);
                lv_obj_set_size(vibe_voice_bars[i], 6, bh);
                lv_obj_set_pos(vibe_voice_bars[i], 8 + i * 10, 32 - (bh / 2));
            }
        } else if (vsnap.state == SOFLE_VIBE_THINKING) {
            uint32_t active_dot = (snap.frame / 2U) % 4U;
            for (int i = 0; i < 4; i++) {
                lv_color_t dc = ((uint32_t)i == active_dot) ? COL_CYAN : COL_BORDER;
                set_bg_color_if_changed(vibe_think_dots[i], dc, 0);
                set_border_color_if_changed(vibe_think_dots[i], dc, 0);
            }
        } else if (vsnap.state == SOFLE_VIBE_WAITING) {
            bool pulse = ((snap.frame / 3U) % 2U) == 0U;
            set_text_color_if_changed(vibe_wait_bang, pulse ? COL_AMBER : COL_TEXT, 0);
        } else if (vsnap.state == SOFLE_VIBE_ERROR) {
            bool spark = ((snap.frame / 2U) % 2U) == 0U;
            set_bg_color_if_changed(vibe_bomb_spark, spark ? COL_AMBER : COL_CORAL, 0);
        }

        set_border_color_if_changed(vibe_card, vc, 0);
        set_border_color_if_changed(vibe_icon_box, vc, 0);
        set_border_color_if_changed(vibe_agent_pill, vc, 0);
        set_text_color_if_changed(vibe_agent_lbl, vc, 0);
        set_label_text_if_changed(vibe_agent_lbl, vsnap.agent);

        char qbuf[24];
        if (vsnap.run_count > 0U || vsnap.wait_count > 0U) {
            snprintf(qbuf, sizeof(qbuf), "R:%u W:%u", (unsigned)vsnap.run_count,
                     (unsigned)vsnap.wait_count);
        } else {
            snprintf(qbuf, sizeof(qbuf), vsnap.host_managed ? "SYNCED" : "LOCAL");
        }
        set_label_text_if_changed(vibe_queue_lbl, qbuf);

        uint32_t el = vsnap.elapsed_sec;
        if (vsnap.state == SOFLE_VIBE_THINKING && vsnap.updated_ms > 0) {
            int64_t dt_s = (now - vsnap.updated_ms) / 1000;
            if (dt_s > 0 && dt_s < 3600) {
                el += (uint32_t)dt_s;
            }
        }
        char tbuf[12];
        snprintf(tbuf, sizeof(tbuf), "%02u:%02u", (unsigned)(el / 60U), (unsigned)(el % 60U));
        set_label_text_if_changed(vibe_timer_lbl, tbuf);

        set_label_text_if_changed(vibe_state_lbl, st);
        set_text_color_if_changed(vibe_state_lbl, vc, 0);

        struct sofle_ext_font_info fi = {0};
#if IS_ENABLED(CONFIG_SOFLE_DONGLE_EXT_FONT)
        sofle_ext_font_get_info(&fi);
#endif
        const char *lmode = vsnap.usb_link ? "USB" : (vsnap.ble_link ? "BLE" : "LOCAL");
        char lbuf[28];
        snprintf(lbuf, sizeof(lbuf), "%s // %s", lmode, fi.font_valid ? "CJK16" : "ASCII");
        set_label_text_if_changed(vibe_link_lbl, lbuf);

        set_label_text_if_changed(vibe_title_lbl,
                                  vsnap.title[0] ? vsnap.title : "Sofle Vibe Console");
        set_label_text_if_changed(vibe_detail_lbl,
                                  vsnap.detail[0] ? vsnap.detail : "K1:OK K2:ESC K3:Voice K4:Page");

        int32_t pval = 0;
        if (vsnap.progress >= 0) {
            pval = vsnap.progress;
        } else if (vsnap.state == SOFLE_VIBE_THINKING) {
            pval = (int32_t)(((snap.frame * 6U) % 85U) + 15U);
        } else if (vsnap.state == SOFLE_VIBE_DONE) {
            pval = 100;
        } else if (vsnap.state == SOFLE_VIBE_WAITING || vsnap.state == SOFLE_VIBE_ERROR) {
            pval = (((snap.frame / 3U) % 2U) == 0U) ? 100 : 25;
        }
        set_bar_val_if_changed(vibe_prog_bar, pval);
        set_bg_color_if_changed(vibe_prog_bar, vc, LV_PART_INDICATOR);

        if (vsnap.state == SOFLE_VIBE_WAITING) {
            set_label_text_if_changed(vibe_hint_lbl, "K1:APPROVE  K2:ABORT  K4(HOLD):FOCUS");
            set_text_color_if_changed(vibe_hint_lbl, COL_AMBER, 0);
        } else if (vsnap.state == SOFLE_VIBE_ERROR) {
            set_label_text_if_changed(vibe_hint_lbl, "ERR! K2:ABORT  K4(HOLD):FOCUS WINDOW");
            set_text_color_if_changed(vibe_hint_lbl, COL_CORAL, 0);
        } else {
            set_label_text_if_changed(vibe_hint_lbl, "K1:OK/ALL  K2:ESC/^C  K3:MIC/MD  K4:PG/THM");
            set_text_color_if_changed(vibe_hint_lbl, COL_MUTED, 0);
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
            lv_color_t tac = toast_accent_color(snap.toast_l1);
            set_border_color_if_changed(toast_box, tac, 0);
            set_bg_color_if_changed(toast_pill, tac, 0);
            set_border_color_if_changed(toast_pill, tac, 0);
            set_label_text_if_changed(toast_lbl1, snap.toast_l1[0] ? snap.toast_l1 : "INFO");
            const lv_font_t *tf =
                str_has_non_ascii(snap.toast_l2) ? vibe_utf8_font() : &lv_font_montserrat_14;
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

void sofle_oled_notify_toast(const char *line1, const char *line2) {
    k_mutex_lock(&dui_lock, K_FOREVER);
    snprintf(dui.toast_l1, sizeof(dui.toast_l1), "%s", line1 ? line1 : "");
    snprintf(dui.toast_l2, sizeof(dui.toast_l2), "%s", line2 ? line2 : "");
    dui.toast_until_ms = k_uptime_get() + TOAST_MS;
    dui.last_activity_ms = k_uptime_get();
    reschedule_timer_locked(dui.last_activity_ms);
    bool ready = screen_ready;
    k_mutex_unlock(&dui_lock);
    if (ready) {
        k_work_submit_to_queue(zmk_display_work_q(), &dongle_ui_work);
    }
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
    if (ready) {
        k_work_submit_to_queue(zmk_display_work_q(), &dongle_ui_work);
    }
}

void sofle_dongle_screen_next_page(int8_t delta) {
    static const char *const page_names[SOFLE_DONGLE_PAGE_COUNT] = {
        "1/4 DASHBOARD", "2/4 DESK PET", "3/4 SOFLE MAP", "4/4 VIBE DECK",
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

    sofle_oled_notify_toast("THEME",
                            auto_cycle ? (auto_random ? "RAND 30S" : "SEQ 30S") : "LOCK");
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
        zmk_keymap_layer_index_t idx = zmk_keymap_highest_layer_active();
        zmk_keymap_layer_id_t id = zmk_keymap_layer_index_to_id(idx);
        const char *name = zmk_keymap_layer_name(id);
        dui.layer_idx = idx;
        snprintf(dui.layer_name, sizeof(dui.layer_name), "%s",
                 (name && name[0]) ? name : "LYR");
        k_mutex_unlock(&dui_lock);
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
