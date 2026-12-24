"""Claude Code native hook parser + safe dry-run/apply config & launchd generators."""

from __future__ import annotations

import json
import shutil
import urllib.request
from pathlib import Path
from typing import Any

from .protocol import VibeState

DEFAULT_DAEMON_HOST = "127.0.0.1"
DEFAULT_DAEMON_PORT = 47621


def parse_claude_hook_event(payload: dict[str, Any]) -> dict[str, Any] | None:
    """Translate a Claude Code stdin hook JSON object into a Vibe Bridge event dict."""
    event_name = str(payload.get("hook_event_name") or payload.get("event") or "")
    session_id = str(payload.get("session_id") or "default")
    tool_name = str(payload.get("tool_name") or "")
    tool_input = payload.get("tool_input") if isinstance(payload.get("tool_input"), dict) else {}
    message = str(payload.get("message") or "")

    detail = tool_name
    if tool_name == "Bash" and tool_input.get("command"):
        detail = f"Bash: {str(tool_input['command'])[:50]}"
    elif tool_input.get("file_path"):
        detail = f"{tool_name}: {Path(str(tool_input['file_path'])).name}"
    elif message:
        detail = message[:56]

    if event_name == "UserPromptSubmit":
        prompt = str(payload.get("prompt") or "")[:50]
        return {
            "session_id": f"claude:{session_id}",
            "agent": "CLAUDE",
            "state": VibeState.THINK.value,
            "title": "正在思考",
            "detail": prompt or "Claude Code",
            "app_hint": "Terminal",
        }
    if event_name == "PreToolUse":
        return {
            "session_id": f"claude:{session_id}",
            "agent": "CLAUDE",
            "state": VibeState.THINK.value,
            "title": "正在执行工具",
            "detail": detail or "Tool",
            "app_hint": "Terminal",
        }
    if event_name in ("PermissionRequest", "Notification"):
        ntype = str(payload.get("notification_type") or "")
        if event_name == "Notification" and ntype and ntype not in ("permission_prompt", "idle_prompt", "elicitation_dialog"):
            return None
        return {
            "session_id": f"claude:{session_id}",
            "agent": "CLAUDE",
            "state": VibeState.WAIT.value,
            "title": "等待审批确认",
            "detail": detail or "Approve in Claude Code",
            "app_hint": "Terminal",
        }
    if event_name == "PostToolUse":
        return {
            "session_id": f"claude:{session_id}",
            "agent": "CLAUDE",
            "state": VibeState.THINK.value,
            "title": "分析工具结果",
            "detail": detail or "Claude Code",
            "app_hint": "Terminal",
        }
    if event_name == "PostToolUseFailure":
        err = str(payload.get("error") or detail or "Tool failed")[:56]
        return {
            "session_id": f"claude:{session_id}",
            "agent": "CLAUDE",
            "state": VibeState.ERR.value,
            "title": "工具执行失败",
            "detail": err,
            "app_hint": "Terminal",
        }
    if event_name in ("Stop", "SubagentStop"):
        return {
            "session_id": f"claude:{session_id}",
            "agent": "CLAUDE",
            "state": VibeState.DONE.value,
            "title": "任务已完成",
            "detail": "Claude Code",
            "app_hint": "Terminal",
        }
    return None


def post_event_to_daemon(
    event: dict[str, Any],
    *,
    host: str = DEFAULT_DAEMON_HOST,
    port: int = DEFAULT_DAEMON_PORT,
    timeout: float = 0.25,
) -> bool:
    """Fire-and-forget JSON POST to the local vibe-bridge daemon (<25ms typical)."""
    body = json.dumps(event, ensure_ascii=False).encode("utf-8")
    req = urllib.request.Request(
        f"http://{host}:{port}/event",
        data=body,
        headers={"Content-Type": "application/json"},
        method="POST",
    )
    try:
        with urllib.request.urlopen(req, timeout=timeout) as resp:
            return 200 <= resp.status < 300
    except OSError:
        return False


def build_claude_hooks_snippet(vibe_ctl_cmd: str | None = None) -> dict[str, Any]:
    cmd = vibe_ctl_cmd or shutil.which("vibe-ctl") or "vibe-ctl"
    hook_entry = [{"hooks": [{"type": "command", "command": f"{cmd} claude-hook", "timeout": 2}]}]
    return {
        "hooks": {
            "UserPromptSubmit": hook_entry,
            "PreToolUse": hook_entry,
            "PermissionRequest": hook_entry,
            "Notification": hook_entry,
            "PostToolUse": hook_entry,
            "PostToolUseFailure": hook_entry,
            "Stop": hook_entry,
        }
    }


def build_launchd_plist(vibe_bridge_cmd: str, log_dir: Path | None = None) -> str:
    logs = log_dir or (Path.home() / "Library" / "Logs")
    return f"""<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>Label</key>
    <string>com.zomosky.sofle-vibe-bridge</string>
    <key>ProgramArguments</key>
    <array>
        <string>{vibe_bridge_cmd}</string>
        <string>run</string>
    </array>
    <key>RunAtLoad</key>
    <true/>
    <key>KeepAlive</key>
    <true/>
    <key>StandardOutPath</key>
    <string>{logs}/sofle-vibe-bridge.out.log</string>
    <key>StandardErrorPath</key>
    <string>{logs}/sofle-vibe-bridge.err.log</string>
</dict>
</plist>
"""
