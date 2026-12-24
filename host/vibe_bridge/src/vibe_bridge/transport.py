"""Dual-channel (USB 2nd CDC-ACM + BLE GATT) auto-switching transport for Sofle-Dongle."""

from __future__ import annotations

import asyncio
import glob
import logging
import sys
import time
from typing import Callable

import serial
from serial.tools import list_ports

from .protocol import (
    VIBE_BLE_DEVICE_NAME,
    VIBE_BLE_RX_UUID,
    VIBE_BLE_SVC_UUID,
    VIBE_BLE_TX_UUID,
    PongInfo,
    parse_dongle_event,
    parse_pong,
)

LOG = logging.getLogger("vibe_bridge.transport")

EventCallback = Callable[[str, str], None]


def list_candidate_serial_ports() -> list[str]:
    """List USB modem serial ports on macOS/Linux/Windows, prioritizing Nordic/ZMK USB VID."""
    prioritized: list[str] = []
    others: list[str] = []
    for p in list_ports.comports():
        dev = p.device
        if sys.platform == "darwin" and not dev.startswith("/dev/cu.usbmodem"):
            continue
        desc = f"{p.description} {p.manufacturer or ''} {p.product or ''}".lower()
        if p.vid == 0x1D50 or "sofle" in desc or "zmk" in desc or "nice" in desc:
            prioritized.append(dev)
        else:
            others.append(dev)
    if not prioritized and not others and sys.platform == "darwin":
        others.extend(sorted(glob.glob("/dev/cu.usbmodem*")))
    return prioritized + others


def probe_vibe_serial_port(port: str, timeout: float = 0.6) -> PongInfo | None:
    """Distinguish the Vibe CDC-ACM port from ZMK Studio's RPC CDC-ACM port via PING/PONG."""
    try:
        with serial.Serial(port, baudrate=115200, timeout=timeout, write_timeout=timeout) as ser:
            ser.reset_input_buffer()
            ser.write(b"PING\n")
            ser.flush()
            deadline = time.monotonic() + timeout
            while time.monotonic() < deadline:
                raw = ser.readline()
                if not raw:
                    continue
                line = raw.decode("utf-8", errors="ignore").strip()
                pong = parse_pong(line)
                if pong is not None:
                    return pong
    except (serial.SerialException, OSError):
        return None
    return None


def find_vibe_serial_port(explicit_port: str | None = None) -> tuple[str, PongInfo] | None:
    candidates = [explicit_port] if explicit_port else list_candidate_serial_ports()
    for port in candidates:
        if not port:
            continue
        pong = probe_vibe_serial_port(port)
        if pong is not None:
            return port, pong
    return None


class DualVibeTransport:
    """Automatically prefers USB CDC-ACM when plugged in, seamlessly falls back to BLE GATT."""

    def __init__(
        self,
        *,
        serial_port: str | None = None,
        enable_ble: bool = True,
        on_event: EventCallback | None = None,
    ) -> None:
        self._explicit_port = serial_port
        self._enable_ble = enable_ble
        self._on_event = on_event

        self._ser: serial.Serial | None = None
        self._ble_client = None
        self._ble_rx_buf = bytearray()
        self.mode: str = "NONE"
        self.pong: PongInfo | None = None
        self._last_probe_ts: float = 0.0

    @property
    def connected(self) -> bool:
        return self.mode in ("USB", "BLE")

    @property
    def font_loaded(self) -> bool:
        return bool(self.pong and self.pong.font_glyphs > 0)

    def _emit_line(self, line: str) -> None:
        line = line.strip()
        if not line:
            return
        pong = parse_pong(line)
        if pong is not None:
            self.pong = pong
            return
        evt = parse_dongle_event(line)
        if evt and self._on_event:
            self._on_event(evt[0], evt[1])

    def _close_usb(self) -> None:
        if self._ser is not None:
            try:
                self._ser.close()
            except OSError:
                pass
            self._ser = None
        if self.mode == "USB":
            self.mode = "NONE"

    async def _close_ble(self) -> None:
        if self._ble_client is not None:
            try:
                await self._ble_client.disconnect()
            except Exception:
                pass
            self._ble_client = None
        if self.mode == "BLE":
            self.mode = "NONE"

    async def _try_connect_usb(self) -> bool:
        found = await asyncio.to_thread(find_vibe_serial_port, self._explicit_port)
        if not found:
            return False
        port, pong = found
        try:
            ser = serial.Serial(port, baudrate=115200, timeout=0.05, write_timeout=0.5)
        except (serial.SerialException, OSError):
            return False
        await self._close_ble()
        self._ser = ser
        self.mode = "USB"
        self.pong = pong
        LOG.info("Connected over USB CDC-ACM %s (FW=%s, CJK=%d glyphs)", port, pong.fw, pong.font_glyphs)
        return True

    async def _try_connect_ble(self) -> bool:
        if not self._enable_ble:
            return False
        try:
            from bleak import BleakClient, BleakScanner
        except ImportError:
            LOG.warning("bleak not installed; BLE fallback disabled")
            return False

        try:
            devices = await BleakScanner.discover(timeout=3.0)
            target = None
            for d in devices:
                name = (d.name or "").strip()
                if VIBE_BLE_DEVICE_NAME.lower() in name.lower():
                    target = d
                    break
            if target is None:
                return False

            client = BleakClient(target, timeout=8.0)
            await client.connect()
            svc = client.services.get_service(VIBE_BLE_SVC_UUID)
            if svc is None:
                await client.disconnect()
                return False

            def _notify_cb(_sender: int, data: bytearray) -> None:
                self._ble_rx_buf.extend(data)
                while b"\n" in self._ble_rx_buf:
                    idx = self._ble_rx_buf.index(b"\n")
                    line = bytes(self._ble_rx_buf[:idx]).decode("utf-8", errors="ignore")
                    del self._ble_rx_buf[: idx + 1]
                    self._emit_line(line)

            await client.start_notify(VIBE_BLE_TX_UUID, _notify_cb)
            self._ble_client = client
            self.mode = "BLE"
            await self.send(b"PING\n")
            LOG.info("Connected wirelessly over BLE GATT to %s", target.name)
            return True
        except Exception as exc:
            LOG.debug("BLE connect attempt skipped: %s", exc)
            return False

    async def ensure_connected(self) -> bool:
        now = time.monotonic()
        if self.mode == "USB" and self._ser is not None and self._ser.is_open:
            return True
        if self.mode == "BLE" and self._ble_client is not None and self._ble_client.is_connected:
            # Periodically check if user plugged USB back in (prefer zero-latency wired)
            if (now - self._last_probe_ts) >= 8.0:
                self._last_probe_ts = now
                if await self._try_connect_usb():
                    return True
            return True

        # Reconnect throttle
        if (now - self._last_probe_ts) < 2.0:
            return False
        self._last_probe_ts = now
        self._close_usb()
        await self._close_ble()

        if await self._try_connect_usb():
            return True
        return await self._try_connect_ble()

    async def poll_incoming(self) -> None:
        """Drain incoming USB serial events without blocking the asyncio loop."""
        if self.mode == "USB" and self._ser is not None:
            try:
                waiting = self._ser.in_waiting
                if waiting > 0:
                    raw = self._ser.read(waiting)
                    for part in raw.decode("utf-8", errors="ignore").splitlines():
                        self._emit_line(part)
            except (serial.SerialException, OSError):
                LOG.info("USB CDC-ACM disconnected; will switch to BLE or retry")
                self._close_usb()
        elif self.mode == "BLE" and self._ble_client is not None:
            if not self._ble_client.is_connected:
                LOG.info("BLE GATT disconnected; will retry")
                await self._close_ble()

    async def send(self, frame: bytes) -> bool:
        if not await self.ensure_connected():
            return False
        if self.mode == "USB" and self._ser is not None:
            try:
                self._ser.write(frame)
                self._ser.flush()
                return True
            except (serial.SerialException, OSError):
                self._close_usb()
                return False
        if self.mode == "BLE" and self._ble_client is not None:
            try:
                # Chunk safely to 20-byte ATT writes (compatible with every BLE MTU)
                for i in range(0, len(frame), 20):
                    await self._ble_client.write_gatt_char(
                        VIBE_BLE_RX_UUID, frame[i : i + 20], response=False
                    )
                return True
            except Exception:
                await self._close_ble()
                return False
        return False

    async def close(self) -> None:
        self._close_usb()
        await self._close_ble()
