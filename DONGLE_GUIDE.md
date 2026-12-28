# Sofle-Dongle v1（Mini Macintosh 128K 彩屏版）完整工程与搭建手册

本手册对应独立仓库 `zomosky/sofle-dongle` 的 **Rev 2.2.1 哑光黑沉金载板（9 颗 Sofle 同款 SK6812MINI-E 360° 彩虹环 + AO3401A 硬件断电 + 0 DRC）**、**大净空升级壳体（`71.6 × 42.3 × 65.6 mm` · 人体工学拇指拨片 + 裸指直按防误触复位键 · 90/90 BVH 零干涉）** 与 **FW 2.5.0 1 拖 2 完整固件**。核心硬件采用 **ProMicro nRF52840 + 2.0" `ST7789V` 4:3 全彩 IPS（`GMT020-02-8P` `62.0×37.1 mm` 零剪板直装）+ Winbond `W25Q128JVSIQ` 16 MB 外置 Flash + 扩容防穿刺电池仓（兼容 `603450` `1200 mAh` 至 `804050` `2000 mAh`）+ 凯华 Choc V1 矮轴 + 3 颗微动 + 方案 B 流线镂空悬浮拱桥磁吸支架**。

![Sofle-Dongle v1 Mini Macintosh 128K 半透磨砂 PETG 外观实景渲染](./renders/01_mac_front_hero.png)

![Sofle-Dongle v1 Rev 2.2.1 全 37 元件 PCBA 双面真实渲染（9 颗 SK6812MINI-E 彩虹环）](./renders/10_pcb_dual_showcase.png)

---

## 目录

1. [工程文件速览](#1-工程文件速览)
2. [工业设计与多形态磁吸结构（方案 B）](#2-工业设计与多形态磁吸结构方案-b)
3. [电子架构、全 37 元件 PCBA 与嘉立创打样](#3-电子架构全-37-元件-pcba-与嘉立创打样)
4. [完整物料采购清单（BOM 与五金辅材）](#4-完整物料采购清单bom-与五金辅材)
5. [3D 打印指南（Bambu X2D 全部 11 款 / 12 件）](#5-3d-打印指南bambu-x2d-全部-11-款--12-件)
6. [PCB 分步焊接、剪脚规范与上电前必检](#6-pcb-分步焊接剪脚规范与上电前必检)
7. [整机防穿刺组装顺序与磁铁极性规范](#7-整机防穿刺组装顺序与磁铁极性规范)
8. [ZMK 固件、双模休眠与 Vibe Coding 交互](#8-zmk-固件双模休眠与-vibe-coding-交互)
9. [续航估算与数字验证边界说明](#9-续航估算与数字验证边界说明)

---

## 1. 工程文件速览

| 模块 | 关键文件 / 目录 | 说明 |
| :--- | :--- | :--- |
| **嘉立创EDA实时工程** | `Sofle-Dongle-v1-Mac`（`pcb/eda_scripts/push_dongle_to_easyeda.py`） | Rev 2.2.1：37 元件 · 33/33 实体官方 3D 模型（含 9× `SK6812MINI-E`、`AO3401A` 与 ProMicro STEP）· 33/33 网络 · **0 DRC / 0 飞线 / 0 网表差** |
| **PCB 设计规格书** | [pcb/DESIGN_SPEC.md](./pcb/DESIGN_SPEC.md) | 2 层板 `54.0 × 56.0 mm` 布局、完整 24 脚引脚映射与 9 灯彩虹环 + `AO3401A` 断电设计 |
| **PCB 采购与贴片清单** | [Sofle-Dongle-v1_Procurement_BOM.csv](./pcb/manufacture/Sofle-Dongle-v1_Procurement_BOM.csv) · [CPL.csv](./pcb/manufacture/Sofle-Dongle-v1_CPL.csv) | 全量 LCSC 官方料号与贴片坐标 |
| **交互式焊接向导** | [pcb/docs/soldering_guide.html](./pcb/docs/soldering_guide.html) | 浏览器离线打开的三栏交互式焊接工作台（含 Rev 2.2.1 9× `SK6812MINI-E` 极性/控温、`AO3401A`、`PAD_MCU_BPLUS` 与 1:1 实板图层） |
| **实板走线数据真源** | [sofle_dongle_v1_spec.json](./pcb/spec/sofle_dongle_v1_spec.json) · [routed_layout.json](./pcb/spec/routed_layout.json) | 37 元件、139 焊盘、598 条走线段、124 颗过孔机器可读真源 |
| **外壳与磁吸底座 3D 模型** | [sofle_dongle_v1_bambu_plated.3mf](./sofle_dongle_v1_bambu_plated.3mf) · [sofle_dongle_v1_bambu_mono.3mf](./sofle_dongle_v1_bambu_mono.3mf) · [out/step/](./out/step/) · [stl/](./out/stl/) | **双击直进 Bambu Studio 的 X2D 双方案工程**（AMS 多色+PLA 异料支撑 4 盘版 & 单色同料 2 盘版）+ 11 个全水密 STEP / STL 零件（直接适配 Rev 2.2.1 主板） |
| **90 项静/动态干涉报告** | [dongle_interference_report.md](./out/dongle_interference_report.md) | Blender BVH **90/90 全部 PASS**（`failed = 0`，含 9× `SK6812MINI-E`、`AO3401A`、未剪 3.8 mm 排针脚、拇指电源拨片内压止位、裸指复位键 360° 全行程、`804050` 电池仓及全按键动态检查） |
| **参数化 CAD 与渲染源码** | [src/dongle_config.py](./src/dongle_config.py) · [src/dongle_case.py](./src/dongle_case.py) · [scripts/blender_pcb_models.py](./scripts/blender_pcb_models.py) | build123d 外壳建模 + Blender 37 元件真实 PBR 渲染管线 |
| **ZMK 预编译固件（Rev 2.2.1 / FW 2.5.0 全套）** | [sofle_v21_dongle_studio.uf2](./firmware/out/sofle_v21_dongle_studio.uf2) · [left_periph](./firmware/out/sofle_v21_left_periph.uf2) · [right_periph](./firmware/out/sofle_v21_right_periph.uf2) · [settings_reset](./firmware/out/sofle_v21_settings_reset.uf2) | **Rev 2.2.1 / FW 2.5.0 全功能合体实编就绪**（完整保留 Sofle 20 套竖屏 OLED 含 8 套 3D + 8 套 7s 彩蛋 + 50 FPS RGB + 方案 B 互补顶栏 + 晶振锁相 + 蓝牙 ZLI/EasyDMA 加固 + 22 套彩屏高清主题含 RX-0 独角兽三机体变形 + OLED 对等遥测/休眠主题 OLED 三进度条 + `RAND/SEQ/LOCK` 轮播 + 4 组机身双键组合 + W25Q128 16px 中文字库 + 双通道 Vibe + 9 颗灯环 & 单灯 ECO + Studio；**老版 `0.6.0` Bootloader 须先升至 `0.11.0`**） |
| **macOS Vibe 桥接与字库烧录** | [host/vibe_bridge/](./host/vibe_bridge/)（[README.md](./host/vibe_bridge/README.md)） | USB 串口 + BLE GATT 自动切换守护进程、Antigravity / Claude Code / Codex 多 Agent 聚合、`SFNT v1` GB2312 中文字库打包与 CRC32 串口烧录器 |
| **详细工程方案档案** | [docs/design/specs/2026-12-14-sofle-dongle-design.md](./docs/design/specs/2026-12-14-sofle-dongle-design.md) | 完整需求演进、架构选型与验证日志 |

---

## 2. 工业设计与多形态磁吸结构（方案 B）

整机外观致敬 1984 **Apple Macintosh 128K**，针对市面实测 `62.0 × 37.1 mm` 的 `GMT020-02-8P` 2.0" 彩屏模块与高排针/未剪焊脚做**零剪板、大净空**适配，定版三围为 **`71.6 W × 42.3 D × 65.6 H mm`**（较初版左右各加宽 `2.0 mm`、前屏↔载板堆叠加厚 `2.5 mm`、后主控与焊脚仓加厚 `3.0 mm`），选用**半透磨砂 PETG** 成型外壳——上额与左右侧翼 5 颗反贴 `SK6812MINI-E` 柔光穿透半透壳形成 360° 彩虹光环，同时下巴 4 颗朝前透光，即使换成不透光外壳也能从正面缝隙清楚看到灯效。右侧壁同步升级为**倒角拇指凹槽防脱电源拨片**（带内压止位护开关）与 **`Φ10 mm` 防误触凹坑 + `Φ5.6 mm` 裸指直按复位键**（免戳针即可清脆单击/双击进 UF2）。

### 2.1 一底座双角度 + 0.5 秒快拆直立/壁挂

为避免多套独立底座繁琐收纳，采用**方案 B（主机 6 颗隐藏磁铁 + 1 个同色半透磨砂“流线镂空悬浮拱桥”免拆免翻双角度磁吸支架 `mac_mag_wedge`）**：

- **形态 1 · `0°` 经典直立 / 竖直铁面壁挂**：拔下磁吸支架后，主机底脚 2 颗 `Φ6×2 mm` 磁铁稳定吸桌；背部两侧立柱内藏的 4 颗 `Φ6×2 mm` 盲孔磁铁可直接吸附于显示器金属支架、机箱侧板或桌面理线架；
- **形态 2 · `30°` 后仰桌面小终端（屏幕 `60°` 黄金视仰角）**：将流线镂空拱桥支架磁吸贴合机身背部，主机底脚与双拱后跟严格共面着地（双点支撑跨度 `30 mm`，整机重心落于支撑面内）；正面几乎隐形，呈现轻盈悬浮感；
- **形态 3 · `25.2°` Stream-Deck 微宏键盘**：**无需拔下或翻转支架**，直接向后倾倒令双侧拱桥 `50 mm` 平直脊背着地，即切换为顺手高频敲击的微宏控制台。

![三姿态桌面实景：左 0° 经典直立，中 30° 后仰小终端，右 25.2° 微宏键盘](./renders/04_mac_three_poses.png)

![方案 B 磁吸楔形底座侧视接地验证：形态 2 双点共面着地与形态 3 平直脊背着地](./renders/09_wedge_side_profile.png)

![背部 3/4 视角：封闭散热百叶纹理、左侧 USB-C 避让仓与侧柱 4 颗半透隐藏磁铁位](./renders/02_mac_rear_louvers.png)

### 2.2 内部空间堆叠与防穿刺安全设计

机身内部沿前后（`-Y → +Y`）划分为四个清晰功能层：
1. **显示与操控前层**：`1.50 mm` 透明/茶色亚克力护屏（与 Sofle 主键盘同厚，通用易买）→ `2.0"` `ST7789V` 4:3 IPS 模组 → 软驱位凯华 Choc V1 矮轴与左下 3 颗胶囊微按键；
2. **垂直载板层**：`54.0 × 56.0 × 1.60 mm` 主 PCB（底部 2 颗 M2 柱双向夹持锁紧）；
3. **主控与外置 Flash 层**：水平横置 `ProMicro nRF52840` + 右侧 `W25Q128JVSIQ` 16 MB Flash + 9 颗 `SK6812MINI-E` 彩虹灯环与 `AO3401A` 断电管 + 右侧 ALPS 开关与侧按复位键；
4. **扩容独立防穿刺电池仓（实测兼容 `1200 mAh` 直至 `2000 mAh`）**：平印 `1.20 mm` 实心 PETG 隔板（`mac_battery_shield`，`66.2 × 55.4 × 1.2 mm`）插入后壳双侧滑槽，将背面 24 根主控未剪排针尖端（`3.8 mm` 针尾，净距 `2.20 mm`）与后壁立放锂电池彻底物理隔离。壳体加宽加厚后，电池仓有效净空扩展至 **`44.45 mm 宽（背柱磁铁间距，M2 柱区通道 ≥ 41.88 mm）× 56.80 mm 高 × 9.10–12.90 mm 深`**：除轻松容纳常规 `603450`（1200 mAh）外，**已按最严苛 `804050`（`40×50×8.2 mm + 3.0 mm` 保护板，`2000 mAh`）通过 90/90 零干涉 BVH 验证**，可直接按需选用 **`603450`（1200 mAh）/ `604050`（1500 mAh）/ `704050`（1800 mAh）/ `804050`（2000 mAh）/ `803450`（1800 mAh）**，隔板右上保留 **`7.6 × 6.5 mm`** 专用硅胶线过槽直通 `CN1`。

| Y-Z 中线纵剖面（屏幕 → PCB → 主控 → 隔板 → 电池） | X-Y 水平横剖面（USB-C 插拔与侧壁净空） |
| :---: | :---: |
| ![Y-Z 纵剖面](./renders/05_section_yz_stackup.png) | ![X-Y 横剖面](./renders/06_section_xy_usbc_battery.png) |

![半透明 X 光透视：全 37 元件 PCBA、立放锂电池、防穿刺隔板与主机 6 颗隐藏磁铁](./renders/07_xray_internals_3q.png)

---

## 3. 电子架构、全 37 元件 PCBA 与嘉立创打样

### 3.1 PCBA 正面与背面真实结构全览

- **正面（`+Z`）**：右置 8P `J_LCD` 排针承载 `GMT020-02-8P` 2.0" `320×240` 4:3 IPS 彩屏（有效画面 `40.80 × 30.60 mm`）；下巴右侧为凯华 Choc V1 矮轴，左侧呈“上 2 下 1”布置 3 颗 `C26638` 贴片微动；上额 3 颗与左右侧翼 2 颗共 5 颗反贴 `SK6812MINI-E` 焊于正面（向后透射半透 CRT 穹顶与侧壁），下巴 4 颗从背面反贴的 `SK6812MINI-E` 发光面直接齐平朝前透出彩虹光。
- **背面（`-Z`）**：完整排布核心底层器件——水平横置 `U1 ProMicro nRF52840`、右侧 `U2 W25Q128JVSIQ`（SOIC-8 208mil 16 MB SPI Flash）配 `R_FL_CS`/`C4`、上沿 `Q_RGB`（`AO3401A` 零漏电硬件断电 MOSFET）配 `R_RGB_PU`/`R_RGB_DIN`/`C5`/`C6`、右沿 `SW_PWR`（ALPS 原装侧拨开关）与 `RSW1`（常见侧按复位键 `C136662`）、`CN1`（`1.25 mm` 间距 `1.85 mm` 超薄电池座）、`SW1` 凯华 Choc 热插拔轴座、下巴 4 颗反贴 `SK6812MINI-E`（`LED3..LED6`）、`J_EXP` 内部 8P 扩展排针（`Pin 5` 由 `LED9 DOUT` 经 `R_LED_EXP` 级联）、背光电阻 `R_BL1/R_BL2`、`JP_BAT_RAW` 默认断开跳线及 `PAD_MCU_BPLUS` 开关后安全供电焊盘。

![PCBA 正面双对照真实渲染：左为装屏成品，右为卸屏裸板走线、9 颗 SK6812MINI-E 彩虹环与丝印](./renders/11_pcb_front_detail.png)

![PCBA 背面全底层元件高清微距真实渲染（含 9 颗 SK6812MINI-E 与 Q_RGB AO3401A）](./renders/12_pcb_rear_detail.png)

![开后壳装配实景：全 37 元件背面 PCBA 装入半透磨砂前壳内部效果](./renders/08_rear_open_electronics.png)

### 3.2 关键硬件设计要点

1. **共享 `24 MHz SPI3` 双外设总线**：`ST7789V`（`CS0 = P1.13`）与 `W25Q128JVSIQ`（`CS1 = P0.31`）共用 `P0.20 (SCK)`、`P0.17 (MOSI)` 与 `P0.06 (MISO)`；`U2 /CS` 硬件配置 `10 kΩ` 上拉电阻 `R_FL_CS`，防止开机或刷屏期间误选 Flash；两者统一挂接 `EXT_POWER (P0.13)`，纯电池深度休眠时彻底切断外设静态功耗。
2. **开启 `300 mA` 快充（短接主控背面 `▲ BOOST`）与 13 孔 `B- / B+` 对齐说明**：
   - **`300 mA` 快充（当前启用配置）**：本机配 `704050` 1800 mAh 电芯（`> 500 mAh`）与**原装 ALPS `SSSS811101`（`C109335`，额定 `300 mA`）** 电源开关，可安全短接主控背面 `RST / VCC` 旁的 **`▲ BOOST`** 双焊盘开启 **`300 mA`** 快充（充满 `1800 mAh` 约 `6.5–7.5 h`）。**务必在把 `U1` 焊上载板排针之前完成短接**（焊上载板后主控背面紧贴载板无法再伸入烙铁！），满流充电时避免高频带载反复拨动开关；仅当改用 `< 500 mAh` 小电芯、非原装 `50 mA` 开关（或正版 `500 mA` nice!nano v2）时才保持 `BOOST` 断开维持默认 `100 mA`。
   - **13 孔 ProMicro `B- / B+` 是干什么的**：实购 `捷兴泰电子 · Promicro NRF52840`（`33.00 × 17.78 mm`）每侧 13 孔，最靠 USB-C 的第 1 对孔 `B- / B+` 为 3.7V 锂电池专用充放电正负极（板上 `B+` 与 `RAW` 均为 `BATTERY+`，`B-` 为 `GND`）。采用载板 `SW_PWR` 电源开关方案时，锂电池走 `CN1/PAD_BPLUS → SW_PWR → JP_BAT_RAW → RAW (Pin 24)`，所以 **第 1 对孔 `B-/B+` 不插排针、直接留空悬空即可**，仅切 `2×12P` 排针焊在第 2～13 孔（`006 ↔ Pin 1`、`RAW ↔ Pin 24`）；仅当非标板 `RAW ≠ B+` 时才从 `PAD_MCU_BPLUS` 飞线到这个 `B+` 孔。
3. **嘉立创 PCB 下单参数**：
   - 层数：**2 层板** · 尺寸 **`54.0 × 56.0 mm`** · 板厚 **`1.60 mm`** · 铜厚 **`1 oz`**
   - 表面工艺：**沉金（ENIG）**（强烈推荐，贴片 `W25Q128` 与 `0603` 焊盘更平整，透过半透壳也更具质感）
   - 阻焊颜色：**哑光黑**（推荐，搭配沉金焊盘与半透磨砂外壳更具高级感）或经典绿油 · 数量：**5 片**（满足嘉立创免费工艺规则）
   - 导出前在嘉立创EDA专业版打开 `Sofle-Dongle-v1-Mac` 工程，若 DRC 提示 1 条“网表错误（导入更新）”，点击 `导入更新 → 应用修改` 清零缓存后即可直接导出 Gerber。

> 完整 24 脚 GPIO 引脚映射与 DFM 数据见 [pcb/DESIGN_SPEC.md](./pcb/DESIGN_SPEC.md)。

---

## 4. 完整物料采购清单（BOM 与五金辅材）

### 4.1 电子元器件 BOM（制作 1 台 Dongle，★ 表示与 Sofle 键盘共用备件）

| 类别 | 位号 | 型号 / 规格 | 立创编号 / 渠道 | 单台数量 | 采购与焊接备注 |
| :--- | :--- | :--- | :---: | :---: | :--- |
| **主控** ★ | `U1` | ProMicro nRF52840（捷兴泰 13P/侧，兼容 nice!nano v2） | 淘宝（捷兴泰 / Nologo） | 1 | 仅切 `2×12P` 排针焊在第 2～13 孔（`006 ↔ Pin 1`、`RAW ↔ Pin 24`），第 1 对孔 `B-/B+` 留空悬空；确认 `RAW ↔ B+` 0 Ω 导通；**焊排针前先短接主控背面 `RST/VCC` 旁 `▲ BOOST` 开启 `300 mA` 快充**（`704050` + 原装 ALPS 300 mA；仅 `<500 mAh` 电芯或 50 mA 开关维持 `100 mA`） |
| **2.0" 彩屏** | `J_LCD` | 2.0" `ST7789V` `320×240` 4:3 IPS SPI 8P（**`GMT020-02-8P` 蓝板 `62.0×37.1 mm`，选不焊针**） | 淘宝（金逸晨 / 中景园） | 1 | **核对 8 脚线序**：`GND-VCC-SCL-SDA-RST-DC-CS-BL`；直接用附带标准 `2.54 mm` 排针直焊，**零剪板零改壳** |
| **16 MB Flash** | `U2` | Winbond `W25Q128JVSIQ`（SOIC-8 208mil） | **`C97521`** | 1 | 建议备 2 颗；注意 Pin 1 圆点朝向丝印标记 |
| **矮轴热插拔座** | `SW1` | 凯华 Choc V1 热插拔轴座 `CPG135001S30` | **`C5333465`** | 1 | 配 1 颗凯华 Choc V1 矮轴（红/茶/银轴均可，建议段落茶轴更有软驱弹出手感） |
| **贴片微动** | `SW2..SW4` | `3×4×2 mm` 贴片轻触开关 | **`C26638`** | 3 | 建议买 10 颗备用 |
| **360° 彩虹灯环** ★ | `LED1..LED9` | **OPSCO `SK6812MINI-E`** 反贴寻址 RGB（**与 Sofle 主键盘完全同款！**） | **`C5149201`** | **9** | 上额/侧翼 5 颗焊正面照亮半透壳 + 下巴 4 颗焊背面照亮正面缝隙；注意官方封装 **`Pin 1 (斜角脚) = GND`**，手焊 `≤ 280–300 °C` 控温（同 Sofle 手法） |
| **RGB 断电开关** | `Q_RGB` | **P-MOSFET `AO3401A`**（SOT-23，-30V / -4A） | **`C15127`** | **1** | 由 `P1.04` 独立硬件断电，关灯静态漏电 **`0.000 mA`**（不影响彩屏独立开启）；ZMK 设 `BRT_MAX=40` 保护 `300 mA` 电源开关 |
| **电源开关** ★ | `SW_PWR` | 原装 **ALPS `SSSS811101`** 侧拨开关（`300 mA`） | **`C109335`** | 1 | 官方封装含 4 个 GND 固定耳与非对称三脚（向上 ON / 向下 OFF） |
| **侧按复位开关** | `RSW1` | 常见卧贴侧按轻触开关 `K2-1114SA-A4SW-06`（`4.8×3.5×1.65 mm`） | **`C136662`** | 1 | 卧贴侧按开关，按键柱朝右侧复位孔且留有 0.25 mm 防预压间隙 |
| **超薄电池座** ★ | `CN1` | 长江 `A1254WR-S-2P`（高 `1.85 mm`） | **`C272975`** | 1 | 官方封装含 `MP1/MP2` 固定耳；裸线直焊 `PAD_B+/B-` 同样经 `SW_PWR` 总开关控制 |
| **8P 扩展排针** | `J_EXP` | `2×4P 2.54 mm` 贴片排针（可选） | `C9900022998` | 1 | 移至中下区 `(21.0, 20.2)`，默认封闭空焊（DNP） |
| **贴片电阻** | `R_RGB_PU` / `R_BL2` | `0603 100 kΩ ±1%`（`AO3401A` 栅极上拉 + 背光下拉） | **`C25803`** | **2** | `R_RGB_PU` 保证开机/休眠严格关断灯环 |
| | `R_RGB_DIN` / `R_LED_EXP` ★ | `0603 330 Ω ±1%`（SK6812 数据阻尼 + 扩展口保护） | **`C23138`** | **2** | 与 Sofle 灯带串阻同款（`R_LED_EXP` 默认空焊） |
| | `R_FL_CS` | `0603 10 kΩ ±1%`（W25Q128 `/CS` 上拉） | `C25804` | 1 | 必焊 |
| | `R_BL1` | `0603 100 Ω ±1%`（ST7789 背光 PWM 阻尼） | `C22775` | 1 | 必焊 |
| **贴片电容** ★ | `C1` / `C2..C6` | `0805 10 µF`（`C15850`）×1 + `0603 100 nF`（`C14663`）×**5** | `C15850` / `C14663` | **1 + 5** | 主控滤波 + LCD/Flash 去耦 + **`C5/C6` 彩虹灯环双端本地去耦** |

### 4.2 外壳五金、电池与辅材（制作 1 台 Dongle）

| 物料 | 规格 | 数量 | 说明 |
| :--- | :--- | :---: | :--- |
| **锂聚合物电池** | **`603450`（1200 mAh）** / **`604050`（1500 mAh）** / **`704050`（1800 mAh）** / **`804050`（2000 mAh）**（带保护板，**含保护板实测需 ≤ `40.5 × 54.5 × 8.5 mm`**） | 1 | 扩容电池仓净空 `44.45 × 56.80 × 9.1–12.9 mm`（已按 `804050` `2000 mAh` 实模通过 90/90 干涉验证）；改接 `A1254H-2P` 或直焊 `PAD_B+/B-` |
| **钕磁铁** ★ | **`Φ6 × 2 mm`** 圆形 N52 强磁 | **10 颗** | 主机底座 2 颗 + 主机背部侧柱盲孔 4 颗 + 磁吸楔形底座 4 颗（与 Sofle 备件完全通用） |
| **M2 装配螺丝** | **`M2 × 6 mm`** 或 `M2 × 8 mm` 自攻/机丝螺丝 | 2 颗 | 从后壳下沿锁入，经 PCB `MH1/MH2` 固定至前壳热熔/自攻柱 |
| **亚克力护屏** ★ | **`44 × 34 × 1.5 mm`**（四角 `R2`，全整数好定制）透明或浅茶色 | 1 片 | **与 Sofle 主键盘同为标准 `1.5 mm` 亚克力**（极易采购/同店定制），从前壳内侧落入沉台，距屏幕玻璃留 `0.40 mm` 气隙 |
| **矮轴体** | 凯华 Choc V1 矮轴 | 1 颗 | 装于 `SW1` 软驱位 |
| **绝缘与辅材** | Kapton 高温绝缘胶带、薄双面胶/泡棉、401 胶（固定磁铁） | 若干 | 贴于 2.0" 屏幕背面防止与主控正面剪短焊点短路 |

---

## 5. 3D 打印指南（Bambu X2D 全部 11 款 / 12 件）

优先直接双击打开已摆好盘的 Bambu Lab X2D 切片工程：**AMS 多色 + PLA 异料支撑版** [**`sofle_dongle_v1_bambu_plated.3mf`**](./sofle_dongle_v1_bambu_plated.3mf)（4 盘，14/14 流形通过）或 **单色同料极速版** [**`sofle_dongle_v1_bambu_mono.3mf`**](./sofle_dongle_v1_bambu_mono.3mf)（2 盘，12/12 流形通过），亦可在 Bambu Studio 手动导入 [out/step/](./out/step/) 或 [stl/](./out/stl/)。全部 12 件（11 款模型，其中 `mac_chin_k23` 打印 2 颗、含 `0.6 mm` 透明护屏片）均为 **100% 水密单实体、零打印暂停** 设计：

![Bambu Lab X2D 双方案打印排版总览](./renders/13_bambu_x2d_plates.png)

| 序号 | 文件名 | 尺寸 (mm) | 推荐耗材 | 打印摆放与支撑建议 |
| :---: | :--- | :---: | :--- | :--- |
| 1 | `mac_front.step` | `71.60 × 15.98 × 65.80` | **半透磨砂自然色 PETG** | 正面 CRT 面板朝下贴床，大净空容纳完整 `62.0×37.1 mm` 屏与标准排针，内部最薄结构壁厚 `≥ 0.95 mm` |
| 2 | `mac_back.step` | `71.60 × 27.30 × 65.80` | **半透磨砂自然色 PETG** | 背壁朝下或自动排布；**6 处隐藏磁铁槽朝内开口，无需暂停嵌磁**，电池仓可塞至 `804050`（2000 mAh） |
| 3 | `mac_battery_shield.step` | `66.20 × 55.40 × 1.20` | **PETG（亮橙或自然色）** | **必须平躺贴床打印（零支撑）**，保证贴近锂电池一侧光滑如镜、无层纹毛刺 |
| 4 | `mac_mag_wedge.step` | `62.00 × 51.57 × 14.34` | **半透磨砂自然色 PETG（与机身同色）或复古米白** | **51.6 mm 双拱脊背平面贴床直打，全程零支撑**；镂空悬浮拱桥减重 >55%，建议 4 层墙提升刚性 |
| 5 | `mac_floppy_choc_keycap.step` | `17.00 × 8.60 × 9.10` | 复古米白 PETG / PLA+ | 键帽顶面朝下或斜 45° 打印，匹配加厚前壳行程，保证 Choc 双插脚尺寸精准 |
| 6 | `mac_chin_k23.step` | `6.40 × 4.80 × 11.50` | 深灰 1 颗 + 活力橙 1 颗 | **打印 2 颗**（K2/K3），顶面朝下直打，零支撑 |
| 7 | `mac_chin_k4.step` | `13.40 × 4.80 × 11.50` | 深灰 PETG / PLA+ | 顶面朝下直打，零支撑 |
| 8 | `mac_badge_inlay.step` | `3.95 × 4.75 × 0.60` | 撞色橙/多色 AMS | 平放直打（`0.12 mm` 层高），嵌粘于左下角经典麦金塔铭牌位 |
| 9 | `mac_power_slider.step` | `7.60 × 8.00 × 4.60` | 活力橙 PETG / ASA | 平面贴床零支撑直打；3 条防滑拇指棱 + 防脱 T 翼 + 内压止位保护 ALPS 开关 |
| 10 | `mac_reset_pin.step` | `7.60 × 7.60 × 5.10` | 深灰 PETG / ASA | `Φ5.6 mm` 指压面朝下贴床零支撑直打；`45°` 自支撑锥面 + `0.80 mm` 加厚防脱凸缘 + 360° 轴对称顶针，落入 `Φ10 mm` 凹坑免戳针裸指直按 |
| 11 | `mac_petg_lens_0p6mm.step` | `44.00 × 34.00 × 0.60` | **高透自然色 PETG** | 首版替代亚克力：光滑 PEI 板平躺直打、关风扇 + `0.10–0.12 mm` 100% 同向直线慢打 |

- **半透磨砂 PETG 切片技巧（0.4 mm 喷嘴）**：层高 `0.16 mm`（外观件开可变层高更润泽），墙数 `3` 层，填充 `15% Gyroid`（兼顾导光雾面扩散均匀度与壳体刚性），关闭风扇或低风速 `20–30%` 提升半透质感。

---

## 6. PCB 分步焊接、剪脚规范与上电前必检

详细图文位号可同步在浏览器打开 [pcb/docs/soldering_guide.html](./pcb/docs/soldering_guide.html)：

1. **背面低矮贴片（阻容 + `Q_RGB` + `U2`）**：
   - 先焊背面全部 `0603/0805` 阻容（`R_RGB_PU 100k`、`R_RGB_DIN 330Ω`、`R_FL_CS 10k`、`R_BL1 100Ω`、`R_BL2 100k`、`C1 10µF`、`C2..C6 100nF`）与 **`Q_RGB`（`AO3401A` SOT-23 硬件断电 MOSFET）** → 再焊 `U2`（`W25Q128JVSIQ` SOIC-8，确认 Pin 1 圆点与丝印对齐）→ 焊 `CN1` 电池座（或留空直焊裸线）、`SW_PWR`（ALPS 7 脚）、`RSW1`（侧按 `C136662`）；先用万用表实测手头主控 `RAW ↔ B+` 是否 `0 Ω` 导通，导通才锡桥短接 `JP_BAT_RAW`，不通则保持 `JP_BAT_RAW` 断开改用 `PAD_MCU_BPLUS` 飞线至主控 `B+`。
2. **9 颗 Sofle 同款反贴彩虹灯珠（`LED1..LED9` = `SK6812MINI-E`，`≤ 280–300 °C` 控温！）**：
   - 先在背面焊下巴 4 颗正面透光灯（`LED3..LED6`，灯珠落入槽孔向正面发光）与 `SW1` 凯华 Choc 热插拔座；再翻至正面焊上额/侧翼 5 颗（`LED1/2/7/8/9`，灯珠落入槽孔向后透射半透壳）与 `SW2/SW3/SW4` 三颗贴片微动。**官方 `C5149201` 封装统一以斜角缺口脚为 `Pin 1 (GND)`**，务必逐颗核对后再点焊，每脚滞留 `< 2 s`。
3. **先短接背面 `▲ BOOST` (300 mA) → 焊接 13P 主控 `U1` → 强制剪脚**：
   - **焊排针前必做**：翻转 `ProMicro nRF52840` 主控背面朝上，先用锡桥短接 `RST / VCC` 旁的 **`▲ BOOST`** 双焊盘开启 **`300 mA`** 快充（`704050` 1800 mAh + 原装 ALPS `C109335` 300 mA 开关完全承受；焊上载板后主控背面紧贴载板无法再伸入烙铁！仅 `< 500 mAh` 小电芯或 50 mA 开关维持 `100 mA`）；
   - **13 孔 `B- / B+` 留空对齐**：载板背面朝你（USB-C 边在右）→ 主控芯片面朝你、Type-C 朝右齐平板边、粉色天线朝左 → 仅切 `2×12P` 2.54 mm 排针焊在第 2～13 孔（`006 ↔ Pin 1`、`RAW ↔ Pin 24`），最靠 USB-C 的第 1 对孔 `B- / B+` 留空不焊排针（仅当非标板 `RAW ≠ B+` 时才从 `PAD_MCU_BPLUS` 飞线到该 `B+` 孔）；
   - **关键安全步骤**：将**正面穿出载板的 24 根排针脚用斜口钳紧贴焊点剪短至 `≤ 0.7 mm`**，随后在 2.0" 屏幕模组背面粘贴一整条 Kapton 高温绝缘胶带，彻底杜绝与主控焊点短路。
4. **焊接 2.0" `ST7789V` 屏幕**：
   - 直接用屏幕附带的**标准 `1×8P 2.54 mm` 排针（保留原装黑色塑胶座，无需拆座或剪短！）**核对 `1:GND .. 8:BLK` 顺序完全一致后落焊至右侧 `J_LCD`，屏幕板与主载板间自然形成 `2.54 mm` 宽敞净空，完美避让背面 SMD 器件。
5. **上电前万用表冷态必检（未插电池、未插 USB）**：
   - 测 `VCC ↔ GND` 电阻：应为高阻（`> 10 kΩ`），严禁短路；
   - 测 `CN1` 引脚 1/2 及 `PAD_B+ ↔ PAD_B-`：核对电源开关 `SW_PWR` 拨至 `ON` 时 `B_RAW_POS ↔ BAT_POS ↔ U1.24 (RAW)` 导通，拨至 `OFF` 时完全断开；
   - 测 `U2.1 (/CS) ↔ VCC`：约为 `10 kΩ`（确认 `R_FL_CS` 上拉正常）；
   - **再次确认电池插头极性**与 PCB 背面 `CN1 +/-` 丝印 100% 匹配，严禁反接。

---

## 7. 整机防穿刺组装顺序与磁铁极性规范

对照下方 10 件完整爆炸图按序装机：

![Sofle-Dongle v1 10 件完整爆炸装配图](./renders/03_mac_exploded.png)

1. **粘装全部 10 颗 `Φ6×2 mm` 磁铁（务必先测极性！）**：
   - **主机底脚 2 颗**：从 `mac_back` 底部内侧磁槽压入并点少量 401 胶固定；
   - **主机背部侧柱 4 颗**：在放入电池前，从 `mac_back` 内侧左右立柱盲孔压入，**4 颗保持同一磁极朝向外皮（建议全 N 极朝外）**；
   - **楔形底座 `mac_mag_wedge` 4 颗**：先让磁铁隔着 `mac_back` 外壁自动吸附定位以确认相反极性，再一一压入底座 4 处同轴磁槽（**全 S 极朝向贴合面**），确保一次吸合即自动居中锁定。
2. **装入前壳面板件**：
   - 依次放入铭牌 `mac_badge_inlay`、亚克力护屏（内侧落入沉台）、3 颗微按键 `mac_k2/k3/k4`；将凯华 Choc 矮轴插入 PCBA 正面 `SW1`，把组装好的完整 PCBA（含 2.0" 屏幕）稳稳落入 `mac_front` 内部定位止口；右侧卡入 `mac_power_slider`（套住 ALPS 拨柄）与 `mac_reset_pin`，正面扣上软驱键帽 `mac_floppy_choc_keycap`。
3. **装入独立防穿刺电池仓与合壳**：
   - 先插 USB-C 刷入固件并完成屏幕、4 键与 9 颗彩虹灯环亮机自检；
   - 将立放 `603450` 电池用薄双面胶固定于 `mac_back` 背壁居中电池位，顶部 PCM 与 JST 线从右上引出；
   - 将**平印光滑面朝向电池**的 `1.20 mm` 防穿刺隔板 `mac_battery_shield` 沿后壳双侧滑槽滑入到底；
   - 将电池 JST 插头经隔板右上缺口插入主板 `CN1`，合上前后壳并锁紧底部 2 颗 M2 螺丝，整机完工。

---

## 8. ZMK 固件、双模休眠与 Vibe Coding 交互

### 8.1 Rev 2.2.1 全套预编译产物（回板即刷）

`firmware/out/` 下已预编译完成与 Rev 2.2.1 主板 100% 匹配的一拖二整套固件（均基于 `nice_nano@2.0.0//zmk`、Zephyr 4.1.0 本地 Docker 实编，零 C 编译警告）：

| 固件文件 | 刷入目标 | 体积 | Flash / RAM 占用 | 说明 |
| :--- | :--- | :---: | :---: | :--- |
| [`sofle_v21_dongle_studio.uf2`](./firmware/out/sofle_v21_dongle_studio.uf2) | **Sofle-Dongle 主机（Central）** | `1.3 MB` | `82.55%`（`653.8 KB / 792 KB`） / `83.99%`（`215.0 KB / 256 KB`） | **FW 2.5.0**：1984 经典麦金塔 3.6s 开机 / 1.05s 浅睡唤醒过场（20 套 OLED 缩略图 + 迷你 Sofle 套件 + 6 色彩虹进度条）+ 8 套全彩高清 7s 打字里程碑彩蛋 + **22 套 Page 1 全彩高清主题 + 全主题实时按键与修饰键反馈**（含 **#22 RX-0 独角兽高达三机体独立本体/变形与神圣光之结晶体**）+ OLED 同源遥测（NVS 累计按键 / 键盘 RGB 详情与功率档）+ 休眠/主题/OLED 三进度条 + `RAND/SEQ/LOCK` 轮播 + 4 组机身双键组合 + 顶栏细长不遮挡 Toast + 1 对 2 晶振锁相 20 套键盘 OLED/50 FPS RGB 调度器 + W25Q128 中文字库 + 双通道 Vibe + 9 颗灯环 & 单灯 ECO + 全套 BLE 稳定性/ZLI 加固 + Studio |
| [`sofle_v21_left_periph.uf2`](./firmware/out/sofle_v21_left_periph.uf2) | **Sofle 左手从机（Peripheral）** | `724 KB` | `45.67%`（`370.4 KB`） / `29.49%`（`77.3 KB`） | **FW 2.5.0**：完整保留 20 套竖屏 OLED（含 8 套 3D + 8 套 7s 彩蛋）、3.6s 开机/深睡唤醒与 1.05s 浅睡唤醒过场动画（左手展示 P1–P10 缩略图与 `L` 徽标）、方案 B 精简顶栏（本半手电量/CHG + 同步层胶囊 + 信号 + WPM/时长）、50 FPS 限流 RGB（含 `1–5` 查电进度条与镜像轴坐标）及全套 BLE 稳定性/EasyDMA/ZLI 加固 |
| [`sofle_v21_right_periph.uf2`](./firmware/out/sofle_v21_right_periph.uf2) | **Sofle 右手从机（Peripheral）** | `724 KB` | `45.68%`（`370.5 KB`） / `29.49%`（`77.3 KB`） | **FW 2.5.0**：完整保留 20 套竖屏 OLED、3.6s 开机/深睡唤醒与 1.05s 浅睡唤醒过场动画（右手展示 P11–P20 缩略图与 `R` 徽标）、方案 B 互补顶栏（本半手电量/CHG + 同步层胶囊 + 信号 + RGB 灯效/亮度/色相/轮播）、50 FPS 限流 RGB（含 `6–0` 查电进度条）及全套 BLE 稳定性/EasyDMA/ZLI 加固 |
| [`sofle_v21_settings_reset.uf2`](./firmware/out/sofle_v21_settings_reset.uf2) | **三端清配对专用** | `103 KB` | — | 首次从“左手主控”切换为“Dongle 主控”前，务必三端各刷一次清空旧 BLE 绑定（如需不带 Dongle 的直连左手固件，请使用配套 [`sofle-stack`](https://github.com/zomosky/sofle-stack) 仓库） |

> **本地按需重编命令**：修改配置或灯效后，在 `firmware/` 目录执行 `./build_local.sh dongle_only`（仅重编 Dongle）、`./build_local.sh dongle`（一次编齐 Dongle + 左从机 + 右从机）或 `./build_local.sh`（编齐含清配对在内全部 4 个 `.uf2`）；脚本内置配置指纹检测与蓝牙稳定性 `.config` / `zephyr.dts` 自动校验。

### 8.2 9 颗 `SK6812MINI-E` 360° 彩虹环与 `AO3401A` 零漏电控制

- **独立硬件总线与上/断电时序**：由独占的 4 MHz `&spi2`（`MOSI = P0.11` 经 `330 Ω` 驱动 `LED1..LED9`，`SCK = P1.11` 为满足 nRF52840 `SPIM2` 硅片要求的空闲虚拟时钟脚）驱动，`reset-delay = 100 µs` 匹配 SK6812MINI-E；每次关灯前先推送全黑帧令 `MOSI` 稳态拉低至 `0 V`（防 ESD 倒灌），延时 `120 µs` 后将 `P1.04` 拉高彻底关断 `Q_RGB (AO3401A)`，实现 **`0.000 mA` 静态漏电**。
- **5 种灯环模式（`ADJUST` 层右侧可一键开关与切换）**：
  - `RAINBOW`（默认）：按 `LED1..LED9` 真实物理方位角（`30° → 100° → 135° → 165° → 200° → 230° → 260° → 325° → 0°`）渲染 360° 连续流动彩虹；
  - `MAC84`：致敬 1984 Apple Macintosh 经典六色彩虹缓慢流转；
  - `COMET`：青紫双色彗星环绕整机巡航；
  - `BREATHE`：复古麦金塔米白柔和呼吸光晕；
  - `OFF`：常驻彻底断电（`0.000 mA`）。
- **供电自适应与硬件电流硬限幅**：
  - **USB 插线**：自动点亮 360° 彩虹环（默认亮度上限 `40%`、总电流软件硬限幅 `140 mA`）；USB 闲置 `10 min` 后自动柔和压暗至 `35%` 伴随屏保运行，绝不深休眠；
  - **纯电池无线（默认 ECO 省电 + 单灯低亮状态指示）**：拔线后空闲严格切断 `AO3401A`（`0.000 mA`），仅在**按键（`280 ms` 单颗邻近下巴灯）**、**新 Vibe 通知 / Host Toast（`1.6 s` 前下巴 `LED4..6` 柔和瞬闪）**或**通道切换（`900 ms` `LED5/6`）**时短暂点亮；持续状态（AI 思考/等待审批/报错/语音/Caps/低电）自动收敛为**左下角麦金塔铭牌后单颗 `LED6` 低亮度（`12%`）指示**，且脉冲暗期自动拉高 `P1.04` 断电归零，兼顾极速余光辨识与数周续航；如需纯电池临时演示全环彩虹，按 `ADJUST` 层 `VIBE_RING_TOG` 即可手动解锁（亮度上限 `25%`、限幅 `70 mA`）。

### 8.3 双模休眠、16 MB 外置 Flash 与 Vibe Coding 交互

- **USB / BLE 双模自动切换与三档休眠**：
  - 插 USB 线优先走有线 HID 且**永不深度休眠**（屏幕保持 ~18 FPS 高刷，闲置 `10 min` 转 4 FPS 暗色防烧屏漂浮屏保 + 25% 背光）；
  - 拔线切纯电池模式后：活跃 8 FPS（45% 背光）→ 静置 `5 s` 降至 `1.6 FPS`（18% 背光）→ 无操作 `10 min` 浅休眠息屏（`CONFIG_ZMK_IDLE_TIMEOUT=600000`，ST7789 `SLPIN < 50 µA`）→ `60 min` 深度休眠（`CONFIG_ZMK_IDLE_SLEEP_TIMEOUT=3600000`）并切断 `EXT_POWER` 与 `AO3401A`（屏幕、Flash 与 9 灯全面归零），任意按压 `SW1..SW4` 即可硬唤醒。
- **外置 16 MB Flash 中文字库与串口烧录（`SFNT v1`）**：
  - 固件内置 [`sofle_ext_font.c`](./firmware/module/src/sofle_ext_font.c)，直接从 `&spi3` `W25Q128JV` 的 `ext_fonts`（4 MB）分区按需加载 **16 px 4-bit 抗锯齿 UTF-8/中文点阵**，配 **64 字形 RAM LRU 缓存** + 128 段粗索引，高频刷新全走 RAM 零抢占屏幕总线；未焊接或未烧字库时自动无缝回退内置 Montserrat 英文，绝不死机也不乱码；
  - 配套 [`host/vibe_bridge`](./host/vibe_bridge/) 可在 0.5 秒内打包全部 GB2312（7,650 字形，约 `924 KB`），通过 USB 串口一键完成 4 KB 擦除、256 B 分页 CRC32 校验写入（失败自动重试）、抽样回读与热重载（`uv run vibe-bridge flash-font`）。
- **USB 独立串口 + BLE GATT 双通道 Vibe 双向协议**：
  - **有线主通道**：设备树在 `&zephyr_udc0` 下新增独立第二路 `vibe_usb_uart`（`CDC-ACM`），与 ZMK Studio 的 `snippet_studio_rpc_usb_uart` 互不冲突（nRF52840 共用 5 IN / 3 OUT，余量充足）；
  - **无线补全通道**：固件同步暴露加密自定义 BLE GATT 服务（`50f1e220-7a42-4b91-9c88-50f1e0000001`），拔线走纯电池蓝牙时宿主守护进程自动无感切到 BLE GATT 推送；
  - **Sofle 主题抽象视觉与实时按键联动**：`DASH` 主屏右上方内置微型 Sofle 双翼图腾（随左右手打字同步闪烁）；`PET` 桌宠在带错落列阶与双 EC11 旋钮的迷你 Sofle 上敲击；第 3 页升级为 **`SOFLE MAP` 交互式抽象分体蓝图**（左右 6 列人体工学错落阶梯、双拇指扇区、双圆形 EC11 旋钮、双竖置 OLED 条与中置 Mini-Mac 无线枢纽，**打字时对应列/拇指/旋钮实时点亮**）；USB 10 分钟屏保同步漂浮发光抽象 Sofle 图标。
  - **多 Agent 聚合与 1984 Macintosh 视觉彩蛋**：宿主守护进程统一聚合 **Antigravity + Claude Code（Hooks）+ Codex** 状态，按 `WAIT > ERR > VOICE > THINK > DONE > IDLE` 推送，顶栏显示 `R:N / W:M` 并发徽章；`WAIT / ERR` 到达时彩屏**自动弹窗切至 Vibe Cockpit**（含 Happy Mac / 声波 / 旋转表盘 / 审批感叹号 / 1984 Macintosh 小炸弹像素图标），处理完毕自动返回原页。
- **机身 4 键短按/长按 8 动作、4 组机身双键组合与 `ADJUST` 层快捷键**（64 键全部支持 **ZMK Studio** 免锁在线改键）：
  - `K1`（右下软驱 Choc 矮轴）：短按 `RET + ACCEPT`（一键批准），长按 `Cmd+RET + ACCEPT_ALL`（全部采纳/提交）；
  - `K2`（左上微动）：短按 `ESC + ABORT`（温柔打断），长按 `Ctrl+C + KILL`（硬中止）；
  - `K3`（中上微动）：短按 `VIBE_DICTATION`（语音青色声纳开关并通知宿主），长按 `Shift+Tab + MODE_CYCLE`（切 AI Plan/Auto 模式）；
  - `K4`（左下宽微动）：短按切屏页（`DASH / PET / SOFLE MAP / VIBE`），长按 `VIBE_FOCUS_WAIT`（有待审批 AI 时一键拉起审批窗口，其余情况下在任意页面切至下一套高清主题并跳转 `PET` 舞台；无宿主连线时可切 USB/BLE）；
  - **4 组机身双键组合（`BASE` 层，75 ms）**：`SW2+SW3` 循环切换 9 灯彩虹环效（`VIBE_RING_MODE`）、`SW3+SW4` 切换 USB/BLE 输出（`VIBE_OUT_TOG`）、`SW2+SW4` 切换上一套高清主题并直达 `PET` 页（`VIBE_THEME_PREV`）、`SW1+SW4` 循环切换主题自动轮播模式 **`RAND（随机）→ SEQ（顺序）→ LOCK（锁定）`**（`VIBE_THEME_AUTO`）；
  - **OLED 对等遥测与三进度条 HUD**：`DASH / PET / SOFLE MAP` 三页补齐与键盘竖屏 OLED 对等的 NVS 累计按键数、键盘 RGB 详细灯效/亮度/色相/功率档及 **Dongle 主题轮播 / 键盘 OLED 轮播 / 休眠倒计时** 实时进度条与顶部不遮挡 Toast；
  - **`ADJUST` 层控制台与防误触刷机/重启**：
    - 蓝牙槽位：`BT1..5` 短按切设备 / **长按 1.5s 清该槽**，`ESC` **长按 1.5s 清当前槽**；
    - 键盘左右对称重启与刷机（**长按 1.5s**）：`V = BOOT_L*`、`B = RST_L*` ｜ `N = RST_R*`、`M = BOOT_R*`；
    - **Dongle 本体专用重启与刷机（长按 1.5s，Central locality）**：右手第 1 行 `0 = RST_D*`（软重启 Dongle）、`BSPC = BOOT_D*`（不拆壳直接进 Dongle UF2 刷机盘）；
    - 灯环与软关机：右手第 1 行 `6 = OUT_TOG`、`7 = RING_TOG`、`8 = RING_MODE`；`\|` 键 **长按 1.0s** 广播软关机左右键盘半边（`SOFTOF*`，Dongle 保持运行）；
    - 20 套 OLED 与彩蛋控制：完整保留 `OLED_PR / OLED_NX / OLED_L / OLED_R / O_EGG / O_AUTO / O_SPD- / O_SPD+ / O_RAND` 及 `BASE` 层全部 9 组 7 秒彩蛋秘密组合键。

### 8.4 回板首次刷机与 1 拖 2 配对步骤

0. **先核对并升级 Dongle 主控 UF2 Bootloader（须 `>= 0.9.0`，推荐 `0.11.0`）**：连接 USB-C 并双击 `RSW1` 打开 `NICENANO` 盘内的 `INFO_UF2.TXT`；若显示老版 **`0.6.0`**（用户区上限仅 `540 KB`，装不下约 `654 KB` 的 FW 2.5.0 固件），须先拖入官方 `update-nice_nano_bootloader-0.11.0_nosd.uf2` 升级至 `0.11.0`（空间扩至 `796 KB`）再继续；
1. **三端先清旧配对**：分别用 USB-C 连接 Dongle、Sofle 左手、Sofle 右手，双击各自复位键 `RSW1` 弹出 `NICENANO` 盘，先各拖入一次 [`sofle_v21_settings_reset.uf2`](./firmware/out/sofle_v21_settings_reset.uf2) 等其自动重启；
2. **分别刷入三端正式固件**：再次双击进入 Bootloader，Dongle 拖入 `sofle_v21_dongle_studio.uf2`，左手拖入 `sofle_v21_left_periph.uf2`，右手拖入 `sofle_v21_right_periph.uf2`；
3. **自动组建 1 拖 2 无线连接**：先给 Dongle 上电，再同时打开左手与右手开关，3–5 秒内 Dongle `STAT` 页显示 `2/2 CONNECTED` 且左右手正常输入即配对完成；
4. **屏幕方向微调（如有需要）**：固件已按 `GMT020-02-8P` 顺时针旋转 90°（8P 排针在右）预置 `mdac = <0xA0>`；若个别批次面板上电显示倒置 180°，只需将 [`sofle_dongle.overlay`](./firmware/config/boards/shields/sofle_dongle/sofle_dongle.overlay) 中 `mdac = <0xA0>` 改为 `<0x60>`，运行 `./build_local.sh dongle_only` 重刷即可。

---

## 9. 续航估算与数字验证边界说明

### 9.1 纯电池续航估算（支持 `1200 mAh` 至 `2000 mAh`）

- **桌面插线主力模式（USB-C）**：无限续航并启用 **`300 mA` 快充**（焊前短接主控背面 `▲ BOOST`，配原装 ALPS `C109335` 300 mA 开关：`704050` 1800 mAh 约 **`6.5–7.5 h`** 充满，`804050` 2000 mAh 约 `7.5–8 h` 充满；若换用 `< 500 mAh` 小电芯或非原装 50 mA 开关则保持 `BOOST` 断开走 `100 mA`）；
- **纯电池无线桌面模式**（按日均亮屏交互 2 小时、背光 30% PWM + 其余时间浅/深休眠，配 `AO3401A` 硬件断电使**关灯时 9 颗 SK6812 静态漏电严格 = `0.000 mA`**）：
  - **拔线关灯（默认省电态，日耗约 `55–75 mAh`）**：装 `603450` (1200 mAh) 约 **14–20 天**，装 `704050 / 804050` (1800–2000 mAh) 约 **24–34 天**；
  - **拔线开 360° 彩虹流光（ZMK `BRT_MAX=40%`，整环约 `45–65 mA`）**：装 `704050 / 804050` 可连续绚丽亮灯 **20–28 小时**；强烈建议固件设置 **USB 插线自动开启彩虹流光，拔线切电池自动通过 `P1.04` 拉高断电（仅按键/通知时短暂亮起）**，兼得桌面满血彩虹与数周超长续航！

### 9.2 当前验证状态与证据边界

| 验证维度 | 状态 | 实测证据与边界说明 |
| :--- | :---: | :--- |
| **机械结构与全行程干涉** | **数字验证 PASS** | Blender BVH **90/90 全部通过（`failed = 0`）**，覆盖 `71.6×42.3×65.6 mm` 壳体合缝、2.0" 屏幕、9 颗 `SK6812MINI-E` 彩虹灯环 + `AO3401A`、24 根排针与 `3.8 mm` 未剪针尾、W25Q128、拇指电源拨片（±0.75 mm 上下与 `-0.19 mm` 内压止位）、裸指复位键（`0.25 mm` 静止防预压 + `-0.55 mm` 满行程与 90° 旋转）、防穿刺隔板、兼容至 `804050` (2000mAh) 电池、10 颗磁铁、双角度底座以及全按键动态检查；11/11 STL 水密单实体（`mac_front` 最小结构壁厚 `≥ 0.95 mm`）、BambuStudio CLI 双版 `.3mf` 全流形通过（[`dongle_interference_report.md`](./out/dongle_interference_report.md)） |
| **嘉立创EDA 原理图与 PCB** | **数字验证 PASS** | Rev 2.2.1 实时工程 `37/37` 元件、`33/33` 实体官方 3D 模型（含 9× `SK6812MINI-E`、`AO3401A` 与 ProMicro STEP）、原理图 ERC 通过、`33/33` 网络 100% 连通、**0 飞线、0 DRC 报错、0 网表差异**（[`live_easyeda_report.json`](./pcb/eda_scripts/live_easyeda_report.json)） |
| **ZMK 固件编译与配置校验** | **FW 2.5.0 三端编通 + 校验 PASS** | Docker（Zephyr 4.1.0）零 C 警告编出 FW 2.5.0 三端 `.uf2`：`sofle_v21_dongle_studio.uf2`（`1.3 MB`，Flash `82.55%`，RAM `83.99%`，含 22 套全彩高清主题 + RX-0 三机体变形与神圣光之结晶体 + OLED 同源遥测/三进度条/`RAND/SEQ/LOCK` 轮播 + 4 组机身双键组合 + 经典麦金塔开机/唤醒过场与 8 套全彩高清 7s 里程碑彩蛋）、`sofle_v21_left_periph.uf2`（`724 KB`，Flash `45.67%`，RAM `29.49%`）、`sofle_v21_right_periph.uf2`（`724 KB`，Flash `45.68%`，RAM `29.49%`），均通过 `.config` 与 `zephyr.dts` 蓝牙稳定性、短节点名及中断优先级自动校验 |
| **物理首版试打与实机点亮** | **待实物验证** | 上述均为数字化 CAD/EDA/编译验证结论，FDM 实际公差、磁吸手感、PCB 工厂实板焊接及 ST7789V / W25Q128 上电联调需待 Bambu X2D 首版打印与嘉立创打样回板后实测验收 |
