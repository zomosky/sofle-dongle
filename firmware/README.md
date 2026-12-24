# Sofle-Dongle v1 · ZMK 4.1 独立 1 拖 2 固件工程（FW 2.4.0）

本目录包含完整的 **1 拖 2 无线套件 ZMK 固件源码、Devicetree / Kconfig 配置、本地 Docker 一键编译脚本以及预编译 `.uf2` 产物**，涵盖接收器主机（Central Dongle）与 Sofle 左/右手从机（Peripherals），可独立克隆并完整编译。

![FW 2.4.0 10 套主题与 Sofle 映射预览](./dongle_screen_preview.png)

## 1. 硬件映射基线（Rev 2.2.1 主板）

| 模块 | 规格 | GPIO / 总线映射 |
| :--- | :--- | :--- |
| **主控** | ProMicro nRF52840 / nice!nano v2 | `nice_nano@2.0.0//zmk`（Central + ZMK Studio） |
| **2.0 寸彩屏** | `GMT020-02-8P` `ST7789V` 320×240 IPS | `spi1`（`SCK=P1.13`, `MOSI=P1.15`, `CS=P0.02`, `DC=P1.11`, `RST=P0.10`, `BL=P0.09` PWM） |
| **外置 Flash** | `W25Q128JVSIQ` 16 MB SPI Flash | 复用 `spi1`（`MISO=P0.29`, `CS=P0.31`），存放 16 px GB2312 中文字库 |
| **9 颗彩虹灯环** | 9× `SK6812MINI-E` 环绕串链 | `spi3`（`DIN=P0.11`）+ `AO3401A` 高侧断电门（`P1.04` 低有效，关灯 0.000 mA 漏电） |
| **机身 4 按键** | `SW1` Choc 软驱主轴 + `SW2/SW3/SW4` 微动 | 直连 GPIO（`P0.22 / P0.24 / P1.00 / P0.17`），声明 `wakeup-source` 支持深休眠硬件唤醒 |
| **双通道通信** | USB-C 双 CDC-ACM + 加密 BLE GATT | 串口 1 为 ZMK Studio，串口 2 为 Vibe Coding 状态通道；拔线自动切换至 BLE GATT |

## 2. 固件核心能力（FW 2.4.0）

- **Page 1 · 10 套麦金塔 / 像素宠物 / 复古动效舞台**（共享 `150×76` 原生 RGB565 缓冲，2× 邻近放大无锯齿，零 LVGL 堆碎片）：
  1. `MAC 1984`（System 1.0 Finder 桌面 + 6 色苹果栏 + 微笑麦金塔 + 软盘/废纸篓）
  2. `HELLO 1984`（1984 发布会手写 `hello.` + 彩虹条 + 桌面时钟）
  3. `TOASTERS`（经典 After Dark 飞翔烤面包机）
  4. `BONGO v3`（高细节 Bongo Cat + 朝向自身旋转 180° 的发光 Sofle 分体键盘）
  5. `LUNA v2`（暮色山林奔跑像素小狗）
  6. `WALK v2`（月夜屋顶橘猫追小鱼干）
  7. `EYES v2`（赛博霓虹大眼 + 敲击视线追踪）
  8. `RAINBOW EQ`（6 色复古 16 段频谱 + 示波器）
  9. `MATRIX`（翠绿数字雨 + 十六进制键码 HUD）
  10. `SYNTHWAVE`（1984 落日山脉 + 霓虹透视网格）
- **Page 2 · Sofle 实时键位映射与双 OLED 主题同步**：6×4 独立键帽矩阵 + 左右半手迷你竖屏 OLED 窗口，实时镜像左右键盘当前主题与电量状态。
- **Page 3 · Vibe Coding AI 终端大屏**：联动 [`host/vibe_bridge/`](../host/vibe_bridge/) 接收多 Agent 任务状态（支持 W25Q128 16 px 抗锯齿中文渲染），机身 `SW1` 软驱轴确认、`K2` 打断、`K3` 语音/快捷、`K4` 切页或长按拉起待审批窗口。
- **USB / 电池双态灯光与休眠**：
  - USB 供电：高刷屏幕 + 全灯环彩虹/状态动效，永不深休眠；
  - 纯电池供电：屏幕自动降帧，5–15 分钟阶梯浅休眠、1 小时深休眠（按任意机身键 0.3 秒唤醒）；灯环自动切换为低功耗模式（仅单颗低亮状态灯，按键/通知时短暂亮起）。

## 3. 预编译产物（[`out/`](./out/)）

| 固件文件 | 刷入目标 | 说明 |
| :--- | :--- | :--- |
| `sofle_v21_dongle_studio.uf2` | **Sofle-Dongle 接收器** | Central 主机 + FW 2.4.0 彩屏/灯环/Vibe 通道 + ZMK Studio |
| `sofle_v21_left_periph.uf2` | **Sofle 左手键盘** | Peripheral 从机（保留左手 OLED 与 RGB 联动） |
| `sofle_v21_right_periph.uf2` | **Sofle 右手键盘** | Peripheral 从机（保留右手 OLED 与 RGB 联动） |
| `sofle_v21_settings_reset.uf2` | **首次配对前清槽用** | 三台主控首次 1 拖 2 配对前先刷此固件清空旧蓝牙绑定 |

## 4. 本地 Docker 一键编译

确认 Docker Desktop 正在运行后，在 `firmware/` 目录执行：

```bash
cd firmware

# 默认编译完整 1 拖 2 套件全部 4 个 .uf2（Dongle + 左从机 + 右从机 + settings_reset）
./build_local.sh

# 按需单独增量编译
./build_local.sh dongle_only   # 仅接收器
./build_local.sh left_periph   # 仅左手从机
./build_local.sh right_periph  # 仅右手从机
./build_local.sh reset         # 仅配对重置固件
./build_local.sh update        # 更新 ZMK / Zephyr 源码依赖
./build_local.sh clean         # 清空本地构建缓存
```

> 若网络环境需要代理拉取 ZMK/Zephyr，脚本默认使用 `ZMK_DOCKER_PROXY=http://host.docker.internal:7890`，可在执行前按需覆写环境变量。
