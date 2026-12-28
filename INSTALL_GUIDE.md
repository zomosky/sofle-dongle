# Sofle-Dongle v1 完整安装与搭建指南

本手册面向回板收件后的完整实操流程，按真实先后顺序覆盖 **清点物料 → 3D 打印（含 0.6 mm 透明 PETG 护屏片）→ PCB 分步焊接与冷态安检 → 裸板亮机与 1 拖 2 刷机配对 → 防穿刺合壳与 10 颗磁铁极性装配 → macOS Vibe Bridge 搭建、中文字库烧录与 AI Agent 联调 → 日常速查与故障排查**。

> 配合浏览器离线打开交互版指南 [docs/dongle_install_guide.html](./docs/dongle_install_guide.html)（支持分步勾选进度持久化、护屏/电池/主控方案一键切换、磁铁极性图解与命令一键复制）及交互式焊接工作台 [pcb/docs/soldering_guide.html](./pcb/docs/soldering_guide.html) 使用体验最佳。

![Sofle-Dongle v1 半透磨砂 PETG 整机实景](./renders/01_mac_front_hero.png)

---

## 搭建全流程总览（务必遵循“先裸板亮机，再合壳装电池”）

1. **阶段 1 · 物料清点与复用核对**（确认 8P 屏线序、主控 `RAW ↔ B+` 通断、`704050` 电池尺寸）
2. **阶段 2 · 3D 打印全套外壳与透明 PETG 护屏片**（Bambu X2D 双盘 11 件 + `mac_petg_lens_0p6mm.step`）
3. **阶段 3 · PCB 分步焊接、强制剪脚与冷态安检**（由低到高 8 步，未测通断绝不上电）
4. **阶段 4 · 裸板亮机自检 + 刷写三端固件 + 1 拖 2 无线配对**（合壳前确认屏幕、4 键、9 灯与双半键盘全通）
5. **阶段 5 · 10 颗磁铁极性粘装 + 防穿刺电池仓合壳**（严控磁极朝向与光滑隔板朝向电池）
6. **阶段 6 · macOS `vibe_bridge` 搭建 + W25Q128 中文字库烧录 + AI 联调**（USB 优先 + 拔线自动切 BLE）
7. **阶段 7 · 快捷键速查、纯电池省电策略与故障排查 FAQ**

---

## 阶段 1：物料清点与工具准备

### 1.1 本次新购与 Sofle 复用物料核对表

#### 新购物料（到货逐项点验）

- [ ] **Rev 2.2.1 载板 PCB**（嘉立创打样，`54.0 × 56.0 × 1.60 mm`，2 层板）× 1 片
- [ ] **2.0" `ST7789V` 4:3 IPS 彩屏模组**（`GMT020-02-8P VER:1.21` 蓝板 `62.0 × 37.1 mm`，选不焊排针，自带 `1×8P 2.54 mm` 排针）× 1 块
  - **收货必查**：正面朝向自己、8 脚排孔在右侧时，自上而下丝印必须严格为 **`GND - VCC - SCL - SDA - RES - DC - CS - BLK`**。
- [ ] **外置 16 MB SPI Flash**（`W25Q128JVSIQ`，SOIC-8 208mil，`C97521`）× 1 颗（建议多备 1 颗）
- [ ] **RGB 硬件断电 MOSFET**（`AO3401A`，SOT-23，`C15127`）× 1 颗
- [ ] **凯华 Choc V1 热插拔轴座**（`CPG135001S30`，`C5333465`）× 1 颗 + **凯华 Choc V1 矮轴体** × 1 颗（注意：Choc 轴座与 Sofle 主键盘 MX 轴座不同，不可混用）
- [ ] **贴片微动开关**（`3×4×2 mm`，`C26638`）× 3 颗（用于 `SW2 / SW3 / SW4`）
- [ ] **卧贴侧按复位微动**（`C136662` / `HY-C-01` 同封装侧按轻触开关，高 `~1.65 mm`）× 1 颗（用于 `RSW1`）
- [ ] **0603 贴片电阻**：`100 kΩ`（`R_RGB_PU / R_BL2`）× 2、`10 kΩ`（`R_FL_CS`）× 1、`100 Ω`（`R_BL1`）× 1
- [ ] **锂聚合物电池**（已采购 **`704050` 1800 mAh**，带保护板）× 1 块
  - **尺寸红线**：含保护板及折叠出线后实测须 **`≤ 40.5 × 54.5 × 8.5 mm`**（电池仓净空 `44.45 × 56.80 × 9.1–12.9 mm`，已按 `804050` 2000 mAh 通过 90/90 BVH 验证）。
- [ ] **M2 装配螺丝**（`M2 × 6 mm` 或 `M2 × 8 mm` 自攻/机丝螺丝）× 2 颗

#### 直接复用自 Sofle 备件（无需重买）

- [ ] **ProMicro nRF52840 主控**（实购 `捷兴泰电子 · Promicro NRF52840 开发板 兼容 nice!nano V2.0`，`33.00 × 17.78 mm`，**每侧 13 孔**，附 2.54 mm 排针）× 1 块
  - **13 孔多出的 `B- / B+` 是什么？**：最靠 USB-C 的第 1 对孔是 3.7V 锂电池充放电专用正负极（板上 `B+` 与 `RAW` 相通均为 `BATTERY+`，`B-` 为 `GND`）；采用载板 `SW_PWR` 总开关方案时，锂电池走 `CN1/PAD_BPLUS → SW_PWR → JP_BAT_RAW → RAW (Pin 24)`，因此 **第 1 对孔 `B-/B+` 不要插排针，直接留空悬空即可**，仅切 `2×12P` 排针焊在第 2～13 孔（`006 ↔ Pin 1`、`RAW ↔ Pin 24`）。
  - **300 mA 快充（当前已启用）**：因本机采用 `704050`（1800 mAh `> 500 mAh`）+ **原装 ALPS `SSSS811101`（`C109335`，额定 `300 mA`）** 开关，**务必在把 `U1` 焊上载板排针之前，先翻转主控背面用锡桥短接 `RST / VCC` 旁的 `▲ BOOST` 双焊盘开启 `300 mA` 充电**！（仅当换用 `< 500 mAh` 小电芯或非原装 `50 mA` 开关时才保持 `BOOST` 断开走 `100 mA`。）
- [ ] **OPSCO `SK6812MINI-E` 反贴 RGB 灯珠**（`C5149201`）× 9 颗（建议备 12 颗防烫损）
- [ ] **ALPS `SSSS811101` 原装侧拨电源开关**（`C109335`，`300 mA`）× 1 颗
- [ ] **长江 `A1254WR-S-2P` 1.25 mm 超薄电池座**（`C272975`）× 1 颗（若 `704050` 电池选择裸线直焊 `PAD_B+/B-`，此座可空焊）
- [ ] **阻容共用备件**：`0603 330 Ω`（`R_RGB_DIN`）× 1、`0805 10 µF`（`C1`）× 1、`0603 100 nF`（`C2..C6`）× 5
- [ ] **圆形 N52 钕磁铁**（`Φ6 × 2 mm`）× 10 颗（底脚 2 + 后壳内侧 4 + 磁吸拱桥底座 4）

### 1.2 必备工具与辅材

- [ ] 控温电烙铁（可稳定调至 **`280–300 °C`**，用于 `SK6812MINI-E`）+ 细尖/刀头烙铁咀
- [ ] 有铅或低温焊锡丝（`0.5–0.6 mm`）、助焊膏、吸锡带、精密镊子
- [ ] **斜口水口钳**（必须能紧贴焊盘将主控穿板排针剪短至 `≤ 0.7 mm`）
- [ ] 数字万用表（蜂鸣通断档 + 电阻档 + 直流电压档）
- [ ] **Kapton 高温绝缘胶带**（宽 `15–30 mm`，隔离 2.0" 屏幕背面与主控剪脚焊点）
- [ ] 薄双面胶（固定 `704050` 电池）、少量 401/瞬间胶（固定磁铁与左下铭牌）、无水酒精与棉签

---

## 阶段 2：3D 打印指南（Bambu X2D 全部 12 件）

现已提供两套水密强化版 Bambu Lab X2D 切片工程（均已内置独立的 `0.6 mm` 透明护屏片盘，亦可在 [`out/step/`](./out/step/) 或 [`out/stl/`](./out/stl/) 按单个零件导入）：
- **AMS 多色 + PLA 异料支撑版（主推）**：[`sofle_dongle_v1_bambu_plated.3mf`](./sofle_dongle_v1_bambu_plated.3mf)（4 盘：第 1 盘半透壳 + 右喷嘴 PLA 零间隙支撑；第 2 盘四色 AMS 配件含双色拱桥/三色软驱帽/四色彩虹铭牌，0 支撑；第 3 盘独立 `0.6 mm` 护屏片；第 4 盘可选 1984 经典双拼不透明壳）。
- **单色同料极速版**：[`sofle_dongle_v1_bambu_mono.3mf`](./sofle_dongle_v1_bambu_mono.3mf)（2 盘：第 1 盘 11 件一盘通打、关闭擦料塔、同料 0.2 mm 易拆树状支撑；第 2 盘独立 `0.6 mm` 护屏片）。

![Bambu X2D 双盘打印排版总览](./renders/13_bambu_x2d_plates.png)

### 2.1 全套打印清单与关键摆放规范

| 序号 | 文件名 | 数量 | 推荐耗材 | 摆放朝向与必看工艺 |
| :---: | :--- | :---: | :--- | :--- |
| 1 | `mac_front.step` | 1 | **半透磨砂自然色 PETG** | 正面 CRT 面板朝下贴床，大净空容纳 2.0" 屏与标准 2.54–4.2 mm 排针（`71.60×15.98×65.80 mm`） |
| 2 | `mac_back.step` | 1 | **半透磨砂自然色 PETG** | 6 处隐藏磁铁槽朝内开口，**无需打印暂停嵌磁**（`71.60×27.30×65.80 mm`） |
| 3 | `mac_battery_shield.step` | 1 | 亮橙 / 自然色 PETG | **必须平躺贴床打印（零支撑）**，保证贴近锂电池一侧光滑如镜无毛刺（`66.20×55.40×1.20 mm`） |
| 4 | `mac_mag_wedge.step` | 1 | 半透磨砂 PETG / 复古米白 | `51.6 mm` 双拱脊背平面贴床直打，**零支撑**，建议 4 层墙 |
| 5 | `mac_floppy_choc_keycap.step` | 1 | 复古米白 PETG / PLA+ | 键帽顶面朝下或斜 45°，保证 Choc 双脚尺寸精准（`17.0×8.6×9.1 mm`） |
| 6 | `mac_chin_k23.step` | **2** | 深灰 1 + 活力橙 1 | K2 / K3 微按键，顶面朝下直打，零支撑（`6.4×4.8×11.5 mm`） |
| 7 | `mac_chin_k4.step` | 1 | 深灰 PETG / PLA+ | K4 宽胶囊微按键，顶面朝下直打，零支撑（`13.4×4.8×11.5 mm`） |
| 8 | `mac_badge_inlay.step` | 1 | 撞色橙 / AMS 多色 | `0.12 mm` 层高平放直打，嵌入左下角麦金塔铭牌位 |
| 9 | `mac_power_slider.step` | 1 | 活力橙 PETG / ASA | 平面贴床零支撑直打；防脱 T 翼 + 3 防滑棱拇指拨片（`7.6×8.0×4.6 mm`） |
| 10 | `mac_reset_pin.step` | 1 | 深灰 PETG / ASA | `Φ5.6 mm` 指压面朝下零支撑直打；`0.80 mm` 加厚防脱凸缘，装入 `Φ10 mm` 凹坑裸指直按防误触（`7.6×7.6×5.1 mm`） |
| 11 | **`mac_petg_lens_0p6mm.step`** | **1** | **高透自然色 PETG** | **首版替代亚克力**：平放光面 PEI 板直打（详见 2.2 高透参数） |

### 2.2 PETG 切片参数建议（0.4 mm 喷嘴）

- **外壳半透柔光件（`mac_front` / `mac_back` / `mac_mag_wedge`）**：
  - 层高 `0.16 mm`（开可变层高），墙数 `3`（拱桥支架 `4`），填充 `15% Gyroid`（让 9 颗彩虹灯散射最均匀），冷却风扇调低至 `20–30%`。
- **首版透明护屏片（`mac_petg_lens_0p6mm.step`，厚 `0.60 mm`）**：
  - 使用**光滑 PEI 板**（勿用纹理 PEI，否则呈磨砂雾面）；
  - 层高 **`0.10–0.12 mm`**，上下实体层覆盖满（或 100% **同向直线 Aligned Rectilinear** 填充），流量 `101%`，打印速度降至 `20–30 mm/s`，**完全关闭部件冷却风扇**，喷嘴温度比常规高 `5–10 °C`（约 `250–260 °C`）；
  - 后续若升级更通透的硬质玻璃感，随时可无损替换为标准 **`44 × 34 × 1.5 mm`（四角 `R2`）** 激光切割透明/茶色亚克力。

---

## 阶段 3：PCB 分步焊接、强制剪脚与冷态安检

> **强烈建议**：打开浏览器加载本地交互式焊接工作台 [pcb/docs/soldering_guide.html](./pcb/docs/soldering_guide.html)，对照 1:1 实板图层与焊盘高亮逐颗点焊，可彻底避免阻容错位或灯珠反焊。

![Rev 2.2.1 全 37 元件 PCBA 双面真实渲染](./renders/10_pcb_dual_showcase.png)

### 3.1 焊前三项核心确认

1. **实测 ProMicro 主控 `RAW ↔ B+` 通断**（决定 `JP_BAT_RAW` 是否短接）：
   - 用万用表蜂鸣档测未焊接的 `ProMicro nRF52840` 主控 **`RAW`（Pin 24）与第 1 对孔中的 `B+` 焊盘**：
     - **实测 `0 Ω` 导通（标准 nice!nano v2 / 捷兴泰 ProMicro nRF52840）**：待会用锡桥短接 PCB 背面 `JP_BAT_RAW`，零飞线完成电池供电；
     - **实测不通（部分非标板 `RAW` 接 5V VBUS）**：**务必保持 `JP_BAT_RAW` 断开**，改由 PCB 背面 `PAD_MCU_BPLUS` 飞一根细硅胶线到主控第 1 对孔的 `B+`，严防 5 V 倒灌 4.2 V 锂电。
2. **开启 `300 mA` 快充（短接主控背面 `RST / VCC` 旁的 `▲ BOOST` —— 焊排针前必做！）**：
   - **当前推荐配置（已启用）**：本机配 `704050` 1800 mAh 电芯（`> 500 mAh`，`0.17C` 安全倍率）与**原装 ALPS `SSSS811101`（`C109335`，额定 `300 mA`）** 电源开关，完全承受 `300 mA` 充电电流，充满时间从 `~19 h` 缩短至约 **`6.5–7.5 h`**！
   - **不可逆施工时机**：**必须在焊接 `U1` 排针之前**，趁 ProMicro 主控独立在桌面、背面朝上时，用锡桥短接背面 `RST / VCC` 旁的 **`▲ BOOST`** 双焊盘——一旦焊上载板，主控背面紧贴载板完全被遮挡，烙铁无法伸入补焊！满流充电时避免高频带载反复拨动开关。
   - *小电芯/非原装开关提醒*：仅当你更换 `< 500 mAh` 小容量电芯、使用非原装 `50 mA` 拨动开关（或正版 `500 mA` nice!nano v2）时，才保持 `BOOST` 断开维持默认 `100 mA`。
3. **13 孔 ProMicro `B- / B+` 含义与对齐法则 + 9 颗 `SK6812MINI-E` 控温**：
   - **13 孔 `B- / B+` 是干什么的**：捷兴泰 `33.00 × 17.78 mm` ProMicro nRF52840 每边有 **13 孔**（比标准 12 孔多出的第 1 对孔 `B- / B+` 位于最靠 USB-C 端），是 3.7V 锂电池专用充放电接口（`B+` 即 `BATTERY+` 与 `RAW` 内部相连，`B-` 即 `GND`）。采用载板 `SW_PWR` 电源开关方案时，电池正极经 `CN1/PAD_BPLUS → SW_PWR → JP_BAT_RAW → RAW (Pin 24)` 进入主控，故 **第 1 对孔 `B-/B+` 不插排针、直接留空悬空**，仅切 `2×12P` 排针焊在第 2～13 孔（`006 ↔ Pin 1`、`RAW ↔ Pin 24`）！
   - **9 颗 `SK6812MINI-E` 管脚方向与控温**：官方 `C5149201` 封装统一以**带斜角缺口的引脚为 `Pin 1 (GND)`**，顺序为 `1:GND → 2:DIN → 3:VDD → 4:DOUT`；烙铁严格调至 **`280–300 °C`**，单脚焊接接触时间 **`< 2 秒`**，焊完一脚停顿 2 秒再焊下一脚，避免塑料灯体热损断链。

### 3.2 按高度由低到高的 8 步焊接顺序

- [ ] **Step 1 · 背面阻容与 `Q_RGB` MOSFET（最矮件）**
  - 焊接 `R_RGB_PU (100k)`、`R_RGB_DIN (330Ω)`、`R_FL_CS (10k)`、`R_BL1 (100Ω)`、`R_BL2 (100k)`；
  - 焊接 `C1 (0805 10µF)` 与 `C2..C6 (0603 100nF)`；
  - 焊接 `Q_RGB`（`AO3401A` SOT-23 硬件断电开关，3 脚防呆对准焊盘）。
  - *空焊（DNP）确认*：`R_LED_EXP` 与 `J_EXP` 默认不焊。
- [ ] **Step 2 · 背面 16 MB Flash `U2`（`W25Q128JVSIQ`）**
  - 核对芯片本体 **Pin 1 小圆点** 与 PCB 丝印标记方向一致，点助焊膏拖焊 8 脚，放大检查无连锡。
- [ ] **Step 3 · 背面边沿开关与电池接口**
  - 焊接 `SW_PWR`（ALPS `SSSS811101` 侧拨开关：先固定 4 个接地大耳找平，再焊 3 根信号脚）；
  - 焊接 `RSW1`（侧按复位微动 `C136662 / HY-C-01`：按键头严格朝向右板边对齐复位柱，焊脚吃锡饱满防按断）；
  - 若使用插头接电池，焊 `CN1`（`A1254WR-S-2P`，开口朝上）；若用 `704050` 裸线直焊 `PAD_B+/B-` 则可跳过 `CN1`；
  - 按 3.1 实测结果处理 `JP_BAT_RAW`（导通则锡桥短接，不通则留空待飞线 `PAD_MCU_BPLUS`）。
- [ ] **Step 4 · 背面下巴 4 颗正面透光灯（`LED3..LED6`）与 `SW1` 轴座**
  - 在背面焊 `LED3 / LED4 / LED5 / LED6`（灯珠本体落入 PCB 穿板槽孔，发光面朝向正面 `+Z`）；
  - 焊接背面 `SW1` 凯华 Choc V1 热插拔轴座（贴合定位槽焊牢两端焊盘）。
- [ ] **Step 5 · 翻至正面焊上额/侧翼 5 颗彩虹灯（`LED1/2/7/8/9`）与 3 颗微动（`SW2..SW4`）**
  - 在正面焊 `LED1 / LED2 / LED7 / LED8 / LED9`（灯珠落入槽孔，发光面向后透射半透磨砂外壳）；
  - 在正面左下区焊 `SW2 / SW3 / SW4` 三颗 `3×4×2 mm` 贴片微动（摆正勿歪斜，确保微按键柱顺畅回弹）。
- [ ] **Step 6 · 先短接背面 `▲ BOOST` (300 mA) → 焊接 13P 主控 `U1`（留空 `B-/B+`）→ 强制剪脚**
  - **焊排针前必做（开启 300 mA 充电）**：翻转 `ProMicro nRF52840` 主控背面朝上，用锡桥短接 `RST / VCC` 旁的 **`▲ BOOST`** 双焊盘（`704050` 1800 mAh + 原装 ALPS `300 mA` 开关完全承受；焊上载板后此背面会被完全挡住！）；
  - **13 孔精确对齐口诀**：**载板背面朝你（USB-C 边在右侧）→ 主控芯片面朝你、Type-C 朝右齐平板边、粉色天线朝左 → 只切 `2×12P` 排针焊在第 2～13 孔（`006 ↔ Pin 1`、`RAW ↔ Pin 24`），最靠 USB-C 的第 1 对孔 `B- / B+` 不插排针、直接留空悬空！**
  - 若 3.1 判定为非标主控（`RAW ≠ B+`），此时从 `PAD_MCU_BPLUS` 飞细线到主控这个留空的 `B+` 孔；
  - **强制剪脚**：翻转至正面，用斜口钳将穿出主板的 **全部 24 根排针脚紧贴焊点剪短至 `≤ 0.7 mm`**，用手摸无明显尖刺。
- [ ] **Step 7 · 屏幕背面绝缘并焊接 2.0" `ST7789V` 彩屏**
  - 在 `GMT020-02-8P` 屏幕蓝板背面贴满一整条 **Kapton 高温绝缘胶带**，彻底隔绝下方主控剪脚焊点；
  - 使用屏幕自带的**标准 `1×8P 2.54 mm` 排针（保留原装黑色塑胶座，零剪板、不拆座）**，逐脚核对 `1:GND .. 8:BLK` 顺序完全一致后落焊到正面右侧 `J_LCD`，自然形成 `2.54 mm` 净空避让背面器件。
- [ ] **Step 8 · 上电前万用表 5 项冷态必检（未插 USB、未接电池）**
  1. `VCC ↔ GND` 电阻：应 `> 10 kΩ`（严禁蜂鸣短路）；
  2. `VCC_RGB ↔ GND`（`C5 / C6` 两端）：应 `> 10 kΩ`，排除某颗 `SK6812` 反焊或连锡；
  3. `U2.1 (/CS) ↔ VCC`：实测约 **`10 kΩ`**（确认 `R_FL_CS` 焊好）；
  4. `SW_PWR` 通断测试：拨至上端（`ON`）时 `PAD_B+ ↔ PAD_MCU_BPLUS` 导通（若短接了 `JP_BAT_RAW` 则同时通 `U1.24 RAW`）；拨至下端（`OFF`）时彻底断开；
  5. 若使用 `CN1` 插头，再次核对电池插头红黑线与背面 `+/-` 丝印 100% 同向（**反接瞬间烧主控**）。

---

## 阶段 4：裸板亮机自检 + 刷写三端固件 + 1 拖 2 无线配对

**务必在合壳和粘电池之前，先用 USB-C 完成裸板亮机、三端刷机和 1 拖 2 配对**，这样万一有虚焊或屏幕方向微调可以直接返修，不必反复拆壳。

> **固件版本说明**：当前 `firmware/out/` 下预编译就绪的 `.uf2` 已升级至 **FW 2.5.0**（含 1984 经典麦金塔开机/浅睡唤醒过场、8 套全彩高清 7s 里程碑彩蛋、**22 套高清像素舞台主题（含 #22 RX-0 独角兽高达三机体变形与神圣结晶体）**、全主题实时按键/修饰键反馈、OLED 对等遥测与休眠/主题/OLED 三进度条、`RAND/SEQ/LOCK` 轮播、4 组机身双键组合、纯电池 `LED6` 12% 单灯 ECO 与 `AO3401A` 零漏电、W25Q128 中文字库及双通道 Vibe；Dongle `.uf2` 约 `1.3 MB`，**请务必先按 Step 0 确认 Bootloader 已升级至 `0.11.0`**）。

### 4.1 预编译固件文件一览（位于 `firmware/out/`）

| 文件名 | 刷入目标 | 作用 |
| :--- | :--- | :--- |
| [`sofle_v21_settings_reset.uf2`](./firmware/out/sofle_v21_settings_reset.uf2) | **Dongle + 左手 + 右手**（三端先刷） | 清空旧的蓝牙绑定与“左手主控”角色记录 |
| [`sofle_v21_dongle_studio.uf2`](./firmware/out/sofle_v21_dongle_studio.uf2) | **Sofle-Dongle 主机（Central）** | 2.0" 彩屏 + 9 灯彩虹环 + Vibe 双通道 + ZMK Studio |
| [`sofle_v21_left_periph.uf2`](./firmware/out/sofle_v21_left_periph.uf2) | **Sofle 左手从机（Peripheral）** | 1 拖 2 模式左手从机（保留左手独立 OLED 与 36 灯） |
| [`sofle_v21_right_periph.uf2`](./firmware/out/sofle_v21_right_periph.uf2) | **Sofle 右手从机（Peripheral）** | 1 拖 2 模式右手从机（保留右手独立 OLED 与 36 灯） |

### 4.2 三端刷机与 1 拖 2 配对步骤

- [ ] **Step 0 · 核对并升级 Dongle 主控的 nRF52840 UF2 Bootloader（关键！首次必查）**
  - 用 USB-C 连接 Dongle，快速双击复位键 `RSW1` 弹出 `NICENANO` U 盘，打开里面的 **`INFO_UF2.TXT`**；
  - 若第一行显示 **`UF2 Bootloader 0.6.0`**（或其他 `< 0.9.0` 的老版本，常见于 SuperMini / 兼容版 ProMicro nRF52840），**必须先升级 Bootloader**，否则因 `0.6.0` 上限仅 `540 KB`（`0xAD000`），而 FW 2.5.0 Dongle 固件本体约 `654 KB`，直接拖入会导致 **U 盘不自动退出、重启后红蓝灯闪且屏幕无反应**；
  - 前往 [Adafruit_nRF52_Bootloader Releases](https://github.com/adafruit/Adafruit_nRF52_Bootloader/releases) 下载对应 `nice!nano` 的 **`update-nice_nano_bootloader-0.11.0_nosd.uf2`**，拖入 `NICENANO` 等待自动重启（约 2–3 秒）；再次双击 `RSW1` 确认 `INFO_UF2.TXT` 已变为 **`0.11.0`**（可用空间扩大至 `796 KB` / `0xED000`）后再继续下一步。
- [ ] **Step 1 · 三端清空旧配对**
  - 分别用 USB-C 数据线连接 **Dongle**、**Sofle 左手**、**Sofle 右手**；
  - 快速双击各板复位键 `RSW1`（电脑弹出名为 `NICENANO` 的 U 盘）；
  - 将 `firmware/out/sofle_v21_settings_reset.uf2` 依次拖入三端的 `NICENANO` 盘，等待自动弹出重启（忽略 macOS“未正常推出磁盘”提示）。
- [ ] **Step 2 · 依次刷入正式固件**
  - 再次分别双击三端复位键进入 `NICENANO`：
    - Dongle 拖入 `sofle_v21_dongle_studio.uf2`；
    - Sofle 左手拖入 `sofle_v21_left_periph.uf2`；
    - Sofle 右手拖入 `sofle_v21_right_periph.uf2`。
- [ ] **Step 3 · 裸板亮机自检清单**
  - [ ] **2.0" 彩屏正常点亮**：顶栏清晰显示 `USB`、`D100`、`BASE`，画面方向正立无倒置（如个别屏幕批次倒置 180°，见 4.3 一键修正）；
  - [ ] **9 颗 `SK6812MINI-E` 彩虹环全亮**：插 USB 时正面 4 颗 + 背面/上额 5 颗全部流畅变色，无死灯或后半段断链；
  - [ ] **4 颗机身按键响应**：插上 Choc 矮轴测试 `K1`（回车），点按 `K4` 切换页面（`DASH / PET / SOFLE MAP / VIBE`），`K2 / K3` 触发正常；
  - [ ] **1 拖 2 无线连接成功**：先保持 Dongle 通电，再同时打开 Sofle 左、右手电源开关，3–5 秒内 Dongle `SOFLE MAP` 页左右连线变绿、显示 `Lxx% Rxx%`，敲击左右手键盘在电脑正常输入且 Dongle 屏幕实时联动。

### 4.3 屏幕方向微调与按需本地重编（如需）

固件默认按 `GMT020-02-8P` 右置 8P 排针预置 `mdac = <0xA0>`。若个别批次面板出现画面旋转 180°，打开 [`firmware/config/boards/shields/sofle_dongle/sofle_dongle.overlay`](./firmware/config/boards/shields/sofle_dongle/sofle_dongle.overlay)，将 `mdac = <0xA0>` 改为 `mdac = <0x60>`，再执行本地 Docker 增量编译（约 25–30 秒）：

```bash
cd firmware
./build_local.sh dongle_only
# 如需同时重编左/右从机与清配对固件：
# ./build_local.sh dongle
```

---

## 阶段 5：10 颗磁铁极性粘装与防穿刺整机组装

![Sofle-Dongle v1 10 件完整爆炸装配图](./renders/03_mac_exploded.png)

### 5.1 粘装全部 10 颗 `Φ6 × 2 mm` 磁铁（务必先定极性，防止装反互斥！）

| 位置 | 零件与槽位 | 数量 | 极性规范（铁律） |
| :--- | :--- | :---: | :--- |
| **主机底脚** | `mac_back` 底部内侧 2 处磁槽 | 2 | 2 颗同极朝下即可（吸附铁质桌面/底座），点微量 401 胶压平 |
| **主机背柱** | `mac_back` 内部左右立柱 4 处盲孔 | 4 | **务必在粘电池前安装！4 颗严格同一磁极朝向外壳表面（统一记为 N 极朝外）** |
| **拱桥支架** | `mac_mag_wedge` 贴合面 4 处磁槽 | 4 | **防错秘诀**：先把磁铁隔着 `mac_back` 后壁自然吸住，用记号笔在**朝外一面**点红点，再将**红点朝底座槽底**压入 `mac_mag_wedge`（保证全 S 极朝向机身，吸合即自动居中锁定） |

### 5.2 前壳、透明护屏片与 PCBA 装入

- [ ] **装入铭牌与护屏片**：
  - 将 `mac_badge_inlay` 嵌粘于前壳 `mac_front` 左下角经典铭牌凹槽；
  - 将清洁无尘的 **`mac_petg_lens_0p6mm` 透明 PETG 护屏片**（光滑面朝外，或后期替换为 `44×34×1.5 mm R2` 亚克力）从前壳内侧落入屏幕沉台，边缘可用极细双面胶点贴四角防晃动。
- [ ] **装入按键与 PCBA**：
  - 前壳面朝下平放，依次落入 `mac_chin_k23`（2 颗，K2/K3）与 `mac_chin_k4`（1 颗，K4），轻按确认在孔内顺滑无卡滞；
  - 将凯华 Choc V1 矮轴插稳在 PCBA 正面 `SW1` 热插拔座上；
  - 将完整 PCBA（含已贴绝缘胶带的 2.0" 屏幕）水平稳稳落入 `mac_front` 内部止口，确认屏幕有效视窗居中对齐 CRT 窗框、USB-C 口正对左侧开槽；
  - 右侧装入 `mac_power_slider`（防脱 T 翼卡入前后壳合缝槽、U 槽套住 ALPS 拨柄）与 `mac_reset_pin`（防脱凸缘落入 `45°` 锥座、对准 `RSW1` 侧按按钮，外端 `Φ5.6 mm` 指压帽低于侧壁 `0.25 mm` 但高于 `Φ10 mm` 凹坑底 `0.75 mm`，裸指即可清脆双击进 UF2）；
  - 翻转前壳，正面轻压扣上软驱键帽 `mac_floppy_choc_keycap`，按压测试 4 颗按键回弹清脆。

### 5.3 防穿刺电池仓装入与合壳锁紧

![Y-Z 纵剖面与防穿刺电池隔板结构](./renders/05_section_yz_stackup.png)

- [ ] **检查并拨至 `OFF`**：先将右侧电源开关拨至下方 `OFF` 档。
- [ ] **固定 `704050` 电池**：在 `mac_back` 后壁居中电池位贴两道薄双面胶，将 `704050`（1800 mAh）锂电池**竖直立放贴牢**，保护板（PCM）与红黑引线朝上、靠右侧引出。
- [ ] **插入防穿刺隔板 `mac_battery_shield`**：确认**平印贴床的光滑面朝向锂电池**，沿 `mac_back` 内侧左右滑槽推到底，彻底隔离电池与主控背面未剪排针（保留 `2.20 mm` 刚性安全间隙）；将红黑电池线从隔板右上 `7.6 × 6.5 mm` 过线槽穿出。
- [ ] **连接电池**：
  - **方案 A（裸线直焊推荐）**：将 `704050` 电池红线焊至背面 `PAD_BPLUS`，黑线焊至 `PAD_BMINUS`（受 `SW_PWR` 总开关控制，焊后贴一小片 Kapton 胶带绝缘）；
  - **方案 B（插头直插）**：确认 `A1254H-2P` 端子正负极与丝印一致后插入 `CN1`。
- [ ] **合壳与锁螺丝**：理顺多余线材避免挤压，对齐前后壳止口扣合，从 `mac_back` 下沿旋入 2 颗 **`M2 × 6 mm / 8 mm`** 螺丝（手感拧紧即可，勿大力滑丝）。
- [ ] **拨开电源测试三姿态**：拨动 `SW_PWR` 至上端 `ON`，检查脱线电池启动正常；吸上 `mac_mag_wedge` 拱桥支架，实测 **0° 经典直立 / 30° 后仰桌面小终端 / 25.2° Stream-Deck 微宏键盘** 三种姿态稳固贴合。

![三种磁吸使用姿态：左 0° 直立，中 30° 后仰终端，右 25.2° 微宏键盘](./renders/04_mac_three_poses.png)

---

## 阶段 6：macOS `vibe_bridge` 搭建、中文字库烧录与 AI 联调

将组装好的 Sofle-Dongle 用 USB-C 连上 Mac，即可完成 **W25Q128 16 px 中文字库烧录** 与 **Antigravity / Claude Code / Codex 多 Agent 状态聚合**。

### 6.1 安装 `vibe_bridge` 依赖并探测硬件

```bash
cd host/vibe_bridge
uv sync --extra dev

# 自动扫描第二路 Vibe CDC-ACM 串口，回读固件协议版本与 W25Q128 Flash 容量
uv run vibe-bridge probe
```

预期看到串口路径（如 `/dev/cu.usbmodem...`）、`PONG` 握手成功及 `W25Q128` 16 MB 容量识别结果（首次未烧字库时 `glyphs=0` 属正常）。

### 6.2 一键打包并烧录 16 px GB2312 中文字库到 `W25Q128JV`

```bash
# 从 macOS 系统黑体自动生成 SFNT v1 (7,650 字形约 924 KB) 并经 USB 串口分扇区 CRC32 校验烧录
# 全程约 20–30 秒，烧完自动抽样回读校验并热重载，无需重刷固件
uv run vibe-bridge flash-font --preset gb2312
```

烧录完成后再次执行 `uv run vibe-bridge probe`，即可看到字形数变为 `~7650`，此后 Dongle 屏幕可直接渲染高清中文任务标题与摘要。

### 6.3 接入 Claude Code Hooks 与启动双通道守护进程

```bash
# 1. 先预览即将合并进 ~/.claude/settings.json 的 Claude Code Hooks
uv run vibe-bridge install-claude-hooks

# 2. 确认无误后写入配置（不会覆盖你原有的其他 Hook）
uv run vibe-bridge install-claude-hooks --apply

# 3. 前台试跑双通道守护进程（USB 优先；自动监听 Antigravity / Codex 本地会话日志；拔线自动切 BLE GATT）
uv run vibe-bridge run
```

### 6.4 手动发送测试状态验收屏幕中文与灯效

另开一个终端窗口依次测试各 Vibe 状态（观察彩屏弹窗、中文渲染及 USB 彩虹环 / 纯电池 `LED6` 12% 状态指示）：

```bash
cd host/vibe_bridge
uv run vibe-ctl report think --agent CLAUDE --title "正在重构固件" --detail "编译 ZMK 4.1" --progress 60
uv run vibe-ctl report wait  --agent AGY    --title "等待审批执行" --detail "pytest tests/"
uv run vibe-ctl report err   --agent CODEX  --title "构建失败"     --detail "exit code 1"
uv run vibe-ctl report done  --agent CLAUDE --title "全部通过"     --detail "12/12 tests"
uv run vibe-ctl report idle
```

### 6.5 配置开机自启与拔线 BLE 无线联调

```bash
# 预览 LaunchAgent 配置
uv run vibe-bridge install-launchd

# 写入 ~/Library/LaunchAgents/com.zomosky.sofle-vibe-bridge.plist
uv run vibe-bridge install-launchd --apply

# 立即加载开机自启服务
launchctl load -w ~/Library/LaunchAgents/com.zomosky.sofle-vibe-bridge.plist
```

- **验证双通道无感切换**：保持 `vibe-bridge` 运行，拔掉 Dongle 的 USB-C 线并确认 Dongle 已通过蓝牙连接 Mac（`BT1`），数秒内守护进程日志自动切换至 BLE GATT 通道，重新执行 `vibe-ctl report wait ...`，Dongle 屏幕弹出审批卡片且下巴短暂瞬闪后收敛为左下 `LED6` 12% 低亮状态提示即大功告成。

---

## 阶段 7：日常快捷键速查、电池策略与故障排查 FAQ

### 7.1 机身 4 键 8 动作与键盘快捷控灯

| 按键 | 位置 | 短按动作 | 长按动作 |
| :---: | :--- | :--- | :--- |
| **`K1`** | 右下软驱 Choc 矮轴 | `Enter` + `ACCEPT`（一键批准） | `Cmd + Enter` + `ACCEPT_ALL`（全部采纳） |
| **`K2`** | 左上微动 | `ESC` + `ABORT`（温柔打断） | `Ctrl + C` + `KILL`（硬中止） |
| **`K3`** | 中上微动 | 语音听写开关（青色声纳状态） | `Shift + Tab` + `MODE_CYCLE`（切 AI Plan/Auto 模式） |
| **`K4`** | 左下宽胶囊微动 | 切换屏幕页面（`DASH / PET / SOFLE / VIBE`） | 有待审批 AI 时聚焦 AI 窗口；其余情况在任意页面切至下一套 22 套高清主题并跳转 `PET` 舞台（无宿主时可切 USB/BLE） |

- **机身 4 组双键组合（`BASE` 层，同时按下 75 ms 内触发）**：
  - **`SW2 + SW3`（`K2 + K3`）**：循环切换 9 颗彩虹灯环模式（`RAINBOW / MAC84 / COMET / BREATHE / OFF`）；
  - **`SW3 + SW4`（`K3 + K4`）**：一键切换主机输出通道（`USB / BLE`）；
  - **`SW2 + SW4`（`K2 + K4`）**：切换至**上一套**高清主题并直达 `PET` 舞台；
  - **`SW1 + SW4`（`K1 + K4`）**：循环切换 Dongle 主题自动轮播模式 **`RAND（随机）→ SEQ（顺序）→ LOCK（锁定）`**（顶部不遮挡 Toast 实时提示）。

- **主键盘 `ADJUST` 层控灯**：右手第 1 行紧邻 `OUT_TOG` 右侧绑定 `VIBE_RING_TOG`（手动开/关全环彩虹）与 `VIBE_RING_MODE`（循环 `RAINBOW / MAC84 / COMET / BREATHE / OFF`）。
- **在线改键**：插 USB-C 打开 [ZMK Studio](https://zmk.studio/) 即可免解锁自由重映射全部 64 键与机身 4 键。

### 7.2 供电模式、纯电池 LED 策略与休眠时间表

| 供电模式 | 屏幕刷新与休眠策略 | 9 颗 `SK6812MINI-E` 灯环策略 | 实估续航（`704050` 1800 mAh） |
| :--- | :--- | :--- | :--- |
| **USB 插线** | ~18 FPS 高刷；闲置 10 min 转 4 FPS 防烧屏漂浮屏保；**永不深休眠** | 自动开启 360° 彩虹环（上限 40% 亮度 / 140 mA 硬限幅），10 min 后压暗至 35% | 无限续航 + **`300 mA` 快充（短接 `▲ BOOST`，约 6.5–7.5 h 充满）** |
| **纯电池无线（默认 ECO）** | 活跃 8 FPS（45% 背光）→ 静置 5 s 降 1.6 FPS（18% 背光）→ 10 min 息屏浅休眠 → 60 min 彻底断电深休眠（任意键硬唤醒） | 空闲经 `AO3401A` 彻底断电 **`0.000 mA`**；按键瞬闪 `280 ms`、新通知瞬闪 `1.6 s`；持续状态自动收敛为单颗 **`LED6` 12% 低亮**（暗期断电） | 约 **24–30 天**（日均亮屏交互 2 小时） |

### 7.3 常见故障排查 FAQ

| 故障现象 | 优先排查原因 | 解决方法 |
| :--- | :--- | :--- |
| **刷入 Dongle 固件后 U 盘不自动退出、仅红蓝灯闪且黑屏无反应** | SuperMini / ProMicro 主控预装老版 **`UF2 Bootloader 0.6.0`**（用户区上限仅 `540 KB / 0xAD000`，而 FW 2.5.0 Dongle 固件约 `654 KB`） | 按住/双击 `RSW1` 进入 `NICENANO`，先拖入官方 **`update-nice_nano_bootloader-0.11.0_nosd.uf2`** 升级 Bootloader（确认 `INFO_UF2.TXT` 变为 `0.11.0`），再重刷 `sofle_v21_settings_reset.uf2` 与 `sofle_v21_dongle_studio.uf2` |
| **插 USB 屏幕全白或黑屏无背光** | ① `J_LCD` 排针虚焊或 8 脚线序买反；② 剪脚未绝缘碰触屏幕背板 | 立即断电复查 `GMT020-02-8P` 丝印是否自上而下 `GND..BLK`，检查 `R_BL1/R_BL2` 及 Kapton 绝缘 |
| **屏幕画面上下倒置 180°** | 不同批次 2.0" ST7789V 面板默认扫描方向相反 | 修改 `sofle_dongle.overlay` 中 `mdac = <0xA0>` 为 `<0x60>`，执行 `./build_local.sh dongle_only` 重刷 |
| **9 颗灯环完全不亮或只亮前 N 颗** | ① `Q_RGB (AO3401A)` 或 `R_RGB_DIN` 虚焊；② 第 N 或 N+1 颗 `SK6812MINI-E` 反焊/过热烫损；③ 处于拔线电池模式 | 先插 USB 测试；若前 N 颗正常、第 N+1 颗不亮，重点补焊或更换第 N 颗 `DOUT` 及第 N+1 颗 `DIN`（控温 ≤ 300 °C） |
| **1 拖 2 无线配对不上，只连上一边** | 此前作为独立主手刷过固件，旧 BLE 绑定残留在 NVS 分区 | 三端（Dongle + 左手 + 右手）**全部重新刷一次 `sofle_v21_settings_reset.uf2`**，再依次刷回正式 `.uf2` 并先开 Dongle 后开双半 |
| **`vibe-bridge probe` 找不到串口** | ① 用了纯充电线（无 D+/D- 数据线）；② 同时运行了占用串口的旧进程 | 换带数据传输的 USB-C 线；检查 `ls /dev/cu.usbmodem*` 应出现两路串口（Studio + Vibe）；确认先停掉已有 `vibe-bridge` 进程 |
| **`flash-font` 提示 W25Q128 未就绪** | `U2 (W25Q128JVSIQ)` Pin 1 装反、脚连锡或 `R_FL_CS (10kΩ)` 虚焊 | 断电测 `U2.1 ↔ VCC` 是否为 `10 kΩ`，用助焊膏拖焊 `U2` 全部 8 脚后重试 `probe` |
| **拔掉 USB 立刻熄灭不走电池** | ① `SW_PWR` 处于 `OFF`；② `JP_BAT_RAW` 未短接且未飞 `PAD_MCU_BPLUS`；③ 电池保护板欠压锁死 | 拨 `SW_PWR` 至上方 `ON`；插 USB 充电 10 秒激活电池保护板；核对 `PAD_B+` 到主控 `B+` 通路 |
| **透明 PETG 护屏片发白偏雾** | 使用了纹理 PEI 板、开风扇冷却或层高偏大 | 换用**光滑 PEI 板**、完全关闭风扇、层高 `0.10–0.12 mm` 100% 同向直线慢打；或直接定制 `44×34×1.5 mm R2` 亚克力替换 |
| **13 孔 ProMicro 的 `B- / B+` 是干什么的？要不要焊排针？** | 捷兴泰版把 3.7V 锂电池专用充放电口 `B- / B+` 移到了最靠 USB-C 的第 1 对外排孔（比标准 12 孔多 1 对） | **不要插排针，直接留空悬空！**载板已通过 `CN1/PAD_BPLUS → SW_PWR → JP_BAT_RAW → RAW (Pin 24)` 控电，只切 `2×12P` 排针焊在第 2～13 孔（`006 ↔ Pin 1`、`RAW ↔ Pin 24`）；仅当非标板 `RAW ≠ B+` 时才从 `PAD_MCU_BPLUS` 飞线到该 `B+` 孔 |
| **如何开启 `300 mA` 快充（短接 `▲ BOOST`）？** | 默认仅 `100 mA`，充满 1800 mAh 电池需 ~19 h；短接主控背面 `RST/VCC` 旁 `▲ BOOST` 后升至 `300 mA`（~6.5–7.5 h 充满） | **务必在把 `U1` 焊上载板排针之前**用锡桥短接主控背面 `▲ BOOST`（`704050` + 原装 ALPS `C109335` 300 mA 开关完全承受；仅 `< 500 mAh` 小电芯或非原装 `50 mA` 开关维持 `100 mA`） |
