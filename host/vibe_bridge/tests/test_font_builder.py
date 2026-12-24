import struct
import zlib

from vibe_bridge.font_builder import (
    SFNT_ENTRY_FMT,
    SFNT_ENTRY_SIZE,
    SFNT_HEADER_SIZE,
    SFNT_MAX_BOX,
    build_sfnt_binary,
    lookup_sfnt_glyph,
    parse_sfnt_header,
)


def test_build_and_verify_sfnt_binary_c_layout():
    blob, hdr = build_sfnt_binary(preset="minimal", pixel_size=16)

    assert len(blob) == hdr.total_size
    assert hdr.version == 1
    assert hdr.bpp == 4
    assert hdr.index_offset == SFNT_HEADER_SIZE
    assert hdr.bitmap_offset == SFNT_HEADER_SIZE + hdr.glyph_count * SFNT_ENTRY_SIZE
    assert hdr.max_box_w <= SFNT_MAX_BOX
    assert hdr.max_box_h <= SFNT_MAX_BOX
    assert hdr.header_crc32 == (zlib.crc32(blob[:28]) & 0xFFFFFFFF)

    # Re-parse independently
    hdr2 = parse_sfnt_header(blob)
    assert hdr2 == hdr

    # Verify index entries are strictly sorted ascending by Unicode codepoint
    prev_cp = 0
    for i in range(hdr.glyph_count):
        off = hdr.index_offset + i * SFNT_ENTRY_SIZE
        cp = struct.unpack(SFNT_ENTRY_FMT, blob[off : off + SFNT_ENTRY_SIZE])[0]
        assert cp > prev_cp
        prev_cp = cp

    # Verify key Chinese Vibe Coding glyphs render with non-empty 4-bit bitmaps
    for ch in "正在思考等待审批完成错误":
        g = lookup_sfnt_glyph(blob, ord(ch))
        assert g is not None, f"Missing glyph for {ch}"
        assert 1 <= g.box_w <= SFNT_MAX_BOX
        assert 1 <= g.box_h <= SFNT_MAX_BOX
        assert len(g.packed_4bit) == (g.box_w * g.box_h + 1) // 2
        assert any(b != 0 for b in g.packed_4bit), f"Blank bitmap for {ch}"
