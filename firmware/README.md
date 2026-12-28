# Sofle-Dongle v1 · ZMK 4.1 独立 1 拖 2 固件工程（FW 2.5.0）

本目录包含完整的 **1 拖 2 无线套件 ZMK 固件源码、Devicetree / Kconfig 配置、本地 Docker 一键编译脚本以及预编译 `.uf2` 产物**，涵盖接收器主机（Central Dongle）与 Sofle 左/右手从机（Peripherals），可独立克隆并完整编译。

![FW 2.5.0 新增 #22 RX-0 独角兽高达三机体本体与变形预览（含神圣结晶透出）](./dongle_unicorn_gundam_preview.png)

![FW 2.5.0 锐利斜切赛博眼 / 3D 等高线低频翻滚 / DONUT 远近缩放专项升级预览](./dongle_3upgrades_preview.png)

![FW 2.5.0 全 22 套主题实时按键与修饰键反馈预览](./dongle_keyfx_demo_preview.png)

![FW 2.5.0 新增 12 套全彩高清主题总览预览](./dongle_themes_hd_new11_preview.png)

![FW 2.5.0 经典 10 套主题与 Sofle 映射预览](./dongle_screen_preview.png)

![FW 2.5.0 经典麦金塔开机与浅睡唤醒过场预览](./dongle_boot_wake_preview.png)

![FW 2.5.0 8 套全彩高清 1000 键打字里程碑彩蛋预览](./dongle_milestone_eggs_preview.png)

> 实时像素级 GIF 动图位于 [`previews/`](./previews/)：[`dongle_wake_hello_anim.gif`](./previews/dongle_wake_hello_anim.gif)、[`dongle_3upgrades_anim.gif`](./previews/dongle_3upgrades_anim.gif)、[`dongle_unicorn_gundam_anim.gif`](./previews/dongle_unicorn_gundam_anim.gif)、[`dongle_keyfx_demo_anim.gif`](./previews/dongle_keyfx_demo_anim.gif)、[`dongle_4themes_upgraded_anim.gif`](./previews/dongle_4themes_upgraded_anim.gif)、[`dongle_themes_hd_new11_anim.gif`](./previews/dongle_themes_hd_new11_anim.gif)、[`dongle_themes_anim.gif`](./previews/dongle_themes_anim.gif)、[`dongle_boot_wake_anim.gif`](./previews/dongle_boot_wake_anim.gif)、[`dongle_milestone_eggs_anim.gif`](./previews/dongle_milestone_eggs_anim.gif)。

## 1. 硬件映射基线（Rev 2.2.1 主板）

| 模块 | 规格 | GPIO / 总线映射 |
| :--- | :--- | :--- |
| **主控** | ProMicro nRF52840 / nice!nano v2 | `nice_nano@2.0.0//zmk`（Central + ZMK Studio） |
| **2.0 寸彩屏** | `GMT020-02-8P` `ST7789V` 320×240 IPS | `spi3`（`MOSI=P0.17`, `SCK=P0.20`, `CS0=P1.13`, `DC=P1.15`, `RST=P0.02`, `BL=P0.29` PWM2, IRQ Priority 3） |
| **外置 Flash** | `W25Q128JVSIQ` 16 MB SPI Flash | 复用 `spi3`（`MISO=P0.06`, `CS1=P0.31`），存放 16 px GB2312 中文字库 |
| **9 颗彩虹灯环** | 9× `SK6812MINI-E` 环绕串链 | `spi2`（`DIN/MOSI=P0.11`, 虚拟 `SCK=P1.11`, IRQ Priority 3）+ `AO3401A` 高侧断电门（`P1.04` 低有效，关灯 0.000 mA 漏电） |
| **机身 4 按键** | `SW1` Choc 软驱主轴 + `SW2/SW3/SW4` 微动 | 直连 GPIO（`P0.08 / P0.22 / P0.24 / P1.00`），声明 `wakeup-source` 支持深休眠硬件唤醒 |
| **双通道通信** | USB-C 双 CDC-ACM + 加密 BLE GATT | 串口 1 为 ZMK Studio，串口 2 为 Vibe Coding 状态通道；拔线自动切换至 BLE GATT |

## 2. 固件核心能力（FW 2.5.0）

- **左右键盘 100% 功能保留（1 拖 2 协同）**：
  - **20 套竖屏 OLED 主题**：10 套独立模式（含 4 套 3D）+ 10 套双屏跨半联动模式（含 4 套 3D），支持 5 分钟随机不重复洗牌轮播、晶振锁相 125 ms 环形时钟零撕裂同步、`BASE` 层全部 9 组 7 秒全屏彩蛋组合键；
  - **开机与浅睡唤醒过场动画**：冷启动 / 复位 / 深睡唤醒播放 3.6 秒 10 主题缩略图胶片滚动进度条 + 扫描线过渡（左手展示 P1–P10，右手展示 P11–P20）；浅睡唤醒播放 1.05 秒 CRT 束线展开 + 目标页缩略图靶框 + 本半手电量过渡；
  - **方案 B 互补顶栏**：主机 `USB/BT1..5`、OS 图标与双电量留在 Dongle 彩屏，左右键盘 OLED 仅显示本半手电量/动画 `CHG`、3 格信号、同步层加粗胶囊及互补遥测（左手 `LNK/PWR` + WPM/时长/按键数，右手 `RGB` 灯效/亮度/色相/轮播）；
  - **50 FPS 省电限流 RGB**：通过 `IS_LEFT_HALF` 解耦左右手矩阵、镜像坐标、`1–5`/`6–0` 查电进度条与 3 字节 GATT 遥测；
  - **全三端蓝牙稳定性加固**：片内定期校准 32 kHz RC（4 s 周期、`MAX_SKIP=0`、`500 ppm`）、`BT_CTLR_XTAL_ADVANCED=n`、`+8 dBm` 发射功率、NVMC 3 ms 分片擦除、15 ms 谐波对齐连接间隔、`ZLI` 零延迟射频中断、EasyDMA TWIM + Priority 3 中断降级、低优先级队列 NVS 写盘与无锁预打包同步。
- **Dongle 彩屏开机/唤醒过场、全局进度条与 4 大视图**：
  - **顶栏全局状态与细长通知**：顶部菜单栏实时显示 `USB/BT`、三端电量（含充电 `+`/`CHG`）、Vibe AI 并发徽标或按住态修饰键 `C/S/A/G`、`CAP` 与当前层，底部 2 px 细条全页追踪休眠/屏保进度（70% 琥珀、90% 红）；切换页/主题/灯环时在顶栏弹出细长彩色胶囊 Toast（零遮挡主画布）；
  - **1984 经典麦金塔冷开机（`3.6 s`）与仿 Apple 手写快速唤醒（`1.65 s`）**：冷开机保留 System 1.0 点阵桌面、6 色苹果菜单栏与 `WELCOME TO SOFLE MAC` 经典启动窗（同步 20 套 OLED 缩略图胶片 + 迷你 Sofle + 6 色彩虹进度条）；浅睡快速唤醒升级为 **仿 Apple 开机/新系统液态虹彩手写动画**，每次唤醒交替实时绘制英文连写 `hello.` 与中文行楷笔顺 `你好`（压感毛笔 + 发光笔尖星芒 + 斜向扫光 + 极简电量进度细线 + `230 ms` CRT 光圈切入主界面），9 颗灯环同步环扫同色系流光；
  - **9 颗 `SK6812MINI-E` 彩虹环与键盘同源指示/代表灯效**：与 Sofle 键盘统一状态色语——`CAPS` 开启时压暗背景并点亮顶部三灯 + 麦金塔铭牌玫瑰红呼吸灯（纯电池单灯零漏电）、切换通道/配对时 2 s 空间槽位灯（`USB` 暖白 / `BT` 已连翠绿 / 重连慢闪冰蓝 / 待配对快闪青紫）+ 断连持续徽标提醒、`Layer 1/2/3`（青/琥珀/紫）层指示、打字微光增强，并新增默认 **`THEME`（代表主题联动灯效）** 模式（自动跟随 Page 1 当前主题配色与形态如独角兽红/蓝/绿/金，非 Page 1 同步键盘 RGB 色相；`SW2+SW3` 切换 `THEME / OFF / RAINBOW / MAC84 / COMET / BREATHE`）；
  - **8 套全彩高清 1000 键打字里程碑彩蛋（`7.0 s`，与左右 OLED 实时同步 + 灯环主题脉冲）**：每敲满 1,000 键自动触发（也支持 `OLED_EGG` 与 `BASE` 层全部 9 组彩蛋组合键手动点播），复用全屏 `160×120`（2× 满屏 `320×240`）RGB565 画布搭配原生 `320×240` 抗锯齿毛玻璃里程碑 HUD 与底部倒计时条，呈现跨年海湾烟花倒影、超级单体龙卷风闪电、双程星际巨龙吐息、四幕飞碟劫持影院、炽焰流星雨陨石撞击、重型火箭级间分离、月夜深海巨鲸双跃、黑洞坍缩超新星脉冲星；
  - **Page 0 · DASH 实时仪表盘**：大字 WPM + 峰值 + 开机时长 + 背光、持久化累计按键、键盘 RGB 详情/档位、24 柱 WPM 波形及 Dongle 主题 / 键盘 OLED / 休眠三进度条；
  - **Page 1 · 22 套全彩高清舞台主题 + 底部 OLED 同源遥测与三进度条**：
    - 经典 10 套：`MAC 1984`、`HELLO 1984`、`TOASTERS`、`BONGO v3`、`LUNA v2`、`WALK v2`、`EYES v3`（复刻 OLED 锐利斜切赛博眼）、`RAINBOW EQ`、`MATRIX`、`SYNTHWAVE`；
    - 新增 12 套高清主题：`SONAR RADAR`、`AQUARIUM`、`STAR DUEL`、`STORM COAST`、`3D B-DNA HELIX`、`3D/4D POLYHEDRA`、`3D SATURN`（带深空流星）、`3D CONTOUR FLYOVER`（Voxel-Space 3D 立体等高线飞掠 + 低频优雅 360° 翻滚视角）、`3D TRENCH`、`3D WEB DONUT.C`（等宽 ASCII `donut.c` + 镜头远近缩放视差）、`3D WARP NCC`，以及 **`RX-0 UNICORN GUNDAM`（日式机战 SRW 10 组 `88×66` 4-bit 像素原画：1 号机本体→红毁灭→蓝完美 DE 翼盾→神圣光之结晶体翠绿实体结晶透出，以及 2 号机报丧女妖与 3 号机菲尼克斯各自独立本体→半开变形→毁灭模式）**；
    - **全 22 套主题实时按键与修饰键反馈 + `RAND/SEQ/LOCK` 轮播**：通过 `zmk_keycode_state_changed` + `hid_indicators` 驱动每套主题对 `CAPS/SHIFT/CTRL/ALT/GUI/SPACE/ENTER/TAB/BSPC/ESC` 的专属动态特效及右下角无遮挡活跃胶囊；支持 30 s 不重复随机洗牌（`RAND`）/ 顺序（`SEQ`）/ 锁定（`LOCK`），机身快捷组合：`K4 长按` 全局切下一套主题（有 AI 等待/报错时优先拉起窗口）、`SW2+SW4` 上一套主题、`SW1+SW4` 切换轮播模式、`SW2+SW3` 切 9 灯环效、`SW3+SW4` 切 USB/BLE；
  - **Page 2 · Sofle 实时键位映射、双 OLED 20 页同步镜像与 OLED/休眠双进度条**；
  - **Page 3 · Vibe Coding AI 终端大屏**（扁平图标树防栈溢出，W25Q128 16 px 中文渲染，支持 USB CDC-ACM 与 BLE GATT 双通道）。
- **`ADJUST` 层防误触重启/刷机与软关机**：保留键盘左右 1.5 s 长按 `V=BOOT_L*` / `B=RST_L*` / `N=RST_R*` / `M=BOOT_R*`，并新增 Dongle 本体 Central 域 1.5 s 长按 `0=RST_D*` / `BSPC=BOOT_D*` 与 `\|=SOFTOF*` 广播键盘双半边软关机。

## 3. 预编译产物（[`out/`](./out/)）

| 固件文件 | 刷入目标 | 体积 | 说明 |
| :--- | :--- | :---: | :--- |
| `sofle_v21_dongle_studio.uf2` | **Sofle-Dongle 接收器** | `1.3 MB` | Central 主机 + FW 2.5.0（Flash `83.16%` / RAM `84.04%`）：22 套全彩高清主题 + 仿 Apple `hello.`/`你好` 手写快速唤醒 + 键盘同源 `CAPS`/连接/层/`THEME` 代表灯效 + RX-0 三机体变形 + 全主题按键反馈 + OLED 同源三进度条/`RAND/SEQ/LOCK` + 9 灯环 + 双通道 Vibe + BLE 加固 + Studio |
| `sofle_v21_left_periph.uf2` | **Sofle 左手键盘** | `724 KB` | Peripheral 从机（20 套 OLED + 开机/唤醒过场动画 + 方案 B 顶栏 + 50 FPS RGB + BLE 稳定性加固） |
| `sofle_v21_right_periph.uf2` | **Sofle 右手键盘** | `724 KB` | Peripheral 从机（20 套 OLED + 开机/唤醒过场动画 + 方案 B 顶栏 + 50 FPS RGB + BLE 稳定性加固） |
| `sofle_v21_settings_reset.uf2` | **首次配对前清槽用** | `103 KB` | 三台主控首次 1 拖 2 配对前先刷此固件清空旧蓝牙绑定 |

> [!IMPORTANT]
> **刷入 Dongle 固件前务必先核对 nRF52840 的 UF2 Bootloader 版本（需 `>= 0.9.0`，推荐 `0.11.0`）！**
> - 市面常见 SuperMini / ProMicro nRF52840 兼容板出厂常预装老旧的 **`UF2 Bootloader 0.6.0`**（可在 `NICENANO` U 盘里的 `INFO_UF2.TXT` 查看）。
> - `0.6.0` 将用户程序分区上限写死在 `0xAD000`（**540 KB**），而 FW 2.5.0 Dongle 固件（含 LVGL 9 + 22 套高清主题 + OLED 同源遥测 + ZMK Studio）程序本体约 **654 KB**（`82.55%`，`0x26000..0xC9xxx`）。直接用 `0.6.0` 刷入会出现 **复制完 U 盘不自动弹出、拔插后仅红蓝灯闪且黑屏无反应** 的现象。
> - **升级方法（10 秒完成，无需烧录器）**：前往 [Adafruit_nRF52_Bootloader Releases](https://github.com/adafruit/Adafruit_nRF52_Bootloader/releases) 下载官方 `update-nice_nano_bootloader-0.11.0_nosd.uf2`（对应 `nice!nano` / `nRF52840-nicenano`），双击复位键进入 `NICENANO` 后先拖入该升级包，等待自动重启并重新检查 `INFO_UF2.TXT` 显示 `0.11.0`（用户分区扩展至 `0xED000` / 796 KB），再按顺序刷入 `sofle_v21_settings_reset.uf2` 与 `sofle_v21_dongle_studio.uf2`。

## 4. 本地 Docker 一键编译

确认 Docker Desktop 正在运行后，在 `firmware/` 目录执行：

```bash
cd firmware

# 默认编译完整 1 拖 2 套件全部 4 个 .uf2（Dongle + 左从机 + 右从机 + settings_reset）
./build_local.sh

# 仅编译核心 3 件（Dongle + 左从机 + 右从机）
./build_local.sh dongle

# 按需单独增量编译（检测 .conf / .overlay / .keymap / Kconfig 变动会自动触发 pristine 重建与配置校验）
./build_local.sh dongle_only   # 仅接收器
./build_local.sh left_periph   # 仅左手从机
./build_local.sh right_periph  # 仅右手从机
./build_local.sh reset         # 仅配对重置固件
./build_local.sh update        # 更新 ZMK / Zephyr 源码依赖
./build_local.sh clean         # 仅清空本套件构建缓存（不误删共享 workspace 内其他工程缓存）
```

> 若网络环境需要代理拉取 ZMK/Zephyr，脚本默认使用 `ZMK_DOCKER_PROXY=http://host.docker.internal:7890`，可在执行前按需覆写环境变量；也可通过 `ZMK_WEST_WORKSPACE` 或在 `firmware/.west-workspace` 建立软链复用已有的 ZMK/Zephyr 源码缓存。
