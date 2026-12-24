import base64
import zlib

import pytest

from vibe_bridge.protocol import (
    VibePayload,
    VibeState,
    encode_ferase_frame,
    encode_fread_frame,
    encode_fwrite_frame,
    encode_ring_frame,
    encode_toast_frame,
    encode_vibe_frame,
    parse_dongle_event,
    parse_finfo,
    parse_pong,
    sanitize_field,
)


def test_sanitize_field_strips_delimiters_and_preserves_utf8_boundary():
    raw = "测试|换行\n文本\r" + "汉" * 30
    out = sanitize_field(raw, 20)
    assert "|" not in out
    assert "\n" not in out
    assert "\r" not in out
    assert len(out.encode("utf-8")) <= 20
    # Must remain valid UTF-8
    out.encode("utf-8").decode("utf-8")


def test_encode_vibe_frame_and_clamping():
    frame = encode_vibe_frame(
        VibePayload(
            state=VibeState.WAIT,
            agent="claude",
            run_count=2,
            wait_count=1,
            elapsed_sec=85,
            progress=120,
            title="等待审批|pytest",
            detail="run pytest -q\n",
        )
    )
    text = frame.decode("utf-8")
    assert text.startswith("V|WAIT|CLAUDE|2|1|85|100|等待审批/pytest|run pytest -q\n")


def test_flash_frames_alignment_and_crc():
    er = encode_ferase_frame(0x001000, 0x010000)
    assert er == b"FERASE|1000|10000\n"
    with pytest.raises(ValueError):
        encode_ferase_frame(0x100, 4096)

    payload = b"\xDE\xAD\xBE\xEF" * 16
    wr = encode_fwrite_frame(0x200, payload).decode("ascii").strip()
    cmd, off_hex, crc_hex, b64 = wr.split("|")
    assert cmd == "FWRITE"
    assert int(off_hex, 16) == 0x200
    assert base64.b64decode(b64) == payload
    assert int(crc_hex, 16) == (zlib.crc32(payload) & 0xFFFFFFFF)

    rd = encode_fread_frame(0x0, 64)
    assert rd == b"FREAD|0|64\n"


def test_parsers():
    pong = parse_pong("PONG|FW=2.3|FLASH=OK|FONT=7520|MODE=USB")
    assert pong is not None
    assert pong.fw == "2.3"
    assert pong.flash_ok is True
    assert pong.font_glyphs == 7520
    assert pong.mode == "USB"

    fi = parse_finfo("FINFO|READY=1|SIZE=16777216|FONT_OK=1|GLYPHS=7520|VER=1")
    assert fi is not None
    assert fi.ready and fi.font_ok and fi.size == 16 * 1024 * 1024 and fi.glyphs == 7520

    assert parse_dongle_event("EVT|KEY|FOCUS_WAIT") == ("KEY", "FOCUS_WAIT")
    assert encode_ring_frame("mac84") == b"RING|MAC84\n"
    assert encode_toast_frame("编译", "完成") == "TOAST|编译|完成\n".encode("utf-8")
