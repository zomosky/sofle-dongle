"""Read-only local AI agent watchers (Antigravity + Codex) & macOS focus/dictation actions."""

from __future__ import annotations

import json
import logging
import subprocess
import sys
import time
from pathlib import Path
from typing import Any

from .aggregator import MultiAgentAggregator
from .protocol import VibeState

LOG = logging.getLogger("vibe_bridge.watchers")


def _tail_jsonl(path: Path, max_bytes: int = 8192, max_lines: int = 6) -> list[dict[str, Any]]:
    try:
        size = path.stat().st_size
        with path.open("rb") as fh:
            if size > max_bytes:
                fh.seek(size - max_bytes)
            chunk = fh.read()
    except OSError:
        return []
    lines = chunk.decode("utf-8", errors="ignore").splitlines()
    out: list[dict[str, Any]] = []
    for raw in lines[-max_lines:]:
        raw = raw.strip()
        if not raw.startswith("{"):
            continue
        try:
            obj = json.loads(raw)
            if isinstance(obj, dict):
                out.append(obj)
        except json.JSONDecodeError:
            continue
    return out


def classify_antigravity_tail(records: list[dict[str, Any]], mtime_age_sec: float) -> tuple[VibeState, str, str] | None:
    """Classify the latest Antigravity transcript entries into a VibeState."""
    if not records or mtime_age_sec > 180.0:
        return None
    last = records[-1]
    rtype = str(last.get("type", ""))
    status = str(last.get("status", ""))
    tool_calls = last.get("tool_calls") or []

    # Active or waiting tool calls
    if isinstance(tool_calls, list) and tool_calls:
        names = [str(tc.get("name", "")) for tc in tool_calls if isinstance(tc, dict)]
        joined = ", ".join(n for n in names if n)[:48]
        if any(n in ("ask_question",) for n in names):
            return VibeState.WAIT, "等待回答问题", joined or "ask_question"
        if status != "DONE" or mtime_age_sec <= 12.0:
            return VibeState.THINK, "正在调用工具", joined or "tool_call"

    # Generic tool output -> model about to think next
    if rtype == "GENERIC" and mtime_age_sec <= 10.0:
        return VibeState.THINK, "正在分析输出", "Antigravity"

    # User request just sent
    if rtype in ("USER_REQUEST", "USER") and mtime_age_sec <= 15.0:
        return VibeState.THINK, "正在思考方案", "Antigravity"

    # Assistant final response just landed
    if rtype == "PLANNER_RESPONSE" and not tool_calls and last.get("content"):
        if mtime_age_sec <= 6.0:
            return VibeState.DONE, "回复完成", "Antigravity"
        return VibeState.IDLE, "", ""

    return None


def classify_codex_tail(records: list[dict[str, Any]], mtime_age_sec: float) -> tuple[VibeState, str, str] | None:
    """Classify the latest Codex rollout JSONL entries into a VibeState."""
    if not records or mtime_age_sec > 180.0:
        return None
    for rec in reversed(records):
        rtype = str(rec.get("type", "")).lower()
        payload = rec.get("payload") if isinstance(rec.get("payload"), dict) else {}
        ptype = str(payload.get("type", "")).lower()
        combined = f"{rtype}:{ptype}"

        if "approval" in combined or "permission" in combined:
            cmd = str(payload.get("command") or payload.get("tool_name") or "Approval")
            return VibeState.WAIT, "等待审批执行", cmd[:56]
        if "error" in combined or "aborted" in combined:
            msg = str(payload.get("message") or payload.get("reason") or "Aborted")
            return VibeState.ERR, "执行出错", msg[:56]
        if ptype in ("task_complete", "turn_complete") or rtype == "task_complete":
            if mtime_age_sec <= 6.0:
                return VibeState.DONE, "任务完成", "Codex"
            return VibeState.IDLE, "", ""
        if ptype in ("function_call", "agent_reasoning", "exec_command_begin", "custom_tool_call"):
            if mtime_age_sec <= 30.0:
                tool = str(payload.get("name") or payload.get("call_id") or "Codex")
                return VibeState.THINK, "正在编写/运行", tool[:56]
    return None


class LocalAgentWatcher:
    """Lightweight read-only watcher polling Antigravity & Codex session logs every ~1s."""

    def __init__(
        self,
        *,
        antigravity_root: Path | None = None,
        codex_root: Path | None = None,
    ) -> None:
        self.agy_root = antigravity_root or (Path.home() / ".gemini" / "antigravity" / "brain")
        self.codex_root = codex_root or (Path.home() / ".codex" / "sessions")

    def poll_into(self, agg: MultiAgentAggregator, now_wall: float | None = None) -> None:
        wall = time.time() if now_wall is None else now_wall
        self._poll_antigravity(agg, wall)
        self._poll_codex(agg, wall)

    def _poll_antigravity(self, agg: MultiAgentAggregator, wall: float) -> None:
        if not self.agy_root.is_dir():
            return
        try:
            candidates: list[tuple[float, Path]] = []
            for conv_dir in self.agy_root.iterdir():
                if not conv_dir.is_dir():
                    continue
                tlog = conv_dir / ".system_generated" / "logs" / "transcript.jsonl"
                if not tlog.is_file():
                    continue
                mtime = tlog.stat().st_mtime
                if (wall - mtime) <= 180.0:
                    candidates.append((mtime, tlog))
        except OSError:
            return

        for mtime, tlog in sorted(candidates, reverse=True)[:4]:
            conv_id = tlog.parents[2].name
            res = classify_antigravity_tail(_tail_jsonl(tlog), max(0.0, wall - mtime))
            if res is None:
                continue
            state, title, detail = res
            agg.update(
                f"agy:{conv_id}",
                agent="AGY",
                state=state,
                title=title,
                detail=detail,
                app_hint="Antigravity",
            )

    def _poll_codex(self, agg: MultiAgentAggregator, wall: float) -> None:
        if not self.codex_root.is_dir():
            return
        try:
            recent: list[tuple[float, Path]] = []
            for path in self.codex_root.rglob("*.jsonl"):
                try:
                    mtime = path.stat().st_mtime
                except OSError:
                    continue
                if (wall - mtime) <= 180.0:
                    recent.append((mtime, path))
        except OSError:
            return

        for mtime, path in sorted(recent, reverse=True)[:4]:
            res = classify_codex_tail(_tail_jsonl(path), max(0.0, wall - mtime))
            if res is None:
                continue
            state, title, detail = res
            agg.update(
                f"codex:{path.stem}",
                agent="CODEX",
                state=state,
                title=title,
                detail=detail,
                app_hint="Terminal",
            )


def focus_macos_app(app_name: str) -> bool:
    """Bring the waiting AI application window to the foreground on macOS."""
    if sys.platform != "darwin" or not app_name:
        return False
    # Try activating via AppleScript; fall back to `open -a`
    safe_name = app_name.replace('"', "")
    try:
        res = subprocess.run(
            ["osascript", "-e", f'tell application "{safe_name}" to activate'],
            capture_output=True,
            timeout=2.0,
            check=False,
        )
        return res.returncode == 0
    except OSError:
        return False
