/*
 * Copyright (c) 2026 Sofle RGB v2.1 Improved — Sofle-Dongle v1
 * SPDX-License-Identifier: MIT
 *
 * Central 1-to-2 Split Coordinator for Sofle-Dongle (FW 2.5):
 *   - Hosts &sofle_rgb (srgb), &sofle_oled (soled), and &sofle_vibe (svibe) on Central
 *   - Pure read-only drgb_convert_central_params (zero press/release double-trigger)
 *   - Broadcasts 50 FPS RGB state, active layer, shallow-sleep wake & soft-off to BOTH halves
 *   - Monitors up to 2 peripheral 3-byte GATT telemetry services [usb_vbus, batt_pct, side_id]
 *     for pairing-order-independent Left/Right identification, unified USB+ (260 mA) unlock,
 *     and unified 1..0 battery bar calculation
 *   - Runs crystal-locked 125 ms ring clock driving ALL 20 keyboard OLED modes (10 solo incl.
 *     4 3D + 10 synced dual-screen incl. 4 3D), 8 7-second dual-screen easter eggs, special-key
 *     emotes (SPACE/ENTER/TAB/CAPS/BSPC), random/sequential carousel, and Flash NVS persistence
 *   - Implements Central-locality safe Dongle reboot (VIBE_DONGLE_RESET) & UF2 bootloader
 *     (VIBE_DONGLE_BOOT) callable from the keyboard's ADJUST layer
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/bluetooth/uuid.h>
#include <zephyr/device.h>
#include <zephyr/fatal.h>
#include <zephyr/init.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/random/random.h>
#if IS_ENABLED(CONFIG_RETENTION_BOOT_MODE)
#include <zephyr/retention/bootmode.h>
#endif
#if IS_ENABLED(CONFIG_SETTINGS)
#include <zephyr/settings/settings.h>
#endif
#include <zephyr/sys/atomic.h>
#include <zephyr/sys/reboot.h>

#include <drivers/behavior.h>
#include <dt-bindings/zmk/hid_indicators.h>
#include <dt-bindings/zmk/hid_usage.h>
#include <dt-bindings/zmk/hid_usage_pages.h>
#include <dt-bindings/zmk/keys.h>
#include <dt-bindings/zmk/reset.h>
#include <dt-bindings/zmk/sofle_custom.h>

#include <zmk/activity.h>
#include <zmk/behavior.h>
#if IS_ENABLED(CONFIG_ZMK_BLE)
#include <zmk/ble.h>
#include <zmk/events/ble_active_profile_changed.h>
#endif
#include <zmk/endpoints.h>
#include <zmk/event_manager.h>
#include <zmk/events/activity_state_changed.h>
#include <zmk/events/endpoint_changed.h>
#include <zmk/events/hid_indicators_changed.h>
#include <zmk/events/keycode_state_changed.h>
#include <zmk/events/layer_state_changed.h>
#include <zmk/events/position_state_changed.h>
#include <zmk/events/wpm_state_changed.h>
#include <zmk/hid_indicators.h>
#include <zmk/keymap.h>
#include <zmk/split/central.h>
#include <zmk/workqueue.h>
#include <zmk/wpm.h>

#include <sofle_features.h>

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

/* Never leave the wireless Dongle permanently frozen on a fatal fault: cold-reboot cleanly (<0.3s) */
void k_sys_fatal_error_handler(unsigned int reason, const struct arch_esf *esf) {
    ARG_UNUSED(reason);
    ARG_UNUSED(esf);
    sys_reboot(SYS_REBOOT_COLD);
    CODE_UNREACHABLE;
}

#define MAX_PEERS CONFIG_ZMK_SPLIT_BLE_CENTRAL_PERIPHERALS
#define BRT_STEP  5
#define BRT_MIN   5
#define SAT_STEP  10
#define HUE_STEP  10
#define SPEED_MIN 1
#define SPEED_MAX 5
#define DECAY_COUNT 3

#define LINK_FAST_MS        125LL
#define LINK_RING_TICKS     256LL
#define LINK_PERIOD_MS      (LINK_RING_TICKS * LINK_FAST_MS) /* 32000 ms */
#define SLEEP_PET_IDLE_MS   10000LL
#define LINK_PET_MIN_X      4
#define LINK_PET_MAX_X      48
#define MILESTONE_FX_MS     7000LL
#define KEY_COUNT_LIMIT     1000000000U
#define OLED_CYCLE_SPD_COUNT 6U
#define OLED_RAND_BAG_ALL   ((1UL << SOFLE_OLED_PAGE_COUNT) - 1UL)
#define HOST_OS_COUNT       4U

#define DHUB_POS_BIT(p)     (1ULL << (p))
#define DHUB_CHORD_L_OFF    (DHUB_POS_BIT(50) | DHUB_POS_BIT(53) | DHUB_POS_BIT(0))  /* LCTRL+FUNC+ESC */
#define DHUB_CHORD_L_BOOT   (DHUB_POS_BIT(50) | DHUB_POS_BIT(53) | DHUB_POS_BIT(39)) /* LCTRL+FUNC+C */
#define DHUB_CHORD_R_OFF    (DHUB_POS_BIT(59) | DHUB_POS_BIT(56) | DHUB_POS_BIT(23)) /* RSHFT+RAISE+\| */
#define DHUB_CHORD_HOLD_MS  1500LL
#define DHUB_CHORD_TICK_MS  100

/* Special-key emote IDs (must match sofle_oled_screen.c) */
#define OLED_FX_NONE  0U
#define OLED_FX_SPACE 1U
#define OLED_FX_ENTER 2U
#define OLED_FX_TAB   3U
#define OLED_FX_CAPS  4U
#define OLED_FX_BSPC  5U

/* 7s Dual-Screen Easter Egg IDs (must match sofle_oled_screen.c) */
#define OLED_MS_NONE      0U
#define OLED_MS_FIREWORKS 1U
#define OLED_MS_COUNT     8U

static const uint16_t oled_cycle_secs[OLED_CYCLE_SPD_COUNT] = {60, 300, 900, 1800, 3600, 14400};
static const char *const oled_cycle_labels[OLED_CYCLE_SPD_COUNT] = {
    "1M", "5M", "15M", "30M", "1H", "4H",
};

static const char *const host_os_names[HOST_OS_COUNT] = {"MAC", "WIN", "IOS", "LNX"};

static const char *const ring_mode_short[SOFLE_RING_MODE_COUNT] = {
    "RBM", "M84", "CMT", "BRH", "THM", "SLD", "OFF",
};

static const char *const rgb_eff_short[SOFLE_RGB_EFF_COUNT] = {
    "RIP", "CRS", "SPL", "RBM", "PIN", "BCN", "AUR", "SWL", "DRN", "STR", "BRH", "SLD", "UDG",
};

static const char *const rgb_decay_short[DECAY_COUNT] = {"SHRT", "MID", "LONG"};

static inline bool dsys_is_sys_cmd(uint32_t cmd) {
    return (cmd >= SRGB_SYS_OFF && cmd <= SRGB_SYS_RST_ALL);
}

static uint8_t dhub_current_os_slot(void) {
#if IS_ENABLED(CONFIG_ZMK_BLE)
    if (zmk_endpoint_get_selected().transport != ZMK_TRANSPORT_USB) {
        return (uint8_t)(1U + (zmk_ble_active_profile_index() % 5U));
    }
#endif
    return 0U;
}

static inline bool oled_is_linked_page(uint8_t page) {
    return (page >= SOFLE_OLED_PAGE_EYES && page < SOFLE_OLED_PAGE_COUNT);
}

static uint8_t oled_default_cycle_spd_idx(void) {
    uint16_t target = CONFIG_SOFLE_OLED_AUTO_CYCLE_SEC;
    uint8_t best = 1U; /* 5MIN default */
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

static inline int64_t oled_fx_duration_ms(uint8_t fx) {
    switch (fx) {
    case OLED_FX_ENTER:
        return 1400LL;
    case OLED_FX_CAPS:
        return 1300LL;
    case OLED_FX_TAB:
        return 1150LL;
    case OLED_FX_SPACE:
    case OLED_FX_BSPC:
        return 1000LL;
    default:
        return 0LL;
    }
}

#define SOFLE_PWR_CHAR_UUID_VAL \
    BT_UUID_128_ENCODE(0x50f1e210, 0x7a42, 0x4b91, 0x9c88, 0x50f1e0000002)

static struct bt_uuid_128 dongle_pwr_char_uuid = BT_UUID_INIT_128(SOFLE_PWR_CHAR_UUID_VAL);

struct peer_slot {
    struct bt_conn *conn;
    uint16_t val_handle;
    bool usb_powered;
    uint8_t battery_pct;
    bool battery_valid;
    int8_t side; /* -1 = unknown, 0 = Left (IS_LEFT_HALF), 1 = Right */
    bool sub_active;
    bool disc_in_flight;
    bool read_in_flight;
    uint8_t disc_retries;
    uint8_t sub_retries;
    uint8_t read_retries;
    struct bt_gatt_discover_params disc_params;
    struct bt_gatt_discover_params sub_disc_params;
    struct bt_gatt_subscribe_params sub_params;
    struct bt_gatt_read_params read_params;
    struct k_work_delayable disc_work;
    struct k_work_delayable sub_work;
    struct k_work_delayable read_work;
};

static struct peer_slot peers[MAX_PEERS];

struct dongle_rgb_state {
    bool ambient_on;
    bool indicators_on;
    bool battery_boost;
    uint8_t effect;
    uint8_t brightness;
    uint8_t saturation;
    uint16_t hue;
    uint8_t speed;
    uint8_t decay;
    bool unified_usb_ok;
    uint8_t active_layer;
    int64_t last_wake_sync_ms;
};

struct dongle_oled_state {
    uint8_t left_page;
    uint8_t right_page;
    uint8_t last_nonlinked_l;
    uint8_t last_nonlinked_r;
    bool auto_cycle;
    bool auto_random;
    uint8_t cycle_spd_idx;
    uint32_t rand_bag_mask;
    uint32_t rng_state;
    uint32_t key_count;
    int64_t boot_ref_ms;
    int64_t last_key_ms;
    int64_t last_auto_cycle_ms;
    int64_t link_epoch_ms;
    uint16_t prev_step_tick;
    uint8_t link_tick;
    uint8_t eye_gaze;
    uint8_t eye_mood;
    int16_t pet_world_x;
    bool pet_dir_left;
    bool pet_dash;
    uint8_t food_y;
    uint8_t duel_hit_ttl;
    uint8_t storm_flash_ttl;
    int64_t gaze_lock_until;
    int64_t last_link_sync_ms;
    int64_t last_link_react_ms;
    bool link_sync_dirty;
    uint8_t key_fx;
    int64_t key_fx_until_ms;
    int64_t last_fx_sync_ms;
    uint8_t milestone_kind;
    uint8_t milestone_last;
    uint8_t egg_bag_mask;
    int64_t milestone_start_ms;
    int64_t milestone_until_ms;
    uint32_t milestone_keys;
    bool milestone_auto;
    bool caps_on;
    uint8_t wpm_curr;
    uint8_t layer_idx;
    uint8_t host_os[6];          /* 0=MAC, 1=WIN, 2=IOS, 3=LNX per slot: 0=USB, 1..5=BT1..5 */
    uint8_t host_os_locked_mask; /* bits 0..5: 1=user locked via ADJUST+9, 0=auto-detect */
    /* Pending broadcast payload latches */
    bool pending_link_apply;
    bool pending_link_toast;
    uint8_t pending_meta_toast;
    bool pending_meta_save;
    uint8_t pending_meta_fx;
    uint8_t pending_meta_ms_kind;
    bool pending_meta_apply_l;
    bool pending_meta_apply_r;
    bool pending_meta_toast_l;
    bool pending_meta_toast_r;
};

static struct dongle_rgb_state drgb = {
    .ambient_on = true,
    .indicators_on = true,
    .battery_boost = false,
    .effect = SOFLE_RGB_EFF_RAINBOW,
    .brightness = 50,
    .saturation = 100,
    .hue = 190,
    .speed = 3,
    .decay = 1,
    .unified_usb_ok = false,
    .active_layer = 0,
    .last_wake_sync_ms = 0,
};

static struct dongle_oled_state doled = {
    .left_page = SOFLE_OLED_PAGE_PET,
    .right_page = SOFLE_OLED_PAGE_RADR,
    .last_nonlinked_l = SOFLE_OLED_PAGE_PET,
    .last_nonlinked_r = SOFLE_OLED_PAGE_RADR,
    .auto_cycle = IS_ENABLED(CONFIG_SOFLE_OLED_AUTO_CYCLE_DEFAULT),
    .auto_random = IS_ENABLED(CONFIG_SOFLE_OLED_AUTO_RANDOM_DEFAULT),
    .cycle_spd_idx = 1,
    .rand_bag_mask = OLED_RAND_BAG_ALL & ~(1UL << SOFLE_OLED_PAGE_PET),
    .rng_state = 0,
    .key_count = 0,
    .prev_step_tick = 0xFFFFU,
    .pet_world_x = 12,
    .food_y = 46,
    .egg_bag_mask = 0xFFU,
};

static K_MUTEX_DEFINE(dhub_lock);

/* ============================================================================
 * Flash NVS Persistence (sofle_dhub/rgb & sofle_dhub/oled)
 * ============================================================================ */
#if IS_ENABLED(CONFIG_SETTINGS)
struct dhub_saved_rgb {
    uint8_t ver;
    uint8_t ambient_on;
    uint8_t indicators_on;
    uint8_t effect;
    uint8_t brightness;
    uint8_t saturation;
    uint16_t hue;
    uint8_t speed;
    uint8_t decay;
    uint8_t pad[2];
};

struct dhub_saved_oled_v1 {
    uint8_t ver;
    uint8_t auto_cycle;
    uint8_t auto_random;
    uint8_t cycle_spd_idx;
    uint8_t left_page;
    uint8_t right_page;
    uint8_t last_nonlinked_l;
    uint8_t last_nonlinked_r;
    uint32_t key_count;
};

struct dhub_saved_oled {
    uint8_t ver;
    uint8_t auto_cycle;
    uint8_t auto_random;
    uint8_t cycle_spd_idx;
    uint8_t left_page;
    uint8_t right_page;
    uint8_t last_nonlinked_l;
    uint8_t last_nonlinked_r;
    uint32_t key_count;
    uint8_t host_os[6];
    uint8_t host_os_locked_mask;
    uint8_t pad;
};

static struct dhub_saved_rgb last_saved_rgb;
static bool has_saved_rgb;
static struct dhub_saved_oled last_saved_oled;
static bool has_saved_oled;

static void dhub_build_rgb_prefs_locked(struct dhub_saved_rgb *out) {
    memset(out, 0, sizeof(*out));
    out->ver = 1U;
    out->ambient_on = drgb.ambient_on ? 1U : 0U;
    out->indicators_on = drgb.indicators_on ? 1U : 0U;
    out->effect = drgb.effect % SOFLE_RGB_EFF_COUNT;
    out->brightness = CLAMP(drgb.brightness, BRT_MIN, 100);
    out->saturation = MIN(drgb.saturation, 100);
    out->hue = drgb.hue % 360U;
    out->speed = CLAMP(drgb.speed, SPEED_MIN, SPEED_MAX);
    out->decay = drgb.decay % DECAY_COUNT;
}

static void dhub_build_oled_prefs_locked(struct dhub_saved_oled *out) {
    memset(out, 0, sizeof(*out));
    out->ver = 3U;
    out->auto_cycle = doled.auto_cycle ? 1U : 0U;
    out->auto_random = doled.auto_random ? 1U : 0U;
    out->cycle_spd_idx = (doled.cycle_spd_idx < OLED_CYCLE_SPD_COUNT)
                             ? doled.cycle_spd_idx
                             : oled_default_cycle_spd_idx();
    out->left_page = doled.left_page % SOFLE_OLED_PAGE_COUNT;
    out->right_page = doled.right_page % SOFLE_OLED_PAGE_COUNT;
    out->last_nonlinked_l = doled.last_nonlinked_l % SOFLE_OLED_PAGE_EYES;
    out->last_nonlinked_r = doled.last_nonlinked_r % SOFLE_OLED_PAGE_EYES;
    out->key_count = doled.key_count;
    for (uint8_t i = 0; i < 6U; i++) {
        out->host_os[i] = doled.host_os[i] % HOST_OS_COUNT;
    }
    out->host_os_locked_mask = doled.host_os_locked_mask & 0x3FU;
}

static void dhub_save_work_fn(struct k_work *work) {
    ARG_UNUSED(work);
    struct dhub_saved_rgb rprefs;
    struct dhub_saved_oled oprefs;
    k_mutex_lock(&dhub_lock, K_FOREVER);
    dhub_build_rgb_prefs_locked(&rprefs);
    dhub_build_oled_prefs_locked(&oprefs);
    k_mutex_unlock(&dhub_lock);

    if (!has_saved_rgb || memcmp(&rprefs, &last_saved_rgb, sizeof(rprefs)) != 0) {
        if (settings_save_one("sofle_dhub/rgb", &rprefs, sizeof(rprefs)) == 0) {
            last_saved_rgb = rprefs;
            has_saved_rgb = true;
        }
    }
    if (!has_saved_oled || memcmp(&oprefs, &last_saved_oled, sizeof(oprefs)) != 0) {
        if (settings_save_one("sofle_dhub/oled", &oprefs, sizeof(oprefs)) == 0) {
            last_saved_oled = oprefs;
            has_saved_oled = true;
        }
    }
}
static K_WORK_DELAYABLE_DEFINE(dhub_save_work, dhub_save_work_fn);

static void dhub_queue_save(void) {
    /* Run NVS Flash writes on preemptible lowprio workqueue so BLE host sys_work_q never blocks */
    k_work_reschedule_for_queue(zmk_workqueue_lowprio_work_q(), &dhub_save_work,
                                K_MSEC(CONFIG_ZMK_SETTINGS_SAVE_DEBOUNCE));
}

static void dhub_flush_save_async(void) {
    if (k_work_delayable_is_pending(&dhub_save_work)) {
        k_work_reschedule_for_queue(zmk_workqueue_lowprio_work_q(), &dhub_save_work, K_NO_WAIT);
    }
}

static void dhub_flush_save_sync(void) {
    if (k_work_delayable_is_pending(&dhub_save_work)) {
        k_work_cancel_delayable(&dhub_save_work);
    }
    dhub_save_work_fn(NULL);
}

static int dhub_settings_set(const char *name, size_t len, settings_read_cb read_cb,
                             void *cb_arg) {
    const char *next;
    if (settings_name_steq(name, "rgb", &next) && !next && len == sizeof(struct dhub_saved_rgb)) {
        struct dhub_saved_rgb p;
        if (read_cb(cb_arg, &p, sizeof(p)) == (ssize_t)sizeof(p) && p.ver == 1U) {
            k_mutex_lock(&dhub_lock, K_FOREVER);
            drgb.ambient_on = (p.ambient_on != 0U);
            drgb.indicators_on = (p.indicators_on != 0U);
            drgb.effect = p.effect % SOFLE_RGB_EFF_COUNT;
            drgb.brightness = CLAMP(p.brightness, BRT_MIN, 100);
            drgb.saturation = MIN(p.saturation, 100);
            drgb.hue = p.hue % 360U;
            drgb.speed = CLAMP(p.speed, SPEED_MIN, SPEED_MAX);
            drgb.decay = p.decay % DECAY_COUNT;
            last_saved_rgb = p;
            has_saved_rgb = true;
            k_mutex_unlock(&dhub_lock);
            return 0;
        }
    }
    if (settings_name_steq(name, "oled", &next) && !next) {
        if (len == sizeof(struct dhub_saved_oled)) {
            struct dhub_saved_oled p;
            if (read_cb(cb_arg, &p, sizeof(p)) == (ssize_t)sizeof(p) &&
                (p.ver == 3U || p.ver == 2U)) {
                k_mutex_lock(&dhub_lock, K_FOREVER);
                doled.auto_cycle = (p.auto_cycle != 0U);
                doled.auto_random = (p.auto_random != 0U);
                doled.cycle_spd_idx = (p.cycle_spd_idx < OLED_CYCLE_SPD_COUNT)
                                          ? p.cycle_spd_idx
                                          : oled_default_cycle_spd_idx();
                doled.left_page = p.left_page % SOFLE_OLED_PAGE_COUNT;
                doled.right_page = p.right_page % SOFLE_OLED_PAGE_COUNT;
                doled.last_nonlinked_l = p.last_nonlinked_l % SOFLE_OLED_PAGE_EYES;
                doled.last_nonlinked_r = p.last_nonlinked_r % SOFLE_OLED_PAGE_EYES;
                if (oled_is_linked_page(doled.left_page)) {
                    doled.right_page = doled.left_page;
                } else if (oled_is_linked_page(doled.right_page)) {
                    doled.left_page = doled.right_page;
                }
                doled.key_count = (p.key_count < KEY_COUNT_LIMIT) ? p.key_count : 0U;
                doled.rand_bag_mask = OLED_RAND_BAG_ALL & ~(1UL << doled.left_page);
                for (uint8_t i = 0; i < 6U; i++) {
                    doled.host_os[i] = p.host_os[i] % HOST_OS_COUNT;
                }
                if (p.ver == 3U) {
                    doled.host_os_locked_mask = p.host_os_locked_mask & 0x3FU;
                    last_saved_oled = p;
                    has_saved_oled = true;
                } else {
                    /* Migrate v2 -> v3 cleanly with auto-detect enabled on all 6 slots */
                    doled.host_os_locked_mask = 0U;
                }
                k_mutex_unlock(&dhub_lock);
                return 0;
            }
        } else if (len == sizeof(struct dhub_saved_oled_v1)) {
            struct dhub_saved_oled_v1 p1;
            if (read_cb(cb_arg, &p1, sizeof(p1)) == (ssize_t)sizeof(p1) && p1.ver == 1U) {
                k_mutex_lock(&dhub_lock, K_FOREVER);
                doled.auto_cycle = (p1.auto_cycle != 0U);
                doled.auto_random = (p1.auto_random != 0U);
                doled.cycle_spd_idx = (p1.cycle_spd_idx < OLED_CYCLE_SPD_COUNT)
                                          ? p1.cycle_spd_idx
                                          : oled_default_cycle_spd_idx();
                doled.left_page = p1.left_page % SOFLE_OLED_PAGE_COUNT;
                doled.right_page = p1.right_page % SOFLE_OLED_PAGE_COUNT;
                doled.last_nonlinked_l = p1.last_nonlinked_l % SOFLE_OLED_PAGE_EYES;
                doled.last_nonlinked_r = p1.last_nonlinked_r % SOFLE_OLED_PAGE_EYES;
                if (oled_is_linked_page(doled.left_page)) {
                    doled.right_page = doled.left_page;
                } else if (oled_is_linked_page(doled.right_page)) {
                    doled.left_page = doled.right_page;
                }
                doled.key_count = (p1.key_count < KEY_COUNT_LIMIT) ? p1.key_count : 0U;
                doled.rand_bag_mask = OLED_RAND_BAG_ALL & ~(1UL << doled.left_page);
                memset(doled.host_os, 0, sizeof(doled.host_os));
                doled.host_os_locked_mask = 0U;
                /* Leave has_saved_oled false so next save migrates NVS cleanly to v3 */
                k_mutex_unlock(&dhub_lock);
                return 0;
            }
        }
    }
    return -ENOENT;
}

SETTINGS_STATIC_HANDLER_DEFINE(sofle_dhub, "sofle_dhub", NULL, dhub_settings_set, NULL, NULL);
#else
static inline void dhub_queue_save(void) {}
static inline void dhub_flush_save_async(void) {}
static inline void dhub_flush_save_sync(void) {}
#endif

/* ============================================================================
 * Crystal-Clock, Carousel, Random Bag & Packet Helpers
 * ============================================================================ */

static inline int64_t dlink_clock_phase_ms_locked(int64_t now) {
    int64_t d = (now - doled.link_epoch_ms) % LINK_PERIOD_MS;
    if (d < 0) {
        d += LINK_PERIOD_MS;
    }
    return d;
}

static inline int64_t dlink_cycle_interval_ms_locked(void) {
    uint8_t idx = MIN(doled.cycle_spd_idx, (uint8_t)(OLED_CYCLE_SPD_COUNT - 1U));
    return (int64_t)oled_cycle_secs[idx] * 1000LL;
}

static inline uint8_t dlink_active_fx_locked(int64_t now) {
    return (doled.key_fx != OLED_FX_NONE && now < doled.key_fx_until_ms) ? doled.key_fx
                                                                         : OLED_FX_NONE;
}

static inline int64_t dlink_key_ref_ms_locked(void) {
    return (doled.last_key_ms > 0) ? doled.last_key_ms : doled.boot_ref_ms;
}

static inline bool dlink_walk_is_sleeping_locked(int64_t now) {
    int64_t ref = dlink_key_ref_ms_locked();
    return (ref > 0 && (now - ref) > (SLEEP_PET_IDLE_MS + 4000LL));
}

static inline bool dlink_duel_is_standby_locked(int64_t now) {
    int64_t ref = dlink_key_ref_ms_locked();
    return (ref > 0 && (now - ref) > SLEEP_PET_IDLE_MS);
}

static inline bool dlink_fish_is_idle_locked(int64_t now) {
    int64_t ref = dlink_key_ref_ms_locked();
    return (ref > 0 && (now - ref) > (SLEEP_PET_IDLE_MS + 4000LL));
}

static inline void dlink_reset_linked_fx_locked(void) {
    doled.pet_dash = false;
    doled.food_y = 46;
    doled.duel_hit_ttl = 0;
    doled.storm_flash_ttl = 0;
    if (doled.pet_world_x < 4 || doled.pet_world_x > 48) {
        doled.pet_world_x = 12;
    }
}

static uint32_t dlink_rand_next_locked(int64_t now) {
    uint32_t x = doled.rng_state;
    if (x == 0U) {
        x = 0x6D2B79F5U ^ (uint32_t)k_cycle_get_32() ^ (uint32_t)now;
#if IS_ENABLED(CONFIG_CSPRNG_ENABLED) || IS_ENABLED(CONFIG_ENTROPY_GENERATOR)
        x ^= sys_rand32_get();
#endif
    }
    x ^= (uint32_t)k_cycle_get_32() ^ ((uint32_t)doled.key_count * 2654435761U) ^ (uint32_t)now;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    if (x == 0U) {
        x = 0xA341316CU;
    }
    doled.rng_state = x;
    return x;
}

static uint8_t dlink_pick_random_page_locked(int64_t now) {
    uint32_t cand = doled.rand_bag_mask & ~(1UL << doled.left_page);
    if (cand == 0U) {
        doled.rand_bag_mask = OLED_RAND_BAG_ALL;
        cand = doled.rand_bag_mask & ~(1UL << doled.left_page);
    }
    uint8_t list[SOFLE_OLED_PAGE_COUNT];
    uint8_t cnt = 0;
    for (uint8_t p = 0; p < SOFLE_OLED_PAGE_COUNT; p++) {
        if ((cand & (1UL << p)) != 0U) {
            list[cnt++] = p;
        }
    }
    uint8_t chosen = (cnt > 0U) ? list[dlink_rand_next_locked(now) % cnt]
                                : (uint8_t)((doled.left_page + 1U) % SOFLE_OLED_PAGE_COUNT);
    doled.rand_bag_mask &= ~(1UL << chosen);
    return chosen;
}

static uint8_t dlink_pick_milestone_egg_locked(int64_t now) {
    uint8_t last_bit = (doled.milestone_last >= 1U && doled.milestone_last <= OLED_MS_COUNT)
                           ? (uint8_t)(1U << (doled.milestone_last - 1U))
                           : 0U;
    uint8_t cand = (uint8_t)(doled.egg_bag_mask & (uint8_t)~last_bit);
    if (cand == 0U) {
        doled.egg_bag_mask = 0xFFU;
        cand = (uint8_t)(doled.egg_bag_mask & (uint8_t)~last_bit);
    }
    uint8_t list[OLED_MS_COUNT];
    uint8_t cnt = 0;
    for (uint8_t i = 0; i < OLED_MS_COUNT; i++) {
        if ((cand & (1U << i)) != 0U) {
            list[cnt++] = (uint8_t)(i + 1U);
        }
    }
    uint8_t chosen = (cnt > 0U) ? list[dlink_rand_next_locked(now) % cnt] : OLED_MS_FIREWORKS;
    doled.egg_bag_mask &= (uint8_t)~(1U << (chosen - 1U));
    doled.milestone_last = chosen;
    return chosen;
}

static bool dlink_ensure_distinct_solo_locked(void) {
    const uint8_t solo_cnt = SOFLE_OLED_PAGE_EYES;
    const uint8_t half_bank = (uint8_t)(solo_cnt / 2U);
    if (doled.last_nonlinked_l == doled.last_nonlinked_r) {
        doled.last_nonlinked_r = (uint8_t)((doled.last_nonlinked_l + half_bank) % solo_cnt);
    }
    if (!oled_is_linked_page(doled.left_page) && doled.left_page == doled.right_page) {
        doled.right_page = (uint8_t)((doled.left_page + half_bank) % solo_cnt);
        doled.last_nonlinked_l = doled.left_page;
        doled.last_nonlinked_r = doled.right_page;
        return true;
    }
    return false;
}

static void dlink_step_carousel_locked(bool forward) {
    const uint8_t solo_cnt = SOFLE_OLED_PAGE_EYES;
    const uint8_t half_bank = (uint8_t)(solo_cnt / 2U);
    uint8_t next_l = forward
                         ? (uint8_t)((doled.left_page + 1U) % SOFLE_OLED_PAGE_COUNT)
                         : (uint8_t)((doled.left_page + SOFLE_OLED_PAGE_COUNT - 1U) %
                                     SOFLE_OLED_PAGE_COUNT);
    doled.left_page = next_l;
    if (oled_is_linked_page(next_l)) {
        doled.right_page = next_l;
    } else {
        uint8_t offset =
            (uint8_t)((doled.last_nonlinked_r + solo_cnt - doled.last_nonlinked_l) % solo_cnt);
        if (offset == 0U) {
            offset = half_bank;
        }
        uint8_t next_r = (uint8_t)((next_l + offset) % solo_cnt);
        doled.right_page = next_r;
        doled.last_nonlinked_l = next_l;
        doled.last_nonlinked_r = next_r;
    }
    doled.rand_bag_mask &= ~(1UL << next_l);
}

static void dlink_step_random_carousel_locked(int64_t now) {
    uint8_t next_l = dlink_pick_random_page_locked(now);
    doled.left_page = next_l;
    if (oled_is_linked_page(next_l)) {
        doled.right_page = next_l;
    } else {
        uint8_t r_cands[SOFLE_OLED_PAGE_EYES];
        uint8_t r_cnt = 0;
        for (uint8_t p = 0; p < SOFLE_OLED_PAGE_EYES; p++) {
            if (p != next_l && p != doled.right_page) {
                r_cands[r_cnt++] = p;
            }
        }
        uint8_t next_r = (r_cnt > 0U) ? r_cands[dlink_rand_next_locked(now) % r_cnt]
                                      : (uint8_t)((next_l + 5U) % SOFLE_OLED_PAGE_EYES);
        doled.right_page = next_r;
        doled.last_nonlinked_l = next_l;
        doled.last_nonlinked_r = next_r;
    }
}

static bool dongle_compute_unified_usb_locked(void) {
    if (MAX_PEERS == 0) {
        return false;
    }
    for (int i = 0; i < MAX_PEERS; i++) {
        if (!peers[i].conn || !peers[i].usb_powered) {
            return false;
        }
    }
    return true;
}

static uint8_t dongle_min_peer_batt_locked(void) {
    uint8_t min_b = 100U;
    bool any = false;
    for (int i = 0; i < MAX_PEERS; i++) {
        if (peers[i].conn && peers[i].battery_valid && peers[i].battery_pct <= 100U) {
            if (!any || peers[i].battery_pct < min_b) {
                min_b = peers[i].battery_pct;
            }
            any = true;
        }
    }
    return any ? min_b : 100U;
}

static uint32_t dongle_pack_rgb_from(const struct dongle_rgb_state *s) {
    uint32_t brt_step = CLAMP(s->brightness / BRT_STEP, 1U, 20U);
    uint32_t sat_step = MIN(s->saturation / SAT_STEP, 10U);
    uint32_t hue_step = (s->hue / HUE_STEP) % 36U;

    uint32_t v = 0;
    v |= (s->ambient_on ? 1U : 0U) << 0;
    v |= (s->indicators_on ? 1U : 0U) << 1;
    v |= (s->battery_boost ? 1U : 0U) << 2;
    v |= ((uint32_t)(s->effect & 0xFU)) << 3;
    v |= (brt_step & 0x1FU) << 7;
    v |= (sat_step & 0xFU) << 12;
    v |= (hue_step & 0x3FU) << 16;
    v |= ((uint32_t)(s->speed & 0x7U)) << 22;
    v |= ((uint32_t)(s->decay & 0x3U)) << 25;
    v |= (s->unified_usb_ok ? 1U : 0U) << 27;
    return v;
}

static void dongle_unpack_rgb_locked(uint32_t v) {
    drgb.ambient_on = ((v >> 0) & 0x1U) != 0U;
    drgb.indicators_on = ((v >> 1) & 0x1U) != 0U;
    drgb.battery_boost = ((v >> 2) & 0x1U) != 0U;
    drgb.effect = (uint8_t)((v >> 3) & 0xFU) % SOFLE_RGB_EFF_COUNT;
    uint32_t brt_step = (v >> 7) & 0x1FU;
    drgb.brightness = (uint8_t)CLAMP(brt_step * BRT_STEP, BRT_MIN, 100U);
    uint32_t sat_step = (v >> 12) & 0xFU;
    drgb.saturation = (uint8_t)MIN(sat_step * SAT_STEP, 100U);
    uint32_t hue_step = (v >> 16) & 0x3FU;
    drgb.hue = (uint16_t)((hue_step % 36U) * HUE_STEP);
    uint32_t spd = (v >> 22) & 0x7U;
    drgb.speed = (uint8_t)CLAMP(spd, SPEED_MIN, SPEED_MAX);
    drgb.decay = (uint8_t)((v >> 25) & 0x3U) % DECAY_COUNT;
}

static uint32_t dongle_pack_link_locked(int64_t now, bool apply_page, bool show_toast) {
    int64_t phase_ms = dlink_clock_phase_ms_locked(now);
    uint8_t tick = (uint8_t)(phase_ms / LINK_FAST_MS);
    uint8_t sub_q = (uint8_t)MIN(3LL, (phase_ms % LINK_FAST_MS) / 31LL);
    uint32_t pos_enc = (uint32_t)CLAMP(doled.pet_world_x + 16, 0, 127);
    uint8_t rp = oled_is_linked_page(doled.left_page) ? doled.left_page : doled.right_page;

    uint32_t v = 0;
    v |= ((uint32_t)tick & 0xFFU) << 0;
    v |= ((uint32_t)sub_q & 0x3U) << 8;
    v |= ((uint32_t)(doled.eye_gaze & 0x7U)) << 10;
    v |= ((uint32_t)(doled.eye_mood & 0x7U)) << 13;
    v |= (pos_enc & 0x7FU) << 16;
    v |= (doled.pet_dir_left ? 1U : 0U) << 23;
    v |= (doled.pet_dash ? 1U : 0U) << 24;
    v |= ((uint32_t)(rp & 0x1FU)) << 25;
    v |= (apply_page ? 1U : 0U) << 30;
    v |= (show_toast ? 1U : 0U) << 31;
    return v;
}

/* ============================================================================
 * 1-to-2 Broadcast Work Items (run on 4KB k_sys_work_q for <15 ms latency)
 * ============================================================================ */

static void broadcast_behavior_to_peers(const char *behavior_dev, uint32_t p1, uint32_t p2) {
    struct zmk_behavior_binding binding = {
        .behavior_dev = behavior_dev,
        .param1 = p1,
        .param2 = p2,
    };
    struct zmk_behavior_binding_event ev = {
        .position = 0,
        .timestamp = k_uptime_get(),
    };
    for (uint8_t src = 0; src < MAX_PEERS; src++) {
        zmk_split_central_invoke_behavior(src, &binding, ev, true);
    }
}

static void dongle_push_rgb_work_fn(struct k_work *work) {
    ARG_UNUSED(work);
#if DT_HAS_COMPAT_STATUS_OKAY(zmk_behavior_sofle_rgb)
    k_mutex_lock(&dhub_lock, K_FOREVER);
    uint32_t packed = dongle_pack_rgb_from(&drgb);
    k_mutex_unlock(&dhub_lock);
    broadcast_behavior_to_peers(DEVICE_DT_NAME(DT_INST(0, zmk_behavior_sofle_rgb)),
                                SRGB_SYNC_STATE, packed);
#endif
}
static K_WORK_DEFINE(dongle_push_rgb_work, dongle_push_rgb_work_fn);

static void dongle_push_layer_work_fn(struct k_work *work) {
    ARG_UNUSED(work);
#if DT_HAS_COMPAT_STATUS_OKAY(zmk_behavior_sofle_rgb)
    k_mutex_lock(&dhub_lock, K_FOREVER);
    uint8_t lyr = drgb.active_layer;
    k_mutex_unlock(&dhub_lock);
    broadcast_behavior_to_peers(DEVICE_DT_NAME(DT_INST(0, zmk_behavior_sofle_rgb)),
                                SRGB_SYNC_LAYER, lyr);
#endif
}
static K_WORK_DELAYABLE_DEFINE(dongle_push_layer_work, dongle_push_layer_work_fn);

static void dongle_push_wake_work_fn(struct k_work *work) {
    ARG_UNUSED(work);
#if DT_HAS_COMPAT_STATUS_OKAY(zmk_behavior_sofle_rgb)
    broadcast_behavior_to_peers(DEVICE_DT_NAME(DT_INST(0, zmk_behavior_sofle_rgb)),
                                SRGB_SYNC_WAKE, 0U);
#endif
}
static K_WORK_DEFINE(dongle_push_wake_work, dongle_push_wake_work_fn);

/* ============================================================================
 * Reliable 1-to-2 Split System Command State Machine & Remote Single-Hand Chords
 *   - 3x retried BLE delivery (0 ms / 160 ms / 340 ms) on zmk_workqueue_lowprio_work_q()
 *   - Target-peer disconnect confirmation (650 ms ceiling, expedited on bt_conn disconnect)
 *   - Flushes all 3 Dongle NVS stores before transmitting SRGB_SYS_OFF
 *   - Detects single-hand 1.5s dual-sync chords (LCTRL+FUNC+ESC / RSHFT+RAISE+\| -> OFF*,
 *     LCTRL+FUNC+C without RAISE -> UF2* across both halves)
 * ============================================================================ */

enum dongle_chord_id {
    DCHORD_NONE = 0,
    DCHORD_L_OFF,
    DCHORD_R_OFF,
    DCHORD_L_BOOT_ALL,
};

struct dongle_sys_state {
    bool active;
    uint32_t cmd;
    uint8_t target_mask;
    uint8_t pending_mask;
    bool wait_all;
    bool flush_needed;
    uint8_t tx_count;
    int64_t start_ms;
    char done_l1[12];
};

struct dongle_chord_state {
    uint64_t left_mask;
    uint64_t right_mask;
    uint8_t active_id;
    uint8_t last_stage;
    int64_t start_ms;
};

static struct dongle_sys_state dsys;
static struct dongle_chord_state dchord;

static struct k_work_delayable dsys_exec_work;
static struct k_work_delayable dchord_work;

static uint8_t dchord_match_locked(void) {
    if (dchord.left_mask == DHUB_CHORD_L_OFF && dchord.right_mask == 0ULL) {
        return DCHORD_L_OFF;
    }
    if (dchord.right_mask == DHUB_CHORD_R_OFF && dchord.left_mask == 0ULL) {
        return DCHORD_R_OFF;
    }
    if (dchord.left_mask == DHUB_CHORD_L_BOOT &&
        (dchord.right_mask & DHUB_POS_BIT(56)) == 0ULL) {
        return DCHORD_L_BOOT_ALL;
    }
    return DCHORD_NONE;
}

static const char *dchord_label(uint8_t cid) {
    switch (cid) {
    case DCHORD_L_BOOT_ALL:
        return "UF2*";
    case DCHORD_L_OFF:
    case DCHORD_R_OFF:
        return "OFF*";
    default:
        return "";
    }
}

static void dsys_exec_work_fn(struct k_work *work) {
    ARG_UNUSED(work);
    int64_t now = k_uptime_get();
    uint32_t send_cmd = 0U;
    bool do_flush = false;
    bool finished = false;
    char toast1[12] = {0};
    char toast2[12] = {0};

    k_mutex_lock(&dhub_lock, K_FOREVER);
    if (!dsys.active) {
        k_mutex_unlock(&dhub_lock);
        return;
    }
    if (dsys.flush_needed) {
        dsys.flush_needed = false;
        do_flush = true;
    }
    k_mutex_unlock(&dhub_lock);

    if (do_flush) {
        dhub_flush_save_sync();
        sofle_dongle_led_flush_save();
        sofle_dongle_screen_flush_save();
        now = k_uptime_get();
    }

    k_mutex_lock(&dhub_lock, K_FOREVER);
    if (!dsys.active) {
        k_mutex_unlock(&dhub_lock);
        return;
    }
    if (do_flush && dsys.tx_count == 0U) {
        dsys.start_ms = now;
    }

    int64_t elapsed = now - dsys.start_ms;
    bool confirmed = dsys.wait_all ? (dsys.pending_mask == 0U)
                                   : (dsys.pending_mask != dsys.target_mask);

    if (confirmed) {
        snprintf(toast1, sizeof(toast1), "%s", dsys.done_l1);
        snprintf(toast2, sizeof(toast2), "OK");
        dsys.active = false;
        finished = true;
    } else if (elapsed >= 650LL) {
        snprintf(toast1, sizeof(toast1), "%s", dsys.done_l1);
        snprintf(toast2, sizeof(toast2), "SENT");
        dsys.active = false;
        finished = true;
    } else {
        if ((dsys.tx_count == 0U) ||
            (dsys.tx_count == 1U && elapsed >= 160LL) ||
            (dsys.tx_count == 2U && elapsed >= 340LL)) {
            send_cmd = dsys.cmd;
            dsys.tx_count++;
        }
        k_work_reschedule_for_queue(zmk_workqueue_lowprio_work_q(), &dsys_exec_work, K_MSEC(50));
    }
    k_mutex_unlock(&dhub_lock);

    if (send_cmd != 0U) {
#if DT_HAS_COMPAT_STATUS_OKAY(zmk_behavior_sofle_rgb)
        broadcast_behavior_to_peers(DEVICE_DT_NAME(DT_INST(0, zmk_behavior_sofle_rgb)),
                                    send_cmd, 0U);
#endif
    }
    if (finished && toast1[0] != '\0') {
        sofle_oled_notify_system(toast1, toast2);
    }
}
static K_WORK_DELAYABLE_DEFINE(dsys_exec_work, dsys_exec_work_fn);

static void dsys_start_action(uint32_t cmd, bool already_tx_by_global) {
    char t1[12] = {0};
    char t2[12] = {0};
    char done_l1[12] = {0};
    bool err_offline = false;
    bool flush_needed = false;
    bool flush_offline = false;
    uint8_t target_mask = 0U;
    bool wait_all = true;

    k_mutex_lock(&dhub_lock, K_FOREVER);
    if (dsys.active) {
        k_mutex_unlock(&dhub_lock);
        return;
    }

    uint8_t all_conn_mask = 0U;
    uint8_t side0_mask = 0U;
    uint8_t side1_mask = 0U;
    uint8_t unk_mask = 0U;
    for (int i = 0; i < MAX_PEERS; i++) {
        if (peers[i].conn != NULL) {
            uint8_t bit = (uint8_t)(1U << i);
            all_conn_mask |= bit;
            if (peers[i].side == 0) {
                side0_mask |= bit;
            } else if (peers[i].side == 1) {
                side1_mask |= bit;
            } else {
                unk_mask |= bit;
            }
        }
    }

    switch (cmd) {
    case SRGB_SYS_OFF:
        if (all_conn_mask == 0U) {
            snprintf(t1, sizeof(t1), "KBD");
            snprintf(t2, sizeof(t2), "OFF");
            err_offline = true;
            flush_offline = true;
        } else {
            target_mask = all_conn_mask;
            wait_all = true;
            flush_needed = true;
            snprintf(t1, sizeof(t1), "PWR");
            snprintf(t2, sizeof(t2), "OFF*");
            snprintf(done_l1, sizeof(done_l1), "PWR");
        }
        break;
    case SRGB_SYS_BOOT_ALL:
        if (all_conn_mask == 0U) {
            snprintf(t1, sizeof(t1), "KBD");
            snprintf(t2, sizeof(t2), "OFF");
            err_offline = true;
        } else {
            target_mask = all_conn_mask;
            wait_all = true;
            snprintf(t1, sizeof(t1), "UF2");
            snprintf(t2, sizeof(t2), "L+R");
            snprintf(done_l1, sizeof(done_l1), "UF2");
        }
        break;
    case SRGB_SYS_RST_ALL:
        if (all_conn_mask == 0U) {
            snprintf(t1, sizeof(t1), "KBD");
            snprintf(t2, sizeof(t2), "OFF");
            err_offline = true;
        } else {
            target_mask = all_conn_mask;
            wait_all = true;
            snprintf(t1, sizeof(t1), "RST");
            snprintf(t2, sizeof(t2), "L+R");
            snprintf(done_l1, sizeof(done_l1), "RST");
        }
        break;
    case SRGB_SYS_BOOT_L:
    case SRGB_SYS_RST_L:
        if (side0_mask != 0U) {
            target_mask = side0_mask;
            wait_all = true;
        } else if (unk_mask != 0U) {
            target_mask = unk_mask;
            wait_all = false;
        } else {
            snprintf(t1, sizeof(t1), "L");
            snprintf(t2, sizeof(t2), "OFF");
            err_offline = true;
        }
        if (!err_offline) {
            bool is_boot = (cmd == SRGB_SYS_BOOT_L);
            snprintf(t1, sizeof(t1), "%s", is_boot ? "UF2" : "RST");
            snprintf(t2, sizeof(t2), "L");
            snprintf(done_l1, sizeof(done_l1), "%s", is_boot ? "UF2 L" : "RST L");
        }
        break;
    case SRGB_SYS_BOOT_R:
    case SRGB_SYS_RST_R:
        if (side1_mask != 0U) {
            target_mask = side1_mask;
            wait_all = true;
        } else if (unk_mask != 0U) {
            target_mask = unk_mask;
            wait_all = false;
        } else {
            snprintf(t1, sizeof(t1), "R");
            snprintf(t2, sizeof(t2), "OFF");
            err_offline = true;
        }
        if (!err_offline) {
            bool is_boot = (cmd == SRGB_SYS_BOOT_R);
            snprintf(t1, sizeof(t1), "%s", is_boot ? "UF2" : "RST");
            snprintf(t2, sizeof(t2), "R");
            snprintf(done_l1, sizeof(done_l1), "%s", is_boot ? "UF2 R" : "RST R");
        }
        break;
    default:
        k_mutex_unlock(&dhub_lock);
        return;
    }

    if (!err_offline && target_mask != 0U) {
        dsys.active = true;
        dsys.cmd = cmd;
        dsys.target_mask = target_mask;
        dsys.pending_mask = target_mask;
        dsys.wait_all = wait_all;
        dsys.flush_needed = flush_needed;
        dsys.start_ms = k_uptime_get();
        dsys.tx_count = already_tx_by_global ? 1U : 0U;
        snprintf(dsys.done_l1, sizeof(dsys.done_l1), "%s", done_l1);
        dchord.active_id = DCHORD_NONE;
        dchord.last_stage = 0U;
        k_work_cancel_delayable(&dchord_work);
        k_work_reschedule_for_queue(zmk_workqueue_lowprio_work_q(), &dsys_exec_work,
                                    (flush_needed || !already_tx_by_global) ? K_NO_WAIT
                                                                            : K_MSEC(50));
    }
    k_mutex_unlock(&dhub_lock);

    if (flush_offline) {
        dhub_flush_save_async();
    }
    if (t1[0] != '\0') {
        sofle_oled_notify_system(t1, t2);
    }
}

static void dchord_work_fn(struct k_work *work) {
    ARG_UNUSED(work);
    char t1[12] = {0};
    char t2[12] = {0};
    uint32_t trigger_cmd = 0U;

    k_mutex_lock(&dhub_lock, K_FOREVER);
    if (dchord.active_id == DCHORD_NONE || dsys.active) {
        k_mutex_unlock(&dhub_lock);
        return;
    }

    int64_t elapsed = k_uptime_get() - dchord.start_ms;
    uint8_t cid = dchord.active_id;
    const char *lbl = dchord_label(cid);

    if (elapsed < 350LL) {
        k_work_reschedule_for_queue(zmk_workqueue_lowprio_work_q(), &dchord_work,
                                    K_MSEC(DHUB_CHORD_TICK_MS));
    } else if (elapsed < 700LL) {
        if (dchord.last_stage < 1U) {
            dchord.last_stage = 1U;
            snprintf(t1, sizeof(t1), "%s", lbl);
            snprintf(t2, sizeof(t2), "25%%");
        }
        k_work_reschedule_for_queue(zmk_workqueue_lowprio_work_q(), &dchord_work,
                                    K_MSEC(DHUB_CHORD_TICK_MS));
    } else if (elapsed < 1100LL) {
        if (dchord.last_stage < 2U) {
            dchord.last_stage = 2U;
            snprintf(t1, sizeof(t1), "%s", lbl);
            snprintf(t2, sizeof(t2), "50%%");
        }
        k_work_reschedule_for_queue(zmk_workqueue_lowprio_work_q(), &dchord_work,
                                    K_MSEC(DHUB_CHORD_TICK_MS));
    } else if (elapsed < DHUB_CHORD_HOLD_MS) {
        if (dchord.last_stage < 3U) {
            dchord.last_stage = 3U;
            snprintf(t1, sizeof(t1), "%s", lbl);
            snprintf(t2, sizeof(t2), "75%%");
        }
        k_work_reschedule_for_queue(zmk_workqueue_lowprio_work_q(), &dchord_work,
                                    K_MSEC(DHUB_CHORD_TICK_MS));
    } else {
        if (cid == DCHORD_L_BOOT_ALL) {
            trigger_cmd = SRGB_SYS_BOOT_ALL;
        } else if (cid == DCHORD_L_OFF || cid == DCHORD_R_OFF) {
            trigger_cmd = SRGB_SYS_OFF;
        }
        dchord.active_id = DCHORD_NONE;
        dchord.last_stage = 0U;
    }
    k_mutex_unlock(&dhub_lock);

    if (trigger_cmd != 0U) {
        dsys_start_action(trigger_cmd, false);
    } else if (t1[0] != '\0') {
        sofle_oled_notify_system(t1, t2);
    }
}
static K_WORK_DELAYABLE_DEFINE(dchord_work, dchord_work_fn);

static void dongle_push_link_work_fn(struct k_work *work) {
    ARG_UNUSED(work);
#if DT_HAS_COMPAT_STATUS_OKAY(zmk_behavior_sofle_oled)
    int64_t now = k_uptime_get();
    k_mutex_lock(&dhub_lock, K_FOREVER);
    bool apply_p = doled.pending_link_apply;
    bool toast_p = doled.pending_link_toast;
    doled.pending_link_apply = false;
    doled.pending_link_toast = false;
    uint32_t packed = dongle_pack_link_locked(now, apply_p, toast_p);
    k_mutex_unlock(&dhub_lock);
    broadcast_behavior_to_peers(DEVICE_DT_NAME(DT_INST(0, zmk_behavior_sofle_oled)),
                                OLED_SYNC_LINK, packed);
#endif
}
static K_WORK_DELAYABLE_DEFINE(dongle_push_link_work, dongle_push_link_work_fn);

static void dongle_push_meta_work_fn(struct k_work *work) {
    ARG_UNUSED(work);
#if DT_HAS_COMPAT_STATUS_OKAY(zmk_behavior_sofle_oled)
    k_mutex_lock(&dhub_lock, K_FOREVER);
    uint8_t toast_kind = doled.pending_meta_toast;
    bool save_nvs = doled.pending_meta_save;
    uint8_t fx_send = doled.pending_meta_fx;
    uint8_t ms_kind = doled.pending_meta_ms_kind;
    bool apply_l = doled.pending_meta_apply_l;
    bool apply_r = doled.pending_meta_apply_r;
    bool toast_l = doled.pending_meta_toast_l;
    bool toast_r = doled.pending_meta_toast_r;
    doled.pending_meta_toast = 0;
    doled.pending_meta_save = false;
    doled.pending_meta_fx = 0;
    doled.pending_meta_ms_kind = 0;
    doled.pending_meta_apply_l = false;
    doled.pending_meta_apply_r = false;
    doled.pending_meta_toast_l = false;
    doled.pending_meta_toast_r = false;

    uint8_t spd = MIN(doled.cycle_spd_idx, (uint8_t)(OLED_CYCLE_SPD_COUNT - 1U));
    uint8_t lp = doled.left_page % SOFLE_OLED_PAGE_COUNT;
    uint8_t rp = doled.right_page % SOFLE_OLED_PAGE_COUNT;
    uint32_t packed = (doled.auto_cycle ? 1U : 0U) | (((uint32_t)spd & 0x7U) << 1) |
                      (((uint32_t)toast_kind & 0x3U) << 4) | ((save_nvs ? 1U : 0U) << 6) |
                      (((uint32_t)fx_send & 0x7U) << 7) | ((doled.auto_random ? 1U : 0U) << 10) |
                      (((uint32_t)ms_kind & 0xFU) << 11) | (((uint32_t)lp & 0x1FU) << 15) |
                      (((uint32_t)rp & 0x1FU) << 20) | ((apply_l ? 1U : 0U) << 25) |
                      ((apply_r ? 1U : 0U) << 26) | ((toast_l ? 1U : 0U) << 27) |
                      ((toast_r ? 1U : 0U) << 28);
    k_mutex_unlock(&dhub_lock);

    broadcast_behavior_to_peers(DEVICE_DT_NAME(DT_INST(0, zmk_behavior_sofle_oled)),
                                OLED_SYNC_META, packed);
#endif
}
static K_WORK_DELAYABLE_DEFINE(dongle_push_meta_work, dongle_push_meta_work_fn);

static void dhub_queue_link_sync_locked(int64_t now, bool apply_page, bool show_toast,
                                        k_timeout_t delay) {
    if (apply_page) {
        doled.pending_link_apply = true;
    }
    if (show_toast) {
        doled.pending_link_toast = true;
    }
    doled.last_link_sync_ms = now;
    k_work_reschedule(&dongle_push_link_work, delay);
}

static void dhub_queue_meta_pages_locked(bool apply_l, bool apply_r, bool toast_l, bool toast_r,
                                         uint8_t toast_kind, bool save_nvs, k_timeout_t delay) {
    if (apply_l) {
        doled.pending_meta_apply_l = true;
    }
    if (apply_r) {
        doled.pending_meta_apply_r = true;
    }
    if (toast_l) {
        doled.pending_meta_toast_l = true;
    }
    if (toast_r) {
        doled.pending_meta_toast_r = true;
    }
    if (toast_kind != 0U) {
        doled.pending_meta_toast = toast_kind;
    }
    if (save_nvs) {
        doled.pending_meta_save = true;
    }
    k_work_reschedule(&dongle_push_meta_work, delay);
}

static void dhub_queue_fx_sync_locked(int64_t now, uint8_t fx) {
    if (fx == OLED_FX_NONE || (now - doled.last_fx_sync_ms) < 350LL) {
        return;
    }
    doled.last_fx_sync_ms = now;
    doled.pending_meta_fx = fx;
    k_work_reschedule(&dongle_push_meta_work, K_NO_WAIT);
}

static void dhub_queue_milestone_sync_locked(uint8_t kind) {
    doled.pending_meta_ms_kind = kind;
    k_work_reschedule(&dongle_push_meta_work, K_NO_WAIT);
}

static void dhub_queue_connect_sync(void) {
    /* Stagger connect-time GATT writes so peripheral RX queues never saturate */
    int64_t now = k_uptime_get();
    k_work_submit(&dongle_push_rgb_work);
    k_work_reschedule(&dongle_push_layer_work, K_MSEC(120));
    k_mutex_lock(&dhub_lock, K_FOREVER);
    dhub_queue_meta_pages_locked(true, true, false, false, 0, false, K_MSEC(240));
    dhub_queue_link_sync_locked(now, oled_is_linked_page(doled.left_page), false, K_MSEC(360));
    k_mutex_unlock(&dhub_lock);
}

/* ============================================================================
 * Multi-Layer Automatic Host OS Detection (0=MAC, 1=WIN, 2=IOS, 3=LNX)
 *   Layer 1: BLE GATT Host Fingerprinter (ANCS->IOS, DIS PnP/Mfr->MAC/WIN/LNX,
 *            AMS/CTS fallback->MAC) on BT_CONN_ROLE_PERIPHERAL host links
 *   Layer 2: Passive USB & BLE HID Auto-Inference (NUM_LOCK->WIN, shortcut votes)
 *   Layer 3: Manual Override / Auto Re-enable (ADJUST+9 = OLED_OS 5-step cycle)
 * ============================================================================ */

static uint8_t os_mod_mask;
static uint8_t os_vote_mac;
static uint8_t os_vote_win;
static uint8_t os_vote_lnx;

static void dhub_reset_os_votes_locked(void) {
    os_vote_mac = 0U;
    os_vote_win = 0U;
    os_vote_lnx = 0U;
}

static bool dhub_set_host_os_for_slot(uint8_t slot, uint8_t os_id, bool manual_lock) {
    if (slot >= 6U || os_id >= HOST_OS_COUNT) {
        return false;
    }
    uint8_t bit = (uint8_t)(1U << slot);
    bool changed = false;
    k_mutex_lock(&dhub_lock, K_FOREVER);
    if (manual_lock) {
        if (doled.host_os[slot] != os_id || (doled.host_os_locked_mask & bit) == 0U) {
            doled.host_os[slot] = os_id;
            doled.host_os_locked_mask |= bit;
            changed = true;
        }
    } else {
        if ((doled.host_os_locked_mask & bit) == 0U && doled.host_os[slot] != os_id) {
            doled.host_os[slot] = os_id;
            changed = true;
        }
    }
    k_mutex_unlock(&dhub_lock);
    if (changed) {
        dhub_queue_save();
    }
    return changed;
}

#if IS_ENABLED(CONFIG_ZMK_BLE)
enum host_probe_step {
    HPROBE_IDLE = 0,
    HPROBE_ANCS,      /* Step 1: Apple ANCS (7905F431...) -> IOS (2) */
    HPROBE_DIS,       /* Step 2a: Device Information Service (0x180A) */
    HPROBE_DIS_PNP_D, /* Step 2b: PnP ID characteristic (0x2A50) */
    HPROBE_DIS_PNP_R, /* Step 2c: Read PnP ID vendor ID -> MAC/WIN/LNX */
    HPROBE_DIS_MFR_D, /* Step 2d: Manufacturer Name characteristic (0x2A29) */
    HPROBE_DIS_MFR_R, /* Step 2e: Read Manufacturer Name -> MAC/WIN/LNX */
    HPROBE_AMS,       /* Step 3a: Apple Media Service (89D3502B...) -> MAC (0) */
    HPROBE_CTS,       /* Step 3b: Current Time Service (0x1805) -> MAC (0) */
    HPROBE_DONE,
};

static struct bt_uuid_128 host_ancs_svc_uuid = BT_UUID_INIT_128(
    BT_UUID_128_ENCODE(0x7905f431, 0xb5ce, 0x4e99, 0xa40f, 0x4b1e122d00d0));
static struct bt_uuid_128 host_ams_svc_uuid = BT_UUID_INIT_128(
    BT_UUID_128_ENCODE(0x89d3502b, 0x0f36, 0x433a, 0x8ef4, 0xc502ad55f8dc));
static struct bt_uuid_16 host_dis_svc_uuid = BT_UUID_INIT_16(0x180AU);
static struct bt_uuid_16 host_pnp_chr_uuid = BT_UUID_INIT_16(0x2A50U);
static struct bt_uuid_16 host_mfr_chr_uuid = BT_UUID_INIT_16(0x2A29U);
static struct bt_uuid_16 host_cts_svc_uuid = BT_UUID_INIT_16(0x1805U);

struct host_os_probe_ctx {
    struct bt_conn *conn;
    uint8_t step;
    uint8_t bt_slot; /* 1..5 matching active ZMK BLE profile */
    uint8_t retries;
    bool in_flight;
    uint16_t dis_start;
    uint16_t dis_end;
    uint16_t val_handle;
    struct bt_gatt_discover_params disc_params;
    struct bt_gatt_read_params read_params;
};

static struct host_os_probe_ctx host_probe;
static struct k_work_delayable host_probe_work;

static bool host_str_contains_ci(const char *hay, const char *needle) {
    if (!hay || !needle || !needle[0]) {
        return false;
    }
    for (const char *p = hay; *p != '\0'; p++) {
        const char *a = p;
        const char *b = needle;
        while (*a != '\0' && *b != '\0') {
            unsigned char ca = (unsigned char)*a;
            unsigned char cb = (unsigned char)*b;
            if (ca >= 'A' && ca <= 'Z') {
                ca = (unsigned char)(ca + ('a' - 'A'));
            }
            if (cb >= 'A' && cb <= 'Z') {
                cb = (unsigned char)(cb + ('a' - 'A'));
            }
            if (ca != cb) {
                break;
            }
            a++;
            b++;
        }
        if (*b == '\0') {
            return true;
        }
    }
    return false;
}

static uint8_t host_probe_disc_cb(struct bt_conn *conn, const struct bt_gatt_attr *attr,
                                  struct bt_gatt_discover_params *params) {
    ARG_UNUSED(params);
    int8_t detected_os = -1;
    uint8_t slot = 0U;

    k_mutex_lock(&dhub_lock, K_FOREVER);
    if (host_probe.conn != conn) {
        k_mutex_unlock(&dhub_lock);
        return BT_GATT_ITER_STOP;
    }
    host_probe.in_flight = false;
    host_probe.retries = 0U;
    slot = host_probe.bt_slot;

    switch (host_probe.step) {
    case HPROBE_ANCS:
        if (attr != NULL) {
            detected_os = 2; /* IOS (ANCS is exclusive to iPhone/iPad) */
            host_probe.step = HPROBE_DONE;
        } else {
            host_probe.step = HPROBE_DIS;
        }
        break;
    case HPROBE_DIS:
        if (attr != NULL) {
            const struct bt_gatt_service_val *svc =
                (const struct bt_gatt_service_val *)attr->user_data;
            host_probe.dis_start = attr->handle;
            host_probe.dis_end = svc ? svc->end_handle : BT_ATT_LAST_ATTRIBUTE_HANDLE;
            if (host_probe.dis_start != 0U && host_probe.dis_end >= host_probe.dis_start) {
                host_probe.step = HPROBE_DIS_PNP_D;
            } else {
                host_probe.step = HPROBE_AMS;
            }
        } else {
            host_probe.step = HPROBE_AMS;
        }
        break;
    case HPROBE_DIS_PNP_D:
        if (attr != NULL) {
            host_probe.val_handle = bt_gatt_attr_value_handle(attr);
            host_probe.step = (host_probe.val_handle != 0U) ? HPROBE_DIS_PNP_R : HPROBE_DIS_MFR_D;
        } else {
            host_probe.step = HPROBE_DIS_MFR_D;
        }
        break;
    case HPROBE_DIS_MFR_D:
        if (attr != NULL) {
            host_probe.val_handle = bt_gatt_attr_value_handle(attr);
            host_probe.step = (host_probe.val_handle != 0U) ? HPROBE_DIS_MFR_R : HPROBE_AMS;
        } else {
            host_probe.step = HPROBE_AMS;
        }
        break;
    case HPROBE_AMS:
        if (attr != NULL) {
            detected_os = 0; /* MAC (AMS without ANCS) */
            host_probe.step = HPROBE_DONE;
        } else {
            host_probe.step = HPROBE_CTS;
        }
        break;
    case HPROBE_CTS:
        if (attr != NULL) {
            detected_os = 0; /* MAC (CTS fallback) */
        }
        host_probe.step = HPROBE_DONE;
        break;
    default:
        host_probe.step = HPROBE_DONE;
        break;
    }

    if (host_probe.step != HPROBE_DONE && host_probe.step != HPROBE_IDLE) {
        k_work_reschedule_for_queue(zmk_workqueue_lowprio_work_q(), &host_probe_work, K_MSEC(40));
    }
    k_mutex_unlock(&dhub_lock);

    if (detected_os >= 0 && slot >= 1U && slot <= 5U) {
        (void)dhub_set_host_os_for_slot(slot, (uint8_t)detected_os, false);
    }
    return BT_GATT_ITER_STOP;
}

static uint8_t host_probe_read_cb(struct bt_conn *conn, uint8_t err,
                                  struct bt_gatt_read_params *params, const void *data,
                                  uint16_t length) {
    ARG_UNUSED(params);
    int8_t detected_os = -1;
    uint8_t slot = 0U;

    k_mutex_lock(&dhub_lock, K_FOREVER);
    if (host_probe.conn != conn) {
        k_mutex_unlock(&dhub_lock);
        return BT_GATT_ITER_STOP;
    }
    host_probe.in_flight = false;
    host_probe.retries = 0U;
    slot = host_probe.bt_slot;

    if (host_probe.step == HPROBE_DIS_PNP_R) {
        if (!err && data != NULL && length >= 3U) {
            const uint8_t *b = (const uint8_t *)data;
            uint16_t vid = (uint16_t)b[1] | ((uint16_t)b[2] << 8);
            if (vid == 0x004CU || vid == 0x05ACU) {
                detected_os = 0; /* MAC (Apple BT SIG / USB-IF) */
            } else if (vid == 0x0006U || vid == 0x045EU) {
                detected_os = 1; /* WIN (Microsoft BT SIG / USB-IF) */
            } else if (vid == 0x001DU || vid == 0x1D6BU) {
                detected_os = 3; /* LNX (BlueZ / Linux Foundation) */
            }
        }
        host_probe.step = (detected_os >= 0) ? HPROBE_DONE : HPROBE_DIS_MFR_D;
    } else if (host_probe.step == HPROBE_DIS_MFR_R) {
        if (!err && data != NULL && length >= 1U) {
            char mfr[32];
            size_t n = MIN((size_t)length, sizeof(mfr) - 1U);
            memcpy(mfr, data, n);
            mfr[n] = '\0';
            if (host_str_contains_ci(mfr, "apple")) {
                detected_os = 0; /* MAC */
            } else if (host_str_contains_ci(mfr, "microsoft")) {
                detected_os = 1; /* WIN */
            } else if (host_str_contains_ci(mfr, "bluez") ||
                       host_str_contains_ci(mfr, "linux")) {
                detected_os = 3; /* LNX */
            }
        }
        host_probe.step = (detected_os >= 0) ? HPROBE_DONE : HPROBE_AMS;
    } else {
        host_probe.step = HPROBE_DONE;
    }

    if (host_probe.step != HPROBE_DONE && host_probe.step != HPROBE_IDLE) {
        k_work_reschedule_for_queue(zmk_workqueue_lowprio_work_q(), &host_probe_work, K_MSEC(40));
    }
    k_mutex_unlock(&dhub_lock);

    if (detected_os >= 0 && slot >= 1U && slot <= 5U) {
        (void)dhub_set_host_os_for_slot(slot, (uint8_t)detected_os, false);
    }
    return BT_GATT_ITER_STOP;
}

static void host_probe_work_fn(struct k_work *work) {
    ARG_UNUSED(work);
    uint8_t cur_bt_slot = (uint8_t)(1U + (zmk_ble_active_profile_index() % 5U));

    k_mutex_lock(&dhub_lock, K_FOREVER);
    struct bt_conn *conn = host_probe.conn ? bt_conn_ref(host_probe.conn) : NULL;
    if (!conn || host_probe.in_flight || host_probe.step == HPROBE_IDLE ||
        host_probe.step == HPROBE_DONE) {
        k_mutex_unlock(&dhub_lock);
        if (conn) {
            bt_conn_unref(conn);
        }
        return;
    }

    /* Refresh active BLE slot on initial step; skip GATT traffic if slot is manually locked */
    if (host_probe.step == HPROBE_ANCS) {
        host_probe.bt_slot = cur_bt_slot;
    }
    if ((doled.host_os_locked_mask & (uint8_t)(1U << host_probe.bt_slot)) != 0U) {
        host_probe.step = HPROBE_DONE;
        k_mutex_unlock(&dhub_lock);
        bt_conn_unref(conn);
        return;
    }

    bool do_read = false;
    host_probe.in_flight = true;

    if (host_probe.step == HPROBE_DIS_PNP_R || host_probe.step == HPROBE_DIS_MFR_R) {
        do_read = true;
        memset(&host_probe.read_params, 0, sizeof(host_probe.read_params));
        host_probe.read_params.func = host_probe_read_cb;
        host_probe.read_params.handle_count = 1U;
        host_probe.read_params.single.handle = host_probe.val_handle;
        host_probe.read_params.single.offset = 0U;
    } else {
        memset(&host_probe.disc_params, 0, sizeof(host_probe.disc_params));
        host_probe.disc_params.func = host_probe_disc_cb;
        switch (host_probe.step) {
        case HPROBE_ANCS:
            host_probe.disc_params.uuid = &host_ancs_svc_uuid.uuid;
            host_probe.disc_params.start_handle = BT_ATT_FIRST_ATTRIBUTE_HANDLE;
            host_probe.disc_params.end_handle = BT_ATT_LAST_ATTRIBUTE_HANDLE;
            host_probe.disc_params.type = BT_GATT_DISCOVER_PRIMARY;
            break;
        case HPROBE_DIS:
            host_probe.disc_params.uuid = &host_dis_svc_uuid.uuid;
            host_probe.disc_params.start_handle = BT_ATT_FIRST_ATTRIBUTE_HANDLE;
            host_probe.disc_params.end_handle = BT_ATT_LAST_ATTRIBUTE_HANDLE;
            host_probe.disc_params.type = BT_GATT_DISCOVER_PRIMARY;
            break;
        case HPROBE_DIS_PNP_D:
            host_probe.disc_params.uuid = &host_pnp_chr_uuid.uuid;
            host_probe.disc_params.start_handle = host_probe.dis_start;
            host_probe.disc_params.end_handle = host_probe.dis_end;
            host_probe.disc_params.type = BT_GATT_DISCOVER_CHARACTERISTIC;
            break;
        case HPROBE_DIS_MFR_D:
            host_probe.disc_params.uuid = &host_mfr_chr_uuid.uuid;
            host_probe.disc_params.start_handle = host_probe.dis_start;
            host_probe.disc_params.end_handle = host_probe.dis_end;
            host_probe.disc_params.type = BT_GATT_DISCOVER_CHARACTERISTIC;
            break;
        case HPROBE_AMS:
            host_probe.disc_params.uuid = &host_ams_svc_uuid.uuid;
            host_probe.disc_params.start_handle = BT_ATT_FIRST_ATTRIBUTE_HANDLE;
            host_probe.disc_params.end_handle = BT_ATT_LAST_ATTRIBUTE_HANDLE;
            host_probe.disc_params.type = BT_GATT_DISCOVER_PRIMARY;
            break;
        case HPROBE_CTS:
            host_probe.disc_params.uuid = &host_cts_svc_uuid.uuid;
            host_probe.disc_params.start_handle = BT_ATT_FIRST_ATTRIBUTE_HANDLE;
            host_probe.disc_params.end_handle = BT_ATT_LAST_ATTRIBUTE_HANDLE;
            host_probe.disc_params.type = BT_GATT_DISCOVER_PRIMARY;
            break;
        default:
            host_probe.in_flight = false;
            host_probe.step = HPROBE_DONE;
            k_mutex_unlock(&dhub_lock);
            bt_conn_unref(conn);
            return;
        }
    }
    k_mutex_unlock(&dhub_lock);

    int err = do_read ? bt_gatt_read(conn, &host_probe.read_params)
                      : bt_gatt_discover(conn, &host_probe.disc_params);
    if (err != 0) {
        k_mutex_lock(&dhub_lock, K_FOREVER);
        if (host_probe.conn == conn) {
            host_probe.in_flight = false;
            if ((err == -ENOMEM || err == -EAGAIN || err == -EBUSY || err == -EACCES) &&
                host_probe.retries < 4U) {
                host_probe.retries++;
                k_work_reschedule_for_queue(zmk_workqueue_lowprio_work_q(), &host_probe_work,
                                            K_MSEC(500));
            } else {
                host_probe.step = HPROBE_DONE;
            }
        }
        k_mutex_unlock(&dhub_lock);
    }
    bt_conn_unref(conn);
}
static K_WORK_DELAYABLE_DEFINE(host_probe_work, host_probe_work_fn);

static void host_probe_on_connected(struct bt_conn *conn) {
    struct bt_conn *old_conn = NULL;
    k_mutex_lock(&dhub_lock, K_FOREVER);
    if (host_probe.conn != NULL) {
        old_conn = host_probe.conn;
        k_work_cancel_delayable(&host_probe_work);
    }
    host_probe.conn = bt_conn_ref(conn);
    host_probe.step = HPROBE_ANCS;
    host_probe.bt_slot = 1U;
    host_probe.retries = 0U;
    host_probe.in_flight = false;
    host_probe.dis_start = 0U;
    host_probe.dis_end = 0U;
    host_probe.val_handle = 0U;
    dhub_reset_os_votes_locked();
    /* Wait 900 ms so BLE HID pairing/encryption settles cleanly before GATT probe */
    k_work_reschedule_for_queue(zmk_workqueue_lowprio_work_q(), &host_probe_work, K_MSEC(900));
    k_mutex_unlock(&dhub_lock);

    if (old_conn != NULL) {
        bt_conn_unref(old_conn);
    }
}

static bool host_probe_on_disconnected(struct bt_conn *conn) {
    struct bt_conn *old_conn = NULL;
    k_mutex_lock(&dhub_lock, K_FOREVER);
    if (host_probe.conn != conn) {
        k_mutex_unlock(&dhub_lock);
        return false;
    }
    old_conn = host_probe.conn;
    host_probe.conn = NULL;
    host_probe.step = HPROBE_IDLE;
    host_probe.in_flight = false;
    host_probe.retries = 0U;
    host_probe.dis_start = 0U;
    host_probe.dis_end = 0U;
    host_probe.val_handle = 0U;
    k_work_cancel_delayable(&host_probe_work);
    dhub_reset_os_votes_locked();
    os_mod_mask = 0U;
    k_mutex_unlock(&dhub_lock);

    if (old_conn != NULL) {
        bt_conn_unref(old_conn);
    }
    return true;
}

static void host_probe_rearm_locked(uint8_t os_slot) {
    if (os_slot >= 1U && os_slot <= 5U && host_probe.conn != NULL && !host_probe.in_flight) {
        host_probe.step = HPROBE_ANCS;
        host_probe.bt_slot = os_slot;
        host_probe.retries = 0U;
        host_probe.dis_start = 0U;
        host_probe.dis_end = 0U;
        host_probe.val_handle = 0U;
        k_work_reschedule_for_queue(zmk_workqueue_lowprio_work_q(), &host_probe_work, K_MSEC(50));
    }
}
#else
static inline void host_probe_on_connected(struct bt_conn *conn) { ARG_UNUSED(conn); }
static inline bool host_probe_on_disconnected(struct bt_conn *conn) {
    ARG_UNUSED(conn);
    return false;
}
static inline void host_probe_rearm_locked(uint8_t os_slot) { ARG_UNUSED(os_slot); }
#endif /* CONFIG_ZMK_BLE */

void sofle_dongle_set_host_os_hint(uint8_t os_id, bool manual_lock) {
    uint8_t slot = dhub_current_os_slot();
    (void)dhub_set_host_os_for_slot(slot, os_id, manual_lock);
}

void sofle_dongle_set_host_os_auto(void) {
    uint8_t slot = dhub_current_os_slot();
    uint8_t bit = (uint8_t)(1U << slot);
    bool changed = false;
    k_mutex_lock(&dhub_lock, K_FOREVER);
    if ((doled.host_os_locked_mask & bit) != 0U) {
        doled.host_os_locked_mask &= (uint8_t)~bit;
        changed = true;
    }
    dhub_reset_os_votes_locked();
    host_probe_rearm_locked(slot);
    k_mutex_unlock(&dhub_lock);
    if (changed) {
        dhub_queue_save();
    }
}

/* ============================================================================
 * Multi-Peripheral 3-Byte GATT Telemetry Monitor [usb_vbus, batt_pct, side_id]
 * ============================================================================ */

static int peer_index_by_conn_locked(struct bt_conn *conn) {
    for (int i = 0; i < MAX_PEERS; i++) {
        if (peers[i].conn == conn) {
            return i;
        }
    }
    return -1;
}

static void dongle_apply_peer_telemetry(struct bt_conn *conn, bool usb_on, int16_t batt_pct,
                                        int8_t side_id, bool force_sync) {
    k_mutex_lock(&dhub_lock, K_FOREVER);
    int idx = peer_index_by_conn_locked(conn);
    if (idx < 0) {
        k_mutex_unlock(&dhub_lock);
        return;
    }
    bool prev_uni = drgb.unified_usb_ok;
    peers[idx].usb_powered = usb_on;
    if (batt_pct > 0 && batt_pct <= 100) {
        peers[idx].battery_pct = (uint8_t)batt_pct;
        peers[idx].battery_valid = true;
    } else if (batt_pct == 0) {
        peers[idx].battery_pct = 0;
        peers[idx].battery_valid = false;
    }
    if (side_id == 0 || side_id == 1) {
        peers[idx].side = side_id;
    }
    bool now_uni = dongle_compute_unified_usb_locked();
    drgb.unified_usb_ok = now_uni;
    bool show_toast = (prev_uni != now_uni) && drgb.ambient_on;
    bool boosted = drgb.battery_boost;
    k_mutex_unlock(&dhub_lock);

    if (force_sync) {
        dhub_queue_connect_sync();
    } else if (prev_uni != now_uni) {
        k_work_submit(&dongle_push_rgb_work);
    }
    if (show_toast) {
        sofle_oled_notify_toast("PWR", now_uni ? "USB+" : (boosted ? "BST!" : "ECO"));
    }
}

static uint8_t peer_notify_cb(struct bt_conn *conn, struct bt_gatt_subscribe_params *params,
                              const void *data, uint16_t length) {
    if (!data) {
        k_mutex_lock(&dhub_lock, K_FOREVER);
        params->value_handle = 0U;
        int idx = peer_index_by_conn_locked(conn);
        if (idx >= 0) {
            peers[idx].sub_active = false;
        }
        k_mutex_unlock(&dhub_lock);
        return BT_GATT_ITER_STOP;
    }
    if (length >= 1) {
        const uint8_t *b = (const uint8_t *)data;
        bool usb_on = (b[0] != 0U);
        int16_t batt = (length >= 2 && b[1] > 0 && b[1] <= 100) ? (int16_t)b[1] : -1;
        int8_t side = (length >= 3 && (b[2] == 0U || b[2] == 1U)) ? (int8_t)b[2] : -1;
        dongle_apply_peer_telemetry(conn, usb_on, batt, side, false);
    }
    return BT_GATT_ITER_CONTINUE;
}

static void peer_sub_work_fn(struct k_work *work) {
    struct k_work_delayable *dwork = k_work_delayable_from_work(work);
    struct peer_slot *slot = CONTAINER_OF(dwork, struct peer_slot, sub_work);

    k_mutex_lock(&dhub_lock, K_FOREVER);
    struct bt_conn *conn = slot->conn ? bt_conn_ref(slot->conn) : NULL;
    uint16_t vh = slot->val_handle;
    if (!conn || vh == 0U || slot->sub_active) {
        k_mutex_unlock(&dhub_lock);
        if (conn) {
            bt_conn_unref(conn);
        }
        return;
    }
    slot->sub_active = true;
    memset(&slot->sub_params, 0, sizeof(slot->sub_params));
    memset(&slot->sub_disc_params, 0, sizeof(slot->sub_disc_params));
    slot->sub_params.notify = peer_notify_cb;
    slot->sub_params.value = BT_GATT_CCC_NOTIFY;
    slot->sub_params.value_handle = vh;
    slot->sub_params.end_handle = BT_ATT_LAST_ATTRIBUTE_HANDLE;
    slot->sub_params.disc_params = &slot->sub_disc_params;
    atomic_set_bit(slot->sub_params.flags, BT_GATT_SUBSCRIBE_FLAG_VOLATILE);
    atomic_set_bit(slot->sub_params.flags, BT_GATT_SUBSCRIBE_FLAG_NO_RESUB);
    k_mutex_unlock(&dhub_lock);

    int err = bt_gatt_subscribe(conn, &slot->sub_params);
    bt_conn_unref(conn);
    if (err != 0 && err != -EALREADY) {
        k_mutex_lock(&dhub_lock, K_FOREVER);
        slot->sub_active = false;
        memset(&slot->sub_disc_params, 0, sizeof(slot->sub_disc_params));
        if (slot->conn != NULL && slot->val_handle != 0U &&
            (err == -ENOMEM || err == -EAGAIN || err == -EBUSY) && slot->sub_retries < 5U) {
            slot->sub_retries++;
            k_work_reschedule(&slot->sub_work, K_MSEC(500));
        }
        k_mutex_unlock(&dhub_lock);
    }
}

static uint8_t peer_read_cb(struct bt_conn *conn, uint8_t err, struct bt_gatt_read_params *params,
                            const void *data, uint16_t length) {
    ARG_UNUSED(params);
    k_mutex_lock(&dhub_lock, K_FOREVER);
    int idx = peer_index_by_conn_locked(conn);
    if (idx >= 0) {
        peers[idx].read_in_flight = false;
    }
    k_mutex_unlock(&dhub_lock);

    if (idx < 0) {
        return BT_GATT_ITER_STOP;
    }
    if (!err && data && length >= 1) {
        const uint8_t *b = (const uint8_t *)data;
        bool usb_on = (b[0] != 0U);
        int16_t batt = (length >= 2 && b[1] > 0 && b[1] <= 100) ? (int16_t)b[1] : -1;
        int8_t side = (length >= 3 && (b[2] == 0U || b[2] == 1U)) ? (int8_t)b[2] : -1;
        dongle_apply_peer_telemetry(conn, usb_on, batt, side, true);
    } else {
        dhub_queue_connect_sync();
    }
    return BT_GATT_ITER_STOP;
}

static void peer_read_work_fn(struct k_work *work) {
    struct k_work_delayable *dwork = k_work_delayable_from_work(work);
    struct peer_slot *slot = CONTAINER_OF(dwork, struct peer_slot, read_work);

    k_mutex_lock(&dhub_lock, K_FOREVER);
    struct bt_conn *conn = slot->conn ? bt_conn_ref(slot->conn) : NULL;
    uint16_t vh = slot->val_handle;
    if (!conn || vh == 0U || slot->read_in_flight) {
        k_mutex_unlock(&dhub_lock);
        if (conn) {
            bt_conn_unref(conn);
        }
        return;
    }
    slot->read_in_flight = true;
    memset(&slot->read_params, 0, sizeof(slot->read_params));
    slot->read_params.func = peer_read_cb;
    slot->read_params.handle_count = 1;
    slot->read_params.single.handle = vh;
    slot->read_params.single.offset = 0;
    k_mutex_unlock(&dhub_lock);

    int err = bt_gatt_read(conn, &slot->read_params);
    bt_conn_unref(conn);
    if (err != 0) {
        bool retry = false;
        k_mutex_lock(&dhub_lock, K_FOREVER);
        slot->read_in_flight = false;
        if (slot->conn != NULL && slot->val_handle != 0U &&
            (err == -ENOMEM || err == -EAGAIN) && slot->read_retries < 3U) {
            slot->read_retries++;
            k_work_reschedule(&slot->read_work, K_MSEC(450));
            retry = true;
        }
        k_mutex_unlock(&dhub_lock);
        if (!retry) {
            dhub_queue_connect_sync();
        }
    }
}

static uint8_t peer_disc_cb(struct bt_conn *conn, const struct bt_gatt_attr *attr,
                            struct bt_gatt_discover_params *params) {
    if (!attr) {
        k_mutex_lock(&dhub_lock, K_FOREVER);
        int idx = peer_index_by_conn_locked(conn);
        bool fallback = false;
        if (idx >= 0) {
            peers[idx].disc_in_flight = false;
            fallback = (peers[idx].val_handle == 0U);
        }
        k_mutex_unlock(&dhub_lock);
        if (fallback) {
            dhub_queue_connect_sync();
        }
        return BT_GATT_ITER_STOP;
    }
    if (params->type == BT_GATT_DISCOVER_CHARACTERISTIC) {
        uint16_t vh = bt_gatt_attr_value_handle(attr);
        k_mutex_lock(&dhub_lock, K_FOREVER);
        int idx = peer_index_by_conn_locked(conn);
        if (idx >= 0) {
            peers[idx].disc_in_flight = false;
            peers[idx].val_handle = vh;
            peers[idx].sub_retries = 0;
            peers[idx].read_retries = 0;
            k_work_reschedule(&peers[idx].sub_work, K_NO_WAIT);
            k_work_reschedule(&peers[idx].read_work, K_MSEC(450));
        }
        k_mutex_unlock(&dhub_lock);
        return BT_GATT_ITER_STOP;
    }
    return BT_GATT_ITER_CONTINUE;
}

static void peer_disc_work_fn(struct k_work *work) {
    struct k_work_delayable *dwork = k_work_delayable_from_work(work);
    struct peer_slot *slot = CONTAINER_OF(dwork, struct peer_slot, disc_work);

    k_mutex_lock(&dhub_lock, K_FOREVER);
    struct bt_conn *conn = slot->conn ? bt_conn_ref(slot->conn) : NULL;
    if (!conn || slot->disc_in_flight) {
        k_mutex_unlock(&dhub_lock);
        if (conn) {
            bt_conn_unref(conn);
        }
        return;
    }
    slot->disc_in_flight = true;
    memset(&slot->disc_params, 0, sizeof(slot->disc_params));
    slot->disc_params.uuid = &dongle_pwr_char_uuid.uuid;
    slot->disc_params.func = peer_disc_cb;
    slot->disc_params.start_handle = BT_ATT_FIRST_ATTRIBUTE_HANDLE;
    slot->disc_params.end_handle = BT_ATT_LAST_ATTRIBUTE_HANDLE;
    slot->disc_params.type = BT_GATT_DISCOVER_CHARACTERISTIC;
    k_mutex_unlock(&dhub_lock);

    int err = bt_gatt_discover(conn, &slot->disc_params);
    bt_conn_unref(conn);
    if (err != 0) {
        bool retry = false;
        k_mutex_lock(&dhub_lock, K_FOREVER);
        slot->disc_in_flight = false;
        if (slot->conn != NULL && (err == -ENOMEM || err == -EAGAIN || err == -EBUSY) &&
            slot->disc_retries < 5U) {
            slot->disc_retries++;
            k_work_reschedule(&slot->disc_work, K_MSEC(1000));
            retry = true;
        }
        k_mutex_unlock(&dhub_lock);
        if (!retry) {
            dhub_queue_connect_sync();
        }
    }
}

static void dongle_peer_connected(struct bt_conn *conn, uint8_t err) {
    if (err) {
        return;
    }
    struct bt_conn_info info;
    if (bt_conn_get_info(conn, &info) != 0) {
        return;
    }
    if (info.role == BT_CONN_ROLE_PERIPHERAL) {
        host_probe_on_connected(conn);
        return;
    }
    if (info.role != BT_CONN_ROLE_CENTRAL) {
        return;
    }
    k_mutex_lock(&dhub_lock, K_FOREVER);
    int slot_idx = -1;
    for (int i = 0; i < MAX_PEERS; i++) {
        if (!peers[i].conn) {
            slot_idx = i;
            break;
        }
    }
    if (slot_idx < 0) {
        k_mutex_unlock(&dhub_lock);
        return;
    }
    peers[slot_idx].conn = bt_conn_ref(conn);
    peers[slot_idx].val_handle = 0;
    peers[slot_idx].usb_powered = false;
    peers[slot_idx].battery_pct = 0;
    peers[slot_idx].battery_valid = false;
    peers[slot_idx].side = -1;
    peers[slot_idx].sub_active = false;
    peers[slot_idx].disc_in_flight = false;
    peers[slot_idx].read_in_flight = false;
    peers[slot_idx].disc_retries = 0;
    peers[slot_idx].sub_retries = 0;
    peers[slot_idx].read_retries = 0;
    k_work_reschedule(&peers[slot_idx].disc_work, K_MSEC(1600));
    k_mutex_unlock(&dhub_lock);
}

static void dongle_peer_disconnected(struct bt_conn *conn, uint8_t reason) {
    ARG_UNUSED(reason);
    if (host_probe_on_disconnected(conn)) {
        return;
    }
    k_mutex_lock(&dhub_lock, K_FOREVER);
    int idx = peer_index_by_conn_locked(conn);
    if (idx < 0) {
        k_mutex_unlock(&dhub_lock);
        return;
    }
    bool prev_uni = drgb.unified_usb_ok;
    struct bt_conn *old_conn = peers[idx].conn;
    int8_t old_side = peers[idx].side;
    peers[idx].conn = NULL;
    peers[idx].val_handle = 0;
    peers[idx].usb_powered = false;
    peers[idx].battery_pct = 0;
    peers[idx].battery_valid = false;
    peers[idx].side = -1;
    peers[idx].sub_active = false;
    peers[idx].disc_in_flight = false;
    peers[idx].read_in_flight = false;
    k_work_cancel_delayable(&peers[idx].disc_work);
    k_work_cancel_delayable(&peers[idx].sub_work);
    k_work_cancel_delayable(&peers[idx].read_work);

    /* Clear disconnected peer's key bitmask so no held chord key can ever stick */
    bool any_conn = false;
    for (int i = 0; i < MAX_PEERS; i++) {
        if (peers[i].conn != NULL) {
            any_conn = true;
            break;
        }
    }
    if (!any_conn || old_side < 0) {
        dchord.left_mask = 0ULL;
        dchord.right_mask = 0ULL;
    } else if (old_side == 0) {
        dchord.left_mask = 0ULL;
    } else {
        dchord.right_mask = 0ULL;
    }
    uint8_t matched_after = dchord_match_locked();
    if (matched_after != dchord.active_id) {
        dchord.active_id = matched_after;
        dchord.last_stage = 0U;
        if (matched_after == DCHORD_NONE) {
            k_work_cancel_delayable(&dchord_work);
        }
    }

    /* Expedite split system command completion on target-peer disconnect confirmation */
    if (dsys.active) {
        dsys.pending_mask &= (uint8_t)~(1U << idx);
        bool confirmed = dsys.wait_all ? (dsys.pending_mask == 0U)
                                       : (dsys.pending_mask != dsys.target_mask);
        if (confirmed) {
            k_work_reschedule_for_queue(zmk_workqueue_lowprio_work_q(), &dsys_exec_work,
                                        K_MSEC(30));
        }
    }

    bool now_uni = dongle_compute_unified_usb_locked();
    drgb.unified_usb_ok = now_uni;
    bool show_toast = (prev_uni != now_uni) && drgb.ambient_on && !dsys.active;
    bool boosted = drgb.battery_boost;
    k_mutex_unlock(&dhub_lock);

    if (old_conn) {
        bt_conn_unref(old_conn);
    }
    if (prev_uni != now_uni) {
        k_work_submit(&dongle_push_rgb_work);
    }
    if (show_toast) {
        sofle_oled_notify_toast("PWR", now_uni ? "USB+" : (boosted ? "BST!" : "ECO"));
    }
}

BT_CONN_CB_DEFINE(dongle_peer_conn_cb) = {
    .connected = dongle_peer_connected,
    .disconnected = dongle_peer_disconnected,
};

/* ============================================================================
 * Public Summary Queries for Dongle 2.0" ST7789V Screen & Art Renderer
 * ============================================================================ */

uint8_t sofle_dongle_get_connected_peers(void) {
    uint8_t n = 0;
    k_mutex_lock(&dhub_lock, K_FOREVER);
    for (int i = 0; i < MAX_PEERS; i++) {
        if (peers[i].conn) {
            n++;
        }
    }
    k_mutex_unlock(&dhub_lock);
    return n;
}

void sofle_dongle_get_half_telemetry(uint8_t half_idx, bool *connected, bool *usb_powered,
                                     uint8_t *batt_pct, bool *batt_valid) {
    bool c = false, u = false, bv = false;
    uint8_t bp = 0;
    k_mutex_lock(&dhub_lock, K_FOREVER);
    /* First search for an explicitly side-identified peer (from 3-byte GATT telemetry) */
    int found = -1;
    for (int i = 0; i < MAX_PEERS; i++) {
        if (peers[i].conn && peers[i].side == (int8_t)half_idx) {
            found = i;
            break;
        }
    }
    /* Fallback before GATT read completes: slot index if unidentified */
    if (found < 0 && half_idx < MAX_PEERS && peers[half_idx].conn && peers[half_idx].side < 0) {
        found = (int)half_idx;
    }
    if (found >= 0) {
        c = true;
        u = peers[found].usb_powered;
        bp = peers[found].battery_pct;
        bv = peers[found].battery_valid;
    }
    k_mutex_unlock(&dhub_lock);

    if (connected) *connected = c;
    if (usb_powered) *usb_powered = u;
    if (batt_pct) *batt_pct = bp;
    if (batt_valid) *batt_valid = bv;
}

void sofle_dongle_get_rgb_summary(bool *ambient_on, uint8_t *effect, bool *usb_plus, bool *boost) {
    k_mutex_lock(&dhub_lock, K_FOREVER);
    if (ambient_on) *ambient_on = drgb.ambient_on;
    if (effect) *effect = drgb.effect;
    if (usb_plus) *usb_plus = drgb.unified_usb_ok;
    if (boost) *boost = drgb.battery_boost;
    k_mutex_unlock(&dhub_lock);
}

void sofle_dongle_get_kbd_oled_state(uint8_t *kbd_page_l, uint8_t *kbd_page_r, bool *auto_cycle,
                                     bool *auto_random, uint8_t *eye_gaze, uint8_t *eye_mood,
                                     int16_t *pet_world_x, bool *pet_dir_left,
                                     bool *easter_egg_active) {
    int64_t now = k_uptime_get();
    k_mutex_lock(&dhub_lock, K_FOREVER);
    if (kbd_page_l) *kbd_page_l = doled.left_page;
    if (kbd_page_r) *kbd_page_r = doled.right_page;
    if (auto_cycle) *auto_cycle = doled.auto_cycle;
    if (auto_random) *auto_random = doled.auto_random;
    if (eye_gaze) *eye_gaze = doled.eye_gaze;
    if (eye_mood) *eye_mood = doled.eye_mood;
    if (pet_world_x) *pet_world_x = doled.pet_world_x;
    if (pet_dir_left) *pet_dir_left = doled.pet_dir_left;
    if (easter_egg_active) {
        *easter_egg_active = (doled.milestone_kind != OLED_MS_NONE && now < doled.milestone_until_ms);
    }
    k_mutex_unlock(&dhub_lock);
}

void sofle_dongle_get_hub_telemetry(struct sofle_dongle_hub_telemetry *out) {
    if (!out) {
        return;
    }
    memset(out, 0, sizeof(*out));
    int64_t now = k_uptime_get();
    uint8_t os_slot = dhub_current_os_slot();
    k_mutex_lock(&dhub_lock, K_FOREVER);

    out->rgb_ambient_on = drgb.ambient_on;
    out->rgb_effect = drgb.effect;
    out->rgb_brightness = drgb.brightness;
    out->rgb_hue = drgb.hue;
    out->rgb_usb_plus = drgb.unified_usb_ok;
    out->rgb_boost = drgb.battery_boost;
    out->lifetime_keys = doled.key_count;
    out->host_os = doled.host_os[os_slot] % HOST_OS_COUNT;
    out->host_os_auto = ((doled.host_os_locked_mask & (uint8_t)(1U << os_slot)) == 0U);

    uint8_t conn_cnt = 0;
    for (int i = 0; i < MAX_PEERS; i++) {
        if (peers[i].conn != NULL) {
            conn_cnt++;
        }
    }
    out->connected_peers = conn_cnt;

    out->oled_auto_cycle = doled.auto_cycle;
    out->oled_auto_random = doled.auto_random;
    uint8_t spd_idx = MIN(doled.cycle_spd_idx, (uint8_t)(OLED_CYCLE_SPD_COUNT - 1U));
    out->oled_cycle_sec = oled_cycle_secs[spd_idx];
    if (doled.auto_cycle && out->oled_cycle_sec > 0U) {
        int64_t cycle_ms = (int64_t)out->oled_cycle_sec * 1000LL;
        int64_t elapsed = (doled.last_auto_cycle_ms > 0 && now > doled.last_auto_cycle_ms)
                              ? (now - doled.last_auto_cycle_ms)
                              : 0LL;
        if (elapsed > cycle_ms) {
            elapsed = cycle_ms;
        }
        int64_t pct = (elapsed * 100LL) / cycle_ms;
        out->oled_cycle_pct = (uint8_t)CLAMP(pct, 0LL, 100LL);
        int64_t rem_s = (cycle_ms - elapsed + 999LL) / 1000LL;
        out->oled_rem_sec = (uint16_t)CLAMP(rem_s, 0LL, (int64_t)out->oled_cycle_sec);
    }

    k_mutex_unlock(&dhub_lock);
}

static void dhub_notify_milestone_led(uint8_t kind) {
    static const uint8_t rgb_tbl[OLED_MS_COUNT][3] = {
        {255, 190,  40}, /* 1. Fireworks: festive gold */
        { 56, 189, 248}, /* 2. Tornado: storm lightning cyan */
        {251, 100,  50}, /* 3. Dragon: dragonfire orange-red */
        { 52, 211, 153}, /* 4. UFO: alien tractor-beam emerald */
        {251, 146,  60}, /* 5. Meteors: molten meteor amber */
        { 96, 165, 250}, /* 6. Rocket: orbital sky blue */
        { 34, 211, 238}, /* 7. Whale: bioluminescent aqua */
        {167, 139, 250}, /* 8. Supernova: cosmic pulsar violet */
    };
    uint8_t idx = (kind >= 1U && kind <= OLED_MS_COUNT) ? (uint8_t)(kind - 1U) : 0U;
    sofle_dongle_led_notify_pulse(rgb_tbl[idx][0], rgb_tbl[idx][1], rgb_tbl[idx][2], 2200U);
}

/* ============================================================================
 * 125 ms Crystal-Clock Linked Physics + 20-Page Auto-Carousel Driver
 * ============================================================================ */

static void link_clock_work_fn(struct k_work *work) {
    ARG_UNUSED(work);
    if (zmk_activity_get_state() != ZMK_ACTIVITY_ACTIVE || sofle_dongle_get_connected_peers() == 0) {
        return;
    }

    int64_t now = k_uptime_get();
    k_mutex_lock(&dhub_lock, K_FOREVER);

    if (doled.boot_ref_ms == 0) {
        doled.boot_ref_ms = now;
    }
    if (doled.last_auto_cycle_ms == 0) {
        doled.last_auto_cycle_ms = now;
    }
    if (doled.milestone_kind != OLED_MS_NONE && now >= doled.milestone_until_ms) {
        doled.milestone_kind = OLED_MS_NONE;
    }

    /* 1. Automatic 20-page Random/Sequential Carousel */
    int64_t cycle_ms = dlink_cycle_interval_ms_locked();
    if (doled.auto_cycle && (now - doled.last_auto_cycle_ms) >= cycle_ms) {
        if (doled.auto_random) {
            dlink_step_random_carousel_locked(now);
        } else {
            dlink_step_carousel_locked(true);
        }
        doled.last_auto_cycle_ms = now;
        dlink_reset_linked_fx_locked();
        bool linked = oled_is_linked_page(doled.left_page);
        if (linked) {
            doled.link_sync_dirty = false;
            dhub_queue_link_sync_locked(now, true, false, K_NO_WAIT);
        } else {
            dhub_queue_meta_pages_locked(true, true, false, false, 0, false, K_NO_WAIT);
        }
    }

    /* 2. Advance 125 ms crystal ring tick strictly once per slot */
    uint8_t cur_tick = (uint8_t)(dlink_clock_phase_ms_locked(now) / LINK_FAST_MS);
    doled.link_tick = cur_tick;
    if (doled.prev_step_tick == cur_tick) {
        k_mutex_unlock(&dhub_lock);
        return;
    }
    doled.prev_step_tick = cur_tick;

    if (!oled_is_linked_page(doled.left_page)) {
        k_mutex_unlock(&dhub_lock);
        return;
    }

    int64_t key_ref = dlink_key_ref_ms_locked();
    bool idle_sleep = (key_ref > 0 && (now - key_ref) > SLEEP_PET_IDLE_MS);
    uint8_t prev_mood = doled.eye_mood;
    uint8_t prev_gaze = doled.eye_gaze;
    bool prev_dash = doled.pet_dash;
    bool prev_dir = doled.pet_dir_left;
    bool force_sync = false;

    /* Per-mode linked physics (strictly mirrors sofle_oled_screen.c) */
    switch (doled.left_page) {
    case SOFLE_OLED_PAGE_WALK: {
        bool walk_sleep = dlink_walk_is_sleeping_locked(now);
        if (!walk_sleep) {
            bool move_now = doled.pet_dash ? ((cur_tick % 2U) == 0U) : ((cur_tick % 3U) == 0U);
            if (move_now) {
                if (doled.pet_dir_left) {
                    doled.pet_world_x -= 1;
                    if (doled.pet_world_x <= LINK_PET_MIN_X) {
                        doled.pet_world_x = LINK_PET_MIN_X;
                        doled.pet_dir_left = false;
                    }
                } else {
                    doled.pet_world_x += 1;
                    if (doled.pet_world_x >= LINK_PET_MAX_X) {
                        doled.pet_world_x = LINK_PET_MAX_X;
                        doled.pet_dir_left = true;
                    }
                }
            }
        }
        break;
    }
    case SOFLE_OLED_PAGE_FISH: {
        bool move_now = doled.pet_dash ? ((cur_tick % 2U) == 0U) : ((cur_tick % 3U) == 0U);
        if (move_now) {
            if (doled.pet_dir_left) {
                doled.pet_world_x -= 1;
                if (doled.pet_world_x <= 2) {
                    doled.pet_world_x = 2;
                    doled.pet_dir_left = false;
                }
            } else {
                doled.pet_world_x += 1;
                if (doled.pet_world_x >= 52) {
                    doled.pet_world_x = 52;
                    doled.pet_dir_left = true;
                }
            }
        }
        if (doled.pet_dash) {
            doled.food_y += 1;
            int food_wx = (doled.eye_gaze == 2) ? 50 : 16;
            bool ate = (doled.food_y >= 64 && doled.food_y <= 82 &&
                        doled.pet_world_x + 14 >= food_wx && doled.pet_world_x <= food_wx + 4);
            if (ate || doled.food_y >= 95) {
                doled.pet_dash = false;
                doled.food_y = 46;
            }
        }
        break;
    }
    case SOFLE_OLED_PAGE_DUEL: {
        if (doled.duel_hit_ttl > 0) {
            doled.duel_hit_ttl--;
        }
        if (doled.pet_dash) {
            if (doled.pet_dir_left) {
                doled.pet_world_x -= 3;
                if (doled.pet_world_x <= 12) {
                    doled.pet_dash = false;
                    doled.duel_hit_ttl = 4;
                }
            } else {
                doled.pet_world_x += 3;
                if (doled.pet_world_x >= 52) {
                    doled.pet_dash = false;
                    doled.duel_hit_ttl = 4;
                }
            }
        } else if (!idle_sleep && (cur_tick & 31U) == 0U) {
            bool from_right = ((cur_tick >> 5) & 1U) != 0U;
            doled.pet_dash = true;
            doled.pet_dir_left = from_right;
            doled.pet_world_x = from_right ? 50 : 13;
            doled.eye_gaze = from_right ? 2 : 1;
            force_sync = true;
        }
        break;
    }
    case SOFLE_OLED_PAGE_WAVE: {
        if (doled.pet_dash) {
            if (doled.pet_dir_left) {
                doled.pet_world_x -= 3;
                if (doled.pet_world_x < -8) {
                    doled.pet_dash = false;
                }
            } else {
                doled.pet_world_x += 3;
                if (doled.pet_world_x > 75) {
                    doled.pet_dash = false;
                }
            }
        }
        break;
    }
    case SOFLE_OLED_PAGE_STRM: {
        if (doled.storm_flash_ttl > 0) {
            doled.storm_flash_ttl--;
            if (doled.storm_flash_ttl == 0) {
                doled.pet_dash = false;
            }
        }
        if (doled.eye_mood >= 3 && doled.storm_flash_ttl == 0 && ((cur_tick & 31U) == 10U)) {
            doled.storm_flash_ttl = 4;
            doled.pet_dash = true;
            doled.pet_dir_left = ((cur_tick >> 5) & 1U) != 0U;
            doled.pet_world_x = doled.pet_dir_left ? (44 + (int16_t)((cur_tick * 5U) & 15U))
                                                   : (8 + (int16_t)((cur_tick * 7U) & 15U));
            force_sync = true;
        }
        break;
    }
    case SOFLE_OLED_PAGE_MESH: {
        if (doled.pet_dash) {
            if (doled.pet_dir_left) {
                doled.pet_world_x -= 3;
                if (doled.pet_world_x < -12) {
                    doled.pet_dash = false;
                }
            } else {
                doled.pet_world_x += 3;
                if (doled.pet_world_x > 79) {
                    doled.pet_dash = false;
                }
            }
        }
        break;
    }
    default:
        break;
    }

    uint8_t active_fx = dlink_active_fx_locked(now);
    if (doled.left_page == SOFLE_OLED_PAGE_WALK) {
        bool walk_sleep = dlink_walk_is_sleeping_locked(now);
        doled.eye_mood = walk_sleep ? 1 : 0;
        doled.pet_dash = (!walk_sleep && (doled.wpm_curr >= 35 || active_fx == OLED_FX_TAB));
    } else if (doled.left_page == SOFLE_OLED_PAGE_EYES) {
        if (doled.caps_on || active_fx == OLED_FX_CAPS) {
            doled.eye_mood = 2;
        } else if (doled.layer_idx >= 1U && doled.layer_idx <= 3U) {
            doled.eye_mood = 1;
        } else if (doled.wpm_curr >= 45 || active_fx == OLED_FX_ENTER) {
            doled.eye_mood = 3;
        } else if (idle_sleep) {
            doled.eye_mood = 4;
        } else if ((cur_tick & 127U) >= 120U) {
            doled.eye_mood = 5;
        } else {
            doled.eye_mood = 0;
        }
        if (now >= doled.gaze_lock_until) {
            static const uint8_t idle_gaze_seq[8] = {0, 1, 0, 2, 0, 3, 0, 0};
            doled.eye_gaze = idle_gaze_seq[(cur_tick >> 5) & 7U];
        }
    } else if (doled.left_page == SOFLE_OLED_PAGE_STRM) {
        bool recent = (doled.last_key_ms > 0 && (now - doled.last_key_ms) < 6000LL);
        if (doled.caps_on || doled.wpm_curr >= 50 || doled.storm_flash_ttl > 0 ||
            active_fx == OLED_FX_ENTER || active_fx == OLED_FX_CAPS) {
            doled.eye_mood = 3;
        } else if (doled.wpm_curr >= 25) {
            doled.eye_mood = 2;
        } else if (doled.wpm_curr > 0 || recent || active_fx == OLED_FX_SPACE ||
                   active_fx == OLED_FX_TAB) {
            doled.eye_mood = 1;
        } else {
            doled.eye_mood = 0;
        }
    } else if (doled.left_page == SOFLE_OLED_PAGE_DUEL || doled.left_page == SOFLE_OLED_PAGE_FISH) {
        bool standby = (doled.left_page == SOFLE_OLED_PAGE_DUEL)
                           ? (!doled.pet_dash && doled.duel_hit_ttl == 0 &&
                              dlink_duel_is_standby_locked(now))
                           : (!doled.pet_dash && dlink_fish_is_idle_locked(now));
        if (standby && !doled.caps_on && doled.wpm_curr == 0 && active_fx == OLED_FX_NONE) {
            doled.eye_mood = 5;
        } else if (doled.caps_on || doled.wpm_curr >= 60 || active_fx == OLED_FX_ENTER ||
                   active_fx == OLED_FX_CAPS) {
            doled.eye_mood = 4;
        } else if (doled.wpm_curr >= 40) {
            doled.eye_mood = 3;
        } else if (doled.wpm_curr >= 20) {
            doled.eye_mood = 2;
        } else if (doled.wpm_curr > 0 || active_fx != OLED_FX_NONE ||
                   (doled.last_key_ms > 0 && (now - doled.last_key_ms) < 4000LL)) {
            doled.eye_mood = 1;
        } else {
            doled.eye_mood = 0;
        }
    } else {
        /* WAVE / MESH / TRNCH / DONUT / WARP */
        if (doled.caps_on || doled.wpm_curr >= 60 || active_fx == OLED_FX_ENTER ||
            active_fx == OLED_FX_CAPS) {
            doled.eye_mood = 4;
        } else if (doled.wpm_curr >= 40 || active_fx == OLED_FX_SPACE) {
            doled.eye_mood = 3;
        } else if (doled.wpm_curr >= 20 || active_fx == OLED_FX_TAB) {
            doled.eye_mood = 2;
        } else if (doled.wpm_curr > 0 || active_fx != OLED_FX_NONE ||
                   (doled.last_key_ms > 0 && (now - doled.last_key_ms) < 4000LL)) {
            doled.eye_mood = 1;
        } else {
            doled.eye_mood = 0;
        }
        if ((doled.left_page == SOFLE_OLED_PAGE_MESH || doled.left_page == SOFLE_OLED_PAGE_TRNCH ||
             doled.left_page == SOFLE_OLED_PAGE_WARP) &&
            now >= doled.gaze_lock_until && doled.eye_gaze != 0U) {
            doled.eye_gaze = 0U;
        }
    }

    bool state_changed = force_sync || (prev_mood != doled.eye_mood) ||
                         (prev_gaze != doled.eye_gaze) || (prev_dash != doled.pet_dash) ||
                         (prev_dir != doled.pet_dir_left);
    if (state_changed) {
        doled.link_sync_dirty = true;
    }
    bool debounce_ok = (now - doled.last_link_sync_ms) >= 200LL;
    bool heartbeat_due = (!idle_sleep) && ((now - doled.last_link_sync_ms) >= 2000LL);
    if ((doled.link_sync_dirty && debounce_ok) || heartbeat_due) {
        doled.link_sync_dirty = false;
        dhub_queue_link_sync_locked(now, true, false, K_NO_WAIT);
    }

    k_mutex_unlock(&dhub_lock);
}
static K_WORK_DEFINE(link_clock_work, link_clock_work_fn);

static void link_clock_timer_cb(struct k_timer *timer) {
    ARG_UNUSED(timer);
    k_work_submit(&link_clock_work);
}
static K_TIMER_DEFINE(link_clock_timer, link_clock_timer_cb, NULL);

/* ============================================================================
 * Central ZMK Event Listeners (Keys, Special Emotes, Caps, Layer, WPM, Activity)
 * ============================================================================ */

static bool pos_is_left_half(uint32_t pos) {
    return (pos <= 5 || (pos >= 12 && pos <= 17) || (pos >= 24 && pos <= 29) ||
            (pos >= 36 && pos <= 42) || (pos >= 50 && pos <= 54));
}

static int dhub_event_listener(const zmk_event_t *eh) {
    int64_t now = k_uptime_get();

    const struct zmk_position_state_changed *pos = as_zmk_position_state_changed(eh);
    if (pos) {
        if (pos->position >= 60U) {
            if (pos->state && pos->position <= 63U) {
                sofle_dongle_led_key_pulse((uint8_t)(pos->position - 60U));
            }
            return 0;
        }

        bool push_wake = false;
        bool milestone_hit = false;
        bool chord_aborted = false;
        uint8_t hit_kind = OLED_MS_NONE;
        int64_t hit_until = 0;
        uint32_t hit_keys = 0;
        k_mutex_lock(&dhub_lock, K_FOREVER);

        /* Track 60-key left/right position bitmask for single-hand 1.5s dual-sync chords */
        bool typed_left = pos_is_left_half(pos->position);
        uint64_t bit = DHUB_POS_BIT(pos->position);
        if (typed_left) {
            if (pos->state) {
                dchord.left_mask |= bit;
            } else {
                dchord.left_mask &= ~bit;
            }
        } else {
            if (pos->state) {
                dchord.right_mask |= bit;
            } else {
                dchord.right_mask &= ~bit;
            }
        }
        uint8_t matched = dchord_match_locked();
        if (matched != dchord.active_id) {
            if (dchord.active_id != DCHORD_NONE && dchord.last_stage >= 1U && !dsys.active) {
                chord_aborted = true;
            }
            dchord.active_id = matched;
            dchord.last_stage = 0U;
            dchord.start_ms = now;
            if (matched != DCHORD_NONE && !dsys.active) {
                k_work_reschedule_for_queue(zmk_workqueue_lowprio_work_q(), &dchord_work,
                                            K_MSEC(DHUB_CHORD_TICK_MS));
            } else {
                k_work_cancel_delayable(&dchord_work);
            }
        }

        if (!pos->state) {
            k_mutex_unlock(&dhub_lock);
            if (chord_aborted) {
                sofle_oled_notify_system("HOLD", "ABRT");
            }
            return 0;
        }

        doled.key_count++;
        if (doled.key_count >= KEY_COUNT_LIMIT) {
            doled.key_count = 0U;
        }
        doled.last_key_ms = now;

        /* Keep both halves awake & sync their 5-min idle ruler while typing (max once/45s) */
        if ((now - drgb.last_wake_sync_ms) >= 45000LL) {
            drgb.last_wake_sync_ms = now;
            push_wake = true;
        }

        /* Dual-screen linked reactive interactions with anti-thrash cooldown */
        uint8_t want_gaze = typed_left ? 1U : 2U;
        bool trigger_sync = false;
        int64_t react_age = now - doled.last_link_react_ms;

        if (doled.left_page == SOFLE_OLED_PAGE_EYES) {
            doled.gaze_lock_until = now + 2400LL;
            if (want_gaze != doled.eye_gaze && react_age >= 650LL) {
                doled.eye_gaze = want_gaze;
                doled.last_link_react_ms = now;
                trigger_sync = true;
            }
        } else if (doled.left_page == SOFLE_OLED_PAGE_WALK) {
            if (doled.eye_mood != 0) {
                doled.eye_mood = 0;
                doled.last_link_react_ms = now;
                trigger_sync = true;
            } else if (react_age >= 1200LL) {
                bool prev_dir = doled.pet_dir_left;
                if (typed_left && doled.pet_world_x > 26) {
                    doled.pet_dir_left = true;
                } else if (!typed_left && doled.pet_world_x < 22) {
                    doled.pet_dir_left = false;
                }
                if (doled.pet_dir_left != prev_dir) {
                    doled.last_link_react_ms = now;
                    trigger_sync = true;
                }
            }
        } else if (doled.left_page == SOFLE_OLED_PAGE_FISH) {
            if (!doled.pet_dash && react_age >= 900LL) {
                doled.eye_gaze = want_gaze;
                if (typed_left && doled.pet_world_x > 20) {
                    doled.pet_dir_left = true;
                } else if (!typed_left && doled.pet_world_x < 34) {
                    doled.pet_dir_left = false;
                }
                doled.pet_dash = true;
                doled.food_y = 46;
                doled.last_link_react_ms = now;
                trigger_sync = true;
            }
        } else if (doled.left_page == SOFLE_OLED_PAGE_DUEL) {
            if (!doled.pet_dash && react_age >= 900LL) {
                doled.eye_gaze = want_gaze;
                doled.pet_dash = true;
                doled.pet_dir_left = !typed_left;
                doled.pet_world_x = typed_left ? 13 : 50;
                doled.last_link_react_ms = now;
                trigger_sync = true;
            }
        } else if (doled.left_page == SOFLE_OLED_PAGE_WAVE) {
            if (!doled.pet_dash && react_age >= 900LL) {
                doled.eye_gaze = want_gaze;
                doled.pet_dash = true;
                doled.pet_dir_left = !typed_left;
                doled.pet_world_x = typed_left ? 0 : 67;
                doled.last_link_react_ms = now;
                trigger_sync = true;
            }
        } else if (doled.left_page == SOFLE_OLED_PAGE_MESH) {
            doled.gaze_lock_until = now + 2200LL;
            if (want_gaze != doled.eye_gaze && react_age >= 650LL) {
                doled.eye_gaze = want_gaze;
                doled.last_link_react_ms = now;
                trigger_sync = true;
            }
            if (!doled.pet_dash && react_age >= 850LL) {
                doled.pet_dash = true;
                doled.pet_dir_left = !typed_left;
                doled.pet_world_x = typed_left ? 8 : 60;
                doled.last_link_react_ms = now;
                trigger_sync = true;
            }
        } else if (doled.left_page == SOFLE_OLED_PAGE_TRNCH ||
                   doled.left_page == SOFLE_OLED_PAGE_WARP) {
            doled.gaze_lock_until = now + 2200LL;
            if (want_gaze != doled.eye_gaze && react_age >= 650LL) {
                doled.eye_gaze = want_gaze;
                doled.last_link_react_ms = now;
                trigger_sync = true;
            }
        } else if (doled.left_page == SOFLE_OLED_PAGE_DONUT) {
            if (typed_left != doled.pet_dir_left && react_age >= 900LL) {
                doled.pet_dir_left = typed_left;
                doled.last_link_react_ms = now;
                trigger_sync = true;
            }
        }

        if (oled_is_linked_page(doled.left_page) && trigger_sync) {
            if ((now - doled.last_link_sync_ms) >= 200LL) {
                doled.link_sync_dirty = false;
                dhub_queue_link_sync_locked(now, true, false, K_NO_WAIT);
            } else {
                doled.link_sync_dirty = true;
            }
        }

        /* 7.0s Dual-Screen + Dongle HD Full-Color Easter Egg every 1000 keypresses */
        if ((doled.key_count % 1000U) == 0U) {
            uint8_t kind = dlink_pick_milestone_egg_locked(now);
            doled.milestone_kind = kind;
            doled.milestone_start_ms = now;
            doled.milestone_until_ms = now + MILESTONE_FX_MS;
            doled.milestone_keys = doled.key_count;
            doled.milestone_auto = true;
            dhub_queue_milestone_sync_locked(kind);
            milestone_hit = true;
            hit_kind = kind;
            hit_until = doled.milestone_until_ms;
            hit_keys = doled.key_count;
        }
        k_mutex_unlock(&dhub_lock);

        if (chord_aborted) {
            sofle_oled_notify_system("HOLD", "ABRT");
        }
        if (push_wake) {
            k_work_submit(&dongle_push_wake_work);
        }
        if (milestone_hit) {
            sofle_dongle_screen_on_milestone(hit_kind, now, hit_until, hit_keys, true);
            dhub_notify_milestone_led(hit_kind);
            dhub_queue_save();
        }
        return 0;
    }

    const struct zmk_keycode_state_changed *kc = as_zmk_keycode_state_changed(eh);
    if (kc) {
        uint8_t os_slot = dhub_current_os_slot();
        int8_t vote_winner = -1;

        /* Track live modifier state for Layer 2 passive USB/BLE HID OS inference */
        k_mutex_lock(&dhub_lock, K_FOREVER);
        if (kc->usage_page == HID_USAGE_KEY &&
            kc->keycode >= HID_USAGE_KEY_KEYBOARD_LEFTCONTROL &&
            kc->keycode <= HID_USAGE_KEY_KEYBOARD_RIGHT_GUI) {
            uint8_t mbit = (uint8_t)(1U << (kc->keycode - HID_USAGE_KEY_KEYBOARD_LEFTCONTROL));
            if (kc->state) {
                os_mod_mask |= (uint8_t)(mbit | kc->explicit_modifiers);
            } else {
                os_mod_mask &= (uint8_t)~(mbit | kc->explicit_modifiers);
            }
        } else if (kc->explicit_modifiers != 0U) {
            if (kc->state) {
                os_mod_mask |= kc->explicit_modifiers;
            } else {
                os_mod_mask &= (uint8_t)~kc->explicit_modifiers;
            }
        }

        if (kc->state && kc->usage_page == HID_USAGE_KEY &&
            (doled.host_os_locked_mask & (uint8_t)(1U << os_slot)) == 0U) {
            uint8_t eff_mods = os_mod_mask | kc->implicit_modifiers | kc->explicit_modifiers;
            bool has_gui = (eff_mods & (MOD_LGUI | MOD_RGUI)) != 0U;
            bool has_ctrl = (eff_mods & (MOD_LCTL | MOD_RCTL)) != 0U;
            bool has_alt = (eff_mods & (MOD_LALT | MOD_RALT)) != 0U;
            bool has_shift = (eff_mods & (MOD_LSFT | MOD_RSFT)) != 0U;

            if (has_gui && !has_ctrl && !has_alt) {
                switch (kc->keycode) {
                case HID_USAGE_KEY_KEYBOARD_C:
                case HID_USAGE_KEY_KEYBOARD_V:
                case HID_USAGE_KEY_KEYBOARD_X:
                case HID_USAGE_KEY_KEYBOARD_Z:
                case HID_USAGE_KEY_KEYBOARD_A:
                case HID_USAGE_KEY_KEYBOARD_S:
                case HID_USAGE_KEY_KEYBOARD_W:
                case HID_USAGE_KEY_KEYBOARD_Q:
                case HID_USAGE_KEY_KEYBOARD_T:
                case HID_USAGE_KEY_KEYBOARD_F:
                case HID_USAGE_KEY_KEYBOARD_TAB:
                case HID_USAGE_KEY_KEYBOARD_SPACEBAR:
                    os_vote_mac = (uint8_t)MIN(10U, (uint32_t)os_vote_mac + 2U);
                    break;
                case HID_USAGE_KEY_KEYBOARD_E:
                case HID_USAGE_KEY_KEYBOARD_L:
                case HID_USAGE_KEY_KEYBOARD_R:
                case HID_USAGE_KEY_KEYBOARD_D:
                    if (!has_shift) {
                        os_vote_win = (uint8_t)MIN(10U, (uint32_t)os_vote_win + 2U);
                    }
                    break;
                default:
                    break;
                }
            } else if (has_ctrl && has_shift && !has_gui && !has_alt) {
                if (kc->keycode == HID_USAGE_KEY_KEYBOARD_C ||
                    kc->keycode == HID_USAGE_KEY_KEYBOARD_V) {
                    os_vote_lnx = (uint8_t)MIN(10U, (uint32_t)os_vote_lnx + 2U);
                }
            } else if (has_ctrl && !has_shift && !has_gui && !has_alt) {
                switch (kc->keycode) {
                case HID_USAGE_KEY_KEYBOARD_C:
                case HID_USAGE_KEY_KEYBOARD_V:
                case HID_USAGE_KEY_KEYBOARD_X:
                case HID_USAGE_KEY_KEYBOARD_Z:
                case HID_USAGE_KEY_KEYBOARD_A:
                case HID_USAGE_KEY_KEYBOARD_S:
                case HID_USAGE_KEY_KEYBOARD_W:
                case HID_USAGE_KEY_KEYBOARD_F:
                    os_vote_win = (uint8_t)MIN(10U, (uint32_t)os_vote_win + 1U);
                    break;
                default:
                    break;
                }
            } else if (has_alt && !has_ctrl && !has_gui &&
                       kc->keycode == HID_USAGE_KEY_KEYBOARD_TAB) {
                os_vote_win = (uint8_t)MIN(10U, (uint32_t)os_vote_win + 1U);
            }

            if (os_vote_mac >= 2U) {
                vote_winner = 0; /* MAC */
                dhub_reset_os_votes_locked();
            } else if (os_vote_win >= 2U) {
                vote_winner = 1; /* WIN */
                dhub_reset_os_votes_locked();
            } else if (os_vote_lnx >= 2U) {
                vote_winner = 3; /* LNX */
                dhub_reset_os_votes_locked();
            }
        }
        k_mutex_unlock(&dhub_lock);

        if (vote_winner >= 0) {
            (void)dhub_set_host_os_for_slot(os_slot, (uint8_t)vote_winner, false);
        }

        if (!kc->state || kc->usage_page != HID_USAGE_KEY) {
            return 0;
        }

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
            k_mutex_lock(&dhub_lock, K_FOREVER);
            doled.key_fx = fx;
            doled.key_fx_until_ms = now + oled_fx_duration_ms(fx);

            bool link_kick = false;
            if (fx == OLED_FX_ENTER) {
                if (doled.left_page == SOFLE_OLED_PAGE_STRM) {
                    doled.eye_mood = 3;
                    doled.storm_flash_ttl = 4;
                    doled.pet_dash = true;
                    doled.pet_dir_left = ((doled.link_tick >> 2) & 1U) != 0U;
                    doled.pet_world_x = doled.pet_dir_left ? 50 : 14;
                    link_kick = true;
                } else if (doled.left_page == SOFLE_OLED_PAGE_DUEL) {
                    doled.eye_mood = 4;
                    doled.pet_dash = true;
                    doled.pet_dir_left = ((doled.link_tick & 1U) != 0U);
                    doled.pet_world_x = doled.pet_dir_left ? 50 : 13;
                    link_kick = true;
                } else if (doled.left_page == SOFLE_OLED_PAGE_FISH) {
                    doled.pet_dash = true;
                    doled.food_y = 46;
                    link_kick = true;
                } else if (doled.left_page == SOFLE_OLED_PAGE_WAVE) {
                    doled.eye_mood = 4;
                    doled.pet_dash = true;
                    doled.pet_dir_left = false;
                    doled.pet_world_x = 0;
                    link_kick = true;
                } else if (doled.left_page == SOFLE_OLED_PAGE_MESH) {
                    doled.eye_mood = 4;
                    doled.pet_dash = true;
                    doled.pet_world_x = 34;
                    link_kick = true;
                }
            } else if (fx == OLED_FX_SPACE) {
                if (doled.left_page == SOFLE_OLED_PAGE_DONUT) {
                    doled.pet_dash = !doled.pet_dash;
                    link_kick = true;
                } else if (doled.left_page == SOFLE_OLED_PAGE_MESH) {
                    doled.pet_dash = true;
                    doled.pet_world_x = 34;
                    link_kick = true;
                } else if (doled.left_page == SOFLE_OLED_PAGE_TRNCH ||
                           doled.left_page == SOFLE_OLED_PAGE_WARP) {
                    doled.eye_mood = 4;
                    link_kick = true;
                }
            } else if (fx == OLED_FX_TAB) {
                if (doled.left_page == SOFLE_OLED_PAGE_WALK ||
                    doled.left_page == SOFLE_OLED_PAGE_FISH) {
                    doled.pet_dir_left = !doled.pet_dir_left;
                    doled.eye_mood = 0;
                    doled.pet_dash = true;
                    link_kick = true;
                }
            } else if (fx == OLED_FX_BSPC) {
                if (doled.left_page == SOFLE_OLED_PAGE_TRNCH ||
                    doled.left_page == SOFLE_OLED_PAGE_WARP) {
                    doled.eye_gaze = 0;
                    link_kick = true;
                }
            }

            dhub_queue_fx_sync_locked(now, fx);
            if (link_kick && oled_is_linked_page(doled.left_page)) {
                if ((now - doled.last_link_sync_ms) >= 200LL) {
                    doled.link_sync_dirty = false;
                    dhub_queue_link_sync_locked(now, true, false, K_NO_WAIT);
                } else {
                    doled.link_sync_dirty = true;
                }
            }
            k_mutex_unlock(&dhub_lock);
        }
        return 0;
    }

    const struct zmk_hid_indicators_changed *hid = as_zmk_hid_indicators_changed(eh);
    if (hid) {
        bool new_caps = (hid->indicators & HID_INDICATOR_CAPS_LOCK) != 0;
        bool num_lock = (hid->indicators & HID_INDICATOR_NUM_LOCK) != 0;
        if (num_lock) {
            /* macOS/iOS never assert keyboard Num Lock LED -> immediate WIN auto-hint */
            sofle_dongle_set_host_os_hint(1U, false);
        }
        k_mutex_lock(&dhub_lock, K_FOREVER);
        if (new_caps != doled.caps_on) {
            doled.caps_on = new_caps;
            if (new_caps) {
                doled.key_fx = OLED_FX_CAPS;
                doled.key_fx_until_ms = now + oled_fx_duration_ms(OLED_FX_CAPS);
            }
            if (oled_is_linked_page(doled.left_page)) {
                if (doled.left_page == SOFLE_OLED_PAGE_EYES) {
                    doled.eye_mood = new_caps ? 2 : 0;
                } else if (doled.left_page == SOFLE_OLED_PAGE_STRM) {
                    doled.eye_mood = new_caps ? 3 : 0;
                } else if (doled.left_page >= SOFLE_OLED_PAGE_FISH) {
                    doled.eye_mood = new_caps ? 4 : 0;
                }
                if ((now - doled.last_link_sync_ms) >= 80LL) {
                    doled.link_sync_dirty = false;
                    dhub_queue_link_sync_locked(now, true, false, K_NO_WAIT);
                } else {
                    doled.link_sync_dirty = true;
                }
            }
        }
        k_mutex_unlock(&dhub_lock);
        return 0;
    }

    const struct zmk_layer_state_changed *lyr = as_zmk_layer_state_changed(eh);
    if (lyr) {
        /* Priority: 3 (ADJ) -> 2 (RAIS) -> 1 (FUNC) -> 4 (CODE) -> 0 (BASE) for split OLED sync */
        uint8_t new_layer = 0U;
        if (zmk_keymap_layer_active(3U)) {
            new_layer = 3U;
        } else if (zmk_keymap_layer_active(2U)) {
            new_layer = 2U;
        } else if (zmk_keymap_layer_active(1U)) {
            new_layer = 1U;
#if ZMK_KEYMAP_LAYERS_LEN > 4
        } else if (zmk_keymap_layer_active(4U)) {
            new_layer = 4U;
#endif
        }
        k_mutex_lock(&dhub_lock, K_FOREVER);
        bool changed = (new_layer != drgb.active_layer);
        drgb.active_layer = new_layer;
        doled.layer_idx = new_layer;
        k_mutex_unlock(&dhub_lock);
        if (changed) {
            k_work_reschedule(&dongle_push_layer_work, K_NO_WAIT);
        }
        return 0;
    }

    const struct zmk_wpm_state_changed *wpm = as_zmk_wpm_state_changed(eh);
    if (wpm) {
        k_mutex_lock(&dhub_lock, K_FOREVER);
        doled.wpm_curr = (uint8_t)MIN(255, wpm->state);
        k_mutex_unlock(&dhub_lock);
        return 0;
    }

    const struct zmk_endpoint_changed *ep = as_zmk_endpoint_changed(eh);
#if IS_ENABLED(CONFIG_ZMK_BLE)
    const struct zmk_ble_active_profile_changed *ble_prof =
        as_zmk_ble_active_profile_changed(eh);
    if (ep || ble_prof) {
#else
    if (ep) {
#endif
        k_mutex_lock(&dhub_lock, K_FOREVER);
        dhub_reset_os_votes_locked();
        os_mod_mask = 0U;
        k_mutex_unlock(&dhub_lock);
        return 0;
    }

    const struct zmk_activity_state_changed *act = as_zmk_activity_state_changed(eh);
    if (act) {
        if (act->state == ZMK_ACTIVITY_ACTIVE) {
            k_mutex_lock(&dhub_lock, K_FOREVER);
            drgb.last_wake_sync_ms = now;
            if (oled_is_linked_page(doled.left_page)) {
                doled.link_sync_dirty = false;
                dhub_queue_link_sync_locked(now, true, false, K_NO_WAIT);
            }
            k_mutex_unlock(&dhub_lock);
            k_work_submit(&dongle_push_wake_work);
        } else if (act->state == ZMK_ACTIVITY_IDLE) {
            k_mutex_lock(&dhub_lock, K_FOREVER);
            os_mod_mask = 0U;
            k_mutex_unlock(&dhub_lock);
            dhub_flush_save_async();
        } else if (act->state == ZMK_ACTIVITY_SLEEP) {
            k_mutex_lock(&dhub_lock, K_FOREVER);
            os_mod_mask = 0U;
            k_mutex_unlock(&dhub_lock);
            dhub_flush_save_sync();
        }
        return 0;
    }

    return 0;
}

ZMK_LISTENER(sofle_dongle_hub_ev, dhub_event_listener);
ZMK_SUBSCRIPTION(sofle_dongle_hub_ev, zmk_position_state_changed);
ZMK_SUBSCRIPTION(sofle_dongle_hub_ev, zmk_keycode_state_changed);
ZMK_SUBSCRIPTION(sofle_dongle_hub_ev, zmk_hid_indicators_changed);
ZMK_SUBSCRIPTION(sofle_dongle_hub_ev, zmk_layer_state_changed);
ZMK_SUBSCRIPTION(sofle_dongle_hub_ev, zmk_wpm_state_changed);
ZMK_SUBSCRIPTION(sofle_dongle_hub_ev, zmk_endpoint_changed);
#if IS_ENABLED(CONFIG_ZMK_BLE)
ZMK_SUBSCRIPTION(sofle_dongle_hub_ev, zmk_ble_active_profile_changed);
#endif
ZMK_SUBSCRIPTION(sofle_dongle_hub_ev, zmk_activity_state_changed);

/* ============================================================================
 * Behavior 1: &sofle_rgb (srgb) — Pure read-only convert + atomic press commit
 * ============================================================================ */
#if DT_HAS_COMPAT_STATUS_OKAY(zmk_behavior_sofle_rgb)

#if IS_ENABLED(CONFIG_ZMK_BEHAVIOR_METADATA)
static const struct behavior_parameter_value_metadata drgb_param_values[] = {
    {.display_name = "Toggle Ambient RGB", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = SRGB_TOG},
    {.display_name = "Ambient RGB On", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = SRGB_ON},
    {.display_name = "Ambient RGB Off", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = SRGB_OFF},
    {.display_name = "Next Effect (13 Modes)", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = SRGB_EFF},
    {.display_name = "Prev Effect (13 Modes)", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = SRGB_EFR},
    {.display_name = "Hue Up (+10 deg)", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = SRGB_HUI},
    {.display_name = "Hue Down (-10 deg)", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = SRGB_HUD},
    {.display_name = "Saturation Up (+10%)", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = SRGB_SAI},
    {.display_name = "Saturation Down (-10%)", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = SRGB_SAD},
    {.display_name = "Brightness Up (+5%)", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = SRGB_BRI},
    {.display_name = "Brightness Down (-5%)", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = SRGB_BRD},
    {.display_name = "Speed Up (1..5)", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = SRGB_SPI},
    {.display_name = "Speed Down (1..5)", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = SRGB_SPD},
    {.display_name = "Ripple Decay (Short/Mid/Long)", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = SRGB_DEC},
    {.display_name = "Unlock Battery RGB Limit", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = SRGB_BOOST},
    {.display_name = "Toggle Status LEDs", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = SRGB_IND},
    {.display_name = "Show Battery LED Bar", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = SRGB_BATT},
    {.display_name = "Atomic Dual Soft-Off", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = SRGB_SYS_OFF},
    {.display_name = "Bootloader L+R (Both)", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = SRGB_SYS_BOOT_ALL},
    {.display_name = "Bootloader Left Only", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = SRGB_SYS_BOOT_L},
    {.display_name = "Bootloader Right Only", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = SRGB_SYS_BOOT_R},
    {.display_name = "Reset Left Only", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = SRGB_SYS_RST_L},
    {.display_name = "Reset Right Only", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = SRGB_SYS_RST_R},
    {.display_name = "Reset L+R (Both)", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = SRGB_SYS_RST_ALL},
};

static const struct behavior_parameter_metadata_set drgb_meta_sets[] = {
    {.param1_values = drgb_param_values, .param1_values_len = ARRAY_SIZE(drgb_param_values)},
};

static const struct behavior_parameter_metadata drgb_metadata = {
    .sets_len = ARRAY_SIZE(drgb_meta_sets),
    .sets = drgb_meta_sets,
};
#endif

static void drgb_apply_cmd_to(struct dongle_rgb_state *s, uint32_t cmd, char *t1, size_t t1s,
                              char *t2, size_t t2s) {
    switch (cmd) {
    case SRGB_TOG:
        s->ambient_on = !s->ambient_on;
        if (t1) {
            snprintf(t1, t1s, "RGB");
            snprintf(t2, t2s, "%s", s->ambient_on ? rgb_eff_short[s->effect] : "OFF");
        }
        break;
    case SRGB_ON:
        s->ambient_on = true;
        if (t1) {
            snprintf(t1, t1s, "RGB");
            snprintf(t2, t2s, "%s", rgb_eff_short[s->effect]);
        }
        break;
    case SRGB_OFF:
        s->ambient_on = false;
        if (t1) {
            snprintf(t1, t1s, "RGB");
            snprintf(t2, t2s, "OFF");
        }
        break;
    case SRGB_EFF:
        s->ambient_on = true;
        s->effect = (s->effect + 1U) % SOFLE_RGB_EFF_COUNT;
        if (t1) {
            snprintf(t1, t1s, "EFF");
            snprintf(t2, t2s, "%s", rgb_eff_short[s->effect]);
        }
        break;
    case SRGB_EFR:
        s->ambient_on = true;
        s->effect = (s->effect + SOFLE_RGB_EFF_COUNT - 1U) % SOFLE_RGB_EFF_COUNT;
        if (t1) {
            snprintf(t1, t1s, "EFF");
            snprintf(t2, t2s, "%s", rgb_eff_short[s->effect]);
        }
        break;
    case SRGB_HUI:
        s->hue = (s->hue + HUE_STEP) % 360U;
        if (t1) {
            snprintf(t1, t1s, "HUE");
            snprintf(t2, t2s, "%u", s->hue);
        }
        break;
    case SRGB_HUD:
        s->hue = (s->hue + 360U - HUE_STEP) % 360U;
        if (t1) {
            snprintf(t1, t1s, "HUE");
            snprintf(t2, t2s, "%u", s->hue);
        }
        break;
    case SRGB_SAI:
        s->saturation = MIN(100U, s->saturation + SAT_STEP);
        if (t1) {
            snprintf(t1, t1s, "SAT");
            snprintf(t2, t2s, "%u%%", s->saturation);
        }
        break;
    case SRGB_SAD:
        s->saturation = (s->saturation >= SAT_STEP) ? (s->saturation - SAT_STEP) : 0U;
        if (t1) {
            snprintf(t1, t1s, "SAT");
            snprintf(t2, t2s, "%u%%", s->saturation);
        }
        break;
    case SRGB_BRI: {
        uint8_t cap = s->unified_usb_ok ? 100U : (s->battery_boost ? 75U : 55U);
        if (s->brightness < cap) {
            s->brightness = MIN(cap, (uint8_t)(s->brightness + BRT_STEP));
        }
        if (t1) {
            snprintf(t1, t1s, "BRT");
            snprintf(t2, t2s, "%u%%", MIN(s->brightness, cap));
        }
        break;
    }
    case SRGB_BRD: {
        uint8_t cap = s->unified_usb_ok ? 100U : (s->battery_boost ? 75U : 55U);
        uint8_t cur = MIN(s->brightness, cap);
        s->brightness = (cur > BRT_MIN + BRT_STEP) ? (uint8_t)(cur - BRT_STEP) : BRT_MIN;
        if (t1) {
            snprintf(t1, t1s, "BRT");
            snprintf(t2, t2s, "%u%%", s->brightness);
        }
        break;
    }
    case SRGB_SPI:
        s->speed = MIN(SPEED_MAX, (uint8_t)(s->speed + 1U));
        if (t1) {
            snprintf(t1, t1s, "SPD");
            snprintf(t2, t2s, "%u/5", s->speed);
        }
        break;
    case SRGB_SPD:
        s->speed = (s->speed > SPEED_MIN) ? (uint8_t)(s->speed - 1U) : SPEED_MIN;
        if (t1) {
            snprintf(t1, t1s, "SPD");
            snprintf(t2, t2s, "%u/5", s->speed);
        }
        break;
    case SRGB_DEC:
        s->decay = (s->decay + 1U) % DECAY_COUNT;
        if (t1) {
            snprintf(t1, t1s, "DEC");
            snprintf(t2, t2s, "%s", rgb_decay_short[s->decay]);
        }
        break;
    case SRGB_BOOST:
        s->battery_boost = !s->battery_boost;
        if (t1) {
            snprintf(t1, t1s, "PWR");
            snprintf(t2, t2s, "%s", s->battery_boost ? "BST!" : "ECO");
        }
        break;
    case SRGB_IND:
        s->indicators_on = !s->indicators_on;
        if (t1) {
            snprintf(t1, t1s, "IND");
            snprintf(t2, t2s, "%s", s->indicators_on ? "ON" : "OFF");
        }
        break;
    default:
        break;
    }
}

/* PURE read-only conversion: ZMK calls this on BOTH press AND release! Never mutate drgb here! */
static int drgb_convert_central_params(struct zmk_behavior_binding *binding,
                                       struct zmk_behavior_binding_event event) {
    ARG_UNUSED(event);
    if (binding->param1 == SRGB_SYNC_STATE || binding->param1 == SRGB_SYNC_LAYER ||
        binding->param1 == SRGB_SYNC_WAKE || dsys_is_sys_cmd(binding->param1)) {
        return 0;
    }
    if (binding->param1 == SRGB_BATT) {
        k_mutex_lock(&dhub_lock, K_FOREVER);
        binding->param2 = dongle_min_peer_batt_locked();
        k_mutex_unlock(&dhub_lock);
        return 0;
    }

    k_mutex_lock(&dhub_lock, K_FOREVER);
    struct dongle_rgb_state tmp = drgb;
    uint32_t packed_before = dongle_pack_rgb_from(&drgb);
    drgb_apply_cmd_to(&tmp, binding->param1, NULL, 0, NULL, 0);
    uint32_t packed_after = dongle_pack_rgb_from(&tmp);
    k_mutex_unlock(&dhub_lock);

    if ((packed_after & 0x0FFFFFFFU) != (packed_before & 0x0FFFFFFFU)) {
        binding->param1 = SRGB_SYNC_STATE;
        binding->param2 = packed_after;
    }
    return 0;
}

static int drgb_pressed(struct zmk_behavior_binding *binding,
                        struct zmk_behavior_binding_event event) {
    ARG_UNUSED(event);
    char t1[16] = {0};
    char t2[16] = {0};
    bool should_save = false;

    if (dsys_is_sys_cmd(binding->param1)) {
        dsys_start_action(binding->param1, true);
        return ZMK_BEHAVIOR_OPAQUE;
    }

    if (binding->param1 == SRGB_BATT) {
        snprintf(t1, sizeof(t1), "BAT");
        snprintf(t2, sizeof(t2), "%u%%", (unsigned)MIN(binding->param2, 100U));
        sofle_oled_notify_toast(t1, t2);
        return ZMK_BEHAVIOR_OPAQUE;
    }

    k_mutex_lock(&dhub_lock, K_FOREVER);
    if (binding->param1 == SRGB_SYNC_STATE) {
        bool prev_on = drgb.ambient_on;
        bool prev_ind = drgb.indicators_on;
        bool prev_bst = drgb.battery_boost;
        uint8_t prev_eff = drgb.effect;
        uint8_t prev_brt = drgb.brightness;
        uint8_t prev_sat = drgb.saturation;
        uint16_t prev_hue = drgb.hue;
        uint8_t prev_spd = drgb.speed;
        uint8_t prev_dec = drgb.decay;

        dongle_unpack_rgb_locked(binding->param2);
        should_save = (prev_on != drgb.ambient_on) || (prev_eff != drgb.effect) ||
                      (prev_brt != drgb.brightness) || (prev_sat != drgb.saturation) ||
                      (prev_hue != drgb.hue) || (prev_spd != drgb.speed) ||
                      (prev_dec != drgb.decay) || (prev_ind != drgb.indicators_on);

        if (prev_bst != drgb.battery_boost) {
            snprintf(t1, sizeof(t1), "PWR");
            snprintf(t2, sizeof(t2), "%s", drgb.battery_boost ? "BST!" : "ECO");
        } else if (prev_on != drgb.ambient_on) {
            snprintf(t1, sizeof(t1), "RGB");
            snprintf(t2, sizeof(t2), "%s", drgb.ambient_on ? rgb_eff_short[drgb.effect] : "OFF");
        } else if (prev_eff != drgb.effect) {
            snprintf(t1, sizeof(t1), "EFF");
            snprintf(t2, sizeof(t2), "%s", rgb_eff_short[drgb.effect]);
        } else if (prev_hue != drgb.hue) {
            snprintf(t1, sizeof(t1), "HUE");
            snprintf(t2, sizeof(t2), "%u", drgb.hue);
        } else if (prev_brt != drgb.brightness) {
            snprintf(t1, sizeof(t1), "BRT");
            snprintf(t2, sizeof(t2), "%u%%", drgb.brightness);
        } else if (prev_sat != drgb.saturation) {
            snprintf(t1, sizeof(t1), "SAT");
            snprintf(t2, sizeof(t2), "%u%%", drgb.saturation);
        } else if (prev_spd != drgb.speed) {
            snprintf(t1, sizeof(t1), "SPD");
            snprintf(t2, sizeof(t2), "%u/5", drgb.speed);
        } else if (prev_dec != drgb.decay) {
            snprintf(t1, sizeof(t1), "DEC");
            snprintf(t2, sizeof(t2), "%s", rgb_decay_short[drgb.decay]);
        } else if (prev_ind != drgb.indicators_on) {
            snprintf(t1, sizeof(t1), "IND");
            snprintf(t2, sizeof(t2), "%s", drgb.indicators_on ? "ON" : "OFF");
        }
    } else if (binding->param1 <= SRGB_BOOST) {
        /* Boundary clamp (e.g. BRT+ already at ECO cap): still show helpful toast */
        struct dongle_rgb_state tmp = drgb;
        drgb_apply_cmd_to(&tmp, binding->param1, t1, sizeof(t1), t2, sizeof(t2));
    }
    k_mutex_unlock(&dhub_lock);

    if (t1[0] != '\0') {
        sofle_oled_notify_toast(t1, t2);
    }
    if (should_save) {
        dhub_queue_save();
    }
    return ZMK_BEHAVIOR_OPAQUE;
}

static int drgb_released(struct zmk_behavior_binding *binding,
                         struct zmk_behavior_binding_event event) {
    ARG_UNUSED(binding);
    ARG_UNUSED(event);
    return ZMK_BEHAVIOR_OPAQUE;
}

static const struct behavior_driver_api drgb_api = {
    .binding_convert_central_state_dependent_params = drgb_convert_central_params,
    .binding_pressed = drgb_pressed,
    .binding_released = drgb_released,
    .locality = BEHAVIOR_LOCALITY_GLOBAL,
#if IS_ENABLED(CONFIG_ZMK_BEHAVIOR_METADATA)
    .parameter_metadata = &drgb_metadata,
#endif
};

#define DT_DRV_COMPAT zmk_behavior_sofle_rgb
BEHAVIOR_DT_INST_DEFINE(0, NULL, NULL, NULL, NULL, POST_KERNEL,
                        CONFIG_KERNEL_INIT_PRIORITY_DEFAULT, &drgb_api);
#undef DT_DRV_COMPAT
#endif

/* ============================================================================
 * Behavior 2: &sofle_oled (soled) — Central 20-Mode OLED + 8-Egg Coordinator
 * ============================================================================ */
#if DT_HAS_COMPAT_STATUS_OKAY(zmk_behavior_sofle_oled)

#if IS_ENABLED(CONFIG_ZMK_BEHAVIOR_METADATA)
static const struct behavior_parameter_value_metadata doled_param_values[] = {
    {.display_name = "Next OLED Page (20 Modes)", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = OLED_NEXT},
    {.display_name = "Prev OLED Page (20 Modes)", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = OLED_PREV},
    {.display_name = "Next Left OLED Only", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = OLED_L_NEXT},
    {.display_name = "Next Right OLED Only", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = OLED_R_NEXT},
    {.display_name = "OLED Auto-Cycle Toggle", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = OLED_AUTO},
    {.display_name = "OLED Cycle Faster", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = OLED_SPI},
    {.display_name = "OLED Cycle Slower", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = OLED_SPD},
    {.display_name = "OLED Random/Seq Toggle", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = OLED_RAND},
    {.display_name = "Cycle Host OS Tag (MAC/WIN/IOS/LNX)", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = OLED_OS},
    {.display_name = "Trigger Random 7s Easter Egg", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = OLED_EGG},
    {.display_name = "OLED P1: Bongo Cat", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = OLED_SET_PET},
    {.display_name = "OLED P2: WPM Graph", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = OLED_SET_WPM},
    {.display_name = "OLED P3: Dashboard", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = OLED_SET_DASH},
    {.display_name = "OLED P4: Luna Dog", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = OLED_SET_LUNA},
    {.display_name = "OLED P5: Matrix Rain", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = OLED_SET_MTRX},
    {.display_name = "OLED P6: Weather Radar", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = OLED_SET_RADR},
    {.display_name = "OLED P7: 3D DNA Helix", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = OLED_SET_HELIX},
    {.display_name = "OLED P8: 3D Polyhedra", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = OLED_SET_CUBE},
    {.display_name = "OLED P9: 3D Synth Grid", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = OLED_SET_GRID},
    {.display_name = "OLED P10: 3D Ring Planet", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = OLED_SET_GLOBE},
    {.display_name = "OLED P11: Linked Eyes", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = OLED_SET_EYES},
    {.display_name = "OLED P12: Cross Walk", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = OLED_SET_WALK},
    {.display_name = "OLED P13: Dual Aquarium", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = OLED_SET_FISH},
    {.display_name = "OLED P14: Starfighter Duel", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = OLED_SET_DUEL},
    {.display_name = "OLED P15: Dual Energy Wave", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = OLED_SET_WAVE},
    {.display_name = "OLED P16: Dual Storm", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = OLED_SET_STRM},
    {.display_name = "OLED P17: 3D Topo Flyby", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = OLED_SET_MESH},
    {.display_name = "OLED P18: 3D Trench Run", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = OLED_SET_TRNCH},
    {.display_name = "OLED P19: 3D Donut", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = OLED_SET_DONUT},
    {.display_name = "OLED P20: 3D Warp NCC", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = OLED_SET_WARP},
};

static const struct behavior_parameter_metadata_set doled_meta_sets[] = {
    {.param1_values = doled_param_values, .param1_values_len = ARRAY_SIZE(doled_param_values)},
};

static const struct behavior_parameter_metadata doled_metadata = {
    .sets_len = ARRAY_SIZE(doled_meta_sets),
    .sets = doled_meta_sets,
};
#endif

static int doled_pressed(struct zmk_behavior_binding *binding,
                         struct zmk_behavior_binding_event event) {
    ARG_UNUSED(event);
    int64_t now = k_uptime_get();
    uint8_t os_slot = dhub_current_os_slot();
    bool need_save = false;
    bool cancel_egg = false;
    uint8_t trigger_egg_kind = OLED_MS_NONE;
    int64_t trigger_egg_until = 0;
    uint32_t trigger_egg_keys = 0;
    char t1[16] = {0};
    char t2[16] = {0};

    k_mutex_lock(&dhub_lock, K_FOREVER);

    switch (binding->param1) {
    case OLED_NEXT:
    case OLED_PREV: {
        bool fwd = (binding->param1 == OLED_NEXT);
        doled.last_auto_cycle_ms = now;
        doled.milestone_kind = OLED_MS_NONE;
        cancel_egg = true;
        dlink_step_carousel_locked(fwd);
        dlink_reset_linked_fx_locked();
        bool linked = oled_is_linked_page(doled.left_page);
        if (linked) {
            doled.link_sync_dirty = false;
            dhub_queue_link_sync_locked(now, true, true, K_NO_WAIT);
            snprintf(t1, sizeof(t1), "OLD");
            snprintf(t2, sizeof(t2), "%s", sofle_art_oled_name(doled.left_page));
        } else {
            dhub_queue_meta_pages_locked(true, true, true, true, 0, true, K_NO_WAIT);
            snprintf(t1, sizeof(t1), "OLD");
            snprintf(t2, sizeof(t2), "%s|%s", sofle_art_oled_name(doled.left_page),
                     sofle_art_oled_name(doled.right_page));
        }
        need_save = true;
        break;
    }
    case OLED_L_NEXT: {
        doled.last_auto_cycle_ms = now;
        doled.milestone_kind = OLED_MS_NONE;
        cancel_egg = true;
        uint8_t new_l = (uint8_t)((doled.left_page + 1U) % SOFLE_OLED_PAGE_COUNT);
        bool push_r = false;
        if (oled_is_linked_page(new_l)) {
            doled.left_page = new_l;
            doled.right_page = new_l;
            push_r = true;
        } else {
            doled.left_page = new_l;
            doled.last_nonlinked_l = new_l;
            if (oled_is_linked_page(doled.right_page)) {
                if (doled.last_nonlinked_r == new_l) {
                    doled.last_nonlinked_r = (uint8_t)((new_l + 5U) % SOFLE_OLED_PAGE_EYES);
                }
                doled.right_page = doled.last_nonlinked_r;
                push_r = true;
            }
        }
        doled.rand_bag_mask &= ~(1UL << new_l);
        dlink_reset_linked_fx_locked();
        if (oled_is_linked_page(new_l)) {
            doled.link_sync_dirty = false;
            dhub_queue_link_sync_locked(now, true, true, K_NO_WAIT);
            snprintf(t1, sizeof(t1), "OLD");
            snprintf(t2, sizeof(t2), "%s", sofle_art_oled_name(new_l));
        } else {
            dhub_queue_meta_pages_locked(true, push_r, true, push_r, 0, true, K_NO_WAIT);
            snprintf(t1, sizeof(t1), "OLD L");
            snprintf(t2, sizeof(t2), "%s", sofle_art_oled_name(new_l));
        }
        need_save = true;
        break;
    }
    case OLED_R_NEXT: {
        doled.last_auto_cycle_ms = now;
        doled.milestone_kind = OLED_MS_NONE;
        cancel_egg = true;
        uint8_t new_r = (uint8_t)((doled.right_page + 1U) % SOFLE_OLED_PAGE_COUNT);
        bool push_l = false;
        if (oled_is_linked_page(new_r)) {
            doled.right_page = new_r;
            doled.left_page = new_r;
            doled.rand_bag_mask &= ~(1UL << new_r);
            push_l = true;
        } else {
            doled.right_page = new_r;
            doled.last_nonlinked_r = new_r;
            if (oled_is_linked_page(doled.left_page)) {
                if (doled.last_nonlinked_l == new_r) {
                    doled.last_nonlinked_l = (uint8_t)((new_r + 5U) % SOFLE_OLED_PAGE_EYES);
                }
                doled.left_page = doled.last_nonlinked_l;
                push_l = true;
            }
        }
        dlink_reset_linked_fx_locked();
        if (oled_is_linked_page(new_r)) {
            doled.link_sync_dirty = false;
            dhub_queue_link_sync_locked(now, true, true, K_NO_WAIT);
            snprintf(t1, sizeof(t1), "OLD");
            snprintf(t2, sizeof(t2), "%s", sofle_art_oled_name(new_r));
        } else {
            dhub_queue_meta_pages_locked(push_l, true, push_l, true, 0, true, K_NO_WAIT);
            snprintf(t1, sizeof(t1), "OLD R");
            snprintf(t2, sizeof(t2), "%s", sofle_art_oled_name(new_r));
        }
        need_save = true;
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
        switch (binding->param1) {
        case OLED_SET_WPM:   target = SOFLE_OLED_PAGE_WPM; break;
        case OLED_SET_DASH:  target = SOFLE_OLED_PAGE_DASH; break;
        case OLED_SET_LUNA:  target = SOFLE_OLED_PAGE_LUNA; break;
        case OLED_SET_MTRX:  target = SOFLE_OLED_PAGE_MTRX; break;
        case OLED_SET_RADR:  target = SOFLE_OLED_PAGE_RADR; break;
        case OLED_SET_HELIX: target = SOFLE_OLED_PAGE_HELIX; break;
        case OLED_SET_CUBE:  target = SOFLE_OLED_PAGE_CUBE; break;
        case OLED_SET_GRID:  target = SOFLE_OLED_PAGE_GRID; break;
        case OLED_SET_GLOBE: target = SOFLE_OLED_PAGE_GLOBE; break;
        case OLED_SET_EYES:  target = SOFLE_OLED_PAGE_EYES; break;
        case OLED_SET_WALK:  target = SOFLE_OLED_PAGE_WALK; break;
        case OLED_SET_FISH:  target = SOFLE_OLED_PAGE_FISH; break;
        case OLED_SET_DUEL:  target = SOFLE_OLED_PAGE_DUEL; break;
        case OLED_SET_WAVE:  target = SOFLE_OLED_PAGE_WAVE; break;
        case OLED_SET_STRM:  target = SOFLE_OLED_PAGE_STRM; break;
        case OLED_SET_MESH:  target = SOFLE_OLED_PAGE_MESH; break;
        case OLED_SET_TRNCH: target = SOFLE_OLED_PAGE_TRNCH; break;
        case OLED_SET_DONUT: target = SOFLE_OLED_PAGE_DONUT; break;
        case OLED_SET_WARP:  target = SOFLE_OLED_PAGE_WARP; break;
        default:             target = SOFLE_OLED_PAGE_PET; break;
        }
        doled.auto_cycle = false;
        doled.milestone_kind = OLED_MS_NONE;
        cancel_egg = true;
        doled.left_page = target;
        doled.right_page = target;
        if (!oled_is_linked_page(target)) {
            doled.last_nonlinked_l = target;
            doled.last_nonlinked_r = target;
        }
        dlink_reset_linked_fx_locked();
        if (oled_is_linked_page(target)) {
            doled.link_sync_dirty = false;
            dhub_queue_link_sync_locked(now, true, true, K_NO_WAIT);
            dhub_queue_meta_pages_locked(false, false, false, false, 0, true, K_MSEC(120));
        } else {
            dhub_queue_meta_pages_locked(true, true, true, true, 0, true, K_NO_WAIT);
        }
        snprintf(t1, sizeof(t1), "OLD");
        snprintf(t2, sizeof(t2), "%s", sofle_art_oled_name(target));
        need_save = true;
        break;
    }
    case OLED_AUTO: {
        doled.auto_cycle = !doled.auto_cycle;
        doled.last_auto_cycle_ms = now;
        bool fixed = doled.auto_cycle && dlink_ensure_distinct_solo_locked();
        dhub_queue_meta_pages_locked(fixed, fixed, false, false, 1U, true, K_NO_WAIT);
        uint8_t spd = MIN(doled.cycle_spd_idx, (uint8_t)(OLED_CYCLE_SPD_COUNT - 1U));
        snprintf(t1, sizeof(t1), "%s",
                 doled.auto_cycle ? (doled.auto_random ? "OLD RND" : "OLD SEQ") : "OLD");
        snprintf(t2, sizeof(t2), "%s", doled.auto_cycle ? oled_cycle_labels[spd] : "LCK");
        need_save = true;
        break;
    }
    case OLED_RAND: {
        doled.auto_random = !doled.auto_random;
        doled.auto_cycle = true;
        doled.rand_bag_mask = OLED_RAND_BAG_ALL & ~(1UL << doled.left_page);
        doled.last_auto_cycle_ms = now;
        bool fixed = dlink_ensure_distinct_solo_locked();
        dhub_queue_meta_pages_locked(fixed, fixed, false, false, 3U, true, K_NO_WAIT);
        snprintf(t1, sizeof(t1), "OLD");
        snprintf(t2, sizeof(t2), "%s", doled.auto_random ? "RND" : "SEQ");
        need_save = true;
        break;
    }
    case OLED_SPI:
    case OLED_SPD: {
        doled.auto_cycle = true;
        if (doled.cycle_spd_idx >= OLED_CYCLE_SPD_COUNT) {
            doled.cycle_spd_idx = oled_default_cycle_spd_idx();
        }
        if (binding->param1 == OLED_SPI) {
            if (doled.cycle_spd_idx > 0U) {
                doled.cycle_spd_idx--;
            }
        } else {
            if (doled.cycle_spd_idx + 1U < OLED_CYCLE_SPD_COUNT) {
                doled.cycle_spd_idx++;
            }
        }
        doled.last_auto_cycle_ms = now;
        bool fixed = dlink_ensure_distinct_solo_locked();
        dhub_queue_meta_pages_locked(fixed, fixed, false, false, 2U, true, K_NO_WAIT);
        snprintf(t1, sizeof(t1), "OLD");
        snprintf(t2, sizeof(t2), "%s", oled_cycle_labels[doled.cycle_spd_idx]);
        need_save = true;
        break;
    }
    case OLED_OS: {
        /* 5-step override cycle: AUTO -> lock next OS (MAC->WIN->IOS->LNX) -> AUTO */
        uint8_t bit = (uint8_t)(1U << os_slot);
        bool was_locked = (doled.host_os_locked_mask & bit) != 0U;
        uint8_t cur_os = doled.host_os[os_slot] % HOST_OS_COUNT;
        if (was_locked && cur_os == (HOST_OS_COUNT - 1U)) {
            doled.host_os_locked_mask &= (uint8_t)~bit;
            dhub_reset_os_votes_locked();
            host_probe_rearm_locked(os_slot);
            snprintf(t1, sizeof(t1), "OS");
            snprintf(t2, sizeof(t2), "AUTO");
        } else {
            uint8_t next_os = (uint8_t)((cur_os + 1U) % HOST_OS_COUNT);
            doled.host_os[os_slot] = next_os;
            doled.host_os_locked_mask |= bit;
            snprintf(t1, sizeof(t1), "OS");
            snprintf(t2, sizeof(t2), "%s", host_os_names[next_os]);
        }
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
        uint8_t kind;
        if (binding->param1 == OLED_EGG) {
            kind = dlink_pick_milestone_egg_locked(now);
        } else {
            kind = (uint8_t)(OLED_MS_FIREWORKS + (binding->param1 - OLED_EGG_FW));
            doled.milestone_last = kind;
        }
        doled.milestone_kind = kind;
        doled.milestone_start_ms = now;
        doled.milestone_until_ms = now + MILESTONE_FX_MS;
        doled.milestone_keys = doled.key_count;
        doled.milestone_auto = false;
        dhub_queue_milestone_sync_locked(kind);
        trigger_egg_kind = kind;
        trigger_egg_until = doled.milestone_until_ms;
        trigger_egg_keys = doled.key_count;
        break;
    }
    default:
        break;
    }

    k_mutex_unlock(&dhub_lock);

    if (cancel_egg) {
        sofle_dongle_screen_cancel_milestone();
    }
    if (trigger_egg_kind != OLED_MS_NONE) {
        sofle_dongle_screen_on_milestone(trigger_egg_kind, now, trigger_egg_until,
                                         trigger_egg_keys, false);
        dhub_notify_milestone_led(trigger_egg_kind);
    }
    if (t1[0] != '\0') {
        sofle_oled_notify_toast(t1, t2);
    }
    if (need_save) {
        dhub_queue_save();
    }
    return ZMK_BEHAVIOR_OPAQUE;
}

static int doled_released(struct zmk_behavior_binding *binding,
                          struct zmk_behavior_binding_event event) {
    ARG_UNUSED(binding);
    ARG_UNUSED(event);
    return ZMK_BEHAVIOR_OPAQUE;
}

static const struct behavior_driver_api doled_api = {
    .binding_pressed = doled_pressed,
    .binding_released = doled_released,
    .locality = BEHAVIOR_LOCALITY_CENTRAL,
#if IS_ENABLED(CONFIG_ZMK_BEHAVIOR_METADATA)
    .parameter_metadata = &doled_metadata,
#endif
};

#define DT_DRV_COMPAT zmk_behavior_sofle_oled
BEHAVIOR_DT_INST_DEFINE(0, NULL, NULL, NULL, NULL, POST_KERNEL,
                        CONFIG_KERNEL_INIT_PRIORITY_DEFAULT, &doled_api);
#undef DT_DRV_COMPAT
#endif

/* ============================================================================
 * Behavior 3: &sofle_vibe (svibe) — Dongle Controls, Soft-Off & Safe Reset/Boot
 * ============================================================================ */
#if DT_HAS_COMPAT_STATUS_OKAY(zmk_behavior_sofle_vibe)

#if IS_ENABLED(CONFIG_ZMK_BEHAVIOR_METADATA)
static const struct behavior_parameter_value_metadata dvibe_param_values[] = {
    {.display_name = "Vibe Voice Dictation", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = VIBE_DICTATION},
    {.display_name = "Dongle Next Page", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = VIBE_PAGE_NEXT},
    {.display_name = "Dongle Prev Page", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = VIBE_PAGE_PREV},
    {.display_name = "Toggle USB/BLE Output", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = VIBE_OUT_TOG},
    {.display_name = "Soft-Off L+R Keyboard Halves", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = VIBE_SOFT_OFF_HALVES},
    {.display_name = "Dongle 9-LED Ring Toggle", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = VIBE_RING_TOG},
    {.display_name = "Dongle 9-LED Ring Mode", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = VIBE_RING_MODE},
    {.display_name = "Vibe Accept (RET)", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = VIBE_ACCEPT},
    {.display_name = "Vibe Accept All (Cmd+RET)", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = VIBE_ACCEPT_ALL},
    {.display_name = "Vibe Abort (ESC)", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = VIBE_ABORT},
    {.display_name = "Vibe Kill (Ctrl+C)", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = VIBE_KILL},
    {.display_name = "Vibe Mode Cycle (Shift+Tab)", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = VIBE_MODE_CYCLE},
    {.display_name = "Vibe Focus AI / Theme Next", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = VIBE_FOCUS_WAIT},
    {.display_name = "Dongle Safe Reboot", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = VIBE_DONGLE_RESET},
    {.display_name = "Dongle UF2 Bootloader", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = VIBE_DONGLE_BOOT},
    {.display_name = "Dongle Prev Theme (22 HD)", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = VIBE_THEME_PREV},
    {.display_name = "Dongle Next Theme (22 HD)", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = VIBE_THEME_NEXT},
    {.display_name = "Dongle Theme Mode (RAND/SEQ/LOCK)", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = VIBE_THEME_AUTO},
    {.display_name = "Toggle Vibe Coding Mode (L4)", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = VIBE_MODE_TOG},
    {.display_name = "Coding AI Companion Next", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = VIBE_AGENT_NEXT},
    {.display_name = "Coding AI Companion Prev", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = VIBE_AGENT_PREV},
    {.display_name = "AI Companion: Gemini", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = VIBE_AGENT_GEMINI},
    {.display_name = "AI Companion: Codex", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = VIBE_AGENT_CODEX},
    {.display_name = "AI Companion: Claude", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = VIBE_AGENT_CLAUDE},
    {.display_name = "AI Companion: Grok", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = VIBE_AGENT_GROK},
    {.display_name = "AI Companion: DeepSeek", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = VIBE_AGENT_DEEPSEEK},
    {.display_name = "Dongle Immediate Sleep", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = VIBE_SLEEP_NOW},
    {.display_name = "Dongle Ring Brightness Up (+5%)", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = VIBE_RING_BRI},
    {.display_name = "Dongle Ring Brightness Down (-5%)", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = VIBE_RING_BRD},
    {.display_name = "Dongle Ring Hue Up (+15 deg)", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = VIBE_RING_HUI},
    {.display_name = "Dongle Ring Hue Down (-15 deg)", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = VIBE_RING_HUD},
    {.display_name = "Dongle Ring Speed Up (1..5)", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = VIBE_RING_SPI},
    {.display_name = "Dongle Ring Speed Down (1..5)", .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE, .value = VIBE_RING_SPD},
};

static const struct behavior_parameter_metadata_set dvibe_meta_sets[] = {
    {.param1_values = dvibe_param_values, .param1_values_len = ARRAY_SIZE(dvibe_param_values)},
};

static const struct behavior_parameter_metadata dvibe_metadata = {
    .sets_len = ARRAY_SIZE(dvibe_meta_sets),
    .sets = dvibe_meta_sets,
};
#endif

static void dongle_reboot_normal_work_fn(struct k_work *work) {
    ARG_UNUSED(work);
    dhub_flush_save_sync();
    sofle_dongle_led_flush_save();
    sofle_dongle_screen_flush_save();
    zmk_endpoint_clear_reports();
    k_sleep(K_MSEC(60));
#if IS_ENABLED(CONFIG_RETENTION_BOOT_MODE)
    (void)bootmode_set(BOOT_MODE_TYPE_NORMAL);
    sys_reboot(SYS_REBOOT_WARM);
#else
    sys_reboot(RST_WARM);
#endif
}
static K_WORK_DELAYABLE_DEFINE(dongle_reboot_normal_work, dongle_reboot_normal_work_fn);

static void dongle_reboot_boot_work_fn(struct k_work *work) {
    ARG_UNUSED(work);
    dhub_flush_save_sync();
    sofle_dongle_led_flush_save();
    sofle_dongle_screen_flush_save();
    zmk_endpoint_clear_reports();
    k_sleep(K_MSEC(60));
#if IS_ENABLED(CONFIG_RETENTION_BOOT_MODE)
    if (bootmode_set(BOOT_MODE_TYPE_BOOTLOADER) == 0) {
        sys_reboot(SYS_REBOOT_WARM);
    }
#else
    sys_reboot(RST_UF2);
#endif
}
static K_WORK_DELAYABLE_DEFINE(dongle_reboot_boot_work, dongle_reboot_boot_work_fn);

static bool dvibe_combo_busy;

#define DONGLE_CODING_LAYER_ID 4U
#define DONGLE_COMBO_POS_BASE  64U

bool sofle_dongle_coding_mode_toggle(void) {
#if ZMK_KEYMAP_LAYERS_LEN > 4
    bool was = zmk_keymap_layer_active(DONGLE_CODING_LAYER_ID);
    (void)zmk_keymap_layer_toggle(DONGLE_CODING_LAYER_ID, true);
    return !was;
#else
    return false;
#endif
}

void sofle_dongle_coding_mode_set(bool on) {
#if ZMK_KEYMAP_LAYERS_LEN > 4
    if (on) {
        (void)zmk_keymap_layer_activate(DONGLE_CODING_LAYER_ID, true);
    } else {
        (void)zmk_keymap_layer_deactivate(DONGLE_CODING_LAYER_ID, true);
    }
#else
    ARG_UNUSED(on);
#endif
}

static uint32_t dvibe_hid_keycode(uint32_t cmd) {
    switch (cmd) {
    case VIBE_ACCEPT:
        return RET;
    case VIBE_ACCEPT_ALL:
        return LG(RET);
    case VIBE_ABORT:
        return ESC;
    case VIBE_KILL:
        return LC(C);
    case VIBE_MODE_CYCLE:
        return LS(TAB);
    default:
        return 0U;
    }
}

static int dvibe_pressed(struct zmk_behavior_binding *binding,
                         struct zmk_behavior_binding_event event) {
    if (binding->param1 >= VIBE_COMBO_1 && binding->param1 <= VIBE_COMBO_4) {
        /* Route physical Dongle combo to Studio-editable virtual keymap position 64..67 */
        if (dvibe_combo_busy || event.position >= DONGLE_COMBO_POS_BASE) {
            return ZMK_BEHAVIOR_OPAQUE;
        }
        uint8_t slot = (uint8_t)(binding->param1 - VIBE_COMBO_1);
        sofle_dongle_screen_note_combo_hit(slot);
        sofle_dongle_led_key_pulse(slot);
        dvibe_combo_busy = true;
        (void)zmk_keymap_position_state_changed(event.source, DONGLE_COMBO_POS_BASE + slot, true,
                                                event.timestamp);
        dvibe_combo_busy = false;
        return ZMK_BEHAVIOR_OPAQUE;
    }

    uint32_t kc = dvibe_hid_keycode(binding->param1);
    if (kc != 0U) {
        (void)raise_zmk_keycode_state_changed_from_encoded(kc, true, event.timestamp);
    }

    switch (binding->param1) {
    case VIBE_DICTATION: {
        enum sofle_vibe_state cur = sofle_dongle_vibe_get_state(NULL, 0);
        if (cur == SOFLE_VIBE_VOICE) {
            sofle_dongle_vibe_set_state(SOFLE_VIBE_IDLE, "IDLE");
            sofle_vibe_link_emit_key("VOICE_OFF");
            sofle_vibe_link_emit_state(SOFLE_VIBE_IDLE);
            sofle_dongle_screen_note_action("MIC");
            sofle_oled_notify_toast("MIC", "OFF");
        } else {
            sofle_dongle_vibe_set_state(SOFLE_VIBE_VOICE, "MIC");
            sofle_vibe_link_emit_key("VOICE_ON");
            sofle_vibe_link_emit_state(SOFLE_VIBE_VOICE);
            sofle_dongle_screen_note_action("MIC");
            sofle_oled_notify_toast("MIC", "ON");
        }
        break;
    }
    case VIBE_PAGE_NEXT:
        sofle_dongle_screen_next_page(1);
        break;
    case VIBE_PAGE_PREV:
        sofle_dongle_screen_next_page(-1);
        break;
    case VIBE_OUT_TOG: {
        zmk_endpoint_toggle_preferred_transport();
        enum zmk_transport pref = zmk_endpoint_get_preferred_transport();
        sofle_oled_notify_toast("OUT", (pref == ZMK_TRANSPORT_USB) ? "USB" : "BLE");
        break;
    }
    case VIBE_SOFT_OFF_HALVES:
        dsys_start_action(SRGB_SYS_OFF, false);
        break;
    case VIBE_RING_TOG: {
        bool on = sofle_dongle_led_toggle_ring();
        bool amb = false, rail = false;
        uint8_t mode = 0;
        sofle_dongle_led_get_ring_status(&amb, &mode, &rail);
        const char *mshort = (mode < SOFLE_RING_MODE_COUNT) ? ring_mode_short[mode] : "OFF";
        sofle_oled_notify_toast("RNG", on ? mshort : "OFF");
        break;
    }
    case VIBE_RING_MODE: {
        uint8_t mode = sofle_dongle_led_next_mode();
        const char *mshort = (mode < SOFLE_RING_MODE_COUNT) ? ring_mode_short[mode] : "OFF";
        sofle_oled_notify_toast("RNG", mshort);
        break;
    }
    case VIBE_ACCEPT:
        sofle_vibe_link_emit_key("ACCEPT");
        sofle_dongle_screen_note_action("OK");
        if (sofle_dongle_vibe_get_state(NULL, 0) == SOFLE_VIBE_WAITING) {
            sofle_oled_notify_toast("AI", "OK");
        }
        break;
    case VIBE_ACCEPT_ALL:
        sofle_vibe_link_emit_key("ACCEPT_ALL");
        sofle_dongle_screen_note_action("ALL");
        sofle_oled_notify_toast("AI", "ALL");
        break;
    case VIBE_ABORT:
        sofle_vibe_link_emit_key("ABORT");
        sofle_dongle_screen_note_action("ESC");
        break;
    case VIBE_KILL:
        sofle_vibe_link_emit_key("KILL");
        sofle_dongle_screen_note_action("^C");
        sofle_oled_notify_toast("AI", "^C");
        break;
    case VIBE_MODE_CYCLE:
        sofle_vibe_link_emit_key("MODE_CYCLE");
        sofle_dongle_screen_note_action("MOD");
        sofle_oled_notify_toast("AI", "MOD");
        break;
    case VIBE_FOCUS_WAIT: {
        enum sofle_vibe_state vst = sofle_dongle_vibe_get_state(NULL, 0);
        if ((vst == SOFLE_VIBE_WAITING || vst == SOFLE_VIBE_ERROR) &&
            sofle_vibe_link_is_connected(NULL, NULL)) {
            sofle_vibe_link_emit_key("FOCUS_WAIT");
            sofle_dongle_screen_note_action("FCS");
            sofle_oled_notify_toast("AI", "FCS");
        } else if (sofle_dongle_screen_is_coding_mode()) {
            sofle_vibe_link_emit_key("FOCUS_WAIT");
            (void)sofle_dongle_screen_step_companion(1);
        } else {
            sofle_dongle_screen_next_theme();
        }
        break;
    }
    case VIBE_MODE_TOG:
        (void)sofle_dongle_coding_mode_toggle();
        break;
    case VIBE_AGENT_NEXT:
        (void)sofle_dongle_screen_step_companion(1);
        break;
    case VIBE_AGENT_PREV:
        (void)sofle_dongle_screen_step_companion(-1);
        break;
    case VIBE_AGENT_GEMINI:
        sofle_dongle_screen_set_companion(SOFLE_COMP_GEMINI, true);
        break;
    case VIBE_AGENT_CODEX:
        sofle_dongle_screen_set_companion(SOFLE_COMP_CODEX, true);
        break;
    case VIBE_AGENT_CLAUDE:
        sofle_dongle_screen_set_companion(SOFLE_COMP_CLAUDE, true);
        break;
    case VIBE_AGENT_GROK:
        sofle_dongle_screen_set_companion(SOFLE_COMP_GROK, true);
        break;
    case VIBE_AGENT_DEEPSEEK:
        sofle_dongle_screen_set_companion(SOFLE_COMP_DEEPSEEK, true);
        break;
    case VIBE_RING_BRI:
    case VIBE_RING_BRD: {
        uint8_t brt = sofle_dongle_led_adjust_brightness(
            (binding->param1 == VIBE_RING_BRI) ? 5 : -5);
        char msg[16];
        snprintf(msg, sizeof(msg), "B %u%%", (unsigned)brt);
        sofle_oled_notify_toast("RNG", msg);
        break;
    }
    case VIBE_RING_HUI:
    case VIBE_RING_HUD: {
        uint16_t hue = sofle_dongle_led_adjust_hue(
            (binding->param1 == VIBE_RING_HUI) ? 15 : -15);
        char msg[16];
        snprintf(msg, sizeof(msg), "H %u", (unsigned)hue);
        sofle_oled_notify_toast("RNG", msg);
        break;
    }
    case VIBE_RING_SPI:
    case VIBE_RING_SPD: {
        uint8_t spd = sofle_dongle_led_adjust_speed(
            (binding->param1 == VIBE_RING_SPI) ? 1 : -1);
        char msg[16];
        snprintf(msg, sizeof(msg), "S %u/5", (unsigned)spd);
        sofle_oled_notify_toast("RNG", msg);
        break;
    }
    case VIBE_SLEEP_NOW:
        sofle_dongle_screen_force_sleep();
        sofle_dongle_led_force_sleep();
        break;
    case VIBE_THEME_NEXT:
        sofle_dongle_screen_next_theme();
        break;
    case VIBE_THEME_PREV:
        sofle_dongle_screen_prev_theme();
        break;
    case VIBE_THEME_AUTO:
        sofle_dongle_screen_cycle_theme_mode();
        break;
    case VIBE_DONGLE_RESET:
        sofle_oled_notify_system("SYS", "RST");
        k_work_reschedule_for_queue(zmk_workqueue_lowprio_work_q(), &dongle_reboot_normal_work,
                                    K_MSEC(180));
        break;
    case VIBE_DONGLE_BOOT:
        sofle_oled_notify_system("SYS", "UF2");
        k_work_reschedule_for_queue(zmk_workqueue_lowprio_work_q(), &dongle_reboot_boot_work,
                                    K_MSEC(180));
        break;
    default:
        return -ENOTSUP;
    }
    return ZMK_BEHAVIOR_OPAQUE;
}

static int dvibe_released(struct zmk_behavior_binding *binding,
                          struct zmk_behavior_binding_event event) {
    if (binding->param1 >= VIBE_COMBO_1 && binding->param1 <= VIBE_COMBO_4) {
        if (dvibe_combo_busy || event.position >= DONGLE_COMBO_POS_BASE) {
            return ZMK_BEHAVIOR_OPAQUE;
        }
        uint8_t slot = (uint8_t)(binding->param1 - VIBE_COMBO_1);
        dvibe_combo_busy = true;
        (void)zmk_keymap_position_state_changed(event.source, DONGLE_COMBO_POS_BASE + slot, false,
                                                event.timestamp);
        dvibe_combo_busy = false;
        return ZMK_BEHAVIOR_OPAQUE;
    }

    uint32_t kc = dvibe_hid_keycode(binding->param1);
    if (kc != 0U) {
        (void)raise_zmk_keycode_state_changed_from_encoded(kc, false, event.timestamp);
    }
    return ZMK_BEHAVIOR_OPAQUE;
}

static const struct behavior_driver_api dvibe_api = {
    .binding_pressed = dvibe_pressed,
    .binding_released = dvibe_released,
    .locality = BEHAVIOR_LOCALITY_CENTRAL,
#if IS_ENABLED(CONFIG_ZMK_BEHAVIOR_METADATA)
    .parameter_metadata = &dvibe_metadata,
#endif
};

#define DT_DRV_COMPAT zmk_behavior_sofle_vibe
BEHAVIOR_DT_INST_DEFINE(0, NULL, NULL, NULL, NULL, POST_KERNEL,
                        CONFIG_KERNEL_INIT_PRIORITY_DEFAULT, &dvibe_api);
#undef DT_DRV_COMPAT
#endif

static int dhub_init(void) {
    int64_t now = k_uptime_get();
    k_mutex_lock(&dhub_lock, K_FOREVER);
    doled.boot_ref_ms = now;
    doled.last_auto_cycle_ms = now;
    doled.link_epoch_ms = now;
    if (doled.cycle_spd_idx >= OLED_CYCLE_SPD_COUNT) {
        doled.cycle_spd_idx = oled_default_cycle_spd_idx();
    }
    doled.caps_on = (zmk_hid_indicators_get_current_profile() & HID_INDICATOR_CAPS_LOCK) != 0;
    for (int i = 0; i < MAX_PEERS; i++) {
        peers[i].side = -1;
        k_work_init_delayable(&peers[i].disc_work, peer_disc_work_fn);
        k_work_init_delayable(&peers[i].sub_work, peer_sub_work_fn);
        k_work_init_delayable(&peers[i].read_work, peer_read_work_fn);
    }
    k_mutex_unlock(&dhub_lock);

    k_timer_start(&link_clock_timer, K_MSEC(LINK_FAST_MS), K_MSEC(LINK_FAST_MS));
    return 0;
}

SYS_INIT(dhub_init, APPLICATION, CONFIG_APPLICATION_INIT_PRIORITY);
