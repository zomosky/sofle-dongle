/*
 * Copyright (c) 2026 Sofle RGB v2.1 Improved
 * SPDX-License-Identifier: MIT
 *
 * Vertical 32x128 OLED Multi-Mode Hub for 0.91" SSD1306 (128x32) on LVGL 9:
 *   Top pinned bar: Output/Link + Dual Battery (L/R) + Layer + CAPS + RGB badge
 *   Switchable Pages (&sofle_oled OLED_NEXT / PREV / SET_*):
 *     Page 1 (PET):  Interactive Bongo Cat pixel pet (taps on keypress, sleeps w/ Zzz)
 *     Page 2 (WPM):  Live scrolling WPM / tap-rate waveform + Peak + Session Key Odometer
 *     Page 3 (DASH): RGB/Power/Current telemetry + Uptime + Burn-in-safe starfield animation
 *   Global Toast Popups:
 *     Encoder turn, RGB toggle/effect/brightness, Page switch, CAPS Lock, BT/USB switch
 */

#define DT_DRV_COMPAT zmk_behavior_sofle_oled

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <zephyr/device.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/atomic.h>
#if IS_ENABLED(CONFIG_CSPRNG_ENABLED) || IS_ENABLED(CONFIG_ENTROPY_GENERATOR)
#include <zephyr/random/random.h>
#endif
#if IS_ENABLED(CONFIG_SETTINGS)
#include <zephyr/settings/settings.h>
#endif

#include <lvgl.h>

#include <drivers/behavior.h>
#include <dt-bindings/zmk/hid_indicators.h>
#include <dt-bindings/zmk/sofle_custom.h>

#include <zmk/activity.h>
#include <zmk/battery.h>
#include <zmk/display.h>
#include <zmk/display/status_screen.h>
#include <zmk/event_manager.h>
#include <zmk/events/activity_state_changed.h>
#include <zmk/events/battery_state_changed.h>
#include <zmk/events/hid_indicators_changed.h>
#include <zmk/events/position_state_changed.h>
#include <zmk/events/sensor_event.h>
#if IS_ENABLED(CONFIG_USB_DEVICE_STACK)
#include <zmk/events/usb_conn_state_changed.h>
#include <zmk/usb.h>
#endif

#if !IS_ENABLED(CONFIG_ZMK_SPLIT) || IS_ENABLED(CONFIG_ZMK_SPLIT_ROLE_CENTRAL)
#define IS_CENTRAL_HALF 1
#include <zmk/ble.h>
#include <zmk/endpoints.h>
#include <zmk/events/ble_active_profile_changed.h>
#include <zmk/events/endpoint_changed.h>
#include <zmk/events/keycode_state_changed.h>
#include <zmk/events/layer_state_changed.h>
#include <zmk/events/wpm_state_changed.h>
#include <dt-bindings/zmk/hid_usage.h>
#include <dt-bindings/zmk/hid_usage_pages.h>
#include <zmk/hid_indicators.h>
#include <zmk/keymap.h>
#include <zmk/wpm.h>
#if IS_ENABLED(CONFIG_ZMK_SPLIT_BLE)
#include <zmk/split/central.h>
#endif
#else
#define IS_CENTRAL_HALF 0
#include <zmk/events/split_peripheral_status_changed.h>
#include <zmk/split/bluetooth/peripheral.h>
#endif
#include <zmk/workqueue.h>
#if IS_ENABLED(CONFIG_SOFLE_HALF_LEFT)
#define IS_LEFT_HALF 1
#elif IS_ENABLED(CONFIG_SOFLE_HALF_RIGHT)
#define IS_LEFT_HALF 0
#else
#define IS_LEFT_HALF IS_CENTRAL_HALF
#endif

#include <sofle_features.h>

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

/* Physical SSD1306 is 128x32; virtual vertical canvas is 32x128 */
#define PHYS_W 128
#define PHYS_H 32
#define VIRT_W 32
#define VIRT_H 128

#define WPM_HISTORY_LEN 28
#define TOAST_DURATION_MS 1000 /* Settings not permanently shown on screen (AUTO/CYCLE/ORDER/OS) */
#define TOAST_RGB_MS      750  /* RGB/PWR/BATT toasts (already visible on top bar / LEDs) */
#define TOAST_BRIEF_MS    650  /* PAGE / BT-USB / encoder turns (already visible on screen) */
#define MILESTONE_FX_MS   7000 /* 7.0s (56 frames @ 8 FPS) full-stage dual-screen easter egg */
#define OLED_KEY_COUNT_LIMIT 1000000000U /* Roll over cleanly at 1000M (999,999,999 -> 0) */
#define SLEEP_PET_IDLE_MS 10000
#define OLED_FAST_MS 125 /* 8 FPS during active typing / animations / toasts */
#define OLED_SLOW_MS 625 /* ~1.6 FPS when idle > 5s on non-animated pages */
#define OLED_SPLASH_MS 64 /* ~15.6 FPS silky smooth during boot & shallow-wake splashes */
#define OLED_BOOT_SPLASH_MS 3600 /* 3.6s cold boot / power-on / deep-sleep wake splash */
#define OLED_WAKE_SPLASH_MS 1050 /* 1.05s snappy shallow-sleep (IDLE->ACTIVE) wake splash */
#define OLED_IDLE_SLOWDOWN_MS 5000
#define OLED_CYCLE_SPD_COUNT 6

enum oled_splash_kind {
    OLED_SPLASH_NONE = 0,
    OLED_SPLASH_BOOT = 1, /* Power-on / reset / System-OFF deep-sleep wake */
    OLED_SPLASH_WAKE = 2, /* Shallow-sleep (IDLE -> ACTIVE) fast wake */
};

/* 6-level adjustable OLED auto-cycle interval table (fastest -> slowest) */
static const uint16_t oled_cycle_secs[OLED_CYCLE_SPD_COUNT] = {60, 300, 900, 1800, 3600, 14400};
static const char *const oled_cycle_labels[OLED_CYCLE_SPD_COUNT] = {
    "1MIN", "5MIN", "15M", "30M", "1H", "4H",
};

static uint8_t oled_default_cycle_spd_idx(void) {
    uint16_t target = CONFIG_SOFLE_OLED_AUTO_CYCLE_SEC;
    uint8_t best = 1; /* 5MIN default */
    uint32_t best_diff = 0xFFFFU;
    for (uint8_t i = 0; i < OLED_CYCLE_SPD_COUNT; i++) {
        uint32_t d = (oled_cycle_secs[i] > target) ? (oled_cycle_secs[i] - target)
                                                   : (target - oled_cycle_secs[i]);
        if (d < best_diff) {
            best_diff = d;
            best = i;
        }
    }
    return best;
}

#define CANVAS_FMT LV_COLOR_FORMAT_L8
#define CANVAS_BUF_BYTES                                                                           \
    LV_CANVAS_BUF_SIZE(PHYS_W, PHYS_H, LV_COLOR_FORMAT_GET_BPP(CANVAS_FMT),                        \
                       LV_DRAW_BUF_STRIDE_ALIGN)

static uint8_t lv_canvas_buf[CANVAS_BUF_BYTES] __aligned(LV_DRAW_BUF_ALIGN);
static uint8_t vfb[VIRT_H][VIRT_W]; /* 1 = lit pixel, 0 = dark */

static lv_obj_t *oled_canvas = NULL;
static atomic_t screen_ready = ATOMIC_INIT(0);

#define OLED_HOST_OS_COUNT 4
#if IS_CENTRAL_HALF
static const char *const oled_os_labels[OLED_HOST_OS_COUNT] = {"MAC", "WIN", "IOS", "LNX"};
#endif
#define OLED_RAND_BAG_ALL ((1UL << SOFLE_OLED_PAGE_COUNT) - 1UL)
#define OLED_LINK_PERIOD_MS 32000LL /* 256 ticks * 125ms = 32.0s exact power-of-2 ring */

static const char *const oled_page_labels[SOFLE_OLED_PAGE_COUNT] = {
    "1 PET", "2 WPM", "3 DSH", "4 LUN", "5 MTX", "6 RDR", "7 HLX", "8 CUB", "9 GRD", "10GLB",
    "11EYE", "12WLK", "13FSH", "14DUL", "15WVE", "16STM", "17TOP", "18TRN", "19DNT", "20WRP",
};

static inline bool oled_is_linked_page(uint8_t p) {
    return (p >= SOFLE_OLED_PAGE_EYES && p < SOFLE_OLED_PAGE_COUNT);
}

/* Special-key expressive animation triggers (Space / Enter / Tab / Caps / Backspace-Esc) */
enum oled_key_fx {
    OLED_FX_NONE  = 0,
    OLED_FX_SPACE = 1, /* Jump / double-paw / bubbles / sonar ping / bass peak */
    OLED_FX_ENTER = 2, /* Celebrate / hearts & confetti / mega laser / summon lightning */
    OLED_FX_TAB   = 3, /* Zoom dash / spin turn / sweep scan */
    OLED_FX_CAPS  = 4, /* Instant fierce burst (paired with sustained caps_on) */
    OLED_FX_BSPC  = 5, /* Startled flinch / brake skid / shield block / undo glitch */
};

/* Full-stage 1000-key milestone easter eggs (1.0s, text-free, synced L+R) */
enum oled_milestone_fx {
    OLED_MS_NONE      = 0,
    OLED_MS_FIREWORKS = 1, /* 1. Full-sky multi-burst fireworks + city skyline */
    OLED_MS_TORNADO   = 2, /* 2. Towering supercell spinning tornado vortex */
    OLED_MS_DRAGON    = 3, /* 3. Dual-screen swooping alien dragon + plasma breath */
    OLED_MS_UFO       = 4, /* 4. Flying saucer tractor beam abduction */
    OLED_MS_METEORS   = 5, /* 5. 68px blazing diagonal meteor shower + crater flashes */
    OLED_MS_ROCKET    = 6, /* 6. Dual staggered rocket liftoff into orbit */
    OLED_MS_WHALE     = 7, /* 7. Giant pixel whale breaching across dual ocean */
    OLED_MS_SUPERNOVA = 8, /* 8. Dual-screen black-hole implosion -> supernova shockwave */
    OLED_MS_COUNT     = 8,
};

static inline int64_t oled_fx_duration_ms(uint8_t fx) {
    switch (fx) {
    case OLED_FX_SPACE: return 650;
    case OLED_FX_ENTER: return 850;
    case OLED_FX_TAB:   return 700;
    case OLED_FX_CAPS:  return 900;
    case OLED_FX_BSPC:  return 550;
    default:            return 0;
    }
}

static inline uint8_t oled_active_host_slot_locked(void);

struct oled_state {
    uint8_t page;
    bool awake;

    /* Power & connectivity */
    uint8_t batt_local;
    uint8_t batt_remote;
    bool batt_remote_valid;
    bool usb_powered;

#if IS_CENTRAL_HALF
    enum zmk_transport transport;
    uint8_t bt_profile;
    bool bt_connected;
    bool bt_bonded;
    uint8_t layer_idx;
    char layer_name[8];
    /* Per-slot OS label: 0..4 = BT1..BT5, 5 = USB (0=MAC,1=WIN,2=IOS,3=LNX) */
    uint8_t host_os[6];
    /* Independent non-linked tracking + automatic join on linked pages */
    uint8_t right_page;
    uint8_t last_nonlinked_l;
    uint8_t last_nonlinked_r;
#else
    bool split_connected;
#endif

    bool caps_on;
    bool num_on;

    /* Typing & WPM telemetry */
    uint32_t key_count;
    uint16_t keys_this_sec;
    uint8_t wpm_curr;
    uint8_t wpm_peak;
    uint8_t wpm_hist[WPM_HISTORY_LEN];
    int64_t last_key_ms;
    uint8_t bongo_tap_toggle; /* 0 = left paw, 1 = right paw */
    int64_t bongo_tap_until_ms;

    /* Toast popup */
    char toast_l1[10];
    char toast_l2[10];
    int8_t toast_os; /* -1 = plain text toast; 0..3 = draw 7x7 OS pixel logo beside toast_l2 */
    int64_t toast_until_ms;

    /* Animation tick counter & adaptive FPS state */
    uint32_t frame;
    int64_t last_wpm_sample_ms;
    uint32_t curr_period_ms;

    /* Automatic carousel cycling across all 20 OLED effects + shallow-sleep bar */
    bool auto_cycle;
    bool auto_random;      /* true = non-repeating random theme shuffle; false = sequential */
    uint8_t cycle_spd_idx; /* 0..5 index into oled_cycle_secs[] */
    uint32_t rand_bag_mask;/* 20-bit shuffle bag ensuring all themes rotate without repeats */
    uint32_t rng_state;
    int64_t last_auto_cycle_ms;
    int64_t last_activity_ms;
    int64_t boot_ref_ms;

    /* Dual-screen linked state (EYES..STRM + 3D MESH / TRNCH / DONUT / WARP) */
    uint16_t link_tick;     /* 0..255 crystal-clock phase-locked 8Hz tick across L+R */
    uint16_t prev_step_tick;/* 0xFFFF sentinel; gates physics to strictly once per 125ms tick */
    int64_t link_epoch_ms;  /* Shared 32s ring epoch phase-locked via sub-tick BLE sync */
    bool link_clock_locked; /* True once Peripheral snaps to Central crystal phase */
    int8_t trench_roll_q;   /* Symmetrically damped -12..+12 bank/yaw for TRNCH & WARP */
    uint8_t eye_gaze;       /* EYES/TRNCH/WARP: side 0..5 | FISH/DUEL/WAVE/MESH: side 1=L, 2=R */
    uint8_t eye_mood;       /* EYES: mood 0..5 | WALK: 0=active,1=sleep | 3D/others: 0..4,5=idle */
    int64_t gaze_lock_until;
    int16_t pet_world_x;    /* Shared 68px world X (cat/fish/bolt/pulse/lightning/mesh crest) */
    bool pet_dir_left;      /* Shared direction/side flag across L+R */
    bool pet_dash;          /* Shared active-event flag (dash/food/bolt/pulse/flash/light_alt) */
    bool link_sync_dirty;   /* Deferred reactive sync latch so 200ms debounce never drops events */
    int16_t food_y;         /* FISH: falling food pellet Y (46..96) */
    uint8_t duel_hit_ttl;   /* DUEL: impact shield spark countdown */
    bool duel_hit_right;    /* DUEL: true = hit Right fighter, false = hit Left */
    uint8_t storm_flash_ttl;/* STORM: lightning bolt frame countdown */
    int64_t last_link_sync_ms;
    int64_t last_link_react_ms; /* Anti-thrash typing cooldown across dual-screen linked modes */
    /* Solo 3D interactive animation state (HELIX / CUBE / GRID / GLOBE) */
    uint32_t solo3d_phase;  /* Smooth WPM-accumulated phase (never jumps on WPM change) */
    uint8_t cube_shape;     /* 0=CUBE, 1=OCTA, 2=TESS, 3=PYRA (cycled by SPACE) */
    bool helix_rev;         /* Reversed DNA spin direction (toggled by SPACE) */
    bool globe_tilt_flip;   /* Flipped Saturn ring inclination (toggled by SPACE) */
    /* Special-key expressive emotes (synced across L+R via OLED_SYNC_META free bits) */
    uint8_t key_fx;
    int64_t key_fx_start_ms;
    int64_t key_fx_until_ms;
    int64_t last_fx_sync_ms;
    int64_t last_handled_fx_ms;
    /* 1000-key milestone full-stage easter eggs (8 text-free spectacles, shuffle-bag) */
    uint8_t milestone_kind;
    uint8_t milestone_last;
    uint8_t egg_bag_mask;
    int64_t milestone_start_ms;
    int64_t milestone_until_ms;
    /* Boot / deep-sleep wake (3.6s) & shallow-sleep wake (1.05s) splash animations */
    uint8_t splash_kind;
    int64_t splash_start_ms;
    int64_t splash_until_ms;
};

static struct oled_state ost = {
    .page = CONFIG_SOFLE_OLED_DEFAULT_MODE,
    .awake = true,
    .batt_local = 100,
    .batt_remote = 0,
    .batt_remote_valid = false,
    .usb_powered = false,
#if IS_CENTRAL_HALF
    .transport = ZMK_TRANSPORT_BLE,
    .bt_profile = 0,
    .bt_connected = false,
    .bt_bonded = false,
    .layer_idx = 0,
    .layer_name = "BASE",
    .host_os = {0, 1, 2, 0, 3, 0}, /* BT1:MAC, BT2:WIN, BT3:IOS, BT4:MAC, BT5:LNX, USB:MAC */
    .right_page = (CONFIG_SOFLE_OLED_DEFAULT_MODE >= SOFLE_OLED_PAGE_EYES)
                      ? CONFIG_SOFLE_OLED_DEFAULT_MODE
                      : ((CONFIG_SOFLE_OLED_DEFAULT_MODE + 5) % SOFLE_OLED_PAGE_EYES),
    .last_nonlinked_l = (CONFIG_SOFLE_OLED_DEFAULT_MODE < SOFLE_OLED_PAGE_EYES)
                            ? CONFIG_SOFLE_OLED_DEFAULT_MODE
                            : 0,
    .last_nonlinked_r = (CONFIG_SOFLE_OLED_DEFAULT_MODE < SOFLE_OLED_PAGE_EYES)
                            ? ((CONFIG_SOFLE_OLED_DEFAULT_MODE + 5) % SOFLE_OLED_PAGE_EYES)
                            : 5,
#else
    .split_connected = false,
#endif
    .caps_on = false,
    .num_on = false,
    .key_count = 0,
    .keys_this_sec = 0,
    .wpm_curr = 0,
    .wpm_peak = 0,
    .wpm_hist = {0},
    .last_key_ms = 0,
    .bongo_tap_toggle = 0,
    .bongo_tap_until_ms = 0,
    .toast_l1 = "",
    .toast_l2 = "",
    .toast_os = -1,
    .toast_until_ms = 0,
    .frame = 0,
    .last_wpm_sample_ms = 0,
    .curr_period_ms = OLED_FAST_MS,
    .auto_cycle = IS_ENABLED(CONFIG_SOFLE_OLED_AUTO_CYCLE_DEFAULT),
    .auto_random = IS_ENABLED(CONFIG_SOFLE_OLED_AUTO_RANDOM_DEFAULT),
    .cycle_spd_idx = OLED_CYCLE_SPD_COUNT, /* Sentinel resolved from Kconfig/NVS on init */
    .rand_bag_mask = OLED_RAND_BAG_ALL,
    .rng_state = 0U,
    .last_auto_cycle_ms = 0,
    .last_activity_ms = 0,
    .boot_ref_ms = 0,
    .link_tick = 0,
    .prev_step_tick = 0xFFFFU,
    .link_epoch_ms = 0,
    .link_clock_locked = false,
    .trench_roll_q = 0,
    .eye_gaze = 0,
    .eye_mood = 0,
    .gaze_lock_until = 0,
    .pet_world_x = 6,
    .pet_dir_left = false,
    .pet_dash = false,
    .link_sync_dirty = false,
    .food_y = 46,
    .duel_hit_ttl = 0,
    .duel_hit_right = false,
    .storm_flash_ttl = 0,
    .last_link_sync_ms = 0,
    .last_link_react_ms = 0,
    .solo3d_phase = 0,
    .cube_shape = 0,
    .helix_rev = false,
    .globe_tilt_flip = false,
    .key_fx = OLED_FX_NONE,
    .key_fx_start_ms = 0,
    .key_fx_until_ms = 0,
    .last_fx_sync_ms = 0,
    .last_handled_fx_ms = -1,
    .milestone_kind = OLED_MS_NONE,
    .milestone_last = OLED_MS_NONE,
    .egg_bag_mask = 0xFFU,
    .milestone_start_ms = 0,
    .milestone_until_ms = 0,
    .splash_kind = OLED_SPLASH_NONE,
    .splash_start_ms = 0,
    .splash_until_ms = 0,
};

static K_MUTEX_DEFINE(oled_lock);

static inline uint8_t oled_active_fx_locked(int64_t now) {
    return (ost.key_fx != OLED_FX_NONE && now < ost.key_fx_until_ms) ? ost.key_fx : OLED_FX_NONE;
}

static inline int64_t oled_cycle_interval_ms_locked(void) {
    uint8_t idx = MIN(ost.cycle_spd_idx, (uint8_t)(OLED_CYCLE_SPD_COUNT - 1));
    return (int64_t)oled_cycle_secs[idx] * 1000LL;
}

static inline uint8_t oled_active_host_slot_locked(void) {
#if IS_CENTRAL_HALF
    return (ost.transport == ZMK_TRANSPORT_USB) ? 5U : (ost.bt_profile % 5U);
#else
    return 0U;
#endif
}

static uint32_t oled_rand_next_locked(int64_t now) {
    uint32_t x = ost.rng_state;
    if (x == 0U) {
        x = 0x6D2B79F5U ^ (uint32_t)k_cycle_get_32() ^ (uint32_t)now;
#if IS_ENABLED(CONFIG_CSPRNG_ENABLED) || IS_ENABLED(CONFIG_ENTROPY_GENERATOR)
        x ^= sys_rand32_get();
#endif
    }
    x ^= (uint32_t)k_cycle_get_32() ^ ((uint32_t)ost.key_count * 2654435761U) ^
         ((uint32_t)ost.frame << 13) ^ (uint32_t)now;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    if (x == 0U) {
        x = 0xA341316CU;
    }
    ost.rng_state = x;
    return x;
}

static uint8_t oled_pick_random_page_locked(int64_t now) {
    uint32_t cand = ost.rand_bag_mask & ~(1UL << ost.page);
    if (cand == 0U) {
        ost.rand_bag_mask = OLED_RAND_BAG_ALL;
        cand = ost.rand_bag_mask & ~(1UL << ost.page);
    }
    uint8_t list[SOFLE_OLED_PAGE_COUNT];
    uint8_t cnt = 0;
    for (uint8_t p = 0; p < SOFLE_OLED_PAGE_COUNT; p++) {
        if ((cand & (1UL << p)) != 0U) {
            list[cnt++] = p;
        }
    }
    uint8_t chosen = (cnt > 0U) ? list[oled_rand_next_locked(now) % cnt]
                                : (uint8_t)((ost.page + 1U) % SOFLE_OLED_PAGE_COUNT);
    ost.rand_bag_mask &= ~(1UL << chosen);
    return chosen;
}

static uint8_t oled_pick_milestone_egg_locked(int64_t now) {
    uint8_t last_bit =
        (ost.milestone_last >= 1U && ost.milestone_last <= OLED_MS_COUNT)
            ? (uint8_t)(1U << (ost.milestone_last - 1U))
            : 0U;
    uint8_t cand = (uint8_t)(ost.egg_bag_mask & (uint8_t)~last_bit);
    if (cand == 0U) {
        ost.egg_bag_mask = 0xFFU;
        cand = (uint8_t)(ost.egg_bag_mask & (uint8_t)~last_bit);
    }
    uint8_t list[OLED_MS_COUNT];
    uint8_t cnt = 0;
    for (uint8_t i = 0; i < OLED_MS_COUNT; i++) {
        if ((cand & (1U << i)) != 0U) {
            list[cnt++] = (uint8_t)(i + 1U);
        }
    }
    uint8_t chosen = (cnt > 0U) ? list[oled_rand_next_locked(now) % cnt] : OLED_MS_FIREWORKS;
    ost.egg_bag_mask &= (uint8_t)~(1U << (chosen - 1U));
    ost.milestone_last = chosen;
    return chosen;
}

#if IS_CENTRAL_HALF
static bool oled_ensure_distinct_solo_locked(void) {
    const uint8_t solo_cnt = SOFLE_OLED_PAGE_EYES;
    const uint8_t half_bank = (uint8_t)(solo_cnt / 2U);
    if (ost.last_nonlinked_l == ost.last_nonlinked_r) {
        ost.last_nonlinked_r = (uint8_t)((ost.last_nonlinked_l + half_bank) % solo_cnt);
    }
    if (!oled_is_linked_page(ost.page) && ost.page == ost.right_page) {
        ost.right_page = (uint8_t)((ost.page + half_bank) % solo_cnt);
        ost.last_nonlinked_l = ost.page;
        ost.last_nonlinked_r = ost.right_page;
        return true;
    }
    return false;
}

static uint8_t oled_step_carousel_locked(bool forward) {
    const uint8_t solo_cnt = SOFLE_OLED_PAGE_EYES;
    const uint8_t half_bank = (uint8_t)(solo_cnt / 2U);
    uint8_t next_l = forward
                         ? (uint8_t)((ost.page + 1U) % SOFLE_OLED_PAGE_COUNT)
                         : (uint8_t)((ost.page + SOFLE_OLED_PAGE_COUNT - 1U) %
                                     SOFLE_OLED_PAGE_COUNT);
    if (oled_is_linked_page(next_l)) {
        ost.right_page = next_l;
    } else {
        /* Keep Left & Right on distinct solo themes across full 20-page cycles,
         * preserving any custom user L/R offset (1..9) and defaulting to half-bank (+5). */
        uint8_t offset =
            (uint8_t)((ost.last_nonlinked_r + solo_cnt - ost.last_nonlinked_l) % solo_cnt);
        if (offset == 0U) {
            offset = half_bank;
        }
        uint8_t next_r = (uint8_t)((next_l + offset) % solo_cnt);
        ost.right_page = next_r;
        ost.last_nonlinked_l = next_l;
        ost.last_nonlinked_r = next_r;
    }
    ost.rand_bag_mask &= ~(1UL << next_l);
    return next_l;
}

static uint8_t oled_step_random_carousel_locked(int64_t now) {
    uint8_t next_l = oled_pick_random_page_locked(now);
    if (oled_is_linked_page(next_l)) {
        ost.right_page = next_l;
    } else {
        /* Pick a fresh random solo theme for Right distinct from both next_l and prev Right */
        uint8_t r_cands[SOFLE_OLED_PAGE_EYES];
        uint8_t r_cnt = 0;
        for (uint8_t p = 0; p < SOFLE_OLED_PAGE_EYES; p++) {
            if (p != next_l && p != ost.right_page) {
                r_cands[r_cnt++] = p;
            }
        }
        uint8_t next_r = (r_cnt > 0U) ? r_cands[oled_rand_next_locked(now) % r_cnt]
                                      : (uint8_t)((next_l + 5U) % SOFLE_OLED_PAGE_EYES);
        ost.right_page = next_r;
        ost.last_nonlinked_l = next_l;
        ost.last_nonlinked_r = next_r;
    }
    return next_l;
}
#endif

#if IS_ENABLED(CONFIG_SETTINGS)
struct oled_saved_prefs_v3 {
    uint8_t ver;
    uint8_t auto_cycle;
    uint8_t cycle_spd_idx;
    uint8_t host_os[6];
};

struct oled_saved_prefs_v4 {
    uint8_t ver;
    uint8_t auto_cycle;
    uint8_t cycle_spd_idx;
    uint8_t host_os[6];
    uint8_t page;
    uint8_t right_page;
    uint8_t last_nonlinked_l;
    uint8_t last_nonlinked_r;
};

struct oled_saved_prefs_v5 {
    uint8_t ver;
    uint8_t auto_cycle;
    uint8_t cycle_spd_idx;
    uint8_t host_os[6];
    uint8_t page;
    uint8_t right_page;
    uint8_t last_nonlinked_l;
    uint8_t last_nonlinked_r;
    uint8_t auto_random;
};

struct oled_saved_prefs {
    uint8_t ver;
    uint8_t auto_cycle;
    uint8_t cycle_spd_idx;
    uint8_t host_os[6];
    uint8_t page;
    uint8_t right_page;
    uint8_t last_nonlinked_l;
    uint8_t last_nonlinked_r;
    uint8_t auto_random;
    uint8_t reserved[2];
    uint32_t key_count;
};

static struct oled_saved_prefs last_saved_prefs;
static bool has_saved_prefs;

static inline uint8_t oled_migrate_v6_page(uint8_t old_p) {
    if (old_p < 6U) {
        return old_p;
    }
    if (old_p < 12U) {
        return (uint8_t)(old_p + 4U); /* Legacy 12-page linked 6..11 -> 20-page linked 10..15 */
    }
    return 0U;
}

static void oled_build_prefs_locked(struct oled_saved_prefs *out) {
    memset(out, 0, sizeof(*out));
    out->ver = 7;
    out->auto_cycle = ost.auto_cycle ? 1 : 0;
    out->cycle_spd_idx = (ost.cycle_spd_idx < OLED_CYCLE_SPD_COUNT)
                             ? ost.cycle_spd_idx
                             : oled_default_cycle_spd_idx();
    out->page = ost.page % SOFLE_OLED_PAGE_COUNT;
    out->auto_random = ost.auto_random ? 1 : 0;
    out->key_count = ost.key_count;
#if IS_CENTRAL_HALF
    memcpy(out->host_os, ost.host_os, sizeof(out->host_os));
    out->right_page = ost.right_page % SOFLE_OLED_PAGE_COUNT;
    out->last_nonlinked_l = ost.last_nonlinked_l % SOFLE_OLED_PAGE_EYES;
    out->last_nonlinked_r = ost.last_nonlinked_r % SOFLE_OLED_PAGE_EYES;
#else
    out->right_page = out->page;
    out->last_nonlinked_l = 0;
    out->last_nonlinked_r = 5;
#endif
}

static void oled_save_work_fn(struct k_work *work) {
    ARG_UNUSED(work);
    struct oled_saved_prefs prefs;
    k_mutex_lock(&oled_lock, K_FOREVER);
    oled_build_prefs_locked(&prefs);
    bool unchanged = has_saved_prefs && (memcmp(&prefs, &last_saved_prefs, sizeof(prefs)) == 0);
    k_mutex_unlock(&oled_lock);
    if (unchanged) {
        return;
    }
    if (settings_save_one("sofle_oled/prefs", &prefs, sizeof(prefs)) == 0) {
        k_mutex_lock(&oled_lock, K_FOREVER);
        last_saved_prefs = prefs;
        has_saved_prefs = true;
        k_mutex_unlock(&oled_lock);
    }
}

static K_WORK_DELAYABLE_DEFINE(oled_save_work, oled_save_work_fn);

static int oled_settings_set(const char *name, size_t len, settings_read_cb read_cb,
                             void *cb_arg) {
    const char *next;
    if (settings_name_steq(name, "prefs", &next) && !next) {
        if (len == sizeof(struct oled_saved_prefs)) {
            struct oled_saved_prefs prefs = {0};
            int rc = read_cb(cb_arg, &prefs, sizeof(prefs));
            if (rc != (int)sizeof(prefs) || (prefs.ver != 7 && prefs.ver != 6)) {
                return (rc < 0) ? rc : -EINVAL;
            }
            bool from_v6 = (prefs.ver == 6);
            k_mutex_lock(&oled_lock, K_FOREVER);
            ost.auto_cycle = (prefs.auto_cycle != 0);
            ost.auto_random = (prefs.auto_random != 0);
            ost.key_count = prefs.key_count % OLED_KEY_COUNT_LIMIT;
            if (prefs.cycle_spd_idx < OLED_CYCLE_SPD_COUNT) {
                ost.cycle_spd_idx = prefs.cycle_spd_idx;
            }
            uint8_t lp = from_v6 ? oled_migrate_v6_page(prefs.page) : prefs.page;
            if (lp < SOFLE_OLED_PAGE_COUNT) {
                ost.page = lp;
            }
#if IS_CENTRAL_HALF
            for (int i = 0; i < 6; i++) {
                ost.host_os[i] = prefs.host_os[i] % OLED_HOST_OS_COUNT;
            }
            uint8_t rp = from_v6 ? oled_migrate_v6_page(prefs.right_page) : prefs.right_page;
            if (rp < SOFLE_OLED_PAGE_COUNT) {
                ost.right_page = rp;
            }
            if (prefs.last_nonlinked_l < SOFLE_OLED_PAGE_EYES) {
                ost.last_nonlinked_l = prefs.last_nonlinked_l;
            }
            if (prefs.last_nonlinked_r < SOFLE_OLED_PAGE_EYES) {
                ost.last_nonlinked_r = prefs.last_nonlinked_r;
            }
            /* Guarantee L+R stay matched if either restored page is dual-screen linked */
            if (oled_is_linked_page(ost.page)) {
                ost.right_page = ost.page;
            } else if (oled_is_linked_page(ost.right_page)) {
                ost.page = ost.right_page;
            } else {
                ost.last_nonlinked_l = ost.page;
                ost.last_nonlinked_r = ost.right_page;
            }
            /* Self-heal legacy NVS where auto-cycle had collapsed L/R onto the same solo page */
            if (ost.auto_cycle) {
                (void)oled_ensure_distinct_solo_locked();
            }
#endif
            ost.rand_bag_mask = OLED_RAND_BAG_ALL & ~(1UL << ost.page);
            struct oled_saved_prefs normalized;
            oled_build_prefs_locked(&normalized);
            if (!from_v6 && memcmp(&normalized, &prefs, sizeof(prefs)) == 0) {
                last_saved_prefs = prefs;
                has_saved_prefs = true;
            }
            k_mutex_unlock(&oled_lock);
            return 0;
        }
        if (len == sizeof(struct oled_saved_prefs_v5)) {
            /* Seamless migration from v5 saved settings (adds persistent key_count + 20 pages) */
            struct oled_saved_prefs_v5 v5 = {0};
            int rc = read_cb(cb_arg, &v5, sizeof(v5));
            if (rc != (int)sizeof(v5) || v5.ver != 5) {
                return (rc < 0) ? rc : -EINVAL;
            }
            k_mutex_lock(&oled_lock, K_FOREVER);
            ost.auto_cycle = (v5.auto_cycle != 0);
            ost.auto_random = (v5.auto_random != 0);
            if (v5.cycle_spd_idx < OLED_CYCLE_SPD_COUNT) {
                ost.cycle_spd_idx = v5.cycle_spd_idx;
            }
            ost.page = oled_migrate_v6_page(v5.page);
#if IS_CENTRAL_HALF
            for (int i = 0; i < 6; i++) {
                ost.host_os[i] = v5.host_os[i] % OLED_HOST_OS_COUNT;
            }
            ost.right_page = oled_migrate_v6_page(v5.right_page);
            if (v5.last_nonlinked_l < SOFLE_OLED_PAGE_EYES) {
                ost.last_nonlinked_l = v5.last_nonlinked_l;
            }
            if (v5.last_nonlinked_r < SOFLE_OLED_PAGE_EYES) {
                ost.last_nonlinked_r = v5.last_nonlinked_r;
            }
            if (oled_is_linked_page(ost.page)) {
                ost.right_page = ost.page;
            } else if (oled_is_linked_page(ost.right_page)) {
                ost.page = ost.right_page;
            } else {
                ost.last_nonlinked_l = ost.page;
                ost.last_nonlinked_r = ost.right_page;
            }
            if (ost.auto_cycle) {
                (void)oled_ensure_distinct_solo_locked();
            }
#endif
            ost.rand_bag_mask = OLED_RAND_BAG_ALL & ~(1UL << ost.page);
            k_mutex_unlock(&oled_lock);
            return 0;
        }
        if (len == sizeof(struct oled_saved_prefs_v4)) {
            /* Seamless migration from v4 saved settings (enables random default + 20 pages) */
            struct oled_saved_prefs_v4 v4 = {0};
            int rc = read_cb(cb_arg, &v4, sizeof(v4));
            if (rc != (int)sizeof(v4) || v4.ver != 4) {
                return (rc < 0) ? rc : -EINVAL;
            }
            k_mutex_lock(&oled_lock, K_FOREVER);
            ost.auto_cycle = (v4.auto_cycle != 0);
            ost.auto_random = IS_ENABLED(CONFIG_SOFLE_OLED_AUTO_RANDOM_DEFAULT);
            if (v4.cycle_spd_idx < OLED_CYCLE_SPD_COUNT) {
                ost.cycle_spd_idx = v4.cycle_spd_idx;
            }
            ost.page = oled_migrate_v6_page(v4.page);
#if IS_CENTRAL_HALF
            for (int i = 0; i < 6; i++) {
                ost.host_os[i] = v4.host_os[i] % OLED_HOST_OS_COUNT;
            }
            ost.right_page = oled_migrate_v6_page(v4.right_page);
            if (v4.last_nonlinked_l < SOFLE_OLED_PAGE_EYES) {
                ost.last_nonlinked_l = v4.last_nonlinked_l;
            }
            if (v4.last_nonlinked_r < SOFLE_OLED_PAGE_EYES) {
                ost.last_nonlinked_r = v4.last_nonlinked_r;
            }
            if (oled_is_linked_page(ost.page)) {
                ost.right_page = ost.page;
            } else if (oled_is_linked_page(ost.right_page)) {
                ost.page = ost.right_page;
            } else {
                ost.last_nonlinked_l = ost.page;
                ost.last_nonlinked_r = ost.right_page;
            }
            if (ost.auto_cycle) {
                (void)oled_ensure_distinct_solo_locked();
            }
#endif
            ost.rand_bag_mask = OLED_RAND_BAG_ALL & ~(1UL << ost.page);
            k_mutex_unlock(&oled_lock);
            return 0;
        }
        if (len == sizeof(struct oled_saved_prefs_v3)) {
            /* Seamless migration from v3 saved settings */
            struct oled_saved_prefs_v3 v3 = {0};
            int rc = read_cb(cb_arg, &v3, sizeof(v3));
            if (rc != (int)sizeof(v3) || v3.ver != 3) {
                return (rc < 0) ? rc : -EINVAL;
            }
            k_mutex_lock(&oled_lock, K_FOREVER);
            ost.auto_cycle = (v3.auto_cycle != 0);
            if (v3.cycle_spd_idx < OLED_CYCLE_SPD_COUNT) {
                ost.cycle_spd_idx = v3.cycle_spd_idx;
            }
#if IS_CENTRAL_HALF
            for (int i = 0; i < 6; i++) {
                ost.host_os[i] = v3.host_os[i] % OLED_HOST_OS_COUNT;
            }
#endif
            k_mutex_unlock(&oled_lock);
            return 0;
        }
        return -EINVAL;
    }
    return -ENOENT;
}

SETTINGS_STATIC_HANDLER_DEFINE(sofle_oled, "sofle_oled", NULL, oled_settings_set, NULL, NULL);

static void oled_queue_save(void) {
    /* Run NVS Flash writes on preemptible lowprio workqueue so BLE host sys_work_q never blocks */
    k_work_reschedule_for_queue(zmk_workqueue_lowprio_work_q(), &oled_save_work,
                                K_MSEC(CONFIG_ZMK_SETTINGS_SAVE_DEBOUNCE));
}

static void oled_flush_save_if_pending(bool sync_now) {
    /* Persist auto-cycled page & lifetime key_count on IDLE/SLEEP (oled_save_work_fn
     * compares against last_saved_prefs so unchanged state triggers ZERO Flash writes). */
    if (sync_now) {
        k_work_cancel_delayable(&oled_save_work);
        oled_save_work_fn(NULL);
    } else {
        k_work_reschedule_for_queue(zmk_workqueue_lowprio_work_q(), &oled_save_work, K_NO_WAIT);
    }
}
#else
static void oled_queue_save(void) {}
static void oled_flush_save_if_pending(bool sync_now) { ARG_UNUSED(sync_now); }
#endif

/* ============================================================================
 * Hand-Crafted Bold 5x7 Pixel Font (uppercase ASCII + digits + symbols)
 * Every glyph is tuned for 2px bold stroke weight with crisp 1px counters
 * (zero blobbing on both dark canvas and inverted pills).
 * Each glyph is 5 columns x 7 rows (LSB = top row).
 * ============================================================================ */
static const uint8_t *get_glyph_5x7(char c) {
    static const uint8_t g_space[5] = {0x00, 0x00, 0x00, 0x00, 0x00};
    static const uint8_t g_digits[10][5] = {
        {0x3E, 0x7F, 0x63, 0x7F, 0x3E}, /* 0 */
        {0x60, 0x66, 0x7F, 0x7F, 0x60}, /* 1 */
        {0x72, 0x7B, 0x69, 0x6F, 0x66}, /* 2 */
        {0x63, 0x6B, 0x6B, 0x7F, 0x36}, /* 3 */
        {0x1C, 0x1A, 0x7F, 0x7F, 0x18}, /* 4 */
        {0x6F, 0x6F, 0x4B, 0x7B, 0x33}, /* 5 */
        {0x3E, 0x7F, 0x49, 0x79, 0x31}, /* 6 */
        {0x03, 0x73, 0x7B, 0x0F, 0x07}, /* 7 */
        {0x36, 0x7F, 0x49, 0x7F, 0x36}, /* 8 */
        {0x46, 0x4F, 0x49, 0x7F, 0x3E}, /* 9 */
    };
    static const uint8_t g_alpha[26][5] = {
        {0x7E, 0x7F, 0x13, 0x7F, 0x7E}, /* A */
        {0x7F, 0x7F, 0x49, 0x7F, 0x36}, /* B */
        {0x3E, 0x7F, 0x63, 0x63, 0x63}, /* C */
        {0x7F, 0x7F, 0x63, 0x3E, 0x1C}, /* D */
        {0x7F, 0x7F, 0x6B, 0x6B, 0x63}, /* E */
        {0x7F, 0x7F, 0x1B, 0x1B, 0x03}, /* F */
        {0x3E, 0x7F, 0x63, 0x7B, 0x3B}, /* G */
        {0x7F, 0x7F, 0x18, 0x7F, 0x7F}, /* H */
        {0x41, 0x7F, 0x7F, 0x7F, 0x41}, /* I */
        {0x30, 0x70, 0x60, 0x7F, 0x3F}, /* J */
        {0x7F, 0x7F, 0x1C, 0x77, 0x63}, /* K */
        {0x7F, 0x7F, 0x60, 0x60, 0x60}, /* L */
        {0x7F, 0x07, 0x1E, 0x07, 0x7F}, /* M */
        {0x7F, 0x0F, 0x3E, 0x78, 0x7F}, /* N */
        {0x3E, 0x7F, 0x63, 0x7F, 0x3E}, /* O */
        {0x7F, 0x7F, 0x09, 0x0F, 0x06}, /* P */
        {0x3E, 0x7F, 0x33, 0x7F, 0x5E}, /* Q */
        {0x7F, 0x7F, 0x19, 0x7F, 0x66}, /* R */
        {0x66, 0x6F, 0x6B, 0x7B, 0x33}, /* S */
        {0x03, 0x7F, 0x7F, 0x7F, 0x03}, /* T */
        {0x3F, 0x7F, 0x60, 0x7F, 0x3F}, /* U */
        {0x1F, 0x3F, 0x70, 0x3F, 0x1F}, /* V */
        {0x7F, 0x70, 0x3C, 0x70, 0x7F}, /* W */
        {0x63, 0x77, 0x1C, 0x77, 0x63}, /* X */
        {0x07, 0x7F, 0x7C, 0x7F, 0x07}, /* Y */
        {0x73, 0x7B, 0x6B, 0x6F, 0x67}, /* Z */
    };
    static const uint8_t g_colon[5] = {0x00, 0x36, 0x36, 0x00, 0x00};
    static const uint8_t g_pct[5]   = {0x23, 0x13, 0x1C, 0x64, 0x62};
    static const uint8_t g_minus[5] = {0x18, 0x18, 0x18, 0x18, 0x18};
    static const uint8_t g_plus[5]  = {0x18, 0x18, 0x7E, 0x18, 0x18};
    static const uint8_t g_dot[5]   = {0x00, 0x60, 0x60, 0x00, 0x00};
    static const uint8_t g_slash[5] = {0x60, 0x30, 0x18, 0x0C, 0x06};
    static const uint8_t g_excl[5]  = {0x00, 0x5F, 0x5F, 0x00, 0x00};
    static const uint8_t g_quest[5] = {0x06, 0x03, 0x5B, 0x4F, 0x06};
    static const uint8_t g_lt[5]    = {0x08, 0x1C, 0x36, 0x63, 0x41};
    static const uint8_t g_gt[5]    = {0x41, 0x63, 0x36, 0x1C, 0x08};

    if (c >= 'a' && c <= 'z') {
        c = (char)(c - 'a' + 'A');
    }
    if (c >= '0' && c <= '9') {
        return g_digits[c - '0'];
    }
    if (c >= 'A' && c <= 'Z') {
        return g_alpha[c - 'A'];
    }
    switch (c) {
    case ':':
        return g_colon;
    case '%':
        return g_pct;
    case '-':
        return g_minus;
    case '+':
        return g_plus;
    case '.':
        return g_dot;
    case '/':
        return g_slash;
    case '!':
        return g_excl;
    case '?':
        return g_quest;
    case '<':
        return g_lt;
    case '>':
        return g_gt;
    default:
        return g_space;
    }
}

/* ============================================================================
 * Virtual Framebuffer Drawing Primitives (32x128)
 * ============================================================================ */
static inline void fb_clear(void) { memset(vfb, 0, sizeof(vfb)); }

static inline void fb_px(int x, int y, uint8_t on) {
    if (x >= 0 && x < VIRT_W && y >= 0 && y < VIRT_H) {
        vfb[y][x] = on ? 1 : 0;
    }
}

static void fb_hline(int x, int y, int w, uint8_t on) {
    for (int i = 0; i < w; i++) {
        fb_px(x + i, y, on);
    }
}

static void fb_vline(int x, int y, int h, uint8_t on) {
    for (int i = 0; i < h; i++) {
        fb_px(x, y + i, on);
    }
}

static void fb_rect_fill(int x, int y, int w, int h, uint8_t on) {
    for (int j = 0; j < h; j++) {
        for (int i = 0; i < w; i++) {
            fb_px(x + i, y + j, on);
        }
    }
}

static void fb_rect_outline(int x, int y, int w, int h, uint8_t on) {
    fb_hline(x, y, w, on);
    fb_hline(x, y + h - 1, w, on);
    fb_vline(x, y, h, on);
    fb_vline(x + w - 1, y, h, on);
}

static void fb_char(int x, int y, char c, uint8_t on) {
    const uint8_t *g = get_glyph_5x7(c);
    for (int col = 0; col < 5; col++) {
        uint8_t bits = g[col];
        for (int row = 0; row < 7; row++) {
            if (bits & (1U << row)) {
                fb_px(x + col, y + row, on);
            }
        }
    }
}

static void fb_text(int x, int y, const char *s, uint8_t on) {
    int cx = x;
    while (*s) {
        fb_char(cx, y, *s, on);
        cx += 6;
        s++;
    }
}

static void fb_text_center(int y, const char *s, uint8_t on) {
    int len = (int)strlen(s);
    int w = (len > 0) ? (len * 6 - 1) : 0;
    int x = (VIRT_W - w) / 2;
    fb_text(x, y, s, on);
}

/* All 5x7 glyphs in get_glyph_5x7() are now hand-crafted crisp bold glyphs */
static inline void fb_char_bold(int x, int y, char c, uint8_t on) { fb_char(x, y, c, on); }

static void fb_text_bold(int x, int y, const char *s, uint8_t on) { fb_text(x, y, s, on); }

static void fb_text_bold_pill(int x0, int pill_w, int y, const char *s, uint8_t on) {
    int len = (int)strlen(s);
    int tw = (len > 0) ? (len * 6 - 1) : 0;
    int x = x0 + (pill_w - tw) / 2;
    fb_text_bold(x, y, s, on);
}

static void fb_text_2x_center(int y, const char *s, uint8_t on) {
    int len = (int)strlen(s);
    int w = (len > 0) ? (len * 11 - 1) : 0;
    int cx = (VIRT_W - w) / 2;
    while (*s) {
        const uint8_t *g = get_glyph_5x7(*s);
        for (int col = 0; col < 5; col++) {
            uint8_t bits = g[col];
            for (int row = 0; row < 7; row++) {
                if (bits & (1U << row)) {
                    fb_rect_fill(cx + col * 2, y + row * 2, 2, 2, on);
                }
            }
        }
        cx += 11;
        s++;
    }
}

/* ============================================================================
 * Hand-crafted Pixel Art: Bongo Cat (28x22)
 * ============================================================================ */
static void draw_bongo_cat(int ox, int oy, int state, uint8_t fx, bool caps_on, uint32_t frame) {
    /* state: 0 = idle, 1 = left paw tap, 2 = right paw tap, 3 = sleeping
     * fx:    OLED_FX_SPACE (double-paw jump), ENTER (hearts/confetti), TAB (zoom),
     *        CAPS (fierce slam), BSPC (flinch shake) */
    static const char *const head_awake[10] = {
        "....##..............##......",
        "...#..#............#..#.....",
        "..#....############....#....",
        "..#....................#....",
        ".#......................#...",
        ".#....##..........##....#...",
        ".#....##....##....##....#...",
        ".#.........#..#.........#...",
        ".#......................#...",
        "..#....................#....",
    };
    static const char *const head_blink[10] = {
        "....##..............##......",
        "...#..#............#..#.....",
        "..#....############....#....",
        "..#....................#....",
        ".#......................#...",
        ".#......................#...",
        ".#...###....##....###...#...",
        ".#.........#..#.........#...",
        ".#......................#...",
        "..#....................#....",
    };
    static const char *const head_fierce[10] = {
        "....##..............##......",
        "...#..#............#..#.....",
        "..#....############....#....",
        "..#....................#....",
        ".#...##............##...#...",
        ".#.....##........##.....#...",
        ".#....##....##....##....#...",
        ".#.........#..#.........#...",
        ".#......................#...",
        "..#....................#....",
    };
    static const char *const body_idle[8] = {
        "..#....................#....",
        ".#......................#...",
        ".#..###............###..#...",
        ".#.#...#..........#...#.#...",
        "####...############...####..",
        "............................",
        "############################",
        "............................",
    };
    static const char *const body_left_tap[8] = {
        "..#....................#....",
        ".#......................#...",
        ".#................###...#...",
        ".#..####.........#...#..#...",
        "##.#....##########...####...",
        "...#####....................",
        "############################",
        "...#...#....................",
    };
    static const char *const body_right_tap[8] = {
        "..#....................#....",
        ".#......................#...",
        ".#..###.................#...",
        ".#.#...#.........####...#...",
        "####...##########....#.##...",
        "...................#####....",
        "############################",
        "...................#...#....",
    };
    static const char *const body_both_tap[8] = {
        "..#....................#....",
        ".#......................#...",
        ".#......................#...",
        ".#..####..........####..#...",
        "##.#....##########....#.##..",
        "...#####..........#####.....",
        "############################",
        "...#...#..........#...#.....",
    };
    static const char *const body_sleep[8] = {
        "..#....................#....",
        ".#......................#...",
        ".#...####........####...#...",
        ".#..#....#......#....#..#...",
        "############################",
        "............................",
        "############################",
        "............................",
    };

    bool blink = (state == 0 && fx == OLED_FX_NONE && !caps_on && (frame % 32) == 0);
    const char *const *head = head_awake;
    if (caps_on || fx == OLED_FX_CAPS) {
        head = head_fierce;
    } else if (state == 3 || blink) {
        head = head_blink;
    }

    const char *const *body = body_idle;
    if (fx == OLED_FX_SPACE || fx == OLED_FX_ENTER || fx == OLED_FX_CAPS) {
        body = body_both_tap;
    } else if (fx == OLED_FX_TAB) {
        body = (frame & 1U) ? body_left_tap : body_right_tap;
    } else if (state == 1) {
        body = body_left_tap;
    } else if (state == 2) {
        body = body_right_tap;
    } else if (state == 3) {
        body = body_sleep;
    }

    int x_shake = (fx == OLED_FX_BSPC) ? ((frame & 1U) ? -1 : 1) : 0;
    int y_bob = 0;
    if (fx == OLED_FX_SPACE) {
        y_bob = -3; /* Joyful leap upward */
    } else if (fx == OLED_FX_ENTER) {
        y_bob = (frame & 1U) ? -2 : 0; /* Celebrate bounce */
    } else if (fx == OLED_FX_CAPS) {
        y_bob = (frame & 1U) ? -1 : 1; /* Fierce slam */
    } else if (state == 1 || state == 2) {
        y_bob = -1;
    }

    for (int r = 0; r < 10; r++) {
        for (int c = 0; c < 28; c++) {
            if (head[r][c] == '#') {
                fb_px(ox + c + x_shake, oy + r + y_bob, 1);
            }
        }
    }
    int body_lift = (fx == OLED_FX_SPACE) ? -2 : 0;
    for (int r = 0; r < 8; r++) {
        /* Keep desk table (rows 6..7) grounded while cat hops! */
        int dy = (r < 6) ? body_lift : 0;
        for (int c = 0; c < 28; c++) {
            if (body[r][c] == '#') {
                fb_px(ox + c + (r < 6 ? x_shake : 0), oy + 10 + r + dy, 1);
            }
        }
    }

    /* Animated effects above head */
    if (fx == OLED_FX_ENTER) {
        /* Pixel heart + celebratory confetti sparks */
        static const char *const mini_heart[5] = {
            ".#.#.", "#####", "#####", ".###.", "..#..",
        };
        int hy = oy - 8 - (int)(frame & 1U);
        for (int r = 0; r < 5; r++) {
            for (int c = 0; c < 5; c++) {
                if (mini_heart[r][c] == '#') {
                    fb_px(ox + 11 + c, hy + r, 1);
                }
            }
        }
        fb_px(ox + 3, oy - 6, 1);
        fb_px(ox + 6, oy - 8, 1);
        fb_px(ox + 21, oy - 8, 1);
        fb_px(ox + 24, oy - 6, 1);
    } else if (fx == OLED_FX_SPACE) {
        /* Twin upward jump sparkles & music note */
        fb_px(ox + 3, oy - 8, 1);
        fb_px(ox + 5, oy - 10, 1);
        fb_px(ox + 7, oy - 8, 1);
        fb_px(ox + 20, oy - 8, 1);
        fb_px(ox + 22, oy - 10, 1);
        fb_px(ox + 24, oy - 8, 1);
    } else if (fx == OLED_FX_TAB) {
        /* Speed zoom lines shooting right */
        fb_hline(ox + 1, oy - 7, 6, 1);
        fb_hline(ox + 3, oy - 4, 8, 1);
        fb_px(ox + 24, oy - 6, 1);
        fb_px(ox + 26, oy - 5, 1);
        fb_px(ox + 24, oy - 4, 1);
    } else if (fx == OLED_FX_CAPS || caps_on) {
        /* Fierce anger lightning marks */
        if ((frame / 2U) % 2U == 0U || fx == OLED_FX_CAPS) {
            fb_text(ox + 10, oy - 8, "!!", 1);
        }
        fb_px(ox + 3, oy - 5, 1);
        fb_px(ox + 24, oy - 5, 1);
    } else if (fx == OLED_FX_BSPC) {
        /* Startled sweat drop & question mark */
        fb_text(ox + 20, oy - 8, "?", 1);
        fb_px(ox + 4, oy - 4, 1);
        fb_vline(ox + 3, oy - 3, 2, 1);
    } else if (state == 3) {
        /* Floating Zzz */
        int z_phase = (frame / 4) % 4;
        fb_text(ox + 18, oy - 7 - (z_phase % 2), "Z", 1);
        if (z_phase >= 1) {
            fb_px(ox + 24, oy - 9, 1);
            fb_px(ox + 25, oy - 9, 1);
            fb_px(ox + 24, oy - 8, 1);
            fb_px(ox + 24, oy - 7, 1);
            fb_px(ox + 25, oy - 7, 1);
        }
    } else if (state == 1) {
        /* Left tap sparkle */
        fb_px(ox + 2, oy - 4, 1);
        fb_px(ox + 4, oy - 6, 1);
        fb_px(ox + 6, oy - 4, 1);
    } else if (state == 2) {
        /* Right tap music note */
        fb_vline(ox + 23, oy - 7, 5, 1);
        fb_px(ox + 24, oy - 7, 1);
        fb_px(ox + 25, oy - 6, 1);
        fb_rect_fill(ox + 21, oy - 3, 2, 2, 1);
    }
}

/* Mini battery gauge (20x7): shows honest animated "CHG" on USB instead of misleading 100% */
static void draw_batt_row(int y, char prefix, uint8_t pct, bool valid, bool charging,
                          int64_t now_ms) {
    char buf[8];
    fb_char(1, y, prefix, 1);
    if (charging) {
        fb_text(8, y, "CHG", 1);
        fb_rect_outline(27, y, 4, 7, 1);
        /* Wall-clock driven animation so CHG stays smooth even at 1.6 FPS idle rate */
        int fill = 1 + (int)((now_ms / 500LL) % 5LL);
        fb_rect_fill(28, y + 6 - fill, 2, fill, 1);
        return;
    }
    if (!valid) {
        fb_text(8, y, "--", 1);
        return;
    }

    if (pct >= 100) {
        snprintf(buf, sizeof(buf), "100");
    } else {
        snprintf(buf, sizeof(buf), "%2u%%", pct);
    }
    fb_text(8, y, buf, 1);

    /* Tiny 3px vertical charge bar at right edge x=27..30 */
    fb_rect_outline(27, y, 4, 7, 1);
    int fill = (pct * 5 + 50) / 100;
    if (fill > 5) {
        fill = 5;
    }
    if (fill > 0) {
        fb_rect_fill(28, y + 6 - fill, 2, fill, 1);
    }
}

/* ============================================================================
 * 7x7 Pixel OS Logos: 0=MAC (Apple), 1=WIN (4-pane), 2=IOS (iPhone), 3=LNX (Tux)
 * ============================================================================ */
static void draw_os_logo(int ox, int oy, uint8_t os_idx) {
    static const char *const logos[OLED_HOST_OS_COUNT][7] = {
        {
            /* MAC: Apple with leaf & right bite */
            "....##.",
            "...#...",
            ".##.##.",
            "#####..",
            "#####..",
            "######.",
            ".##.##.",
        },
        {
            /* WIN: Crisp 4-pane Windows logo */
            "###.###",
            "###.###",
            "###.###",
            ".......",
            "###.###",
            "###.###",
            "###.###",
        },
        {
            /* IOS: Compact iPhone silhouette */
            ".#####.",
            ".#...#.",
            ".#...#.",
            ".#...#.",
            ".#...#.",
            ".#.#.#.",
            ".#####.",
        },
        {
            /* LNX: Tux penguin silhouette */
            "..###..",
            ".#.#.#.",
            ".#####.",
            ".#...#.",
            "##...##",
            ".#...#.",
            "##...##",
        },
    };
    const char *const *spr = logos[os_idx % OLED_HOST_OS_COUNT];
    for (int r = 0; r < 7; r++) {
        for (int c = 0; c < 7; c++) {
            if (spr[r][c] == '#') {
                fb_px(ox + c, oy + r, 1);
            }
        }
    }
}

/* ============================================================================
 * Top Pinned Status Bar (Y = 0..38) - Status + Live Shallow-Sleep Countdown Bar
 * ============================================================================ */
static void draw_top_bar(int shift_x, int64_t now_ms, const struct sofle_rgb_status *rs) {
#if IS_CENTRAL_HALF
    char buf[10];
    /* Row 1 (Y=1): Output (USB or BT1..5) alternating with Host OS label + 7x7 OS Pixel Logo */
    bool show_os = ((now_ms / 2500) % 2) != 0;
    uint8_t slot = oled_active_host_slot_locked();
    uint8_t os_idx = ost.host_os[slot] % OLED_HOST_OS_COUNT;
    const char *os_lbl = oled_os_labels[os_idx];
    if (ost.transport == ZMK_TRANSPORT_USB) {
        fb_text(1 + shift_x, 1, show_os ? os_lbl : "USB", 1);
        draw_os_logo(23 + shift_x, 1, os_idx);
    } else {
        if (ost.bt_connected && show_os) {
            fb_text(1 + shift_x, 1, os_lbl, 1);
        } else {
            snprintf(buf, sizeof(buf), "BT%u", ost.bt_profile + 1);
            fb_text(1 + shift_x, 1, buf, 1);
        }
        if (ost.bt_connected) {
            /* Crisp 7x7 Host OS pixel logo when connected */
            draw_os_logo(23 + shift_x, 1, os_idx);
        } else if (ost.bt_bonded) {
            /* Disconnected X */
            fb_px(24 + shift_x, 2, 1);
            fb_px(28 + shift_x, 2, 1);
            fb_px(26 + shift_x, 4, 1);
            fb_px(24 + shift_x, 6, 1);
            fb_px(28 + shift_x, 6, 1);
        } else {
            /* Open/advertising hollow box blinking (wall-clock 1 Hz) */
            if (((now_ms / 500LL) % 2LL) == 0LL) {
                fb_rect_outline(24 + shift_x, 2, 5, 5, 1);
            }
        }
    }

    /* Row 2 (Y=10): Left battery */
    draw_batt_row(10, 'L', ost.batt_local, true, ost.usb_powered, now_ms);

    /* Row 3 (Y=19): Right battery (shows animated CHG when Right is plugged into USB) */
    draw_batt_row(19, 'R', ost.batt_remote, ost.batt_remote_valid, rs->peer_usb_powered, now_ms);

    /* Row 4 (Y=28): Layer pill + CAPS indicator (all layers & CAPS rendered bold & centered) */
    if (ost.caps_on) {
        fb_rect_fill(1, 28, 30, 9, 1);
        fb_text_bold_pill(1, 30, 29, "CAPS", 0);
    } else {
        fb_rect_fill(1, 28, 25, 9, 1);
        fb_text_bold_pill(1, 25, 29, ost.layer_name, 0);
        /* Tiny RGB ambient status indicator dot on right */
        if (rs->ambient_on) {
            fb_rect_fill(28, 30, 3, 5, 1);
        } else {
            fb_rect_outline(28, 30, 3, 5, 1);
        }
    }
#else
    /* Peripheral Half Plan-B 4-Row Non-Duplicative Top Bar (Dongle shows Host USB/BT/OS & dual L/R):
     *   Row 1 (Y= 1): Left  -> LNK <-> Power Tier (ECO/BST/USB) + 3-bar RF Signal (or L--/SRC)
     *                 Right -> RGB Effect <-> Power Tier + 3-bar RF Signal (or R--/SRC)
     *   Row 2 (Y=10): This half's real local battery gauge (L/R XX% or animated CHG bar)
     *   Row 3 (Y=19): Left  -> Live WPM / Uptime (HH:MM) <-> Lifetime Keys
     *                 Right -> RGB Brightness (B:XX%) <-> Hue (H:XXX) or RAND/SEQ/LOCK <-> Uptime
     *   Row 4 (Y=28): Synced Active Layer Bold Pill (BASE/FUNC/RAIS/ADJ/CODE or CAPS) + Status Dot */
    static const char *const r_eff_names[SOFLE_RGB_EFF_COUNT] = {
        "RIP", "CRS", "SPL", "RBM", "PIN", "BCN", "AUR", "SWL", "DRN", "STR", "BRH", "SLD", "UDG",
    };
    static const char *const r_layer_names[5] = {"BASE", "FUNC", "RAIS", "ADJ", "CODE"};
    char buf[16];
    bool alt_phase = ((now_ms / 2500) % 2) != 0;

    /* Row 1 (Y=1): Link/Effect <-> Power Tier + 7x7 Signal Icon */
    if (!ost.split_connected) {
        fb_text(1 + shift_x, 1, alt_phase ? "SRC" : (IS_LEFT_HALF ? "L--" : "R--"), 1);
        if (((now_ms / 500LL) % 2LL) == 0LL) {
            fb_px(24 + shift_x, 2, 1);
            fb_px(28 + shift_x, 2, 1);
            fb_px(26 + shift_x, 4, 1);
            fb_px(24 + shift_x, 6, 1);
            fb_px(28 + shift_x, 6, 1);
        }
    } else {
        const char *pwr_lbl = rs->usb_powered ? "USB" : (rs->battery_boost ? "BST" : "ECO");
        if (IS_LEFT_HALF) {
            fb_text(1 + shift_x, 1, alt_phase ? pwr_lbl : "LNK", 1);
        } else {
            const char *eff_lbl = (rs->ambient_on && rs->effect < SOFLE_RGB_EFF_COUNT)
                                      ? r_eff_names[rs->effect]
                                      : "OFF";
            fb_text(1 + shift_x, 1, alt_phase ? pwr_lbl : eff_lbl, 1);
        }
        /* Crisp 3-bar ascending wireless link signal icon (x = 23..30, y = 1..7) */
        int sx = 23 + shift_x;
        fb_rect_fill(sx, 5, 2, 3, 1);
        fb_rect_fill(sx + 3, 3, 2, 5, 1);
        fb_rect_fill(sx + 6, 1, 2, 7, 1);
    }

    /* Row 2 (Y=10): This half's real battery gauge (honest animated CHG on USB) */
    draw_batt_row(10, IS_LEFT_HALF ? 'L' : 'R', ost.batt_local, true, ost.usb_powered, now_ms);

    /* Row 3 (Y=19): Complementary telemetry — Left: WPM / Uptime / Keys; Right: RGB Brt / Hue / Mode */
    if (IS_LEFT_HALF) {
        if (ost.wpm_curr > 0) {
            snprintf(buf, sizeof(buf), "W:%3u", (unsigned)ost.wpm_curr);
        } else if (!alt_phase) {
            uint32_t mins = (uint32_t)(now_ms / 60000);
            uint32_t hrs = (mins / 60) % 100;
            mins %= 60;
            snprintf(buf, sizeof(buf), "%02u:%02u", (unsigned)hrs, (unsigned)mins);
        } else if (ost.key_count >= 10000000U) {
            snprintf(buf, sizeof(buf), "%uM", (unsigned)MIN(ost.key_count / 1000000U, 999U));
        } else if (ost.key_count >= 1000000U) {
            snprintf(buf, sizeof(buf), "%u.%uM", (unsigned)(ost.key_count / 1000000U),
                     (unsigned)((ost.key_count % 1000000U) / 100000U));
        } else if (ost.key_count >= 100000U) {
            snprintf(buf, sizeof(buf), "%3uK", (unsigned)(ost.key_count / 1000U));
        } else if (ost.key_count >= 10000U) {
            snprintf(buf, sizeof(buf), "K:%2uK", (unsigned)(ost.key_count / 1000U));
        } else if (ost.key_count >= 1000U) {
            snprintf(buf, sizeof(buf), "K:%u.%u", (unsigned)(ost.key_count / 1000U),
                     (unsigned)((ost.key_count % 1000U) / 100U));
        } else {
            snprintf(buf, sizeof(buf), "K:%3u", (unsigned)ost.key_count);
        }
        fb_text(1 + shift_x, 19, buf, 1);
    } else if (rs->ambient_on) {
        if (!alt_phase) {
            if (rs->brightness >= 100) {
                snprintf(buf, sizeof(buf), "B:100");
            } else {
                snprintf(buf, sizeof(buf), "B:%2u%%", (unsigned)rs->brightness);
            }
        } else {
            snprintf(buf, sizeof(buf), "H:%3u", (unsigned)rs->hue);
        }
        fb_text(1 + shift_x, 19, buf, 1);
    } else {
        if (!alt_phase) {
            snprintf(buf, sizeof(buf), "%s",
                     ost.auto_cycle ? (ost.auto_random ? "RAND" : "SEQ") : "LOCK");
        } else {
            uint32_t mins = (uint32_t)(now_ms / 60000);
            uint32_t hrs = (mins / 60) % 100;
            mins %= 60;
            snprintf(buf, sizeof(buf), "%02u:%02u", (unsigned)hrs, (unsigned)mins);
        }
        fb_text(1 + shift_x, 19, buf, 1);
    }

    /* Row 4 (Y=28): Synced Active Layer Bold Pill + Status Dot (Left=RGB, Right=Auto-Cycle) */
    if (ost.caps_on) {
        fb_rect_fill(1, 28, 30, 9, 1);
        fb_text_bold_pill(1, 30, 29, "CAPS", 0);
    } else {
        uint8_t lyr = MIN(rs->active_layer, 4U);
        fb_rect_fill(1, 28, 25, 9, 1);
        fb_text_bold_pill(1, 25, 29, r_layer_names[lyr], 0);
        bool dot_on = IS_LEFT_HALF ? rs->ambient_on : ost.auto_cycle;
        if (dot_on) {
            fb_rect_fill(28, 30, 3, 5, 1);
        } else {
            fb_rect_outline(28, 30, 3, 5, 1);
        }
    }
#endif

    /* Precision 5-minute shallow-sleep ruler bar (Y = 38..39, 60 steps = 5s/step):
     * - 5 crisp 1-minute blocks separated by 1px ruler notches at x = 7, 13, 19, 25
     * - Dual-row sub-column fill: top row (Y=38) recedes 5s ahead of bottom rail (Y=39) -> 2x precision
     * - Empty track preserves 1-minute ruler ticks so remaining time is readable at a glance */
    static const uint8_t tick_x[6] = {1, 7, 13, 19, 25, 30};
#if CONFIG_ZMK_IDLE_TIMEOUT > 0
    int64_t idle_ms = (ost.last_activity_ms > 0 && now_ms > ost.last_activity_ms)
                          ? (now_ms - ost.last_activity_ms)
                          : 0;
    int64_t rem_ms = (int64_t)CONFIG_ZMK_IDLE_TIMEOUT - idle_ms;
    if (rem_ms < 0) {
        rem_ms = 0;
    }
    int steps60 = (int)((rem_ms * 60LL + (int64_t)CONFIG_ZMK_IDLE_TIMEOUT - 1LL) /
                        (int64_t)CONFIG_ZMK_IDLE_TIMEOUT);
    steps60 = CLAMP(steps60, 0, 60);
    int full_cols = steps60 / 2;          /* 0..30 columns lit on both rows */
    bool half_tip = (steps60 & 1) != 0;   /* +1 half-step lit on bottom rail Y=39 */
    int tip_x = full_cols + (half_tip ? 1 : 0);
    bool warn_blink = (rem_ms > 0 && rem_ms <= 15000 && ((ost.frame / 2) % 2) == 0);

    if (steps60 > 0 && !warn_blink) {
        fb_hline(1, 39, tip_x, 1);
        if (full_cols > 0) {
            fb_hline(1, 38, full_cols, 1);
            for (int i = 1; i <= 4; i++) {
                if (tick_x[i] <= full_cols) {
                    fb_px(tick_x[i], 38, 0); /* crisp 1-min notch inside filled ruler */
                }
            }
        }
    }
    /* Crisp 1-minute scale ticks along the elapsed empty track (never clashing with active tip) */
    for (int i = 0; i < 6; i++) {
        if (tick_x[i] > tip_x + 1 || (steps60 == 0 && i == 0)) {
            fb_px(tick_x[i], 38, 1);
        }
    }
#else
    fb_hline(1, 38, 30, 1);
    fb_hline(1, 39, 30, 1);
    for (int i = 1; i <= 4; i++) {
        fb_px(tick_x[i], 38, 0);
    }
#endif
}

/* ============================================================================
 * Page Indicator Footer (Y = 119..127)
 * ============================================================================ */
static void draw_footer(uint8_t page, int64_t now_ms) {
    fb_hline(1, 118, 30, 1);
    /* Left 5x4 bank badge: single frame [ ] for Solo 1..10, twin bridge []-[] for Linked 11..20 */
    bool linked_bank = oled_is_linked_page(page);
    if (linked_bank) {
        fb_rect_fill(1, 120, 2, 4, 1);
        fb_px(3, 122, 1);
        fb_rect_fill(4, 120, 2, 4, 1);
    } else {
        fb_rect_outline(1, 120, 5, 4, 1);
    }
    /* Ten crisp page pips inside active bank grouped as 6 classic (8..18) + 4 3D (22..28) */
    uint8_t bank_idx = linked_bank ? (uint8_t)(page - SOFLE_OLED_PAGE_EYES) : page;
    for (int i = 0; i < 10; i++) {
        int dx = (i < 6) ? (8 + i * 2) : (22 + (i - 6) * 2);
        if (i == bank_idx) {
            fb_rect_fill(dx - 1, 120, 3, 2, 1);
            fb_vline(dx, 120, 4, 1);
        } else {
            fb_vline(dx, 122, 2, 1);
        }
    }
    /* Sleek 1px progress bar along bottom edge when auto-cycle carousel is active */
    if (ost.auto_cycle) {
        int64_t interval_ms = oled_cycle_interval_ms_locked();
        int64_t elapsed = (ost.last_auto_cycle_ms > 0 && now_ms > ost.last_auto_cycle_ms)
                              ? (now_ms - ost.last_auto_cycle_ms)
                              : 0;
        int prog = (int)((elapsed * 30LL) / interval_ms);
        prog = CLAMP(prog, 1, 30);
        fb_hline(1, 126, prog, 1);
    }
}

/* ============================================================================
 * Page 1: Interactive Bongo Cat Pet
 * ============================================================================ */
static void draw_page_pet(int64_t now_ms) {
    uint8_t fx = oled_active_fx_locked(now_ms);
    int cat_state = 0;
    if (fx != OLED_FX_NONE) {
        cat_state = 1;
    } else if (now_ms < ost.bongo_tap_until_ms) {
        cat_state = ost.bongo_tap_toggle ? 2 : 1;
    } else if (ost.last_key_ms == 0 || (now_ms - ost.last_key_ms) > SLEEP_PET_IDLE_MS) {
        cat_state = 3; /* Sleeping */
    }

    draw_bongo_cat(2, 50, cat_state, fx, ost.caps_on, ost.frame);

    /* Big live WPM (central) or tap count (peripheral) */
    char num[16];
    const char *lbl = NULL;
    if (fx == OLED_FX_SPACE) {
        lbl = "JUMP!";
    } else if (fx == OLED_FX_ENTER) {
        lbl = "SEND!";
    } else if (fx == OLED_FX_TAB) {
        lbl = "TAB>>";
    } else if (fx == OLED_FX_CAPS || ost.caps_on) {
        lbl = "CAPS!";
    } else if (fx == OLED_FX_BSPC) {
        lbl = "OOPS!";
    }
#if IS_CENTRAL_HALF
    fb_text_center(76, "WPM", 1);
    snprintf(num, sizeof(num), "%u", ost.wpm_curr);
    fb_text_2x_center(86, num, 1);

    if (lbl) {
        fb_text_center(105, lbl, 1);
    } else if (cat_state == 3) {
        fb_text_center(105, "ZZZ..", 1);
    } else if (ost.wpm_curr >= 60) {
        fb_text_center(105, "FAST!", 1);
    } else {
        fb_text_center(105, "BONGO", 1);
    }
#else
    fb_text_center(76, "TAPS", 1);
    if (ost.key_count >= 10000000U) {
        snprintf(num, sizeof(num), "%uM", (unsigned)MIN(ost.key_count / 1000000U, 999U));
        fb_text_center(89, num, 1);
    } else if (ost.key_count >= 1000000U) {
        snprintf(num, sizeof(num), "%u.%uM", (unsigned)(ost.key_count / 1000000U),
                 (unsigned)((ost.key_count % 1000000U) / 100000U));
        fb_text_center(89, num, 1);
    } else if (ost.key_count >= 10000U) {
        snprintf(num, sizeof(num), "%uK", (unsigned)(ost.key_count / 1000U));
        fb_text_center(89, num, 1);
    } else if (ost.key_count >= 1000U) {
        snprintf(num, sizeof(num), "%u.%uK", (unsigned)(ost.key_count / 1000U),
                 (unsigned)((ost.key_count % 1000U) / 100U));
        fb_text_center(89, num, 1);
    } else {
        snprintf(num, sizeof(num), "%u", (unsigned)ost.key_count);
        fb_text_2x_center(86, num, 1);
    }
    fb_text_center(105, lbl ? lbl : ((cat_state == 3) ? "ZZZ.." : "MEOW"), 1);
#endif
}

/* ============================================================================
 * Page 2: Live WPM / Speed Waveform + Session Key Odometer
 * ============================================================================ */
static void draw_page_wpm(void) {
    /* Waveform frame: x=1..30 (30px), y=42..75 (34px) */
    fb_rect_outline(1, 42, 30, 34, 1);

    uint8_t max_v = 20;
    for (int i = 0; i < WPM_HISTORY_LEN; i++) {
        if (ost.wpm_hist[i] > max_v) {
            max_v = ost.wpm_hist[i];
        }
    }

    for (int i = 0; i < WPM_HISTORY_LEN; i++) {
        uint8_t val = ost.wpm_hist[i];
        int bar_h = (val * 30) / max_v;
        if (bar_h > 30) {
            bar_h = 30;
        }
        int x = 2 + i;
        if (bar_h > 0) {
            /* Bright crest pixel + subtle vertical bar */
            fb_px(x, 74 - bar_h, 1);
            for (int y = 74 - bar_h + 1; y <= 74; y++) {
                if (((y + i) & 1) == 0 || y == 74) {
                    fb_px(x, y, 1);
                }
            }
        }
    }

    char buf[10];
    snprintf(buf, sizeof(buf), "W:%3u", ost.wpm_curr);
    fb_text(1, 79, buf, 1);

    snprintf(buf, sizeof(buf), "P:%3u", ost.wpm_peak);
    fb_text(1, 89, buf, 1);

    fb_hline(3, 98, 26, 1);

    /* Lifetime keystroke odometer (persisted on 1K milestones & IDLE/SLEEP) */
    fb_text_center(100, "KEYS", 1);
    if (ost.key_count >= 10000000U) {
        snprintf(buf, sizeof(buf), "%uM", (unsigned)MIN(ost.key_count / 1000000U, 999U));
    } else if (ost.key_count >= 1000000U) {
        snprintf(buf, sizeof(buf), "%u.%uM", (unsigned)(ost.key_count / 1000000U),
                 (unsigned)((ost.key_count % 1000000U) / 100000U));
    } else if (ost.key_count >= 100000U) {
        snprintf(buf, sizeof(buf), "%uK", (unsigned)(ost.key_count / 1000U));
    } else {
        snprintf(buf, sizeof(buf), "%05u", (unsigned)ost.key_count);
    }
    fb_text_center(109, buf, 1);
}

/* ============================================================================
 * Page 3: Enhanced Telemetry Dashboard + Burn-In-Safe Starfield Animation
 * ============================================================================ */
static void draw_page_dashboard(int64_t now_ms, const struct sofle_rgb_status *rs) {
    static const char *const eff_names[] = {
        "RIP", "CRS", "SPL", "RBM", "PIN", "BCN", "AUR", "SWL", "DRN", "STR", "BRH", "SLD", "UDG",
    };
    const char *ename = (rs->effect < SOFLE_RGB_EFF_COUNT) ? eff_names[rs->effect] : "RGB";
    uint8_t fx = oled_active_fx_locked(now_ms);

    char buf[10];
    snprintf(buf, sizeof(buf), "R:%s", rs->ambient_on ? ename : "OFF");
    fb_text(1, 42, buf, 1);

    /* Replace estimated mA with live RGB Brightness or Auto-Cycle status */
    if (rs->ambient_on) {
        if (rs->brightness >= 100) {
            snprintf(buf, sizeof(buf), "B:100");
        } else {
            snprintf(buf, sizeof(buf), "B:%2u%%", (unsigned)rs->brightness);
        }
    } else {
        snprintf(buf, sizeof(buf), "%s",
                 ost.auto_cycle ? (ost.auto_random ? "RAND" : "SEQ") : "LOCK");
    }
    fb_text(1, 51, buf, 1);

    const char *pwr_lbl = rs->usb_powered ? "USB+" : (rs->battery_boost ? "BST!" : "BAT!");
    snprintf(buf, sizeof(buf), "%s", pwr_lbl);
    fb_text(1, 60, buf, 1);

    /* Uptime HH:MM */
    uint32_t mins = (uint32_t)(now_ms / 60000);
    uint32_t hrs = (mins / 60) % 100;
    mins %= 60;
    snprintf(buf, sizeof(buf), "%02u:%02u", hrs, mins);
    fb_text(1, 69, buf, 1);

    /* Burn-in protection starfield + reactive bouncing pixel cube (Y = 80..115) */
    fb_rect_outline(1, 80, 30, 35, 1);

    /* 6 drifting stars (accelerate on TAB / CAPS) */
    static const uint8_t star_y[6] = {84, 90, 96, 102, 108, 112};
    static const uint8_t star_spd[6] = {1, 2, 1, 3, 2, 1};
    uint32_t sp_mul = (fx == OLED_FX_TAB || fx == OLED_FX_CAPS) ? 3U : 1U;
    for (int i = 0; i < 6; i++) {
        int sx = 2 + (int)((ost.frame * star_spd[i] * sp_mul + i * 7) % 28);
        fb_px(sx, star_y[i], 1);
        if (fx == OLED_FX_TAB && sx > 3) {
            fb_px(sx - 1, star_y[i], 1);
            fb_px(sx - 2, star_y[i], 1);
        }
    }

    /* Smooth bouncing 3x3 pixel cube with SPACE hop & ENTER starburst */
    int bx_cycle = (int)(ost.frame % 48);
    int bx = (bx_cycle < 24) ? bx_cycle : (48 - bx_cycle); /* 0..24 */
    int by_cycle = (int)((ost.frame * 2) % 56);
    int by = (by_cycle < 28) ? by_cycle : (56 - by_cycle); /* 0..28 */
    if (fx == OLED_FX_SPACE) {
        by = MAX(2, by - 8);
    }
    int cx = 3 + bx;
    int cy = 82 + by;
    fb_rect_fill(cx, cy, 3, 3, 1);
    if (fx == OLED_FX_ENTER) {
        /* Expanding cross-pulse burst around cube */
        fb_hline(MAX(2, cx - 3), cy + 1, 9, 1);
        fb_vline(cx + 1, MAX(81, cy - 3), 9, 1);
    } else if (fx == OLED_FX_CAPS) {
        fb_rect_outline(2, 81, 28, 33, (ost.frame & 1U) ? 1 : 0);
    }
}

/* ============================================================================
 * Bresenham Line & Circle Helpers (for Weather Radar & Animations)
 * ============================================================================ */
static void fb_line(int x0, int y0, int x1, int y1, uint8_t on) {
    int dx = (x1 > x0) ? (x1 - x0) : (x0 - x1);
    int sx = (x0 < x1) ? 1 : -1;
    int dy = -((y1 > y0) ? (y1 - y0) : (y0 - y1));
    int sy = (y0 < y1) ? 1 : -1;
    int err = dx + dy;

    for (;;) {
        fb_px(x0, y0, on);
        if (x0 == x1 && y0 == y1) {
            break;
        }
        int e2 = 2 * err;
        if (e2 >= dy) {
            err += dy;
            x0 += sx;
        }
        if (e2 <= dx) {
            err += dx;
            y0 += sy;
        }
    }
}

static void fb_circle(int cx, int cy, int r, uint8_t on) {
    int x = r;
    int y = 0;
    int err = 1 - x;
    while (x >= y) {
        fb_px(cx + x, cy + y, on);
        fb_px(cx + y, cy + x, on);
        fb_px(cx - y, cy + x, on);
        fb_px(cx - x, cy + y, on);
        fb_px(cx - x, cy - y, on);
        fb_px(cx - y, cy - x, on);
        fb_px(cx + y, cy - x, on);
        fb_px(cx + x, cy - y, on);
        y++;
        if (err < 0) {
            err += 2 * y + 1;
        } else {
            x--;
            err += 2 * (y - x + 1);
        }
    }
}

/* ============================================================================
 * Page 4: Luna Pixel Dog (Sit / Walk / Run / Caps-Lock Bark!)
 * ============================================================================ */
static void draw_luna_dog(int ox, int oy, int mode, uint8_t fx, uint32_t frame) {
    /* mode: 0 = sit, 1 = walk, 2 = run, 3 = bark (Caps Lock!) */
    static const char *const dog_sit[16] = {
        "................##..##......",
        "...............###.###......",
        "...............#######......",
        "..............##.#.###......",
        "..............########......",
        "...............######.......",
        ".............########.......",
        "............#########.......",
        "......##...##########.......",
        ".....###..###########.......",
        "......##############........",
        ".......############.........",
        "........###....###..........",
        "........###....###..........",
        ".......####...####..........",
        "............................",
    };
    static const char *const dog_walk1[16] = {
        ".................##..##.....",
        "................###.###.....",
        "................#######.....",
        "...............##.#.###.....",
        "...............########.....",
        ".....##.........######......",
        "....###....##########.......",
        ".....################.......",
        "......###############.......",
        ".......#############........",
        ".......###......###.........",
        "......###........###........",
        ".....###..........###.......",
        "............................",
        "............................",
        "............................",
    };
    static const char *const dog_walk2[16] = {
        ".................##..##.....",
        "................###.###.....",
        "................#######.....",
        "...............##.#.###.....",
        "...............########.....",
        "......##........######......",
        ".....###...##########.......",
        "......###############.......",
        "......###############.......",
        ".......#############........",
        "........###....###..........",
        ".........###..###...........",
        ".........###..###...........",
        "............................",
        "............................",
        "............................",
    };
    static const char *const dog_run1[16] = {
        "..................##..##....",
        ".................###.###....",
        ".................#######....",
        "................##.#.###....",
        "................########....",
        "###..............######.....",
        "..###################.......",
        "....#################.......",
        ".....###############........",
        "....###..........###........",
        "..###..............###......",
        "............................",
        "............................",
        "............................",
        "............................",
        "............................",
    };
    static const char *const dog_run2[16] = {
        "..................##..##....",
        ".................###.###....",
        ".................#######....",
        "................##.#.###....",
        "................########....",
        "..##.............######.....",
        "....#################.......",
        ".....################.......",
        "......##############........",
        "........###....###..........",
        "........##......##..........",
        "............................",
        "............................",
        "............................",
        "............................",
        "............................",
    };
    static const char *const dog_bark[16] = {
        "...............##..##.......",
        "..............###.###.......",
        "..............#######.......",
        ".............##.#.####......",
        ".............########.......",
        "..............#####.###.....",
        ".............#########......",
        "............#########.......",
        "......##...##########.......",
        ".....###..###########.......",
        "......##############........",
        ".......############.........",
        "........###....###..........",
        "........###....###..........",
        ".......####...####..........",
        "............................",
    };

    const char *const *spr = dog_sit;
    if (mode == 3) {
        spr = ((frame / 2) % 2) ? dog_bark : dog_sit;
    } else if (mode == 2) {
        spr = (frame % 2) ? dog_run1 : dog_run2;
    } else if (mode == 1) {
        spr = ((frame / 2) % 2) ? dog_walk1 : dog_walk2;
    }

    int y_off = (mode == 2 && (frame % 2)) ? -1 : 0;
    if (fx == OLED_FX_SPACE) {
        y_off = -5; /* Joyful leap high off the ground */
    } else if (fx == OLED_FX_ENTER) {
        y_off = (frame & 1U) ? -3 : -1; /* Celebration bounce */
    }
    int x_off = (fx == OLED_FX_BSPC) ? -2 : 0;
    for (int r = 0; r < 16; r++) {
        for (int c = 0; c < 28; c++) {
            if (spr[r][c] == '#') {
                fb_px(ox + c + x_off, oy + r + y_off, 1);
            }
        }
    }

    /* Animated ground line + scrolling pebbles (or jump shadow under paws!) */
    int gy = oy + 16;
    fb_hline(1, gy, 30, 1);
    if (fx == OLED_FX_SPACE) {
        fb_hline(ox + 9, gy - 1, 10, 1);
    } else if (mode == 1 || mode == 2 || fx == OLED_FX_TAB) {
        int spd = (mode == 2 || fx == OLED_FX_TAB) ? 3 : 1;
        for (int i = 0; i < 4; i++) {
            int gx = 30 - (int)((frame * spd + i * 8) % 29);
            fb_px(gx, gy + 2, 1);
        }
    }

    /* Extra mood & special-key effects */
    if (fx == OLED_FX_ENTER) {
        static const char *const heart5[5] = {".#.#.", "#####", "#####", ".###.", "..#.."};
        int hy = oy - 8 - (int)(frame & 1U);
        for (int r = 0; r < 5; r++) {
            for (int c = 0; c < 5; c++) {
                if (heart5[r][c] == '#') {
                    fb_px(ox + 16 + c, hy + r, 1);
                }
            }
        }
        fb_px(ox + 6, oy - 5, 1);
        fb_px(ox + 24, oy - 6, 1);
    } else if (fx == OLED_FX_TAB) {
        /* 3 zoom speed lines behind sprinting dog */
        fb_hline(ox, oy + 4, 7, 1);
        fb_hline(ox + 1, oy + 8, 6, 1);
        fb_hline(ox, oy + 12, 8, 1);
    } else if (fx == OLED_FX_BSPC) {
        /* Skid dust in front + startled '?' */
        fb_text(ox + 19, oy - 8, "?", 1);
        fb_px(ox + 22, gy - 2, 1);
        fb_px(ox + 24, gy - 3, 1);
        fb_px(ox + 25, gy - 1, 1);
    } else if (mode == 3 || fx == OLED_FX_CAPS) {
        /* Bark exclamation & double sound arcs */
        if ((frame / 2) % 2 || fx == OLED_FX_CAPS) {
            fb_text(ox + 22, oy - 8, "!", 1);
            fb_px(ox + 26, oy + 2, 1);
            fb_px(ox + 27, oy + 4, 1);
            fb_px(ox + 26, oy + 6, 1);
            if (fx == OLED_FX_CAPS) {
                fb_px(ox + 28, oy + 1, 1);
                fb_px(ox + 29, oy + 4, 1);
                fb_px(ox + 28, oy + 7, 1);
            }
        }
    } else if (mode == 2) {
        /* Speed dust puffs behind paws */
        fb_px(ox + (frame % 3), oy + 12, 1);
        fb_px(ox + 2 + (frame % 2), oy + 14, 1);
    } else if (mode == 0 && (frame % 16) < 4) {
        /* Happy wagging tail pixel */
        fb_px(ox + 4, oy + 7, 1);
        fb_px(ox + 3, oy + 6, 1);
    }
}

static void draw_page_luna(int64_t now_ms) {
    uint8_t fx = oled_active_fx_locked(now_ms);
    int mode = 0;
    if (ost.caps_on || fx == OLED_FX_CAPS) {
        mode = 3; /* Bark on Caps Lock! */
    } else if (fx == OLED_FX_TAB || fx == OLED_FX_SPACE ||
               ost.wpm_curr >= 50 || (now_ms < ost.bongo_tap_until_ms && ost.wpm_curr >= 35)) {
        mode = 2; /* Sprint / Leap */
    } else if (ost.wpm_curr > 0 || (ost.last_key_ms > 0 && (now_ms - ost.last_key_ms) < 2500)) {
        mode = 1; /* Walk */
    }

    draw_luna_dog(2, 52, mode, fx, ost.frame);

    static const char *const mood_lbl[] = {"SIT", "WALK", "RUN!", "BARK!"};
    fb_text_center(76, "LUNA", 1);

    char num[8];
    if (mode == 3) {
        fb_rect_fill(0, 88, 32, 11, 1);
        fb_text_center(90, "WOOF!", 0);
    } else {
        snprintf(num, sizeof(num), "%u", ost.wpm_curr);
        fb_text_2x_center(86, num, 1);
    }
    const char *lbl = mood_lbl[mode];
    if (fx == OLED_FX_SPACE) {
        lbl = "JUMP!";
    } else if (fx == OLED_FX_ENTER) {
        lbl = "YAY!";
    } else if (fx == OLED_FX_TAB) {
        lbl = "ZOOM!";
    } else if (fx == OLED_FX_BSPC) {
        lbl = "WHOA!";
    }
    fb_text_center(105, lbl, 1);
}

/* ============================================================================
 * Page 5: Matrix Digital Rain + Hex Keystroke Counter
 * ============================================================================ */
static void draw_page_matrix(int64_t now_ms) {
    uint8_t fx = oled_active_fx_locked(now_ms);
    /* Rain viewport: x=1..30, y=41..101 (height 61) */
    fb_rect_outline(1, 41, 30, 61, 1);

    static const uint8_t col_x[6] = {3, 8, 13, 18, 23, 27};
    static const uint8_t col_spd[6] = {2, 3, 1, 2, 3, 2};
    static const uint8_t col_len[6] = {14, 18, 12, 16, 20, 13};
    static const uint8_t col_off[6] = {0, 17, 35, 9, 28, 46};

    bool boost = (now_ms < ost.bongo_tap_until_ms) || (fx == OLED_FX_ENTER) || ost.caps_on;
    int dir = (fx == OLED_FX_BSPC) ? -1 : 1; /* Brief upward rewind glitch on Backspace */

    for (int c = 0; c < 6; c++) {
        int raw = (int)(ost.frame * col_spd[c] * (ost.caps_on ? 2U : 1U) + col_off[c] +
                        (ost.key_count * (c + 1)));
        int step = (dir > 0) ? (raw % 76) : (75 - (raw % 76));
        int head_y = 42 + step - 10;

        for (int t = 0; t < col_len[c]; t++) {
            int y = head_y - t * 2 * dir;
            if (y < 42 || y > 100) {
                continue;
            }
            if (t == 0) {
                /* Bright 2x2 rain head */
                fb_rect_fill(col_x[c], y, 2, 2, 1);
            } else if (t < 4 || fx == OLED_FX_ENTER ||
                       (boost && c == (int)(ost.key_count % 6))) {
                /* Dense upper glyph trail */
                uint8_t hash = (uint8_t)((y * 13 + c * 7 + ost.frame) & 3);
                fb_px(col_x[c] + (hash & 1), y, 1);
                if (hash != 0) {
                    fb_px(col_x[c] + ((hash >> 1) & 1), y + 1, 1);
                }
            } else {
                /* Fading sparse tail */
                if (((y + ost.frame + c) % 3) == 0) {
                    fb_px(col_x[c] + ((y + c) & 1), y, 1);
                }
            }
        }
    }

    if (fx == OLED_FX_SPACE) {
        /* Horizontal shockwave bar sweeping top-to-bottom */
        int wy = 44 + (int)((ost.frame * 9U) % 54U);
        fb_hline(2, wy, 28, 1);
        fb_hline(4, wy + 1, 24, 1);
    } else if (fx == OLED_FX_TAB) {
        /* Vertical scan beam sweeping left-to-right */
        int wx = 3 + (int)((ost.frame * 6U) % 26U);
        fb_vline(wx, 42, 59, 1);
    } else if (fx == OLED_FX_ENTER && (ost.frame & 1U) == 0U) {
        fb_rect_outline(3, 43, 26, 57, 1);
    }

    if (fx == OLED_FX_SPACE) {
        fb_text_center(105, "SPACE", 1);
    } else if (fx == OLED_FX_ENTER) {
        fb_text_center(105, "EXEC!", 1);
    } else if (fx == OLED_FX_TAB) {
        fb_text_center(105, "JUMP>", 1);
    } else if (fx == OLED_FX_BSPC) {
        fb_text_center(105, "UNDO", 1);
    } else if (fx == OLED_FX_CAPS) {
        fb_text_center(105, "ALERT", 1);
    } else {
        char hex[10];
        snprintf(hex, sizeof(hex), "%04X", (unsigned)(ost.key_count & 0xFFFF));
        fb_text_center(105, hex, 1);
    }
}

/* ============================================================================
 * Page 6: Doppler Weather Radar + Dynamic Sky (Clear / Cloud / Storm)
 * ============================================================================ */
static void draw_page_radar(int64_t now_ms) {
    uint8_t fx = oled_active_fx_locked(now_ms);
    /* 16-direction integer lookup table (radius 13) */
    static const int8_t sweep_dx[16] = {0, 5, 9, 12, 13, 12, 9, 5, 0, -5, -9, -12, -13, -12, -9, -5};
    static const int8_t sweep_dy[16] = {-13, -12, -9, -5, 0, 5, 9, 12, 13, 12, 9, 5, 0, -5, -9, -12};

    const int cx = 16;
    const int cy = 56;

    /* Outer range ring (r=14) & inner range ring (r=7) */
    fb_circle(cx, cy, 14, 1);
    for (int i = 0; i < 16; i += 2) {
        fb_px(cx + sweep_dx[i] / 2, cy + sweep_dy[i] / 2, 1);
    }

    /* Dotted crosshairs */
    for (int d = -12; d <= 12; d += 3) {
        fb_px(cx + d, cy, 1);
        fb_px(cx, cy + d, 1);
    }

    /* Rotating radar sweep arm (dual fast arm on TAB!) */
    uint8_t angle = (uint8_t)((fx == OLED_FX_TAB ? ost.frame : (ost.frame / 2U)) % 16U);
    fb_line(cx, cy, cx + sweep_dx[angle], cy + sweep_dy[angle], 1);
    if (fx == OLED_FX_TAB) {
        uint8_t opp = (uint8_t)((angle + 8U) % 16U);
        fb_line(cx, cy, cx + sweep_dx[opp], cy + sweep_dy[opp], 1);
    } else if (fx == OLED_FX_SPACE) {
        /* Expanding sonar ping ring */
        int pr = 3 + (int)((ost.frame * 3U) % 11U);
        fb_circle(cx, cy, pr, 1);
    } else if (fx == OLED_FX_ENTER) {
        /* Target lock reticle at center */
        fb_rect_outline(cx - 4, cy - 4, 9, 9, 1);
        fb_rect_fill(cx - 1, cy - 1, 3, 3, 1);
    }

    /* Simulated Doppler storm echoes (cleared briefly on BSPC!) */
    static const int8_t echo_x[4] = {-6, 5, 7, -4};
    static const int8_t echo_y[4] = {-5, -6, 4, 7};
    static const uint8_t echo_ang[4] = {14, 2, 6, 10};
    if (fx != OLED_FX_BSPC) {
        for (int i = 0; i < 4; i++) {
            uint8_t age = (uint8_t)((angle + 16 - echo_ang[i]) % 16);
            if (age < 7 || fx == OLED_FX_ENTER) {
                int ex = cx + echo_x[i] + (int)((ost.key_count + i) % 3) - 1;
                int ey = cy + echo_y[i];
                fb_px(ex, ey, 1);
                if (age < 3 || fx == OLED_FX_ENTER) {
                    fb_px(ex + 1, ey, 1);
                    fb_px(ex, ey + 1, 1);
                }
            }
        }
    }

    /* Lower section (Y = 74..115): Dynamic Weather Pixel Art by typing intensity + special keys */
    bool storm = ost.caps_on || (ost.wpm_curr >= 50) || (fx == OLED_FX_ENTER) ||
                 (fx == OLED_FX_CAPS);
    bool cloudy = !storm && (fx != OLED_FX_BSPC) &&
                  (ost.wpm_curr > 0 || fx == OLED_FX_SPACE || fx == OLED_FX_TAB ||
                   (ost.last_key_ms > 0 && (now_ms - ost.last_key_ms) < 4000));

    if (!cloudy && !storm) {
        /* Clear sunny sky: pulsing pixel sun */
        int sx = 16;
        int sy = 87;
        fb_circle(sx, sy, 4, 1);
        fb_rect_fill(sx - 2, sy - 2, 5, 5, 1);
        bool alt = ((ost.frame / 4) % 2) != 0;
        if (alt) {
            fb_vline(sx, sy - 9, 3, 1);
            fb_vline(sx, sy + 7, 3, 1);
            fb_hline(sx - 9, sy, 3, 1);
            fb_hline(sx + 7, sy, 3, 1);
        } else {
            fb_line(sx - 7, sy - 7, sx - 5, sy - 5, 1);
            fb_line(sx + 5, sy - 5, sx + 7, sy - 7, 1);
            fb_line(sx - 7, sy + 7, sx - 5, sy + 5, 1);
            fb_line(sx + 5, sy + 5, sx + 7, sy + 7, 1);
        }
        fb_text_center(105, (fx == OLED_FX_BSPC) ? "CLR!" : "CLEAR", 1);
    } else {
        /* Drifting cumulus / cumulonimbus cloud */
        int drift = (int)((ost.frame / 6) % 5) - 2;
        int clx = 6 + drift;
        int cly = 80;
        static const char *const cloud[8] = {
            "......####..........",
            "....########........",
            "...##########.###...",
            ".##################.",
            "####################",
            "####################",
            ".##################.",
            "....................",
        };
        for (int r = 0; r < 8; r++) {
            for (int c = 0; c < 20; c++) {
                if (cloud[r][c] == '#') {
                    fb_px(clx + c, cly + r, 1);
                }
            }
        }

        if (storm) {
            /* Convective storm: flashing lightning bolt + heavy rain */
            if ((ost.frame % 4) < 2 || fx == OLED_FX_ENTER) {
                fb_line(16, 88, 13, 93, 1);
                fb_hline(13, 93, 5, 1);
                fb_line(17, 93, 13, 100, 1);
            }
            for (int i = 0; i < 4; i++) {
                int rx = 6 + i * 6;
                int ry = 89 + (int)((ost.frame * 2 + i * 3) % 10);
                fb_vline(rx, ry, 2, 1);
            }
            fb_text_center(105, (fx == OLED_FX_ENTER) ? "LOCK!" : "STORM", 1);
        } else {
            /* Gentle rain / cloud breeze */
            for (int i = 0; i < 3; i++) {
                int rx = 9 + i * 6;
                int ry = 89 + (int)((ost.frame + i * 4) % 9);
                fb_vline(rx, ry, 2, 1);
            }
            const char *rlbl = (fx == OLED_FX_SPACE) ? "PING!"
                                                     : ((fx == OLED_FX_TAB) ? "SCAN!" : "CLOUD");
            fb_text_center(105, rlbl, 1);
        }
    }
}

/* ============================================================================
 * Dual-Screen Linked State Packing & BLE Sync (Central -> Peripheral)
 *   - Keeps EYES blink/gaze/mood and WALK pet position phase-locked across L+R
 *   - Zero BLE traffic on non-linked pages or when idle/asleep
 * ============================================================================ */
#define LINK_WORLD_RIGHT_X0 36 /* Left OLED: 0..31, physical gap: 32..35, Right OLED: 36..67 */
#define LINK_PET_MIN_X 4
#define LINK_PET_MAX_X 48

static inline int64_t oled_clock_phase_ms_locked(int64_t now) {
    int64_t d = (now - ost.link_epoch_ms) % OLED_LINK_PERIOD_MS;
    if (d < 0) {
        d += OLED_LINK_PERIOD_MS;
    }
    return d;
}

static inline uint32_t oled_next_edge_delay_ms_locked(int64_t now) {
    /* Align 8 FPS timer to fire 8ms past each 125ms ring tick edge on BOTH halves */
    int64_t phase = oled_clock_phase_ms_locked(now);
    int64_t rem = OLED_FAST_MS - (phase % OLED_FAST_MS) + 8LL;
    if (rem > OLED_FAST_MS) {
        rem -= OLED_FAST_MS;
    }
    if (rem < 2LL) {
        rem += OLED_FAST_MS;
    }
    return (uint32_t)rem;
}

static inline void oled_reset_linked_page_fx_locked(void) {
    ost.pet_dash = false;
    ost.food_y = 46;
    ost.duel_hit_ttl = 0;
    ost.storm_flash_ttl = 0;
    ost.trench_roll_q = 0;
    if (ost.pet_world_x < 4 || ost.pet_world_x > 48) {
        ost.pet_world_x = 12;
    }
}

static inline int64_t oled_key_ref_ms_locked(void) {
    return (ost.last_key_ms > 0) ? ost.last_key_ms : ost.boot_ref_ms;
}

static inline bool oled_walk_is_sleeping_locked(int64_t now) {
#if !IS_CENTRAL_HALF
    if (ost.split_connected) {
        return (ost.eye_mood != 0);
    }
#endif
    int64_t ref = oled_key_ref_ms_locked();
    return (ref > 0 && (now - ref) > (SLEEP_PET_IDLE_MS + 4000));
}

static inline bool oled_duel_is_standby_locked(int64_t now) {
#if !IS_CENTRAL_HALF
    if (ost.split_connected) {
        return (ost.eye_mood >= 5);
    }
#endif
    int64_t ref = oled_key_ref_ms_locked();
    return (ref > 0 && (now - ref) > SLEEP_PET_IDLE_MS);
}

static inline bool oled_fish_is_idle_locked(int64_t now) {
#if !IS_CENTRAL_HALF
    if (ost.split_connected) {
        return (ost.eye_mood >= 5);
    }
#endif
    int64_t ref = oled_key_ref_ms_locked();
    return (ref > 0 && (now - ref) > (SLEEP_PET_IDLE_MS + 4000));
}

#if IS_CENTRAL_HALF
static bool pos_is_left_half(uint32_t pos) {
    if (pos <= 5 || (pos >= 12 && pos <= 17) || (pos >= 24 && pos <= 29) ||
        (pos >= 36 && pos <= 42) || (pos >= 50 && pos <= 54)) {
        return true;
    }
    return false;
}

static uint32_t oled_pack_link_state_locked(int64_t now, bool apply_page, bool show_toast) {
    int64_t phase_ms = oled_clock_phase_ms_locked(now);
    uint8_t tick = (uint8_t)(phase_ms / OLED_FAST_MS);
    uint8_t sub_q = (uint8_t)MIN(3LL, (phase_ms % OLED_FAST_MS) / 31LL);
    uint32_t pos_enc = (uint32_t)CLAMP(ost.pet_world_x + 16, 0, 127);
    /* Always send authoritative right_page (equal to ost.page on linked modes, independent on non-linked) */
    uint8_t rp = oled_is_linked_page(ost.page) ? ost.page : ost.right_page;
    uint32_t v = 0;
    v |= ((uint32_t)tick & 0xFFU) << 0;              /* 8-bit crystal-clock ring tick (0..255) */
    v |= ((uint32_t)sub_q & 0x3U) << 8;              /* 2-bit quarter-tick phase (0/31/62/94ms) */
    v |= ((uint32_t)(ost.eye_gaze & 0x7U)) << 10;    /* 3-bit gaze / active hand side */
    v |= ((uint32_t)(ost.eye_mood & 0x7U)) << 13;    /* 3-bit mood / sleep / WPM tier */
    v |= (pos_enc & 0x7FU) << 16;                    /* 7-bit world X (-16..111) */
    v |= (ost.pet_dir_left ? 1U : 0U) << 23;         /* 1-bit direction / strike side */
    v |= (ost.pet_dash ? 1U : 0U) << 24;             /* 1-bit dash / food / bolt / pulse / light */
    v |= ((uint32_t)(rp & 0x1FU)) << 25;             /* 5-bit page index (supports up to 32 pages) */
    v |= (apply_page ? 1U : 0U) << 30;
    v |= (show_toast ? 1U : 0U) << 31;
    return v;
}
#endif

#if !IS_CENTRAL_HALF
static bool oled_unpack_link_state_locked(uint32_t v, int64_t now, bool *out_need_draw,
                                          bool *out_need_align) {
    bool prev_dash = ost.pet_dash;
    uint8_t prev_gaze = ost.eye_gaze;
    uint8_t prev_mood = ost.eye_mood;
    bool prev_dir = ost.pet_dir_left;
    uint8_t prev_page = ost.page;
    bool apply_page = ((v >> 30) & 0x1U) != 0;
    bool show_toast = ((v >> 31) & 0x1U) != 0;
    bool page_changed = false;
    bool should_save = false;

    /* 1. Apply page switch FIRST so FX reset & rising-edge triggers inspect the new page.
     *    In Dongle mode, Left Peripheral receives solo pages via OLED_SYNC_META (bits 15..28)
     *    and linked pages (10..19) via OLED_SYNC_LINK; Right accepts both for direct+dongle compat. */
    if (apply_page) {
        uint8_t p = (uint8_t)((v >> 25) & 0x1FU);
        bool side_accept = (!IS_LEFT_HALF) || oled_is_linked_page(p);
        if (side_accept && p < SOFLE_OLED_PAGE_COUNT) {
            if (p != prev_page) {
                ost.page = p;
                oled_reset_linked_page_fx_locked();
                ost.last_auto_cycle_ms = now;
                page_changed = true;
                if (show_toast) {
                    should_save = true;
                }
            }
            if (show_toast) {
                ost.milestone_kind = OLED_MS_NONE;
                ost.splash_kind = OLED_SPLASH_NONE;
                ost.splash_until_ms = 0;
                snprintf(ost.toast_l1, sizeof(ost.toast_l1), "PAGE");
                snprintf(ost.toast_l2, sizeof(ost.toast_l2), "%s", oled_page_labels[p]);
                ost.toast_os = -1;
                ost.toast_until_ms = now + TOAST_BRIEF_MS;
                ost.last_auto_cycle_ms = now;
            }
        }
    }

    /* 2. Crystal-clock phase lock with +22ms mean BLE split GATT transit compensation */
    uint8_t rx_tick = (uint8_t)(v & 0xFFU);
    uint8_t rx_sub_q = (uint8_t)((v >> 8) & 0x3U);
    int64_t est_central_phase =
        ((int64_t)rx_tick * OLED_FAST_MS + (int64_t)rx_sub_q * 31LL + 15LL + 22LL) %
        OLED_LINK_PERIOD_MS;
    int64_t cur_phase = oled_clock_phase_ms_locked(now);
    int64_t err = est_central_phase - cur_phase;
    if (err > (OLED_LINK_PERIOD_MS / 2)) {
        err -= OLED_LINK_PERIOD_MS;
    } else if (err < -(OLED_LINK_PERIOD_MS / 2)) {
        err += OLED_LINK_PERIOD_MS;
    }

    bool resynced = false;
    if (!ost.link_clock_locked || err > 120 || err < -120) {
        ost.link_epoch_ms = now - est_central_phase;
        ost.link_clock_locked = true;
        resynced = true;
    } else if (err > 24 || err < -24) {
        /* Smooth half-step slew absorbs BLE jitter without causing a visible frame jump */
        ost.link_epoch_ms -= (err / 2);
        resynced = true;
    }

    int64_t aligned_phase = oled_clock_phase_ms_locked(now);
    uint8_t aligned_tick = (uint8_t)(aligned_phase / OLED_FAST_MS);
    ost.link_tick = aligned_tick;
    /* Mark this tick as already stepped so an immediate redraw NEVER advances link_tick by +1! */
    ost.prev_step_tick = aligned_tick;

    /* 3. Unpack synced dual-screen animation state */
    ost.eye_gaze = (uint8_t)((v >> 10) & 0x7U);
    ost.eye_mood = (uint8_t)((v >> 13) & 0x7U);
    int16_t pos_enc = (int16_t)((v >> 16) & 0x7FU);
    ost.pet_world_x = pos_enc - 16;
    ost.pet_dir_left = ((v >> 23) & 0x1U) != 0;
    ost.pet_dash = ((v >> 24) & 0x1U) != 0;

    /* 4. Trigger local sub-counters on rising edge or hand-switch using updated ost.page */
    if (ost.page == SOFLE_OLED_PAGE_FISH && ost.pet_dash) {
        if (page_changed || !prev_dash || prev_gaze != ost.eye_gaze) {
            ost.food_y = 46;
        }
    } else if (ost.page == SOFLE_OLED_PAGE_STRM && ost.pet_dash) {
        if (page_changed || !prev_dash) {
            ost.storm_flash_ttl = 3;
        }
    }

    bool discrete_changed = (prev_gaze != ost.eye_gaze) || (prev_mood != ost.eye_mood) ||
                            (prev_dash != ost.pet_dash) || (prev_dir != ost.pet_dir_left);
    /* If discrete state arrives shortly AFTER the aligned 125ms tick edge (<35ms), Central
     * just rendered it -> catch up immediately; otherwise wait for the shared aligned edge
     * so BOTH halves render the change on the exact same millisecond! */
    bool catchup_after_edge = discrete_changed && ((aligned_phase % OLED_FAST_MS) < 35LL);
    if (out_need_draw) {
        *out_need_draw = page_changed || show_toast || catchup_after_edge;
    }
    if (out_need_align) {
        *out_need_align = resynced || page_changed;
    }

    return should_save;
}
#endif

#if IS_CENTRAL_HALF && IS_ENABLED(CONFIG_ZMK_SPLIT_BLE) && DT_HAS_COMPAT_STATUS_OKAY(DT_DRV_COMPAT)
static struct k_spinlock oled_sync_spinlock;
static bool oled_pending_apply_page;
static bool oled_pending_show_toast;
static uint32_t oled_packed_link;
static bool oled_packed_link_valid;

static void oled_push_link_work_fn(struct k_work *work) {
    ARG_UNUSED(work);
    k_spinlock_key_t key = k_spin_lock(&oled_sync_spinlock);
    bool valid = oled_packed_link_valid;
    uint32_t packed = oled_packed_link;
    oled_packed_link_valid = false;
    oled_pending_apply_page = false;
    oled_pending_show_toast = false;
    k_spin_unlock(&oled_sync_spinlock, key);

    if (!valid || !sofle_split_is_connected()) {
        return;
    }

    struct zmk_behavior_binding binding = {
        .behavior_dev = DEVICE_DT_NAME(DT_DRV_INST(0)),
        .param1 = OLED_SYNC_LINK,
        .param2 = packed,
    };
    struct zmk_behavior_binding_event ev = {
        .position = 0,
        .timestamp = k_uptime_get(),
    };
    zmk_split_central_invoke_behavior(0, &binding, ev, true);
}
static K_WORK_DEFINE(oled_push_link_work, oled_push_link_work_fn);

static void oled_queue_link_sync_locked(int64_t now, bool apply_page, bool show_toast) {
    /* Pack while oled_lock is already held so sys_work_q sends lock-free without ever
     * blocking Zephyr BLE host work on 3D OLED frame rendering. */
    k_spinlock_key_t key = k_spin_lock(&oled_sync_spinlock);
    bool apply_p = oled_pending_apply_page || apply_page;
    bool toast_p = oled_pending_show_toast || show_toast;
    oled_pending_apply_page = apply_p;
    oled_pending_show_toast = toast_p;
    k_spin_unlock(&oled_sync_spinlock, key);

    uint32_t packed = oled_pack_link_state_locked(now, apply_p, toast_p);

    key = k_spin_lock(&oled_sync_spinlock);
    oled_packed_link = packed;
    oled_packed_link_valid = true;
    k_spin_unlock(&oled_sync_spinlock, key);

    ost.last_link_sync_ms = now;
    k_work_submit(&oled_push_link_work);
}

static uint8_t oled_pending_meta_toast;
static bool oled_pending_meta_save;
static uint8_t oled_pending_meta_fx;
static uint8_t oled_pending_meta_ms_kind;
static uint32_t oled_packed_meta;
static bool oled_packed_meta_valid;

static void oled_push_meta_work_fn(struct k_work *work) {
    ARG_UNUSED(work);
    k_spinlock_key_t key = k_spin_lock(&oled_sync_spinlock);
    bool valid = oled_packed_meta_valid;
    uint32_t packed = oled_packed_meta;
    oled_packed_meta_valid = false;
    oled_pending_meta_toast = 0;
    oled_pending_meta_save = false;
    oled_pending_meta_fx = 0;
    oled_pending_meta_ms_kind = 0;
    k_spin_unlock(&oled_sync_spinlock, key);

    if (!valid || !sofle_split_is_connected()) {
        return;
    }

    struct zmk_behavior_binding binding = {
        .behavior_dev = DEVICE_DT_NAME(DT_DRV_INST(0)),
        .param1 = OLED_SYNC_META,
        .param2 = packed,
    };
    struct zmk_behavior_binding_event ev = {
        .position = 0,
        .timestamp = k_uptime_get(),
    };
    zmk_split_central_invoke_behavior(0, &binding, ev, true);
}
static K_WORK_DELAYABLE_DEFINE(oled_push_meta_work, oled_push_meta_work_fn);

static void oled_pack_and_queue_meta_locked(uint8_t toast_kind, bool save_nvs, uint8_t fx,
                                            uint8_t ms_kind, bool delay_stagger) {
    uint8_t spd = MIN(ost.cycle_spd_idx, (uint8_t)(OLED_CYCLE_SPD_COUNT - 1));
    bool auto_cycle = ost.auto_cycle;
    bool auto_random = ost.auto_random;

    k_spinlock_key_t key = k_spin_lock(&oled_sync_spinlock);
    if (toast_kind != 0) {
        oled_pending_meta_toast = toast_kind;
    }
    if (save_nvs) {
        oled_pending_meta_save = true;
    }
    if (fx != OLED_FX_NONE) {
        oled_pending_meta_fx = fx;
    }
    if (ms_kind != OLED_MS_NONE) {
        oled_pending_meta_ms_kind = ms_kind;
    }
    oled_packed_meta = (auto_cycle ? 1U : 0U) | (((uint32_t)spd & 0x7U) << 1) |
                       (((uint32_t)oled_pending_meta_toast & 0x3U) << 4) |
                       ((oled_pending_meta_save ? 1U : 0U) << 6) |
                       (((uint32_t)oled_pending_meta_fx & 0x7U) << 7) |
                       ((auto_random ? 1U : 0U) << 10) |
                       (((uint32_t)oled_pending_meta_ms_kind & 0xFU) << 11);
    oled_packed_meta_valid = true;
    k_spin_unlock(&oled_sync_spinlock, key);

    k_work_reschedule(&oled_push_meta_work, delay_stagger ? K_MSEC(120) : K_NO_WAIT);
}

static void oled_queue_meta_sync_locked(uint8_t toast_kind, bool save_nvs, bool delay_stagger) {
    oled_pack_and_queue_meta_locked(toast_kind, save_nvs, OLED_FX_NONE, OLED_MS_NONE, delay_stagger);
}

static void oled_queue_fx_sync_locked(int64_t now, uint8_t fx) {
    if (fx == OLED_FX_NONE) {
        return;
    }
    /* Anti-thrash BLE cap: at most ~2.8 Hz special-key emote sync to Peripheral */
    if ((now - ost.last_fx_sync_ms) < 350) {
        return;
    }
    ost.last_fx_sync_ms = now;
    oled_pack_and_queue_meta_locked(0, false, fx, OLED_MS_NONE, false);
}

static void oled_queue_milestone_sync_locked(uint8_t kind) {
    oled_pack_and_queue_meta_locked(0, false, OLED_FX_NONE, kind, false);
}
#else
static inline void oled_queue_link_sync_locked(int64_t now, bool apply_page, bool show_toast) {
    ARG_UNUSED(now);
    ARG_UNUSED(apply_page);
    ARG_UNUSED(show_toast);
}
static inline void oled_queue_meta_sync_locked(uint8_t toast_kind, bool save_nvs,
                                               bool delay_stagger) {
    ARG_UNUSED(toast_kind);
    ARG_UNUSED(save_nvs);
    ARG_UNUSED(delay_stagger);
}
static inline void oled_queue_milestone_sync_locked(uint8_t kind) { ARG_UNUSED(kind); }
#endif

/* Advance shared dual-screen phase & animation state strictly once per 125ms crystal tick */
static void oled_step_linked_state_locked(int64_t now) {
    uint8_t cur_tick = (uint8_t)(oled_clock_phase_ms_locked(now) / OLED_FAST_MS);
    ost.link_tick = cur_tick;
    if (ost.prev_step_tick == cur_tick) {
        /* Extra keypress/toast renders within the same 125ms slot NEVER double-step link_tick! */
        return;
    }
    ost.prev_step_tick = cur_tick;

    if (!oled_is_linked_page(ost.page)) {
        return;
    }

    int64_t key_ref = oled_key_ref_ms_locked();
    bool idle_sleep = (key_ref > 0 && (now - key_ref) > SLEEP_PET_IDLE_MS);
#if IS_CENTRAL_HALF
    /* Snapshot BEFORE physics mutations so reactive transitions are never missed */
    uint8_t prev_mood = ost.eye_mood;
    uint8_t prev_gaze = ost.eye_gaze;
    bool prev_dash = ost.pet_dash;
    bool prev_dir = ost.pet_dir_left;
    bool force_sync = false;
#endif

    /* Per-mode symmetric physics across Left & Right halves */
    switch (ost.page) {
    case SOFLE_OLED_PAGE_WALK: {
        bool walk_sleep = oled_walk_is_sleeping_locked(now);
        if (!walk_sleep) {
            /* Smooth cross-screen pace so BLE jitter never splits the cat across the gap */
            bool move_now = ost.pet_dash ? ((ost.link_tick % 2U) == 0U)
                                         : ((ost.link_tick % 3U) == 0U);
            if (move_now) {
                if (ost.pet_dir_left) {
                    ost.pet_world_x -= 1;
                    if (ost.pet_world_x <= LINK_PET_MIN_X) {
                        ost.pet_world_x = LINK_PET_MIN_X;
                        ost.pet_dir_left = false;
                    }
                } else {
                    ost.pet_world_x += 1;
                    if (ost.pet_world_x >= LINK_PET_MAX_X) {
                        ost.pet_world_x = LINK_PET_MAX_X;
                        ost.pet_dir_left = true;
                    }
                }
            }
        }
        break;
    }
    case SOFLE_OLED_PAGE_FISH: {
        /* Calm glide across 68px aquarium; brisk 1px/2-tick chase toward gently sinking crumb */
        bool move_now = ost.pet_dash ? ((ost.link_tick % 2U) == 0U)
                                     : ((ost.link_tick % 3U) == 0U);
        if (move_now) {
            if (ost.pet_dir_left) {
                ost.pet_world_x -= 1;
                if (ost.pet_world_x <= 2) {
                    ost.pet_world_x = 2;
                    ost.pet_dir_left = false;
                }
            } else {
                ost.pet_world_x += 1;
                if (ost.pet_world_x >= 52) {
                    ost.pet_world_x = 52;
                    ost.pet_dir_left = true;
                }
            }
        }
        if (ost.pet_dash) {
            ost.food_y += 1;
            int food_wx = (ost.eye_gaze == 2) ? 50 : 16;
            bool ate = (ost.food_y >= 64 && ost.food_y <= 82 &&
                        ost.pet_world_x + 14 >= food_wx && ost.pet_world_x <= food_wx + 4);
            if (ate || ost.food_y >= 95) {
                ost.pet_dash = false;
                ost.food_y = 46;
            }
        }
        break;
    }
    case SOFLE_OLED_PAGE_DUEL: {
        if (ost.duel_hit_ttl > 0) {
            ost.duel_hit_ttl--;
        }
        if (ost.pet_dash) {
            if (ost.pet_dir_left) {
                ost.pet_world_x -= 3;
                if (ost.pet_world_x <= 12) {
                    ost.pet_dash = false;
                    ost.duel_hit_ttl = 4;
                    ost.duel_hit_right = false;
                }
            } else {
                ost.pet_world_x += 3;
                if (ost.pet_world_x >= 52) {
                    ost.pet_dash = false;
                    ost.duel_hit_ttl = 4;
                    ost.duel_hit_right = true;
                }
            }
        }
#if IS_CENTRAL_HALF
        else if (!idle_sleep && (ost.link_tick & 31U) == 0U) {
            /* Autonomous skirmish volley every 4s (exact divisor of 1024) while awake */
            bool from_right = ((ost.link_tick >> 5) & 1U) != 0U;
            ost.pet_dash = true;
            ost.pet_dir_left = from_right;
            ost.pet_world_x = from_right ? 50 : 13;
            ost.eye_gaze = from_right ? 2 : 1;
            force_sync = true;
        }
#endif
        break;
    }
    case SOFLE_OLED_PAGE_WAVE: {
        if (ost.pet_dash) {
            if (ost.pet_dir_left) {
                ost.pet_world_x -= 3;
                if (ost.pet_world_x < -8) {
                    ost.pet_dash = false;
                }
            } else {
                ost.pet_world_x += 3;
                if (ost.pet_world_x > 75) {
                    ost.pet_dash = false;
                }
            }
        }
        break;
    }
    case SOFLE_OLED_PAGE_STRM: {
        if (ost.storm_flash_ttl > 0) {
            ost.storm_flash_ttl--;
            if (ost.storm_flash_ttl == 0) {
                ost.pet_dash = false;
            }
        }
#if IS_CENTRAL_HALF
        /* Trigger synchronized cross-screen lightning bolts every 4s (exact divisor of 256) */
        if (ost.eye_mood >= 3 && ost.storm_flash_ttl == 0 && ((ost.link_tick & 31U) == 10U)) {
            ost.storm_flash_ttl = 4;
            ost.pet_dash = true;
            ost.pet_dir_left = ((ost.link_tick >> 5) & 1U) != 0U; /* false=Left bolt, true=Right */
            ost.pet_world_x = ost.pet_dir_left ? (44 + (int16_t)((ost.link_tick * 5U) & 15U))
                                               : (8 + (int16_t)((ost.link_tick * 7U) & 15U));
            force_sync = true;
        }
#endif
        break;
    }
    case SOFLE_OLED_PAGE_MESH: {
        /* Advance traveling 3D topographic uplift across 68px map + symmetrically damp orbit yaw */
        if (ost.pet_dash) {
            if (ost.pet_dir_left) {
                ost.pet_world_x -= 3;
                if (ost.pet_world_x < -12) {
                    ost.pet_dash = false;
                }
            } else {
                ost.pet_world_x += 3;
                if (ost.pet_world_x > 79) {
                    ost.pet_dash = false;
                }
            }
        }
        int8_t topo_q = (ost.eye_gaze == 1U) ? -8 : ((ost.eye_gaze == 2U) ? 8 : 0);
        if (ost.trench_roll_q < topo_q) {
            ost.trench_roll_q = (int8_t)MIN((int)topo_q, (int)ost.trench_roll_q + 2);
        } else if (ost.trench_roll_q > topo_q) {
            ost.trench_roll_q = (int8_t)MAX((int)topo_q, (int)ost.trench_roll_q - 2);
        }
        break;
    }
    case SOFLE_OLED_PAGE_TRNCH:
    case SOFLE_OLED_PAGE_WARP: {
        /* Symmetrically damped bank/yaw on BOTH halves (±2/tick) eliminates center-seam shear */
        int8_t target_q = 0;
        if (ost.eye_gaze == 1U) {
            target_q = -10;
        } else if (ost.eye_gaze == 2U) {
            target_q = 10;
        }
        if (ost.trench_roll_q < target_q) {
            ost.trench_roll_q = (int8_t)MIN((int)target_q, (int)ost.trench_roll_q + 2);
        } else if (ost.trench_roll_q > target_q) {
            ost.trench_roll_q = (int8_t)MAX((int)target_q, (int)ost.trench_roll_q - 2);
        }
        break;
    }
    default:
        break;
    }

#if IS_CENTRAL_HALF
    uint8_t active_fx = oled_active_fx_locked(now);
    if (ost.page == SOFLE_OLED_PAGE_WALK) {
        bool walk_sleep = oled_walk_is_sleeping_locked(now);
        ost.eye_mood = walk_sleep ? 1 : 0;
        ost.pet_dash = (!walk_sleep && (ost.wpm_curr >= 35 || active_fx == OLED_FX_TAB));
    } else if (ost.page == SOFLE_OLED_PAGE_EYES) {
        if (ost.caps_on || active_fx == OLED_FX_CAPS) {
            ost.eye_mood = 2; /* Angry / fierce alert */
        } else if (ost.layer_idx > 0) {
            ost.eye_mood = 1; /* Happy ^ ^ */
        } else if (ost.wpm_curr >= 45 || active_fx == OLED_FX_ENTER) {
            ost.eye_mood = 3; /* Starry hyped / ENTER confirm */
        } else if (idle_sleep) {
            ost.eye_mood = 4; /* Sleepy zZ */
        } else if ((ost.link_tick & 127U) >= 120U) {
            ost.eye_mood = 5; /* Periodic cute wink easter egg (exact divisor of 1024) */
        } else {
            ost.eye_mood = 0; /* Normal interactive gaze */
        }

        /* Calm autonomous parallel glances every 4s when idle (no random cross-eye) */
        if (now >= ost.gaze_lock_until) {
            static const uint8_t idle_gaze_seq[8] = {0, 1, 0, 2, 0, 3, 0, 0};
            ost.eye_gaze = idle_gaze_seq[(ost.link_tick >> 5) & 7U];
        }
    } else if (ost.page == SOFLE_OLED_PAGE_STRM) {
        /* Weather tier driven by live WPM + Caps Lock + ENTER lightning summon */
        bool recent = (ost.last_key_ms > 0 && (now - ost.last_key_ms) < 6000);
        if (ost.caps_on || ost.wpm_curr >= 50 || ost.storm_flash_ttl > 0 ||
            active_fx == OLED_FX_ENTER || active_fx == OLED_FX_CAPS) {
            ost.eye_mood = 3;
        } else if (ost.wpm_curr >= 25) {
            ost.eye_mood = 2;
        } else if (ost.wpm_curr > 0 || recent || active_fx == OLED_FX_SPACE ||
                   active_fx == OLED_FX_TAB) {
            ost.eye_mood = 1;
        } else {
            ost.eye_mood = 0;
        }
    } else if (ost.page == SOFLE_OLED_PAGE_DUEL || ost.page == SOFLE_OLED_PAGE_FISH) {
        bool standby = (ost.page == SOFLE_OLED_PAGE_DUEL)
                           ? (!ost.pet_dash && ost.duel_hit_ttl == 0 &&
                              oled_duel_is_standby_locked(now))
                           : (!ost.pet_dash && oled_fish_is_idle_locked(now));
        if (standby && !ost.caps_on && ost.wpm_curr == 0 && active_fx == OLED_FX_NONE) {
            ost.eye_mood = 5; /* Synced idle/standby sentinel for both halves */
        } else if (ost.caps_on || ost.wpm_curr >= 60 || active_fx == OLED_FX_ENTER ||
                   active_fx == OLED_FX_CAPS) {
            ost.eye_mood = 4;
        } else if (ost.wpm_curr >= 40) {
            ost.eye_mood = 3;
        } else if (ost.wpm_curr >= 20) {
            ost.eye_mood = 2;
        } else if (ost.wpm_curr > 0 || active_fx != OLED_FX_NONE ||
                   (ost.last_key_ms > 0 && (now - ost.last_key_ms) < 4000)) {
            ost.eye_mood = 1;
        } else {
            ost.eye_mood = 0;
        }
    } else if (ost.page == SOFLE_OLED_PAGE_WAVE || ost.page == SOFLE_OLED_PAGE_MESH ||
               ost.page == SOFLE_OLED_PAGE_TRNCH || ost.page == SOFLE_OLED_PAGE_DONUT ||
               ost.page == SOFLE_OLED_PAGE_WARP) {
        if (ost.caps_on || ost.wpm_curr >= 60 || active_fx == OLED_FX_ENTER ||
            active_fx == OLED_FX_CAPS) {
            ost.eye_mood = 4;
        } else if (ost.wpm_curr >= 40 || active_fx == OLED_FX_SPACE) {
            ost.eye_mood = 3;
        } else if (ost.wpm_curr >= 20 || active_fx == OLED_FX_TAB) {
            ost.eye_mood = 2;
        } else if (ost.wpm_curr > 0 || active_fx != OLED_FX_NONE ||
                   (ost.last_key_ms > 0 && (now - ost.last_key_ms) < 4000)) {
            ost.eye_mood = 1;
        } else {
            ost.eye_mood = 0;
        }
        /* Return TOPO orbit, TRNCH bank & WARP yaw smoothly to level center after 2.2s idle */
        if ((ost.page == SOFLE_OLED_PAGE_MESH || ost.page == SOFLE_OLED_PAGE_TRNCH ||
             ost.page == SOFLE_OLED_PAGE_WARP) &&
            now >= ost.gaze_lock_until && ost.eye_gaze != 0U) {
            ost.eye_gaze = 0U;
        }
    }

    /* Crystal-clock phase lock already blinks both eyes on the exact same tick — no blink spam! */
    bool state_changed = force_sync || (prev_mood != ost.eye_mood) ||
                         (prev_gaze != ost.eye_gaze) || (prev_dash != ost.pet_dash) ||
                         (prev_dir != ost.pet_dir_left);
    if (state_changed) {
        ost.link_sync_dirty = true;
    }
    /* Keep split BLE airtime clean: max 5 Hz reactive sync (with dirty latch so nothing drops),
     * plus 2.0s crystal-phase heartbeat while active */
    bool debounce_ok = (now - ost.last_link_sync_ms) >= 200;
    bool heartbeat_due = (!idle_sleep) && ((now - ost.last_link_sync_ms) >= 2000);

    if ((ost.link_sync_dirty && debounce_ok) || heartbeat_due) {
        ost.link_sync_dirty = false;
        oled_queue_link_sync_locked(now, true, false);
    }
#else
    /* Peripheral local fallback when disconnected from Central */
    if (!ost.split_connected) {
        if (ost.page == SOFLE_OLED_PAGE_EYES) {
            if (ost.caps_on) {
                ost.eye_mood = 2;
            } else if (idle_sleep) {
                ost.eye_mood = 4;
            } else {
                ost.eye_mood = 0;
            }
        } else if (ost.page == SOFLE_OLED_PAGE_WALK) {
            bool walk_sleep = oled_walk_is_sleeping_locked(now);
            ost.eye_mood = walk_sleep ? 1 : 0;
            ost.pet_dash = (!walk_sleep && ost.wpm_curr >= 35);
        } else if (ost.page == SOFLE_OLED_PAGE_STRM) {
            ost.eye_mood = ost.caps_on ? 3 : ((ost.wpm_curr >= 25) ? 2 : ((ost.wpm_curr > 0) ? 1 : 0));
        } else {
            ost.eye_mood = (ost.wpm_curr >= 40) ? 3 : ((ost.wpm_curr > 0) ? 1 : 0);
        }
    }
#endif
}

/* ============================================================================
 * Page 7: Dual-Screen Linked Sharp Slanted Cyber Eyes (Left = Left Eye, Right = Right)
 * ============================================================================ */
static void sharp_eye_bounds(int u, bool fierce, int *out_top, int *out_bot) {
    /* u = 0 (outer swept wing) .. 29 (inner pointed corner toward nose bridge) */
    int top = (fierce ? 55 : 50) + (u * (fierce ? 15 : 17)) / 29;
    int bot;
    if (u <= 6) {
        bot = 53 + (u * 20) / 6;
    } else if (u <= 15) {
        bot = 73 + ((u - 6) * 13) / 9;
    } else if (u <= 23) {
        bot = 86 - ((u - 15) * 4) / 8;
    } else {
        bot = 82 - ((u - 23) * 11) / 6;
    }
    if (fierce && bot > top + 2) {
        bot -= 2;
    }
    *out_top = top;
    *out_bot = bot;
}

static void draw_page_eyes(int64_t now_ms) {
    bool is_left = (IS_LEFT_HALF != 0);
    uint8_t fx = oled_active_fx_locked(now_ms);
    uint8_t mood = ost.eye_mood;
    uint8_t gaze = ost.eye_gaze;
    bool blink = ((ost.link_tick % 32U) >= 30U) || (fx == OLED_FX_BSPC);
    if (fx == OLED_FX_ENTER && mood != 2) {
        mood = 3; /* Starry confirmation flash on Enter */
    } else if (fx == OLED_FX_CAPS) {
        mood = 2; /* Instant fierce glare on Caps Lock */
    }

    if (mood == 4) {
        /* Cool half-slanted resting closed eye + floating zZ */
        for (int u = 1; u <= 28; u++) {
            int x = is_left ? (1 + u) : (30 - u);
            int y = 66 + (u * 10) / 29;
            fb_px(x, y, 1);
            fb_px(x, y + 1, 1);
            if (u >= 4 && u <= 24) {
                fb_px(x, y + 2, 1);
            }
        }
        /* Upturned outer lash accent */
        fb_px(is_left ? 1 : 30, 65, 1);

        int z_bob = (int)((ost.link_tick / 4U) % 5U);
        fb_text(is_left ? 18 : 6, 45 + z_bob, "Z", 1);
        fb_text(is_left ? 10 : 18, 55 - (z_bob / 2), "z", 1);
        fb_text_center(105, "ZZZ..", 1);
        return;
    }

    if (mood == 1) {
        /* Sharp sleek slanted smiling eye arc + cool brow */
        for (int u = 2; u <= 27; u++) {
            int x = is_left ? (1 + u) : (30 - u);
            int by = 45 + (u * 8) / 29;
            fb_px(x, by, 1);
        }
        for (int t = 0; t < 3; t++) {
            if (is_left) {
                fb_line(2, 66 + t, 14, 57 + t, 1);
                fb_line(14, 57 + t, 28, 74 + t, 1);
            } else {
                fb_line(29, 66 + t, 17, 57 + t, 1);
                fb_line(17, 57 + t, 3, 74 + t, 1);
            }
        }
        /* Sleek diagonal cheek lines */
        for (int i = 0; i < 3; i++) {
            int bx = 6 + i * 7;
            fb_line(bx, 86, bx + 2, 83, 1);
        }
        fb_text_center(105, "HAPPY", 1);
        return;
    }

    if (mood == 5 && is_left) {
        /* Left eye razor '>' wink with slanted brow */
        for (int t = 0; t < 2; t++) {
            fb_line(2, 43 + t, 27, 52 + t, 1);
        }
        for (int t = 0; t < 3; t++) {
            fb_line(3, 56 + t, 25, 69 + t, 1);
            fb_line(25, 70 + t, 5, 81 + t, 1);
        }
        fb_text_center(105, "WINK!", 1);
        return;
    }

    if (mood == 0 && blink) {
        /* Phase-locked sharp slanted blink across both screens */
        for (int u = 0; u <= 29; u++) {
            int x = is_left ? (1 + u) : (30 - u);
            int y = 63 + (u * 12) / 29;
            fb_px(x, y, 1);
            fb_px(x, y + 1, 1);
            if (u >= 3 && u <= 26) {
                fb_px(x, y + 2, 1);
            }
        }
        fb_text_center(105, (fx == OLED_FX_BSPC) ? "OOPS" : "BLINK", 1);
        return;
    }

    bool fierce = (mood == 2);

    /* 1. Draw luminous razor-slanted almond-blade eye socket (clipped cleanly per column) */
    for (int u = 0; u <= 29; u++) {
        int top, bot;
        sharp_eye_bounds(u, fierce, &top, &bot);
        if (bot >= top) {
            int x = is_left ? (1 + u) : (30 - u);
            fb_vline(x, top, bot - top + 1, 1);
        }
    }

    /* 2. Compute focused pupil offset (dx, dy) */
    int dx = 0;
    int dy = 0;
    if (fierce) {
        /* Predatory inward glare toward center nose bridge */
        dx = is_left ? 4 : -4;
        dy = 2;
    } else if (fx == OLED_FX_SPACE) {
        /* Wide surprised upward glance on Space */
        dx = 0;
        dy = -4;
    } else if (fx == OLED_FX_TAB) {
        /* Sharp parallel horizontal scan on Tab */
        dx = ((ost.link_tick / 2U) & 1U) ? 5 : -5;
        dy = 0;
    } else if (mood == 5 && !is_left) {
        /* Cool slanted side-eye toward winking Left eye */
        dx = -5;
        dy = 0;
    } else {
        switch (gaze) {
        case 1: /* Look Left together */
            dx = -5;
            break;
        case 2: /* Look Right together */
            dx = 5;
            break;
        case 3: /* Look Up */
            dy = -5;
            break;
        case 4: /* Look Down */
            dy = 5;
            break;
        case 5: /* Cross-eyed sharp side-glare at each other */
            dx = is_left ? 5 : -5;
            break;
        default:
            break;
        }
    }

    /* 3. Carve sleek vertical feline/cyber dark iris strictly CLIPPED inside slanted eyelids! */
    int pcx = (is_left ? 16 : 15) + dx;
    int pcy = 70 + dy;
    int rx = fierce ? 3 : 5; /* Razor slit on CAPS!, sleek sharp oval in normal */
    int ry = fierce ? 9 : 10;

    for (int u = 0; u <= 29; u++) {
        int x = is_left ? (1 + u) : (30 - u);
        int ox = x - pcx;
        if (ox < 0) ox = -ox;
        if (ox > rx) {
            continue;
        }
        int top, bot;
        sharp_eye_bounds(u, fierce, &top, &bot);
        /* Taper iris height sharply toward edges for keen feline/mecha look */
        int span = (ry * (rx + 1 - ox)) / (rx + 1);
        int y0 = MAX(top + 1, pcy - span);
        int y1 = MIN(bot - 1, pcy + span);
        if (y1 >= y0) {
            fb_vline(x, y0, y1 - y0 + 1, 0);
        }
    }

    /* 4. Specular catchlights or Hyped star inside iris */
    if (mood == 3) {
        int arm = ((ost.link_tick / 2U) % 2U) ? 5 : 3;
        fb_hline(pcx - arm, pcy, arm * 2 + 1, 1);
        fb_vline(pcx, pcy - arm, arm * 2 + 1, 1);
        fb_rect_fill(pcx - 1, pcy - 1, 3, 3, 1);
        /* Outer wing electric sparks */
        fb_px(is_left ? 2 : 29, 43, 1);
        fb_px(is_left ? 5 : 26, 46, 1);
        fb_px(is_left ? 27 : 4, 92, 1);
    } else if (fierce) {
        /* Cold razor glint near top of vertical slit */
        fb_px(pcx, pcy - 4, 1);
        fb_px(pcx, pcy - 3, 1);
        fb_px(pcx + (is_left ? -1 : 1), pcy - 4, 1);
    } else {
        /* Sharp anime-style primary + secondary specular catchlights */
        int gx = pcx + (is_left ? -2 : 1);
        fb_rect_fill(gx, pcy - 4, 2, 3, 1);
        fb_px(pcx + (is_left ? 2 : -2), pcy + 4, 1);
    }

    /* 5. Razor-sharp slanted eyebrow & fierce outer eyeliner wing */
    int brow_off = fierce ? 4 : ((fx == OLED_FX_SPACE) ? 8 : 6);
    for (int u = 0; u <= 28; u++) {
        int top, bot;
        sharp_eye_bounds(u, fierce, &top, &bot);
        int x = is_left ? (1 + u) : (30 - u);
        int by = top - brow_off + (fierce ? (u / 10) : 0);
        fb_px(x, by, 1);
        fb_px(x, by + 1, 1);
        if (fierce && u >= 6) {
            fb_px(x, by + 2, 1);
        }
    }
    /* Crisp outer corner eyeliner tail flick */
    fb_px(is_left ? 0 : 31, fierce ? 54 : 49, 1);
    fb_px(is_left ? 0 : 31, fierce ? 55 : 50, 1);

    if (fierce) {
        fb_text_center(105, "CAPS!", 1);
    } else if (fx == OLED_FX_ENTER) {
        fb_text_center(105, "OK!!", 1);
    } else if (fx == OLED_FX_SPACE) {
        fb_text_center(105, "HOP!", 1);
    } else if (fx == OLED_FX_TAB) {
        fb_text_center(105, "SCAN>", 1);
    } else if (mood == 3) {
        fb_text_center(105, "HYPED", 1);
    } else if (mood == 5) {
        fb_text_center(105, "WINK!", 1);
    } else if (gaze == 1) {
        fb_text_center(105, "<- L", 1);
    } else if (gaze == 2) {
        fb_text_center(105, "R ->", 1);
    } else if (gaze == 5) {
        fb_text_center(105, "PEEK!", 1);
    } else {
        fb_text_center(105, is_left ? "EYE-L" : "EYE-R", 1);
    }
}

/* ============================================================================
 * Page 8: Cross-Screen Walking Pet (68px Virtual Stage Spanning Left + Right)
 * ============================================================================ */
static void draw_sprite_world(const char *const *spr, int h, int w, int world_x, int y0,
                              bool flip_x, int view_x0) {
    for (int r = 0; r < h; r++) {
        for (int c = 0; c < w; c++) {
            int sc = flip_x ? (w - 1 - c) : c;
            if (spr[r][sc] == '#') {
                int sx = (world_x + c) - view_x0;
                if (sx >= 0 && sx < VIRT_W) {
                    fb_px(sx, y0 + r, 1);
                }
            }
        }
    }
}

static void draw_page_walk(int64_t now_ms) {
    bool is_left = (IS_LEFT_HALF != 0);
    int view_x0 = is_left ? 0 : LINK_WORLD_RIGHT_X0;
    bool sleeping = oled_walk_is_sleeping_locked(now_ms);

    /* 1. Continuous sky: clouds seamlessly drift across Left -> Right (period 128 divides 1024) */
    static const char *const mini_cloud[5] = {
        "...####.....",
        ".########...",
        "###########.",
        ".#########..",
        "............",
    };
    int c1_wx = (int)((ost.link_tick >> 1) & 127U) - 20;
    int c2_wx = (int)(((ost.link_tick >> 1) + 64U) & 127U) - 20;
    draw_sprite_world(mini_cloud, 5, 12, c1_wx, 43, false, view_x0);
    draw_sprite_world(mini_cloud, 5, 12, c2_wx, 52, false, view_x0);

    /* Subtle stars in upper sky */
    if (((ost.link_tick >> 3) & 1U) == 0U) {
        fb_px(is_left ? 5 : 26, 42, 1);
    } else {
        fb_px(is_left ? 24 : 7, 46, 1);
    }

    /* 2. Ground horizon + tiny grass tufts */
    fb_hline(0, 92, 32, 1);
    for (int g = 3; g < 30; g += 9) {
        fb_px(g, 91, 1);
        fb_px(g + 1, 90, 1);
    }

    /* 3. Pixel Cat sprite (18x14, facing right by default) */
    static const char *const cat_walk1[14] = {
        "...........#...#..",
        "..........###.###.",
        "..........#######.",
        "..........##.#.##.",
        "..........#######.",
        "..##.......#####..",
        ".#..#############.",
        ".#...############.",
        ".....############.",
        "......##########..",
        ".......##....##...",
        "......##......##..",
        ".....##........##.",
        "..................",
    };
    static const char *const cat_walk2[14] = {
        "...........#...#..",
        "..........###.###.",
        "..........#######.",
        "..........##.#.##.",
        "..........#######.",
        ".##........#####..",
        "..###############.",
        "...##############.",
        ".....############.",
        "......##########..",
        "........##..##....",
        "........##..##....",
        ".......##....##...",
        "..................",
    };
    static const char *const cat_sleep[10] = {
        "....#...#.......",
        "...###.###......",
        "..#########.....",
        ".##--###--##....",
        ".############...",
        "##############..",
        ".############...",
        "..##########....",
        "................",
        "................",
    };

    int px = ost.pet_world_x;
    int pet_w = sleeping ? 14 : 18;
    bool pet_visible = (px + pet_w > view_x0) && (px < view_x0 + VIRT_W);

    uint8_t fx = oled_active_fx_locked(now_ms);
    if (sleeping && fx == OLED_FX_NONE) {
        if (pet_visible) {
            draw_sprite_world(cat_sleep, 10, 16, px, 82, ost.pet_dir_left, view_x0);
            int zb = (int)((ost.link_tick / 4U) % 4U);
            fb_text(14, 65 + zb, "zZ", 1);
            fb_text_center(105, "NAP..", 1);
        } else {
            /* Quiet crescent moon on the empty companion screen */
            fb_circle(16, 70, 6, 1);
            fb_rect_fill(18, 64, 6, 12, 0);
            fb_text_center(105, "QUIET", 1);
        }
        return;
    }

    if (pet_visible) {
        const char *const *spr = ((ost.link_tick / (ost.pet_dash ? 1U : 2U)) % 2U) ? cat_walk1
                                                                                  : cat_walk2;
        int y_bob = (ost.pet_dash && (ost.link_tick % 2U)) ? -1 : 0;
        if (fx == OLED_FX_SPACE) {
            y_bob = -6; /* High joyful midair pounce! */
        } else if (fx == OLED_FX_ENTER) {
            y_bob = (ost.link_tick & 1U) ? -3 : 0; /* Celebration hop */
        } else if (fx == OLED_FX_CAPS || ost.caps_on) {
            y_bob = -2; /* Arched-back startled bristle */
        }
        draw_sprite_world(spr, 14, 18, px, 78 + y_bob, ost.pet_dir_left, view_x0);

        int head_sx = (px + (ost.pet_dir_left ? 4 : 11)) - view_x0;
        if (fx == OLED_FX_SPACE) {
            int sh_sx = (px + 4) - view_x0;
            if (sh_sx >= 0 && sh_sx + 9 < VIRT_W) {
                fb_hline(sh_sx, 91, 9, 1);
            }
            fb_text_center(105, "JUMP!", 1);
        } else if (fx == OLED_FX_ENTER) {
            /* Floating heart & confetti over cat */
            static const char *const h5[5] = {".#.#.", "#####", "#####", ".###.", "..#.."};
            draw_sprite_world(h5, 5, 5, px + 6, 65 - (int)(ost.link_tick & 1U), false, view_x0);
            fb_px(CLAMP(head_sx - 4, 1, 30), 66, 1);
            fb_px(CLAMP(head_sx + 6, 1, 30), 64, 1);
            fb_text_center(105, "YAY!!", 1);
        } else if (fx == OLED_FX_BSPC) {
            /* Skid dust + startled '?' */
            int dust_sx = (ost.pet_dir_left ? (px - 2) : (px + 17)) - view_x0;
            if (dust_sx >= 1 && dust_sx < VIRT_W - 2) {
                fb_px(dust_sx, 90, 1);
                fb_px(dust_sx + 1, 88, 1);
            }
            fb_text(CLAMP(head_sx, 1, 26), 65, "?", 1);
            fb_text_center(105, "WHOA!", 1);
        } else if (fx == OLED_FX_CAPS || ost.caps_on) {
            fb_text(CLAMP(head_sx, 1, 26), 64, "!", 1);
            fb_text_center(105, "HISS!", 1);
        } else if (ost.pet_dash || fx == OLED_FX_TAB) {
            /* Speed zoomie lines behind the running cat */
            int trail_wx = ost.pet_dir_left ? (px + 19) : (px - 5);
            for (int l = 0; l < 3; l++) {
                int sx = trail_wx - view_x0;
                if (sx >= 0 && sx + 3 < VIRT_W) {
                    fb_hline(sx, 81 + l * 3, 4, 1);
                }
            }
            fb_text_center(105, (fx == OLED_FX_TAB) ? "ZOOM!" : "DASH!", 1);
        } else {
            fb_text_center(105, "MEOW!", 1);
        }
    } else {
        /* Companion screen interacts with the traveling pet! */
        bool coming_here = is_left ? ost.pet_dir_left : !ost.pet_dir_left;
        if (coming_here) {
            /* Bobbing fish treat luring the cat across the split gap! */
            static const char *const fish[7] = {
                ".....###...",
                "...######.#",
                ".########.#",
                "##.#######.",
                ".########.#",
                "...######.#",
                ".....###...",
            };
            int fbob = (int)((ost.link_tick / 3U) % 3U) - 1;
            int fx = is_left ? 10 : 11;
            draw_sprite_world(fish, 7, 11, view_x0 + fx, 76 + fbob, !is_left, view_x0);
            fb_text_center(105, "FISH!", 1);
        } else {
            /* Tiny pawprints + direction chevrons pointing toward where the cat went */
            for (int p = 0; p < 3; p++) {
                int pwx = 5 + p * 8;
                fb_rect_fill(pwx, 87, 2, 2, 1);
                fb_px(pwx + 2, 85, 1);
            }
            fb_text_center(70, is_left ? ">>>" : "<<<", 1);
            fb_text_center(105, is_left ? "-> R" : "<- L", 1);
        }
    }
}

/* Integer 32-step sine wave lookup (-12..+12) shared by Aquarium, Wave & Storm */
static const int8_t oled_sin32[32] = {
    0,  2,  5,  7,  9, 10, 11, 12, 12, 12, 11, 10,  9,  7,  5,  2,
    0, -2, -5, -7, -9,-10,-11,-12,-12,-12,-11,-10, -9, -7, -5, -2,
};

/* ============================================================================
 * Page 9: Dual-Screen Split Aquarium (68px Connected Tank Spanning Left + Right)
 * ============================================================================ */
static void draw_page_fish(int64_t now_ms) {
    bool is_left = (IS_LEFT_HALF != 0);
    int view_x0 = is_left ? 0 : LINK_WORLD_RIGHT_X0;
    uint16_t tk = ost.link_tick;
    uint8_t kfx = oled_active_fx_locked(now_ms);

    /* 1. Continuous rippling water surface (choppy swells on CAPS / SPACE) */
    int wave_div = (ost.caps_on || kfx == OLED_FX_CAPS || kfx == OLED_FX_SPACE) ? 3 : 6;
    for (int sx = 0; sx < VIRT_W; sx++) {
        int wx = view_x0 + sx;
        int wy = 45 + (oled_sin32[(wx + (int)(tk * 2U)) & 31] / wave_div);
        fb_px(sx, wy, 1);
    }

    /* 2. Sandy tank floor (Y = 99..101) + swaying kelp fronds */
    fb_hline(0, 100, 32, 1);
    for (int x = 2; x < 31; x += 5) {
        fb_px(x, 101, 1);
    }
    int sway = ((tk / 4U) % 2U) ? 1 : -1;
    int kelp_x[2] = {is_left ? 5 : 9, is_left ? 24 : 26};
    int kelp_h[2] = {12, 9};
    for (int k = 0; k < 2; k++) {
        for (int h = 0; h < kelp_h[k]; h++) {
            int dx = (h > 3) ? ((h / 4) % 2 ? sway : 0) : 0;
            fb_px(kelp_x[k] + dx, 99 - h, 1);
            if ((h % 3) == 1) {
                fb_px(kelp_x[k] + dx + (k ? -1 : 1), 99 - h, 1);
            }
        }
    }

    /* 3. Rising bubbles from kelp beds (period 64 divides 1024 -> zero wrap jump) */
    for (int b = 0; b < 2; b++) {
        int by = 96 - (int)((tk * 2U + (uint16_t)(b * 32U + (is_left ? 0U : 16U))) & 63U);
        int bx = kelp_x[b] + (((by / 4) % 2) ? 1 : -1);
        if (by >= 47 && by <= 95) {
            if (b == 0) {
                fb_rect_outline(bx, by, 3, 3, 1);
            } else {
                fb_px(bx, by, 1);
                fb_px(bx + 1, by, 1);
            }
        }
    }

    /* 4. Small companion fish swimming opposite direction across both screens (period 128) */
    static const char *const mini_fish[5] = {
        "...###..",
        "#.#####.",
        "###.##.#",
        "#.#####.",
        "...###..",
    };
    int small_wx = 84 - (int)((tk * 2U) & 127U); /* sweeps Right -> Left seamlessly */
    int small_y = 53 + (oled_sin32[(tk * 2U) & 31] / 5);
    draw_sprite_world(mini_fish, 5, 8, small_wx, small_y, true, view_x0);

    /* 5. Big Tropical Fish (14x9, facing right by default) */
    static const char *const big_fish1[9] = {
        "......####....",
        "....########..",
        ".#..##########",
        "###.#######.##",
        "##############",
        "###.##########",
        ".#..#########.",
        "....########..",
        "......####....",
    };
    static const char *const big_fish2[9] = {
        "......####....",
        "....########..",
        "..#.##########",
        ".##.#######.##",
        "##############",
        ".##.##########",
        "..#.#########.",
        "....########..",
        "......####....",
    };
    int fx = ost.pet_world_x;
    int fy = 71 + (oled_sin32[(tk + 8U) & 31] / 3);
    if (kfx == OLED_FX_SPACE) {
        fy -= 8; /* Fish leaps up toward surface! */
    }
    const char *const *fspr = ((tk / 2U) % 2U) ? big_fish1 : big_fish2;
    draw_sprite_world(fspr, 9, 14, fx, fy, ost.pet_dir_left, view_x0);

    /* Extra special-key bubbles / 3-crumb feast across tank */
    if (kfx == OLED_FX_SPACE || kfx == OLED_FX_BSPC) {
        int bbase = (ost.pet_dir_left ? (fx - 2) : (fx + 14)) - view_x0;
        for (int b = 0; b < 3; b++) {
            int bx = bbase + ((b == 1) ? 2 : 0);
            int by = fy - 2 - b * 5 - (int)(tk & 3U);
            if (bx >= 1 && bx < VIRT_W - 3 && by >= 46 && by <= 95) {
                fb_rect_outline(bx, by, 3, 3, 1);
            }
        }
    }

    /* 6. Sinking food crumbs when typing feeds the tank (3-crumb FEAST on BOTH halves on ENTER!) */
    bool food_here = (kfx == OLED_FX_ENTER) ||
                     (ost.pet_dash &&
                      ((ost.eye_gaze == 1 && is_left) || (ost.eye_gaze == 2 && !is_left)));
    if (food_here) {
        int py = CLAMP(ost.food_y, 46, 95);
        int px = 14 + (oled_sin32[(py / 2) & 31] / 6);
        fb_rect_fill(px, py, 2, 2, 1);
        fb_px(px + 3, py - 2, 1);
        fb_px(px - 2, py + 2, 1);
        if (kfx == OLED_FX_ENTER) {
            fb_rect_fill(6, CLAMP(py + 6, 48, 94), 2, 2, 1);
            fb_rect_fill(23, CLAMP(py - 4, 48, 94), 2, 2, 1);
        }
    }

    bool big_visible = (fx + 14 > view_x0) && (fx < view_x0 + VIRT_W);
    if (kfx == OLED_FX_ENTER) {
        fb_text_center(105, "FEAST", 1);
    } else if (kfx == OLED_FX_SPACE) {
        fb_text_center(105, "BUBL!", 1);
    } else if (kfx == OLED_FX_TAB) {
        fb_text_center(105, "SWIM>", 1);
    } else if (kfx == OLED_FX_BSPC) {
        fb_text_center(105, "BLOOP", 1);
    } else if (food_here) {
        fb_text_center(105, "FEED!", 1);
    } else if (big_visible) {
        fb_text_center(105, "FISH!", 1);
    } else {
        fb_text_center(105, is_left ? "-> R" : "<- L", 1);
    }
}

/* ============================================================================
 * Page 10: Cross-Screen Starfighter Laser Duel (68px Deep-Space Arena)
 * ============================================================================ */
static void draw_page_duel(int64_t now_ms) {
    bool is_left = (IS_LEFT_HALF != 0);
    int view_x0 = is_left ? 0 : LINK_WORLD_RIGHT_X0;
    uint16_t tk = ost.link_tick;
    uint8_t fx = oled_active_fx_locked(now_ms);
    bool standby = oled_duel_is_standby_locked(now_ms) && (fx == OLED_FX_NONE);

    /* 1. Parallax scrolling space starfield (period 64 divides 1024) */
    for (int s = 0; s < 5; s++) {
        int swx = (int)((s * 13 + (int)(tk * (uint16_t)(1 + (s & 1)))) & 63) + 2;
        int sx = swx - view_x0;
        int sy = 44 + ((s * 13 + 5) % 52);
        if (sx >= 0 && sx < VIRT_W) {
            fb_px(sx, sy, 1);
        }
    }

    /* 2. Mirrored Pixel Starfighters (Left faces ->, Right faces <-) */
    static const char *const ship_spr[11] = {
        "##.........",
        ".###.......",
        "..#####....",
        "...#######.",
        ".##########",
        "####..#####",
        ".##########",
        "...#######.",
        "..#####....",
        ".###.......",
        "##.........",
    };
    int bob = oled_sin32[(tk * 2U) & 31] / 3;
    int dodge_y = (fx == OLED_FX_SPACE) ? -8 : 0; /* Evasive dodge climb on Space! */
    int ship_y = (is_left ? (67 + bob) : (67 - bob)) + dodge_y;
    int ship_x = is_left ? 2 : 19;
    draw_sprite_world(ship_spr, 11, 11, view_x0 + ship_x, ship_y, !is_left, view_x0);

    /* Flickering ion thruster flame behind ship (flares bright on Space / Enter) */
    if ((!standby && (tk % 2U) == 0U) || fx == OLED_FX_SPACE || fx == OLED_FX_ENTER) {
        int tx = is_left ? 0 : 30;
        fb_hline(tx, ship_y + 4, 2, 1);
        fb_hline(tx, ship_y + 6, 2, 1);
        if (fx == OLED_FX_SPACE) {
            fb_px(is_left ? 0 : 31, ship_y + 5, 1);
        }
    }

    /* 3. Cross-Screen Laser Bolt flying across physical gap */
    int bolt_y = 72;
    bool bolt_here = false;
    if (ost.pet_dash) {
        int bx0 = ost.pet_world_x;
        bool hyper = (ost.eye_mood == 4);
        for (int i = 0; i < 8; i++) {
            int sx = (bx0 + i) - view_x0;
            if (sx >= 0 && sx < VIRT_W) {
                bolt_here = true;
                if (hyper) {
                    fb_px(sx, bolt_y - 3, 1);
                    fb_px(sx, bolt_y - 2, 1);
                    fb_px(sx, bolt_y + 2, 1);
                    fb_px(sx, bolt_y + 3, 1);
                } else {
                    fb_px(sx, bolt_y, 1);
                    fb_px(sx, bolt_y + 1, 1);
                }
            }
        }
        /* Bright leading spark tip */
        int tip_wx = ost.pet_dir_left ? bx0 : (bx0 + 7);
        int tip_sx = tip_wx - view_x0;
        if (tip_sx >= 0 && tip_sx < VIRT_W) {
            fb_px(tip_sx, bolt_y - 1, 1);
            fb_px(tip_sx, bolt_y + 2, 1);
        }
    }

    /* 4. Deflector shield arc + impact starburst (instant shield block on BSPC / TAB!) */
    bool hit_here = (ost.duel_hit_ttl > 0) && (ost.duel_hit_right == !is_left);
    if (hit_here || fx == OLED_FX_BSPC || fx == OLED_FX_TAB) {
        int sh_x = is_left ? 14 : 17;
        fb_vline(sh_x, ship_y - 1, 13, 1);
        fb_px(sh_x + (is_left ? -1 : 1), ship_y - 2, 1);
        fb_px(sh_x + (is_left ? -1 : 1), ship_y + 12, 1);
        if (hit_here) {
            int sp = 5 - ost.duel_hit_ttl; /* expanding spark radius 1..4 */
            fb_px(sh_x + sp, bolt_y - sp, 1);
            fb_px(sh_x - sp, bolt_y - sp, 1);
            fb_px(sh_x + sp, bolt_y + sp, 1);
            fb_px(sh_x - sp, bolt_y + sp, 1);
            fb_px(sh_x + (is_left ? sp + 1 : -(sp + 1)), bolt_y, 1);
        }
    }

    /* Tiny floating border space debris near center gap (period 32 divides 1024) */
    int deb_y = 48 + (int)((tk + (is_left ? 0U : 16U)) & 31U);
    fb_rect_fill(is_left ? 27 : 3, deb_y, 2, 2, 1);

    if (fx == OLED_FX_SPACE) {
        fb_text_center(105, "DODGE", 1);
    } else if (fx == OLED_FX_BSPC) {
        fb_text_center(105, "BLOCK", 1);
    } else if (fx == OLED_FX_ENTER) {
        fb_text_center(105, "MEGA!", 1);
    } else if (hit_here || fx == OLED_FX_TAB) {
        fb_text_center(105, "SHLD!", 1);
    } else if (ost.eye_mood == 4 && ost.pet_dash) {
        fb_text_center(105, "HYPER", 1);
    } else if (bolt_here) {
        bool fired_here = (is_left && !ost.pet_dir_left) || (!is_left && ost.pet_dir_left);
        fb_text_center(105, fired_here ? "FIRE!" : "INCM!", 1);
    } else if (standby) {
        fb_text_center(105, "STBY", 1);
    } else {
        fb_text_center(105, "DUEL", 1);
    }
}

/* ============================================================================
 * Page 11: Dual-Screen ECG Heartbeat & Energy Pulse Wave (68px Scope)
 * ============================================================================ */
static int ecg_sample_offset(int d) {
    /* Authentic P-QRS-T cardiac waveform offset in pixels (negative = upward spike) */
    if (d == -9 || d == -8) return -2;
    if (d == -7) return -3;
    if (d == -6) return -1;
    if (d == -3) return 3;
    if (d == -2) return -6;
    if (d == -1) return -18;
    if (d == 0)  return -22;
    if (d == 1)  return -10;
    if (d == 2)  return 7;
    if (d == 3)  return 4;
    if (d == 6)  return -2;
    if (d == 7 || d == 8) return -4;
    if (d == 9)  return -2;
    return 0;
}

static void draw_page_wave(int64_t now_ms) {
    bool is_left = (IS_LEFT_HALF != 0);
    int view_x0 = is_left ? 0 : LINK_WORLD_RIGHT_X0;
    uint16_t tk = ost.link_tick;
    uint8_t fx = oled_active_fx_locked(now_ms);
    const int base_y = 74;

    bool active_wave = ost.pet_dash || (ost.eye_mood > 0) || (fx != OLED_FX_NONE);

    if (!active_wave) {
        /* 1. Calm Dual-Screen ECG Heartbeat sweeping continuously Left -> Right (period 128) */
        int ecg_wx = (int)((tk * 2U) & 127U) - 16;
        int prev_y = base_y;
        for (int sx = 0; sx < VIRT_W; sx++) {
            int wx = view_x0 + sx;
            int y = base_y + ecg_sample_offset(wx - ecg_wx);
            y = CLAMP(y, 48, 98);
            if (sx == 0) {
                fb_px(sx, y, 1);
            } else {
                int y0 = MIN(prev_y, y);
                int y1 = MAX(prev_y, y);
                fb_vline(sx, y0, y1 - y0 + 1, 1);
            }
            prev_y = y;
        }
        /* Subtle pulsing pixel heart at top when R-spike passes this screen */
        bool beat_here = (ecg_wx >= view_x0 - 4 && ecg_wx <= view_x0 + VIRT_W + 4);
        static const char *const heart_big[6] = {
            ".##.##.",
            "#######",
            "#######",
            ".#####.",
            "..###..",
            "...#...",
        };
        static const char *const heart_sm[5] = {
            ".#.#.",
            "#####",
            ".###.",
            "..#..",
            ".....",
        };
        if (beat_here) {
            draw_sprite_world(heart_big, 6, 7, view_x0 + 12, 44, false, view_x0);
        } else {
            draw_sprite_world(heart_sm, 5, 5, view_x0 + 13, 45, false, view_x0);
        }
        fb_text_center(105, beat_here ? "BEAT!" : "ECG", 1);
        return;
    }

    /* 2. Active Typing: Continuous Dual-Screen Harmonic Energy Wave + Traveling Shock Pulse */
    int amp = 4 + (int)ost.eye_mood * 3; /* 7..16 px carrier amplitude */
    int prev_y = base_y;
    for (int sx = 0; sx < VIRT_W; sx++) {
        int wx = view_x0 + sx;
        int s1 = oled_sin32[(wx / 2 + (int)(tk * 2U)) & 31];
        int s2 = oled_sin32[(wx - (int)(tk * 3U)) & 31];
        int dy = ((s1 * amp) + (s2 * (amp / 2))) / 18;

        /* Add traveling Gaussian wave packet from the hand that typed */
        if (ost.pet_dash) {
            int dist = wx - ost.pet_world_x;
            if (dist < 0) dist = -dist;
            if (dist < 12) {
                int boost = (12 - dist) * 14 / 12;
                dy += (s1 >= 0) ? -boost : boost;
            }
        }
        int y = CLAMP(base_y + dy, 48, 98);
        if (sx == 0) {
            fb_px(sx, y, 1);
        } else {
            int y0 = MIN(prev_y, y);
            int y1 = MAX(prev_y, y);
            fb_vline(sx, y0, y1 - y0 + 1, 1);
        }
        prev_y = y;

        /* Symmetrical mini spectrum ticks along top & bottom rails every 4px */
        if ((sx & 3) == 1) {
            int ady = (dy < 0) ? -dy : dy;
            int bar = MIN(5, (ady + 2) / 4);
            if (bar > 0) {
                fb_vline(sx, 43, bar, 1);
                fb_vline(sx, 102 - bar, bar, 1);
            }
        }
    }

    if (fx == OLED_FX_ENTER) {
        fb_text_center(105, "BOOM!", 1);
    } else if (fx == OLED_FX_SPACE) {
        fb_text_center(105, "BASS!", 1);
    } else if (fx == OLED_FX_TAB) {
        fb_text_center(105, "SWEEP", 1);
    } else if (fx == OLED_FX_BSPC) {
        fb_text_center(105, "ECHO!", 1);
    } else if (ost.eye_mood >= 4) {
        fb_text_center(105, "SURGE", 1);
    } else if (ost.pet_dash) {
        fb_text_center(105, ost.pet_dir_left ? "<---" : "--->", 1);
    } else {
        fb_text_center(105, "WAVE", 1);
    }
}

/* ============================================================================
 * Page 12: Dual-Screen Panoramic Weather Storm Horizon (WPM-Driven Sky)
 * ============================================================================ */
static void draw_page_storm(int64_t now_ms) {
    bool is_left = (IS_LEFT_HALF != 0);
    int view_x0 = is_left ? 0 : LINK_WORLD_RIGHT_X0;
    uint16_t tk = ost.link_tick;
    uint8_t fx = oled_active_fx_locked(now_ms);
    uint8_t tier = MIN(ost.eye_mood, 3U); /* 0=CLEAR, 1=BREEZ, 2=RAIN, 3=STORM */
    if (fx == OLED_FX_ENTER || fx == OLED_FX_CAPS) {
        tier = 3;
    } else if (fx == OLED_FX_BSPC) {
        tier = 0; /* Brief clearing starlight on Backspace */
    } else if ((fx == OLED_FX_SPACE || fx == OLED_FX_TAB) && tier == 0) {
        tier = 1;
    }

    /* 1. Ground horizon ridge (Y = 98..100) spanning both screens */
    fb_hline(0, 99, 32, 1);
    for (int sx = 0; sx < VIRT_W; sx++) {
        int wx = view_x0 + sx;
        int ridge = 98 - ((oled_sin32[(wx / 2) & 31] + 12) / 7);
        fb_px(sx, ridge, 1);
    }

    static const char *const big_cloud[7] = {
        "....######........",
        "..##########......",
        ".#############....",
        "################..",
        "#################.",
        ".################.",
        "..................",
    };

    if (tier == 0) {
        /* CLEAR: Crescent moon on Left, twinkling stars across both screens, slow lone cloud */
        if (is_left) {
            fb_circle(10, 53, 5, 1);
            fb_rect_fill(12, 47, 5, 12, 0);
        }
        static const uint8_t st_x[6] = {24, 28, 42, 50, 58, 63};
        static const uint8_t st_y[6] = {46, 58, 47, 54, 45, 60};
        for (int i = 0; i < 6; i++) {
            if ((((tk >> 2) + (uint16_t)i) & 3U) != 0U) {
                int sx = (int)st_x[i] - view_x0;
                if (sx >= 0 && sx < VIRT_W) {
                    fb_px(sx, st_y[i], 1);
                }
            }
        }
        int cw = (int)((tk >> 1) & 127U) - 24;
        draw_sprite_world(big_cloud, 6, 18, cw, 68, false, view_x0);
        fb_text_center(105, (fx == OLED_FX_BSPC) ? "CALM" : "CLEAR", 1);
        return;
    }

    if (tier == 1) {
        /* BREEZ: Two drifting cloud layers + wind streaks sweeping L->R across the gap */
        int c1 = (int)(tk & 127U) - 24;
        int c2 = (int)((tk + 64U) & 127U) - 24;
        draw_sprite_world(big_cloud, 6, 18, c1, 45, false, view_x0);
        draw_sprite_world(big_cloud, 6, 18, c2, 56, false, view_x0);
        int wind_cnt = (fx == OLED_FX_SPACE || fx == OLED_FX_TAB) ? 6 : 4;
        for (int w = 0; w < wind_cnt; w++) {
            int wwx = (int)((tk * 2U + (uint16_t)(w * 12U)) & 63U) - 4;
            int wy = 66 + w * 5;
            for (int k = 0; k < 7; k++) {
                int sx = (wwx + k) - view_x0;
                if (sx >= 0 && sx < VIRT_W) {
                    fb_px(sx, wy, 1);
                }
            }
        }
        fb_text_center(105, (fx == OLED_FX_SPACE) ? "GUST!"
                                                  : ((fx == OLED_FX_TAB) ? "WIND>" : "BREEZ"), 1);
        return;
    }

    /* Tier 2 (RAIN) & Tier 3 (STORM): Full overcast storm deck spanning both halves */
    bool flash_now = (tier >= 3) && (ost.pet_dash || ost.storm_flash_ttl > 0);
    bool bolt_on_this_half = flash_now && (ost.pet_dir_left == !is_left);

    /* Solid billowing overcast ceiling (Y = 42..53) */
    fb_rect_fill(0, 42, 32, 8, 1);
    for (int sx = 0; sx < VIRT_W; sx++) {
        int wx = view_x0 + sx;
        int puff = (oled_sin32[(wx * 2 + (int)tk) & 31] + 12) / 8; /* 0..3 */
        fb_vline(sx, 50, 1 + puff, 1);
    }

    /* Sheet-lightning cloud glow on the opposite half during strike */
    if (flash_now && !bolt_on_this_half) {
        fb_hline(2, 53, 28, 1);
        fb_hline(5, 55, 22, 1);
    }

    /* Continuous slanted rain streaks across 68px world (period 32 divides 1024) */
    int rain_cnt = (tier >= 3) ? 14 : 9;
    int slant = (tier >= 3) ? 2 : 1;
    for (int r = 0; r < rain_cnt; r++) {
        int phase32 = (int)((tk * 2U + (uint16_t)(r * 7U)) & 31U);
        int ry = 54 + (phase32 * 42) / 32;
        int rwx = (int)((r * 11U + (uint16_t)(ry / 2) * (uint16_t)slant) % 68U);
        int sx = rwx - view_x0;
        if (sx >= 0 && sx < VIRT_W) {
            fb_line(sx, ry, sx + slant, MIN(97, ry + 4), 1);
            if (ry >= 90) {
                /* Tiny raindrop splash V on ground */
                fb_px(sx, 97, 1);
                fb_px(sx + 2, 97, 1);
            }
        }
    }

    /* Jagged branching lightning bolt on target strike half */
    if (bolt_on_this_half) {
        int bx = CLAMP((int)ost.pet_world_x - view_x0, 6, 25);
        fb_line(bx, 53, bx - 4, 66, 1);
        fb_line(bx + 1, 53, bx - 3, 66, 1);
        fb_line(bx - 4, 66, bx + 3, 78, 1);
        fb_line(bx - 3, 66, bx + 4, 78, 1);
        fb_line(bx + 3, 78, bx - 2, 97, 1);
        /* Secondary fork branch */
        fb_line(bx - 2, 69, bx - 8, 80, 1);
        fb_text_center(105, "BOLT!", 1);
    } else if (flash_now) {
        fb_text_center(105, "FLASH", 1);
    } else {
        fb_text_center(105, (tier >= 3) ? "STORM" : "RAIN", 1);
    }
}

/* ============================================================================
 * Pure-Integer Q7 3D Graphics Helpers (64-step LUT + Clipped 32x62 Viewport)
 * ============================================================================ */
#define FB3_Y_MIN 42
#define FB3_Y_MAX 103
#define FB3_H     (FB3_Y_MAX - FB3_Y_MIN + 1) /* 62 rows */

static const int8_t oled_sin64[64] = {
     0,  12,  25,  37,  49,  60,  71,  81,  90,  98, 106, 112, 117, 122, 125, 126,
   127, 126, 125, 122, 117, 112, 106,  98,  90,  81,  71,  60,  49,  37,  25,  12,
     0, -12, -25, -37, -49, -60, -71, -81, -90, -98,-106,-112,-117,-122,-125,-126,
  -127,-126,-125,-122,-117,-112,-106, -98, -90, -81, -71, -60, -49, -37, -25, -12,
};

static inline int s64(int a) { return (int)oled_sin64[a & 63]; }
static inline int c64(int a) { return (int)oled_sin64[(a + 16) & 63]; }
static inline int round_q7(int v) { return (v >= 0) ? ((v + 64) / 128) : ((v - 64) / 128); }

static inline void fb3_px(int x, int y, uint8_t on) {
    if (x >= 0 && x < VIRT_W && y >= FB3_Y_MIN && y <= FB3_Y_MAX) {
        vfb[y][x] = on ? 1 : 0;
    }
}

static void fb3_hline(int x, int y, int w, uint8_t on) {
    if (y < FB3_Y_MIN || y > FB3_Y_MAX || w <= 0) {
        return;
    }
    int x0 = MAX(0, x);
    int x1 = MIN(VIRT_W - 1, x + w - 1);
    for (int i = x0; i <= x1; i++) {
        vfb[y][i] = on ? 1 : 0;
    }
}

static void fb3_vline(int x, int y, int h, uint8_t on) {
    if (x < 0 || x >= VIRT_W || h <= 0) {
        return;
    }
    int y0 = MAX(FB3_Y_MIN, y);
    int y1 = MIN(FB3_Y_MAX, y + h - 1);
    for (int i = y0; i <= y1; i++) {
        vfb[i][x] = on ? 1 : 0;
    }
}

static uint8_t fb3_outcode(int x, int y) {
    uint8_t c = 0;
    if (x < 0) {
        c |= 1U;
    } else if (x >= VIRT_W) {
        c |= 2U;
    }
    if (y < FB3_Y_MIN) {
        c |= 4U;
    } else if (y > FB3_Y_MAX) {
        c |= 8U;
    }
    return c;
}

/* Exact Cohen-Sutherland clipped Bresenham line strictly inside [0..31] x [42..103] */
static void fb3_line(int x0, int y0, int x1, int y1, uint8_t on) {
    uint8_t c0 = fb3_outcode(x0, y0);
    uint8_t c1 = fb3_outcode(x1, y1);
    for (int iter = 0; iter < 8; iter++) {
        if ((c0 | c1) == 0U) {
            break;
        }
        if ((c0 & c1) != 0U) {
            return;
        }
        uint8_t out = c0 ? c0 : c1;
        int nx = 0;
        int ny = 0;
        if ((out & 8U) && y1 != y0) {
            nx = x0 + (int)(((int32_t)(x1 - x0) * (FB3_Y_MAX - y0)) / (y1 - y0));
            ny = FB3_Y_MAX;
        } else if ((out & 4U) && y1 != y0) {
            nx = x0 + (int)(((int32_t)(x1 - x0) * (FB3_Y_MIN - y0)) / (y1 - y0));
            ny = FB3_Y_MIN;
        } else if ((out & 2U) && x1 != x0) {
            ny = y0 + (int)(((int32_t)(y1 - y0) * ((VIRT_W - 1) - x0)) / (x1 - x0));
            nx = VIRT_W - 1;
        } else if ((out & 1U) && x1 != x0) {
            ny = y0 + (int)(((int32_t)(y1 - y0) * (0 - x0)) / (x1 - x0));
            nx = 0;
        } else {
            return;
        }
        if (out == c0) {
            x0 = nx;
            y0 = ny;
            c0 = fb3_outcode(x0, y0);
        } else {
            x1 = nx;
            y1 = ny;
            c1 = fb3_outcode(x1, y1);
        }
    }
    if ((c0 | c1) != 0U) {
        return;
    }

    int dx = (x1 > x0) ? (x1 - x0) : (x0 - x1);
    int sx = (x0 < x1) ? 1 : -1;
    int dy = -((y1 > y0) ? (y1 - y0) : (y0 - y1));
    int sy = (y0 < y1) ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        fb3_px(x0, y0, on);
        if (x0 == x1 && y0 == y1) {
            break;
        }
        int e2 = 2 * err;
        if (e2 >= dy) {
            err += dy;
            x0 += sx;
        }
        if (e2 <= dx) {
            err += dx;
            y0 += sy;
        }
    }
}

static void fb3_circle(int cx, int cy, int r, uint8_t on) {
    if (r <= 0) {
        return;
    }
    int x = r;
    int y = 0;
    int err = 1 - x;
    while (x >= y) {
        fb3_px(cx + x, cy + y, on);
        fb3_px(cx + y, cy + x, on);
        fb3_px(cx - y, cy + x, on);
        fb3_px(cx - x, cy + y, on);
        fb3_px(cx - x, cy - y, on);
        fb3_px(cx - y, cy - x, on);
        fb3_px(cx + y, cy - x, on);
        fb3_px(cx + x, cy - y, on);
        y++;
        if (err < 0) {
            err += 2 * y + 1;
        } else {
            x--;
            err += 2 * (y - x + 1);
        }
    }
}

/* ============================================================================
 * Page 7 (Solo 3D 1): 3D DNA Double Helix (Depth-Cued Strands + Genetic Pulse)
 * ============================================================================ */
static void draw_page_helix(int64_t now_ms) {
    uint8_t fx = oled_active_fx_locked(now_ms);
    if (fx == OLED_FX_SPACE && ost.key_fx_start_ms != ost.last_handled_fx_ms) {
        ost.last_handled_fx_ms = ost.key_fx_start_ms;
        ost.helix_rev = !ost.helix_rev;
    }

    int ph = (int)((ost.solo3d_phase * 2U) & 63U);
    if (ost.helix_rev) {
        ph = (64 - ph) & 63;
    }
    if (fx == OLED_FX_BSPC) {
        ph = (ph - 8) & 63; /* Reverse recoil jolt */
    }
    int pulse_y = -1;
    if (fx == OLED_FX_ENTER) {
        int64_t age = CLAMP(now_ms - ost.key_fx_start_ms, 0LL, 850LL);
        pulse_y = 100 - (int)((age * 56LL) / 850LL);
    }
    bool tab_twist = (fx == OLED_FX_TAB);
    bool mut_mode = ost.caps_on || (fx == OLED_FX_CAPS);

    /* 1. Horizontal base-pair rungs with depth-cued solid vs dashed visibility */
    for (int idx = 0, y = 45; y <= 100; y += 5, idx++) {
        int step_y = tab_twist ? ((y - 45) * 2) : (((y - 45) * 3) / 2);
        int ang = (ph + step_y) & 63;
        int xa = 15 + (s64(ang) * 10) / 127;
        int za = c64(ang);
        int xb = 15 + (s64(ang + 32) * 10) / 127;
        int xl = MIN(xa, xb);
        int xr = MAX(xa, xb);
        bool front_rung = (za > -90 && za < 90);
        if (xr - xl >= 3) {
            for (int x = xl + 1; x < xr; x++) {
                if (front_rung || (((x + idx) & 1) == 0)) {
                    fb3_px(x, y, 1);
                }
            }
            if (pulse_y >= 0 && y >= pulse_y - 7 && y <= pulse_y + 7) {
                fb3_hline(xl + 1, y - 1, xr - xl - 1, 1);
            }
            if (mut_mode && ((idx + (int)(ost.frame & 1U)) & 1) == 0) {
                int mx = (xl + xr) / 2;
                fb3_px(mx, y - 1, 1);
                fb3_px(mx, y + 1, 1);
            }
        }
    }

    /* 2. Back strand thin 1px (z < 0), then Front strand bold 2px + 2x2 phosphate beads */
    for (int pass_front = 0; pass_front <= 1; pass_front++) {
        for (int strand = 0; strand < 2; strand++) {
            bool has_prev = false;
            int px = 0;
            int py = 0;
            for (int y = 44; y <= 101; y += 2) {
                int step_y = tab_twist ? ((y - 45) * 2) : (((y - 45) * 3) / 2);
                int ang = (ph + step_y + strand * 32) & 63;
                int ix = 15 + (s64(ang) * 10) / 127;
                bool is_front = (c64(ang) >= 0);
                if (is_front == (pass_front != 0)) {
                    if (has_prev && (ix - px >= -6) && (ix - px <= 6)) {
                        fb3_line(px, py, ix, y, 1);
                        if (pass_front) {
                            fb3_line(px + 1, py, ix + 1, y, 1);
                        }
                    }
                    if (pass_front && ((y & 3) == 0)) {
                        fb3_px(ix, y, 1);
                        fb3_px(ix + 1, y, 1);
                        fb3_px(ix, y + 1, 1);
                        fb3_px(ix + 1, y + 1, 1);
                    } else {
                        fb3_px(ix, y, 1);
                    }
                    px = ix;
                    py = y;
                    has_prev = true;
                } else {
                    has_prev = false;
                }
            }
        }
    }

    const char *lbl = "HELIX";
    if (mut_mode) {
        lbl = "MUTNT";
    } else if (fx == OLED_FX_ENTER) {
        lbl = "PULSE";
    } else if (fx == OLED_FX_SPACE) {
        lbl = "FLIP!";
    } else if (fx == OLED_FX_TAB) {
        lbl = "TWIST";
    } else if (fx == OLED_FX_BSPC) {
        lbl = "UNWND";
    } else if (ost.wpm_curr >= 60) {
        lbl = "FAST!";
    }
    fb_text_center(105, lbl, 1);
}

/* ============================================================================
 * Page 8 (Solo 3D 2): Rotating 3D Wireframe Polyhedra (CUBE / OCTA / TESS / PYRA)
 * ============================================================================ */
static void draw_page_cube(int64_t now_ms) {
    uint8_t fx = oled_active_fx_locked(now_ms);
    if (fx == OLED_FX_SPACE && ost.key_fx_start_ms != ost.last_handled_fx_ms) {
        ost.last_handled_fx_ms = ost.key_fx_start_ms;
        ost.cube_shape = (uint8_t)((ost.cube_shape + 1U) & 3U);
    }

    uint8_t shape = ost.cube_shape & 3U;
    if (ost.caps_on || fx == OLED_FX_CAPS) {
        shape = 2U; /* Nested 4D Tesseract on Caps Lock overdrive! */
    } else if (ost.last_key_ms == 0 || (now_ms - ost.last_key_ms) > 16000) {
        /* Gentle autonomous shape showcase every 12s while idle */
        shape = (uint8_t)((shape + (uint8_t)((now_ms / 12000LL) & 3U)) & 3U);
    }

    int ax = (int)(((ost.solo3d_phase * 2U) / 3U + 6U) & 63U);
    int ay = (int)((ost.solo3d_phase + 8U) & 63U);
    int az = (fx == OLED_FX_TAB) ? (int)((ost.solo3d_phase * 3U) & 63U) : 4;
    if (ost.caps_on || fx == OLED_FX_CAPS) {
        ax = (int)((ost.solo3d_phase + 12U) & 63U);
        ay = (int)((ost.solo3d_phase * 2U) & 63U);
    }

    int dist_q = (fx == OLED_FX_BSPC) ? 540 : 410; /* 3.2 * 128 normal; recoil back on BSPC */
    int scale = (shape == 1 || shape == 3) ? 30 : 28;
    if (fx == OLED_FX_ENTER) {
        scale = 35; /* 1.25x target lock zoom pulse! */
    }

    static const int16_t v_cube[8][3] = {
        {-128, -128, -128}, {-128, -128, 128}, {-128, 128, -128}, {-128, 128, 128},
        { 128, -128, -128}, { 128, -128, 128}, { 128, 128, -128}, { 128, 128, 128},
    };
    static const uint8_t e_cube[12][2] = {
        {0, 1}, {2, 3}, {4, 5}, {6, 7}, {0, 2}, {1, 3},
        {4, 6}, {5, 7}, {0, 4}, {1, 5}, {2, 6}, {3, 7},
    };
    static const int16_t v_octa[6][3] = {
        {154, 0, 0}, {-154, 0, 0}, {0, 166, 0}, {0, -166, 0}, {0, 0, 154}, {0, 0, -154},
    };
    static const uint8_t e_octa[12][2] = {
        {0, 2}, {0, 3}, {0, 4}, {0, 5}, {1, 2}, {1, 3},
        {1, 4}, {1, 5}, {2, 4}, {4, 3}, {3, 5}, {5, 2},
    };
    static const int16_t v_pyra[8][3] = {
        {0, -179, 0}, {0, 179, 0}, {147, 0, 0}, {74, 0, 127},
        {-74, 0, 127}, {-147, 0, 0}, {-74, 0, -127}, {74, 0, -127},
    };
    static const uint8_t e_pyra[18][2] = {
        {0, 2}, {0, 3}, {0, 4}, {0, 5}, {0, 6}, {0, 7},
        {1, 2}, {1, 3}, {1, 4}, {1, 5}, {1, 6}, {1, 7},
        {2, 3}, {3, 4}, {4, 5}, {5, 6}, {6, 7}, {7, 2},
    };

    int16_t verts[16][3];
    uint8_t edges[32][2];
    int v_cnt = 0;
    int e_cnt = 0;

    if (shape == 0U) {
        v_cnt = 8;
        e_cnt = 12;
        memcpy(verts, v_cube, sizeof(v_cube));
        memcpy(edges, e_cube, sizeof(e_cube));
    } else if (shape == 1U) {
        v_cnt = 6;
        e_cnt = 12;
        memcpy(verts, v_octa, sizeof(v_octa));
        memcpy(edges, e_octa, sizeof(e_octa));
    } else if (shape == 2U) {
        v_cnt = 16;
        e_cnt = 32;
        memcpy(verts, v_cube, sizeof(v_cube));
        for (int i = 0; i < 8; i++) {
            verts[8 + i][0] = (int16_t)((v_cube[i][0] * 62) / 128);
            verts[8 + i][1] = (int16_t)((v_cube[i][1] * 62) / 128);
            verts[8 + i][2] = (int16_t)((v_cube[i][2] * 62) / 128);
        }
        memcpy(edges, e_cube, sizeof(e_cube));
        for (int i = 0; i < 12; i++) {
            edges[12 + i][0] = (uint8_t)(e_cube[i][0] + 8U);
            edges[12 + i][1] = (uint8_t)(e_cube[i][1] + 8U);
        }
        for (int i = 0; i < 8; i++) {
            edges[24 + i][0] = (uint8_t)i;
            edges[24 + i][1] = (uint8_t)(i + 8);
        }
    } else {
        v_cnt = 8;
        e_cnt = 18;
        memcpy(verts, v_pyra, sizeof(v_pyra));
        memcpy(edges, e_pyra, sizeof(e_pyra));
    }

    int cy1 = c64(ay), sy1 = s64(ay);
    int cx1 = c64(ax), sx1 = s64(ax);
    int cz1 = c64(az), sz1 = s64(az);
    int px[16], py[16], pz[16];

    for (int i = 0; i < v_cnt; i++) {
        int vx = verts[i][0];
        int vy = verts[i][1];
        int vz = verts[i][2];
        int x1 = ((vx * cy1) + (vz * sy1)) >> 7;
        int z1 = ((-vx * sy1) + (vz * cy1)) >> 7;
        int y2 = ((vy * cx1) - (z1 * sx1)) >> 7;
        int z2 = ((vy * sx1) + (z1 * cx1)) >> 7;
        int x3 = ((x1 * cz1) - (y2 * sz1)) >> 7;
        int y3 = ((x1 * sz1) + (y2 * cz1)) >> 7;
        int den = MAX(120, dist_q + z2);
        px[i] = 16 + (x3 * scale) / den;
        py[i] = 72 + (y3 * scale) / den;
        pz[i] = z2;
    }

    for (int i = 0; i < e_cnt; i++) {
        uint8_t a = edges[i][0];
        uint8_t b = edges[i][1];
        fb3_line(px[a], py[a], px[b], py[b], 1);
    }
    for (int i = 0; i < v_cnt; i++) {
        if (pz[i] < 45) {
            fb3_px(px[i], py[i], 1);
            fb3_px(px[i] + 1, py[i], 1);
            fb3_px(px[i], py[i] + 1, 1);
            fb3_px(px[i] + 1, py[i] + 1, 1);
        }
    }

    /* Subtle HUD corner brackets (flash inward on ENTER target lock) */
    int pad = (fx == OLED_FX_ENTER && ((ost.frame & 1U) != 0U)) ? 2 : 1;
    fb3_hline(pad, 43 + pad, 3, 1);
    fb3_vline(pad, 43 + pad, 3, 1);
    fb3_hline(29 - pad, 43 + pad, 3, 1);
    fb3_vline(31 - pad, 43 + pad, 3, 1);
    fb3_hline(pad, 101 - pad, 3, 1);
    fb3_vline(pad, 99 - pad, 3, 1);
    fb3_hline(29 - pad, 101 - pad, 3, 1);
    fb3_vline(31 - pad, 99 - pad, 3, 1);

    static const char *const shape_lbl[4] = {"CUBE", "OCTA", "TESS", "PYRA"};
    const char *lbl = shape_lbl[shape];
    if (ost.caps_on || fx == OLED_FX_CAPS) {
        lbl = "HYPER";
    } else if (fx == OLED_FX_ENTER) {
        lbl = "LOCK!";
    } else if (fx == OLED_FX_TAB) {
        lbl = "SPIN>";
    } else if (fx == OLED_FX_BSPC) {
        lbl = "BACK!";
    }
    fb_text_center(105, lbl, 1);
}

/* ============================================================================
 * Page 9 (Solo 3D 3): 3D Synthwave Outrun Horizon Grid (1/z Rolling Floor)
 * ============================================================================ */
static void draw_page_grid(int64_t now_ms) {
    uint8_t fx = oled_active_fx_locked(now_ms);
    int hy = 66;
    if (fx == OLED_FX_SPACE) {
        int64_t age = CLAMP(now_ms - ost.key_fx_start_ms, 0LL, 650LL);
        int p = (int)((age * 100LL) / 650LL);
        hy += (6 * 4 * p * (100 - p)) / 10000; /* Smooth parabolic camera jump */
    } else if (fx == OLED_FX_BSPC) {
        hy = 63; /* Nose-dive brake dip */
    }

    int vp_amp = (fx == OLED_FX_TAB) ? 7 : 4;
    int vp_spd = (fx == OLED_FX_TAB) ? 2 : 1;
    int vp_x = 16 + (s64((int)((ost.solo3d_phase * (uint32_t)vp_spd) & 63U)) * vp_amp) / 127;

    /* 1. Sliced retro synthwave sun above horizon */
    static const uint8_t sun_dx[10] = {9, 9, 9, 8, 8, 7, 7, 6, 4, 0};
    int sun_cy = hy - 10;
    for (int y = sun_cy - 9; y < hy; y++) {
        int dy = y - sun_cy;
        int ady = (dy < 0) ? -dy : dy;
        if (ady <= 9) {
            if (y >= sun_cy + 2 && ((y - (sun_cy + 2)) % 3) == 0) {
                continue; /* Classic synthwave horizontal scanline cutouts */
            }
            int dx = sun_dx[ady];
            fb3_hline(16 - dx, y, dx * 2 + 1, 1);
        }
    }
    if (fx == OLED_FX_ENTER) {
        /* Radiant turbo sun corona rays */
        fb3_line(3, hy - 18, 7, hy - 14, 1);
        fb3_line(28, hy - 18, 24, hy - 14, 1);
        fb3_vline(16, hy - 23, 3, 1);
    }
    if (ost.caps_on || fx == OLED_FX_CAPS) {
        /* Overdrive cyber lightning flickering above mountains */
        int lx = ((ost.frame & 1U) != 0U) ? 6 : 25;
        fb3_line(lx, 43, lx - 2, 51, 1);
        fb3_line(lx - 2, 51, lx + 2, hy - 4, 1);
    }

    /* 2. Twin horizon mountain silhouettes */
    for (int x = 0; x < VIRT_W; x++) {
        int d1 = (x > 6) ? (x - 6) : (6 - x);
        int d2 = (x > 25) ? (x - 25) : (25 - x);
        int m1 = MAX(0, 4 - (d1 * 7) / 10);
        int m2 = MAX(0, 5 - (d2 * 6) / 10);
        int mh = m1 + m2;
        if (mh > 0) {
            fb3_vline(x, hy - mh, mh, 1);
        }
    }

    /* 3. Crisp horizon & perspective longitudinal grid rays */
    fb3_hline(0, hy, VIRT_W, 1);
    for (int k = -4; k <= 4; k++) {
        fb3_line(vp_x, hy, vp_x + k * 12, FB3_Y_MAX, 1);
    }

    /* 4. Non-linear 1/z rolling crossbars rushing toward viewer */
    uint32_t scroll_mul = (fx == OLED_FX_ENTER || ost.caps_on) ? 5U
                          : ((fx == OLED_FX_BSPC) ? 1U : 3U);
    int z_shift = (int)((ost.solo3d_phase * scroll_mul) & 15U);
    int floor_h = FB3_Y_MAX - hy;
    for (int i = 1; i <= 7; i++) {
        int z_q = i * 16 - z_shift; /* Q4 depth 1..112 */
        if (z_q < 4) {
            continue;
        }
        int den = (z_q * 65 + 560) / 100; /* z*0.65 + 0.35 in Q4 */
        int y = hy + (floor_h * 16) / MAX(4, den);
        if (y > hy && y <= FB3_Y_MAX) {
            fb3_hline(0, y, VIRT_W, 1);
        }
    }

    const char *lbl = "GRID";
    if (ost.caps_on || fx == OLED_FX_CAPS) {
        lbl = "OVER!";
    } else if (fx == OLED_FX_ENTER) {
        lbl = "TURBO";
    } else if (fx == OLED_FX_SPACE) {
        lbl = "JUMP!";
    } else if (fx == OLED_FX_TAB) {
        lbl = "DRIFT";
    } else if (fx == OLED_FX_BSPC) {
        lbl = "BRAKE";
    } else if (ost.wpm_curr >= 65) {
        lbl = "MACH!";
    }
    fb_text_center(105, lbl, 1);
}

/* ============================================================================
 * Page 10 (Solo 3D 4): 3D Z-Occluded Ringed Wireframe Planet (GLOBE)
 * ============================================================================ */
static void draw_page_globe(int64_t now_ms) {
    uint8_t fx = oled_active_fx_locked(now_ms);
    if (fx == OLED_FX_SPACE && ost.key_fx_start_ms != ost.last_handled_fx_ms) {
        ost.last_handled_fx_ms = ost.key_fx_start_ms;
        ost.globe_tilt_flip = !ost.globe_tilt_flip;
    }

    const int cx = 16;
    const int cy = 72;
    int r = (fx == OLED_FX_TAB) ? 12 : 10;
    int rot = (int)(ost.solo3d_phase & 63U);
    if (fx == OLED_FX_BSPC) {
        rot = (64 - rot) & 63;
    }

    int cx_t = c64(4), sx_t = s64(4); /* 22.5 deg X inclination */
    int tz_a = ost.globe_tilt_flip ? 3 : 61; /* +-17 deg Z ring tilt */
    int cz_t = c64(tz_a), sz_t = s64(tz_a);
    bool nova_rings = ost.caps_on || (fx == OLED_FX_CAPS);

    /* Pass 0: Back half of Saturn ring (occluded behind globe); Pass 1: Front half crossing over! */
    for (int pass_front = 0; pass_front <= 1; pass_front++) {
        int r_start = nova_rings ? 0 : 1;
        static const int ring_r[3] = {13, 15, 17};
        for (int ri = r_start; ri < 3; ri++) {
            int rr = ring_r[ri];
            for (int ang = 0; ang < 64; ang++) {
                int rx = rr * c64(ang); /* Q7 pixels */
                int rz = rr * s64(ang);
                int ry1 = (-rz * sx_t) >> 7;
                int rz1 = (rz * cx_t) >> 7;
                int rx2 = ((rx * cz_t) - (ry1 * sz_t)) >> 7;
                int ry2 = ((rx * sz_t) + (ry1 * cz_t)) >> 7;
                bool is_front = (rz1 < 0);
                if (is_front != (pass_front != 0)) {
                    continue;
                }
                int sx = cx + round_q7(rx2);
                int sy = cy + round_q7(ry2);
                if (!pass_front) {
                    int dx = sx - cx;
                    int dy = sy - cy;
                    if (dx * dx + dy * dy <= (r + 1) * (r + 1)) {
                        continue; /* Cleanly hidden behind planet body */
                    }
                }
                fb3_px(sx, sy, 1);
            }
        }

        if (!pass_front) {
            /* Planet silhouette + dark interior occlusion */
            int inner_lim = (r - 1) * (r - 1) + r;
            int outer_lim = r * r + r;
            for (int dy = -(r + 1); dy <= (r + 1); dy++) {
                for (int dx = -(r + 1); dx <= (r + 1); dx++) {
                    int d2 = dx * dx + dy * dy;
                    if (d2 <= inner_lim) {
                        fb3_px(cx + dx, cy + dy, 0);
                    } else if (d2 <= outer_lim) {
                        fb3_px(cx + dx, cy + dy, 1);
                    }
                }
            }
            /* Front-hemisphere latitude circles (-40, 0, +40 deg) */
            static const int8_t lat_steps[3] = {-7, 0, 7};
            for (int li = 0; li < 3; li++) {
                int rlat = r * c64(lat_steps[li]); /* Q7 */
                int ylat = r * s64(lat_steps[li]);
                for (int lon = 0; lon < 64; lon += 2) {
                    int x3 = (rlat * c64(lon)) >> 7;
                    int z3 = (rlat * s64(lon)) >> 7;
                    int y_t = ((ylat * cx_t) - (z3 * sx_t)) >> 7;
                    int z_t = ((ylat * sx_t) + (z3 * cx_t)) >> 7;
                    if (z_t <= 64) {
                        fb3_px(cx + round_q7(x3), cy + round_q7(y_t), 1);
                    }
                }
            }
            /* 4 rotating front-hemisphere meridian arcs (backface culled!) */
            for (int m = 0; m < 4; m++) {
                int lon = (rot + m * 16) & 63;
                int cl_lon = c64(lon), sl_lon = s64(lon);
                for (int lat = -16; lat <= 16; lat += 2) {
                    int rcl = r * c64(lat);
                    int x3 = (rcl * cl_lon) >> 7;
                    int y3 = r * s64(lat);
                    int z3 = (rcl * sl_lon) >> 7;
                    int y_t = ((y3 * cx_t) - (z3 * sx_t)) >> 7;
                    int z_t = ((y3 * sx_t) + (z3 * cx_t)) >> 7;
                    if (z_t <= 40) {
                        fb3_px(cx + round_q7(x3), cy + round_q7(y_t), 1);
                    }
                }
            }
        }
    }

    if (fx == OLED_FX_ENTER) {
        int64_t age = CLAMP(now_ms - ost.key_fx_start_ms, 0LL, 850LL);
        int sr = 4 + (int)((age * 16LL) / 850LL);
        fb3_circle(cx, cy, sr, 1);
    }

    /* Subtle starfield backdrop */
    fb3_px(3, 46, 1);
    fb3_px(27, 48, 1);
    fb3_px(5, 96, 1);
    fb3_px(28, 94, 1);

    const char *lbl = "GLOBE";
    if (nova_rings) {
        lbl = "NOVA!";
    } else if (fx == OLED_FX_ENTER) {
        lbl = "SCAN!";
    } else if (fx == OLED_FX_SPACE) {
        lbl = "TILT!";
    } else if (fx == OLED_FX_TAB) {
        lbl = "ORBIT";
    } else if (fx == OLED_FX_BSPC) {
        lbl = "REVRS";
    }
    fb_text_center(105, lbl, 1);
}

/* ============================================================================
 * Page 17 (Linked 3D 1): Endless Borderless Low-Altitude Terrain Contour Flyover (TOPO)
 *   - ZERO map borders: 64x34 mask with 1px guards on all 4 edges (top/bottom/left/right)
 *   - Endless 64-periodic alpine heightfield scrolling forward under low-altitude aircraft
 *   - Stacked bottom-to-top solid Painter occlusion + cockpit bank/yaw parallax + TFR scan!
 * ============================================================================ */
static uint64_t topo_masks[FB3_H + 2];

static int topo_endless_height(int gx, int wz, int amp_scale) {
    int x2 = (gx * 3) >> 1;
    int z2 = (wz * 3) >> 1;
    int p1 = (s64(x2 + z2) + c64(x2 - z2 + 16)) >> 1;
    int peak1 = ((p1 + 127) * (p1 + 127)) >> 9; /* 0..126 sharp conical alpine summits */

    int p2 = (s64((gx << 1) - z2 + 25) + c64(x2 + (wz << 1) + 9)) >> 1;
    int peak2 = ((p2 + 127) * (p2 + 127)) >> 10; /* 0..63 secondary foothills & saddles */

    int bend = (s64(gx + wz + 37) + 127) >> 4; /* 0..15 organic GIS contour bends */
    return ((peak1 + peak2 + bend) * amp_scale) / 100;
}

static void draw_page_mesh(int64_t now_ms) {
    bool is_left = (IS_LEFT_HALF != 0);
    int view_x0 = is_left ? 0 : LINK_WORLD_RIGHT_X0;
    uint16_t tk = ost.link_tick;
    uint8_t fx = oled_active_fx_locked(now_ms);
    uint8_t tier = MIN(ost.eye_mood, 4U);
    bool caps = ost.caps_on || (fx == OLED_FX_CAPS);
    bool climb = (fx == OLED_FX_BSPC);
    bool scan_ping = (fx == OLED_FX_SPACE);
    bool lock_fx = (fx == OLED_FX_ENTER);
    bool bank_tab = (fx == OLED_FX_TAB);

    int64_t fx_dur = oled_fx_duration_ms(fx);
    int fx_pct = 0;
    if (fx_dur > 0) {
        int64_t age = CLAMP(now_ms - ost.key_fx_start_ms, 0LL, fx_dur);
        fx_pct = (int)((age * 100LL) / fx_dur);
    }

    /* Continuous forward flight over endless 64-periodic mountains (exact 256-tick ring) */
    int fly_z = (int)(tk & 255U);

    /* Subtle cockpit micro-motion (heading yaw + wing bank roll) + damped L/R typing bank */
    int bank_a;
    int yaw_a;
    if (bank_tab) {
        int s = s64((fx_pct * 64) / 100);
        bank_a = (s * 5) / 127;
        yaw_a = (s * 4) / 127;
    } else {
        int amb_yaw = (s64((int)((tk >> 2) & 63U)) * 2) / 127;
        int amb_bank = (c64((int)((tk >> 2) & 63U)) * 2) / 127;
        yaw_a = amb_yaw + (ost.trench_roll_q / 3);
        bank_a = amb_bank + (ost.trench_roll_q / 2);
    }
    int cy_y = c64(yaw_a);
    int sy_y = s64(yaw_a);
    int pitch_q = climb ? 88 : (64 + (s64((int)((tk >> 1) & 63U)) * 6) / 127);
    const int base_cy = 74;

    /* Terrain-Following Radar (TFR) forward scan beam sweeping bottom -> horizon */
    int scan_y;
    if (scan_ping) {
        scan_y = 102 - (fx_pct * 58) / 100;
    } else {
        int sp = (int)(tk & 31U);
        scan_y = (sp < 24) ? (102 - (sp * 60) / 24) : -10;
    }

    int amp_scale = climb ? 74 : (100 + (int)tier * 7 + (caps ? 16 : 0) + (lock_fx ? 16 : 0));
    static const uint8_t thr_norm[5] = {52, 84, 116, 148, 178};
    static const uint8_t thr_caps[6] = {48, 76, 104, 132, 160, 186};
    const uint8_t *thr_arr = caps ? thr_caps : thr_norm;
    int n_lvls = caps ? 6 : 5;
    int lift_step = caps ? 300 : 345;

    /* Stacked bottom-to-top 3D contour slices with 4-edge guard mask (zero fake frame borders!) */
    for (int k = 0; k < n_lvls; k++) {
        int thr = (int)thr_arr[k];
        int elev_e = k * lift_step;
        memset(topo_masks, 0, sizeof(topo_masks));

        for (int rg = 0; rg < FB3_H + 2; rg++) {
            int sy_row = (FB3_Y_MIN - 1) + rg;
            uint64_t row_m = 0ULL;

            for (int bi = 0; bi < 34; bi++) {
                int wx = view_x0 + (bi - 1);
                int dx_c = wx - 34;
                int dy = (sy_row - base_cy) - ((dx_c * bank_a * 12) >> 8);
                int den = pitch_q + dy;
                if (den < 20) {
                    continue;
                }
                int rz = (96 * dy + elev_e) / den;
                if (rz < -46 || rz > 42) {
                    continue;
                }
                int dep = 96 - rz;
                int rx = (dx_c * dep * 3) >> 8;
                int gx = (rx * cy_y + rz * sy_y) >> 7;
                int wz = ((-rx * sy_y + rz * cy_y) >> 7) - fly_z;
                if (topo_endless_height(gx, wz, amp_scale) >= thr) {
                    row_m |= (1ULL << bi);
                }
            }
            topo_masks[rg] = row_m;
        }

        for (int r = 0; r < FB3_H; r++) {
            int rg = r + 1;
            uint64_t m = topo_masks[rg];
            if (m == 0ULL) {
                continue;
            }
            int sy_row = FB3_Y_MIN + r;
            uint64_t interior = m & (m >> 1) & (m << 1) & topo_masks[rg - 1] & topo_masks[rg + 1];
            uint64_t edge = m & ~interior;
            int ds_y = sy_row - scan_y;
            if (ds_y < 0) {
                ds_y = -ds_y;
            }
            bool in_scan = (scan_y >= FB3_Y_MIN && ds_y <= (scan_ping ? 3 : 1));
            for (int sx = 0; sx < VIRT_W; sx++) {
                uint64_t bit = 1ULL << (sx + 1);
                if ((edge & bit) != 0ULL) {
                    vfb[sy_row][sx] = 1;
                    if (in_scan) {
                        fb3_px(sx, sy_row - 1, 1);
                    }
                } else if ((m & bit) != 0ULL) {
                    if (in_scan && sy_row == scan_y && (((sx + k) & 1) == 0)) {
                        vfb[sy_row][sx] = 1;
                    } else {
                        vfb[sy_row][sx] = 0;
                    }
                }
            }
        }
    }

    /* Crisp dashed TFR radar sweep beam across valleys */
    if (scan_y >= FB3_Y_MIN + 2 && scan_y <= FB3_Y_MAX - 1) {
        int step_s = scan_ping ? 2 : 4;
        for (int sx = 0; sx < VIRT_W; sx += step_s) {
            fb3_px(sx, scan_y, 1);
        }
    }

    /* Subtle outer cockpit attitude ticks (2px at outermost edges) */
    int hx_l = is_left ? 0 : 30;
    int hy_tick = CLAMP(72 + ((is_left ? -32 : 32) * bank_a) / 24, FB3_Y_MIN + 4, FB3_Y_MAX - 4);
    fb3_px(hx_l, hy_tick, 1);
    fb3_px(hx_l + 1, hy_tick, 1);
    if (lock_fx) {
        if (is_left) {
            fb3_hline(24, 56, 4, 1);
            fb3_vline(24, 56, 4, 1);
            fb3_hline(24, 72, 4, 1);
            fb3_vline(24, 69, 4, 1);
        } else {
            fb3_hline(4, 56, 4, 1);
            fb3_vline(7, 56, 4, 1);
            fb3_hline(4, 72, 4, 1);
            fb3_vline(7, 69, 4, 1);
        }
    }

    const char *lbl = "TOPO";
    if (caps) {
        lbl = "TERRN";
    } else if (lock_fx) {
        lbl = "LOCK!";
    } else if (scan_ping) {
        lbl = "PING!";
    } else if (bank_tab) {
        lbl = "ROLL!";
    } else if (climb) {
        lbl = "CLIMB";
    } else if (ost.trench_roll_q <= -4) {
        lbl = "<- L";
    } else if (ost.trench_roll_q >= 4) {
        lbl = "R ->";
    }
    fb_text_center(105, lbl, 1);
}

/* ============================================================================
 * Page 18 (Linked 3D 2): Dual-Screen Rolling 3D Flight Corridor (TRNCH)
 * ============================================================================ */
static void draw_page_trench(int64_t now_ms) {
    bool is_left = (IS_LEFT_HALF != 0);
    int view_x0 = is_left ? 0 : LINK_WORLD_RIGHT_X0;
    uint16_t tk = ost.link_tick;
    uint8_t fx = oled_active_fx_locked(now_ms);
    uint8_t tier = MIN(ost.eye_mood, 4U);
    bool alert = ost.caps_on || (fx == OLED_FX_CAPS);

    /* Vanishing point sits dead center in the split gap (wx = 34, cy = 72) */
    int cx = 34 - view_x0;
    int cy = 72;

    int roll_a = ost.trench_roll_q;
    if (fx == OLED_FX_BSPC) {
        roll_a = 0; /* Instant horizon level stabilizer */
    } else if (fx == OLED_FX_TAB) {
        int64_t age = CLAMP(now_ms - ost.key_fx_start_ms, 0LL, 700LL);
        roll_a = (int)((age * 64LL) / 700LL) & 63; /* Synchronized 360-deg barrel roll! */
    } else if (ost.eye_gaze == 0U && roll_a == 0) {
        /* Gentle ambient phase-locked wing sway when idle (period 128 divides 256) */
        roll_a = (s64((int)((tk >> 1) & 63U)) * 3) / 127;
    }

    int cr = c64(roll_a);
    int sr = s64(roll_a);

    /* 1. Four perspective corner corridor guide rails */
    static const int8_t signs[4][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
    for (int i = 0; i < 4; i++) {
        int dx1 = signs[i][0] * 5, dy1 = signs[i][1] * 4;
        int dx2 = signs[i][0] * 42, dy2 = signs[i][1] * 34;
        int x1 = cx + ((dx1 * cr - dy1 * sr) >> 7);
        int y1 = cy + ((dx1 * sr + dy1 * cr) >> 7);
        int x2 = cx + ((dx2 * cr - dy2 * sr) >> 7);
        int y2 = cy + ((dx2 * sr + dy2 * cr) >> 7);
        fb3_line(x1, y1, x2, y2, 1);
        if (alert) {
            fb3_line(x1, y1 + 1, x2, y2 + 1, 1);
        }
    }

    /* 2. Perspective rectangular frames rushing outward from vanishing point */
    int z_off = (int)((tk * 2U) & 15U); /* Period 8 ticks (exact divisor of 256) */
    int frames = (tier >= 2 || fx == OLED_FX_SPACE) ? 6 : 5;
    for (int k = 0; k < frames; k++) {
        int z_q = (k + 1) * 16 - z_off; /* Q4 depth */
        if (z_q < 4) {
            continue;
        }
        int den = (z_q * 72 + 288) / 100; /* z*0.72 + 0.18 in Q4 */
        int hw = (36 * 16) / MAX(4, den);
        int hh = (29 * 16) / MAX(4, den);
        int px[4], py[4];
        for (int i = 0; i < 4; i++) {
            int dx = signs[i][0] * hw;
            int dy = signs[i][1] * hh;
            px[i] = cx + ((dx * cr - dy * sr) >> 7);
            py[i] = cy + ((dx * sr + dy * cr) >> 7);
        }
        for (int i = 0; i < 4; i++) {
            int j = (i + 1) & 3;
            fb3_line(px[i], py[i], px[j], py[j], 1);
            if (alert && k == 0) {
                fb3_line(px[i], py[i] + 1, px[j], py[j] + 1, 1);
            }
        }
    }

    /* 3. High-WPM / SPACE afterburner speed streaks along outer corridor walls */
    if (tier >= 2 || fx == OLED_FX_SPACE) {
        int s_phase = (int)((tk * 4U) & 31U);
        int r0 = 8 + (s_phase / 2);
        int r1 = r0 + 8;
        int sx_dir = is_left ? -1 : 1;
        for (int s = -1; s <= 1; s += 2) {
            int x1 = cx + ((sx_dir * r0 * cr - s * (r0 / 2) * sr) >> 7);
            int y1 = cy + ((sx_dir * r0 * sr + s * (r0 / 2) * cr) >> 7);
            int x2 = cx + ((sx_dir * r1 * cr - s * (r1 / 2) * sr) >> 7);
            int y2 = cy + ((sx_dir * r1 * sr + s * (r1 / 2) * cr) >> 7);
            fb3_line(x1, y1, x2, y2, 1);
        }
    }

    /* 4. ENTER twin converging laser beams firing into center vanishing point! */
    if (fx == OLED_FX_ENTER) {
        if (is_left) {
            fb3_line(2, 100, cx - 2, cy + 1, 1);
            fb3_line(3, 100, cx - 2, cy, 1);
            fb3_px(30, cy - 2, 1);
            fb3_px(31, cy + 2, 1);
        } else {
            fb3_line(29, 100, cx + 2, cy + 1, 1);
            fb3_line(28, 100, cx + 2, cy, 1);
            fb3_px(1, cy - 2, 1);
            fb3_px(0, cy + 2, 1);
        }
    } else if (fx == OLED_FX_BSPC) {
        fb3_circle(cx, cy, 10, 1);
    }

    const char *lbl = "TRNCH";
    if (alert) {
        lbl = "ALERT";
    } else if (fx == OLED_FX_ENTER) {
        lbl = "FIRE!";
    } else if (fx == OLED_FX_TAB) {
        lbl = "ROLL!";
    } else if (fx == OLED_FX_SPACE) {
        lbl = "BOOST";
    } else if (fx == OLED_FX_BSPC) {
        lbl = "LEVEL";
    } else if (ost.trench_roll_q <= -4) {
        lbl = "<- L";
    } else if (ost.trench_roll_q >= 4) {
        lbl = "R ->";
    }
    fb_text_center(105, lbl, 1);
}

/* ============================================================================
 * Page 19 (Linked 3D 3): Dual-Screen Z-Buffered Bayer-Dithered Torus (DONUT)
 *   - Pure Q7 integer math (~0.35ms/frame on nRF52840) + 4x4 Bayer ordered dithering
 *   - Strictly 256-periodic angles from link_tick -> zero center-seam shear!
 * ============================================================================ */
static uint8_t donut_z[FB3_H][VIRT_W];
static int8_t donut_l[FB3_H][VIRT_W];

static void draw_page_donut(int64_t now_ms) {
    static const uint8_t bayer4[4][4] = {
        { 0,  8,  2, 10},
        {12,  4, 14,  6},
        { 3, 11,  1,  9},
        {15,  7, 13,  5},
    };
    bool is_left = (IS_LEFT_HALF != 0);
    int view_x0 = is_left ? 0 : LINK_WORLD_RIGHT_X0;
    uint16_t tk = ost.link_tick;
    uint8_t fx = oled_active_fx_locked(now_ms);
    uint8_t tier = MIN(ost.eye_mood, 4U);
    bool hyper = ost.caps_on || (fx == OLED_FX_CAPS);
    bool wire = (fx == OLED_FX_BSPC);
    bool light_alt = ost.pet_dash; /* Toggled cleanly across both halves by SPACE */

    memset(donut_z, 0, sizeof(donut_z));
    memset(donut_l, 0, sizeof(donut_l));

    int dir = ost.pet_dir_left ? -1 : 1;
    int spd = hyper ? 2 : 1;
    int ang_a = (8 + dir * (int)(tk * (uint16_t)spd)) & 63;
    int ang_b = (4 + dir * (int)((tk >> 1) * (uint16_t)spd)) & 63;
    if (fx == OLED_FX_TAB) {
        ang_a = (ang_a + 16) & 63; /* 90-deg axis flip */
    }

    int cA = c64(ang_a), sA = s64(ang_a);
    int cB = c64(ang_b), sB = s64(ang_b);
    int sA_sB = (sA * sB) >> 7;
    int sA_cB = (sA * cB) >> 7;
    int cA_sB = (cA * sB) >> 7;
    int cA_cB = (cA * cB) >> 7;

    /* R1 = 128 (1.0), R2 = 262 (2.05), K2 = 691 (5.4) in Q7 */
    const int k2_q = 691;
    int k1_x = (fx == OLED_FX_ENTER) ? 62 : (56 + (int)(tier / 2U));
    int k1_y = (fx == OLED_FX_ENTER) ? 53 : (48 + (int)(tier / 2U));

    for (int ti = 0; ti < 64; ti += 2) {
        int ct = c64(ti), st = s64(ti);
        int cx_c = 262 + ct;
        int cy_c = st;
        int tx2 = (cy_c * cA_sB) >> 7;
        int ty2 = (cy_c * cA_cB) >> 7;
        int tz2 = k2_q + ((cy_c * sA) >> 7);
        int cx_cA = (cx_c * cA) >> 7;
        int cA_st = (cA * st) >> 7;
        int sA_st = (sA * st) >> 7;

        for (int pi = 0; pi < 64; pi++) {
            int cp = c64(pi), sp = s64(pi);
            int mx = ((cB * cp) + (sA_sB * sp)) >> 7;
            int my = ((sB * cp) - (sA_cB * sp)) >> 7;
            int x = ((cx_c * mx) >> 7) - tx2;
            int y = ((cx_c * my) >> 7) + ty2;
            int z = tz2 + ((cx_cA * sp) >> 7);
            if (z < 180) {
                continue;
            }
            int wx = 34 + (x * k1_x) / z;
            int sx = wx - view_x0;
            if (sx < 0 || sx >= VIRT_W) {
                continue;
            }
            int sy = 72 - (y * k1_y) / z;
            if (sy < FB3_Y_MIN || sy > FB3_Y_MAX) {
                continue;
            }
            uint8_t iz = (uint8_t)MIN(255, 32768 / z);
            int ry = sy - FB3_Y_MIN;
            if (iz > donut_z[ry][sx]) {
                int ct_sp = (ct * sp) >> 7;
                int t1 = (((cp * ct) >> 7) * sB) >> 7;
                int t2 = (cA * ct_sp) >> 7;
                int t3 = (cB * (cA_st - ((sA * ct_sp) >> 7))) >> 7;
                int lum = light_alt ? (-t1 - t2 - sA_st - t3) : (t1 - t2 - sA_st + t3);
                donut_z[ry][sx] = iz;
                donut_l[ry][sx] = (int8_t)CLAMP(lum, -127, 127);
            }
        }
    }

    int shine_boost = (fx == OLED_FX_ENTER || hyper) ? 34 : ((int)tier * 5);
    for (int ry = 0; ry < FB3_H; ry++) {
        int sy = FB3_Y_MIN + ry;
        for (int sx = 0; sx < VIRT_W; sx++) {
            if (donut_z[ry][sx] == 0U) {
                continue;
            }
            if (wire) {
                /* Hollow 3D silhouette contour on Backspace */
                bool edge = (ry == 0 || ry == FB3_H - 1 || sx == 0 || sx == VIRT_W - 1 ||
                             donut_z[ry - 1][sx] == 0U || donut_z[ry + 1][sx] == 0U ||
                             donut_z[ry][sx - 1] == 0U || donut_z[ry][sx + 1] == 0U);
                if (edge) {
                    vfb[sy][sx] = 1;
                }
            } else {
                int val = (((int)donut_l[ry][sx] + 70 + shine_boost) * 22) / 256;
                if (val > (int)bayer4[sy & 3][sx & 3]) {
                    vfb[sy][sx] = 1;
                }
            }
        }
    }

    const char *lbl = "DONUT";
    if (hyper) {
        lbl = "HYPER";
    } else if (fx == OLED_FX_ENTER) {
        lbl = "SHINE";
    } else if (fx == OLED_FX_SPACE) {
        lbl = "LIGHT";
    } else if (fx == OLED_FX_TAB) {
        lbl = "FLIP!";
    } else if (wire) {
        lbl = "WIRE!";
    }
    fb_text_center(105, lbl, 1);
}

/* ============================================================================
 * Page 20 (Linked 3D 4): Low-Angle Rear-Chase USS Enterprise Flying Into Deep Space (WARP)
 *   - 20-degree rear-chase perspective (foreshortened wide thin saucer, V-swept pylons,
 *     twin high-mounted rear warp nacelles with glowing engine cores + round shuttlebay)
 *   - Shared 3D deep-space vanishing point ahead of Enterprise's nose: far stars & ringed
 *     planet ahead -> rear-chase Enterprise banking with perspective outward-fanning
 *     nacelle exhaust -> near foreground radial warp streaks zipping past the camera!
 *   - Slow whole-ship cruise on Left (14s) -> banked glide across gap (2s) -> Right (14s)
 * ============================================================================ */
static void warp_draw_chase_stars(int view_x0, int vp_wx, int vp_y, uint16_t tk, bool is_fg,
                                  int n_stars, int trail_z, bool jump_burst, bool caps, bool drop,
                                  bool jump_charge) {
    int off = is_fg ? 45 : 0;
    for (int i = 0; i < n_stars; i++) {
        int idx = off + i;
        int ang = (idx * 23 + 5) & 63;
        int rad0 = is_fg ? (20 + ((idx * 17 + 7) % 24)) : (7 + ((idx * 19 + 11) % 24));
        int h1 = (c64(ang) * rad0) >> 7;
        int h2 = (s64(ang) * rad0) >> 7;
        int z = is_fg ? (6 + (((idx * 11 + 3 + 512) - (int)(tk * 2U)) & 31))
                      : (10 + (((idx * 13 + 7 + 512) - (int)(tk * 2U)) & 63));
        int z_prev = jump_charge ? MAX(6, z - 5) : MIN(82, z + trail_z);

        int x1 = vp_wx + (h1 * 58) / z;
        int y1 = vp_y + (h2 * 52) / z;
        int sx1 = x1 - view_x0;
        if (drop) {
            fb3_px(sx1, y1, 1);
            if (is_fg && z < 16) {
                fb3_px(sx1 + 1, y1, 1);
            }
            continue;
        }
        int x0 = vp_wx + (h1 * 58) / z_prev;
        int y0 = vp_y + (h2 * 52) / z_prev;
        int sx0 = x0 - view_x0;
        if ((sx1 >= -14 && sx1 < VIRT_W + 14) || (sx0 >= -14 && sx0 < VIRT_W + 14)) {
            fb3_line(sx0, y0, sx1, y1, 1);
            if (is_fg && (jump_burst || caps || z < 15)) {
                int ah1 = (h1 < 0) ? -h1 : h1;
                int ah2 = (h2 < 0) ? -h2 : h2;
                if (ah1 >= ah2) {
                    fb3_line(sx0, y0 + 1, sx1, y1 + 1, 1);
                } else {
                    fb3_line(sx0 + 1, y0, sx1 + 1, y1, 1);
                }
            }
        }
    }
}

static void draw_page_warp(int64_t now_ms) {
    /* 25x15 Low-Angle (~20 deg) Rear-Chase USS Enterprise (NCC-1701) flying into deep space */
    static const char *const ent_chase[15] = {
        ".........ooooooo.........",
        "......ooo#######ooo......",
        "....oo###ooooooo###oo....",
        ".oooo###############oooo.",
        "o###oo###ooooooo###oo###o",
        "o###o.ooo#######ooo.o###o",
        "o#o#o...oo#####oo...o#o#o",
        "o###o....o#####o....o###o",
        ".o###ooo.o#ooo#o.ooo###o.",
        "..oo####oo#####oo####oo..",
        "....oooo#########oooo....",
        ".......o##ooooo##o.......",
        ".......o###o#o###o.......",
        "........oo#####oo........",
        "..........ooooo..........",
    };

    bool is_left = (IS_LEFT_HALF != 0);
    int view_x0 = is_left ? 0 : LINK_WORLD_RIGHT_X0;
    uint16_t tk = ost.link_tick;
    uint8_t fx = oled_active_fx_locked(now_ms);
    uint8_t tier = MIN(ost.eye_mood, 4U);
    bool caps = ost.caps_on || (fx == OLED_FX_CAPS);
    bool jump = (fx == OLED_FX_SPACE);
    bool phaser = (fx == OLED_FX_ENTER);
    bool drop = (fx == OLED_FX_BSPC);

    int64_t fx_dur = oled_fx_duration_ms(fx);
    int fx_pct = 0;
    if (fx_dur > 0) {
        int64_t age = CLAMP(now_ms - ost.key_fx_start_ms, 0LL, fx_dur);
        fx_pct = (int)((age * 100LL) / fx_dur);
    }
    bool jump_charge = jump && (fx_pct < 26);
    bool jump_burst = jump && (fx_pct >= 26 && fx_pct < 82);

    /* C0-continuous 256-tick (32s) slow drift: 14s whole Left -> 2s banked glide -> 14s whole Right */
    int t = (int)(tk & 255U);
    int ship_wx;
    int ship_wy;
    int bank_tilt = CLAMP((int)ost.trench_roll_q / 5, -2, 2);
    bool mid_cross = false;
    if (t < 112) {
        ship_wx = 4 + (s64((t * 64) / 112) * 2) / 127;
        ship_wy = 69 + (s64((t * 128) / 112) * 4) / 127;
    } else if (t < 128) {
        int u = t - 112;
        ship_wx = 4 + (35 * u) / 16;
        ship_wy = 69 - (s64(u * 2) * 3) / 127;
        bank_tilt = 2;
        mid_cross = true;
    } else if (t < 240) {
        int u = t - 128;
        ship_wx = 39 + (s64((u * 64) / 112) * 2) / 127;
        ship_wy = 69 + (s64((u * 128) / 112) * 4) / 127;
    } else {
        int u = t - 240;
        ship_wx = 39 - (35 * u) / 16;
        ship_wy = 69 - (s64(u * 2) * 3) / 127;
        bank_tilt = -2;
        mid_cross = true;
    }
    if (!mid_cross) {
        ship_wx += ost.trench_roll_q / 5;
    }
    if (jump) {
        if (fx_pct < 26) {
            ship_wy += (fx_pct * 4) / 26;
        } else if (fx_pct < 82) {
            ship_wy -= 8;
        } else {
            ship_wy -= ((100 - fx_pct) * 8) / 18;
        }
    } else if (fx == OLED_FX_TAB) {
        ship_wx += (s64((fx_pct * 64) / 100) * 4) / 127;
    }

    /* Unified 3D forward deep-space vanishing point ahead of Enterprise's saucer nose */
    int ship_cx = ship_wx + 12;
    int vp_wx = (34 + ship_cx) / 2 + (ost.trench_roll_q / 3);
    const int vp_y = 53;
    int trail_z = drop ? 0
                       : ((jump_burst || caps) ? 30
                                               : (jump_charge ? 2 : (3 + (int)tier * 6)));

    /* LAYER 0 (FAR DEEP SPACE): radial far+mid stars + distant ringed planet ahead */
    warp_draw_chase_stars(view_x0, vp_wx, vp_y, tk, false, 44, trail_z, jump_burst, caps, drop,
                          jump_charge);
    if (!jump_burst) {
        int pl_wx = (t < 128) ? 52 : 16;
        int pl_wy = 46 + (((t & 127) * 48) / 128);
        int psx = pl_wx - view_x0;
        if (psx >= -10 && psx < VIRT_W + 10) {
            fb3_circle(psx, pl_wy, 4, 1);
            fb3_line(psx - 7, pl_wy + 2, psx + 7, pl_wy - 2, 1);
            fb3_px(psx + 6, pl_wy - 4, 1);
        }
    }

    /* LAYER 1 (MIDGROUND — CHASE PLANE): rear nacelle plasma plumes + bow shock + Enterprise */
    if (!drop) {
        int plume_len = (jump_burst || caps) ? 24 : (jump_charge ? 6 : (5 + (int)tier * 4));
        static const int8_t nac_x[2] = {2, 22};
        static const int8_t nac_out[2] = {-1, 1};
        for (int n = 0; n < 2; n++) {
            int tip_wx = ship_wx + nac_x[n];
            int dy_n = (((int)nac_x[n] - 12) * bank_tilt) / 10;
            int tip_wy = ship_wy + 7 + dy_n;
            int out_dir = nac_out[n];
            for (int d = 1; d <= plume_len; d++) {
                int wx_p = tip_wx + (out_dir * d) / 4;
                int py = tip_wy + d;
                int sx = wx_p - view_x0;
                if (d < (plume_len / 2) || (((d + (int)tk) & 1) == 0)) {
                    fb3_px(sx, py, 1);
                }
                if ((jump_burst || caps || tier >= 2) && d < (plume_len / 2)) {
                    fb3_px(sx + out_dir, py, 1);
                }
            }
        }
        if (jump_charge) {
            for (int n = 0; n < 2; n++) {
                int dy_n = (((int)nac_x[n] - 12) * bank_tilt) / 10;
                int nsx = (ship_wx + nac_x[n]) - view_x0;
                int npy = ship_wy + 6 + dy_n;
                fb3_hline(nsx - 3, npy, 7, 1);
                fb3_vline(nsx, npy - 3, 7, 1);
            }
        }
    }

    /* Foreshortened elliptical forward warp bow-shock arcing ahead of saucer */
    if (jump_burst || caps || tier >= 3) {
        int bow_cx = ship_cx - view_x0;
        int bow_cy = ship_wy + 3;
        int rx_b = (jump_burst || caps) ? 14 : 12;
        int ry_b = (jump_burst || caps) ? 5 : 4;
        for (int a = 34; a <= 62; a++) {
            int bx = bow_cx + (c64(a) * rx_b) / 127;
            int by = bow_cy + (s64(a) * ry_b) / 127;
            fb3_px(bx, by, 1);
            if (jump_burst || caps) {
                fb3_px(bx, by - 1, 1);
            }
        }
    }

    /* ENTER: Twin converging forward phaser beams + speeding photon torpedo into deep space */
    if (phaser) {
        int tgt_wx = (ship_cx * 2 + vp_wx) / 3;
        int tgt_wy = FB3_Y_MIN + 4;
        fb3_line((ship_wx + 6) - view_x0, ship_wy + 2, tgt_wx - view_x0, tgt_wy, 1);
        fb3_line((ship_wx + 18) - view_x0, ship_wy + 2, tgt_wx - view_x0, tgt_wy, 1);
        int tx = ship_cx + ((tgt_wx - ship_cx) * fx_pct) / 100;
        int ty = (ship_wy + 1) - (((ship_wy + 1) - tgt_wy) * fx_pct) / 100;
        int tsx = tx - view_x0;
        fb3_hline(tsx - 2, ty, 5, 1);
        fb3_vline(tsx, ty - 2, 5, 1);
    }

    /* Draw 25x15 Low-Angle Rear-Chase USS Enterprise with dynamic 3D banking wing shear */
    for (int r = 0; r < 15; r++) {
        const char *row_s = ent_chase[r];
        for (int c = 0; c < 25; c++) {
            char ch = row_s[c];
            if (ch == '.') {
                continue;
            }
            int dy_b = ((c - 12) * bank_tilt) / 10;
            fb3_px((ship_wx + c) - view_x0, ship_wy + r + dy_b, (ch == '#') ? 1 : 0);
        }
    }
    if ((tk & 7U) < 4U) {
        fb3_px(ship_cx - view_x0, ship_wy + 1, 0); /* Bridge strobe */
    }
    if ((tk & 3U) < 2U) {
        fb3_px(ship_cx - view_x0, ship_wy + 11, 1); /* Aft shuttlebay light */
    }

    /* LAYER 2 (NEAR FOREGROUND): close-range radial warp streaks passing IN FRONT OF ship */
    warp_draw_chase_stars(view_x0, vp_wx, vp_y, tk, true, 10, trail_z, jump_burst, caps, drop,
                          jump_charge);

    const char *lbl = (tier >= 3) ? "WARP7" : ((tier >= 1) ? "WARP4" : "CRUIS");
    if (caps) {
        lbl = "WARP9";
    } else if (jump) {
        lbl = "ENGAG";
    } else if (phaser) {
        lbl = "PHASR";
    } else if (fx == OLED_FX_TAB) {
        lbl = "EVADE";
    } else if (drop) {
        lbl = "IMPUL";
    }
    fb_text_center(105, lbl, 1);
}

/* ============================================================================
 * 1000-Key Milestone Full-Stage Easter Eggs (1.0s / 8 frames, ZERO text, synced L+R)
 *   1 = Fireworks + Skyline    2 = Supercell Tornado     3 = Dual-Screen Alien Dragon
 *   4 = UFO Tractor Abduction  5 = Dual Meteor Shower    6 = Twin Rocket Liftoff
 *   7 = Dual-Ocean Whale Jump  8 = Dual-Screen Supernova Shockwave
 * ============================================================================ */
#define EGG_Y_MIN 42
#define EGG_Y_MAX 115

static inline void egg_px(int x, int y, uint8_t on) {
    if (x >= 0 && x < VIRT_W && y >= EGG_Y_MIN && y <= EGG_Y_MAX) {
        vfb[y][x] = on ? 1 : 0;
    }
}

static void egg_hline(int x, int y, int w, uint8_t on) {
    if (y >= EGG_Y_MIN && y <= EGG_Y_MAX) {
        for (int i = 0; i < w; i++) {
            egg_px(x + i, y, on);
        }
    }
}

static void egg_vline(int x, int y, int h, uint8_t on) {
    for (int i = 0; i < h; i++) {
        egg_px(x, y + i, on);
    }
}

static void egg_line(int x0, int y0, int x1, int y1, uint8_t on) {
    int dx = (x1 > x0) ? (x1 - x0) : (x0 - x1);
    int sx = (x0 < x1) ? 1 : -1;
    int dy = -((y1 > y0) ? (y1 - y0) : (y0 - y1));
    int sy = (y0 < y1) ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        egg_px(x0, y0, on);
        if (x0 == x1 && y0 == y1) {
            break;
        }
        int e2 = 2 * err;
        if (e2 >= dy) {
            err += dy;
            x0 += sx;
        }
        if (e2 <= dx) {
            err += dx;
            y0 += sy;
        }
    }
}

static void egg_circle(int cx, int cy, int r, uint8_t on) {
    int x = r, y = 0, err = 1 - r;
    while (x >= y) {
        egg_px(cx + x, cy + y, on);
        egg_px(cx + y, cy + x, on);
        egg_px(cx - y, cy + x, on);
        egg_px(cx - x, cy + y, on);
        egg_px(cx - x, cy - y, on);
        egg_px(cx - y, cy - x, on);
        egg_px(cx + y, cy - x, on);
        egg_px(cx + x, cy - y, on);
        y++;
        if (err < 0) {
            err += 2 * y + 1;
        } else {
            x--;
            err += 2 * (y - x + 1);
        }
    }
}

static void egg_sprite(const char *const *spr, int h, int w, int wx, int wy, bool flip_x,
                       int view_x0) {
    for (int r = 0; r < h; r++) {
        for (int c = 0; c < w; c++) {
            int sc = flip_x ? (w - 1 - c) : c;
            if (spr[r][sc] == '#') {
                egg_px(wx + c - view_x0, wy + r, 1);
            }
        }
    }
}

static void draw_fw_burst(int cx, int cy, int age, int max_r) {
    if (age < 0 || age > 6) {
        return;
    }
    if (age == 0) {
        for (int dy = -1; dy <= 1; dy++) {
            for (int dx = -1; dx <= 1; dx++) {
                egg_px(cx + dx, cy + dy, 1);
            }
        }
        egg_hline(cx - 3, cy, 7, 1);
        egg_vline(cx, cy - 3, 7, 1);
        return;
    }
    static const int8_t dx8[8] = {1, -1, 0, 0, 1, -1, 1, -1};
    static const int8_t dy8[8] = {0, 0, 1, -1, 1, 1, -1, -1};
    int r = 3 + (age * max_r) / 6;
    int r_in = MAX(2, r - 4);
    int droop = (age * age) / 6;
    for (int i = 0; i < 8; i++) {
        int d_out = (dx8[i] == 0 || dy8[i] == 0) ? r : (r * 72) / 100;
        int d_in = (dx8[i] == 0 || dy8[i] == 0) ? r_in : (r_in * 72) / 100;
        int x1 = cx + dx8[i] * d_in;
        int y1 = cy + dy8[i] * d_in + droop;
        int x2 = cx + dx8[i] * d_out;
        int y2 = cy + dy8[i] * d_out + droop;
        if (age <= 3) {
            egg_line(x1, y1, x2, y2, 1);
        } else {
            egg_px(x2, y2, 1);
            if (age <= 5) {
                egg_px(x2 + ((dx8[i] >= 0) ? 1 : -1), y2, 1);
                egg_px(x1, y1, 1);
            }
        }
    }
    if (age >= 1 && age <= 3) {
        int ox = r / 2;
        int oy = r / 3;
        egg_px(cx + ox, cy + oy, 1);
        egg_px(cx - ox, cy + oy, 1);
        egg_px(cx + ox, cy - oy, 1);
        egg_px(cx - ox, cy - oy, 1);
    }
}

static void draw_milestone_overlay(int64_t now_ms) {
    bool is_left = (IS_LEFT_HALF != 0);
    int view_x0 = is_left ? 0 : 36;
    int64_t elapsed = (now_ms > ost.milestone_start_ms) ? (now_ms - ost.milestone_start_ms) : 0;
    int f = (int)CLAMP(elapsed / OLED_FAST_MS, 0, 55); /* 56 frames = 7.0s @ 8 FPS */

    switch (ost.milestone_kind) {
    case OLED_MS_FIREWORKS: {
        /* 1. Continuous 7s New Year's fireworks over twinkling city skyline */
        static const uint8_t l_blds[7][3] = {
            {0, 5, 5}, {5, 4, 8}, {9, 5, 4}, {14, 6, 9}, {20, 4, 5}, {24, 5, 7}, {29, 3, 4},
        };
        static const uint8_t r_blds[7][3] = {
            {0, 4, 6}, {4, 5, 4}, {9, 6, 9}, {15, 4, 5}, {19, 5, 8}, {24, 4, 4}, {28, 4, 6},
        };
        const uint8_t (*blds)[3] = is_left ? l_blds : r_blds;
        for (int b = 0; b < 7; b++) {
            int bx = blds[b][0], bw = blds[b][1], bh = blds[b][2];
            for (int y = 116 - bh; y <= 115; y++) {
                egg_hline(bx, y, bw, 1);
            }
            if (bh >= 7) {
                egg_px(bx + 1, 116 - bh + 2, ((f / 8 + b) & 1) ? 0 : 1);
                egg_px(bx + 3, 116 - bh + 4, ((f / 6 + b) & 1) ? 1 : 0);
            }
        }
        /* 4 continuous repeating launchers per half (12-frame cycle, shifting sky target each wave) */
        static const uint8_t l_base[4][4] = {
            {15, 55, 14, 0}, {23, 82, 12, 3}, {9, 68, 12, 6}, {19, 58, 13, 9},
        };
        static const uint8_t r_base[4][4] = {
            {17, 58, 14, 1}, {9, 84, 12, 4}, {23, 70, 12, 7}, {12, 52, 13, 10},
        };
        const uint8_t (*base)[4] = is_left ? l_base : r_base;
        for (int b = 0; b < 4; b++) {
            int tf = f + base[b][3];
            int wave = tf / 12;
            int lp = tf % 12;
            int cx = CLAMP((int)base[b][0] + (((wave * 5 + b * 3) % 9) - 4), 7, 24);
            int cy = CLAMP((int)base[b][1] + (((wave * 7 + b * 5) % 13) - 6), 49, 88);
            int mr = base[b][2];
            if (lp == 0 || lp == 1) {
                int ry = 104 - ((104 - cy) * (lp + 1)) / 2;
                egg_vline(cx, ry, 7, 1);
                egg_px(cx - 1, ry + 7, 1);
                egg_px(cx + 1, ry + 8, 1);
            } else if (lp <= 8) {
                draw_fw_burst(cx, cy, lp - 2, mr);
            }
        }
        for (int i = 0; i < 6; i++) {
            if (((f + i) & 1) == 0) {
                egg_px((i * 11 + f * 3 + (is_left ? 2 : 7)) % 30 + 1,
                       43 + ((i * 19 + f * 2) % 60), 1);
            }
        }
        break;
    }
    case OLED_MS_TORNADO: {
        /* 2. 7s continuous supercell tornado sweeping back & forth + cloud lightning */
        for (int y = 42; y < 46; y++) {
            egg_hline(0, y, 32, 1);
        }
        for (int sx = 0; sx < VIRT_W; sx++) {
            int puff = (oled_sin32[(sx * 2 + f * 3 + (is_left ? 0 : 16)) & 31] + 12) / 10;
            egg_vline(sx, 46, 1 + puff, 1);
        }
        /* Periodic sheet-lightning glint beneath wall cloud */
        if ((f % 14) == 7 || (f % 14) == 8) {
            egg_hline(4, 48, 24, 1);
        }
        int cx_base = 16 + (oled_sin32[(f + (is_left ? 0 : 16)) & 31] * 7) / 12;
        for (int idx = 0; idx < 22; idx++) {
            int y = 49 + idx * 3;
            int half_w = MAX(2, 14 - (idx * 12) / 21);
            int sway =
                (oled_sin32[(idx * 3 + f * 4 + (is_left ? 0 : 12)) & 31] * (3 + idx / 5)) / 16;
            int cx = CLAMP(cx_base + sway, half_w + 1, 30 - half_w);
            int x0 = cx - half_w;
            int w = half_w * 2 + 1;
            if (((idx + f) & 1) == 0) {
                egg_hline(x0, y, w, 1);
                egg_hline(x0 + 1, y + 1, MAX(1, w - 3), 1);
            } else {
                for (int k = 0; k < w; k += 2) {
                    egg_px(x0 + k, y, 1);
                }
                egg_px(x0, y + 1, 1);
                egg_px(x0 + w - 1, y + 1, 1);
            }
        }
        egg_hline(0, 115, 32, 1);
        int bx = CLAMP(cx_base, 5, 26);
        egg_hline(bx - 6, 113, 13, 1);
        egg_hline(bx - 4, 111, 9, 1);
        egg_px(bx - 8, 110 + (f & 1), 1);
        egg_px(bx + 8, 111 - (f & 1), 1);
        for (int d = 0; d < 8; d++) {
            int ang = (f * 4 + d * 5 + (is_left ? 0 : 9)) & 31;
            int dy = 109 - ((d * 8 + f * 4) % 58);
            int dx = CLAMP(cx_base + (oled_sin32[ang] * 13) / 12, 1, 30);
            egg_px(dx, dy, 1);
            if ((d & 1) == 0) {
                egg_px(dx + 1, dy, 1);
            }
        }
        break;
    }
    case OLED_MS_DRAGON: {
        /* 3. 7s Dual-Screen Round-Trip Alien Dragon: L->R pass (0..27) then R->L pass (28..55)! */
        if (!is_left) {
            egg_circle(24, 50, 4, 1);
            egg_hline(18, 50, 13, 1);
        } else {
            int ux = 2 + ((f * 2) % 21);
            egg_hline(ux + 2, 46, 5, 1);
            egg_hline(ux, 47, 9, 1);
            egg_px(ux + 1, 48, 1);
            egg_px(ux + 4, 48, 1);
            egg_px(ux + 7, 48, 1);
        }
        for (int i = 0; i < 8; i++) {
            if (((f + i) & 1) == 0) {
                egg_px((i * 13 + f * 2 + (is_left ? 3 : 19)) % 30 + 1,
                       44 + ((i * 11 + 7) % 66), 1);
            }
        }
        static const char *const dragon_up[14] = {
            "......##....................",
            ".....#..##.........##.......",
            "....#.#...##......#..#......",
            "....#..#....##...##...#.....",
            ".....#..##...##..#..##......",
            "......#...#####.#####.......",
            "#......##########..###......",
            "##....####..#####.#.####....",
            ".###..###....###########....",
            "...#####......#####....##...",
            ".....#########.##..#####....",
            "........######....###.......",
            ".........#...#..............",
            "........##...##.............",
        };
        static const char *const dragon_dn[14] = {
            "...................##.......",
            "..................#..#......",
            ".................##...#.....",
            ".................#..##......",
            "#........###....#####.......",
            "##....###########..###......",
            ".###..####..#####.#.####....",
            "...######....###########....",
            ".....#########..###....##...",
            "......####..#####..#####....",
            ".....#..#...##....###.......",
            "....#..#...#................",
            ".....##...#.................",
            ".......###..................",
        };
        bool rev = (f >= 28);
        int t = rev ? (f - 28) : f;
        int dwx = rev ? (62 - t * 3) : (-20 + t * 3);
        int dwy = (rev ? 72 : 64) + (oled_sin32[(t * 2) & 31] / 2);
        egg_sprite((((f >> 1) & 1) == 0) ? dragon_up : dragon_dn, 14, 28, dwx, dwy, rev, view_x0);

        int dir = rev ? -1 : 1;
        int mouth_wx = rev ? (dwx + 2) : (dwx + 25);
        int mouth_wy = dwy + 9;
        int beam_len = 24 + (f & 3) * 2;
        for (int k = 0; k < beam_len; k++) {
            int sx = (mouth_wx + k * dir) - view_x0;
            if (sx >= 0 && sx < VIRT_W) {
                int spread = 1 + k / 5;
                int by = mouth_wy + oled_sin32[(k * 3 + f * 5) & 31] / 6;
                egg_px(sx, by - spread, 1);
                egg_px(sx, by + spread, 1);
                if (((k + f) & 1) == 0) {
                    egg_px(sx, by, 1);
                }
                if (((k + f) & 3) == 0) {
                    egg_px(sx, by - spread - 2, 1);
                    egg_px(sx, by + spread + 2, 1);
                }
            }
        }
        for (int em = 0; em < 5; em++) {
            int tail_wx = rev ? (dwx + 29 + em * 5) : (dwx - 2 - em * 5);
            egg_px(tail_wx - view_x0, dwy + 7 + ((em + f) % 3) - 1, 1);
        }
        break;
    }
    case OLED_MS_UFO: {
        /* 4. 7s 4-Act Alien Saucer Abduction Cinema */
        for (int i = 0; i < 6; i++) {
            if (((f + i) & 1) == 0) {
                egg_px((i * 9 + (is_left ? 3 : 14)) % 30 + 1, 43 + (i * 11) % 30, 1);
            }
        }
        egg_hline(0, 114, 32, 1);
        egg_hline(0, 115, 32, 1);
        for (int sx = 0; sx < VIRT_W; sx++) {
            int h = (oled_sin32[(sx * 2 + (is_left ? 0 : 16)) & 31] + 12) / 9;
            egg_vline(sx, 114 - h, h, 1);
        }
        int uy;
        if (f < 8) {
            uy = 36 + (f * 14) / 7; /* Act 1: Smooth descent */
        } else if (f < 44) {
            uy = 50 + oled_sin32[(f * 2 + (is_left ? 0 : 16)) & 31] / 6; /* Act 2-3: Hover */
        } else {
            uy = 50 - (f - 44) * 5; /* Act 4: Warp zoom upward */
        }
        int ux = 16 + oled_sin32[(f + (is_left ? 0 : 8)) & 31] / 5;
        static const char *const ufo[7] = {
            ".....######.....",
            "....#..##..#....",
            "...##########...",
            ".##############.",
            "################",
            "..###..##..###..",
            ".....######.....",
        };
        egg_sprite(ufo, 7, 16, ux - 8, uy, false, 0);
        for (int k = 0; k < 4; k++) {
            egg_px(ux - 6 + k * 4, uy + 4, ((k + f) & 1) == 0 ? 0 : 1);
        }
        if (f >= 8 && f <= 37) {
            int beam_top = uy + 8;
            int span = MAX(1, 113 - beam_top);
            for (int y = beam_top; y < 113; y++) {
                int half_w = 3 + ((y - beam_top) * 10) / span;
                egg_px(ux - half_w, y, 1);
                egg_px(ux + half_w, y, 1);
                if (((y + f * 2) % 7) == 0) {
                    for (int rx = ux - half_w + 2; rx < ux + half_w - 1; rx += 2) {
                        egg_px(rx, y, 1);
                    }
                }
            }
        } else if (f >= 38 && f <= 43) {
            /* Absorption flash ring */
            egg_circle(ux, uy + 10, 3 + (f - 38) * 2, 1);
        } else if (f >= 44) {
            /* Warp starlight trail beneath escaping saucer */
            for (int t = 0; t < 5; t++) {
                egg_px(ux + ((t & 1) ? -2 : 2), uy + 9 + t * 5, 1);
            }
        }
        static const char *const prey_l[5] = {
            "#...#..",
            "#####..",
            "#####.#",
            ".#####.",
            ".#...#.",
        };
        static const char *const prey_r[5] = {
            ".##....",
            "######.",
            "#######",
            ".#####.",
            ".#...#.",
        };
        if (f < 37) {
            int prey_y = (f < 8) ? 106 : MAX(uy + 10, 106 - ((f - 8) * 46) / 28);
            int prey_x = ux - 3 + ((f >= 8) ? (oled_sin32[(f * 4) & 31] / 6) : 0);
            egg_sprite(is_left ? prey_l : prey_r, 5, 7, prey_x, prey_y, ((f / 3) & 1) != 0, 0);
        }
        break;
    }
    case OLED_MS_METEORS: {
        /* 5. Continuous 7s 68px blazing diagonal meteor storm + lunar crater flashes */
        for (int sx = 0; sx < VIRT_W; sx++) {
            int wx = view_x0 + sx;
            int ridge = 110 - ((oled_sin32[(wx * 2) & 31] + 12) / 6);
            egg_vline(sx, ridge, 116 - ridge, 1);
        }
        egg_hline(is_left ? 8 : 16, 112, 6, 0);
        static const int8_t meteors[7][5] = {
            {28, 42, 4, 4, 0}, {68, 42, 4, 4, 2}, {48, 42, 4, 5, 5}, {80, 44, 5, 4, 8},
            {36, 42, 4, 5, 11}, {62, 42, 4, 4, 14}, {88, 46, 5, 4, 16},
        };
        for (int m = 0; m < 7; m++) {
            int age = (f + meteors[m][4]) % 20;
            int hx = meteors[m][0] - age * meteors[m][2];
            int hy = meteors[m][1] + age * meteors[m][3];
            if (hy >= 102 && hy <= 116) {
                int ix = hx - view_x0;
                if (ix >= -5 && ix < 37) {
                    egg_circle(ix, 107, 4 + (age & 1), 1);
                    egg_hline(ix - 6, 107, 13, 1);
                    egg_vline(ix, 102, 7, 1);
                }
                continue;
            }
            if (hy > 116) {
                continue;
            }
            int hsx = hx - view_x0;
            egg_px(hsx, hy, 1);
            egg_px(hsx - 1, hy, 1);
            egg_px(hsx + 1, hy, 1);
            egg_px(hsx, hy - 1, 1);
            egg_px(hsx, hy + 1, 1);
            for (int t = 1; t < 15; t++) {
                int tx = hx + t - view_x0;
                int ty = hy - t;
                if (t <= 6 || (t & 1) == 0) {
                    egg_px(tx, ty, 1);
                }
                if (t <= 5) {
                    egg_px(tx + 1, ty, 1);
                }
            }
        }
        for (int i = 0; i < 6; i++) {
            if (((f + i) & 3) != 0) {
                egg_px((i * 11 + (is_left ? 1 : 5)) % 30 + 1, 44 + (i * 13) % 52, 1);
            }
        }
        break;
    }
    case OLED_MS_ROCKET: {
        /* 6. 7s Twin Rocket Liftoff: Ignition -> Ascent -> Stage Separation -> Orbital Burn */
        int rp_f = MAX(0, f - (is_left ? 0 : 4));
        int star_spd = (rp_f < 12) ? 0 : ((rp_f < 36) ? (rp_f - 12) * 2 : 48 + (rp_f - 36) * 4);
        for (int i = 0; i < 8; i++) {
            egg_px((i * 9 + (is_left ? 2 : 17)) % 30 + 1,
                   42 + ((i * 13 + star_spd) % 72), 1);
        }
        int ry;
        if (rp_f < 12) {
            ry = 78; /* On launchpad igniting */
        } else if (rp_f < 36) {
            int t = rp_f - 12;
            ry = 78 - (t * t * 30) / 529; /* Smooth accelerating liftoff to Y=48 */
        } else if (rp_f < 46) {
            ry = 48 + ((rp_f & 1) ? 0 : 1); /* Stage separation cruise */
        } else {
            ry = 48 - (rp_f - 45) * 6; /* Final orbital burn off-screen */
        }
        int rx = 10 + ((rp_f >= 4 && rp_f < 16 && (rp_f & 1)) ? 1 : 0);
        if (rp_f < 26) {
            int py_pad = 113 + ((rp_f >= 12) ? (rp_f - 12) * 3 : 0);
            egg_hline(2, py_pad, 28, 1);
            egg_vline(4, py_pad - 24, 24, 1);
            egg_hline(4, py_pad - 20, 6, 1);
        }
        static const char *const rocket[12] = {
            ".....##.....",
            "....####....",
            "...######...",
            "...##..##...",
            "...##..##...",
            "...######...",
            "...######...",
            "...##..##...",
            "..########..",
            ".###.##.###.",
            "###..##..###",
            "##...##...##",
        };
        static const char *const upper_stage[8] = {
            ".....##.....",
            "....####....",
            "...######...",
            "...##..##...",
            "...##..##...",
            "...######...",
            "..########..",
            "..##....##..",
        };
        static const char *const booster[5] = {
            "...######...",
            "..########..",
            ".###.##.###.",
            "###..##..###",
            "##...##...##",
        };
        if (rp_f < 36) {
            egg_sprite(rocket, 12, 12, rx, ry, false, 0);
        } else {
            egg_sprite(upper_stage, 8, 12, rx, ry, false, 0);
            int by = 62 + (rp_f - 36) * 5;
            if (by <= EGG_Y_MAX) {
                egg_sprite(booster, 5, 12, rx, by, false, 0);
            }
            if (rp_f <= 38) {
                egg_hline(12, ry + 9, 8, 1); /* Separation spark flash */
            }
        }
        int flame_top = (rp_f < 36) ? (ry + 12) : (ry + 8);
        int flame_len = (rp_f < 4) ? 4 : ((rp_f < 12) ? (6 + rp_f) : 24);
        for (int dy = 0; dy < flame_len; dy++) {
            int fy = flame_top + dy;
            if (fy > EGG_Y_MAX) {
                break;
            }
            int hw = (dy < 12) ? MAX(1, 4 - dy / 4) : MAX(1, 2 - (dy - 12) / 5);
            int wob = oled_sin32[(dy * 4 + f * 6) & 31] / 8;
            if (((dy + f) & 1) == 0 || dy < 6) {
                egg_hline(16 - hw + wob, fy, hw * 2 + 1, 1);
            } else {
                egg_px(16 - hw + wob, fy, 1);
                egg_px(16 + hw + wob, fy, 1);
            }
        }
        if (rp_f >= 3 && rp_f <= 24) {
            int spread = MIN(12, (rp_f - 2));
            egg_circle(10 - spread / 2, 111, 3 + spread / 4, 1);
            egg_circle(22 + spread / 2, 111, 3 + spread / 4, 1);
            egg_hline(MAX(0, 8 - spread), 114, MIN(32, 16 + spread * 2), 1);
        }
        break;
    }
    case OLED_MS_WHALE: {
        /* 7. 7s Dual-Ocean Whale Double Breach: L->R (0..27) then R->L (28..55)! */
        for (int sx = 0; sx < VIRT_W; sx++) {
            int wx = view_x0 + sx;
            int wy = 97 + (oled_sin32[(wx * 2 + f * 3) & 31] / 5);
            egg_px(sx, wy, 1);
            if (((sx + f) & 1) == 0) {
                egg_px(sx, wy + 4, 1);
            }
            if (((sx + f * 2) % 3) == 0) {
                egg_px(sx, wy + 9, 1);
            }
            egg_px(sx, 114, 1);
        }
        bool rev = (f >= 28);
        int t = rev ? (f - 28) : f; /* 0..27 */
        int wwx = rev ? (56 - (t * 68) / 27) : (-12 + (t * 68) / 27);
        int dt = t - 13;
        int wwy = 50 + (dt * dt * 44) / 169;
        static const char *const whale_up[10] = {
            "..............#####.....",
            "............########....",
            "..........##########....",
            "........######.#.####...",
            "......#############.....",
            "....############........",
            "...#########............",
            "..#######...............",
            "###.###.................",
            ".####...................",
        };
        static const char *const whale_top[7] = {
            ".......###########......",
            ".....###############....",
            "...###################..",
            ".###########..##.#.####.",
            "##...################...",
            ".##....############.....",
            "........###....###......",
        };
        static const char *const whale_dn[10] = {
            "###.....................",
            ".####...................",
            "..######................",
            "...#########............",
            "....###########.........",
            "......###########.......",
            "........###########.....",
            "..........########.#....",
            "...........#########....",
            ".............######.....",
        };
        if (t <= 9) {
            egg_sprite(whale_up, 10, 24, wwx, wwy, rev, view_x0);
        } else if (t <= 17) {
            egg_sprite(whale_top, 7, 24, wwx, wwy, rev, view_x0);
        } else {
            egg_sprite(whale_dn, 10, 24, wwx, wwy, rev, view_x0);
        }
        /* Breach exit splash (t = 1..10) & massive plunge splash crown (t = 19..27) */
        int exit_wx = rev ? 54 : 14;
        int entry_wx = rev ? 14 : 54;
        if (t >= 1 && t <= 10) {
            static const int8_t sp_dx[5] = {-2, -1, 0, 1, 2};
            static const int8_t sp_dy[5] = {-3, -4, -5, -4, -3};
            int sx0 = exit_wx - view_x0;
            int r = 3 + (t * 10) / 10;
            for (int i = 0; i < 5; i++) {
                int tx = sx0 + (sp_dx[i] * r) / 3;
                int ty = 96 + (sp_dy[i] * r) / 3;
                if (t <= 5) {
                    egg_line(sx0, 96, tx, ty, 1);
                } else {
                    egg_px(tx, ty, 1);
                }
            }
        }
        if (t >= 19) {
            static const int8_t sp_dx[6] = {-3, -2, -1, 1, 2, 3};
            static const int8_t sp_dy[6] = {-2, -4, -5, -5, -4, -2};
            int sx0 = entry_wx - view_x0;
            int age = t - 19;
            int r = 4 + (age * 12) / 8;
            for (int i = 0; i < 6; i++) {
                int tx = sx0 + (sp_dx[i] * r) / 3;
                int ty = 96 + (sp_dy[i] * r) / 3;
                if (age <= 4) {
                    egg_line(sx0, 96, tx, ty, 1);
                } else {
                    egg_px(tx, ty, 1);
                    egg_px(tx, ty + 2, 1);
                }
            }
        }
        for (int d = 0; d < 5; d++) {
            int drop_wx = rev ? (wwx + 26 + d * 3) : (wwx - 3 - d * 3);
            egg_px(drop_wx - view_x0, wwy + 6 + ((d * 5 + f * 2) % 10), 1);
        }
        break;
    }
    case OLED_MS_SUPERNOVA:
    default: {
        /* 8. 7s Dual-Screen Black-Hole Implosion -> Flash -> Twin Supernova Shockwaves */
        int cx = 34 - view_x0;
        int cy = 78;
        if (f <= 17) {
            int r_base = 34 - (f * 26) / 17;
            for (int i = 0; i < 16; i++) {
                int ang = (i * 2 + f * 2) & 31;
                int cos_v = oled_sin32[(ang + 8) & 31];
                int sin_v = oled_sin32[ang];
                for (int layer = 0; layer < 2; layer++) {
                    int rad = MAX(3, r_base - layer * 9);
                    egg_px(cx + (cos_v * rad) / 12, cy + (sin_v * rad) / 12, 1);
                    egg_px(cx + (oled_sin32[(ang + 6) & 31] * (rad + 3)) / 12,
                           cy + (oled_sin32[(ang - 2) & 31] * (rad + 3)) / 12, 1);
                }
            }
            egg_circle(cx, cy, 4 + (f / 3), 1);
        } else if (f <= 21) {
            /* Relativistic core flash across both halves */
            int r_fl = 5 + (f - 18) * 3;
            egg_circle(cx, cy, r_fl, 1);
            egg_circle(cx, cy, MAX(2, r_fl - 4), 1);
            egg_hline(0, cy - 1, 32, 1);
            egg_hline(0, cy, 32, 1);
            egg_hline(0, cy + 1, 32, 1);
        } else if (f <= 41) {
            int age = f - 21; /* 1..20 */
            int r1 = age * 2 + 4;
            int r2 = MAX(3, r1 - 8);
            egg_circle(cx, cy, r1, 1);
            egg_circle(cx, cy, r1 - 1, 1);
            if (age <= 14) {
                egg_circle(cx, cy, r2, 1);
            }
            for (int i = 0; i < 16; i++) {
                int ang = (i * 2) & 31;
                int cos_v = oled_sin32[(ang + 8) & 31];
                int sin_v = oled_sin32[ang];
                int x1 = cx + (cos_v * MAX(2, r1 - 6)) / 12;
                int y1 = cy + (sin_v * MAX(2, r1 - 6)) / 12;
                int x2 = cx + (cos_v * (r1 + 5)) / 12;
                int y2 = cy + (sin_v * (r1 + 5)) / 12;
                if (age <= 10) {
                    egg_line(x1, y1, x2, y2, 1);
                } else {
                    egg_px(x2, y2, 1);
                    egg_px(x1, y1, 1);
                }
            }
        } else {
            /* Secondary pulsar echo ring + shimmering nebula starlight */
            int age = f - 41; /* 1..14 */
            egg_circle(cx, cy, age * 3 + 2, 1);
            egg_circle(cx, cy, 3 + (age & 1), 1);
            for (int i = 0; i < 12; i++) {
                if (((f + i) & 1) == 0) {
                    egg_px((i * 11 + f * 2 + (is_left ? 1 : 7)) % 30 + 1,
                           43 + ((i * 17 + f) % 70), 1);
                }
            }
        }
        break;
    }
    }
}

/* ============================================================================
 * Global Toast Overlay (concise status popups for encoder/RGB/page/config)
 * ============================================================================ */
static void draw_toast_overlay(void) {
    /* Full-width crisp popup box with 1px dark outer margin to avoid visual clash */
    fb_rect_fill(0, 43, 32, 33, 0);
    fb_rect_outline(0, 44, 32, 30, 1);
    fb_rect_fill(1, 45, 30, 11, 1);
    fb_text_center(47, ost.toast_l1, 0);
    if (ost.toast_os >= 0 && ost.toast_os < OLED_HOST_OS_COUNT) {
        draw_os_logo(2, 60, (uint8_t)ost.toast_os);
        fb_text(12, 60, ost.toast_l2, 1);
    } else {
        fb_text_center(60, ost.toast_l2, 1);
    }
}

/* ============================================================================
 * Boot Splash (3.6s, Theme Thumbnail Showcase + Progress Bar) &
 * Shallow-Sleep Wake Splash (1.05s, Fast Cyber-Visor + Target Page Preview)
 * ============================================================================ */
static const char *const oled_thumb_names[SOFLE_OLED_PAGE_COUNT] = {
    "PET",  "WPM",  "DASH", "LUNA", "MTRX", "RADR", "HLX",  "CUBE", "GRID", "GLB",
    "EYES", "WALK", "FISH", "DUEL", "WAVE", "STRM", "TOPO", "TRNH", "DNUT", "WARP",
};

static inline void thumb_px(int ox, int oy, int x, int y, uint8_t on, int clip_x0, int clip_x1) {
    int xx = ox + x;
    if (xx >= clip_x0 && xx < clip_x1 && y >= 0 && y < 24) {
        fb_px(xx, oy + y, on);
    }
}

static void thumb_line(int ox, int oy, int x0, int y0, int x1, int y1, uint8_t on, int clip_x0,
                       int clip_x1) {
    int dx = (x1 > x0) ? (x1 - x0) : (x0 - x1);
    int sx = (x0 < x1) ? 1 : -1;
    int dy = -((y1 > y0) ? (y1 - y0) : (y0 - y1));
    int sy = (y0 < y1) ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        thumb_px(ox, oy, x0, y0, on, clip_x0, clip_x1);
        if (x0 == x1 && y0 == y1) {
            break;
        }
        int e2 = 2 * err;
        if (e2 >= dy) {
            err += dy;
            x0 += sx;
        }
        if (e2 <= dx) {
            err += dx;
            y0 += sy;
        }
    }
}

static void thumb_sprite(int ox, int oy, int dy, const char *const *rows, int nrows, int clip_x0,
                         int clip_x1) {
    for (int r = 0; r < nrows; r++) {
        const char *s = rows[r];
        for (int c = 0; s[c] != '\0'; c++) {
            if (s[c] == '#') {
                thumb_px(ox, oy, c, r + dy, 1, clip_x0, clip_x1);
            }
        }
    }
}

/* Crisp 24x24 pixel-art thumbnails for all 20 OLED themes (pure integer arithmetic) */
static void draw_theme_thumb_24x24(int ox, int oy, uint8_t page, uint32_t phase, int clip_x0,
                                   int clip_x1) {
    static const int8_t sin32[32] = {
        0,   2,   5,   7,   8,   10,  11,  12,  12,  12,  11,  10,  8,   7,   5,   2,
        0,   -2,  -5,  -7,  -8,  -10, -11, -12, -12, -12, -11, -10, -8,  -7,  -5,  -2,
    };

    switch (page % SOFLE_OLED_PAGE_COUNT) {
    case SOFLE_OLED_PAGE_PET: {
        static const char *const art[16] = {
            "....##............##....",
            "...#..#..........#..#...",
            "..#....##########....#..",
            "..#..................#..",
            ".#....................#.",
            ".#...##..........##...#.",
            ".#...##....##....##...#.",
            ".#........#..#........#.",
            "..#..................#..",
            "..#..###........###..#..",
            ".#..#...#......#...#..#.",
            "####....########....####",
            "........................",
            "########################",
            "..###..............###..",
            "..###..............###..",
        };
        thumb_sprite(ox, oy, 4, art, 16, clip_x0, clip_x1);
        if (phase & 1U) {
            for (int i = 0; i < 4; i++) {
                thumb_px(ox, oy, 3 + i, 15, 1, clip_x0, clip_x1);
                thumb_px(ox, oy, 3 + i, 16, 1, clip_x0, clip_x1);
            }
        }
        break;
    }
    case SOFLE_OLED_PAGE_WPM: {
        static const uint8_t bars[8] = {4, 7, 6, 11, 9, 15, 13, 18};
        for (int i = 0; i < 8; i++) {
            int hh = bars[i] + ((i == 7 && (phase & 1U)) ? 1 : 0);
            for (int y = 21 - hh; y < 21; y++) {
                thumb_px(ox, oy, i * 3, y, 1, clip_x0, clip_x1);
                thumb_px(ox, oy, i * 3 + 1, y, 1, clip_x0, clip_x1);
            }
        }
        for (int x = 0; x < 24; x++) {
            thumb_px(ox, oy, x, 22, 1, clip_x0, clip_x1);
        }
        thumb_px(ox, oy, 21, 1, 1, clip_x0, clip_x1);
        thumb_px(ox, oy, 22, 1, 1, clip_x0, clip_x1);
        thumb_px(ox, oy, 21, 2, 1, clip_x0, clip_x1);
        thumb_px(ox, oy, 22, 2, 1, clip_x0, clip_x1);
        break;
    }
    case SOFLE_OLED_PAGE_DASH: {
        static const int8_t arc[14][2] = {
            {3, 13},  {3, 11},  {4, 9},   {5, 7},   {7, 5},   {9, 4},   {11, 4},
            {13, 4},  {15, 4},  {17, 5},  {19, 7},  {20, 9},  {21, 11}, {21, 13},
        };
        for (int i = 0; i < 14; i++) {
            thumb_px(ox, oy, arc[i][0], arc[i][1], 1, clip_x0, clip_x1);
            thumb_px(ox, oy, arc[i][0], arc[i][1] - 1, 1, clip_x0, clip_x1);
        }
        thumb_line(ox, oy, 12, 13, (phase & 1U) ? 17 : 15, (phase & 1U) ? 7 : 6, 1, clip_x0,
                   clip_x1);
        for (int dy = -1; dy <= 1; dy++) {
            for (int dx = -1; dx <= 1; dx++) {
                thumb_px(ox, oy, 12 + dx, 13 + dy, 1, clip_x0, clip_x1);
            }
        }
        for (int x = 2; x < 22; x++) {
            thumb_px(ox, oy, x, 18, (x < 16 || (x % 2 == 0)) ? 1 : 0, clip_x0, clip_x1);
            thumb_px(ox, oy, x, 19, (x < 16) ? 1 : 0, clip_x0, clip_x1);
            thumb_px(ox, oy, x, 21, (x < 12 || (x % 2 == 0)) ? 1 : 0, clip_x0, clip_x1);
            thumb_px(ox, oy, x, 22, (x < 12) ? 1 : 0, clip_x0, clip_x1);
        }
        break;
    }
    case SOFLE_OLED_PAGE_LUNA: {
        static const char *const art[13] = {
            "................###.....",
            "...............#####....",
            "..............##.#.##...",
            ".............########...",
            "....#.......######......",
            "...##......######.......",
            "....##############......",
            ".....#############......",
            ".....#############......",
            ".....###.......###......",
            ".....##.........##......",
            ".....##.........##......",
            "....###........###......",
        };
        thumb_sprite(ox, oy, 6, art, 13, clip_x0, clip_x1);
        if (phase & 1U) {
            thumb_px(ox, oy, 21, 5, 1, clip_x0, clip_x1);
            thumb_px(ox, oy, 22, 4, 1, clip_x0, clip_x1);
            thumb_px(ox, oy, 22, 7, 1, clip_x0, clip_x1);
        }
        break;
    }
    case SOFLE_OLED_PAGE_MTRX: {
        static const uint8_t cols[6][2] = {{2, 4}, {6, 12}, {10, 7}, {14, 16}, {18, 10}, {22, 14}};
        for (int i = 0; i < 6; i++) {
            int cx = cols[i][0];
            int hy = (int)((cols[i][1] + phase * 3U) % 22U);
            thumb_px(ox, oy, cx, hy, 1, clip_x0, clip_x1);
            thumb_px(ox, oy, cx - 1, hy, 1, clip_x0, clip_x1);
            thumb_px(ox, oy, cx, (hy + 23) % 24, 1, clip_x0, clip_x1);
            for (int k = 2; k < 10; k += 2) {
                thumb_px(ox, oy, cx, (hy + 24 - k) % 24, 1, clip_x0, clip_x1);
            }
        }
        break;
    }
    case SOFLE_OLED_PAGE_RADR: {
        static const int8_t ring[8][2] = {
            {10, 0}, {10, 2}, {9, 4}, {8, 6}, {6, 8}, {4, 9}, {2, 10}, {0, 10},
        };
        for (int i = 0; i < 8; i++) {
            int rx = ring[i][0];
            int ry = ring[i][1];
            thumb_px(ox, oy, 12 + rx, 12 + ry, 1, clip_x0, clip_x1);
            thumb_px(ox, oy, 12 - rx, 12 + ry, 1, clip_x0, clip_x1);
            thumb_px(ox, oy, 12 + rx, 12 - ry, 1, clip_x0, clip_x1);
            thumb_px(ox, oy, 12 - rx, 12 - ry, 1, clip_x0, clip_x1);
        }
        for (int i = 4; i <= 20; i += 3) {
            thumb_px(ox, oy, i, 12, 1, clip_x0, clip_x1);
            thumb_px(ox, oy, 12, i, 1, clip_x0, clip_x1);
        }
        thumb_line(ox, oy, 12, 12, 19, 5, 1, clip_x0, clip_x1);
        thumb_line(ox, oy, 12, 12, 20, 8, 1, clip_x0, clip_x1);
        thumb_px(ox, oy, 16, 8, 1, clip_x0, clip_x1);
        thumb_px(ox, oy, 17, 8, 1, clip_x0, clip_x1);
        thumb_px(ox, oy, 16, 9, 1, clip_x0, clip_x1);
        thumb_px(ox, oy, 7, 15, 1, clip_x0, clip_x1);
        thumb_px(ox, oy, 8, 15, 1, clip_x0, clip_x1);
        break;
    }
    case SOFLE_OLED_PAGE_HELIX: {
        for (int y = 2; y < 22; y++) {
            uint8_t a = (uint8_t)((y * 2 + (int)(phase * 3U)) & 31);
            int s = (sin32[a] * 7) / 12;
            int x1 = 12 + s;
            int x2 = 12 - s;
            thumb_px(ox, oy, x1, y, 1, clip_x0, clip_x1);
            thumb_px(ox, oy, x1 + 1, y, 1, clip_x0, clip_x1);
            thumb_px(ox, oy, x2, y, 1, clip_x0, clip_x1);
            thumb_px(ox, oy, x2 - 1, y, 1, clip_x0, clip_x1);
            if ((y % 4) == 0) {
                thumb_line(ox, oy, x1, y, x2, y, 1, clip_x0, clip_x1);
            }
        }
        break;
    }
    case SOFLE_OLED_PAGE_CUBE: {
        static const int8_t v[6][2] = {{12, 2}, {21, 7}, {21, 17}, {12, 22}, {3, 17}, {3, 7}};
        for (int i = 0; i < 6; i++) {
            int j = (i + 1) % 6;
            thumb_line(ox, oy, v[i][0], v[i][1], v[j][0], v[j][1], 1, clip_x0, clip_x1);
        }
        thumb_line(ox, oy, 12, 12, 12, 22, 1, clip_x0, clip_x1);
        thumb_line(ox, oy, 12, 12, 3, 7, 1, clip_x0, clip_x1);
        thumb_line(ox, oy, 12, 12, 21, 7, 1, clip_x0, clip_x1);
        thumb_px(ox, oy, 12, 6, 1, clip_x0, clip_x1);
        thumb_px(ox, oy, 12, 9, 1, clip_x0, clip_x1);
        break;
    }
    case SOFLE_OLED_PAGE_GRID: {
        static const uint8_t sun_half[9] = {0, 2, 4, 5, 5, 0, 5, 0, 4};
        for (int i = 0; i < 9; i++) {
            int y = 2 + i;
            int h = sun_half[i];
            if (h > 0) {
                for (int x = 12 - h; x <= 12 + h; x++) {
                    thumb_px(ox, oy, x, y, 1, clip_x0, clip_x1);
                }
            }
        }
        thumb_line(ox, oy, 0, 12, 23, 12, 1, clip_x0, clip_x1);
        static const uint8_t rays[5] = {0, 6, 12, 18, 23};
        for (int i = 0; i < 5; i++) {
            thumb_line(ox, oy, 12, 12, rays[i], 23, 1, clip_x0, clip_x1);
        }
        thumb_line(ox, oy, 0, 15, 23, 15, 1, clip_x0, clip_x1);
        thumb_line(ox, oy, 0, 18, 23, 18, 1, clip_x0, clip_x1);
        thumb_line(ox, oy, 0, 22, 23, 22, 1, clip_x0, clip_x1);
        break;
    }
    case SOFLE_OLED_PAGE_GLOBE: {
        for (int dy = -6; dy <= 6; dy++) {
            for (int dx = -6; dx <= 6; dx++) {
                int d2 = dx * dx + dy * dy;
                if (d2 <= 36) {
                    if (d2 >= 26 || (dx + dy) < 0 || (((dx + dy) & 1) == 0)) {
                        thumb_px(ox, oy, 12 + dx, 12 + dy, 1, clip_x0, clip_x1);
                    }
                }
            }
        }
        for (int i = 0; i < 32; i++) {
            int cv = sin32[(i + 8) & 31];
            int sv = sin32[i];
            int rx = (11 * cv) / 12;
            int ry = (4 * sv) / 12;
            int tx = (rx * 9 - ry * 4) / 10;
            int ty = (rx * 4 + ry * 9) / 10;
            if (ry >= 0 || (tx * tx + ty * ty) > 38) {
                thumb_px(ox, oy, 12 + tx, 12 + ty, 1, clip_x0, clip_x1);
            }
        }
        break;
    }
    case SOFLE_OLED_PAGE_EYES: {
        thumb_line(ox, oy, 2, 7, 21, 11, 1, clip_x0, clip_x1);
        thumb_line(ox, oy, 2, 8, 21, 12, 1, clip_x0, clip_x1);
        thumb_line(ox, oy, 2, 7, 5, 16, 1, clip_x0, clip_x1);
        thumb_line(ox, oy, 21, 11, 18, 18, 1, clip_x0, clip_x1);
        thumb_line(ox, oy, 5, 16, 18, 18, 1, clip_x0, clip_x1);
        for (int y = 10; y < 16; y++) {
            for (int x = 10; x < 15; x++) {
                thumb_px(ox, oy, x, y, 1, clip_x0, clip_x1);
            }
        }
        thumb_px(ox, oy, 11, 11, 0, clip_x0, clip_x1);
        break;
    }
    case SOFLE_OLED_PAGE_WALK: {
        static const char *const art[11] = {
            "............#..#........",
            "...........######.......",
            "..........##.##.##......",
            "....#.....#######.......",
            "...#......######........",
            "....############........",
            ".....###########........",
            ".....##########.........",
            ".....##.....##..........",
            "....##.......##.........",
            "...##.........##........",
        };
        thumb_sprite(ox, oy, 6, art, 11, clip_x0, clip_x1);
        thumb_line(ox, oy, 0, 10, 2, 10, 1, clip_x0, clip_x1);
        thumb_line(ox, oy, 0, 13, 3, 13, 1, clip_x0, clip_x1);
        for (int x = 0; x < 24; x += 2) {
            thumb_px(ox, oy, x, 19, 1, clip_x0, clip_x1);
        }
        break;
    }
    case SOFLE_OLED_PAGE_FISH: {
        static const char *const art[11] = {
            ".................#......",
            "................#.#.....",
            ".................#......",
            ".............#..........",
            "......####..............",
            "....########....#.......",
            "..##########..###.......",
            ".####.###########.......",
            "..##########..###.......",
            "....########....#.......",
            "......####..............",
        };
        thumb_sprite(ox, oy, 6, art, 11, clip_x0, clip_x1);
        for (int x = 0; x < 24; x++) {
            thumb_px(ox, oy, x, 2 + (((x / 3) & 1) ? 1 : 0), 1, clip_x0, clip_x1);
        }
        break;
    }
    case SOFLE_OLED_PAGE_DUEL: {
        static const char *const art[5] = {
            "..##................##..",
            "..####............####..",
            ".#######........#######.",
            "..####............####..",
            "..##................##..",
        };
        thumb_sprite(ox, oy, 9, art, 5, clip_x0, clip_x1);
        thumb_line(ox, oy, 9, 11, 14, 11, 1, clip_x0, clip_x1);
        thumb_line(ox, oy, 11, 8, 13, 14, 1, clip_x0, clip_x1);
        thumb_line(ox, oy, 13, 8, 11, 14, 1, clip_x0, clip_x1);
        break;
    }
    case SOFLE_OLED_PAGE_WAVE: {
        static const int8_t pts[9][2] = {
            {0, 13}, {4, 13}, {6, 10}, {8, 15}, {10, 4}, {12, 20}, {14, 11}, {16, 13}, {23, 13},
        };
        for (int i = 0; i < 8; i++) {
            thumb_line(ox, oy, pts[i][0], pts[i][1], pts[i + 1][0], pts[i + 1][1], 1, clip_x0,
                       clip_x1);
            thumb_line(ox, oy, pts[i][0], pts[i][1] - 1, pts[i + 1][0], pts[i + 1][1] - 1, 1,
                       clip_x0, clip_x1);
        }
        for (int x = 0; x < 24; x += 3) {
            thumb_px(ox, oy, x, 19, 1, clip_x0, clip_x1);
        }
        break;
    }
    case SOFLE_OLED_PAGE_STRM: {
        static const char *const art[13] = {
            ".........#####..........",
            ".......#########........",
            ".....#############......",
            "....################....",
            "....################....",
            ".....##############.....",
            "............####........",
            "...........####.........",
            "..........######........",
            "............###.........",
            "...........###..........",
            "..........##............",
            ".........#..............",
        };
        thumb_sprite(ox, oy, 4, art, 13, clip_x0, clip_x1);
        thumb_px(ox, oy, 6, 16, 1, clip_x0, clip_x1);
        thumb_px(ox, oy, 5, 18, 1, clip_x0, clip_x1);
        thumb_px(ox, oy, 19, 15, 1, clip_x0, clip_x1);
        thumb_px(ox, oy, 18, 17, 1, clip_x0, clip_x1);
        break;
    }
    case SOFLE_OLED_PAGE_MESH: {
        static const uint8_t r1[24] = {18, 17, 15, 13, 12, 13, 15, 16, 15, 13, 11, 10,
                                       11, 13, 15, 16, 17, 16, 14, 13, 14, 16, 17, 18};
        static const uint8_t r2[24] = {13, 12, 10, 9,  8,  9,  11, 12, 11, 9,  7,  6,
                                       7,  9,  11, 12, 12, 11, 10, 9,  10, 11, 12, 13};
        static const uint8_t r3[24] = {8, 7, 6, 5, 5, 6, 7, 8, 7, 6, 4, 3,
                                       4, 6, 7, 8, 8, 7, 6, 6, 7, 7, 8, 8};
        for (int x = 0; x < 23; x++) {
            thumb_line(ox, oy, x, r1[x], x + 1, r1[x + 1], 1, clip_x0, clip_x1);
            thumb_line(ox, oy, x, r2[x], x + 1, r2[x + 1], 1, clip_x0, clip_x1);
            if ((x & 1) == 0) {
                thumb_px(ox, oy, x, r3[x], 1, clip_x0, clip_x1);
            }
        }
        thumb_line(ox, oy, 9, 22, 12, 20, 1, clip_x0, clip_x1);
        thumb_line(ox, oy, 12, 20, 15, 22, 1, clip_x0, clip_x1);
        break;
    }
    case SOFLE_OLED_PAGE_TRNCH: {
        /* Outer, mid, and vanishing depth frames + 4 perspective wall rails */
        thumb_line(ox, oy, 1, 2, 22, 2, 1, clip_x0, clip_x1);
        thumb_line(ox, oy, 1, 21, 22, 21, 1, clip_x0, clip_x1);
        thumb_line(ox, oy, 1, 2, 1, 21, 1, clip_x0, clip_x1);
        thumb_line(ox, oy, 22, 2, 22, 21, 1, clip_x0, clip_x1);
        thumb_line(ox, oy, 5, 5, 18, 5, 1, clip_x0, clip_x1);
        thumb_line(ox, oy, 5, 18, 18, 18, 1, clip_x0, clip_x1);
        thumb_line(ox, oy, 5, 5, 5, 18, 1, clip_x0, clip_x1);
        thumb_line(ox, oy, 18, 5, 18, 18, 1, clip_x0, clip_x1);
        thumb_line(ox, oy, 9, 9, 14, 9, 1, clip_x0, clip_x1);
        thumb_line(ox, oy, 9, 14, 14, 14, 1, clip_x0, clip_x1);
        thumb_line(ox, oy, 9, 9, 9, 14, 1, clip_x0, clip_x1);
        thumb_line(ox, oy, 14, 9, 14, 14, 1, clip_x0, clip_x1);
        thumb_line(ox, oy, 1, 2, 9, 9, 1, clip_x0, clip_x1);
        thumb_line(ox, oy, 22, 2, 14, 9, 1, clip_x0, clip_x1);
        thumb_line(ox, oy, 1, 21, 9, 14, 1, clip_x0, clip_x1);
        thumb_line(ox, oy, 22, 21, 14, 14, 1, clip_x0, clip_x1);
        thumb_px(ox, oy, 11, 11, 1, clip_x0, clip_x1);
        thumb_px(ox, oy, 12, 11, 1, clip_x0, clip_x1);
        thumb_px(ox, oy, 11, 12, 1, clip_x0, clip_x1);
        thumb_px(ox, oy, 12, 12, 1, clip_x0, clip_x1);
        break;
    }
    case SOFLE_OLED_PAGE_DONUT: {
        for (int dy = -9; dy <= 9; dy++) {
            for (int dx = -9; dx <= 9; dx++) {
                int d2 = dx * dx + dy * dy;
                if (d2 >= 13 && d2 <= 85) {
                    int lit = -(dx + dy);
                    if (lit >= 3 || (lit >= -4 && (((dx ^ dy) & 1) == 0)) || d2 >= 72 || d2 <= 18) {
                        thumb_px(ox, oy, 12 + dx, 12 + dy, 1, clip_x0, clip_x1);
                    }
                }
            }
        }
        break;
    }
    case SOFLE_OLED_PAGE_WARP:
    default: {
        static const char *const art[9] = {
            "......############......",
            "....################....",
            ".....##############.....",
            "..##......####......##..",
            ".###.....######.....###.",
            ".####...########...####.",
            "..###..###.##.###..###..",
            "...##.....####.....##...",
            "...#................#...",
        };
        thumb_line(ox, oy, 1, 1, 4, 5, 1, clip_x0, clip_x1);
        thumb_line(ox, oy, 22, 1, 19, 5, 1, clip_x0, clip_x1);
        thumb_line(ox, oy, 0, 19, 4, 16, 1, clip_x0, clip_x1);
        thumb_line(ox, oy, 23, 19, 19, 16, 1, clip_x0, clip_x1);
        thumb_px(ox, oy, 12, 2, 1, clip_x0, clip_x1);
        thumb_px(ox, oy, 6, 3, 1, clip_x0, clip_x1);
        thumb_px(ox, oy, 18, 3, 1, clip_x0, clip_x1);
        thumb_sprite(ox, oy, 8, art, 9, clip_x0, clip_x1);
        break;
    }
    }
}

/* Cold Boot / Deep-Sleep Wake Splash (3.6s): SOFLE v2.1 + 10-theme thumbnail reel + progress bar */
static void draw_boot_splash_content(int64_t elapsed_ms) {
    if (elapsed_ms < 0) {
        elapsed_ms = 0;
    }
    /* Reach 100% at t = 3120 ms -> hold READY 100% for 260 ms -> 220 ms scanline reveal */
    const int64_t load_ms = OLED_BOOT_SPLASH_MS - 480;
    int pct = (elapsed_ms >= load_ms) ? 100 : (int)((elapsed_ms * 100LL) / load_ms);
    uint32_t anim_f = (uint32_t)(elapsed_ms / OLED_SPLASH_MS);

    /* 1. Top Brand Header (Y=0..25) */
    fb_rect_fill(0, 2, 32, 11, 1);
    fb_px(0, 2, 0);
    fb_px(31, 2, 0);
    fb_px(0, 12, 0);
    fb_px(31, 12, 0);
    fb_text_center(4, "SOFLE", 0);

    /* Crisp compact "V2.1" left + inverted L/R badge right (4px breathing room) */
    fb_char(0, 16, 'V', 1);
    fb_char(6, 16, '2', 1);
    fb_char(11, 16, '.', 1);
    fb_char(16, 16, '1', 1);
    fb_rect_fill(25, 15, 7, 9, 1);
    fb_px(25, 15, 0);
    fb_px(31, 15, 0);
    fb_px(25, 23, 0);
    fb_px(31, 23, 0);
    fb_char(26, 16, IS_LEFT_HALF ? 'L' : 'R', 0);

    for (int x = 0; x < VIRT_W; x += 2) {
        fb_px(x, 25, 1);
    }

    /* 2. Framed Theme Thumbnail Showcase (Y=28..81): Left = P1..P10, Right = P11..P20 */
    fb_rect_outline(1, 28, 30, 54, 1);
    fb_px(1, 28, 0);
    fb_px(30, 28, 0);
    fb_px(1, 81, 0);
    fb_px(30, 81, 0);
    fb_px(2, 29, 1);
    fb_px(29, 29, 1);
    fb_px(2, 80, 1);
    fb_px(29, 80, 1);

    int idx = 0;
    int slide_x = 0;
    if (elapsed_ms < 220) {
        idx = 0;
        slide_x = (int)(((220 - elapsed_ms) * 16LL) / 220);
    } else {
        int64_t reel_ms = elapsed_ms - 220;
        const int64_t slot_ms = 290;
        idx = (int)(reel_ms / slot_ms);
        if (idx > 9) {
            idx = 9;
        }
        int64_t in_slot = reel_ms - (int64_t)idx * slot_ms;
        if (in_slot < 55 && idx > 0) {
            slide_x = (int)(((55 - in_slot) * 12LL) / 55);
        }
    }

    uint8_t page_id = (uint8_t)(IS_LEFT_HALF ? idx : (10 + idx));
    draw_theme_thumb_24x24(4 + slide_x, 32, page_id, anim_f, 3, 29);

    /* 10-step filmstrip index dots (Y=58..61) */
    for (int i = 0; i < 10; i++) {
        int dx = 2 + i * 3;
        if (i == idx) {
            fb_rect_fill(dx, 58, 2, 4, 1);
        } else if (i < idx) {
            fb_rect_fill(dx, 60, 2, 2, 1);
        } else {
            fb_px(dx, 61, 1);
        }
    }

    fb_hline(3, 65, 26, 1);
    fb_text_center(69, oled_thumb_names[page_id], 1);

    /* 3. Boot Stage Label + Precision Progress Bar + Percentage (Y=86..123) */
    const char *stage = (pct >= 100) ? "READY" : ((pct >= 45) ? "SYNC" : "BOOT");
    fb_text_center(86, stage, 1);

    /* Quarter ticks above & below bar */
    fb_px(8, 96, 1);
    fb_px(15, 96, 1);
    fb_px(23, 96, 1);
    fb_px(8, 108, 1);
    fb_px(15, 108, 1);
    fb_px(23, 108, 1);

    /* Rounded progress bar bezel (X=1..30, Y=98..106) */
    fb_rect_outline(1, 98, 30, 9, 1);
    fb_px(1, 98, 0);
    fb_px(30, 98, 0);
    fb_px(1, 106, 0);
    fb_px(30, 106, 0);

    int fill_w = (pct * 26 + 50) / 100;
    for (int fx = 0; fx < fill_w; fx++) {
        for (int fy = 0; fy < 5; fy++) {
            uint8_t on = 1;
            if (fx < fill_w - 2 && (((fx + fy - (int)anim_f) % 5 + 5) % 5 == 0)) {
                on = 0;
            }
            fb_px(3 + fx, 100 + fy, on);
        }
    }

    if (pct >= 100) {
        fb_rect_fill(2, 113, 28, 11, 1);
        fb_px(2, 113, 0);
        fb_px(29, 113, 0);
        fb_px(2, 123, 0);
        fb_px(29, 123, 0);
        fb_text_center(115, "100%", 0);
    } else {
        char pbuf[8];
        snprintf(pbuf, sizeof(pbuf), "%d%%", pct);
        fb_text_center(115, pbuf, 1);
    }
}

/* Shallow-Sleep Wake Splash (1.05s): CRT beam snap -> Lightning HUD + target page reticle */
static void draw_wake_splash_content(int64_t elapsed_ms) {
    if (elapsed_ms < 0) {
        elapsed_ms = 0;
    }
    uint32_t anim_f = (uint32_t)(elapsed_ms / OLED_SPLASH_MS);

    /* Phase 1 (0..200ms): CRT horizontal beam snapping open vertically */
    if (elapsed_ms < 200) {
        int half_h = MAX(1, (int)((elapsed_ms * 60LL) / 200));
        int y_top = MAX(2, 64 - half_h);
        int y_bot = MIN(125, 64 + half_h);
        fb_hline(0, y_top, VIRT_W, 1);
        fb_hline(0, y_bot, VIRT_W, 1);
        if (half_h <= 10) {
            fb_rect_fill(2, y_top, 28, y_bot - y_top + 1, 1);
        } else {
            if (anim_f & 1U) {
                fb_hline(4, y_top + 2, 24, 1);
                fb_hline(4, y_bot - 2, 24, 1);
            }
            fb_text_center(60, "WAKE", 1);
        }
        return;
    }

    /* Phase 2 (200..820ms): Kinetic Lightning HUD + Target Theme Reticle + Fast Comet Bar */
    static const char *const bolt[10] = {
        ".....####.",
        "....####..",
        "...####...",
        "..######..",
        ".########.",
        ".....###..",
        "....###...",
        "...###....",
        "..##......",
        ".#........",
    };
    for (int r = 0; r < 10; r++) {
        for (int c = 0; bolt[r][c] != '\0'; c++) {
            if (bolt[r][c] == '#') {
                fb_px(11 + c, 5 + r, 1);
            }
        }
    }
    int wing_o = (int)(anim_f % 3U);
    fb_hline(2 + wing_o, 9, 5, 1);
    fb_hline(25 - wing_o, 9, 5, 1);
    fb_text_center(19, "WAKE", 1);

    /* 4 Corner L-Brackets around Target Page Thumbnail (X=1..30, Y=31..78) */
    for (int k = 0; k < 6; k++) {
        fb_px(1 + k, 31, 1);
        fb_px(1, 31 + k, 1);
        fb_px(30 - k, 31, 1);
        fb_px(30, 31 + k, 1);
        fb_px(1 + k, 78, 1);
        fb_px(1, 78 - k, 1);
        fb_px(30 - k, 78, 1);
        fb_px(30, 78 - k, 1);
    }

    uint8_t target_p = ost.page % SOFLE_OLED_PAGE_COUNT;
    draw_theme_thumb_24x24(4, 35, target_p, anim_f, 3, 29);
    fb_text_center(65, oled_thumb_names[target_p], 1);

    /* Slim fast-racing comet progress bar (Y=86..92) */
    int pct = (int)(((elapsed_ms - 180) * 100LL) / 640);
    if (pct < 0) {
        pct = 0;
    } else if (pct > 100) {
        pct = 100;
    }
    fb_rect_outline(1, 86, 30, 7, 1);
    int fill_w = (pct * 26 + 50) / 100;
    if (fill_w > 0) {
        fb_rect_fill(3, 88, fill_w, 3, 1);
        if (fill_w < 26) {
            fb_px(3 + fill_w, 89, 1);
        }
    }

    /* Animated horizontal chevron sweep (Y=98..104) */
    static const char *const chevrons[4] = {">  ", ">> ", ">>>", " >>"};
    fb_text_center(98, chevrons[anim_f & 3U], 1);

    /* Live battery readout footer (Y=112..118) */
    char bbuf[8];
    snprintf(bbuf, sizeof(bbuf), "%c%u%%", IS_LEFT_HALF ? 'L' : 'R', (unsigned)ost.batt_local);
    fb_text_center(112, bbuf, 1);
}

/* Top-to-bottom bright laser scan reveal over live screen (final 220ms of Boot Splash) */
static void apply_boot_scan_reveal(int64_t wipe_elapsed_ms, int64_t wipe_total_ms) {
    int y_scan = (int)((wipe_elapsed_ms * (int64_t)VIRT_H) / wipe_total_ms);
    if (y_scan < 0) {
        y_scan = 0;
    }
    if (y_scan >= VIRT_H) {
        return;
    }
    /* Below scan beam: dark backdrop with subtle receding tech dots */
    for (int y = y_scan + 2; y < VIRT_H; y++) {
        for (int x = 0; x < VIRT_W; x++) {
            vfb[y][x] = ((x % 4 == 0) && (y % 4 == 0)) ? 1 : 0;
        }
    }
    /* Crisp 2px glowing scan beam */
    fb_hline(0, y_scan, VIRT_W, 1);
    if (y_scan + 1 < VIRT_H) {
        fb_hline(0, y_scan + 1, VIRT_W, 1);
    }
}

/* Center-out visor iris reveal over live screen (final 230ms of Shallow-Wake Splash) */
static void apply_wake_visor_reveal(int64_t wipe_elapsed_ms, int64_t wipe_total_ms) {
    int half = (int)((wipe_elapsed_ms * 64LL) / wipe_total_ms);
    int y0 = 64 - half;
    int y1 = 64 + half;
    if (y0 > 0) {
        fb_rect_fill(0, 0, VIRT_W, y0, 0);
        fb_hline(0, y0, VIRT_W, 1);
    }
    if (y1 < VIRT_H - 1) {
        fb_rect_fill(0, y1 + 1, VIRT_W, VIRT_H - 1 - y1, 0);
        fb_hline(0, y1, VIRT_W, 1);
    }
}

/* ============================================================================
 * Adaptive OLED Refresh Rate Control
 * ============================================================================ */
static struct k_timer oled_timer;

/* Determine whether OLED needs crisp 8 FPS or can safely downshift to ~1.6 FPS */
static bool oled_needs_fast_fps_locked(int64_t now) {
    /* Active toast popup, milestone spectacle, or special-key emote always renders fast */
    if (now < ost.toast_until_ms && ost.toast_l1[0] != '\0') {
        return true;
    }
    if (ost.milestone_kind != OLED_MS_NONE && now < ost.milestone_until_ms) {
        return true;
    }
    if (oled_active_fx_locked(now) != OLED_FX_NONE) {
        return true;
    }
#if IS_CENTRAL_HALF
    /* Flush any debounced dual-screen reactive event promptly */
    if (ost.link_sync_dirty) {
        return true;
    }
#endif
    /* On USB keep ambient animation pages silky 8 FPS; on battery downshift after 15s idle */
    bool active_recent =
        ost.usb_powered || (ost.last_activity_ms > 0 && (now - ost.last_activity_ms) < 15000);

    if (ost.page == SOFLE_OLED_PAGE_DASH || ost.page == SOFLE_OLED_PAGE_MTRX ||
        ost.page == SOFLE_OLED_PAGE_RADR || ost.page == SOFLE_OLED_PAGE_HELIX ||
        ost.page == SOFLE_OLED_PAGE_CUBE || ost.page == SOFLE_OLED_PAGE_GRID ||
        ost.page == SOFLE_OLED_PAGE_GLOBE) {
        return active_recent;
    }
    if (ost.page == SOFLE_OLED_PAGE_EYES && ost.eye_mood != 4) {
        return true;
    }
    if (ost.page == SOFLE_OLED_PAGE_WALK) {
        return !oled_walk_is_sleeping_locked(now);
    }
    if (ost.page == SOFLE_OLED_PAGE_FISH) {
        return (ost.pet_dash || !oled_fish_is_idle_locked(now));
    }
    if (ost.page == SOFLE_OLED_PAGE_DUEL) {
        return (ost.pet_dash || ost.duel_hit_ttl > 0 || !oled_duel_is_standby_locked(now));
    }
    if (ost.page == SOFLE_OLED_PAGE_WAVE || ost.page == SOFLE_OLED_PAGE_MESH ||
        ost.page == SOFLE_OLED_PAGE_TRNCH || ost.page == SOFLE_OLED_PAGE_DONUT ||
        ost.page == SOFLE_OLED_PAGE_WARP) {
        return (ost.pet_dash || ost.eye_mood > 0 || ost.trench_roll_q != 0 || active_recent);
    }
    if (ost.page == SOFLE_OLED_PAGE_STRM) {
        return (ost.eye_mood > 0 || ost.pet_dash || ost.storm_flash_ttl > 0);
    }
    /* Recent keypress within 5 seconds */
    if (ost.last_key_ms > 0 && (now - ost.last_key_ms) < OLED_IDLE_SLOWDOWN_MS) {
        return true;
    }
    /* Luna barking on Caps Lock or actively moving */
    if (ost.page == SOFLE_OLED_PAGE_LUNA && (ost.caps_on || ost.wpm_curr > 0)) {
        return true;
    }
    /* Bongo Cat currently mid-tap */
    if (ost.page == SOFLE_OLED_PAGE_PET && now < ost.bongo_tap_until_ms) {
        return true;
    }
    return false;
}

static void oled_apply_adaptive_fps_locked(int64_t now) {
    if (!atomic_get(&screen_ready) || !ost.awake) {
        return;
    }
    bool in_splash = (ost.splash_kind != OLED_SPLASH_NONE && now < ost.splash_until_ms);
    uint32_t target =
        in_splash ? OLED_SPLASH_MS : (oled_needs_fast_fps_locked(now) ? OLED_FAST_MS : OLED_SLOW_MS);
    if (target != ost.curr_period_ms) {
        ost.curr_period_ms = target;
        uint32_t init_delay =
            (target == OLED_FAST_MS) ? oled_next_edge_delay_ms_locked(now) : target;
        k_timer_start(&oled_timer, K_MSEC(init_delay), K_MSEC(target));
    }
}

/* ============================================================================
 * Periodic UI Render & Real-Time 1-Second WPM Sampling Work
 * ============================================================================ */
static void oled_render_work_fn(struct k_work *work) {
    ARG_UNUSED(work);
    if (!atomic_get(&screen_ready) || !oled_canvas) {
        return;
    }

    int64_t now = k_uptime_get();
    /* Snapshot RGB status BEFORE acquiring oled_lock -> strictly zero nested mutexes */
    struct sofle_rgb_status rs;
    sofle_rgb_get_status(&rs);

    k_mutex_lock(&oled_lock, K_FOREVER);

    if (!ost.awake) {
        k_mutex_unlock(&oled_lock);
        return;
    }

    ost.frame++;

    /* Automatic synced carousel across all 12 OLED effects while awake */
    if (ost.last_auto_cycle_ms == 0) {
        ost.last_auto_cycle_ms = now;
    }
    if (ost.last_activity_ms == 0) {
        ost.last_activity_ms = now;
    }
    if (ost.boot_ref_ms == 0) {
        ost.boot_ref_ms = now;
    }
    int64_t cycle_ms = oled_cycle_interval_ms_locked();
    if (ost.auto_cycle && (now - ost.last_auto_cycle_ms) >= cycle_ms) {
#if IS_CENTRAL_HALF
        ost.page = ost.auto_random ? oled_step_random_carousel_locked(now)
                                   : oled_step_carousel_locked(true);
        ost.last_auto_cycle_ms = now;
        oled_reset_linked_page_fx_locked();
        oled_queue_link_sync_locked(now, true, false);
#else
        if (!ost.split_connected) {
            ost.page = ost.auto_random ? oled_pick_random_page_locked(now)
                                       : (uint8_t)((ost.page + 1U) % SOFLE_OLED_PAGE_COUNT);
            ost.last_auto_cycle_ms = now;
            oled_reset_linked_page_fx_locked();
        }
#endif
    }

    oled_step_linked_state_locked(now);

    /* Smooth WPM-scaled phase accumulator for Solo 3D themes (zero jump when WPM shifts) */
    if (ost.page >= SOFLE_OLED_PAGE_HELIX && ost.page <= SOFLE_OLED_PAGE_GLOBE) {
        uint32_t step = 1U + MIN((uint32_t)(ost.wpm_curr / 25U), 3U);
        if (ost.caps_on || oled_active_fx_locked(now) == OLED_FX_CAPS) {
            step += 2U;
        }
        ost.solo3d_phase += step;
    }

    /* Sample WPM every 1000 ms using real uptime (accurate regardless of FPS throttling) */
    if (ost.last_wpm_sample_ms == 0 || (now - ost.last_wpm_sample_ms) >= 1000) {
        ost.last_wpm_sample_ms = now;
#if IS_CENTRAL_HALF
        ost.wpm_curr = zmk_wpm_get_state();
#else
        /* Approximate peripheral hand WPM from taps/sec (5 chars = 1 word -> x12) */
        uint16_t est = ost.keys_this_sec * 12;
        ost.wpm_curr = (uint8_t)MIN(255, est);
        ost.keys_this_sec = 0;
#endif
        if (ost.wpm_curr > ost.wpm_peak) {
            ost.wpm_peak = ost.wpm_curr;
        }
        memmove(&ost.wpm_hist[0], &ost.wpm_hist[1], WPM_HISTORY_LEN - 1);
        ost.wpm_hist[WPM_HISTORY_LEN - 1] = ost.wpm_curr;
    }

    /* Subtle ±1px burn-in pixel shift every 30s */
    int shift_x = ((now / 30000) % 2) ? 1 : 0;

    fb_clear();

    bool splash_active = (ost.splash_kind != OLED_SPLASH_NONE && now < ost.splash_until_ms);
    if (!splash_active && ost.splash_kind != OLED_SPLASH_NONE) {
        ost.splash_kind = OLED_SPLASH_NONE;
    }

    int64_t splash_elapsed = splash_active ? (now - ost.splash_start_ms) : 0;
    bool boot_wipe = splash_active && (ost.splash_kind == OLED_SPLASH_BOOT) &&
                     (splash_elapsed >= (OLED_BOOT_SPLASH_MS - 220));
    bool wake_wipe = splash_active && (ost.splash_kind == OLED_SPLASH_WAKE) &&
                     (splash_elapsed >= (OLED_WAKE_SPLASH_MS - 230));

    if (splash_active && !boot_wipe && !wake_wipe) {
        if (ost.splash_kind == OLED_SPLASH_BOOT) {
            draw_boot_splash_content(splash_elapsed);
        } else {
            draw_wake_splash_content(splash_elapsed);
        }
    } else {
        draw_top_bar(shift_x, now, &rs);

        if (ost.milestone_kind != OLED_MS_NONE && now < ost.milestone_until_ms) {
            draw_milestone_overlay(now);
        } else {
            ost.milestone_kind = OLED_MS_NONE;
            switch (ost.page) {
            case SOFLE_OLED_PAGE_PET:
                draw_page_pet(now);
                break;
            case SOFLE_OLED_PAGE_WPM:
                draw_page_wpm();
                break;
            case SOFLE_OLED_PAGE_DASH:
                draw_page_dashboard(now, &rs);
                break;
            case SOFLE_OLED_PAGE_LUNA:
                draw_page_luna(now);
                break;
            case SOFLE_OLED_PAGE_MTRX:
                draw_page_matrix(now);
                break;
            case SOFLE_OLED_PAGE_RADR:
                draw_page_radar(now);
                break;
            case SOFLE_OLED_PAGE_HELIX:
                draw_page_helix(now);
                break;
            case SOFLE_OLED_PAGE_CUBE:
                draw_page_cube(now);
                break;
            case SOFLE_OLED_PAGE_GRID:
                draw_page_grid(now);
                break;
            case SOFLE_OLED_PAGE_GLOBE:
                draw_page_globe(now);
                break;
            case SOFLE_OLED_PAGE_EYES:
                draw_page_eyes(now);
                break;
            case SOFLE_OLED_PAGE_WALK:
                draw_page_walk(now);
                break;
            case SOFLE_OLED_PAGE_FISH:
                draw_page_fish(now);
                break;
            case SOFLE_OLED_PAGE_DUEL:
                draw_page_duel(now);
                break;
            case SOFLE_OLED_PAGE_WAVE:
                draw_page_wave(now);
                break;
            case SOFLE_OLED_PAGE_STRM:
                draw_page_storm(now);
                break;
            case SOFLE_OLED_PAGE_MESH:
                draw_page_mesh(now);
                break;
            case SOFLE_OLED_PAGE_TRNCH:
                draw_page_trench(now);
                break;
            case SOFLE_OLED_PAGE_DONUT:
                draw_page_donut(now);
                break;
            case SOFLE_OLED_PAGE_WARP:
            default:
                draw_page_warp(now);
                break;
            }
        }

        draw_footer(ost.page, now);

        if (boot_wipe) {
            apply_boot_scan_reveal(splash_elapsed - (OLED_BOOT_SPLASH_MS - 220), 220);
        } else if (wake_wipe) {
            apply_wake_visor_reveal(splash_elapsed - (OLED_WAKE_SPLASH_MS - 230), 230);
        } else if (now < ost.toast_until_ms && ost.toast_l1[0] != '\0') {
            draw_toast_overlay();
        }
    }

    /* Copy VFB into LVGL buffer inside lock, then unlock BEFORE lv_obj_invalidate()
     * so rapid keypresses / CAPS Lock on the main thread NEVER contend with LVGL! */
    lv_draw_buf_t *dbuf = lv_canvas_get_draw_buf(oled_canvas);
    if (dbuf && dbuf->data) {
        const uint32_t stride = dbuf->header.stride;
        uint8_t *dst = dbuf->data;
        for (int vy = 0; vy < VIRT_H; vy++) {
            for (int vx = 0; vx < VIRT_W; vx++) {
                int px, py;
#if IS_ENABLED(CONFIG_SOFLE_OLED_ROTATE_270)
                px = (PHYS_W - 1) - vy;
                py = vx;
#else
                px = vy;
                py = (PHYS_H - 1) - vx;
#endif
                dst[py * stride + px] = vfb[vy][vx] ? 0x00 : 0xFF;
            }
        }
    }
    oled_apply_adaptive_fps_locked(now);

    k_mutex_unlock(&oled_lock);

    lv_obj_invalidate(oled_canvas);
}

static K_WORK_DEFINE(oled_render_work, oled_render_work_fn);

static void oled_timer_cb(struct k_timer *timer) {
    k_work_submit_to_queue(zmk_display_work_q(), &oled_render_work);
}

static K_TIMER_DEFINE(oled_timer, oled_timer_cb, NULL);

/* ============================================================================
 * Public Hooks (called by RGB engine & behavior)
 * ============================================================================ */
void sofle_oled_notify_toast(const char *line1, const char *line2) {
    int64_t now = k_uptime_get();
    k_mutex_lock(&oled_lock, K_FOREVER);
    snprintf(ost.toast_l1, sizeof(ost.toast_l1), "%.5s", line1 ? line1 : "");
    snprintf(ost.toast_l2, sizeof(ost.toast_l2), "%.5s", line2 ? line2 : "");
    ost.toast_os = -1;
    ost.toast_until_ms = now + TOAST_RGB_MS;
    bool awake = ost.awake;
    oled_apply_adaptive_fps_locked(now);
    k_mutex_unlock(&oled_lock);

    if (atomic_get(&screen_ready) && awake) {
        k_work_submit_to_queue(zmk_display_work_q(), &oled_render_work);
    }
}

void sofle_oled_notify_system(const char *line1, const char *line2) {
    int64_t now = k_uptime_get();
    k_mutex_lock(&oled_lock, K_FOREVER);
    ost.splash_kind = OLED_SPLASH_NONE;
    ost.splash_until_ms = 0;
    ost.milestone_kind = OLED_MS_NONE;
    ost.milestone_until_ms = 0;
    ost.last_activity_ms = now;
    snprintf(ost.toast_l1, sizeof(ost.toast_l1), "%.5s", line1 ? line1 : "");
    snprintf(ost.toast_l2, sizeof(ost.toast_l2), "%.5s", line2 ? line2 : "");
    ost.toast_os = -1;
    ost.toast_until_ms = now + 1200;
    bool awake = ost.awake;
    oled_apply_adaptive_fps_locked(now);
    k_mutex_unlock(&oled_lock);

    if (atomic_get(&screen_ready) && awake) {
        k_work_submit_to_queue(zmk_display_work_q(), &oled_render_work);
    }
}

void sofle_oled_flush_nvs_now(void) {
    oled_flush_save_if_pending(true);
}

uint8_t sofle_oled_get_page(void) {
    uint8_t p;
    k_mutex_lock(&oled_lock, K_FOREVER);
    p = ost.page;
    k_mutex_unlock(&oled_lock);
    return p;
}

static bool sofle_oled_set_page_locked(uint8_t page, int64_t now) {
    page %= SOFLE_OLED_PAGE_COUNT;
    if (ost.page != page) {
        oled_reset_linked_page_fx_locked();
    }
    ost.milestone_kind = OLED_MS_NONE;
    ost.splash_kind = OLED_SPLASH_NONE;
    ost.splash_until_ms = 0;
    ost.page = page;
    snprintf(ost.toast_l1, sizeof(ost.toast_l1), "PAGE");
    snprintf(ost.toast_l2, sizeof(ost.toast_l2), "%s", oled_page_labels[page]);
    ost.toast_os = -1;
    ost.toast_until_ms = now + TOAST_BRIEF_MS;
    oled_apply_adaptive_fps_locked(now);
    return ost.awake;
}

void sofle_oled_set_page(uint8_t page) {
    int64_t now = k_uptime_get();
    k_mutex_lock(&oled_lock, K_FOREVER);
    bool awake = sofle_oled_set_page_locked(page, now);
    k_mutex_unlock(&oled_lock);

    if (atomic_get(&screen_ready) && awake) {
        k_work_submit_to_queue(zmk_display_work_q(), &oled_render_work);
    }
}

void sofle_oled_sync_peer(void) {
#if IS_CENTRAL_HALF
    int64_t now = k_uptime_get();
    k_mutex_lock(&oled_lock, K_FOREVER);
    ost.link_sync_dirty = false;
    oled_queue_link_sync_locked(now, true, false);
    oled_queue_meta_sync_locked(0, false, true);
    k_mutex_unlock(&oled_lock);
#endif
}

void sofle_oled_note_peer_activity(void) {
    int64_t now = k_uptime_get();
    k_mutex_lock(&oled_lock, K_FOREVER);
    ost.last_activity_ms = now;
    bool awake = ost.awake;
    k_mutex_unlock(&oled_lock);
    if (atomic_get(&screen_ready) && awake) {
        k_work_submit_to_queue(zmk_display_work_q(), &oled_render_work);
    }
}

void sofle_oled_set_peer_battery(uint8_t pct, bool valid) {
    k_mutex_lock(&oled_lock, K_FOREVER);
    if (valid && pct > 0 && pct <= 100) {
        ost.batt_remote = pct;
        ost.batt_remote_valid = true;
    } else if (!valid) {
        ost.batt_remote = 0;
        ost.batt_remote_valid = false;
    }
    k_mutex_unlock(&oled_lock);
}

/* ============================================================================
 * ZMK Event Listeners for Real-Time OLED Updates
 * ============================================================================ */
static int oled_event_listener(const zmk_event_t *eh) {
    int64_t now = k_uptime_get();

    k_mutex_lock(&oled_lock, K_FOREVER);

    const struct zmk_activity_state_changed *act = as_zmk_activity_state_changed(eh);
    if (act) {
        bool was_awake = ost.awake;
        bool is_awake = (act->state == ZMK_ACTIVITY_ACTIVE);
        ost.awake = is_awake;
        if (is_awake && atomic_get(&screen_ready)) {
            /* Keep ost.last_auto_cycle_ms intact across shallow sleep (IDLE) so the
             * auto-cycle countdown never resets to 0% on wake (and advances immediately
             * if a full interval elapsed while screen was blanked). */
            ost.last_activity_ms = now;
            ost.prev_step_tick = 0xFFFFU;
            if (!was_awake) {
                /* Waking from shallow sleep (IDLE -> ACTIVE): play snappy 1.05s wake splash */
                ost.splash_kind = OLED_SPLASH_WAKE;
                ost.splash_start_ms = now;
                ost.splash_until_ms = now + OLED_WAKE_SPLASH_MS;
                ost.curr_period_ms = OLED_SPLASH_MS;
                k_timer_start(&oled_timer, K_MSEC(OLED_SPLASH_MS), K_MSEC(OLED_SPLASH_MS));
            } else {
                ost.curr_period_ms = OLED_FAST_MS;
                uint32_t align_d = oled_next_edge_delay_ms_locked(now);
                k_timer_start(&oled_timer, K_MSEC(align_d), K_MSEC(OLED_FAST_MS));
            }
            k_work_submit_to_queue(zmk_display_work_q(), &oled_render_work);
#if IS_CENTRAL_HALF
            if (oled_is_linked_page(ost.page)) {
                ost.link_sync_dirty = false;
                oled_queue_link_sync_locked(now, true, false);
            }
#endif
        } else {
            ost.splash_kind = OLED_SPLASH_NONE;
            ost.splash_until_ms = 0;
            k_timer_stop(&oled_timer);
        }
        k_mutex_unlock(&oled_lock);
        if (!is_awake) {
            /* Flush synchronously on SLEEP before sys_poweroff(); async on IDLE */
            oled_flush_save_if_pending(act->state == ZMK_ACTIVITY_SLEEP);
        }
        return 0;
    }

    const struct zmk_position_state_changed *pos = as_zmk_position_state_changed(eh);
    if (pos && pos->state) {
        ost.key_count++;
        if (ost.key_count >= OLED_KEY_COUNT_LIMIT) {
            ost.key_count = 0U;
        }
        ost.keys_this_sec++;
        ost.last_key_ms = now;
        ost.last_activity_ms = now;
        ost.bongo_tap_toggle ^= 1;
        ost.bongo_tap_until_ms = now + 220;

#if IS_CENTRAL_HALF
        /* Dual-screen reactive interactions with anti-thrash cooldown so fast alternating
         * typing never outruns BLE split sync or causes cross-eyed ("斗鸡眼") L/R skew. */
        bool typed_left = pos_is_left_half(pos->position);
        uint8_t want_gaze = typed_left ? 1 : 2;
        bool trigger_sync = false;
        int64_t react_age = now - ost.last_link_react_ms;

        if (ost.page == SOFLE_OLED_PAGE_EYES) {
            ost.gaze_lock_until = now + 2400;
            if (want_gaze != ost.eye_gaze && react_age >= 650) {
                ost.eye_gaze = want_gaze;
                ost.last_link_react_ms = now;
                trigger_sync = true;
            }
        } else if (ost.page == SOFLE_OLED_PAGE_WALK) {
            if (ost.eye_mood != 0) {
                ost.eye_mood = 0;
                ost.last_link_react_ms = now;
                trigger_sync = true;
            } else if (react_age >= 1200) {
                bool prev_dir = ost.pet_dir_left;
                if (typed_left && ost.pet_world_x > 26) {
                    ost.pet_dir_left = true;
                } else if (!typed_left && ost.pet_world_x < 22) {
                    ost.pet_dir_left = false;
                }
                if (ost.pet_dir_left != prev_dir) {
                    ost.last_link_react_ms = now;
                    trigger_sync = true;
                }
            }
        } else if (ost.page == SOFLE_OLED_PAGE_FISH) {
            /* Drop pixel food crumb gently with cooldown; never reset an active falling crumb */
            if (!ost.pet_dash && react_age >= 900) {
                ost.eye_gaze = want_gaze;
                if (typed_left && ost.pet_world_x > 20) {
                    ost.pet_dir_left = true;
                } else if (!typed_left && ost.pet_world_x < 34) {
                    ost.pet_dir_left = false;
                }
                ost.pet_dash = true;
                ost.food_y = 46;
                ost.last_link_react_ms = now;
                trigger_sync = true;
            }
        } else if (ost.page == SOFLE_OLED_PAGE_DUEL) {
            /* Fire cross-screen laser bolt with cooldown so both halves stay locked */
            if (!ost.pet_dash && react_age >= 900) {
                ost.eye_gaze = want_gaze;
                ost.pet_dash = true;
                ost.pet_dir_left = !typed_left;
                ost.pet_world_x = typed_left ? 13 : 50;
                ost.last_link_react_ms = now;
                trigger_sync = true;
            }
        } else if (ost.page == SOFLE_OLED_PAGE_WAVE) {
            /* Launch traveling energy pulse wave with cooldown */
            if (!ost.pet_dash && react_age >= 900) {
                ost.eye_gaze = want_gaze;
                ost.pet_dash = true;
                ost.pet_dir_left = !typed_left;
                ost.pet_world_x = typed_left ? 0 : 67;
                ost.last_link_react_ms = now;
                trigger_sync = true;
            }
        } else if (ost.page == SOFLE_OLED_PAGE_MESH) {
            /* Orbit 3D contour terrain toward typing hand + launch traveling topographic uplift */
            ost.gaze_lock_until = now + 2200;
            if (want_gaze != ost.eye_gaze && react_age >= 650) {
                ost.eye_gaze = want_gaze;
                ost.last_link_react_ms = now;
                trigger_sync = true;
            }
            if (!ost.pet_dash && react_age >= 850) {
                ost.pet_dash = true;
                ost.pet_dir_left = !typed_left;
                ost.pet_world_x = typed_left ? 8 : 60;
                ost.last_link_react_ms = now;
                trigger_sync = true;
            }
        } else if (ost.page == SOFLE_OLED_PAGE_TRNCH || ost.page == SOFLE_OLED_PAGE_WARP) {
            /* Smoothly bank corridor roll / yaw warp vanishing point toward active typing hand */
            ost.gaze_lock_until = now + 2200;
            if (want_gaze != ost.eye_gaze && react_age >= 650) {
                ost.eye_gaze = want_gaze;
                ost.last_link_react_ms = now;
                trigger_sync = true;
            }
        } else if (ost.page == SOFLE_OLED_PAGE_DONUT) {
            /* Steer torus spin direction toward active typing hand with anti-thrash cooldown */
            if (typed_left != ost.pet_dir_left && react_age >= 900) {
                ost.pet_dir_left = typed_left;
                ost.last_link_react_ms = now;
                trigger_sync = true;
            }
        }

        if (oled_is_linked_page(ost.page) && trigger_sync) {
            if ((now - ost.last_link_sync_ms) >= 200) {
                ost.link_sync_dirty = false;
                oled_queue_link_sync_locked(now, true, false);
            } else {
                ost.link_sync_dirty = true;
            }
        }
#endif

        /* Dual-screen 1.0s text-free full-stage easter egg every 1000 keypresses (8 random non-repeating spectacles) */
        bool milestone_hit = false;
#if IS_CENTRAL_HALF
        if ((ost.key_count % 1000U) == 0U) {
            uint8_t kind = oled_pick_milestone_egg_locked(now);
            ost.milestone_kind = kind;
            ost.milestone_start_ms = now;
            ost.milestone_until_ms = now + MILESTONE_FX_MS;
            oled_queue_milestone_sync_locked(kind);
            milestone_hit = true;
        }
#else
        if (!ost.split_connected && (ost.key_count % 1000U) == 0U) {
            uint8_t kind = oled_pick_milestone_egg_locked(now);
            ost.milestone_kind = kind;
            ost.milestone_start_ms = now;
            ost.milestone_until_ms = now + MILESTONE_FX_MS;
            milestone_hit = true;
        }
#endif
        bool awake = ost.awake;
        /* On dual-screen linked pages let the regular 125ms tick (~62ms mean) draw Left
         * so Left doesn't jump ahead of Right's BLE split packet delivery (~40-60ms). */
        bool submit_now = !oled_is_linked_page(ost.page) || milestone_hit;
        oled_apply_adaptive_fps_locked(now);
        k_mutex_unlock(&oled_lock);
        if (milestone_hit) {
            /* Checkpoint lifetime key odometer & current auto-cycled page every 1000 keys */
            oled_queue_save();
        }
        if (atomic_get(&screen_ready) && awake && submit_now) {
            k_work_submit_to_queue(zmk_display_work_q(), &oled_render_work);
        }
        return 0;
    }

    const struct zmk_sensor_event *sen = as_zmk_sensor_event(eh);
    if (sen && sen->channel_data_size > 0) {
        int32_t dir = sen->channel_data[0].value.val1;
        bool cw = (dir > 0);
        ost.last_activity_ms = now;
#if IS_CENTRAL_HALF
        /* Layer-aware encoder toast: on ADJUST (layer 3), let srgb_behavior_pressed own BRT/HUE toast */
        if (ost.layer_idx == 3) {
            oled_apply_adaptive_fps_locked(now);
            k_mutex_unlock(&oled_lock);
            return 0;
        }
        if (ost.layer_idx == 1) {
            if (sen->sensor_index == 0) {
                snprintf(ost.toast_l1, sizeof(ost.toast_l1), "DISP");
                snprintf(ost.toast_l2, sizeof(ost.toast_l2), "%s", cw ? "UP +" : "DN -");
            } else {
                snprintf(ost.toast_l1, sizeof(ost.toast_l1), "TRK");
                snprintf(ost.toast_l2, sizeof(ost.toast_l2), "%s", cw ? "NEXT" : "PREV");
            }
        } else if (ost.layer_idx == 2) {
            if (sen->sensor_index == 0) {
                snprintf(ost.toast_l1, sizeof(ost.toast_l1), "VOL");
                snprintf(ost.toast_l2, sizeof(ost.toast_l2), "%s", cw ? "UP +" : "DN -");
            } else {
                snprintf(ost.toast_l1, sizeof(ost.toast_l1), "MOVE");
                snprintf(ost.toast_l2, sizeof(ost.toast_l2), "%s", cw ? "RGT>" : "<LFT");
            }
        } else {
            if (sen->sensor_index == 0) {
                snprintf(ost.toast_l1, sizeof(ost.toast_l1), "VOL");
                snprintf(ost.toast_l2, sizeof(ost.toast_l2), "%s", cw ? "UP +" : "DN -");
            } else {
                snprintf(ost.toast_l1, sizeof(ost.toast_l1), "SCR");
                snprintf(ost.toast_l2, sizeof(ost.toast_l2), "%s", cw ? "UP +" : "DN -");
            }
        }
        ost.toast_os = -1;
        ost.toast_until_ms = now + TOAST_BRIEF_MS;
        bool awake = ost.awake;
        oled_apply_adaptive_fps_locked(now);
        k_mutex_unlock(&oled_lock);
        if (atomic_get(&screen_ready) && awake) {
            k_work_submit_to_queue(zmk_display_work_q(), &oled_render_work);
        }
        return 0;
#else
        /* Peripheral doesn't know Central's active layer; when connected, avoid clobbering synced HUE/BRT toasts */
        bool sc = ost.split_connected;
        bool awake = ost.awake;
        if (!sc) {
            snprintf(ost.toast_l1, sizeof(ost.toast_l1), "SCR");
            snprintf(ost.toast_l2, sizeof(ost.toast_l2), "%s", cw ? "UP +" : "DN -");
            ost.toast_os = -1;
            ost.toast_until_ms = now + TOAST_BRIEF_MS;
        }
        oled_apply_adaptive_fps_locked(now);
        k_mutex_unlock(&oled_lock);
        if (atomic_get(&screen_ready) && awake && !sc) {
            k_work_submit_to_queue(zmk_display_work_q(), &oled_render_work);
        }
        return 0;
#endif
    }

#if IS_CENTRAL_HALF
    const struct zmk_keycode_state_changed *kc = as_zmk_keycode_state_changed(eh);
    if (kc && kc->state && kc->usage_page == HID_USAGE_KEY) {
        uint8_t fx = OLED_FX_NONE;
        switch (kc->keycode) {
        case HID_USAGE_KEY_KEYBOARD_SPACEBAR:
            fx = OLED_FX_SPACE;
            break;
        case HID_USAGE_KEY_KEYBOARD_RETURN_ENTER:
        case HID_USAGE_KEY_KEYPAD_ENTER:
            fx = OLED_FX_ENTER;
            break;
        case HID_USAGE_KEY_KEYBOARD_TAB:
            fx = OLED_FX_TAB;
            break;
        case HID_USAGE_KEY_KEYBOARD_CAPS_LOCK:
            fx = OLED_FX_CAPS;
            break;
        case HID_USAGE_KEY_KEYBOARD_DELETE_BACKSPACE:
        case HID_USAGE_KEY_KEYBOARD_ESCAPE:
            fx = OLED_FX_BSPC;
            break;
        default:
            break;
        }
        if (fx != OLED_FX_NONE) {
            ost.key_fx = fx;
            ost.key_fx_start_ms = now;
            ost.key_fx_until_ms = now + oled_fx_duration_ms(fx);
            ost.last_activity_ms = now;

            /* Immediate dramatic linked-page physics triggers for Enter / Tab / Space / Bspc */
            bool link_kick = false;
            if (fx == OLED_FX_ENTER) {
                if (ost.page == SOFLE_OLED_PAGE_STRM) {
                    ost.eye_mood = 3;
                    ost.storm_flash_ttl = 4;
                    ost.pet_dash = true;
                    ost.pet_dir_left = ((ost.link_tick >> 2) & 1U) != 0U;
                    ost.pet_world_x = ost.pet_dir_left ? 50 : 14;
                    link_kick = true;
                } else if (ost.page == SOFLE_OLED_PAGE_DUEL) {
                    ost.eye_mood = 4;
                    ost.pet_dash = true;
                    ost.pet_dir_left = ((ost.link_tick & 1U) != 0U);
                    ost.pet_world_x = ost.pet_dir_left ? 50 : 13;
                    link_kick = true;
                } else if (ost.page == SOFLE_OLED_PAGE_FISH) {
                    ost.pet_dash = true;
                    ost.food_y = 46;
                    link_kick = true;
                } else if (ost.page == SOFLE_OLED_PAGE_WAVE) {
                    ost.eye_mood = 4;
                    ost.pet_dash = true;
                    ost.pet_dir_left = false;
                    ost.pet_world_x = 0;
                    link_kick = true;
                } else if (ost.page == SOFLE_OLED_PAGE_MESH) {
                    ost.eye_mood = 4;
                    ost.pet_dash = true;
                    ost.pet_world_x = 34;
                    link_kick = true;
                }
            } else if (fx == OLED_FX_SPACE) {
                if (ost.page == SOFLE_OLED_PAGE_DONUT) {
                    ost.pet_dash = !ost.pet_dash; /* Synced light-source toggle across L+R */
                    link_kick = true;
                } else if (ost.page == SOFLE_OLED_PAGE_MESH) {
                    ost.pet_dash = true;
                    ost.pet_world_x = 34;
                    link_kick = true;
                } else if (ost.page == SOFLE_OLED_PAGE_TRNCH ||
                           ost.page == SOFLE_OLED_PAGE_WARP) {
                    ost.eye_mood = 4;
                    link_kick = true;
                }
            } else if (fx == OLED_FX_TAB) {
                if (ost.page == SOFLE_OLED_PAGE_WALK || ost.page == SOFLE_OLED_PAGE_FISH) {
                    ost.pet_dir_left = !ost.pet_dir_left;
                    ost.eye_mood = 0;
                    ost.pet_dash = true;
                    link_kick = true;
                }
            } else if (fx == OLED_FX_BSPC) {
                if (ost.page == SOFLE_OLED_PAGE_TRNCH || ost.page == SOFLE_OLED_PAGE_WARP) {
                    ost.eye_gaze = 0;
                    link_kick = true;
                }
            }

            oled_queue_fx_sync_locked(now, fx);
            if (link_kick && oled_is_linked_page(ost.page)) {
                if ((now - ost.last_link_sync_ms) >= 200) {
                    ost.link_sync_dirty = false;
                    oled_queue_link_sync_locked(now, true, false);
                } else {
                    ost.link_sync_dirty = true;
                }
            }
            bool awake = ost.awake;
            bool submit_now = !oled_is_linked_page(ost.page);
            oled_apply_adaptive_fps_locked(now);
            k_mutex_unlock(&oled_lock);
            if (atomic_get(&screen_ready) && awake && submit_now) {
                k_work_submit_to_queue(zmk_display_work_q(), &oled_render_work);
            }
            return 0;
        }
        k_mutex_unlock(&oled_lock);
        return 0;
    }
#endif

    const struct zmk_hid_indicators_changed *hid = as_zmk_hid_indicators_changed(eh);
    if (hid) {
        bool new_caps = (hid->indicators & HID_INDICATOR_CAPS_LOCK) != 0;
        bool new_num = (hid->indicators & HID_INDICATOR_NUM_LOCK) != 0;
        bool changed = (new_caps != ost.caps_on) || (new_num != ost.num_on);
        if (new_caps != ost.caps_on) {
            ost.caps_on = new_caps;
            if (new_caps) {
                ost.key_fx = OLED_FX_CAPS;
                ost.key_fx_start_ms = now;
                ost.key_fx_until_ms = now + oled_fx_duration_ms(OLED_FX_CAPS);
            }
            /* No fullscreen CAPS toast: top bar pill + coral-red key/underglow LEDs already
             * indicate Caps Lock, leaving all CAPS OLED animations completely unobstructed. */
#if IS_CENTRAL_HALF
            if (oled_is_linked_page(ost.page)) {
                if (ost.page == SOFLE_OLED_PAGE_EYES) {
                    ost.eye_mood = new_caps ? 2 : 0;
                } else if (ost.page == SOFLE_OLED_PAGE_STRM) {
                    ost.eye_mood = new_caps ? 3 : 0;
                } else if (ost.page == SOFLE_OLED_PAGE_WAVE || ost.page == SOFLE_OLED_PAGE_DUEL ||
                           ost.page == SOFLE_OLED_PAGE_FISH || ost.page == SOFLE_OLED_PAGE_MESH ||
                           ost.page == SOFLE_OLED_PAGE_TRNCH || ost.page == SOFLE_OLED_PAGE_DONUT ||
                           ost.page == SOFLE_OLED_PAGE_WARP) {
                    ost.eye_mood = new_caps ? 4 : 0;
                }
                if ((now - ost.last_link_sync_ms) >= 80) {
                    ost.link_sync_dirty = false;
                    oled_queue_link_sync_locked(now, true, false);
                } else {
                    ost.link_sync_dirty = true;
                }
            }
#endif
        }
        ost.num_on = new_num;
        bool awake = ost.awake;
        if (changed) {
            oled_apply_adaptive_fps_locked(now);
        }
        k_mutex_unlock(&oled_lock);
        if (changed && atomic_get(&screen_ready) && awake) {
            k_work_submit_to_queue(zmk_display_work_q(), &oled_render_work);
        }
        return 0;
    }

    const struct zmk_battery_state_changed *batt = as_zmk_battery_state_changed(eh);
    if (batt) {
        ost.batt_local = batt->state_of_charge;
        k_mutex_unlock(&oled_lock);
        return 0;
    }

#if IS_ENABLED(CONFIG_USB_DEVICE_STACK)
    const struct zmk_usb_conn_state_changed *usb = as_zmk_usb_conn_state_changed(eh);
    if (usb) {
        ost.usb_powered = zmk_usb_is_powered();
        bool awake = ost.awake;
        oled_apply_adaptive_fps_locked(now);
        k_mutex_unlock(&oled_lock);
        if (atomic_get(&screen_ready) && awake) {
            k_work_submit_to_queue(zmk_display_work_q(), &oled_render_work);
        }
        return 0;
    }
#endif

#if IS_CENTRAL_HALF
    const struct zmk_peripheral_battery_state_changed *pbatt =
        as_zmk_peripheral_battery_state_changed(eh);
    if (pbatt) {
        if (pbatt->state_of_charge > 0) {
            ost.batt_remote = pbatt->state_of_charge;
            ost.batt_remote_valid = true;
        } else {
            /* ZMK emits level=0 as disconnect sentinel -> show "--" until reconnected */
            ost.batt_remote = 0;
            ost.batt_remote_valid = false;
        }
        k_mutex_unlock(&oled_lock);
        return 0;
    }

    const struct zmk_layer_state_changed *lyr = as_zmk_layer_state_changed(eh);
    if (lyr) {
        zmk_keymap_layer_index_t idx = zmk_keymap_highest_layer_active();
        zmk_keymap_layer_id_t id = zmk_keymap_layer_index_to_id(idx);
        const char *name = zmk_keymap_layer_name(id);
        ost.layer_idx = idx;
        if (name && name[0] != '\0') {
            snprintf(ost.layer_name, sizeof(ost.layer_name), "%.4s", name);
        } else {
            snprintf(ost.layer_name, sizeof(ost.layer_name), "L%u", idx);
        }
        bool awake = ost.awake;
        k_mutex_unlock(&oled_lock);
        if (atomic_get(&screen_ready) && awake) {
            k_work_submit_to_queue(zmk_display_work_q(), &oled_render_work);
        }
        return 0;
    }

    const struct zmk_endpoint_changed *ep = as_zmk_endpoint_changed(eh);
    const struct zmk_ble_active_profile_changed *ble = as_zmk_ble_active_profile_changed(eh);
    if (ep || ble) {
        struct zmk_endpoint_instance inst = zmk_endpoint_get_selected();
        ost.transport = inst.transport;
        ost.bt_profile = (uint8_t)zmk_ble_active_profile_index();
        ost.bt_connected = zmk_ble_active_profile_is_connected();
        ost.bt_bonded = !zmk_ble_active_profile_is_open();
        uint8_t slot = oled_active_host_slot_locked();
        uint8_t os_idx = ost.host_os[slot] % OLED_HOST_OS_COUNT;
        const char *os_lbl = oled_os_labels[os_idx];

        if (inst.transport == ZMK_TRANSPORT_USB) {
            snprintf(ost.toast_l1, sizeof(ost.toast_l1), "USB");
            snprintf(ost.toast_l2, sizeof(ost.toast_l2), "%s", os_lbl);
            ost.toast_os = (int8_t)os_idx;
        } else {
            snprintf(ost.toast_l1, sizeof(ost.toast_l1), "BT %u", ost.bt_profile + 1);
            if (ost.bt_connected) {
                snprintf(ost.toast_l2, sizeof(ost.toast_l2), "%s", os_lbl);
                ost.toast_os = (int8_t)os_idx;
            } else if (ost.bt_bonded) {
                snprintf(ost.toast_l2, sizeof(ost.toast_l2), "WAIT");
                ost.toast_os = -1;
            } else {
                snprintf(ost.toast_l2, sizeof(ost.toast_l2), "PAIR");
                ost.toast_os = -1;
            }
        }
        ost.toast_until_ms = now + TOAST_BRIEF_MS;
        bool awake = ost.awake;
        oled_apply_adaptive_fps_locked(now);
        k_mutex_unlock(&oled_lock);
        if (atomic_get(&screen_ready) && awake) {
            k_work_submit_to_queue(zmk_display_work_q(), &oled_render_work);
        }
        return 0;
    }

    const struct zmk_wpm_state_changed *wpm = as_zmk_wpm_state_changed(eh);
    if (wpm) {
        ost.wpm_curr = wpm->state;
        if (ost.wpm_curr > ost.wpm_peak) {
            ost.wpm_peak = ost.wpm_curr;
        }
        k_mutex_unlock(&oled_lock);
        return 0;
    }
#else
    const struct zmk_split_peripheral_status_changed *pstat =
        as_zmk_split_peripheral_status_changed(eh);
    if (pstat) {
        ost.split_connected = pstat->connected;
        if (!pstat->connected) {
            ost.caps_on = false;
            ost.num_on = false;
            ost.link_clock_locked = false;
        }
        bool awake = ost.awake;
        oled_apply_adaptive_fps_locked(now);
        k_mutex_unlock(&oled_lock);
        if (atomic_get(&screen_ready) && awake) {
            k_work_submit_to_queue(zmk_display_work_q(), &oled_render_work);
        }
        return 0;
    }
#endif

    k_mutex_unlock(&oled_lock);
    return 0;
}

ZMK_LISTENER(sofle_oled_hub, oled_event_listener);
ZMK_SUBSCRIPTION(sofle_oled_hub, zmk_activity_state_changed);
ZMK_SUBSCRIPTION(sofle_oled_hub, zmk_position_state_changed);
ZMK_SUBSCRIPTION(sofle_oled_hub, zmk_sensor_event);
ZMK_SUBSCRIPTION(sofle_oled_hub, zmk_hid_indicators_changed);
ZMK_SUBSCRIPTION(sofle_oled_hub, zmk_battery_state_changed);
#if IS_ENABLED(CONFIG_USB_DEVICE_STACK)
ZMK_SUBSCRIPTION(sofle_oled_hub, zmk_usb_conn_state_changed);
#endif
#if IS_CENTRAL_HALF
ZMK_SUBSCRIPTION(sofle_oled_hub, zmk_keycode_state_changed);
ZMK_SUBSCRIPTION(sofle_oled_hub, zmk_peripheral_battery_state_changed);
ZMK_SUBSCRIPTION(sofle_oled_hub, zmk_layer_state_changed);
ZMK_SUBSCRIPTION(sofle_oled_hub, zmk_endpoint_changed);
#if IS_ENABLED(CONFIG_ZMK_BLE)
ZMK_SUBSCRIPTION(sofle_oled_hub, zmk_ble_active_profile_changed);
#endif
ZMK_SUBSCRIPTION(sofle_oled_hub, zmk_wpm_state_changed);
#else
ZMK_SUBSCRIPTION(sofle_oled_hub, zmk_split_peripheral_status_changed);
#endif

/* ============================================================================
 * Custom ZMK Status Screen Entrypoint (overrides weak zmk_display_status_screen)
 * ============================================================================ */
lv_obj_t *zmk_display_status_screen(void) {
    lv_obj_t *scr = lv_obj_create(NULL);

    oled_canvas = lv_canvas_create(scr);
    lv_canvas_set_buffer(oled_canvas, lv_canvas_buf, PHYS_W, PHYS_H, CANVAS_FMT);
    lv_obj_align(oled_canvas, LV_ALIGN_TOP_LEFT, 0, 0);

    k_mutex_lock(&oled_lock, K_FOREVER);
    int64_t now = k_uptime_get();
    ost.last_activity_ms = now;
    ost.last_auto_cycle_ms = now;
    ost.boot_ref_ms = now;
    ost.link_epoch_ms = now;
    ost.prev_step_tick = 0xFFFFU;
    ost.awake = (zmk_activity_get_state() == ZMK_ACTIVITY_ACTIVE);
    if (ost.cycle_spd_idx >= OLED_CYCLE_SPD_COUNT) {
        ost.cycle_spd_idx = oled_default_cycle_spd_idx();
    }
    ost.batt_local = zmk_battery_state_of_charge();
#if IS_ENABLED(CONFIG_USB_DEVICE_STACK)
    ost.usb_powered = zmk_usb_is_powered();
#endif
#if IS_CENTRAL_HALF
    ost.transport = zmk_endpoint_get_selected().transport;
    ost.bt_profile = (uint8_t)zmk_ble_active_profile_index();
    ost.bt_connected = zmk_ble_active_profile_is_connected();
    ost.bt_bonded = !zmk_ble_active_profile_is_open();
    ost.caps_on = (zmk_hid_indicators_get_current_profile() & HID_INDICATOR_CAPS_LOCK) != 0;
#else
    ost.split_connected = zmk_split_bt_peripheral_is_connected();
#endif
    /* Cold boot / power-on / reset / System-OFF deep-sleep wake: play 3.6s boot splash */
    ost.splash_kind = OLED_SPLASH_BOOT;
    ost.splash_start_ms = now;
    ost.splash_until_ms = now + OLED_BOOT_SPLASH_MS;
    ost.curr_period_ms = OLED_SPLASH_MS;
    atomic_set(&screen_ready, 1);
    if (ost.awake) {
        k_timer_start(&oled_timer, K_MSEC(OLED_SPLASH_MS), K_MSEC(OLED_SPLASH_MS));
        k_work_submit_to_queue(zmk_display_work_q(), &oled_render_work);
    }
    k_mutex_unlock(&oled_lock);
    return scr;
}

/* ============================================================================
 * ZMK Behavior Implementation (&sofle_oled <cmd>) with Split Sync + Studio Metadata
 * ============================================================================ */
#if DT_HAS_COMPAT_STATUS_OKAY(DT_DRV_COMPAT)

#if IS_ENABLED(CONFIG_ZMK_BEHAVIOR_METADATA)
static const struct behavior_parameter_value_metadata soled_param_values[] = {
    {.display_name = "Next OLED Page",
     .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE,
     .value = OLED_NEXT},
    {.display_name = "Prev OLED Page",
     .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE,
     .value = OLED_PREV},
    {.display_name = "Page 1: Bongo Pet",
     .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE,
     .value = OLED_SET_PET},
    {.display_name = "Page 2: WPM Graph",
     .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE,
     .value = OLED_SET_WPM},
    {.display_name = "Page 3: Dashboard",
     .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE,
     .value = OLED_SET_DASH},
    {.display_name = "Page 4: Luna Dog",
     .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE,
     .value = OLED_SET_LUNA},
    {.display_name = "Page 5: Matrix Rain",
     .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE,
     .value = OLED_SET_MTRX},
    {.display_name = "Page 6: Weather Radar",
     .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE,
     .value = OLED_SET_RADR},
    {.display_name = "Page 7: 3D DNA Helix",
     .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE,
     .value = OLED_SET_HELIX},
    {.display_name = "Page 8: 3D Polyhedra",
     .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE,
     .value = OLED_SET_CUBE},
    {.display_name = "Page 9: 3D Outrun Grid",
     .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE,
     .value = OLED_SET_GRID},
    {.display_name = "Page 10: 3D Ringed Globe",
     .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE,
     .value = OLED_SET_GLOBE},
    {.display_name = "Page 11: Linked Cyber Eyes",
     .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE,
     .value = OLED_SET_EYES},
    {.display_name = "Page 12: Cross-Screen Pet",
     .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE,
     .value = OLED_SET_WALK},
    {.display_name = "Page 13: Split Aquarium",
     .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE,
     .value = OLED_SET_FISH},
    {.display_name = "Page 14: Space Laser Duel",
     .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE,
     .value = OLED_SET_DUEL},
    {.display_name = "Page 15: ECG & Energy Wave",
     .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE,
     .value = OLED_SET_WAVE},
    {.display_name = "Page 16: Split Storm Sky",
     .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE,
     .value = OLED_SET_STRM},
    {.display_name = "Page 17: 3D Topo Contours",
     .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE,
     .value = OLED_SET_MESH},
    {.display_name = "Page 18: 3D Flight Trench",
     .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE,
     .value = OLED_SET_TRNCH},
    {.display_name = "Page 19: 3D Shaded Donut",
     .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE,
     .value = OLED_SET_DONUT},
    {.display_name = "Page 20: 3D Enterprise Warp",
     .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE,
     .value = OLED_SET_WARP},
    {.display_name = "Left OLED Next Page",
     .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE,
     .value = OLED_L_NEXT},
    {.display_name = "Right OLED Next Page",
     .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE,
     .value = OLED_R_NEXT},
    {.display_name = "Toggle OLED Auto-Cycle",
     .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE,
     .value = OLED_AUTO},
    {.display_name = "OLED Cycle Faster",
     .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE,
     .value = OLED_SPI},
    {.display_name = "OLED Cycle Slower",
     .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE,
     .value = OLED_SPD},
    {.display_name = "Cycle Host OS Label",
     .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE,
     .value = OLED_OS},
    {.display_name = "Toggle OLED Random/Seq",
     .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE,
     .value = OLED_RAND},
    {.display_name = "Easter Egg: Random (7s)",
     .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE,
     .value = OLED_EGG},
    {.display_name = "Easter Egg 1: Fireworks",
     .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE,
     .value = OLED_EGG_FW},
    {.display_name = "Easter Egg 2: Tornado",
     .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE,
     .value = OLED_EGG_TORN},
    {.display_name = "Easter Egg 3: Alien Dragon",
     .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE,
     .value = OLED_EGG_DRGN},
    {.display_name = "Easter Egg 4: UFO Abduction",
     .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE,
     .value = OLED_EGG_UFO},
    {.display_name = "Easter Egg 5: Meteor Shower",
     .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE,
     .value = OLED_EGG_METR},
    {.display_name = "Easter Egg 6: Rocket Launch",
     .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE,
     .value = OLED_EGG_RCKT},
    {.display_name = "Easter Egg 7: Whale Breach",
     .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE,
     .value = OLED_EGG_WHAL},
    {.display_name = "Easter Egg 8: Supernova",
     .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE,
     .value = OLED_EGG_NOVA},
};

static const struct behavior_parameter_metadata_set soled_meta_sets[] = {
    {
        .param1_values = soled_param_values,
        .param1_values_len = ARRAY_SIZE(soled_param_values),
    },
};

static const struct behavior_parameter_metadata soled_metadata = {
    .sets_len = ARRAY_SIZE(soled_meta_sets),
    .sets = soled_meta_sets,
};
#endif /* CONFIG_ZMK_BEHAVIOR_METADATA */

static int soled_behavior_pressed(struct zmk_behavior_binding *binding,
                                  struct zmk_behavior_binding_event event) {
    ARG_UNUSED(event);
    int64_t now = k_uptime_get();
    bool need_render = false;
    bool need_save = false;

    if (binding->param1 != OLED_SYNC_LINK && binding->param1 != OLED_SYNC_META) {
        k_mutex_lock(&oled_lock, K_FOREVER);
        ost.last_activity_ms = now;
        k_mutex_unlock(&oled_lock);
    }

    switch (binding->param1) {
    case OLED_NEXT:
    case OLED_PREV: {
        bool is_next = (binding->param1 == OLED_NEXT);
        k_mutex_lock(&oled_lock, K_FOREVER);
        ost.last_auto_cycle_ms = now;
#if IS_CENTRAL_HALF
        uint8_t next_l = oled_step_carousel_locked(is_next);
        need_render = sofle_oled_set_page_locked(next_l, now);
        ost.link_sync_dirty = false;
        oled_queue_link_sync_locked(now, true, true);
        need_save = true;
#else
        if (!ost.split_connected) {
            uint8_t np = is_next ? (uint8_t)((ost.page + 1) % SOFLE_OLED_PAGE_COUNT)
                                 : (uint8_t)((ost.page + SOFLE_OLED_PAGE_COUNT - 1) % SOFLE_OLED_PAGE_COUNT);
            need_render = sofle_oled_set_page_locked(np, now);
            need_save = true;
        }
#endif
        k_mutex_unlock(&oled_lock);
        break;
    }
    case OLED_SET_PET:
    case OLED_SET_WPM:
    case OLED_SET_DASH:
    case OLED_SET_LUNA:
    case OLED_SET_MTRX:
    case OLED_SET_RADR:
    case OLED_SET_HELIX:
    case OLED_SET_CUBE:
    case OLED_SET_GRID:
    case OLED_SET_GLOBE:
    case OLED_SET_EYES:
    case OLED_SET_WALK:
    case OLED_SET_FISH:
    case OLED_SET_DUEL:
    case OLED_SET_WAVE:
    case OLED_SET_STRM:
    case OLED_SET_MESH:
    case OLED_SET_TRNCH:
    case OLED_SET_DONUT:
    case OLED_SET_WARP: {
        uint8_t target = SOFLE_OLED_PAGE_PET;
        if (binding->param1 == OLED_SET_WPM) {
            target = SOFLE_OLED_PAGE_WPM;
        } else if (binding->param1 == OLED_SET_DASH) {
            target = SOFLE_OLED_PAGE_DASH;
        } else if (binding->param1 == OLED_SET_LUNA) {
            target = SOFLE_OLED_PAGE_LUNA;
        } else if (binding->param1 == OLED_SET_MTRX) {
            target = SOFLE_OLED_PAGE_MTRX;
        } else if (binding->param1 == OLED_SET_RADR) {
            target = SOFLE_OLED_PAGE_RADR;
        } else if (binding->param1 == OLED_SET_HELIX) {
            target = SOFLE_OLED_PAGE_HELIX;
        } else if (binding->param1 == OLED_SET_CUBE) {
            target = SOFLE_OLED_PAGE_CUBE;
        } else if (binding->param1 == OLED_SET_GRID) {
            target = SOFLE_OLED_PAGE_GRID;
        } else if (binding->param1 == OLED_SET_GLOBE) {
            target = SOFLE_OLED_PAGE_GLOBE;
        } else if (binding->param1 == OLED_SET_EYES) {
            target = SOFLE_OLED_PAGE_EYES;
        } else if (binding->param1 == OLED_SET_WALK) {
            target = SOFLE_OLED_PAGE_WALK;
        } else if (binding->param1 == OLED_SET_FISH) {
            target = SOFLE_OLED_PAGE_FISH;
        } else if (binding->param1 == OLED_SET_DUEL) {
            target = SOFLE_OLED_PAGE_DUEL;
        } else if (binding->param1 == OLED_SET_WAVE) {
            target = SOFLE_OLED_PAGE_WAVE;
        } else if (binding->param1 == OLED_SET_STRM) {
            target = SOFLE_OLED_PAGE_STRM;
        } else if (binding->param1 == OLED_SET_MESH) {
            target = SOFLE_OLED_PAGE_MESH;
        } else if (binding->param1 == OLED_SET_TRNCH) {
            target = SOFLE_OLED_PAGE_TRNCH;
        } else if (binding->param1 == OLED_SET_DONUT) {
            target = SOFLE_OLED_PAGE_DONUT;
        } else if (binding->param1 == OLED_SET_WARP) {
            target = SOFLE_OLED_PAGE_WARP;
        }
        /* Direct page selection pins the chosen page (pauses auto-cycle) & persists to Flash */
        k_mutex_lock(&oled_lock, K_FOREVER);
        ost.auto_cycle = false;
#if IS_CENTRAL_HALF
        ost.right_page = target;
        if (!oled_is_linked_page(target)) {
            ost.last_nonlinked_l = target;
            ost.last_nonlinked_r = target;
        }
        need_render = sofle_oled_set_page_locked(target, now);
        ost.link_sync_dirty = false;
        oled_queue_link_sync_locked(now, true, true);
        oled_queue_meta_sync_locked(0, true, true);
#else
        need_render = sofle_oled_set_page_locked(target, now);
#endif
        k_mutex_unlock(&oled_lock);
        need_save = true;
        break;
    }
    case OLED_OS: {
#if IS_CENTRAL_HALF
        k_mutex_lock(&oled_lock, K_FOREVER);
        uint8_t slot = oled_active_host_slot_locked();
        ost.host_os[slot] = (ost.host_os[slot] + 1) % OLED_HOST_OS_COUNT;
        const char *os_lbl = oled_os_labels[ost.host_os[slot]];
        if (slot == 5) {
            snprintf(ost.toast_l1, sizeof(ost.toast_l1), "USB");
        } else {
            snprintf(ost.toast_l1, sizeof(ost.toast_l1), "BT %u", slot + 1);
        }
        snprintf(ost.toast_l2, sizeof(ost.toast_l2), "%s", os_lbl);
        ost.toast_os = (int8_t)ost.host_os[slot];
        ost.toast_until_ms = now + TOAST_DURATION_MS;
        need_render = ost.awake;
        oled_apply_adaptive_fps_locked(now);
        k_mutex_unlock(&oled_lock);
        need_save = true;
#endif
        break;
    }
    case OLED_AUTO: {
        k_mutex_lock(&oled_lock, K_FOREVER);
        ost.auto_cycle = !ost.auto_cycle;
        ost.last_auto_cycle_ms = now;
        ost.last_activity_ms = now;
        uint8_t spd = MIN(ost.cycle_spd_idx, (uint8_t)(OLED_CYCLE_SPD_COUNT - 1));
        snprintf(ost.toast_l1, sizeof(ost.toast_l1), "%s",
                 ost.auto_cycle ? (ost.auto_random ? "RAND" : "SEQ") : "AUTO");
        snprintf(ost.toast_l2, sizeof(ost.toast_l2), "%s",
                 ost.auto_cycle ? oled_cycle_labels[spd] : "OFF");
        ost.toast_os = -1;
        ost.toast_until_ms = now + TOAST_DURATION_MS;
        need_render = ost.awake;
        oled_apply_adaptive_fps_locked(now);
#if IS_CENTRAL_HALF
        bool split_pushed = false;
        if (ost.auto_cycle && oled_ensure_distinct_solo_locked()) {
            ost.link_sync_dirty = false;
            oled_queue_link_sync_locked(now, true, false);
            split_pushed = true;
        }
        oled_queue_meta_sync_locked(1, true, split_pushed);
#endif
        k_mutex_unlock(&oled_lock);
        need_save = true;
        break;
    }
    case OLED_RAND: {
        k_mutex_lock(&oled_lock, K_FOREVER);
        ost.auto_random = !ost.auto_random;
        ost.auto_cycle = true;
        ost.rand_bag_mask = OLED_RAND_BAG_ALL & ~(1UL << ost.page);
        ost.last_auto_cycle_ms = now;
        ost.last_activity_ms = now;
        snprintf(ost.toast_l1, sizeof(ost.toast_l1), "ORDER");
        snprintf(ost.toast_l2, sizeof(ost.toast_l2), "%s", ost.auto_random ? "RAND" : "SEQ");
        ost.toast_os = -1;
        ost.toast_until_ms = now + TOAST_DURATION_MS;
        need_render = ost.awake;
        oled_apply_adaptive_fps_locked(now);
#if IS_CENTRAL_HALF
        bool split_pushed = false;
        if (oled_ensure_distinct_solo_locked()) {
            ost.link_sync_dirty = false;
            oled_queue_link_sync_locked(now, true, false);
            split_pushed = true;
        }
        oled_queue_meta_sync_locked(3, true, split_pushed);
#endif
        k_mutex_unlock(&oled_lock);
        need_save = true;
        break;
    }
    case OLED_EGG:
    case OLED_EGG_FW:
    case OLED_EGG_TORN:
    case OLED_EGG_DRGN:
    case OLED_EGG_UFO:
    case OLED_EGG_METR:
    case OLED_EGG_RCKT:
    case OLED_EGG_WHAL:
    case OLED_EGG_NOVA: {
        k_mutex_lock(&oled_lock, K_FOREVER);
        uint8_t kind;
        if (binding->param1 == OLED_EGG) {
            kind = oled_pick_milestone_egg_locked(now);
        } else {
            kind = (uint8_t)(OLED_MS_FIREWORKS + (binding->param1 - OLED_EGG_FW));
            ost.milestone_last = kind;
        }
        ost.milestone_kind = kind;
        ost.milestone_start_ms = now;
        ost.milestone_until_ms = now + MILESTONE_FX_MS;
        ost.toast_until_ms = 0; /* Clear any active toast so easter egg is 100% unobstructed */
        ost.last_activity_ms = now;
        need_render = ost.awake;
        oled_apply_adaptive_fps_locked(now);
#if IS_CENTRAL_HALF
        oled_queue_milestone_sync_locked(kind);
#endif
        k_mutex_unlock(&oled_lock);
        break;
    }
    case OLED_SPI:
    case OLED_SPD: {
        k_mutex_lock(&oled_lock, K_FOREVER);
        ost.auto_cycle = true;
        if (ost.cycle_spd_idx >= OLED_CYCLE_SPD_COUNT) {
            ost.cycle_spd_idx = oled_default_cycle_spd_idx();
        }
        if (binding->param1 == OLED_SPI) {
            /* Faster = shorter interval */
            if (ost.cycle_spd_idx > 0) {
                ost.cycle_spd_idx--;
            }
        } else {
            /* Slower = longer interval */
            if (ost.cycle_spd_idx + 1 < OLED_CYCLE_SPD_COUNT) {
                ost.cycle_spd_idx++;
            }
        }
        ost.last_auto_cycle_ms = now;
        ost.last_activity_ms = now;
        snprintf(ost.toast_l1, sizeof(ost.toast_l1), "CYCLE");
        snprintf(ost.toast_l2, sizeof(ost.toast_l2), "%s", oled_cycle_labels[ost.cycle_spd_idx]);
        ost.toast_os = -1;
        ost.toast_until_ms = now + TOAST_DURATION_MS;
        need_render = ost.awake;
        oled_apply_adaptive_fps_locked(now);
#if IS_CENTRAL_HALF
        bool split_pushed = false;
        if (oled_ensure_distinct_solo_locked()) {
            ost.link_sync_dirty = false;
            oled_queue_link_sync_locked(now, true, false);
            split_pushed = true;
        }
        oled_queue_meta_sync_locked(2, true, split_pushed);
#endif
        k_mutex_unlock(&oled_lock);
        need_save = true;
        break;
    }
    case OLED_SYNC_LINK: {
#if !IS_CENTRAL_HALF
        k_mutex_lock(&oled_lock, K_FOREVER);
        bool need_draw = false;
        bool need_align = false;
        need_save = oled_unpack_link_state_locked(binding->param2, now, &need_draw, &need_align);
        /* Edge-align Peripheral's 8 FPS timer to Central's crystal tick boundary without
         * calling K_NO_WAIT (which previously caused +1 tick jump & L/R blink tearing). */
        if (atomic_get(&screen_ready) && ost.awake) {
            bool in_splash = (ost.splash_kind != OLED_SPLASH_NONE && now < ost.splash_until_ms);
            if (!in_splash) {
                if (need_align || ost.curr_period_ms != OLED_FAST_MS) {
                    uint32_t delay_ms = oled_next_edge_delay_ms_locked(now);
                    ost.curr_period_ms = OLED_FAST_MS;
                    k_timer_start(&oled_timer, K_MSEC(delay_ms), K_MSEC(OLED_FAST_MS));
                }
                if (need_draw) {
                    need_render = true;
                }
            }
        }
        k_mutex_unlock(&oled_lock);
#endif
        break;
    }
    case OLED_SYNC_META: {
#if !IS_CENTRAL_HALF
        uint32_t v = binding->param2;
        bool new_auto = (v & 0x1U) != 0;
        uint8_t new_spd = (uint8_t)((v >> 1) & 0x7U);
        uint8_t toast_kind = (uint8_t)((v >> 4) & 0x3U);
        bool save_nvs = ((v >> 6) & 0x1U) != 0;
        uint8_t fx_recv = (uint8_t)((v >> 7) & 0x7U);
        bool new_rand = ((v >> 10) & 0x1U) != 0;
        uint8_t ms_kind = (uint8_t)((v >> 11) & 0xFU);
        /* Extended Dongle 1-to-2 independent L/R page control (bits 15..28, zero in direct mode) */
        uint8_t l_page = (uint8_t)((v >> 15) & 0x1FU);
        uint8_t r_page = (uint8_t)((v >> 20) & 0x1FU);
        bool apply_l = ((v >> 25) & 0x1U) != 0;
        bool apply_r = ((v >> 26) & 0x1U) != 0;
        bool toast_l = ((v >> 27) & 0x1U) != 0;
        bool toast_r = ((v >> 28) & 0x1U) != 0;

        k_mutex_lock(&oled_lock, K_FOREVER);
        bool prev_auto = ost.auto_cycle;
        ost.auto_cycle = new_auto;
        ost.auto_random = new_rand;
        if (new_spd < OLED_CYCLE_SPD_COUNT) {
            ost.cycle_spd_idx = new_spd;
        }
        if ((!prev_auto && new_auto) || toast_kind != 0) {
            ost.last_auto_cycle_ms = now;
        }
        bool apply_mine = IS_LEFT_HALF ? apply_l : apply_r;
        uint8_t target_p = IS_LEFT_HALF ? l_page : r_page;
        bool toast_mine = IS_LEFT_HALF ? toast_l : toast_r;
        if (apply_mine && target_p < SOFLE_OLED_PAGE_COUNT) {
            if (target_p != ost.page) {
                ost.page = target_p;
                oled_reset_linked_page_fx_locked();
                ost.last_auto_cycle_ms = now;
                if (toast_mine) {
                    save_nvs = true;
                }
            }
            if (toast_mine) {
                ost.milestone_kind = OLED_MS_NONE;
                ost.splash_kind = OLED_SPLASH_NONE;
                ost.splash_until_ms = 0;
                snprintf(ost.toast_l1, sizeof(ost.toast_l1), "PAGE");
                snprintf(ost.toast_l2, sizeof(ost.toast_l2), "%s", oled_page_labels[target_p]);
                ost.toast_os = -1;
                ost.toast_until_ms = now + TOAST_BRIEF_MS;
                ost.last_auto_cycle_ms = now;
            }
        }
        if (fx_recv >= OLED_FX_SPACE && fx_recv <= OLED_FX_BSPC) {
            ost.key_fx = fx_recv;
            ost.key_fx_start_ms = now;
            ost.key_fx_until_ms = now + oled_fx_duration_ms(fx_recv);
            ost.last_activity_ms = now;
        }
        if (ms_kind >= OLED_MS_FIREWORKS && ms_kind <= OLED_MS_COUNT) {
            ost.milestone_kind = ms_kind;
            ost.milestone_start_ms = now;
            ost.milestone_until_ms = now + MILESTONE_FX_MS;
            ost.toast_until_ms = 0;
            ost.last_activity_ms = now;
        }
        if (toast_kind == 1) {
            uint8_t spd = MIN(ost.cycle_spd_idx, (uint8_t)(OLED_CYCLE_SPD_COUNT - 1));
            snprintf(ost.toast_l1, sizeof(ost.toast_l1), "%s",
                     ost.auto_cycle ? (ost.auto_random ? "RAND" : "SEQ") : "AUTO");
            snprintf(ost.toast_l2, sizeof(ost.toast_l2), "%s",
                     ost.auto_cycle ? oled_cycle_labels[spd] : "OFF");
            ost.toast_os = -1;
            ost.toast_until_ms = now + TOAST_DURATION_MS;
        } else if (toast_kind == 2) {
            uint8_t spd = MIN(ost.cycle_spd_idx, (uint8_t)(OLED_CYCLE_SPD_COUNT - 1));
            snprintf(ost.toast_l1, sizeof(ost.toast_l1), "CYCLE");
            snprintf(ost.toast_l2, sizeof(ost.toast_l2), "%s", oled_cycle_labels[spd]);
            ost.toast_os = -1;
            ost.toast_until_ms = now + TOAST_DURATION_MS;
        } else if (toast_kind == 3) {
            snprintf(ost.toast_l1, sizeof(ost.toast_l1), "ORDER");
            snprintf(ost.toast_l2, sizeof(ost.toast_l2), "%s", ost.auto_random ? "RAND" : "SEQ");
            ost.toast_os = -1;
            ost.toast_until_ms = now + TOAST_DURATION_MS;
        }
        need_render = ost.awake;
        need_save = save_nvs;
        oled_apply_adaptive_fps_locked(now);
        k_mutex_unlock(&oled_lock);
#endif
        break;
    }
    case OLED_L_NEXT: {
        k_mutex_lock(&oled_lock, K_FOREVER);
        ost.last_auto_cycle_ms = now;
#if IS_CENTRAL_HALF
        uint8_t new_l = (uint8_t)((ost.page + 1) % SOFLE_OLED_PAGE_COUNT);
        bool push_r = false;
        if (oled_is_linked_page(new_l)) {
            /* Left entered a linked dual-screen mode -> auto-pull Right into the same linked mode! */
            ost.right_page = new_l;
            push_r = true;
        } else {
            ost.last_nonlinked_l = new_l;
            /* If Right was on a linked page while Left stepped out, restore Right's distinct solo theme */
            if (oled_is_linked_page(ost.right_page)) {
                if (ost.last_nonlinked_r == new_l) {
                    ost.last_nonlinked_r = (uint8_t)((new_l + 5U) % SOFLE_OLED_PAGE_EYES);
                }
                ost.right_page = ost.last_nonlinked_r;
                push_r = true;
            }
        }
        ost.rand_bag_mask &= ~(1UL << new_l);
        need_render = sofle_oled_set_page_locked(new_l, now);
        if (push_r) {
            ost.link_sync_dirty = false;
            oled_queue_link_sync_locked(now, true, true);
        }
        need_save = true;
#else
        if (!ost.split_connected) {
            need_render = sofle_oled_set_page_locked((ost.page + 1) % SOFLE_OLED_PAGE_COUNT, now);
            need_save = true;
        }
#endif
        k_mutex_unlock(&oled_lock);
        break;
    }
    case OLED_R_NEXT: {
        k_mutex_lock(&oled_lock, K_FOREVER);
        ost.last_auto_cycle_ms = now;
#if IS_CENTRAL_HALF
        uint8_t new_r = (uint8_t)((ost.right_page + 1) % SOFLE_OLED_PAGE_COUNT);
        ost.right_page = new_r;
        bool update_l = false;
        uint8_t target_l = ost.page;
        if (oled_is_linked_page(new_r)) {
            /* Right entered a linked dual-screen mode -> auto-pull Left into the same linked mode! */
            target_l = new_r;
            update_l = true;
        } else {
            ost.last_nonlinked_r = new_r;
            /* If Left was on a linked page while Right stepped out, restore Left's distinct solo theme */
            if (oled_is_linked_page(ost.page)) {
                if (ost.last_nonlinked_l == new_r) {
                    ost.last_nonlinked_l = (uint8_t)((new_r + 5U) % SOFLE_OLED_PAGE_EYES);
                }
                target_l = ost.last_nonlinked_l;
                update_l = true;
            }
        }
        /* Update ost.page BEFORE queueing link sync so oled_pack_link_state_locked sees final state! */
        if (update_l) {
            ost.rand_bag_mask &= ~(1UL << target_l);
            need_render = sofle_oled_set_page_locked(target_l, now);
        }
        ost.link_sync_dirty = false;
        oled_queue_link_sync_locked(now, true, true);
        need_save = true;
#else
        if (!ost.split_connected) {
            need_render = sofle_oled_set_page_locked((ost.page + 1) % SOFLE_OLED_PAGE_COUNT, now);
            need_save = true;
        }
#endif
        k_mutex_unlock(&oled_lock);
        break;
    }
    default:
        return -ENOTSUP;
    }

    if (need_save) {
        oled_queue_save();
    }
    if (need_render && atomic_get(&screen_ready)) {
        k_work_submit_to_queue(zmk_display_work_q(), &oled_render_work);
    }
    return ZMK_BEHAVIOR_OPAQUE;
}

static int soled_behavior_released(struct zmk_behavior_binding *binding,
                                   struct zmk_behavior_binding_event event) {
    ARG_UNUSED(binding);
    ARG_UNUSED(event);
    return ZMK_BEHAVIOR_OPAQUE;
}

static const struct behavior_driver_api soled_behavior_api = {
    .binding_pressed = soled_behavior_pressed,
    .binding_released = soled_behavior_released,
    /* Central owns all OLED commands and pushes single-packet OLED_SYNC_LINK / OLED_SYNC_META
     * to Peripheral (which invokes binding_pressed directly, avoiding 3x GLOBAL GATT overhead) */
    .locality = BEHAVIOR_LOCALITY_CENTRAL,
#if IS_ENABLED(CONFIG_ZMK_BEHAVIOR_METADATA)
    .parameter_metadata = &soled_metadata,
#endif
};

BEHAVIOR_DT_INST_DEFINE(0, NULL, NULL, NULL, NULL, POST_KERNEL, CONFIG_KERNEL_INIT_PRIORITY_DEFAULT,
                        &soled_behavior_api);

#endif /* DT_HAS_COMPAT_STATUS_OKAY(DT_DRV_COMPAT) */
