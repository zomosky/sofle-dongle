from vibe_bridge.aggregator import MultiAgentAggregator
from vibe_bridge.hooks import parse_claude_hook_event
from vibe_bridge.protocol import VibeState
from vibe_bridge.watchers import classify_antigravity_tail, classify_codex_tail


def test_aggregator_priority_and_counts():
    agg = MultiAgentAggregator()
    agg.update("agy:1", agent="AGY", state=VibeState.THINK, title="正在编译", detail="docker build", now=100.0)
    agg.update("codex:2", agent="CODEX", state=VibeState.THINK, title="运行测试", detail="pytest", now=102.0)
    agg.update("claude:3", agent="CLAUDE", state=VibeState.WAIT, title="等待审批", detail="Bash: git push", now=105.0)

    p = agg.resolve(cjk_enabled=True, now=110.0)
    assert p.state == VibeState.WAIT
    assert p.agent == "CLAUDE"
    assert p.run_count == 2
    assert p.wait_count == 1
    assert p.title == "等待审批"
    assert p.elapsed_sec == 5

    # ASCII auto-fallback before W25Q128 CJK font is flashed
    p_ascii = agg.resolve(cjk_enabled=False, now=110.0)
    assert all(ord(c) < 128 for c in p_ascii.title)
    assert p_ascii.title == "APPROVE NEEDED"
    assert agg.focus_target_app(now=110.0) == "Terminal"

    # Once Claude completes, focus returns to active THINKing agent
    agg.update("claude:3", agent="CLAUDE", state=VibeState.DONE, title="完成", now=111.0)
    p2 = agg.resolve(cjk_enabled=True, now=112.0)
    assert p2.state == VibeState.THINK
    assert p2.agent == "CODEX"
    assert p2.run_count == 2
    assert p2.wait_count == 0


def test_claude_hook_parser():
    ev = parse_claude_hook_event(
        {
            "hook_event_name": "PermissionRequest",
            "session_id": "abc",
            "tool_name": "Bash",
            "tool_input": {"command": "pytest -q"},
        }
    )
    assert ev is not None
    assert ev["state"] == "WAIT"
    assert ev["agent"] == "CLAUDE"
    assert "pytest" in ev["detail"]

    ev_stop = parse_claude_hook_event({"hook_event_name": "Stop", "session_id": "abc"})
    assert ev_stop is not None and ev_stop["state"] == "DONE"


def test_antigravity_and_codex_classifiers():
    agy_wait = classify_antigravity_tail(
        [{"type": "PLANNER_RESPONSE", "status": "DONE", "tool_calls": [{"name": "ask_question"}]}],
        mtime_age_sec=2.0,
    )
    assert agy_wait is not None and agy_wait[0] == VibeState.WAIT

    agy_think = classify_antigravity_tail(
        [{"type": "PLANNER_RESPONSE", "status": "RUNNING", "tool_calls": [{"name": "run_command"}]}],
        mtime_age_sec=1.0,
    )
    assert agy_think is not None and agy_think[0] == VibeState.THINK

    codex_wait = classify_codex_tail(
        [{"type": "event_msg", "payload": {"type": "exec_approval_request", "command": "rm -rf build"}}],
        mtime_age_sec=3.0,
    )
    assert codex_wait is not None and codex_wait[0] == VibeState.WAIT
