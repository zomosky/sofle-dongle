/*
 * Copyright (c) 2026 Sofle RGB v2.1 Improved — Sofle-Dongle v1 (Rev 2.2.1)
 * SPDX-License-Identifier: MIT
 *
 * 9x SK6812MINI-E 360-deg Perimeter Rainbow Ring + AO3401A Zero-Leakage Power Gate:
 *   - Data bus:   SPI2 MOSI = P0.11 (via 330R R_RGB_DIN -> LED1..LED9, 4 MHz GRB)
 *                 SPI2 SCK  = P1.11 (high-freq-safe NC dummy clock for nRF52840 SPIM2)
 *   - Power gate: P1.04 (active-LOW) -> Q_RGB (AO3401A P-MOSFET, 100k R_RGB_PU pull-up)
 *                 * When OFF: sends all-black frame (forces MOSI LOW -> zero ESD backfeed),
 *                   waits 120 us, releases P1.04 HIGH -> 0.000 mA quiescent current!
 *                 * When ON:  drives P1.04 LOW, waits 2 ms for VCC_RGB + SK6812 POR settle,
 *                   then streams SPI frame.
 *   - Physical clockwise ring order (LED1..LED9 = indices 0..8):
 *       [0] LED1 Top-Right Brow     (TOP, shines back into frosted CRT shell)
 *       [1] LED2 Mid-Right Flank    (TOP, beside SW_PWR)
 *       [2] LED3 Lower-Right Floppy (BOT, shines forward out SW1 Floppy seam)
 *       [3] LED4 Mid-Right Chin     (BOT, shines forward between K3 & SW1)
 *       [4] LED5 Bottom-Left Chin   (BOT, shines forward under K4)
 *       [5] LED6 Left Mac Badge     (BOT, shines forward out Macintosh rainbow badge)
 *       [6] LED7 Mid-Left Flank     (TOP, below USB-C recessed bay)
 *       [7] LED8 Top-Left Brow      (TOP, shines back into frosted CRT shell)
 *       [8] LED9 Top-Center Crown   (TOP, DOUT -> R_LED_EXP -> J_EXP.5)
 *   - Current safety: hard software cap (140 mA USB / 70 mA Battery) + 40% USB / 25% Battery
 *     brightness cap strictly protects the 300 mA ALPS SSSS811101 slide switch & ProMicro LDO.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <zephyr/device.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/led_strip.h>
#include <zephyr/init.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#if IS_ENABLED(CONFIG_SETTINGS)
#include <zephyr/settings/settings.h>
#endif

#include <dt-bindings/zmk/hid_indicators.h>
#include <zmk/activity.h>
#include <zmk/battery.h>
#if IS_ENABLED(CONFIG_ZMK_BLE)
#include <zmk/ble.h>
#include <zmk/events/ble_active_profile_changed.h>
#endif
#include <zmk/endpoints.h>
#include <zmk/event_manager.h>
#include <zmk/events/activity_state_changed.h>
#include <zmk/events/battery_state_changed.h>
#include <zmk/events/endpoint_changed.h>
#include <zmk/events/hid_indicators_changed.h>
#include <zmk/events/layer_state_changed.h>
#include <zmk/events/position_state_changed.h>
#include <zmk/keymap.h>
#if IS_ENABLED(CONFIG_USB_DEVICE_STACK)
#include <zmk/events/usb_conn_state_changed.h>
#include <zmk/usb.h>
#endif
#include <zmk/hid_indicators.h>
#include <zmk/workqueue.h>

#include <sofle_features.h>

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

static const char *const ring_mode_names[SOFLE_RING_MODE_COUNT] = {
    "RAINBOW", "MAC84", "COMET", "BREATHE", "THEME", "SOLID", "OFF",
};

const char *sofle_dongle_ring_mode_name(uint8_t mode) {
    return (mode < SOFLE_RING_MODE_COUNT) ? ring_mode_names[mode] : "OFF";
}

static const char *default_vibe_title(enum sofle_vibe_state state) {
    switch (state) {
    case SOFLE_VIBE_VOICE:
        return "VOICE ON";
    case SOFLE_VIBE_THINKING:
        return "THINKING";
    case SOFLE_VIBE_WAITING:
        return "APPROVE?";
    case SOFLE_VIBE_DONE:
        return "DONE!";
    case SOFLE_VIBE_ERROR:
        return "ERROR!";
    default:
        return "READY";
    }
}

#define DLED_TICK_MS        20U  /* 50 FPS Sofle-parity silky breathing / angular comet on USB */
#define DLED_BAT_TICK_MS    100U /* 10 FPS low-power beacon cadence on pure battery */
#define DLED_BAT_STATUS_IDX 5    /* LED6: Front-left Macintosh badge single-LED indicator */
#define DLED_CH_MAX_MA      18U  /* SK6812MINI-E: 18 mA/ch */
#define DLED_BRT_MIN        5U
#define DLED_BRT_MAX        100U
#define DLED_SPEED_MIN      1U
#define DLED_SPEED_MAX      5U

#define HAS_RING_STRIP DT_NODE_EXISTS(DT_NODELABEL(dongle_led_strip))
#define HAS_PWR_GATE   DT_NODE_EXISTS(DT_NODELABEL(rgb_pwr_gate))

#if HAS_RING_STRIP
#define RING_LEN DT_PROP(DT_NODELABEL(dongle_led_strip), chain_length)
static const struct device *const strip_dev = DEVICE_DT_GET(DT_NODELABEL(dongle_led_strip));
#else
#define RING_LEN 9
#endif

#if HAS_PWR_GATE
static const struct gpio_dt_spec pwr_gate = GPIO_DT_SPEC_GET(DT_NODELABEL(rgb_pwr_gate), gpios);
#endif

/* Physical angular position (0..359 deg) clockwise around Mini Macintosh for LED1..LED9 */
static const uint16_t ring_angle_deg[9] = {
    30,  /* [0] LED1 Top-Right Brow */
    100, /* [1] LED2 Mid-Right Flank */
    135, /* [2] LED3 Lower-Right Floppy */
    165, /* [3] LED4 Mid-Right Chin */
    200, /* [4] LED5 Bottom-Left Chin */
    230, /* [5] LED6 Left Mac Rainbow Badge */
    260, /* [6] LED7 Mid-Left USB-C Flank */
    325, /* [7] LED8 Top-Left Brow */
    0,   /* [8] LED9 Top-Center Crown */
};

/* Classic 1984 6-Color Apple Macintosh Rainbow palette */
static const struct led_rgb mac84_palette[6] = {
    {.r = 97,  .g = 187, .b = 70},  /* Apple Green */
    {.r = 253, .g = 184, .b = 39},  /* Apple Yellow */
    {.r = 245, .g = 130, .b = 31},  /* Apple Orange */
    {.r = 224, .g = 58,  .b = 62},  /* Apple Red */
    {.r = 150, .g = 61,  .b = 151}, /* Apple Purple */
    {.r = 0,   .g = 157, .b = 220}, /* Apple Blue */
};

/* Apple Quick-Wake liquid-rainbow palettes matching "hello." (0) & "你好" (1) */
static const struct led_rgb hello_wake_pal[6] = {
    {.r = 255, .g = 94,  .b = 126}, /* Coral Rose */
    {.r = 255, .g = 165, .b = 62},  /* Tangerine */
    {.r = 255, .g = 224, .b = 92},  /* Apple Gold */
    {.r = 52,  .g = 211, .b = 153}, /* Mint Emerald */
    {.r = 56,  .g = 189, .b = 248}, /* Electric Sky */
    {.r = 168, .g = 132, .b = 252}, /* Lavender */
};

static const struct led_rgb nihao_wake_pal[5] = {
    {.r = 56,  .g = 214, .b = 248}, /* Luminous Cyan */
    {.r = 52,  .g = 211, .b = 153}, /* Jade Emerald */
    {.r = 253, .g = 224, .b = 71},  /* Warm Gold */
    {.r = 251, .g = 113, .b = 133}, /* Blossom Coral */
    {.r = 192, .g = 132, .b = 252}, /* Silk Violet */
};

/* AI Companion Signature 4-Color Palettes (ZipZipPipe Gemini/Codex/Claude/Grok/DeepSeek) */
static const struct led_rgb comp_wake_pal[SOFLE_COMP_COUNT][4] = {
    /* 0: Gemini Star Cat — Indigo Blue, Starlight Cyan, Cosmic Violet, Pink-Gold Spark */
    {{99, 102, 241}, {56, 189, 248}, {192, 132, 252}, {244, 114, 182}},
    /* 1: Codex White Dragon — Celestial Ice Blue, Pure Silver-White, Crystal Lavender, Cyan */
    {{125, 211, 252}, {240, 246, 255}, {196, 181, 253}, {56, 189, 248}},
    /* 2: Claude Daisy Lady — Terracotta Orange, Daisy Gold, Warm Amber, Soft Cream */
    {{234, 115, 61}, {251, 191, 36}, {253, 224, 71}, {255, 236, 200}},
    /* 3: Grok Gothic Rebel — Vampire Crimson, Blonde Gold, Ruby Spark, Stark Silver */
    {{244, 63, 94}, {251, 191, 36}, {225, 29, 72}, {248, 250, 252}},
    /* 4: DeepSeek Whale Maid — Ocean Cobalt, Bioluminescent Cyan, Seafoam Pearl, Abyssal Blue */
    {{77, 107, 254}, {56, 189, 248}, {186, 230, 253}, {30, 64, 175}},
};

struct dongle_led_state {
    bool awake;
    bool deep_sleep;
    bool usb_powered;
    bool caps_on;
    int64_t caps_flash_start_ms;
    int64_t caps_flash_until_ms;
    uint8_t battery_pct;

    /* Live host connection & layer state (1:1 color language w/ Sofle keyboard RGB!) */
    bool is_usb_transport;
    uint8_t bt_profile;
    bool bt_connected;
    bool bt_bonded;
    uint8_t active_layer;
    int64_t dev_ind_start_ms;
    int64_t dev_ind_until_ms;
    int64_t typing_start_ms;
    int64_t typing_until_ms;

    /* 9-LED Rainbow Ring ambient control + Sofle-parity user prefs & theme sync */
    bool ring_usb_enabled;
    bool ring_bat_enabled;
    uint8_t ring_mode;       /* enum sofle_dongle_ring_mode */
    uint8_t last_on_mode;
    uint8_t ring_brightness; /* 5..100% perceptual user brightness (default 35%) */
    uint16_t ring_hue;       /* 0..359 deg user hue for BREATHE / COMET / SOLID */
    uint8_t ring_speed;      /* 1..5 animation speed (default 3) */
    uint16_t phase16;        /* Continuous 0..65535 breathing phase accumulator */
    uint16_t flow16;         /* Continuous 0..65535 angular orbit phase accumulator */
    int64_t last_phase_ms;
    uint8_t theme_id;
    struct led_rgb theme_accent;
    struct led_rgb theme_border;
    bool theme_on_pet;

    /* Dedicated Vibe Coding Mode AI Companion aura sync */
    bool coding_mode;
    uint8_t coding_comp;
    struct led_rgb coding_accent;
    struct led_rgb coding_border;

    /* Synchronized Boot / Apple Quick-Wake ("hello." / "你好") rainbow halo sweep */
    uint8_t wake_style;
    int64_t wake_start_ms;
    int64_t wake_until_ms;

    /* Channel-switch sweep pulse */
    struct led_rgb ch_color;
    int64_t ch_until_ms;

    /* Spatial keypress pulse (K1..K4) — smooth cosine attack + quadratic melt */
    uint8_t key_idx;
    struct led_rgb key_color;
    int64_t key_start_ms;
    int64_t key_until_ms;

    /* Brief notification pulse (new Vibe alert / host TOAST) */
    struct led_rgb notify_color;
    int64_t notify_start_ms;
    int64_t notify_until_ms;

    /* Vibe Coding status state (local + rich USB/BLE host multi-agent push) */
    enum sofle_vibe_state vibe_state;
    int64_t vibe_until_ms; /* 0 = persistent until cleared */
    char vibe_agent[12];
    char vibe_title[48];
    char vibe_detail[80];
    uint8_t vibe_run_count;
    uint8_t vibe_wait_count;
    uint32_t vibe_elapsed_sec;
    int8_t vibe_progress;
    bool vibe_host_managed;
    bool vibe_via_ble;
    int64_t vibe_updated_ms;

    /* Hardware power-gate, temporal slew smoother & frame cache */
    bool rail_on;
    bool hw_initialized;
    bool smooth_valid;
    struct led_rgb smooth_pixels[RING_LEN];
    struct led_rgb last_pixels[RING_LEN];
};

static struct dongle_led_state dled = {
    .awake = true,
    .deep_sleep = false,
    .usb_powered = false,
    .caps_on = false,
    .battery_pct = 100,
    .ring_usb_enabled = (CONFIG_SOFLE_DONGLE_RING_DEFAULT_MODE != SOFLE_RING_OFF),
    .ring_bat_enabled = IS_ENABLED(CONFIG_SOFLE_DONGLE_RING_BAT_AMBIENT),
    .ring_mode = CONFIG_SOFLE_DONGLE_RING_DEFAULT_MODE,
    .last_on_mode = (CONFIG_SOFLE_DONGLE_RING_DEFAULT_MODE != SOFLE_RING_OFF)
                        ? CONFIG_SOFLE_DONGLE_RING_DEFAULT_MODE
                        : SOFLE_RING_THEME,
    .ring_brightness = CONFIG_SOFLE_DONGLE_LED_DEFAULT_BRT_PCT,
    .ring_hue = CONFIG_SOFLE_DONGLE_LED_DEFAULT_HUE,
    .ring_speed = CONFIG_SOFLE_DONGLE_LED_DEFAULT_SPEED,
    .phase16 = 0,
    .flow16 = 0,
    .last_phase_ms = 0,
    .is_usb_transport = true,
    .theme_accent = {.r = 56, .g = 189, .b = 248},
    .theme_border = {.r = 48, .g = 90, .b = 160},
    .theme_on_pet = true,
    .vibe_state = SOFLE_VIBE_IDLE,
    .vibe_agent = "LOCAL",
    .vibe_title = "READY",
    .vibe_detail = "",
    .vibe_progress = -1,
    .rail_on = false,
    .hw_initialized = false,
};

static K_MUTEX_DEFINE(dled_lock);
static void dled_schedule_locked(void);

/* ============================================================================
 * Flash NVS Persistence (sofle_dled/prefs) — runs on lowprio workqueue
 * ============================================================================ */
#if IS_ENABLED(CONFIG_SETTINGS)
struct dled_saved_prefs {
    uint8_t ver;
    uint8_t ring_mode;
    uint8_t last_on_mode;
    uint8_t brightness;
    uint16_t hue;
    uint8_t speed;
    uint8_t usb_enabled;
    uint8_t bat_enabled;
    uint8_t pad[3];
};

static struct dled_saved_prefs last_saved_dled;
static bool has_saved_dled;

static void dled_build_prefs_locked(struct dled_saved_prefs *out) {
    memset(out, 0, sizeof(*out));
    out->ver = 1U;
    out->ring_mode = dled.ring_mode % SOFLE_RING_MODE_COUNT;
    out->last_on_mode = (dled.last_on_mode < SOFLE_RING_OFF) ? dled.last_on_mode : SOFLE_RING_THEME;
    out->brightness = CLAMP(dled.ring_brightness, DLED_BRT_MIN, DLED_BRT_MAX);
    out->hue = dled.ring_hue % 360U;
    out->speed = CLAMP(dled.ring_speed, DLED_SPEED_MIN, DLED_SPEED_MAX);
    out->usb_enabled = dled.ring_usb_enabled ? 1U : 0U;
    out->bat_enabled = dled.ring_bat_enabled ? 1U : 0U;
}

static void dled_save_work_fn(struct k_work *work) {
    ARG_UNUSED(work);
    struct dled_saved_prefs prefs;
    k_mutex_lock(&dled_lock, K_FOREVER);
    dled_build_prefs_locked(&prefs);
    k_mutex_unlock(&dled_lock);

    if (!has_saved_dled || memcmp(&prefs, &last_saved_dled, sizeof(prefs)) != 0) {
        if (settings_save_one("sofle_dled/prefs", &prefs, sizeof(prefs)) == 0) {
            last_saved_dled = prefs;
            has_saved_dled = true;
        }
    }
}
static K_WORK_DELAYABLE_DEFINE(dled_save_work, dled_save_work_fn);

static void dled_queue_save(void) {
    k_work_reschedule_for_queue(zmk_workqueue_lowprio_work_q(), &dled_save_work,
                                K_MSEC(CONFIG_ZMK_SETTINGS_SAVE_DEBOUNCE));
}

void sofle_dongle_led_flush_save(void) {
    if (k_work_delayable_is_pending(&dled_save_work)) {
        k_work_cancel_delayable(&dled_save_work);
    }
    dled_save_work_fn(NULL);
}

static int dled_settings_set(const char *name, size_t len, settings_read_cb read_cb,
                             void *cb_arg) {
    const char *next;
    if (settings_name_steq(name, "prefs", &next) && !next &&
        len == sizeof(struct dled_saved_prefs)) {
        struct dled_saved_prefs p;
        if (read_cb(cb_arg, &p, sizeof(p)) == (ssize_t)sizeof(p) && p.ver == 1U) {
            k_mutex_lock(&dled_lock, K_FOREVER);
            dled.ring_mode = p.ring_mode % SOFLE_RING_MODE_COUNT;
            dled.last_on_mode =
                (p.last_on_mode < SOFLE_RING_OFF) ? p.last_on_mode : SOFLE_RING_THEME;
            dled.ring_brightness = CLAMP(p.brightness, DLED_BRT_MIN, DLED_BRT_MAX);
            dled.ring_hue = p.hue % 360U;
            dled.ring_speed = CLAMP(p.speed, DLED_SPEED_MIN, DLED_SPEED_MAX);
            dled.ring_usb_enabled = (p.usb_enabled != 0U);
            dled.ring_bat_enabled = (p.bat_enabled != 0U);
            last_saved_dled = p;
            has_saved_dled = true;
            dled_schedule_locked();
            k_mutex_unlock(&dled_lock);
            return 0;
        }
    }
    return -ENOENT;
}

SETTINGS_STATIC_HANDLER_DEFINE(sofle_dled, "sofle_dled", NULL, dled_settings_set, NULL, NULL);
#else
static inline void dled_queue_save(void) {}
void sofle_dongle_led_flush_save(void) {}
#endif

/* ============================================================================
 * Sofle-Parity 16-bit Raised-Cosine & Perceptual Gamma Curves (50 FPS Silky)
 *   - Eliminates triangle-wave V-bounces & logarithmic dark-end stepping
 * ============================================================================ */
static uint8_t dled_sin8(uint8_t x) {
    static const uint8_t qsin[65] = {
          0,   3,   6,   9,  12,  16,  19,  22,  25,  28,  31,  34,  37,  40,  43,  46,
         49,  51,  54,  57,  60,  63,  65,  68,  71,  73,  76,  78,  81,  83,  85,  88,
         90,  92,  94,  96,  98, 100, 102, 104, 106, 107, 109, 111, 112, 113, 115, 116,
        117, 118, 120, 121, 122, 122, 123, 124, 125, 125, 126, 126, 126, 127, 127, 127,
        127,
    };
    uint8_t idx = x & 0x3FU;
    uint8_t quad = (x >> 6) & 0x03U;
    switch (quad) {
    case 0:
        return (uint8_t)(128U + qsin[idx]);
    case 1:
        return (uint8_t)(128U + qsin[64U - idx]);
    case 2:
        return (uint8_t)(128U - qsin[idx]);
    default:
        return (uint8_t)(128U - qsin[64U - idx]);
    }
}

static inline uint8_t dled_cos8(uint8_t x) { return dled_sin8((uint8_t)(x + 64U)); }

/* 16-bit interpolated raised-cosine (0 at 0 -> 65535 at 32768 -> 0 at 65535) */
static uint16_t dled_raised_cos16(uint16_t phase16) {
    uint8_t hi = (uint8_t)(phase16 >> 8);
    uint8_t lo = (uint8_t)(phase16 & 0xFFU);
    uint32_t c0 = 255U - (uint32_t)dled_cos8(hi);
    uint32_t c1 = 255U - (uint32_t)dled_cos8((uint8_t)(hi + 1U));
    uint32_t interp = (c0 * (256U - lo) + c1 * lo);
    return (uint16_t)MIN(65535U, interp + (interp >> 8));
}

/* Perceptual ~gamma 1.9 curve (20% linear + 80% quadratic) for silky breathing envelopes */
static inline uint8_t dled_gamma8(uint8_t v) {
    if (v == 0U) {
        return 0U;
    }
    uint32_t g = ((uint32_t)v * 20U + (((uint32_t)v * (uint32_t)v) / 255U) * 80U) / 100U;
    return (uint8_t)((g == 0U) ? 1U : g);
}

/* Smooth C1-continuous raised-cosine wave over [min_v..max_v] (replaces jerky triangle wave) */
static uint8_t dled_cos_wave(int64_t now_ms, uint32_t period_ms, uint8_t min_v, uint8_t max_v) {
    if (period_ms == 0U || max_v <= min_v) {
        return min_v;
    }
    uint32_t rem = (uint32_t)((uint64_t)MAX(0LL, now_ms) % period_ms);
    uint16_t ph16 = (uint16_t)(((uint64_t)rem * 65536ULL) / period_ms);
    uint16_t rc = dled_raised_cos16(ph16);
    return (uint8_t)(min_v + (((uint32_t)(max_v - min_v) * (uint32_t)rc + 32768U) >> 16));
}

/* Smooth anti-strobe pulse envelope (0..255): cosine fade-in + quadratic/cosine fade-out */
static uint8_t dled_pulse_env(int64_t now, int64_t start, int64_t until,
                              uint32_t attack_ms, uint32_t release_ms) {
    if (now < start || now >= until || until <= start) {
        return 0U;
    }
    uint32_t el = (uint32_t)(now - start);
    uint32_t rem = (uint32_t)(until - now);
    uint8_t env = 255U;
    if (attack_ms > 0U && el < attack_ms) {
        uint16_t ph = (uint16_t)(((uint64_t)el * 32768ULL) / attack_ms);
        env = (uint8_t)(dled_raised_cos16(ph) >> 8);
    }
    if (release_ms > 0U && rem < release_ms) {
        uint32_t lin = (rem * 255U) / release_ms;
        uint8_t rel = (uint8_t)((lin * lin + 127U) / 255U);
        if (rel < env) {
            env = rel;
        }
    }
    return env;
}

/* Gentle asymmetric per-channel temporal slew filter (prevents ANY hard strobe on USB!) */
static inline uint8_t dled_slew_ch(uint8_t cur, uint8_t tgt) {
    if (cur == tgt) {
        return tgt;
    }
    if (tgt > cur) {
        uint8_t d = (uint8_t)(tgt - cur);
        uint8_t step = (uint8_t)((d + 2U) / 3U); /* ~33%/tick -> ~100 ms silky glow-up */
        return (uint8_t)(cur + MAX(1U, step));
    } else {
        uint8_t d = (uint8_t)(cur - tgt);
        uint8_t step = (uint8_t)((d + 3U) / 4U); /* ~25%/tick -> ~140 ms velvety fade-down */
        return (uint8_t)(cur - MAX(1U, step));
    }
}

static struct led_rgb hsv_to_rgb(uint16_t h_deg, uint8_t s_255, uint8_t v_255) {
    struct led_rgb out = {0, 0, 0};
    if (v_255 == 0) {
        return out;
    }
    if (s_255 == 0) {
        out.r = v_255;
        out.g = v_255;
        out.b = v_255;
        return out;
    }
    uint16_t h = h_deg % 360U;
    uint8_t region = (uint8_t)(h / 60U);
    uint8_t rem = (uint8_t)(((uint32_t)(h % 60U) * 255U) / 60U);

    uint8_t p = (uint8_t)(((uint32_t)v_255 * (255U - s_255)) / 255U);
    uint8_t q = (uint8_t)(((uint32_t)v_255 * (255U - (((uint32_t)s_255 * rem) / 255U))) / 255U);
    uint8_t t = (uint8_t)(((uint32_t)v_255 * (255U - (((uint32_t)s_255 * (255U - rem)) / 255U))) /
                          255U);

    switch (region) {
    case 0:
        out.r = v_255;
        out.g = t;
        out.b = p;
        break;
    case 1:
        out.r = q;
        out.g = v_255;
        out.b = p;
        break;
    case 2:
        out.r = p;
        out.g = v_255;
        out.b = t;
        break;
    case 3:
        out.r = p;
        out.g = q;
        out.b = v_255;
        break;
    case 4:
        out.r = t;
        out.g = p;
        out.b = v_255;
        break;
    default:
        out.r = v_255;
        out.g = p;
        out.b = q;
        break;
    }
    return out;
}

static inline struct led_rgb scale_rgb(struct led_rgb c, uint8_t pct) {
    struct led_rgb o = {
        .r = (uint8_t)(((uint32_t)c.r * pct) / 100U),
        .g = (uint8_t)(((uint32_t)c.g * pct) / 100U),
        .b = (uint8_t)(((uint32_t)c.b * pct) / 100U),
    };
    return o;
}

static inline struct led_rgb lerp_led_rgb(struct led_rgb a, struct led_rgb b, uint8_t t, uint8_t tmax) {
    if (tmax == 0U || t == 0U) {
        return a;
    }
    if (t >= tmax) {
        return b;
    }
    struct led_rgb o = {
        .r = (uint8_t)((int32_t)a.r + (((int32_t)b.r - (int32_t)a.r) * (int32_t)t) / (int32_t)tmax),
        .g = (uint8_t)((int32_t)a.g + (((int32_t)b.g - (int32_t)a.g) * (int32_t)t) / (int32_t)tmax),
        .b = (uint8_t)((int32_t)a.b + (((int32_t)b.b - (int32_t)a.b) * (int32_t)t) / (int32_t)tmax),
    };
    return o;
}

static inline struct led_rgb rgb24_to_led(uint32_t hex) {
    struct led_rgb o = {
        .r = (uint8_t)((hex >> 16) & 0xFFU),
        .g = (uint8_t)((hex >> 8) & 0xFFU),
        .b = (uint8_t)(hex & 0xFFU),
    };
    return o;
}

/* Soft keyboard-parity connection status color (smooth cosine, ZERO epileptic strobe!) */
static struct led_rgb conn_status_color_locked(int64_t now, bool *lit_out) {
    *lit_out = true;
    if (dled.is_usb_transport) {
        return (struct led_rgb){185, 165, 120}; /* USB: soft warm Macintosh cream (non-glaring) */
    }
    if (dled.bt_connected) {
        return (struct led_rgb){16, 205, 85}; /* BT Connected: calm emerald green */
    }
    if (dled.bt_bonded) {
        /* BT Bonded (reconnecting): silky 1.6s ice-blue cosine breath instead of harsh blink */
        uint8_t v = dled_gamma8(dled_cos_wave(now, 1600U, 36, 235));
        return (struct led_rgb){0, (uint8_t)((v * 130U) / 255U), v};
    }
    /* BT Open / Advertising (waiting to pair): silky 1.4s cyan <-> violet cosine crossfade */
    uint8_t mix = dled_cos_wave(now, 1400U, 0, 255);
    return lerp_led_rgb((struct led_rgb){0, 200, 220}, (struct led_rgb){180, 30, 195}, mix, 255U);
}

/* Keyboard-parity layer accent color (identical to sofle_rgb_engine.c!) */
static struct led_rgb layer_status_color(uint8_t layer) {
    switch (layer) {
    case 1:
        return (struct led_rgb){0, 230, 235}; /* Layer 1 FUNC: Cyan */
    case 2:
        return (struct led_rgb){255, 150, 0}; /* Layer 2 RAISE: Amber */
    default:
        return (struct led_rgb){215, 45, 255}; /* Layer 3+ ADJUST: Violet */
    }
}

static bool ambient_active_locked(void) {
    if (dled.deep_sleep || dled.ring_mode == SOFLE_RING_OFF) {
        return false;
    }
    if (dled.usb_powered) {
        return dled.ring_usb_enabled;
    }
    return dled.awake && dled.ring_bat_enabled;
}

static bool is_bat_eco_locked(void) {
    return !dled.usb_powered && !dled.ring_bat_enabled;
}

static bool dled_needs_timer_locked(int64_t now) {
    if (dled.deep_sleep) {
        return false;
    }
    if (!dled.awake && !dled.usb_powered) {
        return false;
    }
    if (ambient_active_locked()) {
        return true;
    }
    if (now < dled.wake_until_ms || now < dled.dev_ind_until_ms ||
        now < dled.ch_until_ms || now < dled.key_until_ms ||
        now < dled.notify_until_ms || now < dled.caps_flash_until_ms ||
        now < dled.typing_until_ms) {
        return true;
    }
    if (!dled.is_usb_transport && !dled.bt_connected) {
        return true;
    }
    if (dled.caps_on && !is_bat_eco_locked()) {
        return true;
    }
    if (!dled.usb_powered && dled.battery_pct <= 15U) {
        return true;
    }
    if (dled.vibe_state != SOFLE_VIBE_IDLE) {
        /* On pure-battery ECO, steady single-LED VOICE needs 0 periodic wakeups! */
        if (is_bat_eco_locked() && dled.vibe_state == SOFLE_VIBE_VOICE) {
            return false;
        }
        return true;
    }
    return false;
}

static uint32_t dled_timer_period_locked(int64_t now) {
    if (is_bat_eco_locked() && now >= dled.wake_until_ms && now >= dled.dev_ind_until_ms &&
        now >= dled.key_until_ms && now >= dled.notify_until_ms &&
        now >= dled.ch_until_ms && now >= dled.caps_flash_until_ms) {
        return DLED_BAT_TICK_MS;
    }
    return DLED_TICK_MS;
}

static void dled_render_work_fn(struct k_work *work);
static K_WORK_DEFINE(dled_render_work, dled_render_work_fn);

static void dled_timer_cb(struct k_timer *timer) {
    ARG_UNUSED(timer);
    k_work_submit_to_queue(zmk_workqueue_lowprio_work_q(), &dled_render_work);
}
static K_TIMER_DEFINE(dled_timer, dled_timer_cb, NULL);

static void dled_schedule_locked(void) {
    int64_t now = k_uptime_get();
    k_work_submit_to_queue(zmk_workqueue_lowprio_work_q(), &dled_render_work);
    if (dled_needs_timer_locked(now)) {
        uint32_t per = dled_timer_period_locked(now);
        k_timer_start(&dled_timer, K_MSEC(per), K_MSEC(per));
    }
}

/* Safely push pixels to SPI2 SK6812MINI-E chain with strict AO3401A power-gate sequencing */
static void dled_hw_apply(const struct led_rgb *pixels, bool any_lit, bool *rail_on_io) {
    static const struct led_rgb zeros[RING_LEN] = {0};

#if HAS_RING_STRIP
    if (!device_is_ready(strip_dev)) {
        return;
    }
#endif

    if (!any_lit) {
        if (*rail_on_io) {
#if HAS_RING_STRIP
            /* Shift all-black frame so SPI2 MOSI (P0.11) settles LOW (0V) -> zero ESD backfeed */
            (void)led_strip_update_rgb(strip_dev, (struct led_rgb *)zeros, RING_LEN);
            k_usleep(120);
#endif
#if HAS_PWR_GATE
            if (device_is_ready(pwr_gate.port)) {
                (void)gpio_pin_set_dt(&pwr_gate, 0); /* Inactive = P1.04 HIGH -> Q_RGB OFF (0.000 mA) */
            }
#endif
            *rail_on_io = false;
        }
        return;
    }

    if (!*rail_on_io) {
#if HAS_PWR_GATE
        if (device_is_ready(pwr_gate.port)) {
            (void)gpio_pin_set_dt(&pwr_gate, 1); /* Active = P1.04 LOW -> Q_RGB ON (VCC_RGB = 3.3V) */
            k_msleep(2); /* Let C5/C6 (200 nF) & 9x SK6812MINI-E POR settle cleanly */
        }
#endif
        *rail_on_io = true;
    }

#if HAS_RING_STRIP
    (void)led_strip_update_rgb(strip_dev, (struct led_rgb *)pixels, RING_LEN);
#else
    ARG_UNUSED(pixels);
#endif
}

static void dled_render_work_fn(struct k_work *work) {
    ARG_UNUSED(work);
    int64_t now = k_uptime_get();
    struct led_rgb px[RING_LEN];
    memset(px, 0, sizeof(px));

    /* Fetch keyboard hub RGB telemetry BEFORE acquiring dled_lock (zero lock-order cycle) */
    struct sofle_dongle_hub_telemetry htel;
    sofle_dongle_get_hub_telemetry(&htel);

    k_mutex_lock(&dled_lock, K_FOREVER);

    /* Auto-expire timed Vibe states (e.g., DONE after 5s) */
    enum sofle_vibe_state expired_prev = SOFLE_VIBE_IDLE;
    bool did_expire = false;
    if (dled.vibe_until_ms > 0 && now >= dled.vibe_until_ms) {
        expired_prev = dled.vibe_state;
        dled.vibe_state = SOFLE_VIBE_IDLE;
        dled.vibe_until_ms = 0;
        dled.vibe_progress = -1;
        snprintf(dled.vibe_title, sizeof(dled.vibe_title), "READY");
        dled.vibe_detail[0] = '\0';
        did_expire = true;
    }

    /* Advance continuous speed-scaled 16-bit phase accumulators smoothly */
    if (dled.last_phase_ms == 0 || now < dled.last_phase_ms) {
        dled.last_phase_ms = now;
    } else {
        uint32_t dt_ms = (uint32_t)MIN(200LL, now - dled.last_phase_ms);
        dled.last_phase_ms = now;
        /* Calm MacBook-grade breath periods (speed 1..5): ~8.2s / 6.0s / 4.6s (default) / 3.3s / 2.2s */
        static const uint16_t breath_rate[5] = {8, 11, 14, 20, 30};
        /* Silky 360-deg angular orbit periods (speed 1..5): ~4.7s / 3.3s / 2.3s / 1.6s / 1.1s */
        static const uint16_t flow_rate[5] = {14, 20, 28, 40, 58};
        uint8_t sidx = (uint8_t)(CLAMP(dled.ring_speed, DLED_SPEED_MIN, DLED_SPEED_MAX) - 1U);
        dled.phase16 = (uint16_t)(dled.phase16 + (uint16_t)(dt_ms * breath_rate[sidx]));
        dled.flow16 = (uint16_t)(dled.flow16 + (uint16_t)(dt_ms * flow_rate[sidx]));
    }

    uint8_t brt_cap = dled.usb_powered ? CONFIG_SOFLE_DONGLE_LED_USB_CAP_PCT
                                       : CONFIG_SOFLE_DONGLE_LED_BAT_CAP_PCT;
    uint16_t ma_cap = dled.usb_powered ? CONFIG_SOFLE_DONGLE_LED_USB_MAX_MA
                                       : CONFIG_SOFLE_DONGLE_LED_BAT_MAX_MA;

    /* USB 10-min shallow idle dims smoothly to 45% of active level (never cuts off on USB) */
    if (dled.usb_powered && !dled.awake) {
        brt_cap = MAX(8U, (uint8_t)((brt_cap * 45U) / 100U));
    }

    bool can_light = !dled.deep_sleep && (dled.awake || dled.usb_powered);
    bool bat_eco = is_bat_eco_locked();
    bool use_single_scale = false;
    bool wake_active = (now < dled.wake_until_ms && dled.wake_until_ms > dled.wake_start_ms);

    /* 16x sub-LSB fractional RGB target for 0 Hz spatial sub-stepping in BREATHE & SOLID */
    uint32_t sublsb_mask = 0UL;
    uint32_t sublsb_r16 = 0U;
    uint32_t sublsb_g16 = 0U;
    uint32_t sublsb_b16 = 0U;
    uint8_t sublsb_dim_pct = 100U;

    if (can_light && wake_active) {
        /* =====================================================================
         * SYNCHRONIZED BOOT / APPLE QUICK-WAKE / AI SWITCH HALO SWEEP:
         *   Sub-LED angular-interpolated liquid wave with soft cosine fade-in/out
         *   capped at 75% peak so companion switching never flares harshly!
         * ===================================================================== */
        int64_t w_el = MAX(0LL, now - dled.wake_start_ms);
        int64_t w_tot = MAX(1LL, dled.wake_until_ms - dled.wake_start_ms);
        uint32_t atk = (uint32_t)MIN(240LL, w_tot / 3LL);
        uint32_t rel = (uint32_t)MIN(380LL, w_tot / 2LL);
        uint8_t env255 = dled_pulse_env(now, dled.wake_start_ms, dled.wake_until_ms, atk, rel);
        uint8_t env_pct = (uint8_t)(((uint32_t)env255 * 75U + 127U) / 255U);
        const struct led_rgb *wpal;
        uint8_t wpal_n;
        if (dled.wake_style >= 3U && dled.wake_style < (3U + SOFLE_COMP_COUNT)) {
            wpal = comp_wake_pal[dled.wake_style - 3U];
            wpal_n = 4U;
        } else if (dled.wake_style == 2U) {
            wpal = mac84_palette;
            wpal_n = 6U;
        } else if (dled.wake_style == 1U) {
            wpal = nihao_wake_pal;
            wpal_n = 5U;
        } else {
            wpal = hello_wake_pal;
            wpal_n = 6U;
        }
        uint16_t head_deg = (uint16_t)(((w_el * 720LL) / w_tot) % 360LL);
        for (int i = 0; i < RING_LEN; i++) {
            uint16_t ang = (i < (int)ARRAY_SIZE(ring_angle_deg)) ? ring_angle_deg[i] : 0U;
            uint16_t dist = (head_deg + 360U - ang) % 360U;
            uint8_t tail = (dist < 180U)
                               ? (uint8_t)(38U + ((180U - dist) * 62U) / 180U)
                               : 38U;
            struct led_rgb c = wpal[(i + (int)(w_el / 260LL)) % wpal_n];
            px[i] = scale_rgb(c, (uint8_t)(((uint32_t)tail * env_pct) / 100U));
        }
    } else if (can_light && bat_eco) {
        /* =====================================================================
         * PURE-BATTERY ECO MODE (Unplugged from USB):
         *   1. Idle -> 0.000 mA (AO3401A power gate strictly OFF).
         *   2. Persistent states (Vibe / BLE Pairing / Caps / Layer / Low-Batt) ->
         *      SINGLE low-brightness LED6 (front-left Macintosh badge, index 5) at 12% cap,
         *      with AO3401A cut off (0.000 mA) during dark gaps of periodic beacons!
         *   3. Keypresses / Notifications / Channel-switch -> brief front-chin flash,
         *      then immediately returns to single-LED status or 0.000 mA.
         * ===================================================================== */
        bool has_transient = (now < dled.key_until_ms) || (now < dled.notify_until_ms) ||
                             (now < dled.ch_until_ms) || (now < dled.dev_ind_until_ms) ||
                             (now < dled.caps_flash_until_ms);

        /* A. Single-LED low-brightness status indicator on LED6 (index 5) */
        if (!has_transient && RING_LEN > DLED_BAT_STATUS_IDX) {
            use_single_scale = true;
            if (dled.vibe_state != SOFLE_VIBE_IDLE) {
                switch (dled.vibe_state) {
                case SOFLE_VIBE_VOICE:
                    px[DLED_BAT_STATUS_IDX] = (struct led_rgb){0, 225, 235};
                    break;
                case SOFLE_VIBE_THINKING: {
                    uint32_t ph = (uint32_t)(now % 2400U);
                    if (ph < 420U) {
                        uint8_t v = (ph < 210U) ? (uint8_t)(80U + (ph * 175U) / 210U)
                                                : (uint8_t)(80U + ((420U - ph) * 175U) / 210U);
                        px[DLED_BAT_STATUS_IDX] = (struct led_rgb){(uint8_t)(v / 8U),
                                                                   (uint8_t)(v / 3U), v};
                    }
                    break;
                }
                case SOFLE_VIBE_WAITING: {
                    uint32_t ph = (uint32_t)(now % 2000U);
                    if ((ph < 200U) || (ph >= 320U && ph < 520U)) {
                        px[DLED_BAT_STATUS_IDX] = (struct led_rgb){255, 150, 0};
                    }
                    break;
                }
                case SOFLE_VIBE_ERROR: {
                    if ((now % 1200) < 240) {
                        px[DLED_BAT_STATUS_IDX] = (struct led_rgb){255, 24, 24};
                    }
                    break;
                }
                case SOFLE_VIBE_DONE:
                default:
                    break;
                }
            } else if (!dled.is_usb_transport && !dled.bt_connected) {
                /* Keyboard-parity BLE reconnecting / pairing beacon (250ms ON / 2150ms 0.000mA OFF) */
                uint32_t ph = (uint32_t)(now % 2400U);
                if (ph < 260U) {
                    px[DLED_BAT_STATUS_IDX] = dled.bt_bonded
                                                  ? (struct led_rgb){0, 130, 255}
                                                  : ((ph < 130U) ? (struct led_rgb){0, 235, 250}
                                                                 : (struct led_rgb){230, 20, 205});
                }
            } else if (dled.caps_on) {
                /* Steady ultra-low rose-crimson dot on LED6 while Caps Lock is active */
                px[DLED_BAT_STATUS_IDX] = (struct led_rgb){245, 26, 40};
            } else if (dled.active_layer > 0U) {
                /* Keyboard-parity layer accent on LED6 while holding FUNC/RAISE/ADJUST */
                px[DLED_BAT_STATUS_IDX] = layer_status_color(dled.active_layer);
            } else if (dled.battery_pct <= 15U && (now % 6000) < 350) {
                px[DLED_BAT_STATUS_IDX] = (struct led_rgb){220, 0, 0};
            }
        }

        /* B. Brief Notification Flash (front-chin LED4/LED5/LED6 only, ~1.6 s) */
        if (now < dled.notify_until_ms && RING_LEN >= 6) {
            uint32_t rem = (uint32_t)(dled.notify_until_ms - now);
            uint8_t env = (rem < 400U) ? (uint8_t)((rem * 100U) / 400U) : 100U;
            struct led_rgb c = scale_rgb(dled.notify_color, env);
            px[3] = scale_rgb(c, 65);
            px[4] = c;
            px[5] = c;
        }

        /* B2. CAPS Rising-Edge Soft Pulse (360 ms gentle front-badge swell) */
        if (now < dled.caps_flash_until_ms && RING_LEN >= 6) {
            uint8_t ev = dled_pulse_env(now, dled.caps_flash_start_ms, dled.caps_flash_until_ms,
                                        60U, 260U);
            struct led_rgb c = scale_rgb((struct led_rgb){220, 24, 38},
                                         (uint8_t)(((uint32_t)ev * 70U) / 255U));
            px[4] = scale_rgb(c, 70);
            px[5] = c;
        }

        /* C. Brief Keypress Glow (420 ms, soft cosine fade on single adjacent front-chin LED) */
        if (now < dled.key_until_ms && RING_LEN >= 6) {
            static const uint8_t key_single_idx[4] = {2, 5, 3, 4};
            uint8_t ev = dled_pulse_env(now, dled.key_start_ms, dled.key_until_ms, 65U, 320U);
            px[key_single_idx[dled.key_idx % 4U]] =
                scale_rgb(dled.key_color, (uint8_t)(((uint32_t)ev * 65U) / 255U));
        }

        /* D. Keyboard-Parity Connection / Channel Switch Indicator (LED5 + LED6, soft crossfade) */
        if ((now < dled.dev_ind_until_ms || now < dled.ch_until_ms) && RING_LEN >= 6) {
            bool lit = true;
            struct led_rgb cc = conn_status_color_locked(now, &lit);
            int64_t end_t = MAX(dled.dev_ind_until_ms, dled.ch_until_ms);
            uint8_t ev = dled_pulse_env(now, dled.dev_ind_start_ms, end_t, 180U, 400U);
            if (lit && ev > 0U) {
                struct led_rgb sc = scale_rgb(cc, (uint8_t)(((uint32_t)ev * 75U) / 255U));
                px[4] = sc;
                px[5] = sc;
            }
        }
    } else if (can_light) {
        /* =====================================================================
         * USB FULL-POWER MODE (or user manually unlocked battery ambient ring)
         *   Zero hard steps: smooth typing shimmer + 50 FPS cosine/gamma effects
         * ===================================================================== */
        uint8_t type_ev = dled_pulse_env(now, dled.typing_start_ms, dled.typing_until_ms, 40U, 380U);
        uint8_t type_boost = (uint8_t)(((uint32_t)type_ev * 10U) / 255U); /* gentle 0..10% swell */

        /* 1. Ambient 360-deg Perimeter Ring Base Layer (50 FPS Silky Cosine + Gamma) */
        if (ambient_active_locked()) {
            switch (dled.ring_mode) {
            case SOFLE_RING_RAINBOW: {
                uint16_t base_hue = (uint16_t)(((uint32_t)dled.phase16 * 360U) >> 16);
                for (int i = 0; i < RING_LEN; i++) {
                    uint16_t ang = (i < (int)ARRAY_SIZE(ring_angle_deg))
                                       ? ring_angle_deg[i]
                                       : (uint16_t)((i * (360U / MAX(1, RING_LEN))) % 360U);
                    px[i] = hsv_to_rgb((base_hue + ang) % 360U, 210, 235);
                }
                break;
            }
            case SOFLE_RING_MAC84: {
                /* Smoothly gliding 1984 Apple 6-color Macintosh shimmer with soft cosine breath */
                uint32_t pos_x256 = ((uint32_t)dled.phase16 * 6U) >> 8; /* 0..1535 */
                uint32_t band0 = (pos_x256 >> 8) % 6U;
                uint8_t frac = (uint8_t)(pos_x256 & 0xFFU);
                uint8_t shimmer = dled_cos_wave(now, 4200U, 58, 92);
                for (int i = 0; i < RING_LEN; i++) {
                    uint32_t b0 = ((uint32_t)i + band0) % 6U;
                    uint32_t b1 = (b0 + 1U) % 6U;
                    struct led_rgb c = lerp_led_rgb(mac84_palette[b0], mac84_palette[b1], frac, 255U);
                    px[i] = scale_rgb(c, shimmer);
                }
                break;
            }
            case SOFLE_RING_COMET: {
                /* Sub-LED angular-interpolated comet in user hue with gamma-feathered tail */
                uint16_t head_deg = (uint16_t)(((uint32_t)dled.flow16 * 360U) >> 16);
                for (int i = 0; i < RING_LEN; i++) {
                    uint16_t ang = (i < (int)ARRAY_SIZE(ring_angle_deg))
                                       ? ring_angle_deg[i]
                                       : (uint16_t)((i * (360U / MAX(1, RING_LEN))) % 360U);
                    uint16_t dist = (head_deg + 360U - ang) % 360U;
                    uint8_t raw_v = 24U;
                    if (dist <= 165U) {
                        raw_v = (uint8_t)(24U + ((uint32_t)(165U - dist) * 216U) / 165U);
                    } else if (dist >= 332U) {
                        raw_v = (uint8_t)(24U + ((uint32_t)(dist - 332U) * 216U) / 28U);
                    }
                    uint8_t val = dled_gamma8(raw_v);
                    uint16_t hue = (dled.ring_hue + (uint16_t)((dist <= 165U ? dist : 0U) / 4U)) % 360U;
                    px[i] = hsv_to_rgb(hue, 205, val);
                }
                break;
            }
            case SOFLE_RING_BREATHE: {
                /* Velvety MacBook-grade 50 FPS 16-bit raised-cosine + CIE perceptual gamma +
                 * 16x sub-LSB precision carried through final brightness scaling for 0 Hz
                 * time-invariant golden-ratio spatial sub-stepping across all 9 frosted LEDs! */
                uint32_t rc16 = dled_raised_cos16(dled.phase16);
                /* Gentle ~8.2% glowing ember trough (14336->gamma 5376) -> calm apex (61440->58368) */
                uint32_t env16 = 14336U + ((rc16 * 47104U + 32768U) >> 16);
                uint32_t quad16 = (env16 * env16) / 65535U;
                uint32_t lvl16 = (env16 * 20U + quad16 * 80U) / 100U;
                int16_t h_drift = (int16_t)((((int32_t)rc16 - 32768) * 8) / 32768);
                uint16_t h = (uint16_t)((dled.ring_hue + 360U + h_drift) % 360U);
                struct led_rgb base = hsv_to_rgb(h, 185, 255);

                sublsb_r16 = ((uint32_t)base.r * 16U * lvl16) / 65535U;
                sublsb_g16 = ((uint32_t)base.g * 16U * lvl16) / 65535U;
                sublsb_b16 = ((uint32_t)base.b * 16U * lvl16) / 65535U;
                sublsb_mask = (RING_LEN < 32) ? ((1UL << RING_LEN) - 1UL) : 0xFFFFFFFFUL;
                sublsb_dim_pct = 100U;

                struct led_rgb c = {
                    .r = (uint8_t)MIN(255U, (sublsb_r16 + 8U) >> 4),
                    .g = (uint8_t)MIN(255U, (sublsb_g16 + 8U) >> 4),
                    .b = (uint8_t)MIN(255U, (sublsb_b16 + 8U) >> 4),
                };
                for (int i = 0; i < RING_LEN; i++) {
                    px[i] = c;
                }
                break;
            }
            case SOFLE_RING_SOLID: {
                /* Calm, steady diffused user-hue ambient glow with 16x sub-LSB precision through
                 * final cap/brightness scaling -> 0 Hz spatial sub-stepping for ultra-fine dim tones */
                struct led_rgb c = hsv_to_rgb(dled.ring_hue % 360U, 195, 235);
                sublsb_r16 = (uint32_t)c.r * 16U;
                sublsb_g16 = (uint32_t)c.g * 16U;
                sublsb_b16 = (uint32_t)c.b * 16U;
                sublsb_mask = (RING_LEN < 32) ? ((1UL << RING_LEN) - 1UL) : 0xFFFFFFFFUL;
                sublsb_dim_pct = 100U;
                for (int i = 0; i < RING_LEN; i++) {
                    px[i] = c;
                }
                break;
            }
            case SOFLE_RING_THEME: {
                /* Representative Theme-Synced, AI-Companion-Synced & Keyboard-RGB-Synced Halo! */
                if (dled.coding_mode) {
                    /* Active Vibe Coding Mode: signature aura for all 5 AI Companions */
                    uint8_t cid = dled.coding_comp % SOFLE_COMP_COUNT;
                    const struct led_rgb *cp = comp_wake_pal[cid];
                    uint8_t breath = dled_cos_wave(now, (cid == SOFLE_COMP_CLAUDE) ? 3600U : 2600U,
                                                   42, 100);
                    uint16_t head_deg = (uint16_t)(((uint32_t)dled.flow16 * 360U) >> 16);
                    if (cid == SOFLE_COMP_GEMINI) {
                        /* Twin opposed sapphire <-> violet smooth angular starlight comets */
                        uint16_t h2_deg = (head_deg + 180U) % 360U;
                        for (int i = 0; i < RING_LEN; i++) {
                            uint16_t ang = (i < (int)ARRAY_SIZE(ring_angle_deg)) ? ring_angle_deg[i] : 0U;
                            uint16_t d1 = (head_deg + 360U - ang) % 360U;
                            uint16_t d2 = (h2_deg + 360U - ang) % 360U;
                            if (d1 < 110U) {
                                uint8_t w = dled_gamma8((uint8_t)(255U - (d1 * 255U) / 110U));
                                px[i] = lerp_led_rgb(scale_rgb(cp[0], 32), cp[1], w, 255U);
                            } else if (d2 < 110U) {
                                uint8_t w = dled_gamma8((uint8_t)(255U - (d2 * 255U) / 110U));
                                px[i] = lerp_led_rgb(scale_rgb(cp[0], 32), cp[2], w, 255U);
                            } else {
                                px[i] = scale_rgb(cp[0], (uint8_t)MIN(100U, 30U + type_boost));
                            }
                        }
                    } else if (cid == SOFLE_COMP_CODEX) {
                        /* Celestial ice-white dragon aura with smooth orbiting lavender-cyan comet */
                        for (int i = 0; i < RING_LEN; i++) {
                            uint16_t ang = (i < (int)ARRAY_SIZE(ring_angle_deg)) ? ring_angle_deg[i] : 0U;
                            uint16_t dist = (head_deg + 360U - ang) % 360U;
                            uint8_t tail = (dist < 130U)
                                               ? dled_gamma8((uint8_t)(255U - (dist * 255U) / 130U))
                                               : 0U;
                            struct led_rgb base = scale_rgb(cp[0], (uint8_t)((breath * 42U) / 100U));
                            struct led_rgb hi = (dist < 45U) ? cp[1] : cp[2];
                            px[i] = lerp_led_rgb(base, hi, tail, 255U);
                            if (type_boost > 0U) {
                                px[i] = lerp_led_rgb(px[i], cp[1], type_boost, 100U);
                            }
                        }
                    } else if (cid == SOFLE_COMP_CLAUDE) {
                        /* Warm terracotta-amber sunlit breathing halo with silky sunburst wave */
                        for (int i = 0; i < RING_LEN; i++) {
                            uint16_t ang = (i < (int)ARRAY_SIZE(ring_angle_deg)) ? ring_angle_deg[i] : 0U;
                            uint16_t ph = (uint16_t)(dled.phase16 + (uint16_t)(((uint32_t)ang * 65536U) / 360U));
                            uint8_t w = (uint8_t)(dled_raised_cos16(ph) >> 8);
                            struct led_rgb base = lerp_led_rgb(cp[0], cp[1], w, 255U);
                            if (w > 215U) {
                                base = lerp_led_rgb(base, cp[2], (uint8_t)(w - 215U), 40U);
                            }
                            px[i] = scale_rgb(base, (uint8_t)MIN(100U, (uint32_t)breath + type_boost));
                        }
                    } else if (cid == SOFLE_COMP_DEEPSEEK) {
                        /* DeepSeek Whale Girl: bioluminescent ocean tidal swell + seafoam crest */
                        for (int i = 0; i < RING_LEN; i++) {
                            uint16_t ang = (i < (int)ARRAY_SIZE(ring_angle_deg)) ? ring_angle_deg[i] : 0U;
                            uint16_t ph = (uint16_t)(dled.flow16 + (uint16_t)(((uint32_t)ang * 65536U) / 360U));
                            uint8_t gw = dled_gamma8((uint8_t)(dled_raised_cos16(ph) >> 8));
                            struct led_rgb c =
                                (gw > 175U)
                                    ? lerp_led_rgb(cp[1], cp[2], (uint8_t)(gw - 175U), 80U)
                                    : lerp_led_rgb(cp[3], cp[0], gw, 175U);
                            uint8_t lv = (uint8_t)MIN(100U, 40U + ((uint32_t)gw * 60U) / 255U + type_boost);
                            px[i] = scale_rgb(c, lv);
                        }
                    } else {
                        /* Grok: gothic obsidian-crimson glow with smooth silver-gold orbital slash */
                        for (int i = 0; i < RING_LEN; i++) {
                            uint16_t ang = (i < (int)ARRAY_SIZE(ring_angle_deg)) ? ring_angle_deg[i] : 0U;
                            uint16_t dist = (head_deg + 360U - ang) % 360U;
                            if (dist < 40U) {
                                px[i] = lerp_led_rgb(cp[1], cp[0], (uint8_t)dist, 40U);
                            } else if (dist < 135U) {
                                uint8_t w = dled_gamma8((uint8_t)(255U - ((dist - 40U) * 255U) / 95U));
                                px[i] = lerp_led_rgb(scale_rgb(cp[2], 24), cp[0], w, 255U);
                            } else {
                                px[i] = scale_rgb(cp[3], (uint8_t)MIN(100U, 20U + type_boost));
                            }
                        }
                    }
                } else if (!dled.theme_on_pet && htel.rgb_ambient_on) {
                    /* On DASH/STAT/VIBE pages, echo keyboard's live RGB hue with silky wave */
                    uint16_t k_hue = htel.rgb_hue % 360U;
                    uint8_t wave = dled_cos_wave(now, 3200U, 55, 100);
                    for (int i = 0; i < RING_LEN; i++) {
                        uint16_t off = (uint16_t)((i * 18U + (uint32_t)(now / 45U)) % 60U);
                        uint8_t gv = dled_gamma8((uint8_t)MIN(255U, (uint32_t)wave * 2U + 45U + type_boost));
                        px[i] = hsv_to_rgb((k_hue + off) % 360U, 225, gv);
                    }
                } else if (dled.theme_id == SOFLE_ART_MAC84 || dled.theme_id == SOFLE_ART_HELLO84 ||
                           dled.theme_id == SOFLE_ART_EQ) {
                    /* Iconic Apple 6-color Macintosh rainbow */
                    uint32_t shift = (uint32_t)((now / 700U) % 6U);
                    uint8_t shimmer = dled_cos_wave(now, 3000U, 62, 100);
                    for (int i = 0; i < RING_LEN; i++) {
                        px[i] = scale_rgb(mac84_palette[((uint32_t)i + shift) % 6U], shimmer);
                    }
                } else if (dled.theme_id == SOFLE_ART_SYNTH) {
                    /* Outrun 1984 vertical gradient: Crown=Sunset Gold, Flanks=Magenta, Chin=Cyan */
                    uint8_t pulse = dled_cos_wave(now, 2800U, 62, 100);
                    for (int i = 0; i < RING_LEN; i++) {
                        struct led_rgb c = (i == 8 || i == 0 || i == 7)
                                               ? (struct led_rgb){255, 165, 35}
                                               : ((i == 1 || i == 6) ? (struct led_rgb){244, 60, 175}
                                                                     : (struct led_rgb){40, 215, 255});
                        px[i] = scale_rgb(c, pulse);
                    }
                } else if (dled.theme_id == SOFLE_ART_HELIX || dled.theme_id == SOFLE_ART_CUBE) {
                    /* Dual opposed cyan <-> rose smooth orbiting double-helix / 4D comets */
                    uint16_t h1 = (uint16_t)(((uint32_t)dled.flow16 * 360U) >> 16);
                    uint16_t h2 = (h1 + 180U) % 360U;
                    for (int i = 0; i < RING_LEN; i++) {
                        uint16_t ang = (i < (int)ARRAY_SIZE(ring_angle_deg)) ? ring_angle_deg[i] : 0U;
                        uint16_t d1 = (h1 + 360U - ang) % 360U;
                        uint16_t d2 = (h2 + 360U - ang) % 360U;
                        if (d1 < 110U) {
                            uint8_t w = dled_gamma8((uint8_t)(255U - (d1 * 255U) / 110U));
                            px[i] = lerp_led_rgb((struct led_rgb){12, 20, 36},
                                                 (struct led_rgb){56, 210, 255}, w, 255U);
                        } else if (d2 < 110U) {
                            uint8_t w = dled_gamma8((uint8_t)(255U - (d2 * 255U) / 110U));
                            px[i] = lerp_led_rgb((struct led_rgb){12, 20, 36},
                                                 (struct led_rgb){251, 90, 155}, w, 255U);
                        } else {
                            px[i] = (struct led_rgb){12, 20, 36};
                        }
                    }
                } else if (dled.theme_id == SOFLE_ART_UNICORN) {
                    /* RX-0 Unicorn live Psycho-Frame aura (silky cosine breathe + soft accent glint) */
                    uint8_t breath = dled_cos_wave(now, 3200U, 45, 90);
                    uint16_t spark_deg = (uint16_t)(((uint32_t)dled.flow16 * 360U) >> 16);
                    for (int i = 0; i < RING_LEN; i++) {
                        uint16_t ang = (i < (int)ARRAY_SIZE(ring_angle_deg)) ? ring_angle_deg[i] : 0U;
                        uint16_t dist = (spark_deg + 360U - ang) % 360U;
                        struct led_rgb base = lerp_led_rgb(dled.theme_border, dled.theme_accent,
                                                           (uint8_t)(((i & 1) ? 72 : 42) + type_boost), 100);
                        px[i] = scale_rgb(base, breath);
                        if (dist < 45U) {
                            px[i] = lerp_led_rgb(px[i], dled.theme_accent,
                                                 (uint8_t)(45U - dist), 110U);
                        }
                    }
                } else {
                    /* Representative dual-tone theme halo w/ smooth angular highlight */
                    uint16_t head_deg = (uint16_t)(((uint32_t)dled.flow16 * 360U) >> 16);
                    uint8_t breath = dled_cos_wave(now, 3400U, 48, 96);
                    for (int i = 0; i < RING_LEN; i++) {
                        uint16_t ang = (i < (int)ARRAY_SIZE(ring_angle_deg)) ? ring_angle_deg[i] : 0U;
                        uint16_t dist = (head_deg + 360U - ang) % 360U;
                        uint8_t mix = (dist < 130U) ? (uint8_t)(20U + ((130U - dist) * 80U) / 130U)
                                                    : 20U;
                        struct led_rgb c = lerp_led_rgb(dled.theme_border, dled.theme_accent, mix, 100);
                        px[i] = scale_rgb(c, (uint8_t)MIN(100U, (uint32_t)breath + type_boost));
                    }
                }
                break;
            }
            default:
                break;
            }
        }

        /* 2. Vibe Coding State Overlay (overrides full ring for instant glanceable feedback) */
        if (dled.vibe_state != SOFLE_VIBE_IDLE) {
            sublsb_mask = 0UL;
            switch (dled.vibe_state) {
            case SOFLE_VIBE_VOICE: {
                uint8_t b = dled_gamma8(dled_cos_wave(now, 2200U, 52, 255));
                for (int i = 0; i < RING_LEN; i++) {
                    uint8_t local = (i >= 2 && i <= 5) ? b : (uint8_t)((b * 7U) / 10U);
                    px[i] = (struct led_rgb){.r = 0, .g = local, .b = local};
                }
                break;
            }
            case SOFLE_VIBE_THINKING: {
                uint16_t head_deg = (uint16_t)((((uint64_t)now * 360ULL) / 950ULL) % 360ULL);
                for (int i = 0; i < RING_LEN; i++) {
                    uint16_t ang = (i < (int)ARRAY_SIZE(ring_angle_deg)) ? ring_angle_deg[i] : 0U;
                    uint16_t dist = (head_deg + 360U - ang) % 360U;
                    uint8_t raw_v = (dist < 180U) ? (uint8_t)(255U - (dist * 235U) / 180U) : 20U;
                    uint8_t val = dled_gamma8(raw_v);
                    px[i] = (struct led_rgb){.r = (uint8_t)(val / 10U),
                                             .g = (uint8_t)(val / 3U),
                                             .b = val};
                }
                break;
            }
            case SOFLE_VIBE_WAITING: {
                /* Calm amber double-swell (smooth cosine humps, ZERO hard square-wave flash!) */
                uint32_t ph = (uint32_t)(now % 2000U);
                uint8_t w = 36U;
                if (ph < 380U) {
                    uint16_t p = (uint16_t)(((uint64_t)ph * 65536ULL) / 380ULL);
                    w = (uint8_t)(36U + (((uint32_t)dled_raised_cos16(p) * 170U) >> 16));
                } else if (ph >= 460U && ph < 840U) {
                    uint16_t p = (uint16_t)(((uint64_t)(ph - 460U) * 65536ULL) / 380ULL);
                    w = (uint8_t)(36U + (((uint32_t)dled_raised_cos16(p) * 170U) >> 16));
                }
                uint8_t gv = dled_gamma8(w);
                struct led_rgb col = scale_rgb((struct led_rgb){235, 138, 12},
                                               (uint8_t)((gv * 100U) / 255U));
                for (int i = 0; i < RING_LEN; i++) {
                    px[i] = col;
                }
                break;
            }
            case SOFLE_VIBE_DONE: {
                uint8_t b = dled_gamma8(dled_cos_wave(now, 2200U, 95, 225));
                for (int i = 0; i < RING_LEN; i++) {
                    px[i] = (struct led_rgb){.r = 0, .g = b, .b = (uint8_t)(b / 4U)};
                }
                break;
            }
            case SOFLE_VIBE_ERROR: {
                /* Calm unmistakable crimson heartbeat breathe (replaces harsh 150ms strobe!) */
                uint8_t b = dled_gamma8(dled_cos_wave(now, 1200U, 45, 215));
                struct led_rgb col = {.r = b, .g = (uint8_t)(b / 10U), .b = (uint8_t)(b / 10U)};
                for (int i = 0; i < RING_LEN; i++) {
                    px[i] = col;
                }
                break;
            }
            default:
                break;
            }
        }

        /* 3. Keyboard-Parity CAPS Lock & Layer & Persistent BLE Disconnected Overlays */
        if (dled.vibe_state == SOFLE_VIBE_IDLE) {
            if (dled.caps_on) {
                /* Dim ambient backdrop gently to 45% so soft rose CAPS glow pops cleanly */
                for (int i = 0; i < RING_LEN; i++) {
                    px[i] = scale_rgb(px[i], 45);
                }
                sublsb_dim_pct = (uint8_t)(((uint32_t)sublsb_dim_pct * 45U) / 100U);
                uint8_t cb = dled_cos_wave(now, 3200U, 38, 76);
                if (now < dled.caps_flash_until_ms) {
                    uint8_t fev = dled_pulse_env(now, dled.caps_flash_start_ms,
                                                 dled.caps_flash_until_ms, 60U, 260U);
                    cb = MAX(cb, (uint8_t)(48U + (fev * 32U) / 255U));
                }
                struct led_rgb cap_col = scale_rgb((struct led_rgb){220, 24, 38}, cb);
                if (RING_LEN >= 9) {
                    px[7] = cap_col; /* Upper-Left Brow */
                    px[8] = cap_col; /* Top-Center Crown */
                    px[0] = cap_col; /* Upper-Right Brow */
                    px[5] = cap_col; /* Front Macintosh Badge */
                    sublsb_mask &= ~((1UL << 7) | (1UL << 8) | (1UL << 0) | (1UL << 5));
                }
            }

            /* Active Layer Accent (1:1 w/ Sofle keyboard: L1=Cyan, L2=Amber, L3=Violet) */
            if (dled.active_layer > 0U && RING_LEN >= 6) {
                struct led_rgb lc = scale_rgb(layer_status_color(dled.active_layer), 78);
                px[4] = lc;
                sublsb_mask &= ~(1UL << 4);
                if (!dled.caps_on) {
                    px[5] = lc;
                    sublsb_mask &= ~(1UL << 5);
                }
            }

            /* Persistent BLE Disconnected / Pairing Beacon on Front Macintosh Badge (LED6) */
            if (!dled.is_usb_transport && !dled.bt_connected && RING_LEN > DLED_BAT_STATUS_IDX) {
                bool lit = true;
                struct led_rgb bc = conn_status_color_locked(now, &lit);
                px[DLED_BAT_STATUS_IDX] = lit ? scale_rgb(bc, 80) : (struct led_rgb){0, 0, 0};
                sublsb_mask &= ~(1UL << DLED_BAT_STATUS_IDX);
            }
        }

        /* 4. Host / Milestone Notification Accent on USB (smooth cosine front-chin blend) */
        if (now < dled.notify_until_ms && dled.vibe_state == SOFLE_VIBE_IDLE && RING_LEN >= 6) {
            uint8_t ev = dled_pulse_env(now, dled.notify_start_ms, dled.notify_until_ms, 180U, 450U);
            uint8_t mix = (uint8_t)(((uint32_t)ev * 165U) / 255U); /* max ~65% soft overlay */
            px[3] = lerp_led_rgb(px[3], dled.notify_color, (uint8_t)(mix * 2U / 3U), 255U);
            px[4] = lerp_led_rgb(px[4], dled.notify_color, mix, 255U);
            px[5] = lerp_led_rgb(px[5], dled.notify_color, mix, 255U);
            sublsb_mask &= ~((1UL << 3) | (1UL << 4) | (1UL << 5));
        }

        /* 5. Spatial Keypress Glow (420 ms soft cosine ripple blended onto ambient — ZERO strobe!) */
        if (now < dled.key_until_ms && RING_LEN >= 6) {
            uint8_t ev = dled_pulse_env(now, dled.key_start_ms, dled.key_until_ms, 70U, 330U);
            uint8_t mix = (uint8_t)(((uint32_t)ev * 145U) / 255U); /* max ~57% velvety blend */
            static const uint8_t key_pair[4][2] = {{2, 3}, {5, 4}, {3, 4}, {4, 5}};
            uint8_t a = key_pair[dled.key_idx % 4U][0];
            uint8_t b = key_pair[dled.key_idx % 4U][1];
            px[a] = lerp_led_rgb(px[a], dled.key_color, mix, 255U);
            px[b] = lerp_led_rgb(px[b], dled.key_color, (uint8_t)(mix * 3U / 4U), 255U);
            sublsb_mask &= ~((1UL << a) | (1UL << b));
        }

        /* 6. Keyboard-Parity Connection / Channel-Switch Spatial Ring Indicator (smooth crossfade) */
        if (now < dled.dev_ind_until_ms || now < dled.ch_until_ms) {
            sublsb_mask = 0UL;
            bool lit = true;
            struct led_rgb cc = conn_status_color_locked(now, &lit);
            int64_t end_t = MAX(dled.dev_ind_until_ms, dled.ch_until_ms);
            uint8_t ev = dled_pulse_env(now, dled.dev_ind_start_ms, end_t, 220U, 450U);
            uint8_t dim_pct = (uint8_t)(100U - (((uint32_t)ev * 68U) / 255U)); /* 100% -> 32% */
            for (int i = 0; i < RING_LEN; i++) {
                px[i] = scale_rgb(px[i], dim_pct);
            }
            if (lit && ev > 0U && RING_LEN >= 9) {
                struct led_rgb sc = scale_rgb(cc, 82);
                if (dled.is_usb_transport) {
                    px[6] = lerp_led_rgb(px[6], sc, ev, 255U);
                    px[7] = lerp_led_rgb(px[7], sc, ev, 255U);
                    px[8] = lerp_led_rgb(px[8], sc, ev, 255U);
                    px[0] = lerp_led_rgb(px[0], sc, ev, 255U);
                } else {
                    static const uint8_t bt_slot_led[5] = {7, 8, 0, 1, 2};
                    uint8_t idx = bt_slot_led[dled.bt_profile % 5U];
                    px[idx] = lerp_led_rgb(px[idx], sc, ev, 255U);
                }
                px[5] = lerp_led_rgb(px[5], sc, ev, 255U);
            }
        }
    }

    /* Perceptual user brightness scaling (25% default -> cozy ~7.0% linear duty on USB) */
    uint32_t scale_255;
    uint32_t scale_num = 0U; /* 0..100000 high-precision duty fraction for 16x sub-LSB scaling */
    if (use_single_scale) {
        scale_255 = ((uint32_t)CONFIG_SOFLE_DONGLE_LED_BAT_SINGLE_PCT * 255U + 50U) / 100U;
        scale_num = (uint32_t)CONFIG_SOFLE_DONGLE_LED_BAT_SINGLE_PCT * 1000U;
    } else {
        uint32_t b_q = CLAMP(dled.ring_brightness, DLED_BRT_MIN, DLED_BRT_MAX);
        /* Perceptual curve: 5%->9.5%, 25%->21.8%, 50%->42.2%, 100%->100% of brt_cap */
        uint32_t u_curve_x10 = 70U + ((b_q * 480U + (b_q * b_q * 45U) / 10U) / 100U);
        bool prio_alert = wake_active || (now < dled.dev_ind_until_ms) || (now < dled.ch_until_ms) ||
                          (dled.vibe_state == SOFLE_VIBE_WAITING) ||
                          (dled.vibe_state == SOFLE_VIBE_ERROR);
        /* Respect user's dim preference (gentle 13.5% minimum floor only, never blasts 3x!) */
        if (prio_alert && u_curve_x10 < 135U) {
            u_curve_x10 = 135U;
        }
        scale_num = MIN(100000U, (uint32_t)brt_cap * u_curve_x10);
        scale_255 = (scale_num * 255U + 50000U) / 100000U;
        if (scale_255 > 255U) {
            scale_255 = 255U;
        }
    }

    /* Apply brightness ceiling (with 16x sub-LSB spatial sub-stepping for BREATHE & SOLID)
     * & enforce hard current budget (protects 300 mA ALPS switch & LDO) */
    uint32_t scaled_r16 = 0U, scaled_g16 = 0U, scaled_b16 = 0U;
    if (sublsb_mask != 0UL) {
        uint32_t dr16 = (sublsb_dim_pct == 100U) ? sublsb_r16
                                                 : ((sublsb_r16 * sublsb_dim_pct + 50U) / 100U);
        uint32_t dg16 = (sublsb_dim_pct == 100U) ? sublsb_g16
                                                 : ((sublsb_g16 * sublsb_dim_pct + 50U) / 100U);
        uint32_t db16 = (sublsb_dim_pct == 100U) ? sublsb_b16
                                                 : ((sublsb_b16 * sublsb_dim_pct + 50U) / 100U);
        scaled_r16 = (dr16 * scale_num + 50000U) / 100000U;
        scaled_g16 = (dg16 * scale_num + 50000U) / 100000U;
        scaled_b16 = (db16 * scale_num + 50000U) / 100000U;
    }

    uint32_t sum_rgb = 0;
    for (int i = 0; i < RING_LEN; i++) {
        if (i < 32 && (sublsb_mask & (1UL << i)) != 0UL) {
            /* Time-invariant golden-ratio spatial threshold across 9 frosted LEDs (0 Hz flicker):
             * (i * 7) & 15 yields {0, 7, 14, 5, 12, 3, 10, 1, 8} — uniform 1/16 spacing & max
             * neighbor separation around the perimeter! */
            uint32_t sp = ((uint32_t)i * 7U) & 15U;
            px[i].r = (uint8_t)MIN(255U, (scaled_r16 + sp) >> 4);
            px[i].g = (uint8_t)MIN(255U, (scaled_g16 + sp) >> 4);
            px[i].b = (uint8_t)MIN(255U, (scaled_b16 + sp) >> 4);
        } else {
            px[i].r = (uint8_t)(((uint32_t)px[i].r * scale_255 + 127U) / 255U);
            px[i].g = (uint8_t)(((uint32_t)px[i].g * scale_255 + 127U) / 255U);
            px[i].b = (uint8_t)(((uint32_t)px[i].b * scale_255 + 127U) / 255U);
        }
        sum_rgb += (uint32_t)px[i].r + (uint32_t)px[i].g + (uint32_t)px[i].b;
    }

    bool any_lit = (sum_rgb > 0U);
    if (any_lit) {
        /* DLED_CH_MAX_MA per channel @ 255 + ~1 mA quiescent per LED */
        uint32_t est_ma = (uint32_t)RING_LEN + ((sum_rgb * DLED_CH_MAX_MA) / 255U);
        if (est_ma > ma_cap && est_ma > (uint32_t)RING_LEN) {
            uint32_t avail_ma = (ma_cap > (uint32_t)RING_LEN) ? (ma_cap - (uint32_t)RING_LEN) : 10U;
            uint32_t led_ma = est_ma - (uint32_t)RING_LEN;
            for (int i = 0; i < RING_LEN; i++) {
                px[i].r = (uint8_t)(((uint32_t)px[i].r * avail_ma) / led_ma);
                px[i].g = (uint8_t)(((uint32_t)px[i].g * avail_ma) / led_ma);
                px[i].b = (uint8_t)(((uint32_t)px[i].b * avail_ma) / led_ma);
            }
        }
    }

    /* Hardware-level temporal slew smoother on USB/active ring: physically eliminates strobe snaps! */
    bool slew_pending = false;
    if (can_light && !bat_eco) {
        if (!dled.smooth_valid) {
            memset(dled.smooth_pixels, 0, sizeof(dled.smooth_pixels));
            dled.smooth_valid = true;
        }
        uint32_t s_sum = 0U;
        for (int i = 0; i < RING_LEN; i++) {
            dled.smooth_pixels[i].r = dled_slew_ch(dled.smooth_pixels[i].r, px[i].r);
            dled.smooth_pixels[i].g = dled_slew_ch(dled.smooth_pixels[i].g, px[i].g);
            dled.smooth_pixels[i].b = dled_slew_ch(dled.smooth_pixels[i].b, px[i].b);
            if (dled.smooth_pixels[i].r != px[i].r || dled.smooth_pixels[i].g != px[i].g ||
                dled.smooth_pixels[i].b != px[i].b) {
                slew_pending = true;
            }
            px[i] = dled.smooth_pixels[i];
            s_sum += (uint32_t)px[i].r + (uint32_t)px[i].g + (uint32_t)px[i].b;
        }
        any_lit = (s_sum > 0U);
    } else {
        dled.smooth_valid = false;
        memcpy(dled.smooth_pixels, px, sizeof(px));
    }

    bool changed = (!dled.hw_initialized) || (any_lit != dled.rail_on) ||
                   (any_lit && memcmp(px, dled.last_pixels, sizeof(px)) != 0);
    bool rail_state = dled.rail_on;

    if (changed) {
        memcpy(dled.last_pixels, px, sizeof(px));
        dled.hw_initialized = true;
    }

    if (!slew_pending && !dled_needs_timer_locked(now)) {
        k_timer_stop(&dled_timer);
    } else {
        uint32_t per = slew_pending ? DLED_TICK_MS : dled_timer_period_locked(now);
        k_timer_start(&dled_timer, K_MSEC(per), K_MSEC(per));
    }
    k_mutex_unlock(&dled_lock);

    if (changed) {
        dled_hw_apply(px, any_lit, &rail_state);
        k_mutex_lock(&dled_lock, K_FOREVER);
        dled.rail_on = rail_state;
        k_mutex_unlock(&dled_lock);
    }
    if (did_expire) {
        sofle_dongle_screen_on_vibe_update(expired_prev, SOFLE_VIBE_IDLE, true);
    }
}

/* --- Public API --- */

bool sofle_dongle_led_toggle_ring(void) {
    bool now_on;
    k_mutex_lock(&dled_lock, K_FOREVER);
    bool cur_on = ambient_active_locked();
    if (cur_on) {
        if (dled.usb_powered) {
            dled.ring_usb_enabled = false;
        } else {
            dled.ring_bat_enabled = false;
        }
        now_on = false;
    } else {
        if (dled.ring_mode == SOFLE_RING_OFF) {
            dled.ring_mode = dled.last_on_mode;
        }
        if (dled.usb_powered) {
            dled.ring_usb_enabled = true;
        } else {
            dled.ring_bat_enabled = true;
        }
        now_on = true;
    }
    dled_schedule_locked();
    k_mutex_unlock(&dled_lock);
    dled_queue_save();
    return now_on;
}

uint8_t sofle_dongle_led_next_mode(void) {
    uint8_t m;
    k_mutex_lock(&dled_lock, K_FOREVER);
    dled.ring_mode = (uint8_t)((dled.ring_mode + 1U) % SOFLE_RING_MODE_COUNT);
    if (dled.ring_mode != SOFLE_RING_OFF) {
        dled.last_on_mode = dled.ring_mode;
        if (dled.usb_powered) {
            dled.ring_usb_enabled = true;
        } else {
            dled.ring_bat_enabled = true;
        }
    }
    m = dled.ring_mode;
    dled_schedule_locked();
    k_mutex_unlock(&dled_lock);
    dled_queue_save();
    return m;
}

void sofle_dongle_led_set_ring_mode(uint8_t mode) {
    if (mode >= SOFLE_RING_MODE_COUNT) {
        return;
    }
    k_mutex_lock(&dled_lock, K_FOREVER);
    dled.ring_mode = mode;
    if (mode == SOFLE_RING_OFF) {
        if (dled.usb_powered) {
            dled.ring_usb_enabled = false;
        } else {
            dled.ring_bat_enabled = false;
        }
    } else {
        dled.last_on_mode = mode;
        if (dled.usb_powered) {
            dled.ring_usb_enabled = true;
        } else {
            dled.ring_bat_enabled = true;
        }
    }
    dled_schedule_locked();
    k_mutex_unlock(&dled_lock);
    dled_queue_save();
}

void sofle_dongle_led_get_ring_status(bool *ambient_on, uint8_t *mode, bool *rail_active) {
    k_mutex_lock(&dled_lock, K_FOREVER);
    if (ambient_on) {
        *ambient_on = ambient_active_locked();
    }
    if (mode) {
        *mode = dled.ring_mode;
    }
    if (rail_active) {
        *rail_active = dled.rail_on;
    }
    k_mutex_unlock(&dled_lock);
}

uint8_t sofle_dongle_led_adjust_brightness(int8_t delta_pct) {
    uint8_t res;
    k_mutex_lock(&dled_lock, K_FOREVER);
    int v = (int)dled.ring_brightness + (int)delta_pct;
    dled.ring_brightness = (uint8_t)CLAMP(v, (int)DLED_BRT_MIN, (int)DLED_BRT_MAX);
    if (dled.ring_mode == SOFLE_RING_OFF) {
        dled.ring_mode = dled.last_on_mode;
    }
    if (dled.usb_powered) {
        dled.ring_usb_enabled = true;
    } else {
        dled.ring_bat_enabled = true;
    }
    res = dled.ring_brightness;
    dled_schedule_locked();
    k_mutex_unlock(&dled_lock);
    dled_queue_save();
    return res;
}

uint8_t sofle_dongle_led_set_brightness(uint8_t pct) {
    uint8_t res;
    k_mutex_lock(&dled_lock, K_FOREVER);
    dled.ring_brightness = (uint8_t)CLAMP(pct, DLED_BRT_MIN, DLED_BRT_MAX);
    res = dled.ring_brightness;
    dled_schedule_locked();
    k_mutex_unlock(&dled_lock);
    dled_queue_save();
    return res;
}

uint16_t sofle_dongle_led_adjust_hue(int16_t delta_deg) {
    uint16_t res;
    k_mutex_lock(&dled_lock, K_FOREVER);
    int h = ((int)dled.ring_hue + (int)delta_deg) % 360;
    if (h < 0) {
        h += 360;
    }
    dled.ring_hue = (uint16_t)h;
    /* Auto-preview hue on BREATHE if currently in a fixed-palette mode, or stay on COMET/SOLID */
    if (dled.ring_mode != SOFLE_RING_BREATHE && dled.ring_mode != SOFLE_RING_COMET &&
        dled.ring_mode != SOFLE_RING_SOLID) {
        dled.ring_mode = SOFLE_RING_BREATHE;
        dled.last_on_mode = SOFLE_RING_BREATHE;
    }
    if (dled.usb_powered) {
        dled.ring_usb_enabled = true;
    } else {
        dled.ring_bat_enabled = true;
    }
    res = dled.ring_hue;
    dled_schedule_locked();
    k_mutex_unlock(&dled_lock);
    dled_queue_save();
    return res;
}

uint16_t sofle_dongle_led_set_hue(uint16_t hue_deg) {
    uint16_t res;
    k_mutex_lock(&dled_lock, K_FOREVER);
    dled.ring_hue = hue_deg % 360U;
    res = dled.ring_hue;
    dled_schedule_locked();
    k_mutex_unlock(&dled_lock);
    dled_queue_save();
    return res;
}

uint8_t sofle_dongle_led_adjust_speed(int8_t delta) {
    uint8_t res;
    k_mutex_lock(&dled_lock, K_FOREVER);
    int s = (int)dled.ring_speed + (int)delta;
    dled.ring_speed = (uint8_t)CLAMP(s, (int)DLED_SPEED_MIN, (int)DLED_SPEED_MAX);
    res = dled.ring_speed;
    dled_schedule_locked();
    k_mutex_unlock(&dled_lock);
    dled_queue_save();
    return res;
}

uint8_t sofle_dongle_led_set_speed(uint8_t speed) {
    uint8_t res;
    k_mutex_lock(&dled_lock, K_FOREVER);
    dled.ring_speed = (uint8_t)CLAMP(speed, DLED_SPEED_MIN, DLED_SPEED_MAX);
    res = dled.ring_speed;
    dled_schedule_locked();
    k_mutex_unlock(&dled_lock);
    dled_queue_save();
    return res;
}

void sofle_dongle_led_get_prefs(uint8_t *brt_pct, uint16_t *hue_deg, uint8_t *speed) {
    k_mutex_lock(&dled_lock, K_FOREVER);
    if (brt_pct) {
        *brt_pct = dled.ring_brightness;
    }
    if (hue_deg) {
        *hue_deg = dled.ring_hue;
    }
    if (speed) {
        *speed = dled.ring_speed;
    }
    k_mutex_unlock(&dled_lock);
}

static struct led_rgb vibe_notify_color(enum sofle_vibe_state state) {
    switch (state) {
    case SOFLE_VIBE_VOICE:
        return (struct led_rgb){0, 225, 240};
    case SOFLE_VIBE_THINKING:
        return (struct led_rgb){45, 130, 255};
    case SOFLE_VIBE_WAITING:
        return (struct led_rgb){255, 155, 0};
    case SOFLE_VIBE_DONE:
        return (struct led_rgb){0, 235, 110};
    case SOFLE_VIBE_ERROR:
        return (struct led_rgb){255, 32, 32};
    default:
        return (struct led_rgb){0, 0, 0};
    }
}

void sofle_dongle_vibe_set_rich(enum sofle_vibe_state state, const char *agent,
                                uint8_t run_count, uint8_t wait_count,
                                uint32_t elapsed_sec, int8_t progress,
                                const char *title, const char *detail,
                                bool from_host, bool via_ble) {
    int64_t now = k_uptime_get();
    k_mutex_lock(&dled_lock, K_FOREVER);
    enum sofle_vibe_state prev = dled.vibe_state;
    dled.vibe_state = state;
    dled.vibe_until_ms = (state == SOFLE_VIBE_DONE) ? (now + 5500) : 0;
    dled.vibe_run_count = run_count;
    dled.vibe_wait_count = wait_count;
    dled.vibe_elapsed_sec = elapsed_sec;
    dled.vibe_progress = progress;
    dled.vibe_host_managed = from_host;
    dled.vibe_via_ble = via_ble;
    dled.vibe_updated_ms = now;
    snprintf(dled.vibe_agent, sizeof(dled.vibe_agent), "%s",
             (agent && agent[0]) ? agent : (from_host ? "VIBE" : "LOCAL"));
    snprintf(dled.vibe_title, sizeof(dled.vibe_title), "%s",
             (title && title[0]) ? title : default_vibe_title(state));
    snprintf(dled.vibe_detail, sizeof(dled.vibe_detail), "%s", detail ? detail : "");

    /* On battery ECO, trigger brief localized notification glow on new state arrival */
    if (state != SOFLE_VIBE_IDLE && state != prev) {
        dled.notify_color = vibe_notify_color(state);
        dled.notify_start_ms = now;
        dled.notify_until_ms = now + CONFIG_SOFLE_DONGLE_LED_BAT_NOTIFY_MS;
    }
    dled_schedule_locked();
    k_mutex_unlock(&dled_lock);

    sofle_dongle_screen_on_vibe_update(prev, state, from_host);
}

void sofle_dongle_vibe_set_state(enum sofle_vibe_state state, const char *label) {
    sofle_dongle_vibe_set_rich(state, "LOCAL", 0U, 0U, 0U, -1, label, "", false, false);
}

enum sofle_vibe_state sofle_dongle_vibe_get_state(char *label_out, size_t label_sz) {
    enum sofle_vibe_state st;
    k_mutex_lock(&dled_lock, K_FOREVER);
    st = dled.vibe_state;
    if (label_out && label_sz > 0) {
        snprintf(label_out, label_sz, "%s", dled.vibe_title);
    }
    k_mutex_unlock(&dled_lock);
    return st;
}

void sofle_dongle_vibe_get_snapshot(struct sofle_vibe_snapshot *out) {
    if (!out) {
        return;
    }
    bool usb_ok = false, ble_ok = false;
    (void)sofle_vibe_link_is_connected(&usb_ok, &ble_ok);

    k_mutex_lock(&dled_lock, K_FOREVER);
    out->state = dled.vibe_state;
    snprintf(out->agent, sizeof(out->agent), "%s", dled.vibe_agent);
    snprintf(out->title, sizeof(out->title), "%s", dled.vibe_title);
    snprintf(out->detail, sizeof(out->detail), "%s", dled.vibe_detail);
    out->run_count = dled.vibe_run_count;
    out->wait_count = dled.vibe_wait_count;
    out->elapsed_sec = dled.vibe_elapsed_sec;
    out->progress = dled.vibe_progress;
    out->host_managed = dled.vibe_host_managed;
    out->usb_link = usb_ok;
    out->ble_link = ble_ok;
    out->updated_ms = dled.vibe_updated_ms;
    k_mutex_unlock(&dled_lock);
}

void sofle_dongle_led_key_pulse(uint8_t key_idx) {
    static const struct led_rgb key_colors[4] = {
        {16, 205, 110}, /* K1 Choc Floppy: Soft emerald confirm */
        {220, 62, 52},  /* K2: Soft coral cancel/Esc */
        {20, 190, 225}, /* K3: Soft cyan dictation */
        {165, 95, 230}, /* K4: Soft violet page/channel */
    };
    int64_t now = k_uptime_get();
    k_mutex_lock(&dled_lock, K_FOREVER);
    dled.key_idx = key_idx;
    dled.key_color = key_colors[key_idx % 4U];
    dled.key_start_ms = now;
    dled.key_until_ms = now + 420;
    dled_schedule_locked();
    k_mutex_unlock(&dled_lock);
}

void sofle_dongle_led_notify_pulse(uint8_t r, uint8_t g, uint8_t b, uint32_t duration_ms) {
    int64_t now = k_uptime_get();
    uint32_t dur = (duration_ms > 0U) ? duration_ms : CONFIG_SOFLE_DONGLE_LED_BAT_NOTIFY_MS;
    k_mutex_lock(&dled_lock, K_FOREVER);
    dled.notify_color = (struct led_rgb){r, g, b};
    dled.notify_start_ms = now;
    dled.notify_until_ms = now + (int64_t)dur;
    dled_schedule_locked();
    k_mutex_unlock(&dled_lock);
}

void sofle_dongle_led_channel_pulse(bool is_usb, uint8_t bt_profile, bool connected) {
    int64_t now = k_uptime_get();
    k_mutex_lock(&dled_lock, K_FOREVER);
    dled.is_usb_transport = is_usb;
    dled.bt_profile = bt_profile % 5U;
    dled.bt_connected = connected;
#if IS_ENABLED(CONFIG_ZMK_BLE)
    dled.bt_bonded = !zmk_ble_active_profile_is_open();
#endif
    dled.dev_ind_start_ms = now;
    dled.dev_ind_until_ms = now + 1800;
    dled.ch_until_ms = now + 1100;
    dled_schedule_locked();
    k_mutex_unlock(&dled_lock);
}

void sofle_dongle_led_wake_sweep(uint8_t wake_style, uint32_t duration_ms) {
    int64_t now = k_uptime_get();
    uint32_t dur = (duration_ms > 0U) ? duration_ms : 1650U;
    k_mutex_lock(&dled_lock, K_FOREVER);
    dled.wake_style = wake_style;
    dled.wake_start_ms = now;
    dled.wake_until_ms = now + (int64_t)dur;
    dled_schedule_locked();
    k_mutex_unlock(&dled_lock);
}

void sofle_dongle_led_set_theme_hint(uint8_t theme_id, uint32_t accent_rgb24,
                                     uint32_t border_rgb24, bool on_pet_page) {
    struct led_rgb ac = rgb24_to_led(accent_rgb24);
    struct led_rgb bc = rgb24_to_led(border_rgb24);
    k_mutex_lock(&dled_lock, K_FOREVER);
    bool diff = (dled.theme_id != theme_id) || (dled.theme_on_pet != on_pet_page) ||
                (memcmp(&dled.theme_accent, &ac, sizeof(ac)) != 0) ||
                (memcmp(&dled.theme_border, &bc, sizeof(bc)) != 0);
    if (diff) {
        dled.theme_id = theme_id;
        dled.theme_accent = ac;
        dled.theme_border = bc;
        dled.theme_on_pet = on_pet_page;
        if (dled.ring_mode == SOFLE_RING_THEME && ambient_active_locked()) {
            dled_schedule_locked();
        }
    }
    k_mutex_unlock(&dled_lock);
}

void sofle_dongle_led_set_coding_hint(bool coding_mode, uint8_t companion,
                                      uint32_t accent_rgb24, uint32_t border_rgb24) {
    struct led_rgb ac = rgb24_to_led(accent_rgb24);
    struct led_rgb bc = rgb24_to_led(border_rgb24);
    uint8_t cid = companion % SOFLE_COMP_COUNT;
    k_mutex_lock(&dled_lock, K_FOREVER);
    bool diff = (dled.coding_mode != coding_mode) || (dled.coding_comp != cid) ||
                (memcmp(&dled.coding_accent, &ac, sizeof(ac)) != 0) ||
                (memcmp(&dled.coding_border, &bc, sizeof(bc)) != 0);
    if (diff) {
        dled.coding_mode = coding_mode;
        dled.coding_comp = cid;
        dled.coding_accent = ac;
        dled.coding_border = bc;
        dled_schedule_locked();
    }
    k_mutex_unlock(&dled_lock);
}

void sofle_dongle_led_force_sleep(void) {
    k_mutex_lock(&dled_lock, K_FOREVER);
    dled.awake = false;
    dled.wake_until_ms = 0;
    dled.key_until_ms = 0;
    dled.notify_until_ms = 0;
    dled.dev_ind_until_ms = 0;
    dled.ch_until_ms = 0;
    dled_schedule_locked();
    k_mutex_unlock(&dled_lock);
}

/* --- Event Listeners --- */

static int dled_event_listener(const zmk_event_t *eh) {
    int64_t now = k_uptime_get();
    k_mutex_lock(&dled_lock, K_FOREVER);

    const struct zmk_position_state_changed *pos = as_zmk_position_state_changed(eh);
    if (pos) {
        if (pos->state) {
            if (now >= dled.typing_until_ms) {
                dled.typing_start_ms = now;
            }
            dled.typing_until_ms = now + 450;
            if (dled.ring_mode == SOFLE_RING_THEME && ambient_active_locked()) {
                dled_schedule_locked();
            }
        }
        k_mutex_unlock(&dled_lock);
        return 0;
    }

    const struct zmk_activity_state_changed *act = as_zmk_activity_state_changed(eh);
    if (act) {
        dled.awake = (act->state == ZMK_ACTIVITY_ACTIVE);
        dled.deep_sleep = (act->state == ZMK_ACTIVITY_SLEEP);
        dled_schedule_locked();
        k_mutex_unlock(&dled_lock);
        return 0;
    }

    const struct zmk_layer_state_changed *lyr = as_zmk_layer_state_changed(eh);
    if (lyr) {
        /* Track transient keyboard layer 0..3 (Layer 4 CODE uses dedicated AI Companion aura!) */
        uint8_t kbd_lyr = 0U;
        if (zmk_keymap_layer_active(3U)) {
            kbd_lyr = 3U;
        } else if (zmk_keymap_layer_active(2U)) {
            kbd_lyr = 2U;
        } else if (zmk_keymap_layer_active(1U)) {
            kbd_lyr = 1U;
        }
        dled.active_layer = kbd_lyr;
        dled_schedule_locked();
        k_mutex_unlock(&dled_lock);
        return 0;
    }

    const struct zmk_hid_indicators_changed *hid = as_zmk_hid_indicators_changed(eh);
    if (hid) {
        bool new_caps = (hid->indicators & HID_INDICATOR_CAPS_LOCK) != 0;
        if (new_caps && !dled.caps_on) {
            dled.caps_flash_start_ms = now;
            dled.caps_flash_until_ms = now + 360;
        }
        dled.caps_on = new_caps;
        dled_schedule_locked();
        k_mutex_unlock(&dled_lock);
        return 0;
    }

    const struct zmk_battery_state_changed *batt = as_zmk_battery_state_changed(eh);
    if (batt) {
        dled.battery_pct = batt->state_of_charge;
        dled_schedule_locked();
        k_mutex_unlock(&dled_lock);
        return 0;
    }

#if IS_ENABLED(CONFIG_USB_DEVICE_STACK)
    const struct zmk_usb_conn_state_changed *usb = as_zmk_usb_conn_state_changed(eh);
    if (usb) {
        dled.usb_powered = zmk_usb_is_powered();
        dled_schedule_locked();
        k_mutex_unlock(&dled_lock);
        return 0;
    }
#endif

#if IS_ENABLED(CONFIG_ZMK_BLE)
    const struct zmk_endpoint_changed *ep = as_zmk_endpoint_changed(eh);
    const struct zmk_ble_active_profile_changed *ble = as_zmk_ble_active_profile_changed(eh);
    if (ep || ble) {
        struct zmk_endpoint_instance inst = zmk_endpoint_get_selected();
        bool is_usb = (inst.transport == ZMK_TRANSPORT_USB);
        uint8_t prof = zmk_ble_active_profile_index();
        bool conn = zmk_ble_active_profile_is_connected();
        k_mutex_unlock(&dled_lock);
        sofle_dongle_led_channel_pulse(is_usb, prof, conn);
        return 0;
    }
#endif

    k_mutex_unlock(&dled_lock);
    return 0;
}

ZMK_LISTENER(sofle_dongle_led, dled_event_listener);
ZMK_SUBSCRIPTION(sofle_dongle_led, zmk_position_state_changed);
ZMK_SUBSCRIPTION(sofle_dongle_led, zmk_activity_state_changed);
ZMK_SUBSCRIPTION(sofle_dongle_led, zmk_layer_state_changed);
ZMK_SUBSCRIPTION(sofle_dongle_led, zmk_hid_indicators_changed);
ZMK_SUBSCRIPTION(sofle_dongle_led, zmk_battery_state_changed);
#if IS_ENABLED(CONFIG_ZMK_BLE)
ZMK_SUBSCRIPTION(sofle_dongle_led, zmk_endpoint_changed);
ZMK_SUBSCRIPTION(sofle_dongle_led, zmk_ble_active_profile_changed);
#endif
#if IS_ENABLED(CONFIG_USB_DEVICE_STACK)
ZMK_SUBSCRIPTION(sofle_dongle_led, zmk_usb_conn_state_changed);
#endif

static int dled_init(void) {
#if HAS_PWR_GATE
    if (device_is_ready(pwr_gate.port)) {
        /* Boot safely with AO3401A power gate OFF (P1.04 HIGH -> 0.000 mA) */
        (void)gpio_pin_configure_dt(&pwr_gate, GPIO_OUTPUT_INACTIVE);
    }
#endif
    k_mutex_lock(&dled_lock, K_FOREVER);
    dled.battery_pct = zmk_battery_state_of_charge();
    dled.caps_on = (zmk_hid_indicators_get_current_profile() & HID_INDICATOR_CAPS_LOCK) != 0;
    dled.active_layer = (uint8_t)zmk_keymap_highest_layer_active();
#if IS_ENABLED(CONFIG_ZMK_BLE)
    dled.is_usb_transport = (zmk_endpoint_get_selected().transport == ZMK_TRANSPORT_USB);
    dled.bt_profile = (uint8_t)zmk_ble_active_profile_index();
    dled.bt_connected = zmk_ble_active_profile_is_connected();
    dled.bt_bonded = !zmk_ble_active_profile_is_open();
#endif
#if IS_ENABLED(CONFIG_USB_DEVICE_STACK)
    dled.usb_powered = zmk_usb_is_powered();
#endif
    dled_schedule_locked();
    k_mutex_unlock(&dled_lock);
    return 0;
}

SYS_INIT(dled_init, APPLICATION, CONFIG_APPLICATION_INIT_PRIORITY);
