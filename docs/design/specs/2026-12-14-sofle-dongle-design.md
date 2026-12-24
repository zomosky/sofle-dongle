# Sofle-Dongle v1 完整设计规格书（电路 + 固件 + 结构）

> **所属工程**：`sofle-stack`（基于 Sofle RGB v2.1 改进版无线分体键盘全栈工程）  
> **创建日期**：2026-12-14  
> **设计定位**：小巧精致的 1.3 寸带屏 USB/BLE 双模 ZMK 接收器，同时作为桌面 Vibe Coding 快捷与状态控制终端。

---

## 1. 设计目标、边界与反目标

### 1.1 核心目标
1. **稳定低延迟 + 真双模便携**：插主力机 USB 时作为免驱有线 HID 键盘（支持进 BIOS、休眠唤醒、ZMK Studio 实时改键，协议层延迟约 3.75 ms）；拔下 USB 后切内置电池走 BLE 连接笔记本/平板（支持 5 槽切换），无需改动现有左右手键盘硬件与外壳。
2. **完整保留 `sofle-stack` 既有联动体验**：重构自定义 C 模块为 1 对 2 中枢转发，保留 13 种 RGB 同步、双边 USB 供电解锁 `USB+`（260 mA）、软关机同步、`EYES` 双屏联动大眼与 `WALK` 跨屏小猫，同时保留原版直连蓝牙固件作为备份编译产物。
3. **小巧精致的非对称桌面交互**：1.3 寸 128×64 OLED 显示更丰富信息；配置 **1 颗凯华 Choc V1 矮轴 + 3 颗微动按键**（非一字排开的紧凑错落布局），支持 ZMK Studio 实时映射 Vibe Coding 高频快捷键。
4. **超低功耗少灯多色状态指示**：仅用 **2 颗独立低功耗贴片三色 RGB LED**（硬件 PWM 驱动，熄灭时 `0.000 mA` 绝对零静态漏电），用不同颜色与灯效表达系统连接、电量、按键及 Vibe Coding 状态。
5. **严格的供电与休眠策略**：
   - 物理拨动开关硬切断锂电池 `B+`；
   - **纯电池供电**：操作时 `8 FPS` → 闲置 `5 s` 自动降到 `~1.6 FPS` 低刷省电 → 闲置 **`10 分钟`（`600000 ms`，5–15 min 可配）** 浅休眠熄屏 → 闲置 **约 1 小时（`3600000 ms`）** 进入 System OFF 深休眠并切断 `EXT_POWER`；按机身任意按键（矮轴或微动）即可硬件唤醒；
   - **USB 供电**：**高刷 16–20 FPS** 流畅展示桌面宠物/仪表数据，闲置 10 分钟切换低像素占空比防烧屏屏保，**永不进入深休眠**（已在本地 ZMK 源码 `activity.c` 验证原生支持）。
   - **开发分支**：在独立分支 `feat/dongle-v1`（通过 `git worktree` 隔离，不打扰 `main`）上完成全部固件、电路与外壳开发。
6. **软硬双预留扩展能力**：
   - **硬件预留**：PCB 板边引出 8-Pin 扩展接口（`VCC / GND / I2C / LED_DATA / 4× 空闲 GPIO`）；
   - **软件预留**：V1 先落地纯本地状态灯与快捷键，同时确认并预留 USB 宿主机状态推送通道架构（V2 无需改板即可对接 AI Agent 思考/待审批/完成灯效与弹窗）。

### 1.2 非目标（V1 不做）
- V1 不做第三方 ESB 私有 2.4G 与 BLE 并发双栈（避免 Timeslot 射频冲突与 ZMK `main` 版本断层）。
- V1 不实现宿主机侧 macOS/CLI Vibe Coding 守护脚本与第二路 USB CDC 协议解析（仅完成可行性验证、接口预留与固件内部状态 API 解耦）。
- V1 不改动现有 Sofle 左右手 PCB、外壳与 Zippo 盒结构。

### 1.3 反目标（必须避免）
- 不使用 `SK6812MINI-E` 堆叠多颗指示灯（每颗自带 ~0.8 mA 静态漏电，背离超省电诉求）。
- 不从键盘电池取电或外露带电 Pogo Pin（避免飞线破坏现有外壳及包内短路风险）。
- 不允许 Dongle 在纯电池深休眠后无法通过自身按键唤醒。

---

## 2. 方案对比与决策记录

| 决策维度 | 备选方案 | 最终选定与理由 |
| :--- | :--- | :--- |
| **无线协议架构** | A. ZMK 原生 BLE Dongle（USB+BLE）<br>B. ESB 2.4G + BLE 并发魔改<br>C. ESP32-S3 BLE→USB 桥接 | **选 A**：稳定支持 ZMK Studio、USB+BLE 双模及自定义 GATT/Behavior 双屏与 RGB 同步，延迟与可靠性最平衡。 |
| **主板与屏幕集成度** | A. 自画载板 PCB + 矮装 Pro Micro nRF52840 + 1.3" I2C SH1106 模组<br>B. 全自研 E73 模组主板 + 30-pin FPC 裸屏<br>C. E73 主板 + 1.3" I2C 模组 | **选 A（并排大电版）**：JLC 仅打 2 层空板即可手焊，零射频/充电调试风险，复用与 Sofle 同款的 ProMicro nRF52840 与既有 BOM；背面将主控与 `502535` 500 mAh 电池左右并排布置，整机控在约 `51.0 × 60.0 × 17.0 mm`（极薄且不牺牲续航）。 |
| **状态 LED 选型** | A. 2 颗分立共阳 SMD RGB LED（PWM 直驱 + 1.5k/2.2kΩ 限流）<br>B. 1~4 颗 `SK6812MINI-E` | **选 A**：熄灭静态漏电 `0.000 mA`（`SK6812` 为 `~0.8 mA/颗`），点亮单通道仅 `0.7~1.3 mA`，且与 OLED 浅休眠熄屏独立；同时在扩展口保留 `P0.06 + 330Ω` 焊盘以备外接灯带。 |
| **按键布局与选型** | A. 1 颗凯华 Choc V1 矮轴 + 3 颗微动（非对称错落）<br>B. 4 颗微动一字排开<br>C. 4 颗 Choc 矮轴一字排开 | **选 A**：整机宽度紧贴 1.3" 屏幕（约 `42 mm`），右侧大键保留机械矮轴解压/主确认手感，左侧 3 颗微动双排错落排布紧凑顺手。 |
| **供电方式** | A. Dongle 内置 500 mAh 锂电 + 物理拨动开关<br>B. 从键盘电池飞线/磁吸取电 | **选 A**：完全不破坏现有 Sofle 外壳与 PCB，无双充电 IC 倒灌与外露触点短路隐患。 |

---

## 3. 硬件与电路设计规格（`pcb/Sofle-Dongle-v1`）

### 3.1 PCB 物理与 DFM 规格
- **板材与工艺**：2 层 FR-4，板厚 `1.60 mm`，铜厚 `1 oz`，嘉立创标准工艺。
- **目标尺寸**：**`47.0 × 56.0 mm`**（四角 `R2.5 mm` 圆角）：
  - 正面（`+Z`）：上部居中放置 1.3" SH1106 模组（`35.4 × 33.5 mm`），下部留出 `22.5 mm` 纵深，充裕容纳双状态 LED 导光区、`SW1` 凯华 Choc V1 矮轴（右侧）与 `SW2..SW4` 非对称双排微动区（左侧）；
  - 背面（`-Z`）：左侧放置 `U1` ProMicro nRF52840（`18.0 × 33.3 mm`），右侧预留 `26.5 × 37.0 mm` 净空并排放置 `502535`（`25.0 × 35.0 × 5.0 mm`，500 mAh）锂电池，避免主控与电池垂直叠放导致增厚。
- **DFM 约束**（沿用 `sofle-stack` 标准）：
  - 信号过孔 `0.55 / 0.30 mm`（焊环 `0.125 mm`），电源/地缝合过孔 `0.60 / 0.30 mm`（焊环 `0.150 mm`）；
  - 电源线宽 `0.50–0.80 mm`，信号线宽 `0.20–0.25 mm`，顶底层全铺 `GND` 铜皮；
  - **电池 `B+` 直连与防误接跳线**：按 [BUILD_GUIDE.md](../../../BUILD_GUIDE.md#L198-L200) 已核实的同款 `ProMicro nRF52840`（捷兴泰 / Nologo，兼容 `nice!nano v2`）特性，主控 `Pin 24 (RAW)` 与 `B+` 在板内直通（`0 Ω`）。本载板专供 nRF52840，因此在 `BAT_POS → U1 Pin 24 (RAW)` 间设置**默认铜箔预连的 2 焊盘跳线 `JP_BAT_RAW`**（零飞线实现供电+开关+USB 充电），同时保留 `PAD_BPLUS / PAD_BMINUS` 备用过孔焊盘，以兼容万一遇到 `RAW` 与 `B+` 不通的冷门批次（割断 `JP_BAT_RAW` 后飞线至主控 `B+` 即可）。

### 3.2 核心器件选型与 BOM 复用
| 位号 | 器件型号 / 规格 | 立创编号（参考） | 复用情况与设计说明 |
| :--- | :--- | :--- | :--- |
| `U1` | ProMicro nRF52840（淘宝捷兴泰 / Nologo，兼容 `nice!nano v2`，不焊排针） | 与键盘同款 | 焊接在载板背面左侧（`-Z`），采用标准 `2.54 mm` PTH 焊盘（`Φ1.00 mm` 孔，不依赖邮票孔），用剪短直插排针矮装（板间净距 `~1.0–1.5 mm`，总高 `~4.8 mm`），Type-C 口朝后（`-Y`）；默认保留 `100 mA` 充电电流（不短接 `BOOST`，配 `500 mAh` 电池约 5h 充满，温升低） |
| `J_OLED` | 1.3" SH1106 128×64 I2C 4P 模组（通用 `35.4 × 33.5 mm`） | 成品模组 | 正面顶部安装；板载 `JP_OLED_VCC / JP_OLED_GND` 两组 3 焊盘 SMD 跳线，**同时兼容 `VCC-GND-SCL-SDA` 与 `GND-VCC-SCL-SDA` 两种线序**；外框与视窗 Y 偏移在 `src/dongle_config.py` 参数化，到手实测后可一键重出上壳 |
| `SW1` | 凯华 Choc V1 矮轴（PG1350）+ 热插拔座 | `C5184524` | 位于正面右下区，主确认 / 解压 / 休眠唤醒键；支持热插拔换轴 |
| `SW2..SW4` | 凯华静音方形微动（`6×6×7.3 mm`） | `C455280` 等 | 位于正面左下区呈“上 2 下 1”非对称错落排布，配 3D 打印一体导向柱小键帽 |
| `LED1, LED2` | 1615 / 0606 共阳极贴片三色 RGB LED | `C2890364`（XL-1615RGBC） | 正面屏幕下方双状态灯，配外壳 `Φ2.0 mm` 透明耗材导光柱 |
| `R1..R6` | 0603 限流电阻：`1.5 kΩ × 4`（R/B）、`2.2 kΩ × 2`（G） | 通用 0603 | 3.3V 下单通道工作电流约 `0.7–1.1 mA`（视觉亮度均衡、极省电） |
| `SW_PWR` | **原装 ALPS `SSSS811101`** 侧拨贴片开关（额定 `300 mA @ 5V`，行程 `1.5 mm`） | **`C109335`**（直接复用键盘备件） | 串联在 `B_RAW+ → BAT_POS` 之间，安全覆盖 100 mA 充电电流；位于外壳右侧壁，配 `1.5 mm` 行程硬限位拨杆（沿用 `sofle_power_slider` 结构） |
| `RSW1` | `TS-1088-AR02016` 贴片轻触复位微动 | `C720477`（复用） | 位于右侧壁偏后，配合内缩 `0.45 mm` 顶杆防误触，双击进 Bootloader |
| `CN1` | 长江 `A1254WR-S-2P` 1.85 mm 超薄卧贴电池座 | `C272975`（复用） | 接 **`502535`（`25 × 35 × 5.0 mm`，500 mAh）** 带保护板软包锂电；旁留 `PAD_BPLUS / PAD_BMINUS` 备用焊盘 |
| `J_EXP` | 8-Pin `2.54 mm` 侧出/沉板扩展排针焊盘 | 通用 | 位于背面/侧边预留口，带可拆 TPU 防尘塞 |
| `C1..C3` | `10 µF 0805 × 1` + `100 nF 0603 × 2` | 通用 | `VCC` 电源主去耦与 OLED 局部去耦 |
| `R_LED_EXP` | `330 Ω 0603` 串联阻尼电阻 | 通用 | 串联在 `P0.06 → J_EXP.LED_DIN`，扩展外接 WS2812/SK6812 时零额外器件 |
| `R_PU1, R_PU2` | `4.7 kΩ 0603` I2C 上拉电阻（DNP 预留） | 通用 | 1.3" 模块通常自带上拉，默认不焊 |

> **设计裁决（供核对）**：
> - `SW_PWR` 统一锁定原装 ALPS `SSSS811101`（`300 mA`），避免低电流兼容开关（`50 mA`）被 100 mA 充电电流过载；
> - `SW2..SW4` 采用凯华方形静音微动（`6×6×7.3 mm`），行程约 `0.3 mm`、触感清脆柔和且与 Choc 矮轴高度衔接自然；
> - `U1` 使用标准 `2.54 mm` 通孔剪短排针矮装，无需主控带邮票孔，兼容所有批次淘宝 ProMicro nRF52840。

### 3.3 Pro Micro nRF52840 完整 24 引脚分配表
| `U1` 引脚 | Pro Micro 标识 | nRF52840 GPIO | 分配网络 | 功能与说明 |
| :---: | :---: | :---: | :--- | :--- |
| 1 | `TX0` | `P0.06` | `EXP_LED` | 经 `330 Ω` 接 `J_EXP` Pin 5（预留外接 SK6812/UART TX） |
| 2 | `RX1` | `P0.08` | `KEY_CHOC` | **SW1 凯华 Choc V1 矮轴**（低有效+内部上拉，支持深休眠唤醒） |
| 3, 4, 23 | `GND` | `GND` | `GND` | 公共地 |
| 5 | `D2` | `P0.17` | `I2C_SDA` | 1.3" SH1106 `SDA` + `J_EXP` Pin 3 |
| 6 | `D3` | `P0.20` | `I2C_SCL` | 1.3" SH1106 `SCL` + `J_EXP` Pin 4 |
| 7 | `D4` | `P0.22` | `KEY_M2` | **SW2 微动**（低有效+内部上拉，支持深休眠唤醒） |
| 8 | `D5` | `P0.24` | `KEY_M3` | **SW3 微动**（低有效+内部上拉，支持深休眠唤醒） |
| 9 | `D6` | `P1.00` | `KEY_M4` | **SW4 微动**（低有效+内部上拉，支持深休眠唤醒） |
| 10 | `D7` | `P0.11` | `LED1_R` | **系统状态 RGB LED1 — 红**（PWM0 Ch0，低有效，串 `1.5 kΩ`） |
| 11 | `D8` | `P1.04` | `LED1_G` | **系统状态 RGB LED1 — 绿**（PWM0 Ch1，低有效，串 `2.2 kΩ`） |
| 12 | `D9` | `P1.06` | `LED1_B` | **系统状态 RGB LED1 — 蓝**（PWM0 Ch2，低有效，串 `1.5 kΩ`） |
| 13 | `D10` | `P0.09` | `LED2_R` | **Vibe 状态 RGB LED2 — 红**（PWM1 Ch0，低有效，串 `1.5 kΩ`，nice!nano 已默认开启 `nfct-pins-as-gpios`） |
| 14 | `D16` | `P0.10` | `LED2_G` | **Vibe 状态 RGB LED2 — 绿**（PWM1 Ch1，低有效，串 `2.2 kΩ`） |
| 15 | `D14` | `P1.11` | `LED2_B` | **Vibe 状态 RGB LED2 — 蓝**（PWM1 Ch2，低有效，串 `1.5 kΩ`） |
| 16 | `D15` | `P1.13` | `EXP_IO1` | `J_EXP` Pin 6（空闲 GPIO，可扩展 EC11 A 相 / 按键 / 蜂鸣器） |
| 17 | `A0` | `P1.15` | `EXP_IO2` | `J_EXP` Pin 7（空闲 GPIO，可扩展 EC11 B 相 / 按键） |
| 18 | `A1` | `P0.02` | `EXP_AIN0` | `J_EXP` Pin 8（空闲 GPIO / 12-bit ADC 通道） |
| 19 | `A2` | `P0.29` | `TP_A2` | 板载测试/扩展焊盘（ADC 备用） |
| 20 | `A3` | `P0.31` | `TP_A3` | 板载测试/扩展焊盘（ADC 备用） |
| 21 | `VCC` | `3.3V (EXT_PWR)` | `VCC` | 受板载 `P0.13` 控制的 3.3V 电源轨：供 1.3" OLED、LED1/2 共阳极、`J_EXP` Pin 1 |
| 22 | `RST` | `RESET` | `RESET` | 接 `RSW1` 复位微动 |
| 24 | `RAW` | `B+ / BAT_POS` | `BAT_POS`（经 `JP_BAT_RAW`） | 同款 `nice!nano v2 / Nologo ProMicro52840` 内部 `RAW↔B+` 直通，经 `JP_BAT_RAW` 默认连至 `SW_PWR` 后端 `BAT_POS`（零飞线）；仅限 3.7V 锂电专用载板，严禁插 5V ATmega32U4 主控 |

### 3.4 预留扩展接口定义（`J_EXP`，8-Pin 2.54 mm）
`1: VCC(3.3V)` · `2: GND` · `3: I2C_SDA(P0.17)` · `4: I2C_SCL(P0.20)` · `5: LED_DIN(P0.06, 含330Ω)` · `6: IO1(P1.13)` · `7: IO2(P1.15)` · `8: IO3/AIN0(P0.02)`

可无痛扩展：外置 EC11 编码器、压电蜂鸣器/线性马达震动提示、I2C 温湿度/环境光传感器、额外微动或外接灯带。

### 3.5 功耗与续航预算（以 `502535` 500 mAh 锂电估算）
| 工作状态 | OLED 功耗 | LED1+LED2 功耗 | nRF52840 射频与主控 | 合计估算 | 500 mAh 理论续航 |
| :--- | :---: | :---: | :---: | :---: | :---: |
| **纯电池活跃（8 FPS / 5s 后 1.6 FPS 低刷 + 单灯柔和常亮）** | ~8–12 mA | ~0.8–1.5 mA | ~1.5 mA | **~11–15 mA** | **~33–45 小时** |
| **纯电池浅休眠（10 min 后熄屏，灯熄灭）** | `< 0.01 mA` | `0.000 mA` | ~1.2 mA（BLE 保持） | **~1.2 mA** | **~17 天**（实际 1h 后进深休眠） |
| **纯电池深休眠（1 h 后 System OFF）** | `0.000 mA`（VCC 断） | `0.000 mA`（VCC 断） | ~0.03 mA（GPIO 唤醒监听） | **~30 µA** | **数月** |
| **物理拨动开关关闭** | `0` | `0` | `0` | **0 µA** | 仅电芯自放电 |

---

## 4. ZMK 固件架构设计（集成至 `firmware/`）

### 4.1 关键工程验证结果（已查证本地 `.west-workspace/zmk`）
1. **纯电池 1 小时深休眠 / USB 永不深休眠**：本地源码 [activity.c](../../../firmware/.west-workspace/zmk/app/src/activity.c#L78) 在调用 `sys_poweroff()` 前严格判断 `if (inactive_time > MAX_SLEEP_MS && !is_usb_power_present())`。因此仅需配置：
   - `CONFIG_ZMK_IDLE_TIMEOUT=600000`（10 分钟浅休眠，处于 5–15 min 甜点，可在 `sofle_dongle.conf` 自由调整）
   - `CONFIG_ZMK_SLEEP=y`
   - `CONFIG_ZMK_IDLE_SLEEP_TIMEOUT=3600000`（1 小时 = 3,600,000 ms，仅纯电池生效）
2. **深休眠硬件按键唤醒**：本地源码 [pm.c](https://github.com/zmkfirmware/zmk/blob/main/app/src/pm.c) 在 `zmk_pm_suspend_devices()` 中跳过标记了 `wakeup-source;` 的设备。将 `SW1..SW4` 挂在 `zmk,kscan-gpio-direct` 节点并声明 `wakeup-source;`，System OFF 期间按任意一颗机身键即可立刻硬件唤醒；同时 `ext_power` 会正常挂起切断 `VCC`。
3. **Vibe Coding 宿主机状态推送（V2 可行性确认）**：
   - nRF52840 USBD 拥有 **8 IN + 8 OUT** 端点；当前 USB HID 键盘（1 IN）+ ZMK Studio `snippet_studio_rpc_usb_uart`（2 IN + 1 OUT）仅占用 3 IN + 1 OUT，**剩余 5 IN + 7 OUT 端点**。
   - V2 只需在 `&zephyr_udc0` 下新增第二个 `zephyr,cdc-acm-uart` 节点（`vibe_status_uart`），macOS/Linux 即可免驱枚举出独立串口，Claude Code / Antigravity / Codex Hook 直接向该串口写入单行指令（如 `VIBE THINK\n`、`VIBE WAIT Approve?\n`、`VIBE DONE\n`）即可驱动 `LED2` 变色/呼吸并在 1.3" OLED 弹出提示，**与 ZMK Studio 和 HID 键盘完全隔离零冲突，且不需要任何硬件改动**。

### 4.2 既有自定义模块重构（保持 100% 兼容现有键盘功能）
改造 [sofle_oled_screen.c](../../../firmware/module/src/sofle_oled_screen.c) 与 [sofle_rgb_engine.c](../../../firmware/module/src/sofle_rgb_engine.c)：
1. **解耦“主控角色”与“左右手身份”**：
   - 新增 Kconfig：`CONFIG_SOFLE_HALF_LEFT`、`CONFIG_SOFLE_HALF_RIGHT`、`CONFIG_SOFLE_IS_DONGLE`。
   - 废除以 `IS_CENTRAL_HALF` 判断左右手的逻辑（`EYES` 左右眼方向、`WALK` 跨屏坐标边界、`CAPS` 左手键灯等一律改读 `IS_LEFT_HALF`）。
2. **中枢 1 对 N 广播同步**：
   - Central 端（无论是原版左手主控还是新版 Dongle）同步 RGB 状态、OLED 双屏相位、翻页和软关机时，遍历 `source = 0 .. (CONFIG_ZMK_SPLIT_BLE_CENTRAL_PERIPHERALS - 1)` 逐一调用 `zmk_split_central_invoke_behavior(source, ...)`。
   - 双边 USB 供电解锁（`USB+` 260 mA）：Central 端改为维护长度为 `CONFIG_ZMK_SPLIT_BLE_CENTRAL_PERIPHERALS` 的对端 GATT 连接与供电状态数组；Dongle 模式下，**当且仅当左手和右手都插上 USB 时**（不依赖 Dongle 自身 USB），自动向双边同步解锁 `USB+`。
   - **软关机（`SOFTOF`）Dongle 语义**：在键盘 `ADJUST` 层触发软关机时，自定义中枢行为向 `source 0`（左手）和 `source 1`（右手）广播软关机命令，让两半键盘立即切断 `VCC` 进入无键帽唤醒的微安级掉电（防止装入 Zippo 盒压键误开机）；**Dongle 本体保持不关机**（插 USB 维持常开；纯电池模式下装包直接拨右侧 `ALPS SSSS811101` 物理开关硬断电，日常闲置 1 小时自动进深休眠并由机身 `SW1..SW4` 唤醒）。
   - 保持 `CONFIG_ZMK_SPLIT_BLE_CENTRAL_PERIPHERALS=1`（原版直连模式）时行为与当前固件完全一致。

### 4.3 新增 Dongle Shield 与模块
1. **新建 Shield**：`firmware/config/boards/shields/sofle_dongle/`（含 `Kconfig.shield`、`Kconfig.defconfig`、`sofle_dongle.overlay`、`sofle_dongle.conf`、`sofle_dongle.keymap` 或复用统一 keymap 扩展 4 键）。
   - `ZMK_SPLIT_ROLE_CENTRAL=y`、`ZMK_SPLIT_BLE_CENTRAL_PERIPHERALS=2`、`BT_MAX_CONN=7`、`BT_MAX_PAIRED=7`
   - `ZMK_USB=y`、`ZMK_BLE=y`、`ZMK_STUDIO=y`、`ZMK_STUDIO_LOCKING=n`
   - `ZMK_SPLIT_BLE_CENTRAL_BATTERY_LEVEL_FETCHING=y`、`ZMK_SPLIT_BLE_CENTRAL_BATTERY_LEVEL_PROXY=y`
   - **64 键物理布局**：60 键 Sofle 矩阵 + 4 颗 Dongle 直连按键（`RC(5,0)..RC(5,3)`），在 ZMK Studio 中全部可视化可改键。
2. **V1 默认 4 键 Vibe Coding 快捷映射（可随时在 ZMK Studio 修改）**：
   - `SW1`（右侧 Choc 矮轴大键）：**确认 / Accept**（默认 `RET`，或长按/切层支持 `Cmd+Enter`）
   - `SW2`（左上微动）：**打断 / 取消**（默认 `ESC`）
   - `SW3`（中上微动）：**语音听写 / Vibe 模式切换**（触发自定义 `&sofle_vibe` 行为：发送快捷键如 `LC(SPACE)` / 可改键，同时翻转 `LED2` 青色呼吸指示状态）
   - `SW4`（左下宽微动）：**切换 Dongle 屏幕页**（长按或配合组合键切换 USB/BLE 输出通道 `&out OUT_TOG`）
3. **1.3" SH1106 128×64 像素仪表盘（`sofle_dongle_screen.c`）**：
   - 延续 `sofle-stack` 1-bit 锐利像素风（黑底白字防烧屏 + 每 30 秒 `±1 px` 像素微移）；
   - **分级自适应刷新率**：
     - **USB 供电**：活跃时 **16–20 FPS 高刷**（~50–60 ms 帧周期），让宠物、WPM 滚动曲线与弹窗丝滑流畅；闲置 10 分钟后进入低像素占空比防烧屏星空微动画屏保（2–4 FPS），永不黑屏、永不深休眠；
     - **纯电池供电**：沿用 Sofle 同款省电节奏——操作时 **`8 FPS`**（125 ms），无按键超过 5 秒自动降至 **`~1.6 FPS`**（625 ms）低刷，闲置 **10 分钟** 发送 `display_blanking_on()` 熄屏（`<10 µA`），闲置 **1 小时** 进 System OFF 切断 `EXT_POWER`；
   - **顶部常驻栏（16 px）**：输出通道（`USB` / `BT1..5` 与连接态）+ **三电量条（`D / L / R` 百分比）** + 当前层标签 + `CAPS` 反白块；
   - **主区域（48 px，4 页可切 + 可选自动轮播）**：
     - 页 1 **仪表盘数据页**：实时 WPM 折线图 + 累计按键里程 + 供电/刷新状态（`USB 20F` / `BAT 8F/2F`）+ 电池深休眠倒计时；
     - 页 2 **桌面宠物页**：128×64 宽屏版 Bongo Cat / Luna 互动动画（随打字速度与 Caps Lock 切换状态）；
     - 页 3 **键盘状态总览页**：左右手在线态（`L-OK / R-OK`）、大字号层级/修饰键、键盘 RGB 模式与功率档位、`SW1..SW4` 机身快捷简称；
     - 页 4 **Vibe Coding 状态页**：本地语音/专注状态与按键触发反馈（并预留 V2 宿主机 AI 状态大字弹窗）。
4. **双 PWM 超省电 RGB 驱动（`sofle_dongle_led.c`）**：
   - 使用 Zephyr `pwm-leds` 驱动 `LED1`（PWM0）与 `LED2`（PWM1），最高占空比软限幅（默认 35% 已足够清晰，可按需调高），熄灭时释放 PWM 归零功耗。
   - **状态配色表**：
     - `LED1`（系统/通道）：USB 柔和暖白（仅切换/充电提示时亮，常驻可设微光或熄灭省电）、BT1–5 蓝/青/绿/紫/橙短闪提示、Caps Lock 珊瑚红常亮、低电量（≤15%）每 6 秒暗红轻闪；
     - `LED2`（Vibe / 交互）：按键触发短脉冲反馈、语音/专注态青色慢呼吸；**预留统一 C 接口 `sofle_dongle_vibe_set_state(enum vibe_state, const char *msg)`**，供 V2 宿主机串口直接驱动（思考=蓝呼吸、待审批=琥珀双闪、完成=翠绿常亮 5 秒、报错=红快闪）。
5. **构建矩阵扩展（`firmware/build.yaml`）**：
   - 新增 3 个 Dongle 套件产物：`sofle_v21_dongle_studio.uf2`、`sofle_v21_left_periph.uf2`、`sofle_v21_right_periph.uf2`；
   - 保留原有 3 个直连模式产物：`sofle_v21_left_studio.uf2`、`sofle_v21_right.uf2`、`sofle_v21_settings_reset.uf2`。

---

## 5. 参数化 3D 外壳与结构设计（`src/dongle_*.py`，Bambu X2D）

### 5.1 整机形态与紧凑非对称布局
- **目标外廓尺寸**：约 **`51.0 × 60.0 × 17.0 mm`**（前端高 ~13.8 mm、后端高 ~20.2 mm，约 **`6°` 柔和微仰角**桌面控制台坡度，兼顾桌面对视视角与掌心精致薄感）。
- **正面布局草图**：
  ```text
  ┌──────────────────────────────────┐  ← 51.0 mm 宽（背面并排容纳主控+502535）
  │     ┌──────────────────────┐     │
  │     │ USB  D98 L92 R88  L0 │     │  1.3" SH1106 沉台护窗（居中）
  │     │ WPM 68 ▁▂▄▆█▅▃ [CAT] │     │  （内置 1.0/1.5mm 透明亚克力片）
  │     └──────────────────────┘     │
  │      (●) SYS         (●) VIBE    │  2× Φ2.0 mm 透光导光孔（直对 LED1/2）
  │    ┌──────┐ ┌──────┐ ┌─────────┐ │
  │    │  K2  │ │  K3  │ │         │ │  左下：3 颗微动（上 2 独立方帽 +
  │    └──────┘ └──────┘ │  CHOC   │ │        下 1 宽条药丸帽）
  │    ┌───────────────┐ │   K1    │ │  右下：1 颗凯华 Choc V1 矮轴大键
  │    │      K4       │ └─────────┘ │
  │    └───────────────┘             │
  └──────────────────────────────────┘
    背面：Type-C 拱槽（偏左对准 U1）+ 8P 扩展口 TPU 防尘塞
    右侧：1.5mm 硬限位电源拨杆（联动 ALPS SSSS811101）+ 内缩 0.45mm 复位顶杆
    底部：2 颗隐藏 Φ6×2 mm 钕磁铁（复用键盘规格）+ 4 颗硅胶脚垫浅槽
  ```

### 5.2 垂直 Z 轴叠层预算（以 PCB 顶面为 `Z = 0.0 mm`，无主控/电池叠放）
- **PCB 之上（`Z > 0`）**：
  - `SW1` Choc V1 轴体顶面约 `Z = +5.0 mm`，配矮键帽顶面约 `Z = +8.5 mm`；
  - 1.3" SH1106 模组贴近 PCB 安装（留 `1.5 mm` 矮垫高避让过孔），屏幕玻璃顶面约 `Z = +4.5 mm`，上方内置 `1.5 mm` 亚克力护屏与 `0.8 mm` 顶盖面框，上壳操作面齐平在 `Z ≈ +7.0 mm`（Choc 键帽自然微露 `~1.5 mm`，微动键帽与面板齐平或微凸 `~1.0 mm` 防误触）。
- **PCB 之下（`Z < 0`，主控与电池左右并排）**：
  - PCB 厚度 `1.6 mm`（`Z = 0.0 .. -1.6 mm`）；
  - **左区（`-Z`）**：`U1` ProMicro nRF52840 剪短排针矮装（总探出约 `4.8 mm` → `Z = -1.6 .. -6.4 mm`），下方留 `0.8 mm` 净空；
  - **右区（`-Z`）**：`502535` 软包锂电（`25.0 × 35.0 × 5.0 mm`）平贴独立电池仓，顶部留 `0.6 mm` 防穿刺缓冲垫（`Z = -1.6 .. -7.2 mm`，与 `SW1` Choc 热插拔座在 XY 上严格错开不重叠！）；
  - 底部封闭外壳壁厚 `2.6 mm`（内藏 2 颗 `Φ6×2 mm` 磁铁 + 底面 `0.6 mm` 封闭表皮）→ 下壳底面位于 `Z = -9.8 mm`（按 `6°` 底座倾角前薄后厚过渡）；
  - **整机基准厚度**：`7.0 + 9.8 = 16.8 mm`（Choc 键帽最高点 `~18.3 mm`），实打实控制在 ~17 mm 级别。

### 5.3 打印工艺与装配（匹配 Bambu X2D）
- 沿用 `sofle-stack` 免外侧支撑的凸幂次过渡曲面（最大悬垂 ≤ 40°），PETG / ASA 均可直接打印；
- 上下壳使用 4 颗 `M2 × 6/8 mm` 沉头螺丝 + 热熔螺母或铜柱锁紧（螺丝全藏底面，外观无外露紧固件）；
- 配套输出：`dongle_top`、`dongle_bottom`、`dongle_power_slider`、`dongle_reset_pin`、`dongle_keycap_k234`（3 颗防卡死带导向肩微动键帽）、`dongle_exp_plug`（TPU 95A 扩展口塞），以及一套完整的 `scripts/blender_verify_dongle.py` BVH 零干涉校验与工程剖视渲染脚本。

---

## 6. 实施阶段与验证标准

1. **阶段 1：ZMK 固件重构与 Docker 编译验证**
   - 重构 `sofle_oled_screen.c` & `sofle_rgb_engine.c` 支持 1 对 2 中枢同步；
   - 新增 `sofle_dongle` Shield、`sofle_dongle_screen.c`、`sofle_dongle_led.c` 与 64 键布局；
   - 验收：本地 Docker `./build_local.sh` 一次编出全部 6 个 `.uf2`（3 个原版直连 + 3 个 Dongle 套件），零编译警告/错误，确认 `CONFIG_ZMK_SLEEP` / `wakeup-source` / `ZMK_STUDIO` / `EXT_POWER` 在生成的 `.config` 与 `zephyr.dts` 中全部按规格生效。
2. **阶段 2：EasyEDA Pro 电路与 PCB 设计**
   - 按本规格编写 `pcb/` 规格真源、原理图与 PCB 布局布线脚本（沿用 `pcb/eda_scripts` 规范），导出嘉立创打样 Gerber、BOM、CPL、交互式焊接向导与 3D STEP；
   - 验收：DRC 0 报错、网表 100% 匹配引脚表、关键机械定位与 `src/dongle_config.py` 坐标一致。
3. **阶段 3：`build123d` 参数化外壳与 Blender BVH 校验**
   - 新增 `src/dongle_config.py`、`src/dongle_case.py`、`scripts/build_dongle.py`、`scripts/blender_verify_dongle.py`；
   - 验收：Blender BVH 静态装配与微动/拨杆/Choc 键帽行程干涉均为 `0.00 mm`，导出可直接切片的 STEP / STL / Bambu `.3mf` 与渲染图。

> **证据边界说明**：本阶段完成后的固件编译、嘉立创EDA实盘 ERC/DRC 与 Blender BVH 校验均属于数字仿真/编译验证；最终的射频距离、充电温升、1 小时纯电池深休眠唤醒实测及透明 PETG 打印公差需在嘉立创实板焊接与 Bambu X2D 实打装配后完成实物验收。

---

## 7. 最终定版修订与仿真验证记录（Mini Apple Macintosh 128K 磨砂透明 PETG 版）

在完成初版规格后，根据外观、握持体积、多角度 Type-C 与嘉立创EDA实盘仿真要求，最终定版修订如下：

1. **外观、4:3 麦金塔大屏与独立防穿刺电池仓定版（`src/dongle_config.py`、`src/dongle_case.py`）**：
   - 造型定版为经典 **Mini Apple Macintosh 128K** 磨砂透明 PETG 机身，总尺寸 **`59.6 W × 35.6 D × 65.6 H mm`**，取消所有外壳 LED 导光开孔，改由两颗对称顶部内置 1615 共阳极 RGB 经磨砂半透 PETG 自然柔光扩散；
   - **2.0 寸 4:3 全彩 IPS 麦金塔大屏（方案 1）**：升级为 **`GMT020-02`（ST7789V，320×240 横屏 4:3，`51.2 × 35.7 mm` 模组，`47.8 × 34.6 mm` 玻璃，有效显示区 `40.80 × 30.60 mm` = `1,248 mm²`）**，较 1.54" SSD1309（`614 mm²`）显示面积直接翻倍（**2.03×**）、高度几乎翻倍且 **100% 水平居中**（`X = 0.00`）；8P 2.54mm 排针置于右侧短边（`J_LCD`，远离左侧 ProMicro，中间留出 `18.2 mm` 走线通道）；
   - **立放 `603450` 电池扩容与独立防穿刺电池仓**：采用立放 **`603450`（1200 mAh，34×50×6.0 mm 裸电芯 + 顶部 3 mm PCM 保护板）**，容量为 `502535` 的 **2.4 倍**；在 `mac_back` 左右内壁一体成型垂直滑槽，装配时滑入独立平印的 **`1.20 mm` 实心 PETG 防穿刺隔板（`mac_battery_shield`，`54.2 × 55.4 × 1.20 mm`）**，将电芯与 ProMicro 背面 24 根锐利针脚（`2.560 mm` 隔离距）和 USB-C 金属壳（`0.760 mm` 隔离距）彻底物理隔离，右上角高区过线槽引导 JST 线至 `CN1`；
   - **全姿态磁吸系统（方案 B：机身 6 颗隐藏磁铁 + 1 个流线镂空悬浮拱桥双角度磁吸支架 `mac_mag_wedge`）**：
     - **机身内置 6 颗 `Φ6×2 mm` 钕磁铁（全部内埋盲孔，零打印暂停）**：底座保留 2 颗（`X = ±15.0 mm`）用于 `0°` 直立桌面磁吸防倾；后壳在立放 `603450` 电池（`X = ±17.0`）两侧完全空置的侧走廊内新增 **4 颗后背隐藏磁铁**（`X = ±22.6 mm`，将电池仓净宽扩至 `36.95 mm`，沿后背斜面间距 `Δs = 24.14 mm`，外侧留 `0.60 mm` 磨砂透明封皮，打完从内部点胶压入），直接支持平躺防滑及吸附显示器金属支架/机箱/磁吸洞洞板；
     - **第 10 个可打印件 `mac_mag_wedge`（`54.0 × 50.55 × 12.37 mm`，同色半透磨砂 PETG，零支撑平印）**：以左右双侧 `9.8 mm` 流畅 C 型镂空拱翼（带椭圆减重槽、底腹 C 型收腰与 `0.85 mm` 倒角）+ `34.4 mm` 中央大镂空通窗 + 上下两道悬空横梁取代实心楔块（减重 >55%，正面近乎隐形），内嵌 4 颗同轴 `Φ6×2 mm` 磁铁（吸力 ~1.1 kgf），**一次磁吸在主机后背即可免拆免翻面切换双角度**：
       - **姿态 1（`30°` 半仰桌面控制台，`60°` 屏面仰角）**：主机后底座缘与拱桥支脚 `C1-C2` 精确共面贴桌（`30 mm` 双点支撑跨度，重心居中，重按软驱矮轴绝不晃倒）；
       - **姿态 2（`25.2°` Stream-Deck 倾角宏键盘）**：直接向后放倒到双拱 `50 mm` 平直脊背，屏幕与 4 颗按键朝向指尖；
       - **姿态 3（0.5 秒拔下磁吸支架）**：恢复纯净 `0°` 经典直立麦金塔或金属挂壁形态。
   - **标准 `1.50 mm` 亚克力护屏适配**：前壳 CRT 护屏沉台由 `1.20 mm` 调整为标准 **`1.50 mm`**（与 Sofle 主键盘同厚、通用易买；CRT 内斜框深微调为 `2.10 mm`，对 2.0" IPS 玻璃仍完整保持 `0.40 mm` 保护气隙），同时后壳顶部提手装饰槽收浅至 `1.40 mm` 以在电池 PCM 上方保留 `1.00 mm` 实心密封顶壁。
   - **单 Type-C 多角度无干涉退让槽**：位于机身左侧后偏上（`Z = 41.0 mm`），全姿态兼容直插 / 90° L 弯头 / 360° 磁吸旋转头；
   - **背面 8-Pin `J_EXP` 外壳封闭**：PCB 保留 8 针贴片排针焊盘与 330 Ω 阻尼电阻，后壳默认实心封闭，未来扩展时将 `expose_jexp_hatch = True` 重打后壳即可；
   - **实件级机电联合规格**：承载 PCB 定版 **`54.0 × 56.0 mm`**，`SW1` 定位在 `(38.50, 9.20) mm`，`J_LCD` 8P 排针定位在 `(51.90, 37.20) mm`（`rot = 270°`），`U1` 定位在 `(17.05, 35.00) mm`，`SW_PWR` 位于右侧下方 `(52.10, 20.50)`，`RSW1` 位于右侧上方 `(52.20, 51.50)`，`MH1/MH2` 位于 `(2.50, 2.50)` / `(51.50, 2.50) mm`；
   - **外置 16 MB SPI NOR 素材 Flash（直接实焊 `U2: W25Q128JVSIQ`，SOIC-8 208mil，`C97521`）**：
     - 与 2.0" ST7789V 共用 `SPI3`（`P0.20 SCK` / `P0.17 MOSI` / `P0.06 MISO`），独立片选 `CS1 = P0.31`（配 `R_FL_CS` 10 kΩ 上拉 `C25804` 防开机/刷屏误触发 + `C4` 100 nF 就近去耦 `C14663`）；`/WP` 与 `/HOLD` 直连 `VCC`；
     - 电源取自 `EXT_POWER`（`P0.13` 开关 3.3V 轨），纯电池 1 小时深休眠物理断电 `0.000 µA`，唤醒待机仅 ~10 µA（支持 DPD 深度掉电 `~1 µA`）；
     - 置于 `54.0 × 56.0 mm` 载板背面 `(39.00, 36.00)` 空旷区（厚 `1.85 mm`，距 ProMicro `1.419 mm`、距防穿刺隔板 `6.130 mm`，**外壳尺寸零改动**）。
   - **充电电流安全约定**：受限于电源硬开关 `ALPS SSSS811101` 的 `300 mA` 额定电流，ProMicro nRF52840 保持默认 **`100 mA`** 充电电流（不短接 `BOOST` 500 mA 焊盘）。
2. **ZMK 固件升级为 2.0 寸 ST7789V 320×240 全彩麦金塔控制台 + 16 MB `W25Q128JV` 驱动**：
   - `sofle_dongle.overlay` 在 `&spi3`（`24 MHz` 全双工）下同时挂载 `CS0` `mipi_dbi_lcd → sitronix,st7789v`（`320×240`、`mdac = <0x60>`、RGB565 + `CONFIG_LV_COLOR_16_SWAP=y`）与 `CS1` `ext_flash: w25q128jv@1`（`jedec,spi-nor`、`jedec-id = [ef 40 18]`、`16 MB`、支持 `has-dpd`，预划 3 个命名分区：`ext_fonts 4 MB` / `ext_sprites 8 MB` / `ext_assets 4 MB`），并配 `PWM2 Ch0`（`P0.29` 经 `100 Ω` + `100 kΩ`）独立背光调光；
   - 摒弃整屏大画布，改用纯 LVGL 9 控件树 + 10% VDB 条带缓冲，实现 **USB 活跃 18 FPS / 85% 背光 → USB 闲置 10 min 4 FPS 暗色防烧屏屏保 / 25% 背光 → 纯电池活跃 8 FPS / 45% 背光 → 纯电池 5 s 降频 1.6 FPS / 18% 背光 → 纯电池 10 min 关背光 0% + `SLPIN` 熄屏 → 纯电池 1 小时 System OFF + `EXT_POWER` 断电** 的全场景省电曲线。
3. **立创商城实时核验器件编号与 3D 模型（嘉立创EDA专业版 `Sofle-Dongle-v1-Mac`）**：
   - `U2` 16 MB SPI Flash `W25Q128JVSIQ`（**`C97521`**）、`R_FL_CS` 10 kΩ 上拉（**`C25804`**）、`J_LCD` 2.0 寸 8P 排针/排母（**`C124383`**）、`R_BL1` 100 Ω（**`C22775`**）、`R_BL2` 100 kΩ（**`C25803`**）、`SW1` 凯华 Choc V1 热插拔座 `CPG135001S30`（**`C5333465`**）、`SW2..SW4` `3×4×2 mm` 轻触微动（**`C26638`**）、`LED1/2` 成兴光 `XL-1615RGBC-RF` 1615 共阳极 RGB（**`C965840`**）、`J_EXP` 2×4P 贴片排针（**`C9900022998`**）、`SW_PWR` 原装 ALPS `SSSS811101`（**`C109335`**）、`RSW1` `TS-1088-AR02016`（**`C720477`**）、`CN1` `A1254WR-S-2P`（**`C272975`**）、其余阻容（`C22843/C4190/C23138/C14663/C15850`），共 **17/17 颗立创商城实测 3D 模型**已全部绑定至嘉立创EDA工程库。
4. **实测数字验证汇总**：
   - **ZMK 固件 Docker 构建**：`sofle_v21_dongle_studio.uf2`（957 KB，Flash `59.00%`，RAM `46.76%`，已实查 `.config` 确认 `CONFIG_SPI_NOR=y`、`CONFIG_SPI_NOR_INIT_PRIORITY=90`、`CONFIG_ST7789V=y`、`CONFIG_LV_COLOR_DEPTH_16=y`、`CONFIG_LV_COLOR_16_SWAP=y`、`CONFIG_ZMK_IDLE_TIMEOUT=600000`、`CONFIG_ZMK_IDLE_SLEEP_TIMEOUT=3600000`、`CONFIG_ZMK_STUDIO=y` 全部生效）；
   - **嘉立创EDA专业版实盘校验**：16 个工程库器件（17/17 实测 3D）+ 5 分区原理图 ERC 通过（`30/30` UniqueIds，`schDrcPass: true`）；`54.0 × 56.0 mm` 双层 PCB 30 颗器件 + 2 颗 M2 安装孔 + 32/32 条网络 100% 走通（509 段走线 + 75 颗过孔含 24 颗 GND 缝合过孔 + 顶底层 GND 铺铜），实测飞线 **`ratlines = 0`**、间距/连接/铜皮/钻孔 DRC 报错 **`0`**、30 器件 103 电气引脚网表逐脚 100% 一致（仅剩 1 条 `.eprj3` 界面缓存引发的非电气 `Netlist Error` 提示，详见 `live_easyeda_report.json`）；
   - **Blender 实件级 66/66 静态 + 满行程动态 BVH 零干涉验证（`failed = 0`）**：10 个可打印结构件（含 `mac_mag_wedge` 双角度磁吸块）+ 21 个高保真实物模型（含 4 颗后背隐藏磁铁 `ref_rear_magnets`、`U2 W25Q128JVSIQ` SOIC-8 实体、`SW_PWR` + 拨杆、`RSW1` + 内缩复位杆、`J_EXP` 8P、2.0" `51.2×35.7 mm` ST7789V 模组、ProMicro 24 焊锡圆包与 24 根 `1.40 mm` 锐利背面针尖、插入态 Type-C 插头、`1.20 mm` 防穿刺隔板、立放 `603450` 电芯与 PCM 导线），**66/66 组检查全部 PASS**（详见 [`out/dongle_interference_report.md`](../../../out/dongle_interference_report.md)）。
5. **打印前结构深查修复记录（2026-12-15）**：
   - **修复跨合模缝夹紧**：为 `mac_back` 补齐右侧 `SW_PWR` 拨杆槽与 `RSW1` 内缩复位孔/限位沉台（与 `mac_front` 在 `Y = 13.00` 合模缝无缝贯通），拨杆全 `±0.75 mm` 滑动净空 `0.500 mm`，复位杆净空 `0.250 mm`；
   - **修复后壳 M2 夹紧柱**：将 `mac_back` 两颗 M2 螺柱向前延伸至 `Y = 11.30 mm`（距 PCB 背面 `0.10 mm`），与前壳螺柱共同双向夹紧载板，拧螺丝不再导致 PCB 弯翘；
   - **修复软驱矮轴键帽满行程触底**：将 `mac_floppy_choc_keycap` 裙边由 `3.4 mm` 精简为 `2.2 mm`，在 **`+2.80 mm` 满行程按压到底**时仍与前壳及轴体保持 `0.151 mm` 以上的自由间隙。
6. **同步渲染与工程复核图集（`renders/`）**：
   - 正面 3/4 磨砂透明 PETG 主视觉（2.0" 4:3 CRT 居中大屏）：[`01_mac_front_hero.png`](../../../renders/01_mac_front_hero.png)
   - 背面 3/4 封闭后壳 + 散热百叶 + 多角度 Type-C 槽：[`02_mac_rear_louvers.png`](../../../renders/02_mac_rear_louvers.png)
   - 10 件套 + 21 实件完整爆炸装配图（含双角度磁吸块）：[`03_mac_exploded.png`](../../../renders/03_mac_exploded.png)
   - 三模式桌面展示（`0°` 直立 / 磁吸 `30°` 控制台 / 磁吸 `25.2°` 宏键盘）：[`04_mac_three_poses.png`](../../../renders/04_mac_three_poses.png)
   - 双角度磁吸块侧面共面着地验证视图：[`09_wedge_side_profile.png`](../../../renders/09_wedge_side_profile.png)
   - Y-Z 中轴纵剖（前屏→载板→ProMicro/W25Q128→`1.20 mm` 防穿刺隔板→立放 `603450`）：[`05_section_yz_stackup.png`](../../../renders/05_section_yz_stackup.png)
   - X-Y 横剖（`Z = 42 mm` Type-C 插头 + ProMicro + W25Q128 + 隔板 + 电芯）：[`06_section_xy_usbc_battery.png`](../../../renders/06_section_xy_usbc_battery.png)
   - 半透 X-Ray 内部全件透视：[`07_xray_internals_3q.png`](../../../renders/07_xray_internals_3q.png)
   - 去后壳背面全 25 元件真实 PCBA 装配特写：[`08_rear_open_electronics.png`](../../../renders/08_rear_open_electronics.png)
   - 全 30 元件 PCBA 双面微距摄影棚全景（4K 实板走线 + ENIG 沉金 + 丝印 + 2.0" 麦金塔 UI）：[`10_pcb_dual_showcase.png`](../../../renders/10_pcb_dual_showcase.png)
   - PCBA 正面双对照渲染（装屏成品 vs 卸屏裸板走线与丝印）：[`11_pcb_front_detail.png`](../../../renders/11_pcb_front_detail.png)
   - PCBA 背面全 25 元件高清微距特写：[`12_pcb_rear_detail.png`](../../../renders/12_pcb_rear_detail.png)
7. **正式对外/搭建手册交付文档**：
   - 整机完整工程与搭建手册：[`DONGLE_GUIDE.md`](../../../DONGLE_GUIDE.md)
   - 同步更新版 PCB 规格书：[`pcb/DESIGN_SPEC.md`](../../../pcb/DESIGN_SPEC.md)
