"""CLI & daemon entrypoint for Sofle-Dongle v1 Vibe Coding bridge and W25Q128 font flasher."""

from __future__ import annotations

import argparse
import asyncio
import json
import logging
import shutil
import sys
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from threading import Thread

import serial

from .aggregator import MultiAgentAggregator
from .font_builder import build_sfnt_binary, find_default_cjk_font, parse_sfnt_header
from .font_flasher import flash_sfnt_to_stream, query_flash_info
from .hooks import (
    DEFAULT_DAEMON_HOST,
    DEFAULT_DAEMON_PORT,
    build_claude_hooks_snippet,
    build_launchd_plist,
    parse_claude_hook_event,
    post_event_to_daemon,
)
from .protocol import (
    VibeState,
    encode_page_frame,
    encode_ring_frame,
    encode_toast_frame,
    encode_vibe_frame,
)
from .transport import DualVibeTransport, find_vibe_serial_port
from .watchers import LocalAgentWatcher, focus_macos_app

LOG = logging.getLogger("vibe_bridge")


def _start_http_server(
    agg: MultiAgentAggregator,
    host: str,
    port: int,
    pending_frames: list[bytes],
) -> ThreadingHTTPServer:
    class Handler(BaseHTTPRequestHandler):
        def log_message(self, format: str, *args: object) -> None:
            return

        def do_POST(self) -> None:
            length = int(self.headers.get("Content-Length", "0"))
            raw = self.rfile.read(min(length, 16384))
            try:
                data = json.loads(raw.decode("utf-8"))
            except (UnicodeDecodeError, json.JSONDecodeError):
                self.send_response(400)
                self.end_headers()
                return

            if self.path == "/event":
                state_str = str(data.get("state", "IDLE")).upper()
                try:
                    st = VibeState(state_str)
                except ValueError:
                    st = VibeState.IDLE
                agg.update(
                    str(data.get("session_id", "cli")),
                    agent=str(data.get("agent", "VIBE")),
                    state=st,
                    title=str(data.get("title", "")),
                    detail=str(data.get("detail", "")),
                    progress=int(data.get("progress", -1)),
                    app_hint=str(data.get("app_hint", "")),
                )
            elif self.path == "/toast":
                pending_frames.append(
                    encode_toast_frame(str(data.get("line1", "")), str(data.get("line2", "")))
                )
            elif self.path == "/ring":
                pending_frames.append(encode_ring_frame(str(data.get("mode", "TOG"))))
            elif self.path == "/page":
                pending_frames.append(encode_page_frame(int(data.get("page", 3))))
            else:
                self.send_response(404)
                self.end_headers()
                return

            self.send_response(200)
            self.end_headers()
            self.wfile.write(b'{"ok":true}')

    srv = ThreadingHTTPServer((host, port), Handler)
    Thread(target=srv.serve_forever, daemon=True).start()
    return srv


async def _run_daemon(args: argparse.Namespace) -> int:
    agg = MultiAgentAggregator()
    watcher = LocalAgentWatcher()
    pending_frames: list[bytes] = []

    def on_dongle_event(kind: str, val: str) -> None:
        LOG.info("Dongle event: %s -> %s", kind, val)
        if kind == "KEY":
            if val == "FOCUS_WAIT":
                app = agg.focus_target_app()
                if app:
                    LOG.info("Focusing waiting AI window: %s", app)
                    focus_macos_app(app)
            elif val == "VOICE_ON":
                agg.set_local_voice(True)
            elif val == "VOICE_OFF":
                agg.set_local_voice(False)

    transport = DualVibeTransport(
        serial_port=args.port,
        enable_ble=not args.no_ble,
        on_event=on_dongle_event,
    )
    srv = _start_http_server(agg, args.host, args.http_port, pending_frames)
    LOG.info(
        "Sofle Vibe Bridge running on http://%s:%d (USB + %s)",
        args.host,
        args.http_port,
        "BLE" if not args.no_ble else "USB-only",
    )

    last_frame: bytes = b""
    last_push_ts: float = 0.0
    try:
        while True:
            if not args.no_watch:
                watcher.poll_into(agg)
            await transport.poll_incoming()

            while pending_frames:
                frame = pending_frames.pop(0)
                await transport.send(frame)

            payload = agg.resolve(cjk_enabled=transport.font_loaded or args.force_cjk)
            frame = encode_vibe_frame(payload)
            now = time.monotonic()
            # Push immediately on change, or heartbeat every 15s while connected
            if frame != last_frame or (transport.connected and (now - last_push_ts) >= 15.0):
                if await transport.send(frame):
                    last_frame = frame
                    last_push_ts = now

            await asyncio.sleep(0.5)
    except KeyboardInterrupt:
        LOG.info("Stopping Sofle Vibe Bridge")
    finally:
        srv.shutdown()
        await transport.close()
    return 0


def _cmd_probe(args: argparse.Namespace) -> int:
    found = find_vibe_serial_port(args.port)
    if not found:
        print("No Sofle-Dongle Vibe USB CDC-ACM port found (is Dongle plugged in & running FW >=2.3?).")
        return 1
    port, pong = found
    print(f"Found Sofle-Dongle Vibe port: {port}")
    print(f"  FW={pong.fw}  W25Q128={'OK' if pong.flash_ok else 'NOT READY'}  CJK_GLYPHS={pong.font_glyphs}  MODE={pong.mode}")
    return 0


def _cmd_build_font(args: argparse.Namespace) -> int:
    src = Path(args.font) if args.font else find_default_cjk_font()
    out = Path(args.output)
    out.parent.mkdir(parents=True, exist_ok=True)
    t0 = time.monotonic()
    blob, hdr = build_sfnt_binary(src, pixel_size=args.size, preset=args.preset)
    out.write_bytes(blob)
    dt = time.monotonic() - t0
    print(
        f"Built {out} ({len(blob) / 1024:.1f} KB) in {dt:.1f}s: "
        f"name='{hdr.font_name}', glyphs={hdr.glyph_count}, "
        f"line_h={hdr.line_height}, max_box={hdr.max_box_w}x{hdr.max_box_h}, crc32={hdr.header_crc32:08X}"
    )
    return 0


def _cmd_flash_font(args: argparse.Namespace) -> int:
    in_path = Path(args.image) if args.image else None
    if in_path is not None and in_path.is_file():
        blob = in_path.read_bytes()
        hdr = parse_sfnt_header(blob)
    else:
        src = Path(args.font) if args.font else find_default_cjk_font()
        print(f"Building SFNT v1 ({args.preset}, {args.size}px) from {src} ...")
        blob, hdr = build_sfnt_binary(src, pixel_size=args.size, preset=args.preset)

    found = find_vibe_serial_port(args.port)
    if not found:
        print("ERROR: Sofle-Dongle Vibe USB CDC-ACM port not found. Plug in Dongle over USB-C and retry.")
        return 1
    port, pong = found
    print(f"Connected to {port} (FW={pong.fw}). Flashing {hdr.glyph_count} glyphs ({len(blob)/1024:.1f} KB) to W25Q128JV...")

    def _progress(stage: str, done: int, total: int) -> None:
        pct = int((done * 100) / max(1, total))
        print(f"\r  [{stage.upper():6s}] {done}/{total} ({pct:3d}%)", end="", flush=True)
        if done >= total:
            print()

    with serial.Serial(port, baudrate=115200, timeout=4.0, write_timeout=4.0) as ser:
        info = query_flash_info(ser)
        print(f"  W25Q128 info: ready={info.ready}, size={info.size // (1024*1024)}MB, prev_glyphs={info.glyphs}")
        res = flash_sfnt_to_stream(ser, blob, progress_cb=_progress)

    print(
        f"SUCCESS! Wrote {res.bytes_written} bytes ({res.sectors_erased} sectors), "
        f"verified {res.verified_pages} pages, Dongle loaded {res.glyph_count} CJK glyphs."
    )
    return 0


def _cmd_report(args: argparse.Namespace) -> int:
    ev = {
        "session_id": args.session,
        "agent": args.agent,
        "state": args.state.upper(),
        "title": args.title,
        "detail": args.detail,
        "progress": args.progress,
        "app_hint": args.app,
    }
    if post_event_to_daemon(ev, host=args.host, port=args.http_port):
        return 0
    # Direct one-shot serial fallback when daemon isn't running
    found = find_vibe_serial_port(args.port)
    if not found:
        return 1
    port, _ = found
    from .protocol import VibePayload

    frame = encode_vibe_frame(
        VibePayload(
            state=VibeState(args.state.upper()),
            agent=args.agent,
            title=args.title,
            detail=args.detail,
            progress=args.progress,
        )
    )
    with serial.Serial(port, baudrate=115200, timeout=0.5) as ser:
        ser.write(frame)
        ser.flush()
    return 0


def _cmd_claude_hook(args: argparse.Namespace) -> int:
    raw = sys.stdin.read().strip()
    if not raw:
        return 0
    try:
        payload = json.loads(raw)
    except json.JSONDecodeError:
        return 0
    ev = parse_claude_hook_event(payload)
    if ev:
        post_event_to_daemon(ev, host=args.host, port=args.http_port)
    return 0


def _cmd_install_claude_hooks(args: argparse.Namespace) -> int:
    vibe_ctl = shutil.which("vibe-ctl") or str(Path(sys.executable).parent / "vibe-ctl")
    snippet = build_claude_hooks_snippet(vibe_ctl)
    settings_path = Path.home() / ".claude" / "settings.json"
    if not args.apply:
        print(f"# Dry-run only (pass --apply to merge into {settings_path}):")
        print(json.dumps(snippet, indent=2, ensure_ascii=False))
        return 0

    existing: dict = {}
    if settings_path.is_file():
        existing = json.loads(settings_path.read_text(encoding="utf-8"))
    hooks = existing.setdefault("hooks", {})
    for ev_name, entries in snippet["hooks"].items():
        cur_list = hooks.setdefault(ev_name, [])
        if not any("vibe-ctl claude-hook" in json.dumps(item) for item in cur_list):
            cur_list.extend(entries)
    settings_path.parent.mkdir(parents=True, exist_ok=True)
    settings_path.write_text(json.dumps(existing, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    print(f"Updated Claude Code hooks in {settings_path}")
    return 0


def _cmd_install_launchd(args: argparse.Namespace) -> int:
    vibe_bin = shutil.which("vibe-bridge") or str(Path(sys.executable).parent / "vibe-bridge")
    plist = build_launchd_plist(vibe_bin)
    target = Path.home() / "Library" / "LaunchAgents" / "com.zomosky.sofle-vibe-bridge.plist"
    if not args.apply:
        print(f"# Dry-run only (pass --apply to write {target}):")
        print(plist)
        return 0
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_text(plist, encoding="utf-8")
    print(f"Wrote {target}\nRun: launchctl load -w {target}")
    return 0


def main(argv: list[str] | None = None) -> int:
    logging.basicConfig(level=logging.INFO, format="[%(asctime)s] %(levelname)s %(message)s")
    parser = argparse.ArgumentParser(prog="vibe-bridge", description="Sofle-Dongle v1 Vibe Coding Bridge")
    sub = parser.add_subparsers(dest="cmd", required=True)

    p_run = sub.add_parser("run", help="Run dual-channel USB+BLE Vibe daemon & agent watchers")
    p_run.add_argument("--port", default=None, help="Explicit USB CDC-ACM device path")
    p_run.add_argument("--no-ble", action="store_true", help="Disable BLE GATT fallback")
    p_run.add_argument("--no-watch", action="store_true", help="Disable Antigravity/Codex log watchers")
    p_run.add_argument("--force-cjk", action="store_true", help="Send UTF-8 CJK even if PING reports 0 glyphs")
    p_run.add_argument("--host", default=DEFAULT_DAEMON_HOST)
    p_run.add_argument("--http-port", type=int, default=DEFAULT_DAEMON_PORT)

    p_probe = sub.add_parser("probe", help="Auto-detect Dongle Vibe CDC-ACM port & inspect W25Q128")
    p_probe.add_argument("--port", default=None)

    p_bf = sub.add_parser("build-font", help="Build SFNT v1 16px 4-bit CJK binary font pack")
    p_bf.add_argument("--font", default=None, help="Source .ttf/.ttc/.otf font path (default: macOS STHeiti)")
    p_bf.add_argument("--preset", choices=("minimal", "gb2312", "full"), default="gb2312")
    p_bf.add_argument("--size", type=int, default=16)
    p_bf.add_argument("-o", "--output", default="out/sofle_cjk16_gb2312.sfnt")

    p_ff = sub.add_parser("flash-font", help="Burn SFNT v1 CJK font into Dongle W25Q128JV over USB")
    p_ff.add_argument("--image", default=None, help="Pre-built .sfnt file (otherwise builds on the fly)")
    p_ff.add_argument("--font", default=None)
    p_ff.add_argument("--preset", choices=("minimal", "gb2312", "full"), default="gb2312")
    p_ff.add_argument("--size", type=int, default=16)
    p_ff.add_argument("--port", default=None)

    p_rep = sub.add_parser("report", help="Report a Vibe state event to daemon (or directly over USB)")
    p_rep.add_argument("state", choices=("idle", "voice", "think", "wait", "done", "err"))
    p_rep.add_argument("--agent", default="TERM")
    p_rep.add_argument("--session", default="cli")
    p_rep.add_argument("--title", default="")
    p_rep.add_argument("--detail", default="")
    p_rep.add_argument("--progress", type=int, default=-1)
    p_rep.add_argument("--app", default="Terminal")
    p_rep.add_argument("--port", default=None)
    p_rep.add_argument("--host", default=DEFAULT_DAEMON_HOST)
    p_rep.add_argument("--http-port", type=int, default=DEFAULT_DAEMON_PORT)

    p_ch = sub.add_parser("claude-hook", help="Internal stdin handler for Claude Code hooks")
    p_ch.add_argument("--host", default=DEFAULT_DAEMON_HOST)
    p_ch.add_argument("--http-port", type=int, default=DEFAULT_DAEMON_PORT)

    p_ic = sub.add_parser("install-claude-hooks", help="Print or merge Claude Code hooks into ~/.claude/settings.json")
    p_ic.add_argument("--apply", action="store_true")

    p_il = sub.add_parser("install-launchd", help="Print or install macOS LaunchAgent plist for auto-start")
    p_il.add_argument("--apply", action="store_true")

    args = parser.parse_args(argv)
    if args.cmd == "run":
        return asyncio.run(_run_daemon(args))
    if args.cmd == "probe":
        return _cmd_probe(args)
    if args.cmd == "build-font":
        return _cmd_build_font(args)
    if args.cmd == "flash-font":
        return _cmd_flash_font(args)
    if args.cmd == "report":
        return _cmd_report(args)
    if args.cmd == "claude-hook":
        return _cmd_claude_hook(args)
    if args.cmd == "install-claude-hooks":
        return _cmd_install_claude_hooks(args)
    if args.cmd == "install-launchd":
        return _cmd_install_launchd(args)
    return 2


def ctl_main() -> int:
    return main()


if __name__ == "__main__":
    raise SystemExit(main())
