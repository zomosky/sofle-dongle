"""CRC32-verified USB CDC-ACM serial flasher for Sofle-Dongle W25Q128JV (ext_fonts)."""

from __future__ import annotations

import math
from dataclasses import dataclass
from typing import Callable, Protocol

from .font_builder import EXT_FONTS_PARTITION_SIZE, parse_sfnt_header
from .protocol import (
    FLASH_PAGE_CHUNK,
    FLASH_SECTOR_SIZE,
    FlashInfo,
    encode_ferase_frame,
    encode_fread_frame,
    encode_fwrite_frame,
    parse_finfo,
)


class LineStream(Protocol):
    def write(self, data: bytes) -> int | None: ...
    def flush(self) -> None: ...
    def readline(self) -> bytes: ...


@dataclass(frozen=True)
class FlashResult:
    bytes_written: int
    sectors_erased: int
    verified_pages: int
    font_ok: bool
    glyph_count: int


def _send_and_expect(
    stream: LineStream,
    frame: bytes,
    expect_prefix: str,
    *,
    max_lines: int = 8,
) -> str:
    stream.write(frame)
    stream.flush()
    for _ in range(max_lines):
        raw = stream.readline()
        if not raw:
            break
        line = raw.decode("utf-8", errors="ignore").strip()
        if not line:
            continue
        # Ignore asynchronous button events interleaved during serial flashing
        if line.startswith("EVT|"):
            continue
        if line.startswith(expect_prefix):
            return line
        if line.startswith("ERR|"):
            raise RuntimeError(f"Dongle error for {frame[:16]!r}: {line}")
    raise TimeoutError(f"Timed out waiting for '{expect_prefix}' response")


def query_flash_info(stream: LineStream) -> FlashInfo:
    line = _send_and_expect(stream, b"FINFO\n", "FINFO|")
    info = parse_finfo(line)
    if info is None:
        raise RuntimeError(f"Malformed FINFO response: {line}")
    return info


def flash_sfnt_to_stream(
    stream: LineStream,
    blob: bytes,
    *,
    base_offset: int = 0x000000,
    max_retries: int = 4,
    verify_samples: int = 8,
    progress_cb: Callable[[str, int, int], None] | None = None,
) -> FlashResult:
    """Erase, program with per-page CRC32 retries, spot-verify, and reload SFNT font."""
    hdr = parse_sfnt_header(blob)
    if base_offset % FLASH_SECTOR_SIZE != 0:
        raise ValueError("base_offset must be 4 KB sector aligned")
    if base_offset + len(blob) > EXT_FONTS_PARTITION_SIZE:
        raise ValueError("SFNT image exceeds 4 MB ext_fonts partition")

    info = query_flash_info(stream)
    if not info.ready:
        raise RuntimeError("W25Q128JV ext_flash is not ready on Dongle (check U2 soldering/EXT_POWER)")

    _send_and_expect(stream, b"FBEGIN\n", "OK|FBEGIN")

    try:
        # 1. Erase 4 KB sectors (erase in 64 KB chunks to avoid long single-command timeout)
        total_sectors = math.ceil(len(blob) / FLASH_SECTOR_SIZE)
        erase_total = total_sectors * FLASH_SECTOR_SIZE
        chunk_erase = 16 * FLASH_SECTOR_SIZE  # 64 KB per command
        erased = 0
        while erased < erase_total:
            step = min(chunk_erase, erase_total - erased)
            _send_and_expect(stream, encode_ferase_frame(base_offset + erased, step), "OK|FERASE")
            erased += step
            if progress_cb:
                progress_cb("erase", erased, erase_total)

        # 2. Write 256-byte pages with CRC32 verification & automatic retry
        written = 0
        while written < len(blob):
            chunk = blob[written : written + FLASH_PAGE_CHUNK]
            off = base_offset + written
            frame = encode_fwrite_frame(off, chunk)
            last_err: Exception | None = None
            for _attempt in range(max_retries):
                try:
                    _send_and_expect(stream, frame, f"OK|FWRITE|{off:06X}")
                    last_err = None
                    break
                except (RuntimeError, TimeoutError) as exc:
                    last_err = exc
            if last_err is not None:
                raise RuntimeError(f"Page write failed at 0x{off:06X} after {max_retries} attempts: {last_err}")
            written += len(chunk)
            if progress_cb:
                progress_cb("write", written, len(blob))

        # 3. Read-back verification (header + evenly spaced samples through index & bitmaps)
        sample_offsets = [0]
        if verify_samples > 1 and len(blob) > 64:
            stride = max(64, (len(blob) - 64) // (verify_samples - 1))
            for idx in range(1, verify_samples):
                pos = min(len(blob) - 64, idx * stride)
                if pos not in sample_offsets:
                    sample_offsets.append(pos)

        verified = 0
        for rel in sample_offsets:
            want = blob[rel : rel + min(64, len(blob) - rel)]
            off = base_offset + rel
            line = _send_and_expect(stream, encode_fread_frame(off, len(want)), f"OK|FREAD|{off:06X}|")
            hex_payload = line.split("|", 3)[3]
            got = bytes.fromhex(hex_payload)
            if got != want:
                raise RuntimeError(f"Read-back verify mismatch at 0x{off:06X}")
            verified += 1
            if progress_cb:
                progress_cb("verify", verified, len(sample_offsets))
    finally:
        reload_line = _send_and_expect(stream, b"FRELOAD\n", "OK|FRELOAD")

    font_ok = "FONT_OK=1" in reload_line
    glyphs = 0
    for part in reload_line.split("|"):
        if part.startswith("GLYPHS="):
            glyphs = int(part.split("=", 1)[1] or 0)
    if not font_ok or glyphs != hdr.glyph_count:
        raise RuntimeError(
            f"Reload check failed: expected {hdr.glyph_count} glyphs, Dongle reported '{reload_line}'"
        )

    return FlashResult(
        bytes_written=len(blob),
        sectors_erased=total_sectors,
        verified_pages=verified,
        font_ok=font_ok,
        glyph_count=glyphs,
    )
