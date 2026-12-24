/*
 * Copyright (c) 2026 Sofle RGB v2.1 Improved — Sofle-Dongle v1
 * SPDX-License-Identifier: MIT
 *
 * W25Q128JV 16 MB External SPI NOR Flash CJK Font Driver (SFNT v1) for LVGL 9:
 *   - Reads 16px 4-bit anti-aliased UTF-8 / CJK glyph bitmaps from ext_fonts partition
 *     (0x000000 .. 0x3FFFFF on 24 MHz SPI3 W25Q128JV).
 *   - 64-entry RAM LRU cache (~11.5 KB) + 128-entry coarse block index (512 B) keeps
 *     repeated screen redraws 100% cache-hit with minimal SPI3 bus sharing with ST7789V.
 *   - ASCII (< 0x80) & missing glyphs fall back automatically to built-in
 *     lv_font_montserrat_16 — zero tofu boxes and zero crash even when W25Q128 is
 *     blank, busy being flashed over USB, or not yet soldered!
 */

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include <zephyr/device.h>
#include <zephyr/drivers/flash.h>
#include <zephyr/init.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/byteorder.h>
#include <zephyr/sys/crc.h>

#include <lvgl.h>
#include <sofle_features.h>

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

#define HAS_EXT_FLASH DT_NODE_EXISTS(DT_NODELABEL(ext_flash))
#if HAS_EXT_FLASH
static const struct device *const ext_flash_dev = DEVICE_DT_GET(DT_NODELABEL(ext_flash));
#endif

#if DT_NODE_EXISTS(DT_NODELABEL(ext_fonts_partition))
#define EXT_FONTS_BASE DT_REG_ADDR(DT_NODELABEL(ext_fonts_partition))
#define EXT_FONTS_SIZE DT_REG_SIZE(DT_NODELABEL(ext_fonts_partition))
#else
#define EXT_FONTS_BASE 0x00000000U
#define EXT_FONTS_SIZE 0x00400000U
#endif

#define SFNT_MAGIC_0 'S'
#define SFNT_MAGIC_1 'F'
#define SFNT_MAGIC_2 'N'
#define SFNT_MAGIC_3 'T'
#define SFNT_VERSION 1U
#define SFNT_HEADER_SIZE 64U
#define SFNT_ENTRY_SIZE 16U
#define SFNT_MAX_BOX 18U
#define SFNT_MAX_BITMAP_BYTES (((SFNT_MAX_BOX * SFNT_MAX_BOX) + 1U) / 2U) /* 162 B */
#define SFNT_CACHE_SLOTS 64U
#define SFNT_COARSE_BUCKETS 128U

struct sfnt_header {
    uint8_t magic[4];
    uint16_t version;
    uint8_t bpp;
    uint8_t line_height;
    int8_t base_line;
    uint8_t max_box_w;
    uint8_t max_box_h;
    uint8_t reserved0;
    uint32_t glyph_count;
    uint32_t index_offset;
    uint32_t bitmap_offset;
    uint32_t total_size;
    uint32_t header_crc32;
    char font_name[32];
} __packed;

struct sfnt_index_entry {
    uint32_t codepoint;
    uint32_t bitmap_rel_offset;
    uint8_t box_w;
    uint8_t box_h;
    uint8_t adv_w;
    int8_t ofs_x;
    int8_t ofs_y;
    uint8_t reserved[3];
} __packed;

BUILD_ASSERT(sizeof(struct sfnt_header) == SFNT_HEADER_SIZE, "SFNT header must be 64 bytes");
BUILD_ASSERT(sizeof(struct sfnt_index_entry) == SFNT_ENTRY_SIZE, "SFNT entry must be 16 bytes");

struct sfnt_cache_slot {
    uint32_t codepoint;
    uint32_t lru_tick;
    uint8_t box_w;
    uint8_t box_h;
    uint8_t adv_w;
    int8_t ofs_x;
    int8_t ofs_y;
    bool valid;
    uint8_t bitmap[SFNT_MAX_BITMAP_BYTES];
};

static K_MUTEX_DEFINE(ext_font_lock);

static bool flash_ready;
static bool font_valid;
static bool flash_busy;
static struct sfnt_header cur_hdr;
static uint32_t coarse_cp[SFNT_COARSE_BUCKETS];
static uint32_t coarse_idx[SFNT_COARSE_BUCKETS];
static uint32_t coarse_count;
static struct sfnt_cache_slot glyph_cache[SFNT_CACHE_SLOTS];
static uint32_t cache_clock;

static lv_font_t ext_font_lv;

static void clear_cache_locked(void) {
    memset(glyph_cache, 0, sizeof(glyph_cache));
    cache_clock = 0;
}

static bool read_entry_locked(uint32_t idx, struct sfnt_index_entry *out) {
#if HAS_EXT_FLASH
    if (!flash_ready || idx >= cur_hdr.glyph_count) {
        return false;
    }
    uint32_t off = EXT_FONTS_BASE + cur_hdr.index_offset + idx * SFNT_ENTRY_SIZE;
    if (flash_read(ext_flash_dev, off, out, sizeof(*out)) != 0) {
        return false;
    }
    out->codepoint = sys_le32_to_cpu(out->codepoint);
    out->bitmap_rel_offset = sys_le32_to_cpu(out->bitmap_rel_offset);
    return true;
#else
    ARG_UNUSED(idx);
    ARG_UNUSED(out);
    return false;
#endif
}

static bool lookup_index_locked(uint32_t cp, struct sfnt_index_entry *out) {
    if (!font_valid || flash_busy || cur_hdr.glyph_count == 0U) {
        return false;
    }

    uint32_t lo = 0U;
    uint32_t hi = cur_hdr.glyph_count - 1U;

    /* Narrow binary search bounds via RAM coarse bucket table (0 SPI reads) */
    if (coarse_count > 1U) {
        uint32_t blo = 0U;
        uint32_t bhi = coarse_count - 1U;
        while (blo < bhi) {
            uint32_t bmid = blo + ((bhi - blo + 1U) / 2U);
            if (coarse_cp[bmid] <= cp) {
                blo = bmid;
            } else {
                bhi = bmid - 1U;
            }
        }
        lo = coarse_idx[blo];
        if ((blo + 1U) < coarse_count) {
            hi = coarse_idx[blo + 1U];
        }
    }

    while (lo <= hi) {
        uint32_t mid = lo + ((hi - lo) / 2U);
        struct sfnt_index_entry ent;
        if (!read_entry_locked(mid, &ent)) {
            return false;
        }
        if (ent.codepoint == cp) {
            *out = ent;
            return true;
        }
        if (ent.codepoint < cp) {
            if (mid == UINT32_MAX) {
                break;
            }
            lo = mid + 1U;
        } else {
            if (mid == 0U) {
                break;
            }
            hi = mid - 1U;
        }
    }
    return false;
}

static struct sfnt_cache_slot *find_or_load_glyph_locked(uint32_t cp) {
    /* 1. Fast RAM LRU cache hit */
    for (uint32_t i = 0U; i < SFNT_CACHE_SLOTS; i++) {
        if (glyph_cache[i].valid && glyph_cache[i].codepoint == cp) {
            glyph_cache[i].lru_tick = ++cache_clock;
            return &glyph_cache[i];
        }
    }

#if HAS_EXT_FLASH
    if (!font_valid || flash_busy || !flash_ready) {
        return NULL;
    }

    struct sfnt_index_entry ent;
    if (!lookup_index_locked(cp, &ent)) {
        return NULL;
    }
    if (ent.box_w > SFNT_MAX_BOX || ent.box_h > SFNT_MAX_BOX) {
        return NULL;
    }

    uint32_t nbytes = (((uint32_t)ent.box_w * (uint32_t)ent.box_h) + 1U) / 2U;
    if (nbytes > SFNT_MAX_BITMAP_BYTES) {
        return NULL;
    }

    /* Pick empty or least-recently-used slot */
    uint32_t victim = 0U;
    uint32_t oldest = UINT32_MAX;
    for (uint32_t i = 0U; i < SFNT_CACHE_SLOTS; i++) {
        if (!glyph_cache[i].valid) {
            victim = i;
            break;
        }
        if (glyph_cache[i].lru_tick < oldest) {
            oldest = glyph_cache[i].lru_tick;
            victim = i;
        }
    }

    struct sfnt_cache_slot *slot = &glyph_cache[victim];
    if (nbytes > 0U) {
        uint32_t bmp_off = EXT_FONTS_BASE + cur_hdr.bitmap_offset + ent.bitmap_rel_offset;
        if ((bmp_off + nbytes) > (EXT_FONTS_BASE + EXT_FONTS_SIZE)) {
            return NULL;
        }
        if (flash_read(ext_flash_dev, bmp_off, slot->bitmap, nbytes) != 0) {
            return NULL;
        }
    }

    slot->codepoint = cp;
    slot->lru_tick = ++cache_clock;
    slot->box_w = ent.box_w;
    slot->box_h = ent.box_h;
    slot->adv_w = ent.adv_w;
    slot->ofs_x = ent.ofs_x;
    slot->ofs_y = ent.ofs_y;
    slot->valid = true;
    return slot;
#else
    return NULL;
#endif
}

static bool ext_font_get_glyph_dsc(const lv_font_t *font, lv_font_glyph_dsc_t *dsc_out,
                                   uint32_t unicode_letter, uint32_t unicode_letter_next) {
    ARG_UNUSED(font);
    ARG_UNUSED(unicode_letter_next);

    /* Let built-in Montserrat 16 render crisp ASCII with zero SPI overhead */
    if (unicode_letter < 0x80U) {
        return false;
    }

    k_mutex_lock(&ext_font_lock, K_FOREVER);
    struct sfnt_cache_slot *slot = find_or_load_glyph_locked(unicode_letter);
    if (!slot) {
        k_mutex_unlock(&ext_font_lock);
        return false;
    }

    dsc_out->adv_w = slot->adv_w;
    dsc_out->box_w = slot->box_w;
    dsc_out->box_h = slot->box_h;
    dsc_out->ofs_x = slot->ofs_x;
    dsc_out->ofs_y = slot->ofs_y;
    dsc_out->format = LV_FONT_GLYPH_FORMAT_A4;
    dsc_out->is_placeholder = false;
    dsc_out->gid.index = unicode_letter;
    k_mutex_unlock(&ext_font_lock);
    return true;
}

static const void *ext_font_get_glyph_bitmap(lv_font_glyph_dsc_t *g_dsc, lv_draw_buf_t *draw_buf) {
    if (!g_dsc || !draw_buf || !draw_buf->data) {
        return NULL;
    }

    uint32_t cp = g_dsc->gid.index;
    k_mutex_lock(&ext_font_lock, K_FOREVER);
    struct sfnt_cache_slot *slot = find_or_load_glyph_locked(cp);
    if (!slot || slot->box_w == 0U || slot->box_h == 0U) {
        k_mutex_unlock(&ext_font_lock);
        return NULL;
    }

    if (g_dsc->req_raw_bitmap) {
        const void *raw = slot->bitmap;
        k_mutex_unlock(&ext_font_lock);
        return raw;
    }

    uint32_t stride = lv_draw_buf_width_to_stride(slot->box_w, LV_COLOR_FORMAT_A8);
    if ((stride * slot->box_h) > draw_buf->data_size) {
        k_mutex_unlock(&ext_font_lock);
        return NULL;
    }

    uint8_t *out = draw_buf->data;
    const uint8_t *src = slot->bitmap;
    uint32_t px = 0U;
    for (uint32_t y = 0U; y < slot->box_h; y++) {
        uint8_t *row = out + (y * stride);
        for (uint32_t x = 0U; x < slot->box_w; x++, px++) {
            uint8_t b = src[px >> 1];
            uint8_t nib = ((px & 1U) == 0U) ? (b >> 4) : (b & 0x0FU);
            row[x] = (uint8_t)(nib * 17U); /* Exact 4-bit -> 8-bit linear alpha */
        }
    }

    k_mutex_unlock(&ext_font_lock);
    return draw_buf;
}

static lv_font_t ext_font_lv = {
    .get_glyph_dsc = ext_font_get_glyph_dsc,
    .get_glyph_bitmap = ext_font_get_glyph_bitmap,
    .release_glyph = NULL,
    .line_height = 19,
    .base_line = 3,
    .subpx = LV_FONT_SUBPX_NONE,
    .kerning = LV_FONT_KERNING_NONE,
    .underline_position = -2,
    .underline_thickness = 1,
    .dsc = NULL,
    .fallback = &lv_font_montserrat_16,
    .user_data = NULL,
};

bool sofle_ext_font_reload(void) {
    k_mutex_lock(&ext_font_lock, K_FOREVER);
    clear_cache_locked();
    font_valid = false;
    coarse_count = 0U;
    memset(&cur_hdr, 0, sizeof(cur_hdr));

#if HAS_EXT_FLASH
    flash_ready = device_is_ready(ext_flash_dev);
    if (!flash_ready) {
        LOG_WRN("W25Q128 ext_flash not ready; CJK font falling back to Montserrat");
        k_mutex_unlock(&ext_font_lock);
        return false;
    }

    struct sfnt_header raw;
    if (flash_read(ext_flash_dev, EXT_FONTS_BASE, &raw, sizeof(raw)) != 0) {
        LOG_WRN("Failed reading SFNT header from W25Q128");
        k_mutex_unlock(&ext_font_lock);
        return false;
    }

    uint32_t calc_crc = crc32_ieee((const uint8_t *)&raw, 28U);
    uint32_t stored_crc = sys_le32_to_cpu(raw.header_crc32);
    uint16_t ver = sys_le16_to_cpu(raw.version);
    uint32_t count = sys_le32_to_cpu(raw.glyph_count);
    uint32_t idx_off = sys_le32_to_cpu(raw.index_offset);
    uint32_t bmp_off = sys_le32_to_cpu(raw.bitmap_offset);
    uint32_t total = sys_le32_to_cpu(raw.total_size);

    if (raw.magic[0] != SFNT_MAGIC_0 || raw.magic[1] != SFNT_MAGIC_1 ||
        raw.magic[2] != SFNT_MAGIC_2 || raw.magic[3] != SFNT_MAGIC_3 ||
        ver != SFNT_VERSION || raw.bpp != 4U || calc_crc != stored_crc ||
        count == 0U || count > 65535U || idx_off < SFNT_HEADER_SIZE ||
        bmp_off < (idx_off + count * SFNT_ENTRY_SIZE) || total > EXT_FONTS_SIZE ||
        raw.max_box_w > SFNT_MAX_BOX || raw.max_box_h > SFNT_MAX_BOX ||
        raw.line_height < 10U || raw.line_height > 28U) {
        LOG_INF("W25Q128 ext_fonts blank or invalid header; using built-in ASCII font");
        k_mutex_unlock(&ext_font_lock);
        return false;
    }

    cur_hdr = raw;
    cur_hdr.version = ver;
    cur_hdr.glyph_count = count;
    cur_hdr.index_offset = idx_off;
    cur_hdr.bitmap_offset = bmp_off;
    cur_hdr.total_size = total;
    cur_hdr.header_crc32 = stored_crc;

    ext_font_lv.line_height = MAX((int32_t)cur_hdr.line_height, lv_font_montserrat_16.line_height);
    ext_font_lv.base_line = cur_hdr.base_line;

    /* Build coarse bucket index in RAM to accelerate SPI binary search */
    uint32_t buckets = MIN(count, SFNT_COARSE_BUCKETS);
    for (uint32_t b = 0U; b < buckets; b++) {
        uint32_t gidx = (b == (buckets - 1U)) ? (count - 1U) : ((b * count) / buckets);
        struct sfnt_index_entry ent;
        if (!read_entry_locked(gidx, &ent)) {
            coarse_count = 0U;
            break;
        }
        coarse_idx[b] = gidx;
        coarse_cp[b] = ent.codepoint;
        coarse_count = b + 1U;
    }

    font_valid = true;
    LOG_INF("Loaded W25Q128 SFNT font '%s' (%u glyphs, %u px)",
            cur_hdr.font_name, (unsigned)cur_hdr.glyph_count, (unsigned)cur_hdr.line_height);
#endif

    bool ok = font_valid;
    k_mutex_unlock(&ext_font_lock);
    return ok;
}

void sofle_ext_font_set_busy(bool busy) {
    k_mutex_lock(&ext_font_lock, K_FOREVER);
    flash_busy = busy;
    if (busy) {
        clear_cache_locked();
    }
    k_mutex_unlock(&ext_font_lock);
}

void sofle_ext_font_get_info(struct sofle_ext_font_info *out) {
    if (!out) {
        return;
    }
    k_mutex_lock(&ext_font_lock, K_FOREVER);
    out->flash_ready = flash_ready;
    out->font_valid = font_valid;
    out->flash_busy = flash_busy;
    out->flash_size_bytes = 16U * 1024U * 1024U;
    out->glyph_count = font_valid ? cur_hdr.glyph_count : 0U;
    out->version = font_valid ? cur_hdr.version : 0U;
    out->line_height = font_valid ? cur_hdr.line_height : 0U;
    out->bpp = font_valid ? cur_hdr.bpp : 0U;
    k_mutex_unlock(&ext_font_lock);
}

const lv_font_t *sofle_ext_font_16(void) {
    return &ext_font_lv;
}

static int ext_font_init(void) {
    (void)sofle_ext_font_reload();
    return 0;
}

/* Init after SPI NOR (priority 90) so W25Q128 is already probed */
SYS_INIT(ext_font_init, APPLICATION, 92);
