"""Multi-agent Vibe Coding state aggregator (AGY + Claude Code + Codex + Terminal)."""

from __future__ import annotations

import time
from dataclasses import dataclass

from .protocol import VibePayload, VibeState

STATE_PRIORITY: dict[VibeState, int] = {
    VibeState.IDLE: 0,
    VibeState.DONE: 1,
    VibeState.THINK: 2,
    VibeState.VOICE: 3,
    VibeState.ERR: 4,
    VibeState.WAIT: 5,
}

# Clean ASCII fallbacks used automatically before W25Q128 CJK font is flashed
ASCII_TITLE_FALLBACK: dict[VibeState, str] = {
    VibeState.IDLE: "READY",
    VibeState.VOICE: "VOICE ACTIVE",
    VibeState.THINK: "AI WORKING...",
    VibeState.WAIT: "APPROVE NEEDED",
    VibeState.DONE: "TASK COMPLETE",
    VibeState.ERR: "ERROR / FAILED",
}


@dataclass
class AgentSession:
    session_id: str
    agent: str
    state: VibeState
    title: str
    detail: str
    progress: int
    app_hint: str
    started_at: float
    updated_at: float


def _has_non_ascii(s: str) -> bool:
    return any(ord(ch) >= 0x80 for ch in s)


class MultiAgentAggregator:
    """Tracks concurrent AI sessions and resolves the single most urgent Dongle display state."""

    def __init__(
        self,
        *,
        done_ttl_sec: float = 6.0,
        err_ttl_sec: float = 45.0,
        stale_think_sec: float = 180.0,
        stale_wait_sec: float = 600.0,
    ) -> None:
        self._sessions: dict[str, AgentSession] = {}
        self._done_ttl = done_ttl_sec
        self._err_ttl = err_ttl_sec
        self._stale_think = stale_think_sec
        self._stale_wait = stale_wait_sec
        self._local_voice: bool = False

    def set_local_voice(self, active: bool) -> None:
        self._local_voice = active

    def update(
        self,
        session_id: str,
        *,
        agent: str,
        state: VibeState,
        title: str = "",
        detail: str = "",
        progress: int = -1,
        app_hint: str = "",
        now: float | None = None,
    ) -> None:
        ts = time.monotonic() if now is None else now
        if state == VibeState.IDLE:
            self._sessions.pop(session_id, None)
            return

        prev = self._sessions.get(session_id)
        if prev and prev.state == state:
            started = prev.started_at
        elif prev and prev.state == VibeState.THINK and state in (VibeState.WAIT, VibeState.DONE, VibeState.ERR):
            started = prev.started_at
        else:
            started = ts

        self._sessions[session_id] = AgentSession(
            session_id=session_id,
            agent=(agent or "VIBE").upper()[:10],
            state=state,
            title=title,
            detail=detail,
            progress=progress,
            app_hint=app_hint or (prev.app_hint if prev else ""),
            started_at=started,
            updated_at=ts,
        )

    def clear_session(self, session_id: str) -> None:
        self._sessions.pop(session_id, None)

    def prune(self, now: float | None = None) -> None:
        ts = time.monotonic() if now is None else now
        expired: list[str] = []
        for sid, sess in self._sessions.items():
            age = ts - sess.updated_at
            if sess.state == VibeState.DONE and age > self._done_ttl:
                expired.append(sid)
            elif sess.state == VibeState.ERR and age > self._err_ttl:
                expired.append(sid)
            elif sess.state == VibeState.THINK and age > self._stale_think:
                expired.append(sid)
            elif sess.state == VibeState.WAIT and age > self._stale_wait:
                expired.append(sid)
        for sid in expired:
            del self._sessions[sid]

    def focus_target_app(self, now: float | None = None) -> str | None:
        """Return macOS app name for the highest-priority active session (prefer WAIT/ERR)."""
        self.prune(now)
        if not self._sessions:
            return None
        top = max(
            self._sessions.values(),
            key=lambda s: (STATE_PRIORITY[s.state], s.updated_at),
        )
        if top.app_hint:
            return top.app_hint
        mapping = {
            "AGY": "Antigravity",
            "CLAUDE": "Terminal",
            "CODEX": "Terminal",
            "CURSOR": "Cursor",
        }
        return mapping.get(top.agent, "Terminal")

    def resolve(self, *, cjk_enabled: bool = True, now: float | None = None) -> VibePayload:
        ts = time.monotonic() if now is None else now
        self.prune(ts)

        run_count = sum(1 for s in self._sessions.values() if s.state == VibeState.THINK)
        wait_count = sum(1 for s in self._sessions.values() if s.state == VibeState.WAIT)

        if self._local_voice and wait_count == 0:
            return VibePayload(
                state=VibeState.VOICE,
                agent="VOICE",
                run_count=run_count,
                wait_count=wait_count,
                elapsed_sec=0,
                progress=-1,
                title="语音听写中" if cjk_enabled else "VOICE DICTATION",
                detail="按 K3 结束" if cjk_enabled else "Press K3 to stop",
            )

        if not self._sessions:
            return VibePayload(
                state=VibeState.IDLE,
                agent="READY",
                run_count=0,
                wait_count=0,
                elapsed_sec=0,
                progress=-1,
                title="全部任务就绪" if cjk_enabled else "ALL AGENTS READY",
                detail="AGY / Claude / Codex 已连接" if cjk_enabled else "AGY / Claude / Codex linked",
            )

        top = max(
            self._sessions.values(),
            key=lambda s: (STATE_PRIORITY[s.state], s.updated_at),
        )
        elapsed = max(0, int(ts - top.started_at))
        title = top.title
        detail = top.detail

        if not cjk_enabled:
            if not title or _has_non_ascii(title):
                title = ASCII_TITLE_FALLBACK[top.state]
            if _has_non_ascii(detail):
                detail = "".join(ch for ch in detail if ord(ch) < 0x80).strip() or f"{top.agent} {top.state.value}"

        return VibePayload(
            state=top.state,
            agent=top.agent,
            run_count=run_count,
            wait_count=wait_count,
            elapsed_sec=elapsed,
            progress=top.progress,
            title=title,
            detail=detail,
        )
