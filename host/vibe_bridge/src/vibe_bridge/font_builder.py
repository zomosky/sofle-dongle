"""SFNT v1 16px 4-bit anti-aliased CJK bitmap font builder for W25Q128JV (ext_fonts).

Binary format matches firmware/module/src/sofle_ext_font.c bit-for-bit:
  - Header (64 bytes, little-endian):
      0..3   magic = b"SFNT"
      4..5   version = 1 (uint16)
      6      bpp = 4 (uint8)
      7      line_height (uint8, e.g. 18)
      8      base_line (int8, pixels below baseline, e.g. 3)
      9      max_box_w (uint8, <= 18)
      10     max_box_h (uint8, <= 18)
      11     reserved0 = 0
      12..15 glyph_count (uint32, sorted ascending by codepoint)
      16..19 index_offset (uint32 = 64)
      20..23 bitmap_offset (uint32 = 64 + glyph_count * 16)
      24..27 total_size (uint32)
      28..31 header_crc32 (uint32, IEEE CRC32 of bytes 0..27)
      32..63 font_name[32] (NUL-padded ASCII)
  - Index entries (16 bytes each, sorted ascending by codepoint):
      0..3   codepoint (uint32)
      4..7   bitmap_rel_offset (uint32, relative to bitmap_offset)
      8      box_w (uint8, <= 18)
      9      box_h (uint8, <= 18)
      10     adv_w (uint8)
      11     ofs_x (int8)
      12     ofs_y (int8, bottom of glyph relative to baseline, LVGL convention)
      13..15 reserved[3] = 0
  - Bitmaps: packed 4-bit nibbles (high nibble first), ((box_w * box_h + 1) // 2) bytes/glyph.
"""

from __future__ import annotations

import struct
import zlib
from dataclasses import dataclass
from pathlib import Path
from typing import Iterable

from PIL import Image, ImageDraw, ImageFont

SFNT_MAGIC = b"SFNT"
SFNT_VERSION = 1
SFNT_HEADER_FMT = "<4sHBBbBBBIIII I32s".replace(" ", "")
SFNT_ENTRY_FMT = "<IIBBBbb3s"
SFNT_HEADER_SIZE = struct.calcsize(SFNT_HEADER_FMT)
SFNT_ENTRY_SIZE = struct.calcsize(SFNT_ENTRY_FMT)
SFNT_MAX_BOX = 18
EXT_FONTS_PARTITION_SIZE = 4 * 1024 * 1024

assert SFNT_HEADER_SIZE == 64
assert SFNT_ENTRY_SIZE == 16

DEFAULT_MACOS_FONTS = (
    "/System/Library/Fonts/STHeiti Medium.ttc",
    "/System/Library/Fonts/Hiragino Sans GB.ttc",
    "/System/Library/Fonts/STHeiti Light.ttc",
    "/System/Library/Fonts/Supplemental/Arial Unicode.ttf",
)


@dataclass(frozen=True)
class SfntParsedHeader:
    version: int
    bpp: int
    line_height: int
    base_line: int
    max_box_w: int
    max_box_h: int
    glyph_count: int
    index_offset: int
    bitmap_offset: int
    total_size: int
    header_crc32: int
    font_name: str


@dataclass(frozen=True)
class SfntGlyph:
    codepoint: int
    box_w: int
    box_h: int
    adv_w: int
    ofs_x: int
    ofs_y: int
    packed_4bit: bytes


def find_default_cjk_font() -> Path:
    for candidate in DEFAULT_MACOS_FONTS:
        p = Path(candidate)
        if p.is_file():
            return p
    raise FileNotFoundError(
        "No macOS CJK font found in /System/Library/Fonts; pass --font /path/to/font.ttf"
    )


def collect_charset(preset: str = "gb2312", extra_text: str = "") -> list[int]:
    """Build sorted Unicode codepoint list (>= 0x80; ASCII uses built-in Montserrat)."""
    cps: set[int] = set()

    # Common typography & CJK punctuation / fullwidth symbols
    for start, end in (
        (0x00A0, 0x00FF),  # Latin-1 symbols (°, ±, ×, ÷)
        (0x2010, 0x203B),  # Dashes, quotes, ellipsis, bullet
        (0x2190, 0x2199),  # Arrows
        (0x25A0, 0x25CF),  # Basic geometric shapes
        (0x2713, 0x2718),  # Checkmarks & crosses
        (0x3000, 0x303F),  # CJK Symbols and Punctuation
        (0xFF01, 0xFF5E),  # Fullwidth ASCII punctuation/digits
    ):
        cps.update(range(start, end + 1))

    if preset == "minimal":
        # Compact dev/UI set for fast test builds
        sample = (
            "正在思考等待审批确认完成错误警告运行测试编译构建部署提交推送"
            "任务代码文件修改成功失败暂停语音听写模式切换窗口聚焦充电电量"
            "连接蓝牙有线休眠取消中断恢复请检查输出日志提示状态中文字库"
            "双模无线极速智能助手键盘接收器麦金塔彩虹灯环关闭开启"
        )
        cps.update(ord(c) for c in sample if ord(c) >= 0x80)
    elif preset == "gb2312":
        # All GB2312 Level-1 & Level-2 Chinese characters (6,763 hanzi + symbols)
        for lead in range(0xA1, 0xF8):
            for trail in range(0xA1, 0xFF):
                try:
                    ch = bytes((lead, trail)).decode("gb2312")
                    if len(ch) == 1 and ord(ch) >= 0x80:
                        cps.add(ord(ch))
                except UnicodeDecodeError:
                    continue
    elif preset == "full":
        # Full BMP CJK Unified Ideographs (20,992 characters)
        cps.update(range(0x4E00, 0x9FFF + 1))
    else:
        raise ValueError(f"Unknown charset preset: {preset} (use minimal, gb2312, or full)")

    for ch in extra_text:
        if ord(ch) >= 0x80:
            cps.add(ord(ch))

    return sorted(cps)


def _pack_4bit(alpha_bytes: bytes) -> bytes:
    """Pack 8-bit alpha values (0..255) into 4-bit nibbles, high nibble first."""
    out = bytearray((len(alpha_bytes) + 1) // 2)
    for idx, val in enumerate(alpha_bytes):
        nib = (val + 8) // 17  # Nearest 4-bit level (0..15)
        if nib > 15:
            nib = 15
        if (idx & 1) == 0:
            out[idx >> 1] = nib << 4
        else:
            out[idx >> 1] |= nib
    return bytes(out)


def render_glyph(font: ImageFont.FreeTypeFont, cp: int, ascent: int, line_height: int) -> SfntGlyph | None:
    """Rasterize a single Unicode codepoint into a <=18x18 4-bit glyph matching LVGL metrics."""
    ch = chr(cp)
    canvas_w, canvas_h = 32, 32
    ox, oy = 6, 6  # Pen origin offset on scratch canvas

    img = Image.new("L", (canvas_w, canvas_h), 0)
    draw = ImageDraw.Draw(img)
    draw.text((ox, oy), ch, font=font, fill=255)

    adv_f = font.getlength(ch)
    adv_w = max(4, min(20, int(round(adv_f))))

    bbox = img.getbbox()
    if bbox is None:
        # Whitespace character (e.g., U+3000 ideographic space)
        return SfntGlyph(cp, 0, 0, adv_w, 0, 0, b"")

    x0, y0, x1, y1 = bbox
    w, h = x1 - x0, y1 - y0
    crop = img.crop((x0, y0, x1, y1))

    # Clamp oversized glyphs gently to <= SFNT_MAX_BOX (18x18)
    if w > SFNT_MAX_BOX or h > SFNT_MAX_BOX:
        scale = min(SFNT_MAX_BOX / w, SFNT_MAX_BOX / h)
        nw = max(1, min(SFNT_MAX_BOX, int(round(w * scale))))
        nh = max(1, min(SFNT_MAX_BOX, int(round(h * scale))))
        crop = crop.resize((nw, nh), Image.Resampling.LANCZOS)
        w, h = nw, nh

    # LVGL convention:
    #   baseline is at `oy + ascent` on our scratch canvas
    #   ofs_x = left of box relative to pen x (`ox`)
    #   ofs_y = bottom of box relative to baseline (positive = above baseline, negative = below)
    ofs_x = max(-8, min(16, x0 - ox))
    baseline_y = oy + ascent
    ofs_y = max(-8, min(20, baseline_y - (y0 + h)))

    packed = _pack_4bit(crop.tobytes())
    return SfntGlyph(cp, w, h, adv_w, ofs_x, ofs_y, packed)


def build_sfnt_binary(
    font_path: Path | str | None = None,
    *,
    pixel_size: int = 16,
    preset: str = "gb2312",
    extra_text: str = "",
    codepoints: Iterable[int] | None = None,
    label: str | None = None,
) -> tuple[bytes, SfntParsedHeader]:
    """Compile a TrueType/TTC font into an SFNT v1 binary blob ready for W25Q128JV."""
    fpath = Path(font_path) if font_path else find_default_cjk_font()
    ft = ImageFont.truetype(str(fpath), size=pixel_size)
    ascent, descent = ft.getmetrics()
    base_line = max(1, min(6, int(round(descent * 0.85))))
    line_height = max(pixel_size + 2, min(22, ascent + base_line))

    cps = sorted(set(codepoints)) if codepoints is not None else collect_charset(preset, extra_text)
    glyphs: list[SfntGlyph] = []
    max_w = 0
    max_h = 0

    for cp in cps:
        if cp < 0x80:
            continue
        g = render_glyph(ft, cp, ascent, line_height)
        if g is None:
            continue
        glyphs.append(g)
        max_w = max(max_w, g.box_w)
        max_h = max(max_h, g.box_h)

    if not glyphs:
        raise ValueError("No glyphs rendered for SFNT binary")

    index_offset = SFNT_HEADER_SIZE
    bitmap_offset = index_offset + len(glyphs) * SFNT_ENTRY_SIZE

    index_buf = bytearray()
    bitmap_buf = bytearray()
    for g in glyphs:
        rel_off = len(bitmap_buf)
        index_buf.extend(
            struct.pack(
                SFNT_ENTRY_FMT,
                g.codepoint,
                rel_off,
                g.box_w,
                g.box_h,
                g.adv_w,
                g.ofs_x,
                g.ofs_y,
                b"\x00\x00\x00",
            )
        )
        bitmap_buf.extend(g.packed_4bit)

    total_size = bitmap_offset + len(bitmap_buf)
    if total_size > EXT_FONTS_PARTITION_SIZE:
        raise ValueError(
            f"SFNT binary ({total_size} bytes) exceeds 4 MB ext_fonts partition ({EXT_FONTS_PARTITION_SIZE})"
        )

    name_str = (label or f"{fpath.stem}-{pixel_size}px-{preset}")[:31]
    name_bytes = name_str.encode("ascii", errors="ignore").ljust(32, b"\x00")[:32]

    prefix = struct.pack(
        "<4sHBBbBBBIIII",
        SFNT_MAGIC,
        SFNT_VERSION,
        4,
        line_height,
        base_line,
        max_w,
        max_h,
        0,
        len(glyphs),
        index_offset,
        bitmap_offset,
        total_size,
    )
    assert len(prefix) == 28
    hdr_crc = zlib.crc32(prefix) & 0xFFFFFFFF
    header = prefix + struct.pack("<I32s", hdr_crc, name_bytes)
    assert len(header) == SFNT_HEADER_SIZE

    blob = bytes(header) + bytes(index_buf) + bytes(bitmap_buf)
    parsed = parse_sfnt_header(blob)
    return blob, parsed


def parse_sfnt_header(blob: bytes) -> SfntParsedHeader:
    """Validate and parse an SFNT v1 header identically to firmware sofle_ext_font.c."""
    if len(blob) < SFNT_HEADER_SIZE:
        raise ValueError("Blob too small for SFNT header")
    fields = struct.unpack(SFNT_HEADER_FMT, blob[:SFNT_HEADER_SIZE])
    (
        magic,
        ver,
        bpp,
        line_h,
        base_line,
        max_w,
        max_h,
        _res0,
        count,
        idx_off,
        bmp_off,
        total_size,
        stored_crc,
        raw_name,
    ) = fields
    calc_crc = zlib.crc32(blob[:28]) & 0xFFFFFFFF
    if magic != SFNT_MAGIC or ver != SFNT_VERSION or bpp != 4:
        raise ValueError(f"Invalid SFNT magic/version/bpp: {magic!r}, v{ver}, bpp={bpp}")
    if calc_crc != stored_crc:
        raise ValueError(f"SFNT header CRC mismatch: calc={calc_crc:#x} stored={stored_crc:#x}")
    if total_size != len(blob):
        raise ValueError(f"SFNT total_size mismatch: header={total_size} actual={len(blob)}")
    return SfntParsedHeader(
        version=ver,
        bpp=bpp,
        line_height=line_h,
        base_line=base_line,
        max_box_w=max_w,
        max_box_h=max_h,
        glyph_count=count,
        index_offset=idx_off,
        bitmap_offset=bmp_off,
        total_size=total_size,
        header_crc32=stored_crc,
        font_name=raw_name.split(b"\x00", 1)[0].decode("ascii", errors="ignore"),
    )


def lookup_sfnt_glyph(blob: bytes, codepoint: int) -> SfntGlyph | None:
    """Binary-search an SFNT binary blob exactly like firmware sofle_ext_font.c."""
    hdr = parse_sfnt_header(blob)
    lo, hi = 0, hdr.glyph_count - 1
    while lo <= hi:
        mid = (lo + hi) // 2
        off = hdr.index_offset + mid * SFNT_ENTRY_SIZE
        cp, rel_off, bw, bh, adv_w, ox, oy, _ = struct.unpack(
            SFNT_ENTRY_FMT, blob[off : off + SFNT_ENTRY_SIZE]
        )
        if cp == codepoint:
            nbytes = (bw * bh + 1) // 2
            bstart = hdr.bitmap_offset + rel_off
            return SfntGlyph(cp, bw, bh, adv_w, ox, oy, blob[bstart : bstart + nbytes])
        if cp < codepoint:
            lo = mid + 1
        else:
            hi = mid - 1
    return None
