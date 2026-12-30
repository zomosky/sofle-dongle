/*
 * Copyright (c) 2026 Sofle RGB v2.1 Improved — Sofle-Dongle v1
 * SPDX-License-Identifier: MIT
 *
 * Dual-Channel Bidirectional Vibe Coding Link + W25Q128 Serial Flash Burner:
 *   - Transport 1 (Wired): Dedicated 2nd USB CDC-ACM virtual serial port
 *     (`vibe_usb_uart`, completely independent of ZMK Studio's RPC CDC-ACM!).
 *   - Transport 2 (Wireless): Encrypted custom BLE GATT service (`SOFLE_VIBE_SVC`)
 *     reusing the bonded BLE HID connection to macOS/Windows/Linux.
 *       * Service UUID: 50f1e220-7a42-4b91-9c88-50f1e0000001
 *       * RX Char (Write / WriteNoResp): 50f1e220-7a42-4b91-9c88-50f1e0000002
 *       * TX Char (Read / Notify):       50f1e220-7a42-4b91-9c88-50f1e0000003
 *   - Unified UTF-8 line protocol (newline '\n' terminated):
 *       PING
 *       V|<state>|<agent>|<run>|<wait>|<elapsed>|<prog>|<title>|<detail>
 *       TOAST|<line1>|<line2>
 *       RING|<RAINBOW|MAC84|COMET|BREATHE|OFF|TOG>
 *       PAGE|<0..3>
 *       OS|<MAC|WIN|IOS|LNX|AUTO>
 *       FINFO | FBEGIN | FERASE|<off_hex>|<len_hex> | FWRITE|<off_hex>|<crc32_hex>|<b64>
 *       FREAD|<off_hex>|<len> | FEND | FRELOAD
 *   - Dongle -> Host reverse events:
 *       EVT|KEY|<ACCEPT|ACCEPT_ALL|ABORT|KILL|VOICE_ON|VOICE_OFF|MODE_CYCLE|FOCUS_WAIT>
 *       EVT|STATE|<IDLE|VOICE|THINK|WAIT|DONE|ERR>
 */

#include <ctype.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <zephyr/device.h>
#include <zephyr/drivers/flash.h>
#include <zephyr/drivers/uart.h>
#include <zephyr/init.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/base64.h>
#include <zephyr/sys/crc.h>
#include <zephyr/sys/ring_buffer.h>

#if IS_ENABLED(CONFIG_ZMK_BLE)
#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/bluetooth/uuid.h>
#include <zmk/ble.h>
#endif

#if IS_ENABLED(CONFIG_USB_DEVICE_STACK)
#include <zmk/usb.h>
#endif
#include <zmk/workqueue.h>

#include <sofle_features.h>

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

#define VIBE_FW_VERSION "2.4.0"
#define VIBE_LINE_MAX 544U
#define VIBE_FLASH_MAX_CHUNK 256U
#define VIBE_FLASH_TOTAL_SIZE (16U * 1024U * 1024U)
#define VIBE_FLASH_SECTOR_SIZE 4096U
#define VIBE_LINK_TIMEOUT_MS 90000LL

#define HAS_VIBE_USB DT_NODE_EXISTS(DT_NODELABEL(vibe_usb_uart))
#if HAS_VIBE_USB
static const struct device *const vibe_uart_dev = DEVICE_DT_GET(DT_NODELABEL(vibe_usb_uart));
#endif

#define HAS_EXT_FLASH DT_NODE_EXISTS(DT_NODELABEL(ext_flash))
#if HAS_EXT_FLASH
static const struct device *const ext_flash_dev = DEVICE_DT_GET(DT_NODELABEL(ext_flash));
#endif

RING_BUF_DECLARE(vibe_usb_rx_rb, 1024);
RING_BUF_DECLARE(vibe_usb_tx_rb, 512);
RING_BUF_DECLARE(vibe_ble_rx_rb, 512);

static char usb_line_buf[VIBE_LINE_MAX];
static size_t usb_line_len;
static char ble_line_buf[VIBE_LINE_MAX];
static size_t ble_line_len;

static K_MUTEX_DEFINE(vibe_link_lock);
static int64_t last_usb_rx_ms;
static int64_t last_ble_rx_ms;
static bool ble_notify_enabled;
static bool usb_uart_ready;

static void vibe_rx_work_fn(struct k_work *work);
static K_WORK_DEFINE(vibe_rx_work, vibe_rx_work_fn);

/* ============================================================================
 * Transport TX helpers (USB CDC-ACM + BLE GATT Notify)
 * ============================================================================ */

static void vibe_usb_tx_str(const char *str) {
#if HAS_VIBE_USB
    if (!usb_uart_ready || !str) {
        return;
    }
#if IS_ENABLED(CONFIG_USB_DEVICE_STACK)
    if (!zmk_usb_is_powered()) {
        return;
    }
#endif
    size_t len = strlen(str);
    if (len == 0U) {
        return;
    }
    /* Drop silently if USB host terminal isn't draining TX buffer (never block HID) */
    if (ring_buf_space_get(&vibe_usb_tx_rb) < len) {
        ring_buf_reset(&vibe_usb_tx_rb);
    }
    (void)ring_buf_put(&vibe_usb_tx_rb, (const uint8_t *)str, (uint32_t)len);
#if IS_ENABLED(CONFIG_UART_INTERRUPT_DRIVEN)
    uart_irq_tx_enable(vibe_uart_dev);
#endif
#else
    ARG_UNUSED(str);
#endif
}

#if IS_ENABLED(CONFIG_ZMK_BLE)
#define SOFLE_VIBE_SVC_UUID_VAL \
    BT_UUID_128_ENCODE(0x50f1e220, 0x7a42, 0x4b91, 0x9c88, 0x50f1e0000001)
#define SOFLE_VIBE_RX_UUID_VAL \
    BT_UUID_128_ENCODE(0x50f1e220, 0x7a42, 0x4b91, 0x9c88, 0x50f1e0000002)
#define SOFLE_VIBE_TX_UUID_VAL \
    BT_UUID_128_ENCODE(0x50f1e220, 0x7a42, 0x4b91, 0x9c88, 0x50f1e0000003)

static struct bt_uuid_128 vibe_svc_uuid = BT_UUID_INIT_128(SOFLE_VIBE_SVC_UUID_VAL);
static struct bt_uuid_128 vibe_rx_uuid = BT_UUID_INIT_128(SOFLE_VIBE_RX_UUID_VAL);
static struct bt_uuid_128 vibe_tx_uuid = BT_UUID_INIT_128(SOFLE_VIBE_TX_UUID_VAL);

static char ble_last_tx[96] = "READY\n";

static ssize_t vibe_ble_rx_write(struct bt_conn *conn, const struct bt_gatt_attr *attr,
                                 const void *buf, uint16_t len, uint16_t offset, uint8_t flags) {
    ARG_UNUSED(conn);
    ARG_UNUSED(attr);
    ARG_UNUSED(offset);
    ARG_UNUSED(flags);

    if (len > 0U && buf != NULL) {
        (void)ring_buf_put(&vibe_ble_rx_rb, (const uint8_t *)buf, len);
        k_work_submit_to_queue(zmk_workqueue_lowprio_work_q(), &vibe_rx_work);
    }
    return len;
}

static ssize_t vibe_ble_tx_read(struct bt_conn *conn, const struct bt_gatt_attr *attr, void *buf,
                                uint16_t len, uint16_t offset) {
    char snap[sizeof(ble_last_tx)];
    k_mutex_lock(&vibe_link_lock, K_FOREVER);
    snprintf(snap, sizeof(snap), "%s", ble_last_tx);
    k_mutex_unlock(&vibe_link_lock);
    return bt_gatt_attr_read(conn, attr, buf, len, offset, snap, strlen(snap));
}

static void vibe_ble_ccc_changed(const struct bt_gatt_attr *attr, uint16_t value) {
    ARG_UNUSED(attr);
    k_mutex_lock(&vibe_link_lock, K_FOREVER);
    ble_notify_enabled = (value == BT_GATT_CCC_NOTIFY);
    if (ble_notify_enabled) {
        last_ble_rx_ms = k_uptime_get();
    }
    k_mutex_unlock(&vibe_link_lock);
}

BT_GATT_SERVICE_DEFINE(
    sofle_vibe_svc,
    BT_GATT_PRIMARY_SERVICE(&vibe_svc_uuid),
    BT_GATT_CHARACTERISTIC(&vibe_rx_uuid.uuid,
                           BT_GATT_CHRC_WRITE | BT_GATT_CHRC_WRITE_WITHOUT_RESP,
                           BT_GATT_PERM_WRITE_ENCRYPT, NULL, vibe_ble_rx_write, NULL),
    BT_GATT_CHARACTERISTIC(&vibe_tx_uuid.uuid,
                           BT_GATT_CHRC_READ | BT_GATT_CHRC_NOTIFY,
                           BT_GATT_PERM_READ_ENCRYPT, vibe_ble_tx_read, NULL, NULL),
    BT_GATT_CCC(vibe_ble_ccc_changed,
                BT_GATT_PERM_READ_ENCRYPT | BT_GATT_PERM_WRITE_ENCRYPT),
);

static void vibe_ble_tx_str(const char *str) {
    if (!str) {
        return;
    }
    k_mutex_lock(&vibe_link_lock, K_FOREVER);
    snprintf(ble_last_tx, sizeof(ble_last_tx), "%s", str);
    bool enabled = ble_notify_enabled;
    k_mutex_unlock(&vibe_link_lock);

    if (!enabled) {
        return;
    }

    size_t total = strlen(str);
    size_t sent = 0U;
    /* Chunk to safe 20-byte BLE ATT MTU increments so any BLE host reassembles up to '\n' */
    while (sent < total) {
        size_t chunk = MIN(20U, total - sent);
        int rc = bt_gatt_notify(NULL, &sofle_vibe_svc.attrs[3], str + sent, (uint16_t)chunk);
        if (rc < 0) {
            break;
        }
        sent += chunk;
    }
}
#else
static void vibe_ble_tx_str(const char *str) {
    ARG_UNUSED(str);
}
#endif

static void vibe_reply(bool from_ble, const char *line) {
    if (from_ble) {
        vibe_ble_tx_str(line);
    } else {
        vibe_usb_tx_str(line);
    }
}

/* ============================================================================
 * USB CDC-ACM Interrupt Handler
 * ============================================================================ */

#if HAS_VIBE_USB && IS_ENABLED(CONFIG_UART_INTERRUPT_DRIVEN)
static void vibe_uart_isr(const struct device *dev, void *user_data) {
    ARG_UNUSED(user_data);
    if (!uart_irq_update(dev)) {
        return;
    }

    if (uart_irq_rx_ready(dev)) {
        uint8_t tmp[64];
        int rd;
        bool got_any = false;
        while ((rd = uart_fifo_read(dev, tmp, sizeof(tmp))) > 0) {
            (void)ring_buf_put(&vibe_usb_rx_rb, tmp, (uint32_t)rd);
            got_any = true;
        }
        if (got_any) {
            k_work_submit_to_queue(zmk_workqueue_lowprio_work_q(), &vibe_rx_work);
        }
    }

    if (uart_irq_tx_ready(dev)) {
        uint8_t *ptr;
        uint32_t avail = ring_buf_get_claim(&vibe_usb_tx_rb, &ptr, 64U);
        if (avail == 0U) {
            uart_irq_tx_disable(dev);
        } else {
            int written = uart_fifo_fill(dev, ptr, (int)avail);
            ring_buf_get_finish(&vibe_usb_tx_rb, (uint32_t)MAX(written, 0));
            if (written <= 0 || ring_buf_is_empty(&vibe_usb_tx_rb)) {
                uart_irq_tx_disable(dev);
            }
        }
    }
}
#endif

/* ============================================================================
 * Protocol Parser (Vibe State + Ring + Toast + W25Q128 Serial Flasher)
 * ============================================================================ */

static enum sofle_vibe_state parse_state_token(const char *s) {
    if (!s) {
        return SOFLE_VIBE_IDLE;
    }
    if (strcmp(s, "VOICE") == 0) {
        return SOFLE_VIBE_VOICE;
    }
    if (strcmp(s, "THINK") == 0 || strcmp(s, "THINKING") == 0) {
        return SOFLE_VIBE_THINKING;
    }
    if (strcmp(s, "WAIT") == 0 || strcmp(s, "WAITING") == 0) {
        return SOFLE_VIBE_WAITING;
    }
    if (strcmp(s, "DONE") == 0) {
        return SOFLE_VIBE_DONE;
    }
    if (strcmp(s, "ERR") == 0 || strcmp(s, "ERROR") == 0) {
        return SOFLE_VIBE_ERROR;
    }
    return SOFLE_VIBE_IDLE;
}

static const char *state_to_token(enum sofle_vibe_state st) {
    switch (st) {
    case SOFLE_VIBE_VOICE:
        return "VOICE";
    case SOFLE_VIBE_THINKING:
        return "THINK";
    case SOFLE_VIBE_WAITING:
        return "WAIT";
    case SOFLE_VIBE_DONE:
        return "DONE";
    case SOFLE_VIBE_ERROR:
        return "ERR";
    default:
        return "IDLE";
    }
}

/* Split pipe-delimited string in-place into up to max_fields pointers */
static int split_pipe(char *line, char **fields, int max_fields) {
    int n = 0;
    char *p = line;
    while (n < max_fields) {
        fields[n++] = p;
        char *bar = strchr(p, '|');
        if (!bar) {
            break;
        }
        *bar = '\0';
        p = bar + 1;
    }
    return n;
}

static bool parse_hex_u32(const char *s, uint32_t *out) {
    if (!s || !s[0] || !out) {
        return false;
    }
    char *end = NULL;
    unsigned long v = strtoul(s, &end, 16);
    if (!end || *end != '\0') {
        return false;
    }
    *out = (uint32_t)v;
    return true;
}

static void handle_vibe_command(char *line, bool from_ble) {
    if (!line || line[0] == '\0') {
        return;
    }

    int64_t now = k_uptime_get();
    k_mutex_lock(&vibe_link_lock, K_FOREVER);
    if (from_ble) {
        last_ble_rx_ms = now;
    } else {
        last_usb_rx_ms = now;
    }
    k_mutex_unlock(&vibe_link_lock);

    char *f[10];
    int nf = split_pipe(line, f, 10);
    if (nf < 1) {
        return;
    }
    const char *cmd = f[0];

    /* 1. PING -> Identity, FW version, W25Q128 & CJK font status */
    if (strcmp(cmd, "PING") == 0) {
        struct sofle_ext_font_info fi = {0};
#if IS_ENABLED(CONFIG_SOFLE_DONGLE_EXT_FONT)
        sofle_ext_font_get_info(&fi);
#endif
        char resp[96];
        snprintf(resp, sizeof(resp), "PONG|FW=%s|FLASH=%s|FONT=%u|MODE=%s\n",
                 VIBE_FW_VERSION, fi.flash_ready ? "OK" : "ERR",
                 (unsigned)fi.glyph_count, from_ble ? "BLE" : "USB");
        vibe_reply(from_ble, resp);
        return;
    }

    /* 2. V|<state>|<agent>|<run>|<wait>|<elapsed>|<prog>|<title>|<detail> */
    if (strcmp(cmd, "V") == 0 && nf >= 2) {
        enum sofle_vibe_state st = parse_state_token(f[1]);
        const char *agent = (nf >= 3) ? f[2] : "VIBE";
        uint8_t run_c = (nf >= 4) ? (uint8_t)CLAMP(atoi(f[3]), 0, 99) : 0U;
        uint8_t wait_c = (nf >= 5) ? (uint8_t)CLAMP(atoi(f[4]), 0, 99) : 0U;
        uint32_t elapsed = (nf >= 6) ? (uint32_t)MAX(0, atoi(f[5])) : 0U;
        int8_t prog = (nf >= 7) ? (int8_t)CLAMP(atoi(f[6]), -1, 100) : -1;
        const char *title = (nf >= 8) ? f[7] : "";
        const char *detail = (nf >= 9) ? f[8] : "";

        sofle_dongle_vibe_set_rich(st, agent, run_c, wait_c, elapsed, prog,
                                   title, detail, true, from_ble);
        if (agent && agent[0] != '\0') {
            if (strstr(agent, "GEM") || strstr(agent, "AGY") || strstr(agent, "ANTIGRAV")) {
                sofle_dongle_screen_set_companion(SOFLE_COMP_GEMINI, false);
            } else if (strstr(agent, "CODEX") || strstr(agent, "OPENAI") || strstr(agent, "GPT")) {
                sofle_dongle_screen_set_companion(SOFLE_COMP_CODEX, false);
            } else if (strstr(agent, "CLAUDE") || strstr(agent, "ANTH")) {
                sofle_dongle_screen_set_companion(SOFLE_COMP_CLAUDE, false);
            } else if (strstr(agent, "GROK") || strstr(agent, "XAI")) {
                sofle_dongle_screen_set_companion(SOFLE_COMP_GROK, false);
            } else if (strstr(agent, "DEEP") || strstr(agent, "SEEK") || strcmp(agent, "DS") == 0) {
                sofle_dongle_screen_set_companion(SOFLE_COMP_DEEPSEEK, false);
            }
        }
        vibe_reply(from_ble, "OK|V\n");
        return;
    }

    /* 2b. MODE|<CODING|NORMAL|TOG> — Toggle or set dedicated Vibe Coding Mode (Layer 4) */
    if (strcmp(cmd, "MODE") == 0 && nf >= 2) {
        if (strcmp(f[1], "CODING") == 0 || strcmp(f[1], "CODE") == 0 || strcmp(f[1], "ON") == 0) {
            sofle_dongle_coding_mode_set(true);
        } else if (strcmp(f[1], "NORMAL") == 0 || strcmp(f[1], "OFF") == 0) {
            sofle_dongle_coding_mode_set(false);
        } else {
            (void)sofle_dongle_coding_mode_toggle();
        }
        vibe_reply(from_ble, sofle_dongle_screen_is_coding_mode() ? "OK|MODE|CODING\n"
                                                                  : "OK|MODE|NORMAL\n");
        return;
    }

    /* 2c. AGENT|<GEMINI|CODEX|CLAUDE|GROK|DEEPSEEK|NEXT|PREV|0..4> — Switch Coding Monitor AI Companion */
    if (strcmp(cmd, "AGENT") == 0 && nf >= 2) {
        const char *tok = f[1];
        if (strcmp(tok, "NEXT") == 0) {
            (void)sofle_dongle_screen_step_companion(1);
        } else if (strcmp(tok, "PREV") == 0) {
            (void)sofle_dongle_screen_step_companion(-1);
        } else if (strcmp(tok, "GEMINI") == 0 || strcmp(tok, "0") == 0) {
            sofle_dongle_screen_set_companion(SOFLE_COMP_GEMINI, true);
        } else if (strcmp(tok, "CODEX") == 0 || strcmp(tok, "1") == 0) {
            sofle_dongle_screen_set_companion(SOFLE_COMP_CODEX, true);
        } else if (strcmp(tok, "CLAUDE") == 0 || strcmp(tok, "2") == 0) {
            sofle_dongle_screen_set_companion(SOFLE_COMP_CLAUDE, true);
        } else if (strcmp(tok, "GROK") == 0 || strcmp(tok, "3") == 0) {
            sofle_dongle_screen_set_companion(SOFLE_COMP_GROK, true);
        } else if (strcmp(tok, "DEEPSEEK") == 0 || strcmp(tok, "DS") == 0 ||
                   strcmp(tok, "WHALE") == 0 || strcmp(tok, "4") == 0) {
            sofle_dongle_screen_set_companion(SOFLE_COMP_DEEPSEEK, true);
        }
        char resp[32];
        snprintf(resp, sizeof(resp), "OK|AGENT|%s\n",
                 sofle_dongle_companion_name(sofle_dongle_screen_get_companion()));
        vibe_reply(from_ble, resp);
        return;
    }

    /* 3. TOAST|<line1>|<line2> */
    if (strcmp(cmd, "TOAST") == 0 && nf >= 2) {
        sofle_oled_notify_toast(f[1], (nf >= 3) ? f[2] : "");
        sofle_dongle_led_notify_pulse(56, 189, 248, CONFIG_SOFLE_DONGLE_LED_BAT_NOTIFY_MS);
        vibe_reply(from_ble, "OK|TOAST\n");
        return;
    }

    /* 4. RING|<RAINBOW|MAC84|COMET|BREATHE|THEME|SOLID|OFF|TOG|BRT|HUE|SPD> */
    if (strcmp(cmd, "RING") == 0 && nf >= 2) {
        if (strcmp(f[1], "TOG") == 0) {
            bool on = sofle_dongle_led_toggle_ring();
            vibe_reply(from_ble, on ? "OK|RING|ON\n" : "OK|RING|OFF\n");
            return;
        }
        if (strcmp(f[1], "BRT") == 0 && nf >= 3) {
            uint8_t brt = sofle_dongle_led_set_brightness((uint8_t)CLAMP(atoi(f[2]), 5, 100));
            char resp[32];
            snprintf(resp, sizeof(resp), "OK|RING|BRT=%u\n", (unsigned)brt);
            vibe_reply(from_ble, resp);
            return;
        }
        if (strcmp(f[1], "HUE") == 0 && nf >= 3) {
            uint16_t hue = sofle_dongle_led_set_hue((uint16_t)(atoi(f[2]) % 360));
            char resp[32];
            snprintf(resp, sizeof(resp), "OK|RING|HUE=%u\n", (unsigned)hue);
            vibe_reply(from_ble, resp);
            return;
        }
        if (strcmp(f[1], "SPD") == 0 && nf >= 3) {
            uint8_t spd = sofle_dongle_led_set_speed((uint8_t)CLAMP(atoi(f[2]), 1, 5));
            char resp[32];
            snprintf(resp, sizeof(resp), "OK|RING|SPD=%u\n", (unsigned)spd);
            vibe_reply(from_ble, resp);
            return;
        }
        uint8_t mode = SOFLE_RING_RAINBOW;
        if (strcmp(f[1], "MAC84") == 0) {
            mode = SOFLE_RING_MAC84;
        } else if (strcmp(f[1], "COMET") == 0) {
            mode = SOFLE_RING_COMET;
        } else if (strcmp(f[1], "BREATHE") == 0) {
            mode = SOFLE_RING_BREATHE;
        } else if (strcmp(f[1], "THEME") == 0 || strcmp(f[1], "SYNC") == 0) {
            mode = SOFLE_RING_THEME;
        } else if (strcmp(f[1], "SOLID") == 0) {
            mode = SOFLE_RING_SOLID;
        } else if (strcmp(f[1], "OFF") == 0) {
            mode = SOFLE_RING_OFF;
        }
        sofle_dongle_led_set_ring_mode(mode);
        char resp[32];
        snprintf(resp, sizeof(resp), "OK|RING|%s\n", sofle_dongle_ring_mode_name(mode));
        vibe_reply(from_ble, resp);
        return;
    }

    /* 5. PAGE|<0..3> */
    if (strcmp(cmd, "PAGE") == 0 && nf >= 2) {
        int pg = CLAMP(atoi(f[1]), 0, SOFLE_DONGLE_PAGE_COUNT - 1);
        sofle_oled_set_page((uint8_t)pg);
        char resp[24];
        snprintf(resp, sizeof(resp), "OK|PAGE|%d\n", pg);
        vibe_reply(from_ble, resp);
        return;
    }

    /* 5a. OS|<MAC|WIN|IOS|LNX|AUTO> — Host bridge OS hint or re-enable auto-detection */
    if (strcmp(cmd, "OS") == 0 && nf >= 2) {
        const char *tok = f[1];
        if (strcmp(tok, "AUTO") == 0) {
            sofle_dongle_set_host_os_auto();
            vibe_reply(from_ble, "OK|OS|AUTO\n");
            return;
        }
        if (strcmp(tok, "MAC") == 0 || strcmp(tok, "MACOS") == 0 ||
            strcmp(tok, "DARWIN") == 0 || strcmp(tok, "0") == 0) {
            sofle_dongle_set_host_os_hint(0U, false);
            vibe_reply(from_ble, "OK|OS|MAC\n");
            return;
        }
        if (strcmp(tok, "WIN") == 0 || strcmp(tok, "WINDOWS") == 0 || strcmp(tok, "1") == 0) {
            sofle_dongle_set_host_os_hint(1U, false);
            vibe_reply(from_ble, "OK|OS|WIN\n");
            return;
        }
        if (strcmp(tok, "IOS") == 0 || strcmp(tok, "IPADOS") == 0 || strcmp(tok, "2") == 0) {
            sofle_dongle_set_host_os_hint(2U, false);
            vibe_reply(from_ble, "OK|OS|IOS\n");
            return;
        }
        if (strcmp(tok, "LNX") == 0 || strcmp(tok, "LINUX") == 0 || strcmp(tok, "3") == 0) {
            sofle_dongle_set_host_os_hint(3U, false);
            vibe_reply(from_ble, "OK|OS|LNX\n");
            return;
        }
        vibe_reply(from_ble, "ERR|OS\n");
        return;
    }

    /* 5b. THEME|<NEXT|PREV|AUTO|RAND|SEQ|LOCK|CYCLE|0..21|NAME> — Control Page 1 22-theme HD stage */
    if (strcmp(cmd, "THEME") == 0 && nf >= 2) {
        const char *tok = f[1];
        if (strcmp(tok, "NEXT") == 0) {
            sofle_dongle_screen_next_theme();
            vibe_reply(from_ble, "OK|THEME|NEXT\n");
            return;
        }
        if (strcmp(tok, "PREV") == 0) {
            sofle_dongle_screen_prev_theme();
            vibe_reply(from_ble, "OK|THEME|PREV\n");
            return;
        }
        if (strcmp(tok, "AUTO") == 0) {
            sofle_dongle_screen_set_theme(-1, true);
            vibe_reply(from_ble, "OK|THEME|AUTO\n");
            return;
        }
        if (strcmp(tok, "RAND") == 0) {
            sofle_dongle_screen_set_theme_mode(true, true);
            vibe_reply(from_ble, "OK|THEME|RAND\n");
            return;
        }
        if (strcmp(tok, "SEQ") == 0) {
            sofle_dongle_screen_set_theme_mode(true, false);
            vibe_reply(from_ble, "OK|THEME|SEQ\n");
            return;
        }
        if (strcmp(tok, "LOCK") == 0) {
            sofle_dongle_screen_set_theme_mode(false, false);
            vibe_reply(from_ble, "OK|THEME|LOCK\n");
            return;
        }
        if (strcmp(tok, "CYCLE") == 0) {
            sofle_dongle_screen_cycle_theme_mode();
            vibe_reply(from_ble, "OK|THEME|CYCLE\n");
            return;
        }
        int tid = -1;
        if (isdigit((unsigned char)tok[0])) {
            tid = CLAMP(atoi(tok), 0, SOFLE_ART_THEME_COUNT - 1);
        } else if (strcmp(tok, "MAC84") == 0 || strcmp(tok, "MAC") == 0) {
            tid = SOFLE_ART_MAC84;
        } else if (strcmp(tok, "HELLO") == 0 || strcmp(tok, "HELLO84") == 0) {
            tid = SOFLE_ART_HELLO84;
        } else if (strcmp(tok, "TOAST") == 0 || strcmp(tok, "TOASTERS") == 0) {
            tid = SOFLE_ART_TOASTERS;
        } else if (strcmp(tok, "BONGO") == 0) {
            tid = SOFLE_ART_BONGO;
        } else if (strcmp(tok, "LUNA") == 0) {
            tid = SOFLE_ART_LUNA;
        } else if (strcmp(tok, "WALK") == 0) {
            tid = SOFLE_ART_WALK;
        } else if (strcmp(tok, "EYES") == 0) {
            tid = SOFLE_ART_EYES;
        } else if (strcmp(tok, "EQ") == 0 || strcmp(tok, "RAINBOW") == 0) {
            tid = SOFLE_ART_EQ;
        } else if (strcmp(tok, "MTRX") == 0 || strcmp(tok, "MATRIX") == 0) {
            tid = SOFLE_ART_MATRIX;
        } else if (strcmp(tok, "SYNTH") == 0 || strcmp(tok, "OUTRUN") == 0) {
            tid = SOFLE_ART_SYNTH;
        } else if (strcmp(tok, "RADAR") == 0 || strcmp(tok, "RADR") == 0) {
            tid = SOFLE_ART_RADAR;
        } else if (strcmp(tok, "FISH") == 0 || strcmp(tok, "AQUA") == 0 ||
                   strcmp(tok, "AQUARIUM") == 0) {
            tid = SOFLE_ART_AQUARIUM;
        } else if (strcmp(tok, "DUEL") == 0) {
            tid = SOFLE_ART_DUEL;
        } else if (strcmp(tok, "STORM") == 0 || strcmp(tok, "STRM") == 0) {
            tid = SOFLE_ART_STORM;
        } else if (strcmp(tok, "HELIX") == 0 || strcmp(tok, "DNA") == 0) {
            tid = SOFLE_ART_HELIX;
        } else if (strcmp(tok, "CUBE") == 0 || strcmp(tok, "POLY") == 0) {
            tid = SOFLE_ART_CUBE;
        } else if (strcmp(tok, "GLOBE") == 0 || strcmp(tok, "SATURN") == 0) {
            tid = SOFLE_ART_GLOBE;
        } else if (strcmp(tok, "TOPO") == 0 || strcmp(tok, "MESH") == 0 ||
                   strcmp(tok, "TERRAIN") == 0) {
            tid = SOFLE_ART_TERRAIN;
        } else if (strcmp(tok, "TRENCH") == 0 || strcmp(tok, "TRNCH") == 0) {
            tid = SOFLE_ART_TRENCH;
        } else if (strcmp(tok, "DONUT") == 0 || strcmp(tok, "TORUS") == 0) {
            tid = SOFLE_ART_DONUT;
        } else if (strcmp(tok, "WARP") == 0 || strcmp(tok, "NCC") == 0) {
            tid = SOFLE_ART_WARP;
        } else if (strcmp(tok, "UNICORN") == 0 || strcmp(tok, "GUNDAM") == 0 ||
                   strcmp(tok, "RX0") == 0 || strcmp(tok, "NTD") == 0 ||
                   strcmp(tok, "BANSHEE") == 0 || strcmp(tok, "PHENEX") == 0 ||
                   strcmp(tok, "DIVINE") == 0) {
            tid = SOFLE_ART_UNICORN;
        }
        if (tid >= 0) {
            sofle_dongle_screen_set_theme((int8_t)tid, false);
            sofle_oled_set_page(SOFLE_DONGLE_PAGE_PET);
            char resp[36];
            snprintf(resp, sizeof(resp), "OK|THEME|%s\n", sofle_art_theme_name((uint8_t)tid));
            vibe_reply(from_ble, resp);
            return;
        }
        vibe_reply(from_ble, "ERR|THEME\n");
        return;
    }

    /* 6. W25Q128 External Flash Inspection & Serial Burner Commands */
    if (strcmp(cmd, "FINFO") == 0) {
        struct sofle_ext_font_info fi = {0};
#if IS_ENABLED(CONFIG_SOFLE_DONGLE_EXT_FONT)
        sofle_ext_font_get_info(&fi);
#endif
        char resp[96];
        snprintf(resp, sizeof(resp), "FINFO|READY=%u|SIZE=%u|FONT_OK=%u|GLYPHS=%u|VER=%u\n",
                 fi.flash_ready ? 1U : 0U, (unsigned)fi.flash_size_bytes,
                 fi.font_valid ? 1U : 0U, (unsigned)fi.glyph_count, (unsigned)fi.version);
        vibe_reply(from_ble, resp);
        return;
    }

    if (strcmp(cmd, "FBEGIN") == 0) {
#if IS_ENABLED(CONFIG_SOFLE_DONGLE_EXT_FONT)
        sofle_ext_font_set_busy(true);
#endif
        sofle_oled_notify_toast("EXT FLASH", "BURNING...");
        vibe_reply(from_ble, "OK|FBEGIN\n");
        return;
    }

    if (strcmp(cmd, "FEND") == 0 || strcmp(cmd, "FRELOAD") == 0) {
        bool ok = false;
        struct sofle_ext_font_info fi = {0};
#if IS_ENABLED(CONFIG_SOFLE_DONGLE_EXT_FONT)
        sofle_ext_font_set_busy(false);
        ok = sofle_ext_font_reload();
        sofle_ext_font_get_info(&fi);
#endif
        char t2[24];
        if (ok) {
            snprintf(t2, sizeof(t2), "%u GLYPHS", (unsigned)fi.glyph_count);
            sofle_oled_notify_toast("CJK FONT OK", t2);
        } else {
            sofle_oled_notify_toast("CJK FONT", "EMPTY/ASCII");
        }
        char resp[64];
        snprintf(resp, sizeof(resp), "OK|FRELOAD|FONT_OK=%u|GLYPHS=%u\n",
                 ok ? 1U : 0U, (unsigned)fi.glyph_count);
        vibe_reply(from_ble, resp);
        return;
    }

#if HAS_EXT_FLASH
    if (strcmp(cmd, "FERASE") == 0 && nf >= 3) {
        if (!device_is_ready(ext_flash_dev)) {
            vibe_reply(from_ble, "ERR|NOFLASH\n");
            return;
        }
        uint32_t off = 0U, len = 0U;
        if (!parse_hex_u32(f[1], &off) || !parse_hex_u32(f[2], &len) ||
            len == 0U || (off % VIBE_FLASH_SECTOR_SIZE) != 0U ||
            (len % VIBE_FLASH_SECTOR_SIZE) != 0U ||
            off >= VIBE_FLASH_TOTAL_SIZE || len > (VIBE_FLASH_TOTAL_SIZE - off)) {
            vibe_reply(from_ble, "ERR|RANGE\n");
            return;
        }
        int rc = flash_erase(ext_flash_dev, off, len);
        if (rc != 0) {
            vibe_reply(from_ble, "ERR|ERASE\n");
            return;
        }
        char resp[36];
        snprintf(resp, sizeof(resp), "OK|FERASE|%06X\n", (unsigned)off);
        vibe_reply(from_ble, resp);
        return;
    }

    if (strcmp(cmd, "FWRITE") == 0 && nf >= 4) {
        if (!device_is_ready(ext_flash_dev)) {
            vibe_reply(from_ble, "ERR|NOFLASH\n");
            return;
        }
        uint32_t off = 0U, want_crc = 0U;
        if (!parse_hex_u32(f[1], &off) || !parse_hex_u32(f[2], &want_crc)) {
            vibe_reply(from_ble, "ERR|ARGS\n");
            return;
        }
        static uint8_t dec_buf[VIBE_FLASH_MAX_CHUNK];
        size_t dec_len = 0U;
        int rc = base64_decode(dec_buf, sizeof(dec_buf), &dec_len,
                               (const uint8_t *)f[3], strlen(f[3]));
        if (rc != 0 || dec_len == 0U || dec_len > VIBE_FLASH_MAX_CHUNK ||
            off >= VIBE_FLASH_TOTAL_SIZE || dec_len > (VIBE_FLASH_TOTAL_SIZE - off)) {
            vibe_reply(from_ble, "ERR|B64\n");
            return;
        }
        uint32_t got_crc = crc32_ieee(dec_buf, dec_len);
        if (got_crc != want_crc) {
            vibe_reply(from_ble, "ERR|CRC\n");
            return;
        }
        rc = flash_write(ext_flash_dev, off, dec_buf, dec_len);
        if (rc != 0) {
            vibe_reply(from_ble, "ERR|WRITE\n");
            return;
        }
        char resp[36];
        snprintf(resp, sizeof(resp), "OK|FWRITE|%06X\n", (unsigned)off);
        vibe_reply(from_ble, resp);
        return;
    }

    if (strcmp(cmd, "FREAD") == 0 && nf >= 3) {
        if (!device_is_ready(ext_flash_dev)) {
            vibe_reply(from_ble, "ERR|NOFLASH\n");
            return;
        }
        uint32_t off = 0U;
        int req_len = atoi(f[2]);
        if (!parse_hex_u32(f[1], &off) || req_len <= 0 || req_len > 64 ||
            off >= VIBE_FLASH_TOTAL_SIZE || (uint32_t)req_len > (VIBE_FLASH_TOTAL_SIZE - off)) {
            vibe_reply(from_ble, "ERR|RANGE\n");
            return;
        }
        uint8_t rbuf[64];
        if (flash_read(ext_flash_dev, off, rbuf, (size_t)req_len) != 0) {
            vibe_reply(from_ble, "ERR|READ\n");
            return;
        }
        char resp[160];
        int pos = snprintf(resp, sizeof(resp), "OK|FREAD|%06X|", (unsigned)off);
        for (int i = 0; i < req_len && (pos + 3) < (int)sizeof(resp); i++) {
            pos += snprintf(resp + pos, sizeof(resp) - (size_t)pos, "%02X", rbuf[i]);
        }
        if ((pos + 2) <= (int)sizeof(resp)) {
            resp[pos++] = '\n';
            resp[pos] = '\0';
        }
        vibe_reply(from_ble, resp);
        return;
    }
#endif

    vibe_reply(from_ble, "ERR|UNKNOWN\n");
}

static void drain_ring_lines(struct ring_buf *rb, char *line_buf, size_t *line_len, bool from_ble) {
    uint8_t ch;
    while (ring_buf_get(rb, &ch, 1U) == 1U) {
        if (ch == '\r') {
            continue;
        }
        if (ch == '\n') {
            line_buf[*line_len] = '\0';
            if (*line_len > 0U) {
                handle_vibe_command(line_buf, from_ble);
            }
            *line_len = 0U;
        } else if (*line_len + 1U < VIBE_LINE_MAX) {
            line_buf[(*line_len)++] = (char)ch;
        } else {
            /* Overflow safety: discard oversized corrupted line until next '\n' */
            *line_len = 0U;
        }
    }
}

static void vibe_rx_work_fn(struct k_work *work) {
    ARG_UNUSED(work);
    drain_ring_lines(&vibe_usb_rx_rb, usb_line_buf, &usb_line_len, false);
    drain_ring_lines(&vibe_ble_rx_rb, ble_line_buf, &ble_line_len, true);
}

/* ============================================================================
 * Public Reverse-Event API (Dongle -> Host over USB + BLE)
 * ============================================================================ */

void sofle_vibe_link_emit_key(const char *action) {
    if (!action || !action[0]) {
        return;
    }
    char line[48];
    snprintf(line, sizeof(line), "EVT|KEY|%s\n", action);
    vibe_usb_tx_str(line);
    vibe_ble_tx_str(line);
}

void sofle_vibe_link_emit_state(enum sofle_vibe_state state) {
    char line[36];
    snprintf(line, sizeof(line), "EVT|STATE|%s\n", state_to_token(state));
    vibe_usb_tx_str(line);
    vibe_ble_tx_str(line);
}

bool sofle_vibe_link_is_connected(bool *usb_active, bool *ble_active) {
    int64_t now = k_uptime_get();
    k_mutex_lock(&vibe_link_lock, K_FOREVER);
    bool u = (last_usb_rx_ms > 0) && ((now - last_usb_rx_ms) < VIBE_LINK_TIMEOUT_MS);
    bool b = ble_notify_enabled ||
             ((last_ble_rx_ms > 0) && ((now - last_ble_rx_ms) < VIBE_LINK_TIMEOUT_MS));
    k_mutex_unlock(&vibe_link_lock);
    if (usb_active) {
        *usb_active = u;
    }
    if (ble_active) {
        *ble_active = b;
    }
    return u || b;
}

static int vibe_link_init(void) {
#if HAS_VIBE_USB
    if (device_is_ready(vibe_uart_dev)) {
#if IS_ENABLED(CONFIG_UART_INTERRUPT_DRIVEN)
        int rc = uart_irq_callback_user_data_set(vibe_uart_dev, vibe_uart_isr, NULL);
        if (rc == 0) {
            uart_irq_rx_enable(vibe_uart_dev);
            usb_uart_ready = true;
            LOG_INF("Vibe USB CDC-ACM serial link ready (coexisting with ZMK Studio)");
        } else {
            LOG_ERR("Vibe USB CDC-ACM irq setup failed (%d)", rc);
        }
#endif
    } else {
        LOG_WRN("Vibe USB CDC-ACM device not ready");
    }
#endif
    return 0;
}

SYS_INIT(vibe_link_init, APPLICATION, CONFIG_APPLICATION_INIT_PRIORITY);
