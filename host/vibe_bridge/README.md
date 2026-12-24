# Sofle-Dongle v1 — Vibe Coding 宿主桥接与 W25Q128 中文字库工具链

配套 Sofle-Dongle v1 固件（`FW >= 2.3`）的 macOS 轻量级工具集，提供：

1. **USB 独立虚拟串口 + BLE GATT 双通道自动切换**：插 USB-C 优先走第二路 `CDC-ACM` 虚拟串口（自动 `PING` 识别，与 ZMK Studio 串口互不冲突），拔线切无线后自动切换至加密 BLE GATT 服务（`50f1e220-...`）推送状态与接收按键事件。
2. **多 Agent 状态聚合（Antigravity + Claude Code + Codex + 终端）**：
   - Claude Code：通过原生 Hooks 毫秒级直连（`UserPromptSubmit` / `PreToolUse` / `PermissionRequest` / `Notification` / `PostToolUse` / `Stop`）；
   - Antigravity & Codex：内置只读会话日志监听器，自动识别「思考 / 调用工具 / 等待审批 / 报错 / 完成」并按 `WAIT > ERR > VOICE > THINK > DONE > IDLE` 优先级推送；
   - 反向控制：长按 Dongle `K4` 发送 `EVT|KEY|FOCUS_WAIT`，自动将当前等待确认的 AI 窗口拉到最前。
3. **W25Q128JV 16 MB 外置 Flash 中文字库打包与串口烧录**：
   - 生成与固件 `sofle_ext_font.c` 字节级对齐的 `SFNT v1` 16 px 4-bit 抗锯齿中文字库（默认 `gb2312` 约 7,500+ 字形，体积约 1 MB），通过 USB 串口分扇区擦除、每 256 字节校验 IEEE CRC32（失败自动重试）、抽样回读验证并热重载，无需重刷固件。

## 快速上手（使用 `uv`）

```bash
cd host/vibe_bridge
uv sync --extra dev

# 1. 插上刷好固件的 Sofle-Dongle，探测 Vibe 串口与 W25Q128 状态
uv run vibe-bridge probe

# 2. 一键打包并烧录 16px GB2312 中文字库到 W25Q128（约 20–30 秒）
uv run vibe-bridge flash-font --preset gb2312

# 3. 预览 Claude Code Hooks 配置（确认后加 --apply 自动合并到 ~/.claude/settings.json）
uv run vibe-bridge install-claude-hooks

# 4. 启动双通道 Vibe 桥接守护进程（USB 优先，拔线自动切 BLE）
uv run vibe-bridge run

# 5. 如需开机自启，预览 LaunchAgent 配置（加 --apply 写入）
uv run vibe-bridge install-launchd
```

## 手动 / 终端测试命令

```bash
# 手动触发各状态验证屏幕与 9 颗彩虹环动效
uv run vibe-ctl report think --agent CLAUDE --title "正在重构固件" --detail "编译 ZMK 4.1" --progress 60
uv run vibe-ctl report wait  --agent AGY    --title "等待审批执行" --detail "pytest tests/"
uv run vibe-ctl report err   --agent CODEX  --title "构建失败"     --detail "exit code 1"
uv run vibe-ctl report done  --agent CLAUDE --title "全部通过"     --detail "12/12 tests"
```
