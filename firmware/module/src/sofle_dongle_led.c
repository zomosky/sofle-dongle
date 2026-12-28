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
    "RAINBOW", "MAC84", "COMET", "BREATHE", "THEME", "OFF",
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

#define DLED_TICK_MS        40U  /* 25 FPS smooth rainbow / comet animation on USB */
#define DLED_BAT_TICK_MS    100U /* 10 FPS low-power beacon cadence on pure battery */
#define DLED_BAT_STATUS_IDX 5    /* LED6: Front-left Macintosh badge single-LED indicator */
#define DLED_CH_MAX_MA      18U  /* SK6812MINI-E: 18 mA/ch */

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

struct dongle_led_state {
    bool awake;
    bool deep_sleep;
    bool usb_powered;
    bool caps_on;
    int64_t caps_flash_until_ms;
    uint8_t battery_pct;

    /* Live host connection & layer state (1:1 color language w/ Sofle keyboard RGB!) */
    bool is_usb_transport;
    uint8_t bt_profile;
    bool bt_connected;
    bool bt_bonded;
    uint8_t active_layer;
    int64_t dev_ind_until_ms;
    int64_t typing_until_ms;

    /* 9-LED Rainbow Ring ambient control + representative theme sync */
    bool ring_usb_enabled;
    bool ring_bat_enabled;
    uint8_t ring_mode; /* enum sofle_dongle_ring_mode */
    uint8_t last_on_mode;
    uint8_t theme_id;
    struct led_rgb theme_accent;
    struct led_rgb theme_border;
    bool theme_on_pet;

    /* Synchronized Boot / Apple Quick-Wake ("hello." / "你好") rainbow halo sweep */
    uint8_t wake_style;
    int64_t wake_start_ms;
    int64_t wake_until_ms;

    /* Channel-switch sweep pulse */
    struct led_rgb ch_color;
    int64_t ch_until_ms;

    /* Spatial keypress pulse (K1..K4) */
    uint8_t key_idx;
    struct led_rgb key_color;
    int64_t key_until_ms;

    /* Brief notification pulse (new Vibe alert / host TOAST on pure battery) */
    struct led_rgb notify_color;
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

    /* Hardware power-gate & frame cache */
    bool rail_on;
    bool hw_initialized;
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

static uint8_t tri_wave(int64_t now_ms, uint32_t period_ms, uint8_t min_v, uint8_t max_v) {
    uint32_t phase = (uint32_t)(now_ms % period_ms);
    uint32_t half = period_ms / 2U;
    uint32_t pos = (phase < half) ? phase : (period_ms - phase);
    return (uint8_t)(min_v + ((uint32_t)(max_v - min_v) * pos) / half);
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

/* Keyboard-parity connection status color (identical to sofle_rgb_engine.c!) */
static struct led_rgb conn_status_color_locked(int64_t now, bool *lit_out) {
    *lit_out = true;
    if (dled.is_usb_transport) {
        return (struct led_rgb){245, 220, 165}; /* USB: solid warm Macintosh cream */
    }
    if (dled.bt_connected) {
        return (struct led_rgb){0, 235, 85}; /* BT Connected: solid emerald green */
    }
    if (dled.bt_bonded) {
        /* BT Bonded (reconnecting): slow ice-blue blink (350ms) */
        if (((now / 350) % 2) != 0) {
            *lit_out = false;
            return (struct led_rgb){0, 0, 0};
        }
        return (struct led_rgb){0, 130, 255};
    }
    /* BT Open / Advertising (waiting to pair): fast cyan <-> magenta blink (160ms) */
    return (((now / 160) % 2) == 0) ? (struct led_rgb){0, 235, 250}
                                    : (struct led_rgb){230, 20, 205};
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

    uint8_t brt_cap = dled.usb_powered ? CONFIG_SOFLE_DONGLE_LED_USB_CAP_PCT
                                       : CONFIG_SOFLE_DONGLE_LED_BAT_CAP_PCT;
    uint16_t ma_cap = dled.usb_powered ? CONFIG_SOFLE_DONGLE_LED_USB_MAX_MA
                                       : CONFIG_SOFLE_DONGLE_LED_BAT_MAX_MA;

    /* USB 10-min shallow idle dims smoothly to 35% of USB cap (never cuts off on USB) */
    if (dled.usb_powered && !dled.awake) {
        brt_cap = MAX(8U, (uint8_t)((brt_cap * 35U) / 100U));
    }

    bool can_light = !dled.deep_sleep && (dled.awake || dled.usb_powered);
    bool bat_eco = is_bat_eco_locked();
    bool use_single_scale = false;
    bool wake_active = (now < dled.wake_until_ms && dled.wake_until_ms > dled.wake_start_ms);

    if (can_light && wake_active) {
        /* =====================================================================
         * SYNCHRONIZED BOOT / APPLE QUICK-WAKE ("hello." / "你好") HALO SWEEP:
         *   Sweeps matching liquid-rainbow wave clockwise around the 9-LED ring
         *   in lockstep with the screen handwriting, fading smoothly on exit!
         * ===================================================================== */
        int64_t w_el = MAX(0LL, now - dled.wake_start_ms);
        int64_t w_tot = MAX(1LL, dled.wake_until_ms - dled.wake_start_ms);
        int64_t w_rem = MAX(0LL, dled.wake_until_ms - now);
        uint8_t env = (w_el < 160LL) ? (uint8_t)(20 + (w_el * 80LL) / 160LL)
                                     : ((w_rem < 260LL) ? (uint8_t)((w_rem * 100LL) / 260LL) : 100U);
        const struct led_rgb *wpal = (dled.wake_style == 2U)
                                         ? mac84_palette
                                         : ((dled.wake_style == 1U) ? nihao_wake_pal : hello_wake_pal);
        uint8_t wpal_n = (dled.wake_style == 1U) ? 5U : 6U;
        uint32_t head = (uint32_t)(((w_el * (int64_t)RING_LEN * 2LL) / w_tot) % RING_LEN);
        for (int i = 0; i < RING_LEN; i++) {
            uint32_t dist = (head + RING_LEN - (uint32_t)i) % RING_LEN;
            uint8_t tail = (dist == 0U) ? 100U : (dist == 1U) ? 82U : (dist == 2U) ? 62U : 38U;
            struct led_rgb c = wpal[(i + (int)(w_el / 180LL)) % wpal_n];
            px[i] = scale_rgb(c, (uint8_t)(((uint32_t)tail * env) / 100U));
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

        /* B2. CAPS Rising-Edge Ignition Pulse (260 ms crisp front-badge + chin surge) */
        if (now < dled.caps_flash_until_ms && RING_LEN >= 6) {
            px[4] = (struct led_rgb){245, 26, 40};
            px[5] = (struct led_rgb){255, 32, 48};
        }

        /* C. Brief Keypress Flash (280 ms, single adjacent front-chin LED only) */
        if (now < dled.key_until_ms && RING_LEN >= 6) {
            static const uint8_t key_single_idx[4] = {2, 5, 3, 4};
            px[key_single_idx[dled.key_idx % 4U]] = dled.key_color;
        }

        /* D. Keyboard-Parity Connection / Channel Switch Indicator (LED5 + LED6) */
        if ((now < dled.dev_ind_until_ms || now < dled.ch_until_ms) && RING_LEN >= 6) {
            bool lit = true;
            struct led_rgb cc = conn_status_color_locked(now, &lit);
            if (lit) {
                px[4] = cc;
                px[5] = cc;
            }
        }
    } else if (can_light) {
        /* =====================================================================
         * USB FULL-POWER MODE (or user manually unlocked battery ambient ring)
         * ===================================================================== */
        uint8_t type_boost = (now < dled.typing_until_ms) ? 18U : 0U;

        /* 1. Ambient 360-deg Perimeter Ring Base Layer */
        if (ambient_active_locked()) {
            switch (dled.ring_mode) {
            case SOFLE_RING_RAINBOW: {
                uint16_t base_hue = (uint16_t)((now / 22U) % 360U);
                for (int i = 0; i < RING_LEN; i++) {
                    uint16_t ang = (i < (int)ARRAY_SIZE(ring_angle_deg))
                                       ? ring_angle_deg[i]
                                       : (uint16_t)((i * (360U / MAX(1, RING_LEN))) % 360U);
                    px[i] = hsv_to_rgb((base_hue + ang) % 360U, 255, 255);
                }
                break;
            }
            case SOFLE_RING_MAC84: {
                uint32_t shift = (uint32_t)((now / 900U) % 6U);
                uint8_t shimmer = tri_wave(now, 3200U, 72, 100);
                for (int i = 0; i < RING_LEN; i++) {
                    uint32_t band = ((uint32_t)i + shift) % 6U;
                    px[i] = scale_rgb(mac84_palette[band], shimmer);
                }
                break;
            }
            case SOFLE_RING_COMET: {
                uint32_t head = (uint32_t)((now / 110U) % RING_LEN);
                uint16_t hue = (uint16_t)(185U + tri_wave(now, 6000U, 0, 95));
                for (int i = 0; i < RING_LEN; i++) {
                    uint32_t dist = (head + RING_LEN - (uint32_t)i) % RING_LEN;
                    uint8_t val = (dist == 0U) ? 255U
                                  : (dist == 1U) ? 145U
                                  : (dist == 2U) ? 65U
                                  : (dist == 3U) ? 24U : 0U;
                    px[i] = hsv_to_rgb((hue + (uint16_t)(dist * 14U)) % 360U, 235, val);
                }
                break;
            }
            case SOFLE_RING_BREATHE: {
                uint8_t v = tri_wave(now, 4200U, 28, 220);
                uint16_t h = (uint16_t)(28U + tri_wave(now, 12000U, 0, 24));
                for (int i = 0; i < RING_LEN; i++) {
                    px[i] = hsv_to_rgb(h, 110, v);
                }
                break;
            }
            case SOFLE_RING_THEME: {
                /* Representative Theme-Synced & Keyboard-RGB-Synced Halo! */
                if (!dled.theme_on_pet && htel.rgb_ambient_on) {
                    /* On DASH/STAT/VIBE pages, echo keyboard's live RGB hue & wave */
                    uint16_t k_hue = htel.rgb_hue % 360U;
                    uint8_t wave = tri_wave(now, 2800U, 65, 100);
                    for (int i = 0; i < RING_LEN; i++) {
                        uint16_t off = (uint16_t)((i * 18U + (uint32_t)(now / 45U)) % 60U);
                        px[i] = hsv_to_rgb((k_hue + off) % 360U, 225,
                                           (uint8_t)MIN(255U, (uint32_t)wave * 2U + 45U + type_boost));
                    }
                } else if (dled.theme_id == SOFLE_ART_MAC84 || dled.theme_id == SOFLE_ART_HELLO84 ||
                           dled.theme_id == SOFLE_ART_EQ) {
                    /* Iconic Apple 6-color Macintosh rainbow */
                    uint32_t shift = (uint32_t)((now / 700U) % 6U);
                    uint8_t shimmer = tri_wave(now, 2400U, 72, 100);
                    for (int i = 0; i < RING_LEN; i++) {
                        px[i] = scale_rgb(mac84_palette[((uint32_t)i + shift) % 6U], shimmer);
                    }
                } else if (dled.theme_id == SOFLE_ART_SYNTH) {
                    /* Outrun 1984 vertical gradient: Crown=Sunset Gold, Flanks=Magenta, Chin=Cyan */
                    uint8_t pulse = tri_wave(now, 2200U, 75, 100);
                    for (int i = 0; i < RING_LEN; i++) {
                        struct led_rgb c = (i == 8 || i == 0 || i == 7)
                                               ? (struct led_rgb){255, 165, 35}
                                               : ((i == 1 || i == 6) ? (struct led_rgb){244, 60, 175}
                                                                     : (struct led_rgb){40, 215, 255});
                        px[i] = scale_rgb(c, pulse);
                    }
                } else if (dled.theme_id == SOFLE_ART_HELIX || dled.theme_id == SOFLE_ART_CUBE) {
                    /* Dual opposed cyan <-> rose orbiting double-helix / 4D comets */
                    uint32_t h1 = (uint32_t)((now / 115U) % RING_LEN);
                    uint32_t h2 = (h1 + (RING_LEN / 2U)) % RING_LEN;
                    for (int i = 0; i < RING_LEN; i++) {
                        uint32_t d1 = (h1 + RING_LEN - (uint32_t)i) % RING_LEN;
                        uint32_t d2 = (h2 + RING_LEN - (uint32_t)i) % RING_LEN;
                        if (d1 <= 2U) {
                            px[i] = scale_rgb((struct led_rgb){56, 210, 255},
                                              (d1 == 0U) ? 100 : (d1 == 1U ? 62 : 30));
                        } else if (d2 <= 2U) {
                            px[i] = scale_rgb((struct led_rgb){251, 90, 155},
                                              (d2 == 0U) ? 100 : (d2 == 1U ? 62 : 30));
                        } else {
                            px[i] = (struct led_rgb){14, 24, 42};
                        }
                    }
                } else if (dled.theme_id == SOFLE_ART_UNICORN) {
                    /* RX-0 Unicorn live Psycho-Frame aura (tracks Red/Blue/Divine Green/Banshee Gold/Phenex!) */
                    uint8_t breath = tri_wave(now, 1800U, 55, 100);
                    uint32_t spark = (uint32_t)((now / 120U) % RING_LEN);
                    for (int i = 0; i < RING_LEN; i++) {
                        struct led_rgb base = lerp_led_rgb(dled.theme_border, dled.theme_accent,
                                                           (uint8_t)(((i & 1) ? 75 : 40) + type_boost), 100);
                        px[i] = scale_rgb(base, breath);
                        if ((uint32_t)i == spark) {
                            px[i] = lerp_led_rgb(dled.theme_accent, (struct led_rgb){255, 255, 255}, 45, 100);
                        }
                    }
                } else {
                    /* Representative dual-tone theme halo w/ smooth orbiting highlight */
                    uint32_t head = (uint32_t)((now / 150U) % RING_LEN);
                    uint8_t breath = tri_wave(now, 3000U, 58, 96);
                    for (int i = 0; i < RING_LEN; i++) {
                        uint32_t dist = (head + RING_LEN - (uint32_t)i) % RING_LEN;
                        uint8_t mix = (dist == 0U) ? 100U : (dist == 1U) ? 70U : (dist == 2U) ? 45U : 20U;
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
            switch (dled.vibe_state) {
            case SOFLE_VIBE_VOICE: {
                uint8_t b = tri_wave(now, 1800U, 30, 255);
                for (int i = 0; i < RING_LEN; i++) {
                    uint8_t local = (i >= 2 && i <= 5) ? b : (uint8_t)((b * 7U) / 10U);
                    px[i] = (struct led_rgb){.r = 0, .g = local, .b = local};
                }
                break;
            }
            case SOFLE_VIBE_THINKING: {
                uint32_t head = (uint32_t)((now / 95U) % RING_LEN);
                for (int i = 0; i < RING_LEN; i++) {
                    uint32_t dist = (head + RING_LEN - (uint32_t)i) % RING_LEN;
                    uint8_t val = (dist == 0U) ? 255U
                                  : (dist == 1U) ? 160U
                                  : (dist == 2U) ? 75U
                                  : (dist == 3U) ? 25U : 12U;
                    px[i] = (struct led_rgb){.r = (uint8_t)(val / 10U),
                                             .g = (uint8_t)(val / 3U),
                                             .b = val};
                }
                break;
            }
            case SOFLE_VIBE_WAITING: {
                uint32_t ph = (uint32_t)(now % 1400U);
                bool on = (ph < 180U) || (ph >= 300U && ph < 480U);
                struct led_rgb col = on ? (struct led_rgb){255, 145, 0}
                                        : (struct led_rgb){28, 14, 0};
                for (int i = 0; i < RING_LEN; i++) {
                    px[i] = col;
                }
                break;
            }
            case SOFLE_VIBE_DONE: {
                uint8_t b = tri_wave(now, 1200U, 120, 240);
                for (int i = 0; i < RING_LEN; i++) {
                    px[i] = (struct led_rgb){.r = 0, .g = b, .b = (uint8_t)(b / 4U)};
                }
                break;
            }
            case SOFLE_VIBE_ERROR: {
                bool on = (((now / 150U) % 2U) == 0U);
                struct led_rgb col = on ? (struct led_rgb){255, 18, 18}
                                        : (struct led_rgb){0, 0, 0};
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
                /* Dim ambient backdrop gently to 45% so rose-crimson CAPS glow pops clearly! */
                for (int i = 0; i < RING_LEN; i++) {
                    px[i] = scale_rgb(px[i], 45);
                }
                uint8_t cb = (now < dled.caps_flash_until_ms)
                                 ? 100U
                                 : tri_wave(now, 2000U, 65, 100);
                struct led_rgb cap_col = scale_rgb((struct led_rgb){255, 24, 38}, cb);
                if (RING_LEN >= 9) {
                    px[7] = cap_col; /* Upper-Left Brow */
                    px[8] = cap_col; /* Top-Center Crown */
                    px[0] = cap_col; /* Upper-Right Brow */
                    px[5] = cap_col; /* Front Macintosh Badge */
                }
            }

            /* Active Layer Accent (1:1 w/ Sofle keyboard: L1=Cyan, L2=Amber, L3=Violet) */
            if (dled.active_layer > 0U && RING_LEN >= 6) {
                struct led_rgb lc = layer_status_color(dled.active_layer);
                px[4] = lc;
                if (!dled.caps_on) {
                    px[5] = lc;
                }
            }

            /* Persistent BLE Disconnected / Pairing Beacon on Front Macintosh Badge (LED6) */
            if (!dled.is_usb_transport && !dled.bt_connected && RING_LEN > DLED_BAT_STATUS_IDX) {
                bool lit = true;
                struct led_rgb bc = conn_status_color_locked(now, &lit);
                px[DLED_BAT_STATUS_IDX] = lit ? bc : (struct led_rgb){0, 0, 0};
            }
        }

        /* 4. Host Notification Accent on USB (front chin subtle sweep) */
        if (now < dled.notify_until_ms && dled.vibe_state == SOFLE_VIBE_IDLE && RING_LEN >= 6) {
            px[3] = dled.notify_color;
            px[4] = dled.notify_color;
            px[5] = dled.notify_color;
        }

        /* 5. Spatial Keypress Flash (lights the LEDs adjacent to physical buttons!) */
        if (now < dled.key_until_ms && RING_LEN >= 6) {
            switch (dled.key_idx % 4U) {
            case 0:
                px[2] = dled.key_color;
                px[3] = dled.key_color;
                break;
            case 1:
                px[5] = dled.key_color;
                px[4] = dled.key_color;
                break;
            case 2:
                px[3] = dled.key_color;
                px[4] = dled.key_color;
                break;
            default:
                px[4] = dled.key_color;
                px[5] = dled.key_color;
                break;
            }
        }

        /* 6. Keyboard-Parity Connection / Channel-Switch Spatial Ring Indicator (2.0 s) */
        if (now < dled.dev_ind_until_ms || now < dled.ch_until_ms) {
            bool lit = true;
            struct led_rgb cc = conn_status_color_locked(now, &lit);
            for (int i = 0; i < RING_LEN; i++) {
                px[i] = scale_rgb(px[i], 18); /* Subtle dim so active slot pops unmistakably */
            }
            if (lit && RING_LEN >= 9) {
                if (dled.is_usb_transport) {
                    px[6] = cc; /* Left USB-C flank */
                    px[7] = cc; /* Upper-Left */
                    px[8] = cc; /* Top Crown */
                    px[0] = cc; /* Upper-Right */
                } else {
                    /* Clockwise BT1..BT5 spatial slots across top & right halo */
                    static const uint8_t bt_slot_led[5] = {7, 8, 0, 1, 2};
                    px[bt_slot_led[dled.bt_profile % 5U]] = cc;
                }
                px[5] = cc; /* Front Macintosh Badge echoes exact status color */
            }
        }
    }

    if (use_single_scale) {
        brt_cap = CONFIG_SOFLE_DONGLE_LED_BAT_SINGLE_PCT;
    }

    /* Apply brightness ceiling & enforce hard current budget (protects 300 mA ALPS switch & LDO) */
    uint32_t sum_rgb = 0;
    for (int i = 0; i < RING_LEN; i++) {
        px[i] = scale_rgb(px[i], brt_cap);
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

    bool changed = (!dled.hw_initialized) || (any_lit != dled.rail_on) ||
                   (any_lit && memcmp(px, dled.last_pixels, sizeof(px)) != 0);
    bool rail_state = dled.rail_on;

    if (changed) {
        memcpy(dled.last_pixels, px, sizeof(px));
        dled.hw_initialized = true;
    }

    if (!dled_needs_timer_locked(now)) {
        k_timer_stop(&dled_timer);
    } else {
        uint32_t per = dled_timer_period_locked(now);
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

    /* On battery ECO, trigger brief localized notification flash on new state arrival */
    if (state != SOFLE_VIBE_IDLE && state != prev) {
        dled.notify_color = vibe_notify_color(state);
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
        {0, 235, 105},  /* K1 Choc Floppy: Emerald confirm */
        {245, 55, 35},  /* K2: Coral cancel/Esc */
        {0, 210, 240},  /* K3: Cyan dictation */
        {180, 95, 250}, /* K4: Violet page/channel */
    };
    k_mutex_lock(&dled_lock, K_FOREVER);
    dled.key_idx = key_idx;
    dled.key_color = key_colors[key_idx % 4U];
    dled.key_until_ms = k_uptime_get() + 280;
    dled_schedule_locked();
    k_mutex_unlock(&dled_lock);
}

void sofle_dongle_led_notify_pulse(uint8_t r, uint8_t g, uint8_t b, uint32_t duration_ms) {
    uint32_t dur = (duration_ms > 0U) ? duration_ms : CONFIG_SOFLE_DONGLE_LED_BAT_NOTIFY_MS;
    k_mutex_lock(&dled_lock, K_FOREVER);
    dled.notify_color = (struct led_rgb){r, g, b};
    dled.notify_until_ms = k_uptime_get() + (int64_t)dur;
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
    dled.dev_ind_until_ms = now + 2000;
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

/* --- Event Listeners --- */

static int dled_event_listener(const zmk_event_t *eh) {
    int64_t now = k_uptime_get();
    k_mutex_lock(&dled_lock, K_FOREVER);

    const struct zmk_position_state_changed *pos = as_zmk_position_state_changed(eh);
    if (pos) {
        if (pos->state) {
            dled.typing_until_ms = now + 320;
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
        dled.active_layer = (uint8_t)zmk_keymap_highest_layer_active();
        dled_schedule_locked();
        k_mutex_unlock(&dled_lock);
        return 0;
    }

    const struct zmk_hid_indicators_changed *hid = as_zmk_hid_indicators_changed(eh);
    if (hid) {
        bool new_caps = (hid->indicators & HID_INDICATOR_CAPS_LOCK) != 0;
        if (new_caps && !dled.caps_on) {
            dled.caps_flash_until_ms = now + 260;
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
