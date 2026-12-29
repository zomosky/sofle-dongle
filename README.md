# Sofle-Dongle v1 · Mini Macintosh 128K Edition

一款专为 **Sofle 无线分体键盘** 打造的 **Mini Apple Macintosh 128K** 造型 ZMK 2.4G / BLE 独立接收器（Central Dongle）与 **Vibe Coding 桌面 AI 状态终端**。全套开源涵盖 **参数化 3D 外壳（build123d + Bambu X2D 双方案 3MF）、2 层自研载板 PCB（Rev 2.2.1 嘉立创 EDA 工程 + 哑光黑沉金交互式焊接工作台）、ZMK 4.1 1 拖 2 固件（FW 2.5.0）以及 macOS 宿主 Vibe Bridge 守护进程与中文字库烧录工具链**。

![Sofle-Dongle v1 Mini Macintosh 128K 外观实景渲染](./renders/01_mac_front_hero.png)

## 核心特性

- **纤薄精准麦金塔微缩机身（`68.8 × 35.8 × 67.5 mm`）**：较初版收窄 `2.8 mm`、大幅减薄 `6.5 mm`；**前/后壳均采用同向正立打印（`Z = 0` 贴床）**，配 **`45°` 自支撑底座收腰（`0.00 mm²` `>45°` 悬垂）** 与全水平孔 **`45°` 平顶水滴孔（Teardrop）** 彻底消除悬垂塌陷；前后壳分缝居中对剖沉板中置 USB-C（`front_depth = 17.40 mm`，50/50 U 型开口零薄壁桥），将 2.0 寸 `320×240` `ST7789V` 4:3 IPS 彩屏（零剪板直装）、`8.80 mm` 深导向 `K2/K3/K4` 微按键（`+1.00 mm` 凸出）、复古 3.5" 软驱位凯华 Choc V1 矮轴（**加厚 `4.00 mm` 键帽 `+3.00 mm` 凸出，满压 `2.80 mm` 触底仍凸出 `+0.20 mm` 绝不内陷**）、54×56 mm 载板、右侧一体滑槽拇指电源拨片（`0.28 mm` 微旷量 + 载板边双内压止位）与 `Ø7.0 mm` 防误触凹坑防旋转复位键（`4.6×3.8 mm` 键槽柱、宽平砧头对正 `RSW1`）**100% 集成于单片 `mac_front` 电子基准内**，搭配 9 颗环绕式 `SK6812MINI-E` 彩虹灯珠 + `AO3401A` 硬件零漏电断电开关，以及**直接复用 Sofle 备件的 `4 颗 M2 × 6 mm` 90° KM 沉头螺丝 + `2 颗 M2 × 12 × Φ3.0 mm` 圆双通铜柱**（配 5 处 `45°` 导角台阶企口对齐）。
- **主机 6 颗隐藏磁铁 + 免拆双角度悬浮拱桥支架**：支持 `0°` 经典直立 / 竖直铁面壁挂、`-30°` 后仰桌面终端、`-23.7°` 顺手宏键盘三种使用形态；全部 6 处主机磁铁盲孔朝内开口（背部 4 孔带 `45°` 水滴顶），**零打印暂停**。
- **紧凑独立防穿刺立放电池仓**：平印 `1.20 mm` 实心 PETG 隔板（`63.40 × 53.20 × 1.20 mm`）位于 `shield_y0 = 20.80 mm`，距实测 ProMicro 背面排针尾保留 `1.40 mm` 刚性物理隔离；专精适配 **`603450`（1200 mAh）/ `604050`（1500 mAh）/ `704050`（1800 mAh）** 立放锂电（含保护板 `≤ 40.5 × 54.0 × 7.5 mm`，已按 `704050` 实模验证），全套 11 个可打印零件通过 **11/11 水密单实体检查**（`0` 处意外 `<0.60 mm` 薄壁、`0.00 mm²` 底座 `>45°` 悬垂）、**BambuStudio CLI 14/14（多色）+ 12/12（单色）全流形复核** 与 **Blender BVH 95/95 静/动态零干涉复核（`failed = 0`）**。
- **FW 2.5.0 · 22 套高清像素舞台主题 + OLED 对等遥测三进度条 + 实时 Sofle 键位映射**：
  - **开机/唤醒过场与 8 套全彩 7 秒里程碑彩蛋**：1984 经典麦金塔 `3.6 s` 开机 / `1.05 s` 浅睡唤醒过场，每千键自动触发全屏高清彩蛋；
  - `Page 0 (DASH)`：大号 WPM、24 柱实时波形、NVS 累计按键、键盘 RGB 详情/功率档及休眠/主题/OLED 进度条；
  - `Page 1 (PET)`：**22 套全彩高清主题**（含经典 10 套麦金塔/宠物/特效 + 11 套 OLED 同源高清升级 + **#22 RX-0 独角兽高达三机体变形与神圣结晶体**），支持全主题实时按键/修饰键反馈、`RAND / SEQ / LOCK` 轮播与底栏三进度条 HUD；
  - `Page 2 (SOFLE MAP)`：4 行 Sofle 实时键位映射矩阵 + 左右半手迷你 OLED 实时镜像 + 键盘 RGB 与双进度条；
  - `Page 3 (VIBE)`：Vibe Coding AI Agent 状态大屏（支持 `W25Q128JV` 16 MB 外置 Flash 烧录 16 px GB2312 中文字库，实时显示 Antigravity / Claude Code / Codex 任务进度与顶部不遮挡 Toast）；
  - **机身 4 组双键组合**：`SW2+SW3` 切彩虹环效、`SW3+SW4` 切 USB/BLE、`SW2+SW4` 上一套主题、`SW1+SW4` 切换 `RAND / SEQ / LOCK` 轮播模式。
- **USB / 电池双态智能电源与灯光策略**：插 USB 高刷流畅显示 + 全灯环彩虹氛围；纯电池供电 5–15 分钟阶梯浅休眠、1 小时深休眠（System OFF + 硬件按键唤醒），断开 USB 后默认仅单颗低亮状态灯并在按键/通知时短暂亮起。

![三姿态桌面实景：左 0° 直立，中 30° 桌面终端，右 23.7° 微宏键盘](./renders/04_mac_three_poses.png)

## 硬件与固件效果一览

| PCBA Rev 2.2.1 哑光黑沉金双面真实渲染（37 元件 · 9× SK6812MINI-E） | FW 2.5.0 · 22 套高清屏幕主题与 RX-0 独角兽预览 |
| :---: | :---: |
| ![PCBA 双面渲染](./renders/10_pcb_dual_showcase.png) | ![FW 2.5.0 屏幕预览](./firmware/dongle_screen_preview.png) |

## Bambu Lab X2D 切片工程（两套开箱即打方案）

![Bambu Lab X2D 双方案排版总览](./renders/13_bambu_x2d_plates.png)

- **AMS 多色 + PLA 异料支撑版（主推）**：[`sofle_dongle_v1_bambu_plated.3mf`](./sofle_dongle_v1_bambu_plated.3mf)（4 盘，**14/14 流形通过**：第 1 盘半透磨砂 PETG 前/后壳**均同向正立打印** + 右喷嘴 PLA 零间隙支撑；第 2 盘四色 AMS 配件含双色悬浮拱桥、工程橙防穿刺隔板、加厚三色软驱键帽与四色彩虹铭牌，全盘 0 支撑；第 3 盘独立 `0.6 mm` 透明 PETG 护屏片；第 4 盘可选 1984 经典不透明正立双拼壳，前壳仅 5 层水平横纹换色）。
- **单色极简同料版**：[`sofle_dongle_v1_bambu_mono.3mf`](./sofle_dongle_v1_bambu_mono.3mf)（2 盘，**12/12 流形通过**：第 1 盘 11 件单色一盘通打、前/后壳同向正立、关闭擦料塔、同料 0.2 mm 易拆树状支撑；第 2 盘独立 `0.6 mm` 护屏片）。
- 全部 11 个水密单实体模型亦同步提供原始 [`out/step/`](./out/step/) 与 [`out/stl/`](./out/stl/)。

## 快速上手导航

| 阶段 | 推荐入口 | 说明 |
| :--- | :--- | :--- |
| **1. 端到端搭建手册** | [INSTALL_GUIDE.md](./INSTALL_GUIDE.md) · [交互式离线网页指南](./docs/dongle_install_guide.html) | 按物料清点 → 3D 打印 → 焊接冷检 → 1 拖 2 刷机 → 磁铁组装 → Vibe Bridge 联调全流程勾选推进 |
| **2. 完整工程白皮书** | [DONGLE_GUIDE.md](./DONGLE_GUIDE.md) | 外观结构、电池仓净空、24 脚引脚映射、完整 BOM、95 项 BVH 干涉验证与续航测算 |
| **3. PCB 与焊接工作台** | [pcb/DESIGN_SPEC.md](./pcb/DESIGN_SPEC.md) · [交互式焊接向导](./pcb/docs/soldering_guide.html) | Rev 2.2.1 原理图/走线真源、嘉立创采购 BOM/CPL、1:1 实板图层分步高亮焊接 |
| **4. 1 拖 2 固件与编译** | [firmware/README.md](./firmware/README.md) · [firmware/out/](./firmware/out/) | 预编译 4 份 `.uf2`（接收器 + 左手从机 + 右手从机 + 配对重置）与本地 Docker 一键编译脚本（**老版 `0.6.0` Bootloader 需先升级至 `0.11.0`**） |
| **5. macOS Vibe Bridge** | [host/vibe_bridge/README.md](./host/vibe_bridge/README.md) | USB/BLE 双通道 AI Agent 状态聚合守护进程 + W25Q128 GB2312 中文字库串口烧录工具 |

## 仓库目录结构

```text
sofle-dongle/
├── README.md                          # 项目总览
├── DONGLE_GUIDE.md                    # 完整工程设计手册
├── INSTALL_GUIDE.md                   # 端到端实操搭建与联调指南
├── sofle_dongle_v1_bambu_plated.3mf   # Bambu X2D + AMS 多色与 PLA 异料支撑 4 盘工程
├── sofle_dongle_v1_bambu_mono.3mf     # Bambu X2D 单色同料支撑 2 盘极速工程
├── docs/
│   ├── dongle_install_guide.html      # 独立离线交互式搭建指南网页
│   └── design/                        # 原始架构规格与实施计划档案
├── src/                               # build123d 参数化外壳与底座源码
├── scripts/                           # CAD 导出、3MF 打包、Blender BVH 校验与渲染、文档生成脚本
├── reference/                         # Bambu Lab X2D 切片项目模板配置
├── out/
│   ├── step/                          # 11 个水密单实体 STEP 模型（推荐优先导入切片）
│   ├── stl/                           # 11 个水密单实体 STL 模型
│   ├── dongle_interference_report.md  # Blender 95/95 静/动态 BVH 零干涉验证报告
│   └── dongle_manifest.json           # 几何尺寸与零件清单真源
├── renders/                           # 13 张外观、剖面、X 光、PCBA 微距与排版总览图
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
uv run python scripts/build_dongle.py            # 导出 11 个 STEP/STL + 22 个硬件参考网格
uv run python scripts/build_dongle_bambu_3mf.py  # 生成 AMS 多色异料版与单色版两份 3MF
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
