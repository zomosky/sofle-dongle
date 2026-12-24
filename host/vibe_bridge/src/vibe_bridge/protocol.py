"""Unified UTF-8 wire protocol shared between macOS host bridge and Sofle-Dongle firmware."""

from __future__ import annotations

import base64
import zlib
from dataclasses import dataclass
from enum import StrEnum

# Custom BLE GATT UUIDs matching firmware/module/src/sofle_vibe_link.c
VIBE_BLE_SVC_UUID = "50f1e220-7a42-4b91-9c88-50f1e0000001"
VIBE_BLE_RX_UUID = "50f1e220-7a42-4b91-9c88-50f1e0000002"
VIBE_BLE_TX_UUID = "50f1e220-7a42-4b91-9c88-50f1e0000003"
VIBE_BLE_DEVICE_NAME = "Sofle-Dongle"

FLASH_SECTOR_SIZE = 4096
FLASH_PAGE_CHUNK = 256
FLASH_TOTAL_SIZE = 16 * 1024 * 1024


class VibeState(StrEnum):
    IDLE = "IDLE"
    VOICE = "VOICE"
    THINK = "THINK"
    WAIT = "WAIT"
    DONE = "DONE"
    ERR = "ERR"


@dataclass(frozen=True)
class VibePayload:
    state: VibeState
    agent: str = "VIBE"
    run_count: int = 0
    wait_count: int = 0
    elapsed_sec: int = 0
    progress: int = -1  # -1 = indeterminate, 0..100 = percentage
    title: str = ""
    detail: str = ""


@dataclass(frozen=True)
class PongInfo:
    fw: str
    flash_ok: bool
    font_glyphs: int
    mode: str


@dataclass(frozen=True)
class FlashInfo:
    ready: bool
    size: int
    font_ok: bool
    glyphs: int
    version: int


def sanitize_field(text: str, max_bytes: int) -> str:
    """Strip protocol delimiters (|, CR, LF) and truncate cleanly on UTF-8 codepoint boundary."""
    cleaned = text.replace("|", "/").replace("\r", " ").replace("\n", " ").strip()
    raw = cleaned.encode("utf-8")
    if len(raw) <= max_bytes:
        return cleaned
    cut = raw[:max_bytes]
    while cut:
        try:
            return cut.decode("utf-8")
        except UnicodeDecodeError:
            cut = cut[:-1]
    return ""


def encode_vibe_frame(p: VibePayload) -> bytes:
    agent = sanitize_field(p.agent.upper() or "VIBE", 11)
    title = sanitize_field(p.title, 46)
    detail = sanitize_field(p.detail, 78)
    run_c = max(0, min(99, int(p.run_count)))
    wait_c = max(0, min(99, int(p.wait_count)))
    elapsed = max(0, min(99999, int(p.elapsed_sec)))
    prog = -1 if p.progress < 0 else max(0, min(100, int(p.progress)))
    line = f"V|{p.state.value}|{agent}|{run_c}|{wait_c}|{elapsed}|{prog}|{title}|{detail}\n"
    return line.encode("utf-8")


def encode_toast_frame(line1: str, line2: str = "") -> bytes:
    l1 = sanitize_field(line1, 38)
    l2 = sanitize_field(line2, 46)
    return f"TOAST|{l1}|{l2}\n".encode("utf-8")


def encode_ring_frame(mode: str) -> bytes:
    m = mode.strip().upper()
    if m not in {"RAINBOW", "MAC84", "COMET", "BREATHE", "OFF", "TOG"}:
        raise ValueError(f"Unsupported ring mode: {mode}")
    return f"RING|{m}\n".encode("utf-8")


def encode_page_frame(page: int) -> bytes:
    if not (0 <= page <= 3):
        raise ValueError(f"Page out of range (0..3): {page}")
    return f"PAGE|{page}\n".encode("utf-8")


def encode_ferase_frame(offset: int, length: int) -> bytes:
    if offset < 0 or length <= 0 or (offset % FLASH_SECTOR_SIZE) != 0 or (length % FLASH_SECTOR_SIZE) != 0:
        raise ValueError(f"Erase must be 4KB aligned: off={offset}, len={length}")
    if offset + length > FLASH_TOTAL_SIZE:
        raise ValueError("Erase exceeds 16 MB W25Q128 range")
    return f"FERASE|{offset:X}|{length:X}\n".encode("ascii")


def encode_fwrite_frame(offset: int, data: bytes) -> bytes:
    if not (1 <= len(data) <= FLASH_PAGE_CHUNK):
        raise ValueError(f"Chunk must be 1..{FLASH_PAGE_CHUNK} bytes, got {len(data)}")
    if offset < 0 or offset + len(data) > FLASH_TOTAL_SIZE:
        raise ValueError("Write exceeds 16 MB W25Q128 range")
    crc = zlib.crc32(data) & 0xFFFFFFFF
    b64 = base64.b64encode(data).decode("ascii")
    return f"FWRITE|{offset:X}|{crc:08X}|{b64}\n".encode("ascii")


def encode_fread_frame(offset: int, length: int) -> bytes:
    if not (1 <= length <= 64):
        raise ValueError("FREAD length must be 1..64")
    if offset < 0 or offset + length > FLASH_TOTAL_SIZE:
        raise ValueError("FREAD exceeds 16 MB W25Q128 range")
    return f"FREAD|{offset:X}|{length}\n".encode("ascii")


def parse_pong(line: str) -> PongInfo | None:
    parts = line.strip().split("|")
    if not parts or parts[0] != "PONG":
        return None
    kv = {}
    for item in parts[1:]:
        if "=" in item:
            k, v = item.split("=", 1)
            kv[k] = v
    return PongInfo(
        fw=kv.get("FW", ""),
        flash_ok=(kv.get("FLASH", "") == "OK"),
        font_glyphs=int(kv.get("FONT", "0") or 0),
        mode=kv.get("MODE", ""),
    )


def parse_finfo(line: str) -> FlashInfo | None:
    parts = line.strip().split("|")
    if not parts or parts[0] != "FINFO":
        return None
    kv = {}
    for item in parts[1:]:
        if "=" in item:
            k, v = item.split("=", 1)
            kv[k] = v
    return FlashInfo(
        ready=(kv.get("READY", "0") == "1"),
        size=int(kv.get("SIZE", "0") or 0),
        font_ok=(kv.get("FONT_OK", "0") == "1"),
        glyphs=int(kv.get("GLYPHS", "0") or 0),
        version=int(kv.get("VER", "0") or 0),
    )


def parse_dongle_event(line: str) -> tuple[str, str] | None:
    """Parse EVT|KEY|<action> or EVT|STATE|<state> from Dongle."""
    parts = line.strip().split("|")
    if len(parts) >= 3 and parts[0] == "EVT":
        return parts[1], parts[2]
    return None
