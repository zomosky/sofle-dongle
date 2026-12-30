# Sofle-Dongle v1 · Mini Macintosh 128K Edition

一款专为 **Sofle 无线分体键盘** 打造的 **Mini Apple Macintosh 128K** 造型 ZMK 2.4G / BLE 独立接收器（Central Dongle）与 **Vibe Coding 桌面 AI 状态终端**。全套开源涵盖 **参数化 3D 外壳（build123d + Bambu X2D 双方案 3MF）、2 层自研载板 PCB（Rev 2.2.1 嘉立创 EDA 工程 + 哑光黑沉金交互式焊接工作台）、ZMK 4.1 1 拖 2 固件（FW 2.5.0）以及 macOS 宿主 Vibe Bridge 守护进程与中文字库烧录工具链**。

![Sofle-Dongle v1 Mini Macintosh 128K 外观实景渲染](./renders/01_mac_front_hero.png)

## 核心特性

- **零死锁精准麦金塔机身（`68.8 × 36.6 × 68.3 mm` · Rev 5.2 全工程复核版 · 独立盲插 USB-C 漏斗 + 不透明壳透光环双形态）**：**前/后壳同向正立打印（`Z = 0` 贴床）**，配 **`45°` 自支撑底座收腰**与全水平孔 **`45°` 水滴冠（Teardrop）**；2.0" IPS 窗口扩至 **`42.2 × 32.0 mm R0.70`** 实现四边角 **0.0% 遮挡**；左侧盲插通道升级为**独立 0 支撑外推式 360° USB-C 导向漏斗 `mac_usbc_funnel`（`8.0 × 14.0 mm R2.2` 加宽盲插井 + 底部 `0.65 mm` 封闭防偏底壁与 `5.2 × 11.2 mm R1.7` 金属口窗，兼容 Apple / Anker 方角 / 100W 编织粗胶套与 6.45 mm 短插头，彻底解放 PCBA+彩屏 100% 直线无阻落位）**；右侧电源拨片 `mac_power_slider`（`2.10 mm` 宽叉口）与顶部防呆复位键 `mac_reset_pin`（`0.50 mm` 防预压气隙 + 全向防倒插）均改为**开放后口 U 槽后装设计**，彻底告别装配死锁；前壳“品”字 `K2/K3/K4` 导向块直接融接屏幕底板，三颗微键采用**顶部平直 + 底部 `-Z` 单侧 `45°` 防脱凸边（`0.28 mm/边` 宽松滑配）**；软驱 Choc V1 键帽采用 **`5.20 mm` 防透缝加厚裙边 + `1.40 mm` 实心止位桥 + 6 墙实心轴脚（`0.38 mm/边` 零蹭框）**；**四角全金属 Sofle 铜柱锁紧（`4 颗 M2 × 12 × Φ3.0 mm` 圆铜柱入 `Φ3.38 mm` 宽松盲孔 + `4 颗 M2 × 6 mm` 90° KM 螺丝入 `Ø4.90 mm` 加宽水滴通道，直接兼容常见 `4 mm` 精密六角批头 `Ø4.62 mm` 外径！）**；同步提供**不透明复古双拼壳 + `1.57 mm` 中缝透明 PETG 导光环版本**（零切槽全厚前壳 + 3 处内定位舌 + `1.25 mm` 厚后壳螺丝法兰）。
- **统一 `Φ4 × 2 mm` 磁铁生态与 `53.0 × 20.0 mm` 一致磁阵（主机 8 颗 + 免拆悬浮拱桥 4 颗 = 共 12 颗）**：底部底座（4 颗，内缩 `0.15 mm` 防刮桌面）、主机背部（4 颗暗孔，外皮加厚至 `0.85 mm` 实心双壁防穿孔）与 45° 六角拱形减重支架（4 颗，真实 `2.05 mm` 平齐槽深）**全部统一为 `Φ4 × 2 mm` N52（宽松 `Φ4.38 mm` 滴胶槽）且严格共享 `53.0 × 20.0 mm` 2×2 间距**，支持 `0°` 经典直立 / 竖直壁挂、`-30°` 后仰桌面终端、`23.7°` 顺手宏键盘三种姿态，**全程零打印暂停**。
- **宽松独立防穿刺立放电池仓**：平印 `1.20 mm` 实心 PETG 隔板（`63.40 × 53.30 × 1.20 mm`，位于 `shield_y0 = 20.95 mm`，自带 `0.20 mm/侧` 双倒角温柔卡扣与顶部易拆拉手缺口）距实测 ProMicro 背面剪脚排针尾保留 **`≥ 2.11 mm`** 刚性安全隔离；电池仓宽松兼容轻度鼓包 **`603450`（1200 mAh）/ `604050`（1500 mAh）/ `704050`（1800 mAh）**（含保护板及双面胶 `≤ 41.0 × 54.0 × 8.0 mm`），全套 **15 个可打印零件**通过 **15/15 原始 STL 水密单实体校验**、**Blender BVH 120/120 静/动态零干涉复核（`failed = 0`）**、**BambuStudio CLI `02.09.02.65` 全部 8 盘完整 G-code 切片通过（全 PETG 槽严格 `245/250 °C`、全部内部盲孔/磁槽/M2 孔零卡支撑）**与三方独立公差/切片/装配复核（`0` P0）。
- **FW 2.5.0 · 22 套高清像素舞台主题 + OLED 对等遥测三进度条 + 实时 Sofle 键位映射**：
  - **开机/唤醒过场与 8 套全彩 7 秒里程碑彩蛋**：1984 经典麦金塔 `3.6 s` 开机 / `1.05 s` 浅睡唤醒过场，每千键自动触发全屏高清彩蛋；
  - `Page 0 (DASH)`：大号 WPM、24 柱实时波形、NVS 累计按键、键盘 RGB 详情/功率档及休眠/主题/OLED 进度条；
  - `Page 1 (PET)`：**22 套全彩高清主题**（含经典 10 套麦金塔/宠物/特效 + 11 套 OLED 同源高清升级 + **#22 RX-0 独角兽高达三机体变形与神圣结晶体**），支持全主题实时按键/修饰键反馈、`RAND / SEQ / LOCK` 轮播与底栏三进度条 HUD；
  - `Page 2 (SOFLE MAP)`：4 行 Sofle 实时键位映射矩阵 + 左右半手迷你 OLED 实时镜像 + 键盘 RGB 与双进度条；
  - `Page 3 (VIBE)`：Vibe Coding AI Agent 状态大屏（支持 `W25Q128JV` 16 MB 外置 Flash 烧录 16 px GB2312 中文字库，实时显示 Antigravity / Claude Code / Codex 任务进度与顶部不遮挡 Toast）；
  - **机身 4 组双键组合**：`SW2+SW3` 切彩虹环效、`SW3+SW4` 切 USB/BLE、`SW2+SW4` 上一套主题、`SW1+SW4` 切换 `RAND / SEQ / LOCK` 轮播模式。
- **USB / 电池双态智能电源与灯光策略**：插 USB 高刷流畅显示 + 全灯环彩虹氛围；纯电池供电 5–15 分钟阶梯浅休眠、1 小时深休眠（System OFF + 硬件按键唤醒），断开 USB 后默认仅单颗低亮状态灯并在按键/通知时短暂亮起。

![三姿态桌面实景：左 0° 直立，中 30° 桌面终端，右 23.7° 微宏键盘](./renders/04_mac_three_poses.png)

![不透明复古双拼壳 + 中缝透明 PETG 导光环版本实景渲染](./renders/14_opaque_lightring_edition.png)

## 硬件与固件效果一览

| PCBA Rev 2.2.1 哑光黑沉金双面真实渲染（37 元件 · 9× SK6812MINI-E） | FW 2.5.0 · 22 套高清屏幕主题与 RX-0 独角兽预览 |
| :---: | :---: |
| ![PCBA 双面渲染](./renders/10_pcb_dual_showcase.png) | ![FW 2.5.0 屏幕预览](./firmware/dongle_screen_preview.png) |

## Bambu Lab X2D 切片工程（两套开箱即打方案）

![Bambu Lab X2D 双方案排版总览](./renders/13_bambu_x2d_plates.png)

- **AMS 多色 + PLA 异料支撑版（主推）**：[`sofle_dongle_v1_bambu_plated.3mf`](./sofle_dongle_v1_bambu_plated.3mf)（**5 盘，BambuStudio CLI 全盘实测切片 `exit=0`，全 PETG 槽严格 `245/250 °C`、内部盲孔 0 卡支撑**：第 1 盘半透磨砂 PETG 前/后壳正立打印 + PLA 异料支撑 `6h 11m / 88.4 g`；第 2 盘四色 AMS 全 10 件含 `mac_usbc_funnel`，采用 **5 组同色分区 `by object` 逐件打印**，实测仅 **9 次换色 / `1h 40m` / `21.0 g`**，省 74% 耗材与 3.5 小时；第 3 盘独立透明光学件含 `0.60 mm` 护屏片 + **`1.57 mm` 中缝导光环 `mac_light_ring`** `12m / 1.95 g`；第 4 盘与第 5 盘将 **1984 复古双色不透明前壳**（仅 6 次换色 `3h 37m / 61.1 g`）与 **深岩灰不透明后壳**（0 换色 `3h 03m / 52.5 g`）独立分盘，较合盘直省 `7h+` 与 `89 g` 废料）。
- **单色极简同料版**：[`sofle_dongle_v1_bambu_mono.3mf`](./sofle_dongle_v1_bambu_mono.3mf)（**3 盘，全盘实测切片 `exit=0`**：第 1 盘标准 12 件含盲插 USB-C 漏斗单色一盘通打 `5h 34m / 81.5 g`，零擦料塔、25° 阈值防盲孔卡支撑；第 2 盘独立透明 PETG 光学件 `12m / 1.95 g`；第 3 盘可选不透明透光环双壳 `4h 30m / 65.3 g`）。
- 全部 **15 个水密单实体模型**亦同步提供原始 [`out/step/`](./out/step/) 与 [`out/stl/`](./out/stl/)。

## 快速上手导航

| 阶段 | 推荐入口 | 说明 |
| :--- | :--- | :--- |
| **1. 端到端搭建手册** | [INSTALL_GUIDE.md](./INSTALL_GUIDE.md) · [交互式离线网页指南](./docs/dongle_install_guide.html) | 按物料清点 → 3D 打印 → 焊接冷检 → 1 拖 2 刷机 → 磁铁组装 → Vibe Bridge 联调全流程勾选推进 |
| **2. 完整工程白皮书** | [DONGLE_GUIDE.md](./DONGLE_GUIDE.md) | 外观结构、外推式盲插 USB-C 漏斗、统一 4×2 磁阵、不透明透光环版、四角铜柱、宽松电池仓净空、完整 BOM、120 项 BVH 干涉验证与续航测算 |
| **3. PCB 与焊接工作台** | [pcb/DESIGN_SPEC.md](./pcb/DESIGN_SPEC.md) · [交互式焊接向导](./pcb/docs/soldering_guide.html) | Rev 2.2.1 原理图/走线真源、嘉立创采购 BOM/CPL、1:1 实板图层分步高亮焊接 |
| **4. 1 拖 2 固件与编译** | [firmware/README.md](./firmware/README.md) · [firmware/out/](./firmware/out/) | 预编译 4 份 `.uf2`（接收器 + 左手从机 + 右手从机 + 配对重置）与本地 Docker 一键编译脚本（**老版 `0.6.0` Bootloader 需先升级至 `0.11.0`**） |
| **5. macOS Vibe Bridge** | [host/vibe_bridge/README.md](./host/vibe_bridge/README.md) | USB/BLE 双通道 AI Agent 状态聚合守护进程 + W25Q128 GB2312 中文字库串口烧录工具 |

## 仓库目录结构

```text
sofle-dongle/
├── README.md                          # 项目总览
├── DONGLE_GUIDE.md                    # 完整工程设计手册
├── INSTALL_GUIDE.md                   # 端到端实操搭建与联调指南
├── sofle_dongle_v1_bambu_plated.3mf   # Bambu X2D + AMS 多色与 PLA 异料支撑 5 盘工程（含透光环分盘与逐件配件盘）
├── sofle_dongle_v1_bambu_mono.3mf     # Bambu X2D 单色同料支撑 3 盘工程（含盲插漏斗与透光环版）
├── docs/
│   ├── dongle_install_guide.html      # 独立离线交互式搭建指南网页
│   └── design/                        # 原始架构规格与实施计划档案
├── src/                               # build123d 参数化外壳与底座源码
├── scripts/                           # CAD 导出、3MF 打包、Blender BVH 校验与渲染、文档生成脚本
├── reference/                         # Bambu Lab X2D 切片项目模板配置
├── out/
│   ├── step/                          # 15 个水密单实体 STEP 模型（含独立盲插 USB-C 漏斗与不透明透光环 3 件）
│   ├── stl/                           # 15 个水密单实体 STL 模型
│   ├── dongle_interference_report.md  # Blender 120/120 静/动态 BVH 零干涉验证报告
│   └── dongle_manifest.json           # 几何尺寸与零件清单真源
├── renders/                           # 14 张外观、不透明透光环版、剖面、X 光、PCBA 微距与排版总览图
├── pcb/
│   ├── DESIGN_SPEC.md                 # Rev 2.2.1 电路与 2 层 PCB 规格书
│   ├── docs/soldering_guide.html      # 交互式 PCB 焊接工作台（离线 HTML）
│   ├── manufacture/                   # 采购 BOM 与贴片 CPL 清单
│   ├── spec/                          # 机器可读硬件真源 JSON、实板走线与 ProMicro STEP
│   └── eda_scripts/                   # EasyEDA Pro（嘉立创 EDA 专业版）自动建板与布线脚本
├── firmware/                          # 独立可编译的 ZMK 4.1 1 拖 2 完整固件工程与 .uf2 产物
└── host/vibe_bridge/                  # macOS Vibe Coding 双通道桥接与 GB2312 中文字库工具链
```

## 本地复现与开发

### 重建 3D 外壳与双版 3MF（使用 `uv`）

```bash
uv sync
uv run python scripts/build_dongle.py            # 导出 15 个 STEP/STL + 23 个硬件参考网格
uv run python scripts/build_dongle_bambu_3mf.py  # 生成 AMS 多色异料 5 盘版与单色 3 盘版两份 3MF
```

### 本地 Docker 编译 1 拖 2 固件

```bash
cd firmware
./build_local.sh          # 编译整套 4 个 .uf2（Dongle + 左手从机 + 右手从机 + settings_reset）
./build_local.sh dongle   # 仅编译接收器与左右从机（跳过 settings_reset）
```

### 运行 macOS Vibe Bridge 单元测试与字库烧录

```bash
cd host/vibe_bridge
uv sync --extra dev
uv run pytest
uv run vibe-bridge probe
uv run vibe-bridge flash-font --preset gb2312
```

## 配套项目与致谢

- 配套无线分体键盘主体（Sofle RGB v2.1 改进版外壳、磁吸支架、便携盒与直连 PCB）：[`zomosky/sofle-stack`](https://github.com/zomosky/sofle-stack)
- 基于 [ZMK Firmware](https://zmk.dev/)、[build123d](https://github.com/gumyr/build123d) 与 [Blender](https://www.blender.org/) 构建。

## License

[MIT](./LICENSE) © 2026 zomosky
