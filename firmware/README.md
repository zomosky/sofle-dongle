# Sofle-Dongle v1 · ZMK 4.1 独立 1 拖 2 固件工程（FW 2.5.0）

本目录包含完整的 **1 拖 2 无线套件 ZMK 固件源码、Devicetree / Kconfig 配置、本地 Docker 一键编译脚本以及预编译 `.uf2` 产物**，涵盖接收器主机（Central Dongle）与 Sofle 左/右手从机（Peripherals），可独立克隆并完整编译。

![FW 2.5.0 专属 Vibe Coding 五大看板娘与 50 FPS 柔和呼吸灯环预览（Gemini / Codex / Claude / Grok / DeepSeek 鲸鱼娘 + 实时键位与环灯控制）](./dongle_vibe_coding_preview.png)

![FW 2.5.0 新增 #22 RX-0 独角兽高达三机体本体与变形预览（含神圣结晶透出）](./dongle_unicorn_gundam_preview.png)

![FW 2.5.0 锐利斜切赛博眼 / 3D 等高线低频翻滚 / DONUT 远近缩放专项升级预览](./dongle_3upgrades_preview.png)

![FW 2.5.0 全 22 套主题实时按键与修饰键反馈预览](./dongle_keyfx_demo_preview.png)

![FW 2.5.0 新增 12 套全彩高清主题总览预览](./dongle_themes_hd_new11_preview.png)

![FW 2.5.0 经典 10 套主题与 Sofle 映射预览](./dongle_screen_preview.png)

![FW 2.5.0 经典麦金塔开机与浅睡唤醒过场预览](./dongle_boot_wake_preview.png)

![FW 2.5.0 8 套全彩高清 1000 键打字里程碑彩蛋预览](./dongle_milestone_eggs_preview.png)

> 实时像素级 GIF 动图位于 [`previews/`](./previews/)：[`dongle_vibe_coding_anim.gif`](./previews/dongle_vibe_coding_anim.gif)、[`dongle_wake_hello_anim.gif`](./previews/dongle_wake_hello_anim.gif)、[`dongle_3upgrades_anim.gif`](./previews/dongle_3upgrades_anim.gif)、[`dongle_unicorn_gundam_anim.gif`](./previews/dongle_unicorn_gundam_anim.gif)、[`dongle_keyfx_demo_anim.gif`](./previews/dongle_keyfx_demo_anim.gif)、[`dongle_4themes_upgraded_anim.gif`](./previews/dongle_4themes_upgraded_anim.gif)、[`dongle_themes_hd_new11_anim.gif`](./previews/dongle_themes_hd_new11_anim.gif)、[`dongle_themes_anim.gif`](./previews/dongle_themes_anim.gif)、[`dongle_boot_wake_anim.gif`](./previews/dongle_boot_wake_anim.gif)、[`dongle_milestone_eggs_anim.gif`](./previews/dongle_milestone_eggs_anim.gif)。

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
  - **方案 B 互补顶栏与 `CODE` 层同步**：主机 `USB/BT1..5`、OS 标签胶囊与双电量留在 Dongle 彩屏，左右键盘 OLED 仅显示本半手电量/动画 `CHG`、3 格信号、**同步 5 层加粗胶囊（`BASE / FUNC / RAIS / ADJ / CODE`）**及互补遥测（左手 `LNK/PWR` + WPM/时长/按键数，右手 `RGB` 灯效/亮度/色相/轮播）；
  - **50 FPS 省电限流 RGB 与可靠分体系统指令**：通过 `IS_LEFT_HALF` 解耦左右手矩阵、镜像坐标、`1–5`/`6–0` 查电进度条与 3 字节 GATT 遥测；同步支持 Layer 4 `CODE` 状态灯指示、3× 重发 `SRGB_SYS_*` 刷机/重启/软关机与本地单手 1.5 s 防死锁热键；
  - **全三端蓝牙稳定性加固**：片内定期校准 32 kHz RC（4 s 周期、`MAX_SKIP=0`、`500 ppm`）、`BT_CTLR_XTAL_ADVANCED=n`、`+8 dBm` 发射功率、NVMC 3 ms 分片擦除、15 ms 谐波对齐连接间隔、`ZLI` 零延迟射频中断、EasyDMA TWIM + Priority 3 中断降级、低优先级队列 NVS 写盘与无锁预打包同步。
- **Dongle 彩屏开机/唤醒过场、图形优先极简 UI、NVS 持久化与 4 大视图**：
  - **顶栏图形 Logo（零 `USB/BT/MAC/WIN` 文字）+ 三层 Host OS 自动识别 + 分级 Toast**：顶部菜单栏以 **USB 三叉戟 / 蓝牙符文+槽号** 像素 Logo 与 **Apple / Windows / iPhone / Tux 企鹅** 像素 Logo 取代文字（按 USB + BT1..5 6 通道独立 NVS `v3` 记忆，支持 BLE GATT 主机指纹 + USB/BLE HID 自动推断 + 宿主 `OS|` 推送 + `ADJUST + 9` 5 步 `MAC/WIN/IOS/LNX/AUTO` 覆写），并排展示三端电量（单半手断连立即变 `--` 不保留旧电量，含充电 `+`/`CHG`）、Vibe AI 并发徽标或按住态修饰键 `C/S/A/G`、`CAP` 与当前层；日常切页/切主题/调灯环 Toast 缩短至 `900 ms` 利落响应，关键电源/刷机/防死锁系统提示走 `1500 ms` 专用系统通知（`sofle_oled_notify_system`）；
  - **全屏图形优先 + 极细 `3 px` 主题化进度线 & 屏幕偏好 NVS 记忆（`sofle_dscr/prefs`）**：彻底清除四页及 22 套主题画布上的冗长英文标语与进度条百分比文字，改用**极细 `3 px` 主题自适应渐变进度线、彩色状态 LED、轮播模式色点、12 柱实时视觉均衡器、5 颗可扩展看板娘色点与等比物理键位/组合剪影图元**表达状态；当前页、Page 1 主题、轮播模式（`RAND/SEQ/LOCK`）及当前看板娘均自动防抖写入 Flash NVS（`sofle_dscr/prefs`），并在重启/进 UF2/软关机前同步落盘；
  - **1984 经典麦金塔冷开机（`3.6 s`）与仿 Apple 手写快速唤醒（`1.65 s`）**：冷开机保留 System 1.0 点阵桌面、6 色苹果菜单栏与 `WELCOME TO SOFLE MAC` 经典启动窗（同步 20 套 OLED 缩略图胶片 + 迷你 Sofle + 6 色彩虹进度条）；浅睡快速唤醒升级为 **仿 Apple 开机/新系统液态虹彩手写动画**，每次唤醒交替实时绘制英文连写 `hello.` 与中文行楷笔顺 `你好`（压感毛笔 + 发光笔尖星芒 + 斜向扫光 + 极简电量进度细线 + `230 ms` CRT 光圈切入主界面），9 颗灯环同步环扫同色系流光；
  - **9 颗 `SK6812MINI-E` 彩虹环与 Sofle 同款细调 / 零爆闪 50 FPS 护眼灯效**：
    - **全局抗爆闪斜率平滑 + 50 FPS 余弦 Gamma 呼吸 + 0 Hz 空间亚步进**：采用与 Sofle 键盘同源的 **50 FPS（`20 ms`）16 位插值升余弦曲线 + CIE 感知 Gamma（`~γ1.9`）**，对 `BREATHE` 呼吸与 `SOLID` 纯色启用 **16× 亚 LSB 精度 + 0 Hz 黄金比例空间错相量化**（9 颗灯珠零频闪消除暗部亮度跳阶），并加入**逐通道硬件输出时间平滑滤波（~100 ms 柔起 / ~140 ms 柔落）**，彻底根治按键反馈、切通道、打字联动、BLE 配对、AI 提醒（`WAIT/ERR`）与 USB 呼吸中的生硬跳阶与刺眼爆闪；默认用户亮度调柔至 **`25%`**（USB 硬顶 `32%`，经感知曲线映射约 `7.0%` 线性占空比，透过磨砂 PETG 呈温和护眼光晕，最高可调至 `100%`、最低 `5%` 夜灯；电池单灯指示同步降至 `7%`），`BREATHE` 默认周期拉缓至舒缓的 `4.6 s`；`COMET` / `THEME` 环绕与 DeepSeek 深海潮汐波全部采用**亚灯珠连续角度插值**；
    - **全参数实时可控 + 掉电 NVS 记忆（`sofle_dled/prefs`）**：支持 **`7` 档模式**（`THEME` / `SOLID` 纯色常亮 / `OFF` / `RAINBOW` / `MAC84` / `COMET` / `BREATHE`）、**亮度 `5..100%`（±5%）**、**色相 `0..345°`（±15°，控 `BREATHE`/`COMET`/`SOLID`）** 与 **速度 `1..5` 档**；既可在 `ADJUST` 层右半区直接微调（`7/8` 开关/换效、`;/'` 亮度、`,/.` 色相、`//RET` 速度），也全部注册至 ZMK Studio 元数据与 USB/BLE 串口指令（`RING|BRT|25`、`RING|HUE|205`、`RING|SPD|3`、`RING|SOLID`）；
    - **键盘同源指示/代表灯效**：`CAPS` 开启时压暗背景并点亮顶部三灯 + 麦金塔铭牌柔和玫瑰红余弦呼吸灯（纯电池单灯零漏电）、切换通道/配对时柔和渐入渐出空间槽位灯（`USB` 柔暖白 / `BT` 已连翠绿 / 重连缓呼吸冰蓝 / 待配对青紫渐变）+ 断连持续徽标提醒、`Layer 1/2/3`（青/琥珀/紫）层指示、平滑打字微光增强，默认 `THEME` 模式自动跟随当前主题或 5 位 AI 看板娘专属光效；
  - **8 套全彩高清 1000 键打字里程碑彩蛋（`7.0 s`，与左右 OLED 实时同步 + 灯环主题脉冲）**：每敲满 1,000 键自动触发（也支持 `OLED_EGG` 与 `BASE` 层全部 9 组彩蛋组合键手动点播），复用全屏 `160×120`（2× 满屏 `320×240`）RGB565 画布搭配原生 `320×240` 抗锯齿毛玻璃里程碑 HUD 与底部倒计时条，呈现跨年海湾烟花倒影、超级单体龙卷风闪电、双程星际巨龙吐息、四幕飞碟劫持影院、炽焰流星雨陨石撞击、重型火箭级间分离、月夜深海巨鲸双跃、黑洞坍缩超新星脉冲星；
  - **Page 0 · DASH 实时仪表盘**：大字 `WPM` + `PK` 峰值 + 时长/背光 + Dongle 9 灯环实时状态（`RG THM 25% H205`）、加高 `+10 px` 的 24 柱 `WAVE` 波形，以及底边极细 `3 px` 休眠与 `[主题 | OLED]` 进度线；
  - **Page 1 · 22 套无文字遮挡全彩高清舞台主题 + 极细 `3 px` 主题化三进度线与双行紧凑遥测**：
    - 经典 10 套：`MAC 1984`、`HELLO 1984`、`TOASTERS`、`BONGO v3`、`LUNA v2`、`WALK v2`、`EYES v3`（**常规态为电光青色，开启 `CAPS LOCK` 时切换猩红警戒 + 窄缝猫眼怒视**）、`RAINBOW EQ`、`MATRIX`、`SYNTHWAVE`；
    - 新增 12 套高清主题：`SONAR RADAR`、`AQUARIUM`、`STAR DUEL`、`STORM COAST`、`3D B-DNA HELIX`、`3D/4D POLYHEDRA`、`3D SATURN`（带深空流星）、`3D CONTOUR FLYOVER`（Voxel-Space 3D 立体等高线飞掠 + 低频优雅 360° 翻滚视角）、`3D TRENCH`、`3D WEB DONUT.C`（等宽 ASCII `donut.c` + 镜头远近缩放视差）、`3D WARP NCC`，以及 **`RX-0 UNICORN GUNDAM`（日式机战 SRW 10 组 `88×66` 4-bit 像素原画：1 号机本体→红毁灭→蓝完美 DE 翼盾→神圣光之结晶体翠绿实体结晶透出，以及 2 号机报丧女妖与 3 号机菲尼克斯各自独立本体→半开变形→毁灭模式）**；
    - **全 22 套主题实时按键与修饰键反馈 + `RAND/SEQ/LOCK` 轮播**：通过 `zmk_keycode_state_changed` + `hid_indicators` 驱动每套主题对 `CAPS/SHIFT/CTRL/ALT/GUI/SPACE/ENTER/TAB/BSPC/ESC` 的专属动态特效及右下角无遮挡活跃胶囊；支持 30 s 不重复随机洗牌（`RAND`）/ 顺序（`SEQ`）/ 锁定（`LOCK`），正常模式下直接通过机身单键长短按即可切换彩屏页、彩屏主题、轮播模式、键盘双屏 OLED、9 灯环效与键盘 RGB；
  - **Page 2 · Sofle 实时键位映射（扩展至 `136 px`）、双 L/R 链路 LED、合一遥测卡（`L/D/R` 三电量条 + `KB/RG` + `W/PK/K`）与 OLED/休眠极细进度线**；
  - **Page 3 · 专属 Vibe Coding 看板娘显示器（长按 `K4` 微动进出 Layer 4 `CODE`，全 68 键含组合键支持 ZMK Studio 实时改键）**：
    - **正常模式（`BASE` 层 — 矮轴大键作回车、常用控制放单键，危险操作放双键组合更安全）**：`K1`（Choc 矮轴大键）短按 **回车 (`RET`)** / 长按 `320 ms` 切彩屏主题、`K2` 短按切键盘双屏 OLED / 长按切主题自动轮播、`K3` 短按切 9 灯环效 / 长按开关键盘 RGB、`K4` 短按切彩屏页 / 长按 `450 ms` **进出 Vibe Coding 模式**；4 组安全组合键槽为 `2+3 切 USB/BLE`、`2+4 立即休眠熄屏`、`3+4 左右键盘软关机`、`1+4 Dongle 软重启`；
    - **Coding 模式（`CODE` 层，60 键默认 `&trans` 透传正常敲代码）**：切入 `124×116` 1:1 原生 64 色动漫看板娘舞台（基于 B 站画师 ZipZipPipe 开源非商同人设定「AI 娘宇宙」：**Gemini 四角星猫耳异色瞳娘 / Codex 白龙娘 / Claude 橘发菊花纹大小姐 / Grok 金发双马尾哥特吸血鬼娘 / DeepSeek 深海鲸鱼娘**；内嵌 **5 款 16× 超采样抗锯齿官方品牌 Logo 徽章与 `64×64` 半透明背景水印**〔Google Gemini 四角星芒 / OpenAI 六瓣六角结 / Claude 十二芒太阳花 / Grok 黑洞斜切环 / DeepSeek 喷水鲸鱼〕，保留 1:1 像素锐度零扭曲，采用贴底胸腔呼吸起伏与 **每角色 10 态完整表情差分 = 共 50 张真实表情**〔自然微笑 / 平静 / 惊讶 / 害羞脸红 / 鼓腮 / 闭眼灿笑 / 认真 / 委屈 / 丝滑半眨眼 / 说话口型〕，零新增显存实时演绎自然三段眨眼、随机可爱神态切换、语音口型与 9 灯环主题色联动）；右侧信息区采用**动态状态 LED + `IDLE/CODE/MIC/RUN/WAIT/DONE/ERR` 短码 + 5 颗可扩展看板娘色点 + `USB/BLE/LOC` & `CJK` 指示胶囊 + 12 柱实时打字/语音视觉均衡器 + `3 px` 角色渐变进度条**（宿主管控推送任务时自动切换显示 16 px UTF-8 中文标题与详情）；`K1–K4` 自动切换为 `确认/全接受`、`取消/强停 ^C`、`语音/切模式 ⇧TAB`、`聚焦 AI/长按退出`，4 组组合键自动切换为 `2+3 下一位看板娘`、`2+4 上一位看板娘`、`3+4 命令面板 ⌘⇧P`、`1+4 巡检切页`；
    - **ZMK Studio 全可改键 + 等比物理键位/剪影图元实时同步**：通过 4 组虚拟组合键槽（`pos 64..67`）将全部机身键与组合键开放给 ZMK Studio，屏幕底部改用**与机身几何严格同比例的 `[K2 K3 / K4 | K1]` 微缩键位 + `2×2` 金色双键剪影图元**实时读取 ZMK 键表自动刷新（零 `K1..K4` / `2+3..1+4` 文字前缀，改键即刻生效，按下实时高亮），支持 W25Q128 16 px 中文渲染、USB/BLE 双通道 `MODE|CODING`、`OS|...` 与 `AGENT|GEMINI/CODEX/CLAUDE/GROK/DEEPSEEK` 指令联动。
- **可靠分体系统指令（`SRGB_SYS_*`）与防死锁单手热键**：`ADJUST` 层长按升级为 **3× 重发（`0 / 160 / 340 ms`）+ 断联确认（`650 ms` 兜底）** 状态机，新增 **`C = BOOT*`（1.5 s 一键左右双半齐进 UF2）** 与 **`9 = OS`（5 步循环 `MAC/WIN/IOS/LNX/AUTO`）**，保留 `V/B = BOOT L* / RST L*`、`N/M = RST R* / BOOT R*`、`0/BSPC = RST D* / BOOT D*`（重启/进 UF2 前同步落盘三套 NVS 并调用 `zmk_endpoint_clear_reports()` 防卡键）与 `\| / K4 = OFF*`（1.0 s 原子双半软关机）；左右半手从机本地同步保留独立 **1.5 s 单手防死锁组合键**，即使 Dongle 离线或正在刷机仍可单边独立进 UF2、重启或软关机。

## 3. 屏幕图元、图标与进度条图解手册

![Sofle-Dongle v1 屏幕图元、像素徽标与 3px 进度条实机图解](./dongle_ui_legend.png)

FW 2.5.0 在 Dongle `2.0" 320×240` IPS 彩屏与左右 `0.91"` 竖屏 OLED 上统一采用**图形优先 + 简短英文缩写**设计语言，去除冗长英文句子与进度条文字标签，全部图标均以 `const` RGB565 像素阵存于 Flash（零新增 LVGL 运行内存）。上方图解全部由真实固件 C 渲染器直出，下表逐项对应每个图标、颜色点、极细进度线与短码的确切含义。

### 3.1 顶栏像素 Logo 与三层 Host OS 自动识别

| 顶栏位置 | 图形 / 图元 | 状态与配色含义 |
| :--- | :--- | :--- |
| **左上 · 传输通道胶囊** (`x=4, w=34`) | **USB 三叉戟像素 Logo** | **电光青底**：当前通过 USB-C 有线 HID 连接主机 |
| **左上 · 传输通道胶囊** (`x=4, w=34`) | **蓝牙符文 Logo + 数字 `1..5`** | **蓝色** = 该蓝牙通道已连接主机；**琥珀色** = 已绑定正在回连 / 等待配对 |
| **紧邻 · Host OS 胶囊** (`x=40, w=24`) | **Apple 苹果剪影** | 银白米色：`MAC`（macOS） |
| **紧邻 · Host OS 胶囊** (`x=40, w=24`) | **四格窗徽标** | 天蓝色：`WIN`（Windows） |
| **紧邻 · Host OS 胶囊** (`x=40, w=24`) | **iPhone 机身剪影** | 靛蓝色：`IOS`（iPhone / iPad） |
| **紧邻 · Host OS 胶囊** (`x=40, w=24`) | **Tux 企鹅剪影** | 琥珀/白：`LNX`（Linux） |
| **OS 胶囊角标/边框** | **微光角点 / 边框色** | 区分当前通道为 **AUTO 自动识别** 还是 **`ADJUST+9` 手动锁定**（按 `USB` + `BT1..5` 共 6 通道独立存 NVS `v3`） |
| **中段 · 三端电量** (`x=68`) | `D+100 L94 R92` | `D` = Dongle、`L` = 左手、`R` = 右手；`+` 或 `CHG` 表示正在充电，任一半手断开连接立即显示 `--`（绝不保留旧电量） |
| **中右 · Vibe / 修饰态 & Caps** | `R1W1` / `C S A G` / `CAP` | 宿主有活跃 AI 时显示运行/等待并发徽标，否则按住修饰键点亮 `C(Ctrl)/S(Shift)/A(Alt)/G(Gui)`；开启 Caps Lock 点亮珊瑚红 `CAP` |
| **右上 · 当前层胶囊** | `BASE / FUNC / RAIS / ADJ / CODE` | 与左右键盘 0.91" OLED 加粗反白层胶囊实时 5 层同步 |

- **三层自动 Host OS 识别与手动 5 步切换（零配置自动切换，亦支持随时手动锁定）**：
  1. **第 1 层 · BLE GATT 主机指纹探测**（仅对主机侧 Peripheral BLE 链路生效，连接 `900 ms` 后在低优先级队列异步探测，零干扰配对与分体 Central 链路）：依次探测 **Apple ANCS**（`7905F431-...`，命中直接判 **`IOS`**）→ 标准 **DIS 设备信息服务 (`0x180A`)** 的 `PnP ID (0x2A50)` 厂商码 / `Manufacturer Name (0x2A29)`（`0x004C / Apple` → **`MAC`**，`0x0006 / Microsoft` → **`WIN`**，`0x001D / BlueZ / Linux` → **`LNX`**）→ 兜底探测 **Apple Media Service** / **Current Time Service (`0x1805`)** → 判 **`MAC`**。
  2. **第 2 层 · USB / BLE 被动 HID 自动推断**（当前通道处于 `AUTO` 未锁定时生效）：收到系统 `HID_INDICATOR_NUM_LOCK` 指示灯亮起即刻判 **`WIN`**（macOS/iOS 键盘不置位 Num Lock）；同时通过轻量快捷键投票自动辨识——`⌘ + C/V/X/Z/A/S/W/Q/T/F/TAB/SPC`（`+2` 票 **`MAC`**）、`Win + E/L/R/D`（`+2` 票 **`WIN`**）或 `Ctrl + C/V/X/Z/A/S/W/F` / `Alt+Tab`（`+1` 票，满 2 票 **`WIN`**）、`Ctrl+Shift + C/V`（`+2` 票 **`LNX`**），切换输出通道自动清零投票。
  3. **第 3 层 · 宿主推送与 `ADJUST + 9` 手动 5 步循环**：宿主守护进程可通过 USB/BLE 串口下发 `OS|MAC` / `OS|WIN` / `OS|IOS` / `OS|LNX` / `OS|AUTO`；按下 **`ADJUST + 9`**（`OLED_OS`）执行 5 步循环：**`MAC → WIN → IOS → LNX → AUTO`**（前 4 步锁定当前通道 OS，第 5 步解除锁定恢复自动识别并弹出 `OS / AUTO` 系统提示）。

### 3.2 四大视图极细 `3 px` 进度线与彩色指示点图解

全部页面已移除进度条旁的 `THM 52%`、`OLD 68% RND`、`SLP 16% 08:20`、`SAV 11%` 等冗长文字，统一收窄为 **`3 px` 极细视觉进度线**，配合微小彩色圆点表达轮播/连接模式：

| 页面 | 极细 `3 px` 进度线位置与从左到右含义 | 释放空间新增的实时内容 |
| :--- | :--- | :--- |
| **Page 0 · `DASH`** | ① 右卡底部：**休眠 / 屏保进度线**（`≥70%` 转琥珀、`≥90%` 转红）<br>② 波形卡底边双段：**`[色点 + 主题轮播 ｜ 色点 + 键盘 OLED 轮播]`** | 右卡新增 **Dongle 9 灯环实时状态**（如 `RG THM 25% H205`）；24 柱 WPM 波形区加高 **`+10 px`** |
| **Page 1 · `ART`** | 舞台下方三段主题化进度线：**`[色点 + 主题轮播 ｜ 色点 + 键盘 OLED 轮播 ｜ 休眠/屏保]`**（渐变色、轨道底色与圆角随 22 套主题实时切换，见下表） | 下方升级为 2 行紧凑遥测：<br>`Row 1`: `W75 PK104 K5.0K 01:31`<br>`Row 2`: `KB RBM 50% USB+   RG THM 25%` |
| **Page 2 · `MAP`** | ① 遥测卡顶部：**`L / D / R` 三端超薄 `3 px` 电量条**<br>② 遥测卡底边双段：**`[色点 + 键盘 OLED 轮播 ｜ 休眠/屏保]`** | 上方 Sofle 分体蓝图 + 双 OLED 镜像增高至 **`136 px`**；下方两卡合一为单卡展示 `KB`、`RG`、`W/PK/K` 与运行时长/帧率 |
| **Page 3 · `CODE`** | 右侧状态区底部：**`3 px` 当前看板娘专属双色渐变进度条**（角色主色 → 边框高亮色） | 右侧信息区采用 5 颗可扩展看板娘色点 + 动态状态 LED + 12 柱实时视觉均衡器（宿主管控下显示 16 px 中文任务） |

- **Page 1 (`ART`) 进度条主题自适应视觉风格**：
  - `MAC 1984`：复古银白方角（`r=0`）带框细条 ｜ `HELLO 1984 / RAINBOW EQ`：经典苹果暖金→翠绿→电光青彩虹渐变
  - `SYNTHWAVE`：洋红→赛博青霓虹渐变 ｜ `MATRIX`：翡翠绿方角（`r=0`）｜ `RX-0 UNICORN`：毁灭绯红方角（`r=0`）机甲条
  - `BONGO / LUNA / TOASTERS`：暖琥珀圆润胶囊（`r=2`）｜ `RADAR / AQUARIUM / STORM`：海洋青蓝圆润胶囊（`r=2`）
  - 全部 `3D` 舞台（DNA / 多面体 / 土星 / 等高线 / 走廊 / Donut / 曲速）：全息紫→青微圆角（`r=1`）
- **彩色指示圆点 / LED 速查**：
  - **轮播模式色点（伴随主题 / OLED 进度线）**：**青色** = `RND`（随机不重复洗牌）｜ **蓝色** = `SEQ`（顺序轮播）｜ **琥珀色** = `LCK`（手动锁定）｜ **深灰** = `OFF`（关闭自动轮播）。
  - **分体 L / R 射频链路双 LED（Page 2 `MAP` 顶栏 `SOFLE` 旁）**：**青色** = 插 USB 充电中 ｜ **翠绿色** = 无线在线已连接 ｜ **深灰** = 离线 / 休眠中。
  - **Page 3 五颗看板娘色点**：从左到右依次对应 **Gemini / Codex / Claude / Grok / DeepSeek** 各自专属色，当前激活角色自动横向展开为发光胶囊。
  - **Page 3 动态状态 LED**：位于状态短码左侧，随 `IDLE / CODE / MIC / RUN / WAIT / DONE / ERR` 实时常亮或脉冲呼吸。
- **`EYES v3` 赛博斜眼常态与 Caps Lock 配色说明**：
  - `EYES v3` 在**日常默认状态下为电光青色（Electric Cyan）**；一旦开启 **`CAPS LOCK`**，双眼立即切换为**猩红警戒配色 + 窄缝猫眼怒视**（左右 0.91" OLED 与 Dongle 2.0" 彩屏同步联动），关闭 Caps Lock 后立刻恢复电光青色。

### 3.3 简短英文缩写与等比物理键位/剪影图元速查

| 缩写类别 | 屏幕短码 | 含义说明 |
| :--- | :--- | :--- |
| **输入遥测** | `W` / `PK` / `K` | 实时打字速度（WPM）/ 本次开机峰值 WPM / 掉电记忆终身累计按键数（如 `K5.0K` = 5,000 键） |
| **灯效与供电** | `KB` / `RG` | `KB` = Sofle 键盘 72 颗 RGB 状态（模式 + 亮度）；`RG` = Dongle 机身 9 颗彩虹环状态（模式 + 亮度 + 色相 `H`） |
| **电源与省电档** | `ECO` / `BST` / `USB+` / `1D` / `0mA` | 键盘电池省电档（≤20 mA）/ 电池解锁档（≤140 mA）/ 双边 USB 满血档（260 mA）/ Dongle 电池单灯省电指示 / `AO3401A` 关灯零漏电 |
| **系统指标** | `UP` / `BL` / `F` / `OLD` / `THM` | 开机运行时长（`HH:MM`）/ 彩屏 PWM 背光亮度（`BL85` = 85%）/ 实时渲染帧率（`18F` = 18 FPS）/ 键盘 OLED / Dongle 主题 |
| **Vibe Coding 状态** | `IDLE` / `CODE` / `MIC` / `RUN` / `WAIT` / `DONE` / `ERR` | 空闲待机 / Coding 就绪 / 语音听写中 / AI 思考执行中 / 等待审批确认 / 任务完成 / 异常报错 |
| **连接与字库胶囊** | `USB` / `BLE` / `LOC` / `CJK` | 宿主桥接走 USB 串口 / 走 BLE GATT / 纯本地无宿主（自动切 12 柱均衡器）/ 外置 W25Q128 16 px 中文字库已就绪 |
| **里程碑彩蛋短码** | `FW` / `TORN` / `DRGN` / `UFO` / `METR` / `RCKT` / `WHAL` / `NOVA` | 烟花 / 龙卷风 / 外星巨龙 / 飞碟劫持 / 流星雨 / 双火箭 / 巨鲸双跃 / 黑洞超新星（配合 `1K` / `2K` 里程碑数字） |
| **键盘 OLED 短码** | `L-LNK` / `R-LNK` / `CHG` / `L --` / `R --` | 左/右手无线链路已连通 / USB 充电动态电池条 / 对应半手离线或已软关机 |

- **Page 3 底部等比微缩物理键位与 `2×2` 组合键剪影图元（`308×68 px`，零 `K1..K4` / `2+3..1+4` 文字前缀）**：
  - **左侧物理 4 键微缩区**：严格复刻 Mini Macintosh 机身正面按键比例——左上小块 = `K2`（如 `ES/^C`）、中上小块 = `K3`（如 `MC/MD`）、左下横跨两格长条 = `K4`（如 `FC/EX`）、右侧竖长带内凹键帽倒角 = `K1`（上下两行分别显示短按与长按，如 `OK / AL` 或 `RET / TH+`），凭相对位置一眼对应实体按键；
  - **右侧 `2×2` 组合键剪影区**：每格左侧为 `14×12 px` 机身 4 键微缩剪影 `[K2 K3 / K4 | K1]`，**亮金高亮的两颗方块即表示需要同按的物理双键组合**（其余两颗保持暗灰），右侧紧跟 2–3 字符 ZMK Studio 实时同步动作短码（`CODE`：`AI+ / AI- / ⌘⇧P / PG+`；`BASE`：`OUT / SLP / SOF / RST`）；按下任意机身键或组合键时对应图块即时以当前看板娘主题色高亮反馈。

## 4. 默认键位与组合键速查（含真实物理布局可视化渲染）

> 以下键位图严格按 Sofle RGB v2.1 真实 PCB 物理坐标与 Mini Macintosh Dongle 68 键 ZMK Studio 布局（`pos 0..59` 分体 60 键 + `pos 60..63` Dongle 实体 4 键 + `pos 64..67` 虚拟组合键槽）渲染，采用 `anime-palettes` `ichika-leoneed` A 级色盲友好配色；**Layer 1–4 每个键盘键帽左上角小字为原物理键帽位**，对照实物即可直找。完整 6 图竖版一图总览海报见 [`keymap_all_layers.png`](./keymap_all_layers.png)（本地重绘脚本：[`scripts/render_keymap_visual.py`](./scripts/render_keymap_visual.py)）。

### 4.1 Dongle 机身 4 键与 4 组组合键双模速查（`BASE` 正常 / `CODE` 看板娘）

![Sofle-Dongle v1 机身 4 键与 4 组组合键双模速查（BASE 正常 / CODE 看板娘）](./keymap_dongle_controls.png)

- **物理布局**：左侧呈“上 2 下 1”排布 3 颗微动——上左 `K2`（`pos 61`）、上右 `K3`（`pos 62`）、下方 `1.7u` 长条主微动 `K4`（`pos 63`）；右侧复古软驱位为 1 颗凯华 Choc V1 矮轴大键 `K1`（`pos 60`，`1.0u×1.5u` 竖长映射）。
- **双模切换与 Studio 实时同步**：正常模式下**长按 `K4` `450 ms`** 进入 `Layer 4 (CODE)` Vibe Coding 看板娘模式，再次长按 `K4` `450 ms` 返回 `BASE`。全部 8 个 Dongle 槽位（`pos 60..67`）均已在 ZMK Studio 免锁开放改键，修改后彩屏底部的等比物理键位与 `2×2` 金色组合剪影 HUD 会实时同步刷新。

#### 机身实体 4 键（`pos 60..63`，`tap-preferred`，短/长按默认 `320 ms`、快速双击 `175 ms`）

| 机身按键 | 物理位置 / Studio 槽 | `BASE` (L0 正常模式) | `CODE` (L4 Vibe Coding 模式) | `FUNC` (L1) / `RAISE` (L2) / `ADJUST` (L3) 覆写 |
| :--- | :--- | :--- | :--- | :--- |
| **`K1`** | 右侧软驱 Choc 矮轴 (`pos 60`) | 短按：**回车 (`RET`)**<br>长按 `320 ms`：**切彩屏主题 (`THM+`)** | 短按：**确认/接受 (`OK / RET`)**<br>长按 `320 ms`：**全部接受 (`ALL / ⌘RET`)** | `FUNC`：`⌘RET`<br>`RAISE`：`PLAY`（播放/暂停）<br>`ADJUST`：`OUT_TOG`（切 USB/BLE） |
| **`K2`** | 左侧上左微动 (`pos 61`) | 短按：**切键盘双屏 OLED (`OLED+`)**<br>长按 `320 ms`：**切自动轮播 (`RAND/SEQ/LOCK`)** | 短按：**取消 (`ESC`)**<br>长按 `320 ms`：**强制中断 (`^C`)** | `FUNC`：`^C`<br>`RAISE`：`MUTE`（一键静音）<br>`ADJUST`：`BT 1`（蓝牙槽 1） |
| **`K3`** | 左侧上右微动 (`pos 62`) | 短按：**切 9 灯环效 (`RING`)**<br>长按 `320 ms`：**开关键盘 RGB (`SRGB_TOG`)** | 短按：**语音听写 (`MIC`)**<br>长按 `320 ms`：**切 AI 模式 (`⇧TAB`)** | `FUNC`：`⌘SPC`（Spotlight）<br>`RAISE`：`⌘⇧4`（选区截图）<br>`ADJUST`：`BT 2`（蓝牙槽 2） |
| **`K4`** | 左侧下方长条主微动 (`pos 63`) | 短按：**切彩屏页 (`PAGE+`)**<br>长按 `450 ms`：**进入 Vibe Coding (`CODE`)** | 短按：**聚焦等待 AI (`FOCUS`)**<br>长按 `450 ms`：**退出 Coding 回 `BASE`** | `FUNC`：`上一彩屏页 (PG-)`<br>`RAISE`：`切 USB/BLE`<br>`ADJUST`：**`OFF*`**（长按 `1.0 s` 3× 重发原子双半软关机） |

#### 机身 4 组双键组合槽（`pos 64..67`，`75 ms` 同按触发）

| 组合槽 | 物理按键组合 | Studio 槽 | `BASE` (L0 安全组合，防误触) | `CODE` (L4 看板娘与 IDE 组合) | `FUNC` / `RAISE` / `ADJUST` |
| :--- | :---: | :---: | :--- | :--- | :--- |
| **`C1`** | **`K2 + K3`** | `pos 64` | **切 USB / BLE 输出**（剪影 `[2+3]` + `OUT`） | **下一位看板娘**（`Gemini→Codex→Claude→Grok→DeepSeek`，剪影 `[2+3]` + `AI+`） | `&trans`（透传当前底层） |
| **`C2`** | **`K2 + K4`** | `pos 65` | **立即休眠熄屏**（电池息屏 / USB 屏保，剪影 `[2+4]` + `SLP`） | **上一位看板娘**（剪影 `[2+4]` + `AI-`） | `&trans`（透传当前底层） |
| **`C3`** | **`K3 + K4`** | `pos 66` | **左右键盘软关机**（3× 重发广播关 L/R，剪影 `[3+4]` + `SOF`） | **命令面板 (`⌘⇧P`)**（剪影 `[3+4]` + `⌘⇧P`） | `&trans`（透传当前底层） |
| **`C4`** | **`K1 + K4`** | `pos 67` | **Dongle 软重启**（落盘 NVS + 热复位，剪影 `[1+4]` + `RST`） | **巡检切彩屏页**（`VIBE_PAGE_NEXT`，剪影 `[1+4]` + `PG+`） | `&trans`（透传当前底层） |

---

### 4.2 五层完整键位图与速查

#### Layer 0 (`BASE` — 默认主打字层 + Dongle 正常模式)

![Layer 0 BASE 物理布局可视化键位图](./keymap_layer0_base.png)

```text
|  ESC  |  1  |  2  |  3   |  4    |  5    |               |  6    |  7    |  8    |  9   |  0   | BSPC |
|  TAB  |  Q  |  W  |  E   |  R    |  T    |               |  Y    |  U    |  I    |  O   |  P   |  \   |
| CAPS* |  A  |  S  |  D   |  F    |  G    |               |  H    |  J    |  K    |  L   |  ;   |  '   |
| SHIFT |  Z  |  X  |  C   |  V    |  B    |OLED_L| |OLED_R|  N    |  M    |  ,    |  .   |  /   | RET  |
              | CTL | OPT  | CMD   | FUNC  | SPC  | | RET  | RAISE | CMD   | OPT   | SHFT |
Dongle: K1=RET/主题(320ms)  K2=OLED/轮播(320ms)  K3=9灯环/RGB(320ms)  K4=彩屏页/进CODE(450ms)
Combo : C1(2+3)=USB/BLE     C2(2+4)=立即休眠     C3(3+4)=键盘软关机   C4(1+4)=Dongle重启
```

#### Layer 1 (`FUNC` — 按住左手拇指 `FUNC`，功能与编程符号层)

![Layer 1 FUNC 物理布局可视化键位图](./keymap_layer1_func.png)

```text
|   `   |  F1 |  F2 |  F3  |  F4   |  F5   |               |  F6   |  F7   |  F8   |  F9  | F10  | DEL  |
| ⌃SPC  | F11 | F12 |  UP  | PG_UP |   -   |               |   +   |   +   |   [   |   {  |   }  |  ]   |
|   ~   |HOME |LEFT | DOWN | RIGHT |   _   |               |   =   |   =   |   (   |   )  |   :  |  |   |
|  RET  | END |PG_DN|  [   |   {   |   [   | PLAY | | PREV |   ]   |   }   |   <   |   >  |   ?  |  ~   |
              | CTL | OPT  | CMD   |       | RET  | | SPC  |       | CMD   | OPT   | SHFT |
Dongle: K1=⌘RET   K2=^C   K3=⌘SPC   K4=上一彩屏页(PG-)   ｜   C1–C4=&trans
```

- `FUNC + TAB`（`⌃SPC`）一键切换 macOS 中英文/拼音输入法；中区对称符号：`T / Y = - / +`、`G / H = _ / =`、`V / B / N / M = { [ ] }`。

#### Layer 2 (`RAISE` — 按住右手拇指 `RAISE`，导航与 macOS 效率层)

![Layer 2 RAISE 物理布局可视化键位图](./keymap_layer2_raise.png)

```text
|   `   | ⌘⇧3 | ⌘⇧4 | ⌘⇧5  | ⌘SPC  |  ⌘`   |               |  ⌃←   |  ⌃↑   |  ⌃→   |  F9  | F10  | DEL  |
| ⌃SPC  | ⌘TAB| ⌘←  |  UP  |  ⌘→   | DEL   |               | PG_UP | HOME  |  UP   | END  | BSPC |  \   |
| ⌃SPC  | ⌘A  |LEFT | DOWN | RIGHT | BSPC  |               | PG_DN | LEFT  | DOWN  | RGHT | DEL  | MENU |
| SHIFT | ⌘Z  | ⌘X  | ⌘C   |  ⌘V   | ⌘⇧Z   | MUTE | |      | BRI-  | BRI+  | PREV  | PLAY | NEXT | ⌃⌘Q  |
              | CTL | OPT  | CMD   |       | RET  | | SPC  |       | CMD   | OPT   | SHFT |
Dongle: K1=PLAY   K2=MUTE   K3=⌘⇧4(截图)   K4=切USB/BLE   ｜   C1–C4=&trans
```

- 快捷键说明：`⌘⇧3/4/5`（全屏/选区/录屏截图）、`⌘SPC`（Spotlight）、`⌘\``（同应用切窗）、`⌃←/↑/→`（切桌面/调度中心）、`TAB / CAPS` 双位 `⌃SPC`（切输入法）、`⌘← / ⌘→`（Mac 行首/行尾）、`⌃⌘Q`（一键锁屏）。

#### Layer 3 (`ADJUST` — 同时按住 `FUNC + RAISE`，三端硬件控制台)

![Layer 3 ADJUST 物理布局可视化键位图](./keymap_layer3_adjust.png)

```text
|BTCLR*| BT1* | BT2* | BT3* | BT4*  | BT5*  |               |OUT_TOG|RING开 |RING效 |  OS   |RST D*|BOOT D*|
|RGB开 | EFF+ | HUE+ | SAT+ | BRI+  | SPD+  |               |O_PRV  |O_NXT  |O_LEFT |O_RGHT |O_EGG | OFF*  |
|BOOST | EFF- | HUE- | SAT- | BRI-  | SPD-  |               |O_AUTO |O_SPD- |O_SPD+ |O_RAND |R_BRT-|R_BRT+ |
|IND   |DECAY |BATT  |BOOT* |BOOT L*|RST L* |RGBTOG| |OLEDNX|RST R* |BOOT R*|R_HUE- |R_HUE+ |R_SPD-|R_SPD+ |
Dongle: K1=OUT_TOG   K2=BT1   K3=BT2   K4=OFF*(长按1.0s 3×重发)   ｜   C1–C4=&trans
```

- **长按防误触与三端可靠维护规则（带 `*` 键短按均不触发误操作；分体指令走 3× 重发 `0 / 160 / 340 ms` + 断联确认 + 落盘 NVS）**：

| 按键位置 (`ADJUST` 层) | 触发方式 | 作用目标 | 功能说明 |
| :--- | :--- | :--- | :--- |
| **`1..5` (`BT 1*..5*`)** | 短按 / **长按 `1.5 s`** | Dongle 主机 | 短按切换蓝牙通道 `1..5`；长按 `1.5 s` 清除该槽位配对绑定 |
| **`ESC` (`BTCLR*`)** | **长按 `1.5 s`** | Dongle 主机 | 清除当前活跃蓝牙通道的配对绑定 |
| **`C` (`BOOT*`)** | **长按 `1.5 s`** | **Sofle 左 + 右键盘** | `SRGB_SYS_BOOT_ALL`：一键同步令左右两半同时进入 `NICENANO` UF2 刷机盘（3× 重发 + 落盘 NVS） |
| **`V` (`BOOT L*`) / `B` (`RST L*`)** | **长按 `1.5 s`** | Sofle 左手从机 | `SRGB_SYS_BOOT_L / RST_L`：左手进 `NICENANO` UF2 刷机盘 / 左手软重启（带重发与 NVS 落盘） |
| **`M` (`BOOT R*`) / `N` (`RST R*`)** | **长按 `1.5 s`** | Sofle 右手从机 | `SRGB_SYS_BOOT_R / RST_R`：右手进 `NICENANO` UF2 刷机盘 / 右手软重启（带重发与 NVS 落盘） |
| **`0` (`RST D*`) / `BSPC` (`BOOT D*`)** | **长按 `1.5 s`** | **Dongle 接收器本体** | Central 域免拆壳热复位或进 `NICENANO` UF2 刷机（落盘三套 NVS + `zmk_endpoint_clear_reports()` 防卡键） |
| **`\|` 或 Dongle `K4` (`OFF*`)** | **长按 `1.0 s`** | Sofle 左 + 右键盘 | `SRGB_SYS_OFF`：3× 重发 + 断联确认原子双半软关机（Dongle 保持运行；唤醒按各半手背面 `RSW1` 或插 USB） |

- **防死锁单手独立组合键（长按 `1.5 s`，即使 Dongle 离线 / 断联 / 刷机中，左右半手 MCU 本地照常独立生效，OLED 实时显示 `25% → 50% → 75%` 读条，中途松手自动取消）**：

| 半手 | 单手组合键（长按 `1.5 s`） | 功能 | 说明 |
| :--- | :--- | :--- | :--- |
| **仅左手** | **`LCTRL + FUNC + C`** | 双边齐进 UF2（`BOOT*`） | Dongle 在线时协同双半齐进 `NICENANO`；Dongle 离线时左手本地独立进 UF2 |
| **仅左手** | **`LCTRL + FUNC + V`** | 左手进 UF2（`BOOT L`） | 左手 MCU 本地识别，Dongle 或右手离线/刷机中照常可用 |
| **仅左手** | **`LCTRL + FUNC + B`** | 左手软重启（`RST L`） | 左手 MCU 本地识别，重启前同步落盘 RGB/OLED NVS |
| **仅左手** | **`LCTRL + FUNC + ESC`** | 软关机（`OFF* / OFF L`） | Dongle 在线时触发原子双半软关；离线时直接软关左手 |
| **仅右手** | **`RSHFT + RAISE + M`** | 右手进 UF2（`BOOT R`） | 右手 MCU 本地识别，Dongle 或左手离线/刷机中照常进 `NICENANO` |
| **仅右手** | **`RSHFT + RAISE + N`** | 右手软重启（`RST R`） | 右手 MCU 本地识别，重启前同步落盘 RGB/OLED NVS |
| **仅右手** | **`RSHFT + RAISE + \|`** | 软关机（`OFF* / OFF R`） | Dongle 在线时触发原子双半软关；离线时直接软关右手 |

- **常用硬件控制键**：右手顶行 `6 = OUT_TOG`（切 USB/BLE）、`7 = RING_TOG`（开关 Dongle 9 颗彩虹环，`AO3401A` 零漏电切断）、`8 = RING_MOD`（循环 7 档环效：`THEME/SOLID/OFF/RAINBOW/MAC84/COMET/BREATHE`）、**`9 = OS`（`OLED_OS`，5 步循环 `MAC → WIN → IOS → LNX → AUTO`，前 4 步锁定当前通道并在顶栏显示对应 OS 像素 Logo，第 5 步恢复三层自动识别）**；右手右下区提供 Sofle 同款 Dongle 灯环细调（`;/' = R_BRT-/+` 亮度 5–100% 步进 5%、`,/. = R_HUE-/+` 色相 ±15°、`//RET = R_SPD-/+` 速度 1–5 档，全参数掉电 NVS 自动保存）；左手三排覆盖键盘 RGB 开关 / 13 种灯效 / HSB / 速度 / `BOOST` 电池解锁 / `IND` 指示灯 / `DECAY` 余晖 / `BATT` 一键 `1–0` 数字查电；右手二三排覆盖双屏 OLED 20 页切换、`O_EGG` 随机召唤 7 秒彩蛋、`O_AUTO` 自动轮播、`O_SPD-/+` 6 档速度（`1MIN/5MIN/15M/30M/1H/4H`）及 `O_RAND` 随机/顺序轮播切换。

#### Layer 4 (`CODE` — 长按 Dongle `K4` `450 ms` 进/出，Vibe Coding 看板娘模式)

![Layer 4 CODE 物理布局可视化键位图](./keymap_layer4_code.png)

- **60 键零打断透传**：进入 `CODE` 层后，左右手 60 颗键盘按键默认全部为 `&trans`，日常打字以及按住 `FUNC` / `RAISE` / `ADJUST` 全部照常生效；同时这 60 键在 ZMK Studio 中同样开放，可按个人习惯单独覆写专属 IDE 宏。
- **Dongle 8 槽切换为 AI 控制台**：`K1` 确认/全接受（`RET / ⌘RET`）、`K2` 取消/强停（`ESC / ^C`）、`K3` 语音听写/切 AI 模式（`MIC / ⇧TAB`）、`K4` 聚焦等待 AI / 长按 `450 ms` 退出；组合键 `2+3 / 2+4` 切换五位看板娘（`Gemini / Codex / Claude / Grok / DeepSeek`），`3+4` 呼出命令面板（`⌘⇧P`），`1+4` 在 Coding 中随时切页巡检仪表盘/主题。

---

### 4.3 `BASE` 层 9 组 7 秒全屏彩蛋秘密组合键

> 触发后左右键盘 0.91" OLED、Dongle 2.0" 全彩高清大屏与 9 颗彩虹灯环三端同步演出 `7.0 s`（播放中按任意 OLED 切页键可提前退出）；数字行组合均启用 `require-prior-idle-ms` 前置空闲防打字误触。

| 组合键（`BASE` 层） | 触发窗口 / 前置空闲 | 触发彩蛋（7.0 秒三端同步） |
| :--- | :---: | :--- |
| **`左旋钮 + 右旋钮` 同按** | `120 ms` / 无 | 随机不重复 8 选 1 彩蛋（`OLED_EGG`） |
| **`1 + 2 + 3`** | `55 ms` / `150 ms` | 跨年海湾城市夜空满屏烟花 |
| **`2 + 3 + 4`** | `55 ms` / `150 ms` | 超级单体龙卷风与闪电 |
| **`3 + 4 + 5`** | `55 ms` / `150 ms` | 跨屏往返星际巨龙吐息 |
| **`5 + 6 + 7`**（跨双手缝） | `55 ms` / `150 ms` | 月夜深海巨鲸双跃海 |
| **`6 + 7 + 8`** | `55 ms` / `150 ms` | 四幕飞碟牵引光束吸猫/羊 |
| **`7 + 8 + 9`** | `55 ms` / `150 ms` | 68 px 跨屏炽焰流星雨 |
| **`8 + 9 + 0`** | `55 ms` / `150 ms` | 双重型火箭齐发升空 + 级间分离 |
| **`ESC + BSPC`**（左右最外上角） | `60 ms` / `120 ms` | 双屏黑洞坍缩超新星爆发 |

---

### 4.4 五层双旋钮（EC11）功能速查

| 层 | 左旋钮旋转 | 左旋钮下压 (`pos 42`) | 右旋钮旋转 | 右旋钮下压 (`pos 43`) |
| :--- | :--- | :--- | :--- | :--- |
| **`BASE` (0)** | 音量加 / 减 | **切换左屏 OLED**（切至 P11–P20 自动双屏联动） | 上 / 下翻页 (`PgUp / PgDn`) | **切换右屏 OLED**（切至 P11–P20 自动双屏联动） |
| **`FUNC` (1)** | 屏幕亮度增 / 减 | 播放 / 暂停 (`C_PP`) | 下一曲 / 上一曲 | 双屏翻上一页 OLED |
| **`RAISE` (2)** | 音量加 / 减 | **一键静音 (`C_MUTE`)** | 光标右 / 左移动 | `&trans`（透传切右屏 OLED） |
| **`ADJUST` (3)** | **键盘 RGB 亮度 ±5%** | 开关键盘 RGB 氛围灯 | **键盘 RGB 色相 ±10°** | 双屏同步翻下一页 OLED |
| **`CODE` (4)** | 音量加 / 减 | `&trans`（透传切左屏 OLED） | 上 / 下翻页 (`PgUp / PgDn`) | `&trans`（透传切右屏 OLED） |

## 5. 预编译产物（[`out/`](./out/)）

| 固件文件 | 刷入目标 | 文件体积 | FLASH / RAM 实测占用 | 说明 |
| :--- | :--- | :---: | :---: | :--- |
| `sofle_v21_dongle_studio.uf2` | **Sofle-Dongle 接收器** | `1,380,352 B`<br>(`1.3 MB`) | FLASH `690,164 B / 792 KB` (`85.10%`，余 `120.8 KB`)<br>RAM `188,422 B / 256 KB` (`71.88%`，余 `73.7 KB`，含 `28 KB` LVGL 池) | Central 主机 + FW 2.5.0：USB/BT 与 Apple/Win/iOS/Linux 像素 Logo 顶栏 + 三层自动 Host OS 识别 + 极细 `3 px` 主题化进度线 + 屏幕偏好 NVS 记忆（`sofle_dscr/prefs`）+ 专属 Vibe Coding 五大看板娘（5 款品牌 Logo 徽章与水印 + 50 态表情 + 等比物理键位与 `2×2` 金色组合剪影 Studio HUD）+ 50 FPS 0 Hz 亚步进护眼 9 灯环 + 22 套无文字遮挡高清主题 + 仿 Apple `hello.`/`你好` 手写唤醒 + 3× 重发 `SRGB_SYS_*` 分体控制 + 双通道 Vibe + BLE 加固 + Studio |
| `sofle_v21_left_periph.uf2` | **Sofle 左手键盘** | `743,424 B`<br>(`726 KB`) | FLASH `371,488 B / 792 KB` (`45.81%`)<br>RAM `77,308 B / 256 KB` (`29.49%`) | Peripheral 从机（20 套 OLED + 5 层同步含 `CODE` + 开机/唤醒过场 + 方案 B 顶栏 + 50 FPS RGB + 本地单手 1.5 s 防死锁热键 + BLE 加固） |
| `sofle_v21_right_periph.uf2` | **Sofle 右手键盘** | `743,424 B`<br>(`726 KB`) | FLASH `371,520 B / 792 KB` (`45.81%`)<br>RAM `77,308 B / 256 KB` (`29.49%`) | Peripheral 从机（20 套 OLED + 5 层同步含 `CODE` + 开机/唤醒过场 + 方案 B 顶栏 + 50 FPS RGB + 本地单手 1.5 s 防死锁热键 + BLE 加固） |
| `sofle_v21_settings_reset.uf2` | **首次配对前清槽用** | `103 KB` | — | 三台主控首次 1 拖 2 配对前先刷此固件清空旧蓝牙绑定 |

> [!IMPORTANT]
> **刷入 Dongle 固件前务必先核对 nRF52840 的 UF2 Bootloader 版本（需 `>= 0.9.0`，推荐 `0.11.0`）！**
> - 市面常见 SuperMini / ProMicro nRF52840 兼容板出厂常预装老旧的 **`UF2 Bootloader 0.6.0`**（可在 `NICENANO` U 盘里的 `INFO_UF2.TXT` 查看）。
> - `0.6.0` 将用户程序分区上限写死在 `0xAD000`（**540 KB**），而 FW 2.5.0 Dongle 固件（含 LVGL 9 + Vibe Coding 五位看板娘品牌 Logo 与 50 态真实表情 + 50 FPS 0 Hz 亚步进 9 灯环控制 + 22 套高清主题 + OLED 同源遥测 + ZMK Studio）程序本体约 **674 KB**（`690,164 B`，`85.10%`，`0x26000..0xCExxx`）。直接用 `0.6.0` 刷入会出现 **复制完 U 盘不自动弹出、拔插后仅红蓝灯闪且黑屏无反应** 的现象。
> - **升级方法（10 秒完成，无需烧录器）**：前往 [Adafruit_nRF52_Bootloader Releases](https://github.com/adafruit/Adafruit_nRF52_Bootloader/releases) 下载官方 `update-nice_nano_bootloader-0.11.0_nosd.uf2`（对应 `nice!nano` / `nRF52840-nicenano`），双击复位键进入 `NICENANO` 后先拖入该升级包，等待自动重启并重新检查 `INFO_UF2.TXT` 显示 `0.11.0`（用户分区扩展至 `0xED000` / 796 KB），再按顺序刷入 `sofle_v21_settings_reset.uf2` 与 `sofle_v21_dongle_studio.uf2`。

## 6. 本地 Docker 一键编译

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
