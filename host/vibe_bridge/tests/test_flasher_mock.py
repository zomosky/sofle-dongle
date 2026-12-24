import base64
import zlib

from vibe_bridge.font_builder import build_sfnt_binary, parse_sfnt_header
from vibe_bridge.font_flasher import flash_sfnt_to_stream


class MockDongleFlashStream:
    """Simulates firmware/module/src/sofle_vibe_link.c W25Q128 commands + 1 injected CRC error."""

    def __init__(self, size: int = 512 * 1024, inject_crc_fault_once: bool = True) -> None:
        self.mem = bytearray(b"\xFF" * size)
        self.out_lines: list[bytes] = []
        self.inject_crc_fault_once = inject_crc_fault_once
        self.fault_triggered = False
        self.busy = False

    def write(self, data: bytes) -> int:
        for raw_line in data.decode("utf-8").splitlines():
            self._handle(raw_line.strip())
        return len(data)

    def flush(self) -> None:
        pass

    def readline(self) -> bytes:
        return self.out_lines.pop(0) if self.out_lines else b""

    def _handle(self, line: str) -> None:
        f = line.split("|")
        cmd = f[0]
        if cmd == "FINFO":
            self.out_lines.append(b"FINFO|READY=1|SIZE=16777216|FONT_OK=0|GLYPHS=0|VER=0\n")
        elif cmd == "FBEGIN":
            self.busy = True
            self.out_lines.append(b"OK|FBEGIN\n")
        elif cmd == "FERASE":
            off, length = int(f[1], 16), int(f[2], 16)
            self.mem[off : off + length] = b"\xFF" * length
            self.out_lines.append(f"OK|FERASE|{off:06X}\n".encode("ascii"))
        elif cmd == "FWRITE":
            off, want_crc, b64 = int(f[1], 16), int(f[2], 16), f[3]
            if self.inject_crc_fault_once and not self.fault_triggered and off > 0:
                self.fault_triggered = True
                # Also inject an async EVT line right before ERR to verify stream resilience
                self.out_lines.append(b"EVT|KEY|ACCEPT\n")
                self.out_lines.append(b"ERR|CRC\n")
                return
            raw = base64.b64decode(b64)
            assert (zlib.crc32(raw) & 0xFFFFFFFF) == want_crc
            self.mem[off : off + len(raw)] = raw
            self.out_lines.append(f"OK|FWRITE|{off:06X}\n".encode("ascii"))
        elif cmd == "FREAD":
            off, req_len = int(f[1], 16), int(f[2])
            chunk = bytes(self.mem[off : off + req_len])
            self.out_lines.append(f"OK|FREAD|{off:06X}|{chunk.hex().upper()}\n".encode("ascii"))
        elif cmd == "FRELOAD":
            self.busy = False
            hdr = parse_sfnt_header(bytes(self.mem[: parse_sfnt_header_len(self.mem)]))
            self.out_lines.append(f"OK|FRELOAD|FONT_OK=1|GLYPHS={hdr.glyph_count}\n".encode("ascii"))


def parse_sfnt_header_len(mem: bytearray) -> int:
    import struct

    return struct.unpack("<I", mem[24:28])[0]


def test_full_flash_burn_retry_and_verify():
    blob, hdr = build_sfnt_binary(preset="minimal", pixel_size=16)
    mock = MockDongleFlashStream(size=max(256 * 1024, len(blob) + 8192), inject_crc_fault_once=True)

    res = flash_sfnt_to_stream(mock, blob)
    assert mock.fault_triggered is True  # Proves CRC error retry + async EVT skip succeeded!
    assert mock.busy is False
    assert res.bytes_written == len(blob)
    assert res.font_ok is True
    assert res.glyph_count == hdr.glyph_count
    assert bytes(mock.mem[: len(blob)]) == blob
