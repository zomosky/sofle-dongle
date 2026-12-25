#!/usr/bin/env python3
"""Generate standalone interactive HTML soldering workbench for Sofle-Dongle v1.

Features:
- 1:1 millimeter-registered real matte-black ENIG PCB renders (Top +Z & Bottom -Z)
  from `out/textures/pcb_black_{top,bot}_ortho.png` (embedded inline as high-res
  WebP `max_side=1680, quality=92`, falling back to `pcb_{top,bot}_color.png`
  only if ortho files have not been rendered yet).
- Exact pad coordinates, sizes, layers & nets pulled directly from live EasyEDA
  Pro `pcb/spec/routed_layout.json` merged with metadata from
  `pcb/spec/sofle_dongle_v1_spec.json`.
- Bench-soldering UX upgrades:
  - Spotlight Dimming Mode (ON by default) + pulsing target halos + smart
    non-overlapping numbered leader-line callouts (`#1 R_FL_CS 10k`, `LED1 缺口=GND`).
  - Auto-face flip, auto-focus step bounding-box zoom, `🎯 聚焦本步` button,
    smooth click-to-zoom on any BOM row with target reticle + Pin-1 polarity arrow
    + pad net labels.
  - Instant Search / Quick-Jump bar (by ref, value, LCSC, or keyword incl. `BOOST`
    and `B+ / B-`).
  - High-contrast Face & Orientation Compass Banner + 4-edge PCB compass labels.
  - Bidirectional hover sync between BOM rows and PCB canvas + live Inspector card.
  - 13-Pin ProMicro nRF52840 (`捷兴泰电子`, 33.00 × 17.78 mm) ghost overhang overlay
    showing `B- / B+` hole #1 left unpopulated + `300 mA` `▲ BOOST` pre-solder step.
"""

from __future__ import annotations

import base64
import io
import json
from collections import defaultdict
from pathlib import Path
from typing import Any

from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
SPEC_PATH = ROOT / "pcb" / "spec" / "sofle_dongle_v1_spec.json"
ROUTED_PATH = ROOT / "pcb" / "spec" / "routed_layout.json"
TEX_DIR = ROOT / "out" / "textures"
TOP_ORTHO_PNG = TEX_DIR / "pcb_black_top_ortho.png"
BOT_ORTHO_PNG = TEX_DIR / "pcb_black_bot_ortho.png"
TOP_FALLBACK_PNG = TEX_DIR / "pcb_top_color.png"
BOT_FALLBACK_PNG = TEX_DIR / "pcb_bot_color.png"
OUT_HTML = ROOT / "pcb" / "docs" / "soldering_guide.html"

# Component descriptions, polarity hints & categories for interactive inspector & callouts
COMP_META: dict[str, dict[str, Any]] = {
    "U1": {
        "cat": "controller",
        "desc": "主控 捷兴泰 13P/侧 ProMicro nRF52840（第1对孔 B-/B+ 悬空不焊排针，仅切 2×12P 焊第2～13孔；焊排针前先短接主控背面 ▲ BOOST 开启 300mA 快充）",
        "polarity": "★ 13P 对齐：芯片朝你 / USB-C 朝右(背面) / 粉色天线朝左；B-/B+ 悬空；焊前短接背面 ▲ BOOST",
        "callout": "U1 13P错1孔+BOOST",
    },
    "J_LCD": {
        "cat": "display_header",
        "desc": "2.0 寸 ST7789V 320×240 IPS 彩屏 8P 排针（官方 C492407，GMT020-02-8P 原装塑料座直焊）",
        "polarity": "★ 8P 线序(上→下)：1:GND · 2:VCC · 3:SCL · 4:SDA · 5:RES · 6:DC · 7:CS · 8:BLK",
        "callout": "J_LCD 1:GND→8:BLK",
    },
    "SW1": {
        "cat": "choc_hotswap",
        "desc": "凯华 Choc V1 矮轴热插拔座（官方 C5333465，仿麦金塔软驱主按键）",
        "polarity": "★ 定位柱入孔：背面两颗塑胶定位柱卡入 3.0mm 大孔后大锡量焊双翼",
        "callout": "SW1 Choc热插拔",
    },
    "SW2": {
        "cat": "tact_front",
        "desc": "正面下巴微动 K2（官方 C26638 3×4×2mm，ESC / 打断）",
        "polarity": "无极性（居中贴平于白框内，避免歪斜卡键帽）",
        "callout": "SW2 K2微动",
    },
    "SW3": {
        "cat": "tact_front",
        "desc": "正面下巴微动 K3（官方 C26638 3×4×2mm，语音 / Vibe 切换）",
        "polarity": "无极性（居中贴平于白框内，避免歪斜卡键帽）",
        "callout": "SW3 K3微动",
    },
    "SW4": {
        "cat": "tact_front",
        "desc": "正面下巴微动 K4（官方 C26638 3×4×2mm，切屏 / USB-BLE 切换）",
        "polarity": "无极性（居中贴平于白框内，避免歪斜卡键帽）",
        "callout": "SW4 K4微动",
    },
    "LED1": {
        "cat": "rgb_led",
        "desc": "顶右反贴彩虹灯珠 SK6812MINI-E（官方 C5149201，正面焊向后发光，Pin 1 斜角缺口脚=GND）",
        "polarity": "★ 有极性：斜角缺口脚 = Pin 1 (GND 红色圈，左下角)，≤290°C 单脚<2s",
        "callout": "LED1 缺口=GND",
    },
    "LED2": {
        "cat": "rgb_led",
        "desc": "中右侧翼反贴彩虹灯珠 SK6812MINI-E（官方 C5149201，电源开关旁，正面焊向后发光）",
        "polarity": "★ 有极性：斜角缺口脚 = Pin 1 (GND 红色圈，左下角)，≤290°C 单脚<2s",
        "callout": "LED2 缺口=GND",
    },
    "LED3": {
        "cat": "rgb_led",
        "desc": "软驱右侧下巴反贴彩虹灯珠 SK6812MINI-E（官方 C5149201，背面焊向前透光，正面凸起 0mm）",
        "polarity": "★ 有极性(270°)：斜角缺口脚 = Pin 1 (GND 红色圈，左上角)，≤290°C",
        "callout": "LED3 缺口=GND",
    },
    "LED4": {
        "cat": "rgb_led",
        "desc": "K3/软驱间下巴反贴彩虹灯珠 SK6812MINI-E（官方 C5149201，背面焊向前透光）",
        "polarity": "★ 有极性(270°)：斜角缺口脚 = Pin 1 (GND 红色圈，左上角)，≤290°C",
        "callout": "LED4 缺口=GND",
    },
    "LED5": {
        "cat": "rgb_led",
        "desc": "底部左下巴反贴彩虹灯珠 SK6812MINI-E（官方 C5149201，背面焊向前透光）",
        "polarity": "★ 有极性(180°)：斜角缺口脚 = Pin 1 (GND 红色圈，左下角)，≤290°C",
        "callout": "LED5 缺口=GND",
    },
    "LED6": {
        "cat": "rgb_led",
        "desc": "左彩虹徽标反贴彩虹灯珠 SK6812MINI-E（官方 C5149201，背面焊向前透光）",
        "polarity": "★ 有极性(90°)：斜角缺口脚 = Pin 1 (GND 红色圈，右下角)，≤290°C",
        "callout": "LED6 缺口=GND",
    },
    "LED7": {
        "cat": "rgb_led",
        "desc": "中左侧翼反贴彩虹灯珠 SK6812MINI-E（官方 C5149201，USB-C 槽下，正面焊向后发光）",
        "polarity": "★ 有极性：斜角缺口脚 = Pin 1 (GND 红色圈，左下角)，≤290°C 单脚<2s",
        "callout": "LED7 缺口=GND",
    },
    "LED8": {
        "cat": "rgb_led",
        "desc": "顶左反贴彩虹灯珠 SK6812MINI-E（官方 C5149201，正面焊向后发光）",
        "polarity": "★ 有极性：斜角缺口脚 = Pin 1 (GND 红色圈，左下角)，≤290°C 单脚<2s",
        "callout": "LED8 缺口=GND",
    },
    "LED9": {
        "cat": "rgb_led",
        "desc": "顶中反贴彩虹灯珠 SK6812MINI-E（官方 C5149201，正面焊向后发光，DOUT 经 R_LED_EXP 级联至 J_EXP.5）",
        "polarity": "★ 有极性：斜角缺口脚 = Pin 1 (GND 红色圈，左下角)，≤290°C 单脚<2s",
        "callout": "LED9 缺口=GND",
    },
    "Q_RGB": {
        "cat": "mosfet",
        "desc": "AO3401A P-MOSFET 灯环硬件断电开关（官方 C15127 SOT-23，P1.04 高阻/高电平 0.000mA 零漏电！）",
        "polarity": "★ 有极性(SOT-23 天然防呆)：单脚侧=Pin 3 (VCC_RGB)，双脚侧=Pin 1(G)/Pin 2(S)",
        "callout": "Q_RGB AO3401A",
    },
    "R_RGB_PU": {
        "cat": "resistor",
        "desc": "Q_RGB 栅极上拉电阻 100kΩ（0603，丝印 104，C25803，保证开机与休眠严格关断灯环）",
        "polarity": "无极性（0603 丝印 104）",
        "callout": "R_RGB_PU 100k",
    },
    "R_RGB_DIN": {
        "cat": "resistor",
        "desc": "SK6812MINI-E 数据串阻 330Ω（0603，丝印 331，C23138，与 Sofle 同款阻尼防倒灌）",
        "polarity": "无极性（0603 丝印 331）",
        "callout": "R_RGB_DIN 330Ω",
    },
    "U2": {
        "cat": "flash_ic",
        "desc": "Winbond W25Q128JVSIQ 16MB SPI NOR Flash（官方 C97521，SOIC-8 208mil）",
        "polarity": "★ 有极性：芯片凹坑圆点严格对准背面视图【右下角 Pin 1 (/CS 红色圈)】！",
        "callout": "U2 W25Q128 P1右下",
    },
    "R_FL_CS": {
        "cat": "resistor",
        "desc": "W25Q128 片选 /CS 上拉电阻 10kΩ（0603，丝印 103，C25804）",
        "polarity": "无极性（0603 丝印 103）",
        "callout": "R_FL_CS 10k",
    },
    "R_BL1": {
        "cat": "resistor",
        "desc": "ST7789 背光 PWM 串联阻尼电阻 100Ω（0603，丝印 101，C22775）",
        "polarity": "无极性（0603 丝印 101）",
        "callout": "R_BL1 100Ω",
    },
    "R_BL2": {
        "cat": "resistor",
        "desc": "ST7789 背光下拉电阻 100kΩ（0603，丝印 104，C25803，防上电闪屏）",
        "polarity": "无极性（0603 丝印 104）",
        "callout": "R_BL2 100k",
    },
    "R_LED_EXP": {
        "cat": "resistor_exp",
        "desc": "LED9 DOUT → J_EXP.5 外部灯带级联阻尼电阻 330Ω（0603，C23138，默认不焊 DNP）",
        "polarity": "无极性（默认不焊 DNP）",
        "callout": "R_LED_EXP 330Ω",
    },
    "C1": {
        "cat": "capacitor",
        "desc": "主控 3.3V 主储能滤波电容 10µF（唯一 0805，C15850）",
        "polarity": "无极性（0805 陶瓷电容，体格比 0603 大一号）",
        "callout": "C1 10µF(0805)",
    },
    "C2": {
        "cat": "capacitor",
        "desc": "主控 3.3V 高频去耦电容 100nF（0603，C14663）",
        "polarity": "无极性（0603 陶瓷电容）",
        "callout": "C2 100nF",
    },
    "C3": {
        "cat": "capacitor",
        "desc": "LCD 供电本地去耦电容 100nF（0603，C14663）",
        "polarity": "无极性（0603 陶瓷电容）",
        "callout": "C3 100nF",
    },
    "C4": {
        "cat": "capacitor",
        "desc": "W25Q128 Flash 本地去耦电容 100nF（0603，C14663）",
        "polarity": "无极性（0603 陶瓷电容）",
        "callout": "C4 100nF",
    },
    "C5": {
        "cat": "capacitor",
        "desc": "彩虹灯环上额本地去耦电容 100nF（0603，C14663，VCC_RGB ↔ GND）",
        "polarity": "无极性（0603 陶瓷电容）",
        "callout": "C5 100nF",
    },
    "C6": {
        "cat": "capacitor",
        "desc": "彩虹灯环下巴本地去耦电容 100nF（0603，C14663，VCC_RGB ↔ GND）",
        "polarity": "无极性（0603 陶瓷电容）",
        "callout": "C6 100nF",
    },
    "SW_PWR": {
        "cat": "power_switch",
        "desc": "原装 ALPS SSSS811101 卧贴拨动开关（官方 C109335，300mA，完全承受 300mA 快充，含 4 个 GND 固定耳）",
        "polarity": "★ 有方向：拨柄朝板边外侧，向上拨=ON (Pin 1-2) / 向下拨=OFF",
        "callout": "SW_PWR 拨上=ON",
    },
    "RSW1": {
        "cat": "reset_switch",
        "desc": "常见侧按复位轻触开关 K2-1114SA-A4SW-06（官方 C136662，4.8×3.5×1.65mm，双击进 Bootloader）",
        "polarity": "★ 有方向：黑色按键帽朝板边外侧对齐外壳复位销",
        "callout": "RSW1 侧按复位",
    },
    "CN1": {
        "cat": "battery_connector",
        "desc": "1.25mm 卧贴锂电池插座 A1254WR-S-2P（官方 C272975，含 MP1/MP2 固定耳）",
        "polarity": "★ 有极性：开口朝上，背面视图右脚=Pin 1 (B+ 红线) / 左脚=Pin 2 (GND 黑线)",
        "callout": "CN1 右+=B+",
    },
    "J_EXP": {
        "cat": "exp_header",
        "desc": "2×4P 2.54mm 贴片扩展接口（官方 C9900022998，位于中下区，后壳封闭默认不焊 DNP）",
        "polarity": "默认不焊 (DNP)；如焊接请核对 Pin 1 (VCC)",
        "callout": "J_EXP 8P(DNP)",
    },
    "JP_BAT_RAW": {
        "cat": "solder_jumper",
        "desc": "电池正极通往 U1 Pin 24 (RAW) 跳线（默认断开！实测主控 RAW↔B+ 为 0Ω 导通后再用锡桥短接）",
        "polarity": "无极性（0Ω 导通则锡桥短接；不通则保持断开）",
        "callout": "JP_BAT 0Ω短接",
    },
    "PAD_BPLUS": {
        "cat": "battery_pad",
        "desc": "裸线锂电池正极焊盘 B+（接于 SW_PWR 前 B_RAW_POS，裸线电池同样受开关控制！）",
        "polarity": "★ 正极红线 (+3.7V)：焊前务必核对极性",
        "callout": "PAD_B+ 红线",
    },
    "PAD_BMINUS": {
        "cat": "battery_pad",
        "desc": "裸线锂电池负极焊盘 B-（GND）",
        "polarity": "★ 负极黑线 (GND)",
        "callout": "PAD_B- 黑线",
    },
    "PAD_MCU_BPLUS": {
        "cat": "battery_pad",
        "desc": "开关后供电输出焊盘 MCU B+（位于 U1 下方；仅当非标克隆板 RAW≠B+ 时，保持 JP_BAT_RAW 断开并用此焊盘飞线至主控第 1 孔 B+）",
        "polarity": "仅非标板 RAW≠B+ 备用飞线焊盘（标准板无需焊接）",
        "callout": "MCU B+ 备用飞线",
    },
}


def encode_webp_b64(png_path: Path, max_side: int = 1680, quality: int = 92) -> str:
    """Downscale 4K matte-black PCB render cleanly to crisp WebP and base64-encode."""
    with Image.open(png_path) as im:
        im = im.convert("RGB")
        w, h = im.size
        scale = min(1.0, max_side / max(w, h))
        if scale < 1.0:
            im = im.resize((int(round(w * scale)), int(round(h * scale))), Image.Resampling.LANCZOS)
        buf = io.BytesIO()
        im.save(buf, format="WEBP", quality=quality, method=6)
        return base64.b64encode(buf.getvalue()).decode("ascii")


def build_pcb_payload(spec: dict[str, Any], routed: dict[str, Any]) -> dict[str, Any]:
    """Merge live EasyEDA Pro routed coordinates with rich BOM/spec metadata."""
    routed_comps = {c["ref"]: c for c in routed["components"]}
    routed_pads_by_ref: dict[str, list[dict[str, Any]]] = defaultdict(list)
    for p in routed["pads"]:
        routed_pads_by_ref[p["ref"]].append(p)

    layer_name = {1: "F.Cu", 2: "B.Cu", 11: "Multi", 12: "Multi"}

    components = []
    for c_spec in spec["components"]:
        ref = c_spec["ref"]
        rc = routed_comps.get(ref, {})
        meta = COMP_META.get(
            ref,
            {
                "cat": "other",
                "desc": c_spec.get("notes", ""),
                "polarity": "无极性",
                "callout": ref,
            },
        )
        side = "top" if rc.get("layer", 1 if c_spec["side"] == "top" else 2) == 1 else "bottom"
        pads_out = []
        for p in routed_pads_by_ref.get(ref, []):
            lay = layer_name.get(int(p["layer"]), "Multi")
            hd = float(p.get("hole_d", 0.0) or 0.0)
            pw = float(p["w"])
            ph = float(p["h"])
            rot = float(p.get("rot", 0.0)) % 180.0
            if abs(rot - 90.0) < 15.0:
                pw, ph = ph, pw
            is_npth = (hd > 0.05) and (not p.get("num")) and (not p.get("net"))
            pad_type = "np_thru_hole" if is_npth else ("thru_hole" if hd > 0.05 else "smd")
            pads_out.append({
                "n": str(p.get("num", "")),
                "net": str(p.get("net", "")),
                "l": lay,
                "t": pad_type,
                "sh": str(p.get("shape", "RECT")).upper(),
                "x": round(float(p["x"]), 3),
                "y": round(float(p["y"]), 3),
                "w": round(pw, 3),
                "h": round(ph, 3),
                "d": round(hd, 3),
            })

        bbox = c_spec.get("bbox_xy", [0, 0, 0, 0])
        components.append({
            "ref": ref,
            "val": c_spec.get("value", ""),
            "lcsc": c_spec.get("lcsc", ""),
            "fp": c_spec.get("package", ""),
            "cat": meta["cat"],
            "desc": meta["desc"],
            "polarity": meta.get("polarity", "无极性"),
            "callout": meta.get("callout", ref),
            "notes": c_spec.get("notes", ""),
            "side": side,
            "x": round(float(rc.get("x", c_spec["x"])), 3),
            "y": round(float(rc.get("y", c_spec["y"])), 3),
            "rot": round(float(rc.get("rot", c_spec.get("rot", 0))), 1),
            "h": round(float(c_spec.get("height_mm", 0.0)), 2),
            "bw": round(abs(bbox[2] - bbox[0]), 2),
            "bh": round(abs(bbox[3] - bbox[1]), 2),
            "pads": pads_out,
        })

    u1_p1 = next((p for p in routed_pads_by_ref.get("U1", []) if str(p.get("num")) == "1"), None)
    u1_usb_inward = bool(u1_p1 and float(u1_p1["x"]) > 17.0)

    return {
        "project": spec["project"],
        "width_mm": float(spec["board"]["width_mm"]),
        "height_mm": float(spec["board"]["height_mm"]),
        "corner_r": float(spec["board"].get("corner_radius_mm", 2.0)),
        "track_count": int(routed.get("track_count", 0)),
        "via_count": int(routed.get("via_count", 0)),
        "pad_count": int(routed.get("pad_count", 0)),
        "u1_usb_inward": u1_usb_inward,
        "mounting_holes": spec["keepouts"]["mounting_holes"],
        "components": components,
    }


HTML_TEMPLATE = r"""<!DOCTYPE html>
<html lang="zh-CN">
<head>
<meta charset="UTF-8" />
<meta name="viewport" content="width=device-width, initial-scale=1.0" />
<title>Sofle-Dongle v1 Rev 2.2.1 · 哑光黑沉金交互式焊接工作台 (300mA快充 / 13P主控版)</title>
<style>
  :root {
    --bg-desk: #0d0f13;
    --bg-panel: #14171d;
    --bg-card: #1b1f27;
    --bg-hover: #232833;
    --border: #2a303c;
    --border-strong: #3b4455;
    --text-main: #f0ece3;
    --text-sub: #a6aebb;
    --text-mute: #70798a;
    --gold: #d9ae52;
    --gold-bright: #f4d078;
    --amber: #f59e0b;
    --amber-soft: rgba(245, 158, 11, 0.16);
    --emerald: #22c55e;
    --emerald-soft: rgba(34, 197, 94, 0.15);
    --crimson: #ef4444;
    --crimson-soft: rgba(239, 68, 68, 0.14);
    --cyan: #38bdf8;
    --cyan-soft: rgba(56, 189, 248, 0.15);
    --font-sans: "SF Pro Display", "PingFang SC", "Hiragino Sans GB", "Microsoft YaHei", -apple-system, sans-serif;
    --font-mono: "SF Mono", "JetBrains Mono", "Menlo", "Consolas", monospace;
  }

  * { box-sizing: border-box; margin: 0; padding: 0; }
  html, body {
    height: 100%;
    overflow: hidden;
    background: var(--bg-desk);
    color: var(--text-main);
    font-family: var(--font-sans);
    font-size: 13px;
    line-height: 1.5;
    -webkit-font-smoothing: antialiased;
  }

  .app {
    display: grid;
    grid-template-rows: 54px minmax(0, 1fr);
    height: 100vh;
    width: 100vw;
    overflow: hidden;
  }

  /* Top Toolbar */
  .topbar {
    display: flex;
    align-items: center;
    justify-content: space-between;
    gap: 12px;
    padding: 0 16px;
    background: var(--bg-panel);
    border-bottom: 1px solid var(--border);
    z-index: 20;
  }
  .brand { display: flex; align-items: center; gap: 10px; min-width: 0; }
  .brand-mark {
    width: 30px; height: 28px; border-radius: 6px;
    background: linear-gradient(145deg, #272216, #14120d);
    border: 1px solid var(--gold);
    display: grid; place-items: center;
    font-family: var(--font-mono); font-weight: 700; font-size: 11px;
    color: var(--gold-bright); flex-shrink: 0;
  }
  .brand-title { font-size: 14px; font-weight: 600; white-space: nowrap; }
  .brand-sub { font-size: 11px; color: var(--text-mute); font-family: var(--font-mono); white-space: nowrap; }

  .controls-group { display: flex; align-items: center; gap: 8px; flex-wrap: nowrap; }
  .seg {
    display: inline-flex;
    background: #0f1217;
    border: 1px solid var(--border);
    border-radius: 7px;
    padding: 2px;
    gap: 2px;
  }
  .seg button {
    background: transparent; border: none; color: var(--text-sub);
    padding: 4px 10px; border-radius: 5px; font-size: 12px;
    font-family: var(--font-sans); cursor: pointer; white-space: nowrap;
    transition: all 0.14s ease;
  }
  .seg button:hover { color: var(--text-main); background: rgba(255,255,255,0.04); }
  .seg button.active {
    background: var(--bg-card); color: var(--gold-bright);
    box-shadow: inset 0 0 0 1px rgba(217, 174, 82, 0.45);
    font-weight: 600;
  }
  .pill-boost {
    padding: 3px 9px; border-radius: 99px; font-size: 11px; font-family: var(--font-mono);
    font-weight: 600; color: #6ee7b7; background: rgba(16, 185, 129, 0.14);
    border: 1px solid rgba(52, 211, 153, 0.4); white-space: nowrap; cursor: pointer;
  }
  .pill-boost:hover { background: rgba(16, 185, 129, 0.24); }

  .progress-wrap { display: flex; align-items: center; gap: 10px; flex-shrink: 0; }
  .prog-bar-outer {
    width: 100px; height: 7px; background: #0d1014;
    border: 1px solid var(--border); border-radius: 99px; overflow: hidden;
  }
  .prog-bar-inner {
    height: 100%; width: 0%;
    background: linear-gradient(90deg, var(--gold), var(--emerald));
    transition: width 0.25s ease;
  }
  .prog-text { font-family: var(--font-mono); font-size: 11px; color: var(--text-sub); font-variant-numeric: tabular-nums; white-space: nowrap; }
  .btn-ghost {
    background: transparent; border: 1px solid var(--border); color: var(--text-sub);
    padding: 4px 9px; border-radius: 6px; font-size: 11px; cursor: pointer; white-space: nowrap;
  }
  .btn-ghost:hover { border-color: var(--border-strong); color: var(--text-main); background: var(--bg-card); }
  .btn-ghost.active { border-color: var(--gold); color: var(--gold-bright); background: rgba(217,174,82,0.14); }

  /* 3-Column Layout */
  .main {
    display: grid;
    grid-template-columns: 274px minmax(0, 1fr) 416px;
    min-height: 0;
    overflow: hidden;
  }

  /* Left Step Rail + Search */
  .rail {
    background: var(--bg-panel);
    border-right: 1px solid var(--border);
    display: flex; flex-direction: column;
    min-height: 0; overflow: hidden;
  }
  .rail-head {
    padding: 10px 14px 8px;
    border-bottom: 1px solid var(--border);
    display: flex; justify-content: space-between; align-items: baseline;
  }
  .rail-head h2 { font-size: 12px; font-weight: 600; color: var(--text-sub); letter-spacing: 0.4px; }
  .rail-head span { font-size: 11px; color: var(--text-mute); font-family: var(--font-mono); }

  /* Instant Component Search Bar */
  .search-wrap {
    position: relative;
    padding: 8px 10px;
    border-bottom: 1px solid var(--border);
    background: #11141a;
  }
  .search-input-row {
    position: relative;
    display: flex;
    align-items: center;
  }
  .search-input {
    width: 100%;
    background: #0b0d12;
    border: 1px solid var(--border-strong);
    color: var(--text-main);
    border-radius: 7px;
    padding: 6px 26px 6px 10px;
    font-size: 12px;
    font-family: var(--font-sans);
    outline: none;
    transition: border-color 0.15s ease, box-shadow 0.15s ease;
  }
  .search-input:focus {
    border-color: var(--cyan);
    box-shadow: 0 0 0 2px rgba(56, 189, 248, 0.18);
  }
  .search-input::placeholder { color: var(--text-mute); font-size: 11.5px; }
  .search-clear {
    position: absolute; right: 6px;
    background: none; border: none; color: var(--text-mute);
    cursor: pointer; font-size: 12px; padding: 2px 4px; display: none;
  }
  .search-clear.show { display: inline-block; }
  .search-clear:hover { color: var(--text-main); }
  .search-results {
    position: absolute; left: 10px; right: 10px; top: calc(100% - 2px);
    max-height: 290px; overflow-y: auto;
    background: #161b23; border: 1px solid var(--cyan);
    border-radius: 8px; box-shadow: 0 14px 36px rgba(0, 0, 0, 0.72);
    z-index: 40; display: none;
  }
  .search-results.open { display: block; }
  .search-item {
    display: flex; flex-direction: column; gap: 2px;
    width: 100%; text-align: left; background: transparent;
    border: none; border-bottom: 1px solid rgba(42, 48, 60, 0.7);
    padding: 7px 10px; cursor: pointer; color: var(--text-main);
  }
  .search-item:last-child { border-bottom: none; }
  .search-item:hover, .search-item.active { background: rgba(56, 189, 248, 0.14); }
  .search-item-top { display: flex; justify-content: space-between; align-items: center; gap: 6px; }
  .search-ref { font-family: var(--font-mono); font-size: 12px; font-weight: 700; color: var(--gold-bright); }
  .search-step-pill {
    font-family: var(--font-mono); font-size: 10px; padding: 1px 5px;
    border-radius: 4px; background: #0d1117; border: 1px solid var(--border-strong); color: var(--cyan);
  }
  .search-sub { font-size: 11px; color: var(--text-sub); white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
  .search-empty { padding: 10px; font-size: 11.5px; color: var(--text-mute); text-align: center; }

  .step-list { overflow-y: auto; padding: 8px; display: flex; flex-direction: column; gap: 4px; flex: 1; }
  .step-item {
    display: grid; grid-template-columns: 22px 1fr; gap: 8px; align-items: start;
    padding: 8px 10px; border-radius: 8px; border: 1px solid transparent;
    cursor: pointer; background: transparent; text-align: left; color: var(--text-main); width: 100%;
    transition: all 0.14s ease;
  }
  .step-item:hover { background: var(--bg-card); border-color: var(--border); }
  .step-item.active {
    background: #1f242e; border-color: rgba(245, 158, 11, 0.62);
    box-shadow: 0 0 0 1px rgba(245, 158, 11, 0.18);
  }
  .step-item.done .step-title { color: var(--text-sub); }
  .step-check {
    width: 20px; height: 20px; border-radius: 5px;
    border: 1px solid var(--border-strong); background: #101318;
    display: grid; place-items: center;
    font-family: var(--font-mono); font-size: 11px; font-weight: 600; color: var(--text-sub);
    margin-top: 1px; flex-shrink: 0;
  }
  .step-item.active .step-check { border-color: var(--amber); color: var(--amber); background: var(--amber-soft); }
  .step-item.done .step-check { border-color: var(--emerald); background: var(--emerald); color: #09130c; }
  .step-title { font-size: 12.5px; font-weight: 600; line-height: 1.35; margin-bottom: 3px; }
  .step-meta { display: flex; flex-wrap: wrap; gap: 4px; align-items: center; font-size: 10.5px; font-family: var(--font-mono); color: var(--text-mute); }
  .tag {
    padding: 1px 5px; border-radius: 4px; font-size: 10px; font-family: var(--font-mono);
    border: 1px solid var(--border); background: #101318; color: var(--text-sub);
  }
  .tag-bot { color: #fbbf24; border-color: rgba(251, 191, 36, 0.38); background: rgba(251, 191, 36, 0.09); }
  .tag-top { color: #38bdf8; border-color: rgba(56, 189, 248, 0.38); background: rgba(56, 189, 248, 0.09); }
  .tag-warn { color: #fca5a5; border-color: rgba(239, 68, 68, 0.45); background: rgba(239, 68, 68, 0.14); }
  .tag-boost { color: #6ee7b7; border-color: rgba(52, 211, 153, 0.45); background: rgba(16, 185, 129, 0.14); }

  /* Center Real-PCB Stage */
  .stage-wrap {
    position: relative;
    display: flex; flex-direction: column;
    min-width: 0; min-height: 0; overflow: hidden;
    background-color: var(--bg-desk);
    background-image: radial-gradient(circle at 1px 1px, rgba(255,255,255,0.045) 1px, transparent 0);
    background-size: 24px 24px;
  }
  .stage-hud-top {
    position: absolute; top: 10px; left: 12px; right: 12px;
    display: flex; justify-content: space-between; align-items: flex-start; gap: 10px;
    pointer-events: none; z-index: 12;
  }
  .hud-left-col {
    flex: 0 0 auto;
    display: flex; flex-direction: column; align-items: flex-start; gap: 8px;
    pointer-events: none; max-width: 318px; min-width: 0;
  }
  /* High-Contrast Face & Orientation Compass Banner (compact <= 2 lines, zero overflow) */
  .face-banner {
    pointer-events: auto;
    background: rgba(16, 19, 25, 0.96);
    border: 1.5px solid rgba(251, 191, 36, 0.65);
    border-radius: 9px; padding: 6px 10px;
    display: flex; flex-direction: column; gap: 1px;
    box-shadow: 0 8px 24px rgba(0, 0, 0, 0.45);
    max-width: 100%; overflow: hidden;
  }
  .face-banner.top-mode {
    border-color: rgba(56, 189, 248, 0.7);
  }
  .face-banner-row { display: flex; align-items: center; gap: 7px; min-width: 0; }
  .face-dot { width: 8px; height: 8px; border-radius: 50%; background: var(--amber); box-shadow: 0 0 10px var(--amber); flex-shrink: 0; }
  .face-dot.top-face { background: var(--cyan); box-shadow: 0 0 10px var(--cyan); }
  .face-label { font-size: 12px; font-weight: 700; color: #fef3c7; letter-spacing: 0.15px; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
  .face-banner.top-mode .face-label { color: #e0f2fe; }
  .face-cue { font-size: 10.4px; color: var(--text-sub); font-family: var(--font-mono); white-space: nowrap; overflow: hidden; text-overflow: ellipsis; max-width: 294px; }

  .stage-tools { flex: 1 1 auto; min-width: 0; pointer-events: auto; display: flex; flex-wrap: wrap; justify-content: flex-end; gap: 5px; }
  .tool-btn {
    background: rgba(18, 21, 28, 0.96);
    border: 1px solid var(--border-strong); color: var(--text-main);
    padding: 5px 9px; border-radius: 7px; font-size: 11.5px;
    font-family: var(--font-sans); cursor: pointer;
    display: inline-flex; align-items: center; gap: 4px; white-space: nowrap;
    transition: all 0.14s ease;
  }
  .tool-btn:hover { background: var(--bg-hover); border-color: var(--gold); }
  .tool-btn.active { background: rgba(217, 174, 82, 0.2); border-color: var(--gold); color: var(--gold-bright); font-weight: 600; }
  .tool-btn.focus-btn { border-color: rgba(56, 189, 248, 0.6); color: #7dd3fc; background: rgba(56, 189, 248, 0.12); font-weight: 600; }
  .tool-btn.focus-btn:hover { background: rgba(56, 189, 248, 0.24); border-color: var(--cyan); color: #e0f2fe; }

  .canvas-viewport { flex: 1; position: relative; overflow: hidden; cursor: grab; user-select: none; }
  .canvas-viewport:active { cursor: grabbing; }
  #pcbSvg { width: 100%; height: 100%; display: block; }
  #boardGroup { transition: transform 0.28s cubic-bezier(0.22, 1, 0.36, 1); }
  #panZoomGroup { transition: transform 0.34s cubic-bezier(0.22, 1, 0.36, 1); }
  .no-trans { transition: none !important; }

  .stage-hud-bottom {
    position: absolute; bottom: 10px; left: 12px; right: 12px;
    display: flex; justify-content: space-between; align-items: flex-end; gap: 8px;
    pointer-events: none; z-index: 12;
  }
  .batch-pills {
    pointer-events: auto;
    display: inline-flex; flex-wrap: wrap; gap: 4px;
    background: rgba(16, 19, 25, 0.96);
    border: 1px solid var(--border-strong);
    border-radius: 8px; padding: 4px;
  }
  .batch-pills:empty { display: none; }
  .batch-btn {
    background: transparent; border: 1px solid transparent; color: var(--text-sub);
    padding: 4px 8px; border-radius: 5px; font-size: 11.2px; cursor: pointer; white-space: nowrap;
    transition: all 0.14s ease;
  }
  .batch-btn:hover { color: var(--text-main); background: rgba(255,255,255,0.06); }
  .batch-btn.active { background: var(--amber-soft); border-color: rgba(245, 158, 11, 0.6); color: #fcd34d; font-weight: 600; }

  .legend-box {
    pointer-events: auto;
    background: rgba(16, 19, 25, 0.96);
    border: 1px solid var(--border);
    border-radius: 8px; padding: 5px 10px;
    display: flex; gap: 10px; font-size: 11px; color: var(--text-sub); white-space: nowrap;
    margin-left: auto;
  }
  .leg-item { display: inline-flex; align-items: center; gap: 5px; }
  .leg-sw { width: 9px; height: 9px; border-radius: 2px; }

  /* Floating Component Inspector (flex-child below face-banner: zero overlap!) */
  .inspector {
    pointer-events: auto;
    width: 278px;
    background: rgba(16, 20, 27, 0.96);
    border: 1.5px solid var(--cyan); border-radius: 9px;
    padding: 8px 10px; z-index: 16;
    box-shadow: 0 14px 36px rgba(0, 0, 0, 0.68);
    display: none;
  }
  .inspector.show { display: block; }
  .inspector.preview-only { border-color: rgba(217, 174, 82, 0.72); pointer-events: none; }
  .insp-head { display: flex; justify-content: space-between; align-items: center; gap: 6px; margin-bottom: 5px; }
  .insp-ref { font-family: var(--font-mono); font-size: 12.8px; font-weight: 700; color: var(--gold-bright); }
  .insp-mode-badge {
    font-size: 9.8px; font-family: var(--font-mono); padding: 1px 5px; border-radius: 4px;
    background: rgba(56, 189, 248, 0.16); color: #7dd3fc; border: 1px solid rgba(56, 189, 248, 0.35);
    white-space: nowrap; flex-shrink: 0;
  }
  .insp-close { background: none; border: none; color: var(--text-mute); cursor: pointer; font-size: 13px; padding: 1px 4px; }
  .insp-close:hover { color: var(--text-main); }
  .insp-grid { display: grid; grid-template-columns: 54px 1fr; gap: 2px 7px; font-size: 10.6px; margin-bottom: 6px; }
  .insp-k { color: var(--text-mute); }
  .insp-v { color: var(--text-main); font-family: var(--font-mono); word-break: break-word; }
  .insp-pol {
    background: rgba(239, 68, 68, 0.12); border: 1px solid rgba(239, 68, 68, 0.38);
    color: #fecaca; border-radius: 6px; padding: 4px 7px; font-size: 10.5px; margin-bottom: 6px; line-height: 1.38;
  }
  .insp-pol.neutral {
    background: rgba(148, 163, 184, 0.08); border-color: var(--border); color: var(--text-sub);
  }
  .insp-pads {
    border-top: 1px solid var(--border); padding-top: 5px;
    max-height: 106px; overflow-y: auto;
    font-family: var(--font-mono); font-size: 10px; color: var(--text-sub);
    display: flex; flex-direction: column; gap: 2px;
  }

  /* Right Detail Panel */
  .detail {
    background: var(--bg-panel);
    border-left: 1px solid var(--border);
    display: flex; flex-direction: column;
    min-height: 0; overflow: hidden;
  }
  .detail-scroll { flex: 1; overflow-y: auto; padding: 13px 15px 18px; display: flex; flex-direction: column; gap: 11px; }
  .step-header-block { display: flex; flex-direction: column; gap: 4px; }
  .step-kicker { display: flex; justify-content: space-between; align-items: center; font-family: var(--font-mono); font-size: 11px; color: var(--amber); }
  .step-h1 { font-size: 15px; font-weight: 700; line-height: 1.32; }

  .spec-strip { display: grid; grid-template-columns: repeat(3, 1fr); gap: 6px; }
  .spec-box { background: var(--bg-card); border: 1px solid var(--border); border-radius: 7px; padding: 6px 8px; }
  .spec-box .sk { font-size: 10px; color: var(--text-mute); margin-bottom: 2px; }
  .spec-box .sv { font-size: 11.8px; font-weight: 600; font-family: var(--font-mono); color: var(--text-main); }
  .spec-box .sv.hot { color: #fb923c; }

  .card { background: var(--bg-card); border: 1px solid var(--border); border-radius: 8px; padding: 10px 12px; }
  .card-title {
    font-size: 11.2px; font-weight: 700; color: var(--gold-bright); letter-spacing: 0.3px;
    margin-bottom: 6px; display: flex; justify-content: space-between; align-items: center; gap: 6px;
  }
  .card-title-hint { font-size: 10px; font-weight: 500; color: var(--text-mute); font-family: var(--font-mono); }
  .card p, .card li { font-size: 12px; color: #d6dbe5; line-height: 1.54; }
  .card ul { padding-left: 16px; display: flex; flex-direction: column; gap: 5px; }
  .card code {
    font-family: var(--font-mono); font-size: 11px;
    background: #101318; padding: 1px 4px; border-radius: 4px; color: #fcd34d;
  }

  .card-danger { background: var(--crimson-soft); border: 1px solid rgba(239, 68, 68, 0.48); }
  .card-danger .card-title { color: #fca5a5; }
  .card-danger p, .card-danger li { color: #fee2e2; }

  .card-boost {
    background: linear-gradient(145deg, rgba(16, 185, 129, 0.15), rgba(15, 36, 30, 0.92));
    border: 1.5px solid rgba(52, 211, 153, 0.6);
  }
  .card-boost .card-title { color: #6ee7b7; }
  .card-boost p, .card-boost li { color: #d1fae5; }
  .card-boost.flash-ring { box-shadow: 0 0 0 2px #34d399, 0 0 18px rgba(52, 211, 153, 0.45); }

  .card-13p {
    background: linear-gradient(145deg, rgba(56, 189, 248, 0.12), rgba(18, 26, 38, 0.92));
    border: 1.5px solid rgba(56, 189, 248, 0.55);
  }
  .card-13p .card-title { color: #7dd3fc; }
  .card-13p p, .card-13p li { color: #e0f2fe; }

  /* Interactive Numbered Step BOM Rows (Click-to-Zoom + Bidirectional Hover) */
  .bom-list { display: flex; flex-direction: column; gap: 5px; }
  .bom-row {
    display: grid; grid-template-columns: 26px 1fr auto; gap: 8px; align-items: center;
    padding: 7px 9px; border-radius: 7px;
    background: #12151c; border: 1px solid var(--border);
    cursor: pointer; transition: all 0.14s ease; text-align: left; width: 100%;
    color: var(--text-main);
  }
  .bom-row:hover, .bom-row.hovered {
    background: rgba(56, 189, 248, 0.12);
    border-color: rgba(56, 189, 248, 0.72);
    transform: translateX(1px);
  }
  .bom-row.selected {
    background: rgba(245, 158, 11, 0.16);
    border-color: var(--amber);
    box-shadow: 0 0 0 1px rgba(245, 158, 11, 0.25);
  }
  .bom-row.dnp { opacity: 0.46; }
  .bom-num {
    width: 24px; height: 22px; border-radius: 5px;
    background: rgba(245, 158, 11, 0.2); border: 1px solid rgba(245, 158, 11, 0.6);
    color: #fcd34d; font-family: var(--font-mono); font-size: 11px; font-weight: 700;
    display: grid; place-items: center; flex-shrink: 0;
  }
  .bom-row.selected .bom-num, .bom-row.hovered .bom-num {
    background: var(--cyan); border-color: #bae6fd; color: #08121c;
  }
  .bom-row.dnp .bom-num { background: #1e232d; border-color: var(--border); color: var(--text-mute); }
  .bom-body { min-width: 0; display: flex; flex-direction: column; gap: 1px; }
  .bom-top { display: flex; align-items: baseline; gap: 6px; flex-wrap: wrap; }
  .bom-ref { font-family: var(--font-mono); font-size: 12px; font-weight: 700; color: var(--gold-bright); }
  .bom-val { font-family: var(--font-mono); font-size: 11px; color: #e2e8f0; }
  .bom-lcsc { font-family: var(--font-mono); font-size: 10px; color: var(--text-mute); }
  .bom-hint { font-size: 10.8px; color: var(--text-sub); white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
  .bom-hint.pol { color: #fca5a5; }
  .bom-zoom-tag {
    font-size: 10px; font-family: var(--font-mono); padding: 2px 6px; border-radius: 5px;
    background: #1a202c; border: 1px solid var(--border-strong); color: #7dd3fc; white-space: nowrap;
  }

  .ref-table {
    width: 100%; border-collapse: collapse; margin-top: 6px; font-size: 11px;
  }
  .ref-table th, .ref-table td {
    border: 1px solid var(--border); padding: 4px 6px; text-align: left; vertical-align: top;
  }
  .ref-table th { background: #12151c; color: var(--gold-bright); font-weight: 600; }
  .ref-table td { color: #d6dbe5; line-height: 1.4; font-family: var(--font-mono); font-size: 10.5px; }
  .ref-table tbody tr { cursor: pointer; }
  .ref-table tbody tr:hover { background: rgba(245, 158, 11, 0.1); }

  .micro-diagram { background: #10131a; border: 1px solid var(--border); border-radius: 7px; padding: 8px; margin-top: 7px; }
  .micro-diagram svg { width: 100%; height: auto; display: block; }

  .checklist { display: flex; flex-direction: column; gap: 5px; }
  .chk-row {
    display: flex; align-items: flex-start; gap: 8px;
    padding: 7px 9px; border-radius: 6px;
    background: #12151c; border: 1px solid var(--border); cursor: pointer;
  }
  .chk-row:hover { border-color: var(--border-strong); }
  .chk-row.boost-chk {
    background: rgba(16, 185, 129, 0.12);
    border: 1px solid rgba(52, 211, 153, 0.52);
  }
  .chk-row input { margin-top: 3px; accent-color: var(--emerald); cursor: pointer; flex-shrink: 0; }
  .chk-row.checked span { color: var(--text-mute); text-decoration: line-through; }
  .chk-row span { font-size: 12px; line-height: 1.45; }

  .detail-foot {
    padding: 10px 14px; border-top: 1px solid var(--border); background: #12151a;
    display: flex; gap: 8px; align-items: center;
  }
  .btn-nav {
    background: var(--bg-card); border: 1px solid var(--border-strong); color: var(--text-main);
    padding: 8px 11px; border-radius: 7px; font-size: 12px; cursor: pointer; white-space: nowrap;
  }
  .btn-nav:hover:not(:disabled) { border-color: var(--gold); }
  .btn-nav:disabled { opacity: 0.38; cursor: not-allowed; }
  .btn-complete {
    flex: 1; background: linear-gradient(180deg, #d97706, #b45309);
    border: 1px solid #f59e0b; color: #fffbeb; font-weight: 600;
    padding: 8px 12px; border-radius: 7px; font-size: 12.2px; cursor: pointer;
  }
  .btn-complete:hover { filter: brightness(1.08); }
  .btn-complete.is-done { background: linear-gradient(180deg, #15803d, #166534); border-color: #22c55e; }

  @keyframes pulseHalo {
    0%, 100% { opacity: 0.96; stroke-width: 0.44; }
    50% { opacity: 0.42; stroke-width: 0.82; }
  }
  .active-halo { animation: pulseHalo 1.65s ease-in-out infinite; }

  @keyframes reticlePulse {
    0%, 100% { opacity: 1.0; }
    50% { opacity: 0.55; }
  }
  .reticle-anim { animation: reticlePulse 1.1s ease-in-out infinite; }

  ::-webkit-scrollbar { width: 6px; height: 6px; }
  ::-webkit-scrollbar-track { background: transparent; }
  ::-webkit-scrollbar-thumb { background: #2e3440; border-radius: 3px; }
  ::-webkit-scrollbar-thumb:hover { background: #434c5e; }

  @media (max-width: 1180px) {
    .main { grid-template-columns: 236px minmax(0, 1fr) 360px; }
    .brand-sub { display: none; }
  }
  @media (max-width: 860px) {
    html, body { overflow: auto; }
    .app { height: auto; min-height: 100vh; }
    .main { grid-template-columns: 1fr; grid-template-rows: auto 58vh auto; }
    .rail { max-height: 260px; border-right: none; border-bottom: 1px solid var(--border); }
    .detail { border-left: none; border-top: 1px solid var(--border); }
  }
</style>
</head>
<body>
<div class="app">
  <!-- TOP BAR -->
  <header class="topbar">
    <div class="brand">
      <div class="brand-mark">D1</div>
      <div>
        <div class="brand-title">Sofle-Dongle v1 交互式焊接工作台</div>
        <div class="brand-sub">Mini Macintosh 2.0" IPS · 54×56mm 哑光黑沉金真实渲染 · 1:1 坐标映射 · zomosky</div>
      </div>
    </div>

    <div class="controls-group">
      <button class="pill-boost" onclick="jumpToVirtual('boost')" title="点击直达 Step 07 主控背面短接 ▲ BOOST 说明">⚡ 300mA快充(▲BOOST)</button>
      <div class="seg" role="group" aria-label="电池接线方案">
        <button id="btnBatConn" class="active" onclick="setBatMode('cn1')" title="使用 1.25mm 插头接 CN1">CN1 插座版</button>
        <button id="btnBatWire" onclick="setBatMode('wire')" title="704050/804050 裸线直焊 PAD_B+/B-">裸线直焊 B+/B-</button>
      </div>
      <button id="btnToggleExp" class="btn-ghost" onclick="toggleExp()" title="后壳默认封闭不焊 J_EXP；如需预留扩展口可打开">含扩展口 J_EXP: 关</button>
    </div>

    <div class="progress-wrap">
      <div class="prog-bar-outer"><div id="progBar" class="prog-bar-inner"></div></div>
      <span id="progText" class="prog-text">0 / 9 步</span>
      <button class="btn-ghost" onclick="resetProgress()" title="清空全部勾选与完成记录">重置进度</button>
    </div>
  </header>

  <!-- MAIN 3-COLUMN WORKBENCH -->
  <div class="main">
    <!-- LEFT RAIL: SEARCH + 9 STEPS -->
    <aside class="rail">
      <div class="rail-head">
        <h2>焊接顺序（由矮到高）</h2>
        <span id="railBoardTag">54×56mm · 哑光黑</span>
      </div>

      <!-- INSTANT SEARCH / QUICK-JUMP BAR -->
      <div class="search-wrap">
        <div class="search-input-row">
          <input id="searchInput" class="search-input" type="text" autocomplete="off"
                 placeholder="🔍 搜位号/阻值/BOOST (如 R_BL1, LED3)..." aria-label="搜索元器件或步骤" />
          <button id="searchClear" class="search-clear" type="button" onclick="clearSearch()" title="清除搜索">✕</button>
        </div>
        <div id="searchResults" class="search-results" role="listbox"></div>
      </div>

      <div id="stepList" class="step-list"></div>
    </aside>

    <!-- CENTER STAGE: REAL MATTE-BLACK ENIG PCB -->
    <section class="stage-wrap">
      <div class="stage-hud-top">
        <div class="hud-left-col">
          <div id="faceBanner" class="face-banner">
            <div class="face-banner-row">
              <span id="faceDot" class="face-dot"></span>
              <span id="faceLabel" class="face-label">背面 (Bottom -Z) · USB-C 在右侧</span>
            </div>
            <div id="faceCue" class="face-cue">主控芯片朝你 · 电源/复位在左 · 点击清单自动定位</div>
          </div>

          <!-- FLOATING COMPONENT INSPECTOR (stacked under banner, never overlaps) -->
          <div id="inspector" class="inspector">
            <div class="insp-head">
              <span id="inspRef" class="insp-ref">U2</span>
              <div style="display:flex;align-items:center;gap:4px;">
                <span id="inspModeBadge" class="insp-mode-badge">已锁定</span>
                <button class="insp-close" onclick="closeInspector()" title="关闭检查卡片">✕</button>
              </div>
            </div>
            <div id="inspGrid" class="insp-grid"></div>
            <div id="inspPol" class="insp-pol"></div>
            <div id="inspPads" class="insp-pads"></div>
          </div>
        </div>

        <div class="stage-tools">
          <button class="tool-btn focus-btn" onclick="focusCurrentStep()" title="自动缩放居中至本步全部待焊元件 (快捷键 Z)">🎯 聚焦本步</button>
          <button id="btnSpotlight" class="tool-btn active" onclick="toggleSpotlight()" title="聚光灯压暗非本步区域并显示编号引出线 (快捷键 L)">🔦 聚光模式</button>
          <button class="tool-btn" onclick="toggleFace()" title="翻面查看正面/背面 (快捷键 F)">翻面</button>
          <button class="tool-btn" onclick="rotateBy(90)" title="顺时针转 90° (快捷键 R)">↻ 90°</button>
          <button id="btnRealPcb" class="tool-btn active" onclick="toggleRealPcb()" title="切换真实哑光黑沉金PCB / 纯矢量图">真实黑金PCB</button>
          <button id="btnSoldered" class="tool-btn active" onclick="toggleSoldered()" title="显示已完成步骤的已焊实物元件 (快捷键 S)">已焊实物</button>
          <button id="btnXray" class="tool-btn" onclick="toggleXray()" title="透视对面真实铜层 (快捷键 X)">透视背面</button>
          <button class="tool-btn" onclick="resetView()" title="显示整板全貌 (双击画布也可复位)">整板全貌</button>
        </div>
      </div>

      <div id="canvasViewport" class="canvas-viewport">
        <svg id="pcbSvg" viewBox="-19 -14 92 84" xmlns="http://www.w3.org/2000/svg">
          <defs>
            <linearGradient id="pcbMatteGrad" x1="0%" y1="0%" x2="100%" y2="100%">
              <stop offset="0%" stop-color="#1d2128" />
              <stop offset="100%" stop-color="#0f1116" />
            </linearGradient>
            <radialGradient id="solderGrad" cx="38%" cy="35%" r="65%">
              <stop offset="0%" stop-color="#f8fafc" />
              <stop offset="45%" stop-color="#cbd5e1" />
              <stop offset="100%" stop-color="#64748b" />
            </radialGradient>
            <linearGradient id="mlccGrad" x1="0%" y1="0%" x2="100%" y2="100%">
              <stop offset="0%" stop-color="#d4a373" />
              <stop offset="55%" stop-color="#a87646" />
              <stop offset="100%" stop-color="#7c512a" />
            </linearGradient>
            <linearGradient id="metalGrad" x1="0%" y1="0%" x2="100%" y2="100%">
              <stop offset="0%" stop-color="#e2e8f0" />
              <stop offset="50%" stop-color="#94a3b8" />
              <stop offset="100%" stop-color="#cbd5e1" />
            </linearGradient>
            <linearGradient id="darkPlasticGrad" x1="0%" y1="0%" x2="0%" y2="100%">
              <stop offset="0%" stop-color="#2e3542" />
              <stop offset="100%" stop-color="#151921" />
            </linearGradient>
            <linearGradient id="mcuPcbGrad" x1="0%" y1="0%" x2="100%" y2="100%">
              <stop offset="0%" stop-color="#172742" />
              <stop offset="100%" stop-color="#0b1322" />
            </linearGradient>
            <linearGradient id="lcdPcbGrad" x1="0%" y1="0%" x2="100%" y2="100%">
              <stop offset="0%" stop-color="#1e3a8a" />
              <stop offset="100%" stop-color="#172554" />
            </linearGradient>
            <linearGradient id="kaptonGrad" x1="0%" y1="0%" x2="100%" y2="0%">
              <stop offset="0%" stop-color="rgba(217,119,6,0.52)" />
              <stop offset="50%" stop-color="rgba(245,158,11,0.62)" />
              <stop offset="100%" stop-color="rgba(180,83,9,0.52)" />
            </linearGradient>
            <filter id="compShadow" x="-25%" y="-25%" width="150%" height="150%">
              <feDropShadow dx="0.18" dy="0.25" stdDeviation="0.24" flood-color="#000000" flood-opacity="0.58" />
            </filter>
            <filter id="calloutShadow" x="-20%" y="-25%" width="140%" height="160%">
              <feDropShadow dx="0" dy="0.35" stdDeviation="0.45" flood-color="#000000" flood-opacity="0.72" />
            </filter>
          </defs>
          <g id="panZoomGroup">
            <g id="boardGroup"></g>
          </g>
        </svg>
      </div>

      <div class="stage-hud-bottom">
        <div id="batchPills" class="batch-pills"></div>
        <div class="legend-box">
          <span class="leg-item"><span class="leg-sw" style="background:#f59e0b;"></span>本步待焊</span>
          <span class="leg-item"><span class="leg-sw" style="background:#38bdf8;"></span>选中定位</span>
          <span class="leg-item"><span class="leg-sw" style="background:#cbd5e1;border:1px solid #22c55e;"></span>已焊实物</span>
          <span class="leg-item"><span class="leg-sw" style="background:#ef4444;"></span>Pin 1 / 极性红线</span>
        </div>
      </div>
    </section>

    <!-- RIGHT PANEL: STEP GUIDE, INTERACTIVE BOM & CHECKLIST -->
    <aside class="detail">
      <div id="detailScroll" class="detail-scroll"></div>
      <div class="detail-foot">
        <button id="btnPrev" class="btn-nav" onclick="prevStep()">← 上一步</button>
        <button id="btnToggleDone" class="btn-complete" onclick="toggleStepDoneAndAdvance()">完成本步并继续 →</button>
        <button id="btnNext" class="btn-nav" onclick="nextStep()">下一步 →</button>
      </div>
    </aside>
  </div>
</div>

<script>
const PCB = __PCB_JSON__;
const REAL_PCB_IMG = {
  'F.Cu': 'data:image/webp;base64,__TOP_WEBP_B64__',
  'B.Cu': 'data:image/webp;base64,__BOT_WEBP_B64__',
};

const STORAGE_KEY = 'sofle_dongle_v1_rev22_soldering_workbench_v2';

const state = {
  batMode: 'wire',    // default 'wire' for user's 704050 bare-lead battery; switchable to 'cn1'
  populateExp: false, // J_EXP + R_LED_EXP (DNP by default because rear shell is sealed)
  stepIdx: 0,
  batchIdx: 0,
  viewFace: 'B.Cu',   // 'B.Cu' (rear -Z) | 'F.Cu' (front +Z)
  rotDeg: 0,
  realPcb: true,
  spotlight: true,    // Spotlight dimming + numbered callouts ON by default!
  showSoldered: true,
  xray: false,
  panX: 0,
  panY: 0,
  zoom: 1.0,
  selectedRef: null,
  hoverRef: null,
  virtualFocus: null, // 'boost' | 'bplus' | null
  doneSteps: {},
  doneChecks: {},
};

const compByRef = Object.fromEntries(PCB.components.map(c => [c.ref, c]));

// Coordinate transform 100.0% pixel-registered to 54.0 x 56.0 mm matte-black ortho renders
// Top (F.Cu):   vx = x_mm,           vy = 56 - y_mm  (USB-C edge x=0 on LEFT)
// Bot (B.Cu):   vx = 54 - x_mm,      vy = 56 - y_mm  (USB-C edge x=0 on RIGHT, rear-viewer natural silkscreen)
function toViewXY(x, y, face) {
  const vx = face === 'B.Cu' ? (PCB.width_mm - x) : x;
  const vy = PCB.height_mm - y;
  return [vx, vy];
}

function rotatedViewXY(vx, vy) {
  const rad = (state.rotDeg * Math.PI) / 180;
  const dx = vx - 27, dy = vy - 28;
  return [
    27 + dx * Math.cos(rad) - dy * Math.sin(rad),
    28 + dx * Math.sin(rad) + dy * Math.cos(rad),
  ];
}

function loadSaved() {
  try {
    const raw = localStorage.getItem(STORAGE_KEY);
    if (!raw) return;
    const saved = JSON.parse(raw);
    if (saved.doneSteps) state.doneSteps = saved.doneSteps;
    if (saved.doneChecks) state.doneChecks = saved.doneChecks;
    if (saved.batMode === 'cn1' || saved.batMode === 'wire') state.batMode = saved.batMode;
    if (typeof saved.populateExp === 'boolean') state.populateExp = saved.populateExp;
    if (typeof saved.spotlight === 'boolean') state.spotlight = saved.spotlight;
  } catch (_) {}
}

function persist() {
  try {
    localStorage.setItem(STORAGE_KEY, JSON.stringify({
      doneSteps: state.doneSteps,
      doneChecks: state.doneChecks,
      batMode: state.batMode,
      populateExp: state.populateExp,
      spotlight: state.spotlight,
    }));
  } catch (_) {}
}

function isPopulated(comp) {
  const r = comp.ref;
  if (r === 'J_EXP' || r === 'R_LED_EXP') return state.populateExp;
  if (r === 'CN1') return state.batMode === 'cn1';
  if (r === 'PAD_BPLUS' || r === 'PAD_BMINUS') return state.batMode === 'wire';
  return true;
}

// ---------------------------------------------------------------------------
// 9-Step Soldering Sequence (Strictly Low-to-High & Blocking-Aware)
// ---------------------------------------------------------------------------
function getSteps() {
  const expOn = state.populateExp;
  const wireBat = state.batMode === 'wire';

  return [
    {
      id: 'prep',
      num: '00',
      title: '焊前核查：300mA ▲ BOOST 快充、13P 主控 B-/B+ 与 RAW 通断',
      shortTitle: '焊前核查 · 300mA/13P',
      face: 'B.Cu',
      heightTag: '0.0 mm',
      temp: '暂不开烙铁',
      faceTag: '背面检查',
      warnTag: '必看红线',
      boostTag: '300mA',
      fullBoardDefault: true,
      refs: ['U1', 'JP_BAT_RAW', 'PAD_MCU_BPLUS', 'SW_PWR', 'Q_RGB'],
      whyOrder: '开工前花 2 分钟确认 4 个关键点：开启 300 mA 充电的 ▲ BOOST 时机（必须在焊 U1 排针前！）、13 孔捷兴泰 ProMicro 的 B-/B+ 留空对齐、实测主控 RAW↔B+ 通断，以及 9 颗 SK6812MINI-E 低温控温。',
      boostCard: '<strong>⚡ 已启用 300 mA 快充配置：</strong>你实配的 <code>704050</code> 1800 mAh 电池（<code>&gt; 500 mAh</code>）+ <strong>原装 ALPS <code>SSSS811101</code>（<code>C109335</code>，额定 <code>300 mA</code>）</strong> 开关完全承受 <code>300 mA</code> 充电电流（充满缩至约 <strong>6.5–7.5 小时</strong>）。请在 <strong>Step 07 焊 U1 排针之前</strong>，趁主控背面朝上先短接 <code>RST / VCC</code> 旁的 <code>▲ BOOST</code> 双焊盘！（仅当改用 <code>&lt; 500 mAh</code> 小电芯或非原装 <code>50 mA</code> 开关时维持默认 <code>100 mA</code>。）',
      technique: [
        '<strong>① 捷兴泰 13P/侧 ProMicro 多出的 <code>B- / B+</code> 是干什么的？</strong>：实购 <code>捷兴泰电子 · Promicro NRF52840</code>（<code>33.00 × 17.78 mm</code>）每侧 13 孔，最靠 USB-C 的第 1 对孔 <code>B-/B+</code> 是 3.7V 锂电池专用充放电正负极（板上 <code>B+</code> 与 <code>RAW</code> 均为 <code>BATTERY+</code>，<code>B-</code> 为 <code>GND</code>）。采用载板 <code>SW_PWR</code> 开关方案时，电池走 <code>CN1/PAD_BPLUS → SW_PWR → JP_BAT_RAW → RAW (Pin 24)</code>，所以 <strong>第 1 对孔 <code>B-/B+</code> 不要插排针，直接留空悬空即可</strong>！',
        '<strong>② 先测主控 <code>RAW ↔ B+</code> 再决定是否短接 <code>JP_BAT_RAW</code>（锂电安全红线！）</strong>：用万用表蜂鸣档测未焊主控的 <code>Pin 24 (RAW)</code> 与第 1 孔 <code>B+</code>——<strong>若 0 Ω 导通</strong>（标准 nice!nano v2 与捷兴泰 ProMicro 均为导通），在 Step 03 用锡桥短接 <code>JP_BAT_RAW</code> 实现零飞线；<strong>若不通（部分非标克隆板 RAW=5V VBUS）</strong>，<strong>严禁短接 <code>JP_BAT_RAW</code></strong>，保持断开并从 <code>PAD_MCU_BPLUS</code> 飞细线到主控第 1 孔 <code>B+</code>！',
        '<strong>③ <code>300 mA</code> 快充提前短接 <code>▲ BOOST</code> + ZMK 限流</strong>：Step 07 焊 <code>U1</code> 排针前先短接主控背面 <code>▲ BOOST</code> 开启 <code>300 mA</code> 充电，ZMK 固件保持 <code>BRT_MAX=40%</code>，满流充电时避免高频带载拨动 <code>SW_PWR</code>。',
        '<strong>④ 电池方案已同步</strong>：顶部当前选择 <strong>' + (wireBat ? '裸线直焊 PAD_B+/B-（适配 704050 裸线电池，受 SW_PWR 总开关控制）' : 'CN1 插座版（官方 C272975 含固定耳，适配 1.25mm 2P 带端子电池）') + '</strong>，全步骤高亮与清单已联动。',
      ],
      danger: '⚠️ 未用万用表确认手头主控 <code>RAW ↔ B+</code> 为 0 Ω 前，严禁短接 <code>JP_BAT_RAW</code>！全部器件焊完并完成 Step 08 冷态短路排查前，严禁插电池或插 USB！',
      diagram: 'prep_check',
      checks: [
        '已核对手头为 13P/侧 捷兴泰 ProMicro nRF52840，明确第 1 对孔 B-/B+ 留空不焊排针（仅切 2×12P 焊第 2～13 孔）',
        '已用万用表实测手头主控 RAW ↔ B+ 通断（0 Ω 导通→短接 JP_BAT_RAW；不通→保持断开并改接 PAD_MCU_BPLUS）',
        '已确认配置为 704050 (1800 mAh) + 原装 ALPS C109335 (300 mA) 开关，将在 Step 07 焊排针前短接主控背面 ▲ BOOST 开启 300 mA 快充',
        '已核对 Rev 2.2.1 BOM：U2(W25Q128)、9× SK6812MINI-E (C5149201)、Q_RGB (AO3401A C15127)、RSW1 (C136662)、SW1 (凯华 Choc V1 C5333465) 齐备',
      ],
      batches: [
        { label: '整板背面总览', face: 'B.Cu', filter: null, fullBoard: true },
        { label: '🔍 放大 U1 & PAD_MCU_BPLUS', face: 'B.Cu', filter: ['U1', 'PAD_MCU_BPLUS'] },
        { label: '🔍 放大 JP_BAT_RAW & SW_PWR', face: 'B.Cu', filter: ['JP_BAT_RAW', 'SW_PWR'] },
      ],
    },
    {
      id: 'passives',
      num: '01',
      title: '背面最矮贴片：0603/0805 阻容 + Q_RGB 断电管（' + (expOn ? '13' : '12') + ' 颗）',
      shortTitle: '阻容 & AO3401A 开关',
      face: 'B.Cu',
      heightTag: '0.55–1.25 mm',
      temp: '320–330°C',
      faceTag: '背面 B.Cu',
      refs: ['Q_RGB', 'R_RGB_PU', 'R_RGB_DIN', 'C5', 'C4', 'C3', 'R_FL_CS', 'R_BL1', 'R_BL2', 'C6', 'C2', 'C1', 'R_LED_EXP'],
      whyOrder: '背面阻容仅 11 颗阻容 + 1 颗 SOT-23 断电管 Q_RGB（AO3401A），高度仅 0.55–1.25 mm。点击下方任意编号行，画布会自动放大锁定那一颗阻容并标出精确焊盘与丝印！',
      technique: [
        '<strong>① <code>Q_RGB</code> (<code>AO3401A</code> · 官方 <code>C15127</code> SOT-23)</strong>：三脚封装天然防呆（单脚侧 = <code>Pin 3 Drain → VCC_RGB</code>，双脚侧 = <code>Pin 1 Gate</code> 与 <code>Pin 2 Source → VCC</code>），先固定单脚对齐再补焊双脚。',
        '<strong>② 上排灯环断电组（4 颗）</strong>：<code>R_RGB_PU (100kΩ/104)</code> 紧贴 Q_RGB 左侧（背面视角）防误亮；<code>R_RGB_DIN (330Ω/331)</code> 在右侧做数据阻尼；<code>C5 (100nF)</code> 在最右做上额去耦。',
        '<strong>③ 左侧 Flash & 背光组（5 颗）</strong>：<code>C4 (100nF)</code> 与 <code>R_FL_CS (10kΩ/103)</code> 一上一下夹住 U2；<code>C3 (100nF)</code> 在左边缘；<code>R_BL1 (100Ω/101)</code> 与 <code>R_BL2 (100kΩ/104)</code> 并排在下。',
        '<strong>④ 唯一 0805 大个头电容</strong>：<code>C1 (10µF)</code> 紧贴 <code>C2 (100nF)</code> 正下方，体格大一号极易辨认；' + (expOn ? '已启用扩展口，顺手焊 <code>R_LED_EXP (330Ω)</code>。' : '默认封闭后壳，<code>R_LED_EXP</code> 留空不焊 (DNP)。'),
      ],
      valueTable: [
        { val: 'AO3401A (SOT-23)', code: 'A19T · C15127', refs: 'Q_RGB (灯环硬件断电管)', batch: 1 },
        { val: '100kΩ (0603)', code: '104 · C25803', refs: 'R_RGB_PU, R_BL2', batch: 1 },
        { val: '330Ω (0603)', code: '331 · C23138', refs: 'R_RGB_DIN (必焊), R_LED_EXP (DNP)', batch: 1 },
        { val: '10kΩ (0603)', code: '103 · C25804', refs: 'R_FL_CS (Flash /CS)', batch: 2 },
        { val: '100Ω (0603)', code: '101 · C22775', refs: 'R_BL1 (背光阻尼)', batch: 2 },
        { val: '10µF (0805)', code: '无丝印 · C15850', refs: 'C1 (主控主滤波)', batch: 3 },
        { val: '100nF (0603)', code: '无丝印 · C14663', refs: 'C2, C3, C4, C5, C6 (5 颗去耦)', batch: 3 },
      ],
      danger: '<code>Q_RGB</code> 或 <code>R_RGB_DIN (330Ω)</code> 漏焊会导致整条 9 颗灯环不亮；<code>R_FL_CS (10kΩ)</code> 漏焊会导致 Flash 干扰屏幕；<code>R_BL1 (100Ω)</code> 漏焊会导致背光不亮！',
      checks: [
        '已焊 Q_RGB (AO3401A SOT-23) 且三脚无连锡',
        '已焊灯环与 Flash/背光电阻：R_RGB_PU (100kΩ)、R_RGB_DIN (330Ω)、R_FL_CS (10kΩ)、R_BL1 (100Ω)、R_BL2 (100kΩ)',
        '已焊全部 6 颗去耦电容：C1 (0805 10µF) 与 C2 / C3 / C4 / C5 / C6 (0603 100nF)',
      ],
      batches: [
        { label: '全部背面阻容 & Q_RGB', face: 'B.Cu', filter: null },
        { label: '① 上排灯环区 (Q_RGB/PU/DIN/C5)', face: 'B.Cu', filter: ['Q_RGB', 'R_RGB_PU', 'R_RGB_DIN', 'C5'] },
        { label: '② 左侧 Flash & 背光 (C4/C3/FL/BL)', face: 'B.Cu', filter: ['C4', 'C3', 'R_FL_CS', 'R_BL1', 'R_BL2'] },
        { label: '③ 下排主控滤波 (C6/C2/C1)', face: 'B.Cu', filter: ['C6', 'C2', 'C1', 'R_LED_EXP'] },
      ],
    },
    {
      id: 'flash_ic',
      num: '02',
      title: '背面外置 16MB SPI Flash (U2 W25Q128JVSIQ)',
      shortTitle: 'U2 16MB Flash',
      face: 'B.Cu',
      heightTag: '1.85 mm',
      temp: '320–330°C',
      faceTag: '背面 B.Cu',
      warnTag: '看清 Pin 1',
      refs: ['U2'],
      whyOrder: 'U2 (官方 C97521 SOIC-8 208mil) 位于主板中左空旷区，高度 1.85 mm。趁 CN1 电池座与 U1 主控尚未安装时焊接，拖焊空间极佳。',
      technique: [
        '<strong>认准 Pin 1 圆点朝向（官方封装实测！）</strong>：在背面 (B.Cu) 视图下，<code>U2</code> 的 <strong>Pin 1 (/CS，红色高亮焊盘 + 箭头)</strong> 位于芯片的<strong>右下角</strong>（靠近 <code>R_FL_CS</code> 与 <code>U1</code> 一侧）；Pin 4 (GND) 在右上角，Pin 5 (MOSI) 在左上角，Pin 8 (VCC) 在左下角。',
        '<strong>对角定位 + 拖焊法</strong>：先给 Pin 1 焊盘上薄锡 → 镊子摆正 8 只引脚全部居中对齐 → 固定 Pin 1 与对角 Pin 5 → 涂少许助焊膏，刀头/马蹄头顺排轻轻拖焊其余 6 脚。',
        '<strong>检查连锡</strong>：Pin 3/7/8 在电路中均接 VCC，但 <code>Pin 6 (SCL)</code> 绝不可与 <code>Pin 7 (VCC)</code> 连锡，<code>Pin 4 (GND)</code> 绝不可与 <code>Pin 3 (VCC)</code> 连锡！',
      ],
      danger: '<strong>Pin 1 绝对不可转反 180°！</strong>芯片丝印凹坑圆点必须严格对准背面视图的<strong>右下角（<code>FLASH_CS</code>）</strong>，否则上电瞬间 VCC 与 GND 反接必烧芯片。',
      diagram: 'u2_soic8',
      checks: [
        '已确认 W25Q128JVSIQ 芯片凹坑圆点对准背面视图【右下角 Pin 1 (FLASH_CS)】',
        '8 只引脚均已吃锡饱满、无虚焊，Pin 5(SDA) / Pin 6(SCL) 与邻脚无连锡',
      ],
      batches: [
        { label: '🔍 聚焦 U2 (SOIC-8)', face: 'B.Cu', filter: ['U2'] },
        { label: '整板背面全貌', face: 'B.Cu', filter: null, fullBoard: true },
      ],
    },
    {
      id: 'rear_mech',
      num: '03',
      title: '背面开关、侧按复位键与电池接口',
      shortTitle: '开关/侧按复位/电池座',
      face: 'B.Cu',
      heightTag: '1.4–1.85 mm',
      temp: '330–340°C',
      faceTag: '背面 B.Cu',
      refs: ['SW_PWR', 'RSW1', 'CN1', 'JP_BAT_RAW', 'PAD_BPLUS', 'PAD_BMINUS', 'PAD_MCU_BPLUS'],
      whyOrder: '这组背面机械器件均采用嘉立创官方封装（含全部定位孔与接地固定耳），高度 1.4–1.85 mm，一次焊完后背面除 Choc 轴座与 U1 主控外全部落定。',
      technique: [
        '<strong>① <code>SW_PWR</code> (原装 ALPS SSSS811101 · C109335 · 300 mA)</strong>：双定位柱对准左侧板边 0.9mm 定位孔压平，<strong>先焊 4 个金属外壳 GND 固定耳</strong>，再精焊内侧 3 个非对称信号焊盘。实板方向：拨柄<strong>向上拨 = ON</strong>（导通 Pin 1–2），<strong>向下拨 = OFF</strong>。',
        '<strong>② <code>RSW1</code> (侧按轻触开关 K2-1114SA-A4SW-06 · C136662)</strong>：双定位柱入孔、黑色按键帽朝左侧板边（背面视角）伸出，与外壳复位销保留 0.35mm 精准防误触间隙。',
        wireBat
          ? '<strong>③ 裸线锂电池方案（已选）</strong>：<code>CN1</code> 留空不焊！<code>PAD_BPLUS</code> 接在 <code>SW_PWR</code> 之前的 <code>B_RAW_POS</code>（受总开关控制），留到 Step 08 冷态验收无短路后再焊 704050 红线到 <code>PAD_BPLUS</code>、黑线到 <code>PAD_BMINUS</code>。'
          : '<strong>③ <code>CN1</code> (A1254WR-S-2P 1.25mm 电池座 · C272975)</strong>：开口朝<strong>上方 (+Y)</strong> 贴装，先焊两侧大面积 <code>MP1/MP2</code> 接地固定耳防插拔掉盘，再精焊下方 2 脚。背面视图中<strong>右脚 = Pin 1 (<code>B+</code> 红线)</strong>、<strong>左脚 = Pin 2 (<code>GND</code> 黑线)</strong>！',
        '<strong>④ 核验后处理 <code>JP_BAT_RAW</code> / <code>PAD_MCU_BPLUS</code></strong>：已测主控 <code>RAW ↔ B+</code> 为 <code>0 Ω</code> 导通时，用饱满锡球短接 <code>JP_BAT_RAW</code>（零飞线）；若非标克隆板 <code>RAW=5V</code> 与 <code>B+</code> 隔离，则<strong>保持 <code>JP_BAT_RAW</code> 断开</strong>，装好 <code>U1</code> 后从 <code>PAD_MCU_BPLUS</code> 飞线至主控第 1 孔 <code>B+</code>！',
      ],
      danger: '焊接 <code>SW_PWR</code> 时切勿让助焊剂流进开关滑槽！插接 <code>CN1</code> 电池端子或焊裸线前务必核对红正黑负极性（反接瞬间烧主控！）。',
      checks: [
        '已焊原装 ALPS SW_PWR (C109335 300mA)，双定位柱入孔、4 个接地固定耳焊牢，向上 ON / 向下 OFF 清脆',
        '已焊 RSW1 (官方 C136662 侧按开关)，4 脚焊牢、按键帽朝板边回弹清脆',
        wireBat
          ? '已确认 CN1 留空不焊，PAD_B+ / PAD_B- 留待冷态验收后焊 704050 裸线电池（受 SW_PWR 控制）'
          : '已焊 CN1 (官方 C272975)，MP1/MP2 固定耳焊牢、开口朝上，已核对右脚 B+ / 左脚 B-',
        '已按实测结果处理 JP_BAT_RAW（RAW==B+ 时锡桥短接；RAW≠B+ 时保持断开并预留 PAD_MCU_BPLUS 飞线）',
      ],
      batches: [
        { label: '本步全部器件', face: 'B.Cu', filter: null },
        { label: '① 开关与跳线 (SW_PWR/JP_BAT/B+/B-)', face: 'B.Cu', filter: ['SW_PWR', 'JP_BAT_RAW', 'PAD_BPLUS', 'PAD_BMINUS', 'PAD_MCU_BPLUS'] },
        { label: '② 顶部复位与电池座 (RSW1/CN1)', face: 'B.Cu', filter: ['RSW1', 'CN1'] },
      ],
    },
    {
      id: 'choc_hotswap',
      num: '04',
      title: '背面凯华 Choc V1 矮轴热插拔座' + (expOn ? ' & 扩展口 J_EXP' : ''),
      shortTitle: 'SW1 Choc 热插拔座',
      face: 'B.Cu',
      heightTag: '1.85 mm',
      temp: '340°C',
      faceTag: '背面 B.Cu',
      refs: ['SW1', 'J_EXP'],
      whyOrder: 'SW1 热插拔轴座吃锡多，必须在翻至正面之前焊完；此刻背面平整贴桌，按压定位柱极其稳固。',
      technique: [
        '<strong>① 官方封装零镜像误差 (C5333465)</strong>：使用凯华 Choc V1 矮轴热插拔座（非 MX 座！），两个塑胶定位柱直接卡入 3.0mm 大孔与正面 PG1350 轴孔精准咬合。',
        '<strong>② 压平后大锡量焊双翼</strong>：手指压紧塑胶本体贴板 → 340°C 刀头同时加热焊盘与金属翼，给足焊锡形成饱满圆弧（承受插拔应力，宁满勿虚）。',
        expOn
          ? '<strong>③ 焊接 <code>J_EXP</code> (官方 C9900022998 2×4P 2.54mm 贴片排针)</strong>：对准 8 个焊盘先定对角两脚再逐一焊牢。'
          : '<strong>③ <code>J_EXP</code> 留空不焊 (DNP)</strong>：后壳已整面封闭，跳过 <code>J_EXP</code> 的 8 个焊盘即可。',
      ],
      danger: '插拔 Choc V1 轴体时，手指必须从<strong>背面托住热插拔轴座本体</strong>，切勿悬空硬按把铜皮焊盘顶脱！',
      checks: [
        '已确认使用凯华 Choc V1 矮轴热插拔座 (C5333465)，两定位柱完全入孔贴平',
        'SW1 两侧金属焊翼吃锡饱满牢固，无虚焊',
        expOn ? '已焊 J_EXP 2×4P 贴片扩展排针' : '已确认 J_EXP 留空不焊 (DNP)',
      ],
      batches: [
        { label: '🔍 聚焦 SW1 轴座', face: 'B.Cu', filter: ['SW1'] },
        { label: '整板背面全貌', face: 'B.Cu', filter: null, fullBoard: true },
      ],
    },
    {
      id: 'rgb_led',
      num: '05',
      title: '9 颗 Sofle 同款 SK6812MINI-E 360° 彩虹环（先背面 4 颗 → 再正面 5 颗）',
      shortTitle: '9× SK6812MINI-E 彩虹环',
      face: 'B.Cu',
      heightTag: '0.65 mm',
      temp: '270–290°C',
      faceTag: '双面反贴',
      warnTag: '极性 & 低温!',
      refs: ['LED3', 'LED4', 'LED5', 'LED6', 'LED1', 'LED2', 'LED7', 'LED8', 'LED9'],
      whyOrder: '使用与 Sofle 主键盘完全同款的 SK6812MINI-E (C5149201) 反贴寻址灯珠！趁板面还平整、SW2/3/4 微动与 U1 主控尚未安装，先焊背面下巴 4 颗（向前透光），再翻面焊正面上额/侧翼 5 颗（向后透射半透磨砂壳）！',
      technique: [
        '<strong>① 认准唯一红线极性：斜角缺口脚 = Pin 1 (GND，红色高亮圈 + 箭头)！</strong>：官方 <code>C5149201</code> 封装实测 <code>1=GND (斜角脚) · 2=DIN · 3=VDD · 4=DOUT</code>。下巴 4 颗存在不同旋转角度（<code>LED3/4: 270°</code>、<code>LED5: 180°</code>、<code>LED6: 90°</code>），<strong>务必逐颗核对画布上的红色 Pin 1 (GND) 圆圈与灯珠金属脚 45° 斜角缺口完全重合！</strong>',
        '<strong>② 先在背面 (B.Cu) 焊下巴 4 颗 (<code>LED3 / LED4 / LED5 / LED6</code>)</strong>：发光透镜朝下沉入 PCB 槽孔，面向麦金塔正面缝隙（正面凸起 0.00 mm，零干涉）。',
        '<strong>③ 翻至正面 (F.Cu) 焊上额 & 侧翼 5 颗 (<code>LED1 / LED2 / LED7 / LED8 / LED9</code>)</strong>：5 颗均为 0° 统一朝向，红色 <code>Pin 1 (GND)</code> 全部在<strong>左下角</strong>，发光透镜沉入槽孔向后照亮整片半透 CRT 穹顶与左右侧翼！',
        '<strong>④ 防烫铁律（≤ 290°C）</strong>：烙铁降至 <strong>270–290°C</strong>（强烈推荐含铅细锡丝 63/37），每脚接触 <strong>&lt; 2 秒</strong>，焊完一脚立刻停顿散热再焊对角！',
      ],
      danger: '⚠️ SK6812MINI-E 塑料本体不耐 330°C 以上高温！且因 <code>LED3..LED6</code> 顺时针绕板各自旋转了方向，<strong>绝不可凭感觉统一方向贴装，必须逐颗对照画布红色 Pin 1 (GND) 圆圈对准灯珠斜角缺口脚！</strong>',
      diagram: 'rgb_sk6812',
      checks: [
        '烙铁已降温至 270–290°C，每脚点焊严格 < 2 秒',
        '【背面 B.Cu】已逐颗核对红色 Pin 1 (GND 斜角脚) 焊完下巴 4 颗：LED3(右软驱)、LED4(K3/软驱)、LED5(底左)、LED6(彩虹徽标)',
        '【正面 F.Cu】已核对 Pin 1 (左下角) 焊完上额/侧翼 5 颗：LED1(顶右)、LED2(中右)、LED7(中左)、LED8(顶左)、LED9(顶中)',
        '肉眼检查 9 颗灯珠全部平整沉入槽孔，36 只鸥翼脚吃锡饱满、无连锡',
      ],
      batches: [
        { label: '① 背面 B.Cu 下巴 4 颗 (LED3–6)', face: 'B.Cu', filter: ['LED3', 'LED4', 'LED5', 'LED6'] },
        { label: '② 翻面 F.Cu 上额/侧翼 5 颗 (LED1/2/7/8/9)', face: 'F.Cu', filter: ['LED1', 'LED2', 'LED7', 'LED8', 'LED9'] },
        { label: '🔍 聚焦顶额 3 颗 (LED8/9/1)', face: 'F.Cu', filter: ['LED8', 'LED9', 'LED1'] },
      ],
    },
    {
      id: 'front_tact',
      num: '06',
      title: '正面下巴 3 颗微动按键 (SW2 / SW3 / SW4)',
      shortTitle: '正面 SW2/3/4 微动',
      face: 'F.Cu',
      heightTag: '2.0 mm',
      temp: '330°C',
      faceTag: '正面 F.Cu',
      refs: ['SW2', 'SW3', 'SW4'],
      whyOrder: '第 05 步后半段正好已在正面 (F.Cu) 焊完 5 颗上额/侧翼灯珠，此时顺手焊完正面下巴 3 颗 2.0mm 微动按键，不用多余翻板！',
      technique: [
        '<strong>无极性、严控居中与贴平</strong>：<code>SW2 (K2)</code>、<code>SW3 (K3)</code>、<code>SW4 (K4)</code> 均为官方 <code>C26638</code> 3×4×2 mm 2 脚贴片微动。先在一端薄上锡，用镊子按平使微动底面零翘起、精准居中于白框内，再补焊另一端。',
        '<strong>避开相邻灯槽</strong>：微动外围分布着 <code>LED4/5/6</code> 的穿板槽孔，焊微动时烙铁头轻触焊盘即可，避免锡渣掉入灯珠透镜窗口。',
        '<strong>手感检查</strong>：焊完后用指尖逐颗轻按，确认 3 颗微动均有清脆“咔哒”声。',
      ],
      danger: '3 颗微动对应前壳下巴的 3 枚 3D 打印一体悬臂键帽，若微动焊歪超过 0.5 mm 或翘起，装壳后会导致键帽卡涩或常触发！',
      checks: [
        'SW2 / SW3 / SW4 全部贴平居中于丝印框内，无锡珠掉入周边 LED 槽窗',
        '3 颗微动按压手感清脆一致、无翘脚无虚焊',
      ],
      batches: [
        { label: '🔍 聚焦下巴微动区 (SW2/3/4)', face: 'F.Cu', filter: ['SW2', 'SW3', 'SW4'] },
        { label: '整板正面全貌', face: 'F.Cu', filter: null, fullBoard: true },
      ],
    },
    {
      id: 'promicro',
      num: '07',
      title: '先短接背面 ▲ BOOST (300mA) → 13P 主控 U1 对齐焊接 & 正面剪脚',
      shortTitle: 'U1 主控 · 13P & BOOST',
      face: 'B.Cu',
      heightTag: '7.34 mm',
      temp: '340–350°C',
      faceTag: '背面装/正面剪',
      warnTag: 'BOOST & 13P',
      boostTag: '300mA',
      refs: ['U1'],
      whyOrder: '本步最关键两个防呆：① 开启 300 mA 充电的 ▲ BOOST 双焊盘在主控背面，一旦焊上载板就会贴着载板彻底被挡住，必须在焊排针前短接！② 你的捷兴泰 ProMicro 为每侧 13 孔，第 1 对孔 B-/B+ 必须留空悬空，绝不可多插排针！',
      boostCard: '<strong>⚡ 【焊排针前必做！】开启 300 mA 快充（短接主控背面 <code>▲ BOOST</code>）：</strong>趁 <code>ProMicro nRF52840</code> 尚未焊上载板，翻转主控使其背面朝上，找到 <code>RST / VCC</code> 旁印有三角形标记的 <strong><code>▲ BOOST</code> 双焊盘</strong>，用饱满锡桥短接！<br/>✓ <strong>适配条件已满足</strong>：<code>704050</code> 1800 mAh（<code>&gt; 500 mAh</code>）+ 原装 <strong>ALPS <code>SSSS811101</code>（<code>C109335</code>，<code>300 mA</code>）</strong> 开关完全承受，充满时间从 ~19h 缩短至 <strong>6.5–7.5h</strong>。<br/><span style="color:#a7f3d0;font-size:11px;">※ 仅当改用 &lt;500 mAh 小电芯或非原装 50 mA 开关时才保持断开维持 100 mA。一旦焊死排针，背面面向载板烙铁将无法伸入！</span>',
      card13p: '<strong>📌 捷兴泰 13P/侧 ProMicro 对齐指南 &amp; <code>B+ / B-</code> 是干什么的？</strong><br/>• <strong>实购型号</strong>：<code>捷兴泰电子 · Promicro NRF52840</code>（<code>33.00 × 17.78 mm</code>，每侧 <strong>13 孔</strong>而非 12 孔，因厂家把 <code>B-</code> 和 <code>B+</code> 移到了最靠 USB-C 的第 1 对外排孔）。<br/>• <strong><code>B+ / B-</code> 是干什么的？</strong>：3.7V 锂电池充放电专用正负极接口（板上 <code>B+</code> 与 <code>RAW</code> 内部相通均为 <code>BATTERY+</code>，<code>B-</code> 为 <code>GND</code>）。采用本载板 <code>SW_PWR</code> 电源总开关方案时，锂电池走 <code>CN1/PAD_BPLUS → SW_PWR → JP_BAT_RAW → RAW (Pin 24)</code>，因此 <strong>第 1 对孔 <code>B-/B+</code> 不要插排针，直接留空悬空即可</strong>！（仅当遇到非标克隆板 <code>RAW ≠ B+</code> 时才从 <code>PAD_MCU_BPLUS</code> 飞线到这个 <code>B+</code> 孔。）<br/>• <strong>零出错摆放口诀</strong>：<strong>载板背面朝你（USB-C 边在右侧）→ 主控芯片面朝你、Type-C 朝右、粉色天线朝左 → 只切 <code>2×12P</code> 排针焊在第 2～13 孔（<code>006 ↔ Pin 1</code>、<code>RAW ↔ Pin 24</code>）！</strong>',
      technique: [
        '<strong>① 【焊排针前必做】短接主控背面 <code>RST / VCC</code> 旁的 <code>▲ BOOST</code> 双焊盘</strong>：趁主控独立在桌面、背面朝上时一秒锡桥短接开启 <code>300 mA</code> 快充，再进入下一步！',
        '<strong>② 仅切 <code>2×12P</code> 排针，第 1 对孔 <code>B-/B+</code> 留空悬空</strong>：对照画布右侧红色虚线悬空框，将 <code>2×12P</code> 排针从载板背面插入 <code>U1</code> 全部 24 孔，放上捷兴泰 13P 主控，让 <strong><code>006 ↔ Pin 1</code>、<code>RAW ↔ Pin 24</code></strong> 精准对齐，最靠 USB-C 的第 1 对孔 <code>B- / B+</code> 悬空在板边不插针！',
        '<strong>③ 保持平行满焊</strong>：确认芯片面朝你、Type-C 朝右齐平板边、粉色天线朝左，先点焊对角 2 针（Pin 1 与 Pin 13）找平，再将其余 22 针正反两面焊牢。',
        '<strong>④ 翻至正面齐根剪脚 ≤ 0.7 mm + 贴 Kapton 胶带（强制！）</strong>：点击下方「切至正面 F.Cu 剪脚 &amp; 贴绝缘」，将正面穿出的 24 根排针脚紧贴焊点<strong>全剪至 ≤ 0.7 mm</strong>，并在两排焊点及彩屏背面贴满 <strong>Kapton 高温绝缘胶带</strong>！',
      ],
      danger: '<strong>三重红线：</strong>① <code>▲ BOOST</code> 必须在焊 <code>U1</code> 排针之前短接，焊上载板后背面将被挡死！② 第 1 对孔 <code>B-/B+</code> 悬空不插排针，务必核对 <code>006↔Pin 1</code> 与 <code>RAW↔Pin 24</code>！③ 正面 24 根排针脚必须剪至 ≤ 0.7 mm 并贴 Kapton 绝缘胶带防彩屏短路！',
      diagram: 'promicro_13p_boost',
      checks: [
        { text: '【焊排针前必做！】已翻转主控背面，用锡桥短接 RST / VCC 旁的 ▲ BOOST 双焊盘开启 300 mA 快充（704050 + 原装 ALPS 300 mA 开关）', boost: true },
        '已核对捷兴泰 13P 主控方向：载板背面朝你(USB-C边在右) → 芯片面朝你、Type-C朝右、粉色天线朝左；仅切 2×12P 排针焊第 2～13 孔（006↔Pin 1、RAW↔Pin 24），第 1 对孔 B-/B+ 留空悬空',
        'U1 全部 24 根排针正反两面焊牢无连锡（重点复查 VCC / RST / GND / RAW）',
        '已翻至正面将全部 24 根穿板针脚齐根剪至 ≤ 0.7 mm，并在 U1 正面焊点区贴好 Kapton 高温绝缘胶带',
      ],
      batches: [
        { label: '⚡ 背面 B.Cu：13P 对齐 (B-/B+ 留空) & ▲ BOOST', face: 'B.Cu', filter: ['U1'], show13pGhost: true },
        { label: '🔄 切至正面 F.Cu 剪脚 ≤0.7mm & 贴绝缘', face: 'F.Cu', filter: ['U1'], showKaptonGuide: true },
      ],
    },
    {
      id: 'lcd_final',
      num: '08',
      title: '2.0" ST7789V 彩屏直焊 & 万用表冷态必检',
      shortTitle: '2.0" 彩屏 & 冷态验收',
      face: 'F.Cu',
      heightTag: '4.9 mm',
      temp: '340°C',
      faceTag: '正面 F.Cu',
      refs: ['J_LCD', 'SW1'],
      whyOrder: '2.0 寸彩屏面积达 62.0 × 37.1 mm，焊上后会覆盖正面大半区域，永远作为最后一步硬件焊接！焊完后立即冷态测短路，再接电池与刷固件。',
      technique: [
        '<strong>① 原装 2.54mm 8P 排针保留塑料座直焊（零魔改！）</strong>：将随屏附带的 1×8P 2.54mm 排针<strong>保留黑色塑料隔柱原样</strong>穿过正面右侧 <code>J_LCD</code> 8 孔，外型已通过 80/80 项 3D 零干涉验证。',
        '<strong>② 逐脚核对 8P 线序（从上到下）</strong>：<code>1:GND · 2:VCC · 3:SCL · 4:SDA · 5:RES · 6:DC · 7:CS · 8:BLK</code>——与 <code>GMT020-02-8P</code> 丝印 100% 一致！',
        '<strong>③ 调平再满焊</strong>：先仅焊 <code>Pin 1 (GND)</code> 1 脚 → 目测彩屏四边与载板平行无歪斜 → 再焊完其余 7 脚，并修剪背面 <code>J_LCD</code> 过长针脚。',
        '<strong>④ 插入凯华 Choc V1 矮轴</strong>：左手从背面稳稳托住 <code>SW1</code> 热插拔座，右手从正面将 Choc V1 矮轴垂直压入到底。',
        '<strong>⑤ 通电前冷态 4 项必检（断电测！）</strong>：逐一核对下方清单，全部过关后再插 USB-C 刷入 <code>sofle_v21_dongle_studio.uf2</code>，最后接 704050 电池合壳！',
      ],
      danger: '<strong>通电前必测！</strong>若 <code>VCC ↔ GND</code>、<code>VCC_RGB ↔ GND</code> 或 <code>B+ ↔ B-</code> 阻值接近 0 Ω，严禁插 USB 或锂电池，先查 <code>U1</code>、<code>U2</code>、<code>Q_RGB</code>、9× <code>SK6812MINI-E</code> 与 <code>J_LCD</code> 连锡！',
      diagram: 'lcd_pinout',
      checks: [
        '已确认 J_LCD 8 针顺序（上→下）：GND / VCC / SCL / SDA / RES / DC / CS / BLK 与彩屏丝印完全一致',
        '彩屏已保留原装 2.54mm 黑色塑料座直焊且水平无歪斜，背面 J_LCD 针脚已修剪',
        '【冷态必检 1】万用表测 VCC ↔ GND 与 VCC_RGB ↔ GND 阻值均 > 10 kΩ（无短路）',
        '【冷态必检 2】万用表测电池 B+ ↔ B- 阻值 > 10 kΩ，拨动 SW_PWR 向上 ON 导通、向下 OFF 断开',
        '【冷态必检 3】托住背面 SW1 座压入 Choc V1 矮轴，按下 SW1.1 ↔ GND 导通；SW2/3/4 正常触发',
        '【上电首测】先不接电池仅插 USB-C：双击侧按 RSW1 弹出 NICENANO U 盘，刷入固件确认彩屏与 9 颗彩虹灯环点亮后再接 704050 电池装壳！',
      ],
      batches: [
        { label: '正面 F.Cu 安装 2.0" 彩屏 & SW1', face: 'F.Cu', filter: ['J_LCD', 'SW1'] },
        { label: '🔍 聚焦 J_LCD 8P 排针', face: 'F.Cu', filter: ['J_LCD'] },
        { label: '🔄 切至背面检查 J_LCD 剪脚', face: 'B.Cu', filter: ['J_LCD'] },
      ],
    },
  ];
}

// Map every component ref to its primary soldering step index (1..8, fallback 0)
function getPrimaryStepIdxForRef(ref) {
  const steps = getSteps();
  for (let i = 1; i < steps.length; i++) {
    if (steps[i].refs.includes(ref)) return i;
  }
  return 0;
}

// ---------------------------------------------------------------------------
// Inline Micro-Diagrams (Right Detail Panel)
// ---------------------------------------------------------------------------
function renderMicroDiagram(kind) {
  if (kind === 'prep_check') {
    return `<div class="micro-diagram"><svg viewBox="0 0 330 100" xmlns="http://www.w3.org/2000/svg">
      <rect x="4" y="5" width="154" height="90" rx="6" fill="#0f251e" stroke="#34d399" stroke-width="1.2"/>
      <text x="81" y="21" fill="#6ee7b7" font-size="10.2" font-weight="700" text-anchor="middle">⚡ 300mA 快充 (▲ BOOST)</text>
      <rect x="18" y="33" width="18" height="14" rx="2" fill="#d4a84f"/>
      <rect x="42" y="33" width="18" height="14" rx="2" fill="#d4a84f"/>
      <ellipse cx="39" cy="40" rx="16" ry="8" fill="rgba(226,232,240,0.92)" stroke="#34d399" stroke-width="1.3"/>
      <text x="39" y="61" fill="#6ee7b7" font-family="monospace" font-size="8.2" font-weight="700" text-anchor="middle">锡桥短接</text>
      <text x="114" y="42" fill="#fde047" font-family="monospace" font-size="10.5" font-weight="700" text-anchor="middle">300 mA</text>
      <text x="114" y="56" fill="#a7f3d0" font-size="8" text-anchor="middle">ALPS 300mA 适配</text>
      <text x="81" y="77" fill="#d1fae5" font-size="8.2" text-anchor="middle">Step 07 焊排针前在背面短接</text>
      <text x="81" y="89" fill="#94a3b8" font-size="7.6" text-anchor="middle">(&lt;500mAh小电芯/50mA开关保100mA)</text>

      <rect x="168" y="5" width="158" height="90" rx="6" fill="#171c26" stroke="#f59e0b" stroke-width="1.1"/>
      <text x="247" y="21" fill="#fcd34d" font-size="10.2" font-weight="700" text-anchor="middle">JP_BAT_RAW 通断自检</text>
      <rect x="184" y="35" width="21" height="15" rx="2" fill="#d4a84f"/>
      <rect x="213" y="35" width="21" height="15" rx="2" fill="#d4a84f"/>
      <ellipse cx="209" cy="42.5" rx="15" ry="7.5" fill="rgba(203,213,225,0.88)" stroke="#38bdf8" stroke-width="1.1"/>
      <text x="280" y="40" fill="#e2e8f0" font-family="monospace" font-size="8.8" text-anchor="middle">先测 RAW↔B+</text>
      <text x="280" y="53" fill="#86efac" font-family="monospace" font-size="8.2" text-anchor="middle">0Ω 才短接</text>
      <text x="247" y="75" fill="#cbd5e1" font-size="8.2" text-anchor="middle">不通则保持断开，改飞 PAD_MCU_B+</text>
      <text x="247" y="88" fill="#7dd3fc" font-size="7.8" text-anchor="middle">13P 第1对孔 B-/B+ 留空悬空</text>
    </svg></div>`;
  }
  if (kind === 'rgb_sk6812') {
    return `<div class="micro-diagram"><svg viewBox="0 0 330 98" xmlns="http://www.w3.org/2000/svg">
      <text x="165" y="14" fill="#93c5fd" font-size="10" font-weight="700" text-anchor="middle">SK6812MINI-E (官方 C5149201) 焊面俯视极性图（270–290°C）</text>
      <g transform="translate(96, 56)">
        <rect x="-24" y="-20" width="48" height="40" rx="5" fill="#090b0f" stroke="#475569" stroke-width="1" stroke-dasharray="3 2"/>
        <rect x="-20" y="-16" width="40" height="32" rx="3" fill="#f8fafc" stroke="#64748b" stroke-width="1.2"/>
        <circle cx="0" cy="0" r="9" fill="#38bdf8" opacity="0.55" stroke="#a78bfa" stroke-width="1.2"/>
        <rect x="-38" y="-14" width="18" height="8" rx="1.5" fill="#d4a84f"/>
        <polygon points="-38,6 -20,6 -20,14 -33,14 -38,10" fill="#ef4444" stroke="#fca5a5" stroke-width="1"/>
        <rect x="20" y="-14" width="18" height="8" rx="1.5" fill="#d4a84f"/>
        <rect x="20" y="6" width="18" height="8" rx="1.5" fill="#d4a84f"/>
        <text x="-43" y="-8" fill="#38bdf8" font-family="monospace" font-size="9" text-anchor="end">2:DIN</text>
        <text x="-43" y="13" fill="#fca5a5" font-family="monospace" font-size="9" font-weight="700" text-anchor="end">1:GND ★</text>
        <text x="43" y="-8" fill="#fcd34d" font-family="monospace" font-size="9" text-anchor="start">3:VDD</text>
        <text x="43" y="13" fill="#4ade80" font-family="monospace" font-size="9" text-anchor="start">4:DOUT</text>
      </g>
      <text x="246" y="40" fill="#fca5a5" font-size="9.5" font-weight="700" text-anchor="middle">★ 斜角缺口脚 = Pin 1 GND</text>
      <text x="246" y="56" fill="#e2e8f0" font-size="8.8" text-anchor="middle">逐颗对准画布红色圆圈</text>
      <text x="246" y="72" fill="#fcd34d" font-size="8.8" text-anchor="middle">≤290°C · 单脚 &lt; 2 秒</text>
    </svg></div>`;
  }
  if (kind === 'u2_soic8') {
    return `<div class="micro-diagram"><svg viewBox="0 0 330 98" xmlns="http://www.w3.org/2000/svg">
      <text x="165" y="14" fill="#93c5fd" font-size="10" font-weight="700" text-anchor="middle">W25Q128JVSIQ (SOIC-8) 背面 B.Cu 真实管脚图</text>
      <g transform="translate(165, 56)">
        <rect x="-26" y="-26" width="52" height="52" rx="3" fill="#1e2430" stroke="#64748b" stroke-width="1.2"/>
        <text x="0" y="3" fill="#cbd5e1" font-family="monospace" font-size="8.5" text-anchor="middle" font-weight="700">W25Q128</text>
        <circle cx="17" cy="18" r="3.4" fill="#ef4444" stroke="#fecaca" stroke-width="0.9"/>
        <rect x="-40" y="-21" width="14" height="6" rx="1" fill="#cbd5e1"/><text x="-45" y="-15" fill="#93c5fd" font-family="monospace" font-size="8.5" text-anchor="end">5:SDA</text>
        <rect x="-40" y="-9" width="14" height="6" rx="1" fill="#cbd5e1"/><text x="-45" y="-3" fill="#93c5fd" font-family="monospace" font-size="8.5" text-anchor="end">6:SCL</text>
        <rect x="-40" y="3" width="14" height="6" rx="1" fill="#cbd5e1"/><text x="-45" y="9" fill="#fcd34d" font-family="monospace" font-size="8.5" text-anchor="end">7:VCC</text>
        <rect x="-40" y="15" width="14" height="6" rx="1" fill="#cbd5e1"/><text x="-45" y="21" fill="#fcd34d" font-family="monospace" font-size="8.5" text-anchor="end">8:VCC</text>
        <rect x="26" y="-21" width="14" height="6" rx="1" fill="#cbd5e1"/><text x="45" y="-15" fill="#94a3b8" font-family="monospace" font-size="8.5" text-anchor="start">4:GND</text>
        <rect x="26" y="-9" width="14" height="6" rx="1" fill="#cbd5e1"/><text x="45" y="-3" fill="#fcd34d" font-family="monospace" font-size="8.5" text-anchor="start">3:VCC</text>
        <rect x="26" y="3" width="14" height="6" rx="1" fill="#cbd5e1"/><text x="45" y="9" fill="#93c5fd" font-family="monospace" font-size="8.5" text-anchor="start">2:MISO</text>
        <rect x="26" y="15" width="14" height="6" rx="1" fill="#ef4444"/><text x="45" y="21" fill="#fca5a5" font-family="monospace" font-size="8.5" font-weight="700" text-anchor="start">1:/CS ★</text>
      </g>
    </svg></div>`;
  }
  if (kind === 'promicro_13p_boost') {
    return `<div class="micro-diagram"><svg viewBox="0 0 336 168" xmlns="http://www.w3.org/2000/svg">
      <!-- Top half: 13P alignment + B-/B+ overhang -->
      <text x="168" y="13" fill="#7dd3fc" font-size="9.6" font-weight="700" text-anchor="middle">① 捷兴泰 13P 对齐（载板背面朝你 · 第 1 对孔 B-/B+ 悬空！）</text>
      <rect x="16" y="22" width="232" height="58" rx="5" fill="#132645" stroke="#60a5fa" stroke-width="1.2"/>
      <!-- Pink antenna left -->
      <rect x="20" y="31" width="16" height="40" rx="2" fill="#be185d" opacity="0.78" stroke="#f472b6" stroke-width="0.9"/>
      <text x="28" y="54" fill="#fce7f3" font-size="7" font-weight="700" text-anchor="middle" transform="rotate(-90 28 54)">粉天线</text>
      <!-- USB-C right -->
      <rect x="234" y="36" width="26" height="30" rx="3" fill="#94a3b8" stroke="#e2e8f0" stroke-width="1"/>
      <text x="247" y="54" fill="#0f172a" font-size="7.5" font-weight="700" text-anchor="middle">USB-C</text>
      <!-- 12 soldered pins -->
      ${Array.from({length: 12}, (_, i) => {
        const px = 48 + i * 14;
        return `<circle cx="${px}" cy="29" r="3.2" fill="#d4a84f" stroke="#22c55e" stroke-width="0.8"/>
                <circle cx="${px}" cy="73" r="3.2" fill="#d4a84f" stroke="#22c55e" stroke-width="0.8"/>`;
      }).join('')}
      <!-- 13th extra hole pair B- / B+ -->
      <rect x="210" y="21" width="16" height="60" rx="3" fill="rgba(239,68,68,0.18)" stroke="#ef4444" stroke-width="1" stroke-dasharray="2.5 1.5"/>
      <circle cx="218" cy="29" r="3.6" fill="#1e1b2e" stroke="#ef4444" stroke-width="1.1" stroke-dasharray="1.6 1.2"/>
      <circle cx="218" cy="73" r="3.6" fill="#1e1b2e" stroke="#ef4444" stroke-width="1.1" stroke-dasharray="1.6 1.2"/>
      <text x="202" y="42" fill="#86efac" font-family="monospace" font-size="7.5" text-anchor="end">006↔P1</text>
      <text x="202" y="65" fill="#86efac" font-family="monospace" font-size="7.5" text-anchor="end">RAW↔P24</text>
      <!-- Right label for overhang + BOOST -->
      <text x="266" y="33" fill="#fca5a5" font-size="8.4" font-weight="700">✕ B-/B+</text>
      <text x="266" y="45" fill="#fca5a5" font-size="7.6">悬空不焊针</text>
      <rect x="264" y="53" width="66" height="28" rx="4" fill="#0f2922" stroke="#34d399" stroke-width="1"/>
      <text x="297" y="65" fill="#6ee7b7" font-size="7.8" font-weight="700" text-anchor="middle">▲ BOOST</text>
      <text x="297" y="76" fill="#fde047" font-size="7.2" text-anchor="middle">背面先短接!</text>

      <!-- Bottom half: Side-view trim <=0.7mm + Kapton -->
      <line x1="12" y1="90" x2="324" y2="90" stroke="#283244" stroke-dasharray="3 3"/>
      <text x="168" y="103" fill="#fcd34d" font-size="9.2" font-weight="700" text-anchor="middle">② 侧面剖视：正面 24 针齐根剪 ≤0.7mm + Kapton 绝缘</text>
      <rect x="34" y="110" width="268" height="11" rx="2" fill="#1e3a8a" stroke="#60a5fa" stroke-width="0.9"/>
      <text x="168" y="118.5" fill="#dbeafe" font-family="monospace" font-size="7.8" text-anchor="middle">2.0" GMT020-02-8P 彩屏（原装 2.54mm 塑料座支撑）</text>
      <rect x="52" y="128" width="180" height="4.5" rx="1" fill="#f59e0b" opacity="0.9"/>
      <text x="238" y="133" fill="#fcd34d" font-size="7.8">← Kapton 绝缘带</text>
      <path d="M72,139 L77,133 L82,139 M106,139 L111,133 L116,139 M140,139 L145,133 L150,139 M174,139 L179,133 L184,139 M208,139 L213,133 L218,139" fill="#cbd5e1"/>
      <rect x="24" y="139" width="288" height="9" rx="1.5" fill="#1c2026" stroke="#64748b" stroke-width="0.8"/>
      <text x="168" y="146" fill="#e2e8f0" font-family="monospace" font-size="7.3" text-anchor="middle">哑光黑沉金载板 (1.6mm) · 正面焊点 ≤ 0.7mm</text>
      <rect x="58" y="153" width="166" height="11" rx="2" fill="#172742" stroke="#38bdf8" stroke-width="0.9"/>
      <text x="141" y="161" fill="#93c5fd" font-family="monospace" font-size="7.8" text-anchor="middle">背面 13P ProMicro (▲BOOST贴内侧)</text>
    </svg></div>`;
  }
  if (kind === 'lcd_pinout') {
    const pins = ['1:GND', '2:VCC', '3:SCL', '4:SDA', '5:RES', '6:DC', '7:CS', '8:BLK'];
    const cols = ['#94a3b8', '#ef4444', '#38bdf8', '#22c55e', '#f59e0b', '#a78bfa', '#f472b6', '#fde047'];
    return `<div class="micro-diagram"><svg viewBox="0 0 330 76" xmlns="http://www.w3.org/2000/svg">
      <text x="165" y="14" fill="#93c5fd" font-size="10" font-weight="700" text-anchor="middle">J_LCD 8P 排针线序核对（正面 F.Cu 右侧 · 从上到下）</text>
      ${pins.map((lbl, i) => {
        const x = 18 + i * 37.5;
        return `<rect x="${x}" y="24" width="33" height="22" rx="4" fill="#171b23" stroke="${cols[i]}" stroke-width="1"/>
          <circle cx="${x + 16.5}" cy="35" r="4.5" fill="#d4a84f"/><circle cx="${x + 16.5}" cy="35" r="2.2" fill="#0d1117"/>
          <text x="${x + 16.5}" y="61" fill="${cols[i]}" font-family="monospace" font-size="8.5" font-weight="700" text-anchor="middle">${lbl}</text>`;
      }).join('')}
    </svg></div>`;
  }
  return '';
}

// ---------------------------------------------------------------------------
// Realistic Physical Soldered Components Renderer (`已焊实物`)
// ---------------------------------------------------------------------------
function solderDot(x, y, rx, ry) {
  return `<ellipse cx="${x.toFixed(2)}" cy="${y.toFixed(2)}" rx="${rx.toFixed(2)}" ry="${ry.toFixed(2)}" fill="url(#solderGrad)" stroke="#475569" stroke-width="0.12"/>`;
}

function renderSolderedPhysical(c, face, doneMap) {
  if (!isPopulated(c)) return '';
  const onCompFace = (c.side === 'top' && face === 'F.Cu') || (c.side === 'bottom' && face === 'B.Cu');
  const [vx, vy] = toViewXY(c.x, c.y, face);

  if (['resistor', 'resistor_exp', 'capacitor'].includes(c.cat)) {
    if (!doneMap['passives'] || !onCompFace) return '';
    const is0805 = c.fp === 'C0805';
    const isCap = c.cat === 'capacitor';
    const bw = is0805 ? 2.15 : 1.65;
    const bh = is0805 ? 1.32 : 0.88;
    const capW = is0805 ? 0.52 : 0.38;
    const codeMap = { '10k': '103', '100R': '101', '100k': '104', '330R': '331' };
    const code = codeMap[c.val] || '';
    const isVert = Math.abs(c.rot % 180 - 90) < 15;
    return `<g transform="translate(${vx.toFixed(2)} ${vy.toFixed(2)})${isVert ? ' rotate(90)' : ''}" filter="url(#compShadow)" pointer-events="none">
      <rect x="${(-bw/2 - 0.14).toFixed(2)}" y="${(-bh/2 - 0.08).toFixed(2)}" width="${(capW + 0.18).toFixed(2)}" height="${(bh + 0.16).toFixed(2)}" rx="0.14" fill="url(#solderGrad)"/>
      <rect x="${(bw/2 - capW - 0.04).toFixed(2)}" y="${(-bh/2 - 0.08).toFixed(2)}" width="${(capW + 0.18).toFixed(2)}" height="${(bh + 0.16).toFixed(2)}" rx="0.14" fill="url(#solderGrad)"/>
      <rect x="${(-bw/2 + capW * 0.65).toFixed(2)}" y="${(-bh/2).toFixed(2)}" width="${(bw - capW * 1.3).toFixed(2)}" height="${bh.toFixed(2)}" rx="0.1" fill="${isCap ? 'url(#mlccGrad)' : '#171a21'}" stroke="#334155" stroke-width="0.08"/>
      ${!isCap && code ? `<text x="0" y="0.22" fill="#e2e8f0" font-family="monospace" font-size="0.58" text-anchor="middle" font-weight="700">${code}</text>` : ''}
    </g>`;
  }

  if (c.cat === 'mosfet') {
    if (!doneMap['passives'] || !onCompFace) return '';
    return `<g pointer-events="none">
      ${c.pads.map(p => {
        const [px, py] = toViewXY(p.x, p.y, face);
        return `<rect x="${(px - 0.55).toFixed(2)}" y="${(py - 0.42).toFixed(2)}" width="1.10" height="0.84" rx="0.14" fill="url(#solderGrad)"/>`;
      }).join('')}
      <g transform="translate(${vx.toFixed(2)} ${vy.toFixed(2)})" filter="url(#compShadow)">
        <rect x="-0.72" y="-1.48" width="1.44" height="2.96" rx="0.18" fill="url(#darkPlasticGrad)" stroke="#475569" stroke-width="0.14"/>
        <text x="0" y="0.22" transform="rotate(-90 0 0)" fill="#cbd5e1" font-family="monospace" font-size="0.62" text-anchor="middle" font-weight="700">A19T</text>
      </g>
    </g>`;
  }

  if (c.cat === 'rgb_led') {
    if (!doneMap['rgb_led']) return '';
    const idx = Math.max(0, Math.min(8, parseInt(c.ref.replace('LED', ''), 10) - 1 || 0));
    const rainbowCols = ['#f43f5e', '#fb923c', '#facc15', '#84cc16', '#10b981', '#06b6d4', '#3b82f6', '#8b5cf6', '#ec4899'];
    const glow = rainbowCols[idx];
    const isVert = Math.abs(c.rot % 180 - 90) < 15;
    const bw = isVert ? 2.85 : 3.25;
    const bh = isVert ? 3.25 : 2.85;
    if (!onCompFace) {
      return `<g transform="translate(${vx.toFixed(2)} ${vy.toFixed(2)})" pointer-events="none">
        <rect x="${(-bw/2).toFixed(2)}" y="${(-bh/2).toFixed(2)}" width="${bw.toFixed(2)}" height="${bh.toFixed(2)}" rx="0.45" fill="#181b22" stroke="${glow}" stroke-width="0.24"/>
        <circle cx="0" cy="0" r="1.05" fill="${glow}" opacity="0.82"/>
        <circle cx="0" cy="0" r="0.48" fill="#ffffff" opacity="0.88"/>
      </g>`;
    }
    const p1 = c.pads.find(p => p.n === '1');
    const [p1x, p1y] = p1 ? toViewXY(p1.x, p1.y, face) : [vx - 2.7, vy + 0.72];
    return `<g pointer-events="none">
      ${c.pads.map(p => {
        const [px, py] = toViewXY(p.x, p.y, face);
        const pw = isVert ? 0.85 : 1.75;
        const ph = isVert ? 1.75 : 0.85;
        return `<rect x="${(px - pw/2).toFixed(2)}" y="${(py - ph/2).toFixed(2)}" width="${pw.toFixed(2)}" height="${ph.toFixed(2)}" rx="0.16" fill="url(#solderGrad)" stroke="#475569" stroke-width="0.08"/>`;
      }).join('')}
      <g transform="translate(${vx.toFixed(2)} ${vy.toFixed(2)})" filter="url(#compShadow)">
        <rect x="${(-bw/2).toFixed(2)}" y="${(-bh/2).toFixed(2)}" width="${bw.toFixed(2)}" height="${bh.toFixed(2)}" rx="0.32" fill="#f8fafc" stroke="#64748b" stroke-width="0.14"/>
        <circle cx="0" cy="0" r="0.85" fill="${glow}" opacity="0.72"/>
      </g>
      <circle cx="${p1x.toFixed(2)}" cy="${p1y.toFixed(2)}" r="0.38" fill="#ef4444" stroke="#fecaca" stroke-width="0.12"/>
    </g>`;
  }

  if (c.cat === 'flash_ic') {
    if (!doneMap['flash_ic'] || !onCompFace) return '';
    const p1 = c.pads.find(p => p.n === '1');
    const [p1x, p1y] = p1 ? toViewXY(p1.x, p1.y, face) : [vx + 3.4, vy + 1.9];
    const leads = c.pads.map(p => {
      const [px, py] = toViewXY(p.x, p.y, face);
      return `<rect x="${(px - 0.98).toFixed(2)}" y="${(py - 0.28).toFixed(2)}" width="1.96" height="0.56" rx="0.1" fill="url(#solderGrad)" stroke="#475569" stroke-width="0.08"/>`;
    }).join('');
    return `<g pointer-events="none">${leads}
      <g transform="translate(${vx.toFixed(2)} ${vy.toFixed(2)})" filter="url(#compShadow)">
        <rect x="-2.70" y="-2.75" width="5.40" height="5.50" rx="0.28" fill="url(#darkPlasticGrad)" stroke="#475569" stroke-width="0.16"/>
        <text x="0" y="-0.35" fill="#cbd5e1" font-family="monospace" font-size="0.92" text-anchor="middle" font-weight="700">W25Q128</text>
        <text x="0" y="0.95" fill="#64748b" font-family="monospace" font-size="0.68" text-anchor="middle">JVSIQ 16M</text>
      </g>
      <circle cx="${(vx + (p1x > vx ? 1.85 : -1.85)).toFixed(2)}" cy="${(vy + (p1y > vy ? 1.90 : -1.90)).toFixed(2)}" r="0.42" fill="#f8fafc" stroke="#ef4444" stroke-width="0.14"/>
    </g>`;
  }

  if (c.cat === 'power_switch') {
    if (!doneMap['rear_mech'] || !onCompFace) return '';
    const sigPads = c.pads.filter(p => p.n);
    const sigSolder = sigPads.map(p => {
      const [px, py] = toViewXY(p.x, p.y, face);
      return `<rect x="${(px - 0.72).toFixed(2)}" y="${(py - 0.36).toFixed(2)}" width="1.44" height="0.72" rx="0.14" fill="url(#solderGrad)"/>`;
    }).join('');
    return `<g pointer-events="none">${sigSolder}
      <g transform="translate(${vx.toFixed(2)} ${vy.toFixed(2)})" filter="url(#compShadow)">
        <rect x="-3.15" y="-0.80" width="1.65" height="1.55" rx="0.22" fill="#18181b" stroke="#52525b" stroke-width="0.15"/>
        <rect x="-1.55" y="-3.35" width="2.75" height="6.70" rx="0.26" fill="url(#metalGrad)" stroke="#475569" stroke-width="0.18"/>
        <circle cx="-0.15" cy="-1.5" r="0.32" fill="#64748b"/>
        <circle cx="-0.15" cy="1.5" r="0.32" fill="#64748b"/>
        <text x="-0.15" y="0.28" transform="rotate(-90 -0.15 0.28)" fill="#1e293b" font-family="monospace" font-size="0.95" text-anchor="middle" font-weight="700">ALPS</text>
      </g>
    </g>`;
  }

  if (c.cat === 'reset_switch') {
    if (!doneMap['rear_mech'] || !onCompFace) return '';
    return `<g transform="translate(${vx.toFixed(2)} ${vy.toFixed(2)})" filter="url(#compShadow)" pointer-events="none">
      <rect x="-1.35" y="-3.15" width="1.00" height="1.20" rx="0.16" fill="url(#solderGrad)"/>
      <rect x="0.35" y="-3.15" width="1.00" height="1.20" rx="0.16" fill="url(#solderGrad)"/>
      <rect x="-1.35" y="1.95" width="1.00" height="1.20" rx="0.16" fill="url(#solderGrad)"/>
      <rect x="0.35" y="1.95" width="1.00" height="1.20" rx="0.16" fill="url(#solderGrad)"/>
      <rect x="-2.60" y="-1.00" width="0.95" height="2.00" rx="0.22" fill="#18181b" stroke="#94a3b8" stroke-width="0.14"/>
      <rect x="-1.75" y="-2.40" width="3.50" height="4.80" rx="0.32" fill="url(#metalGrad)" stroke="#475569" stroke-width="0.16"/>
      <circle cx="0" cy="0" r="0.72" fill="#475569"/>
    </g>`;
  }

  if (c.cat === 'battery_connector') {
    if (!doneMap['rear_mech'] || !onCompFace) return '';
    const p1 = c.pads.find(p => p.n === '1');
    const [p1x, p1y] = p1 ? toViewXY(p1.x, p1.y, face) : [vx + 0.62, vy + 1.4];
    return `<g pointer-events="none">
      ${c.pads.map(p => {
        const [px, py] = toViewXY(p.x, p.y, face);
        return `<rect x="${(px - 0.36).toFixed(2)}" y="${(py - 0.78).toFixed(2)}" width="0.72" height="1.56" rx="0.14" fill="url(#solderGrad)"/>`;
      }).join('')}
      <g transform="translate(${vx.toFixed(2)} ${vy.toFixed(2)})" filter="url(#compShadow)">
        <rect x="-2.75" y="-2.15" width="5.50" height="4.10" rx="0.35" fill="#f1ece1" stroke="#94a3b8" stroke-width="0.18"/>
        <rect x="-1.65" y="-2.15" width="3.30" height="1.85" rx="0.18" fill="#1e2430"/>
        <rect x="-0.85" y="-1.80" width="0.36" height="1.25" fill="#d4a84f"/>
        <rect x="0.49" y="-1.80" width="0.36" height="1.25" fill="#d4a84f"/>
      </g>
      <circle cx="${p1x.toFixed(2)}" cy="${(p1y + 0.95).toFixed(2)}" r="0.32" fill="#ef4444"/>
    </g>`;
  }

  if (c.cat === 'solder_jumper') {
    if (!doneMap['rear_mech'] || !onCompFace) return '';
    return `<g filter="url(#compShadow)" pointer-events="none">
      <rect x="${(vx - 1.15).toFixed(2)}" y="${(vy - 0.62).toFixed(2)}" width="2.30" height="1.24" rx="0.56" fill="url(#solderGrad)" stroke="#38bdf8" stroke-width="0.16"/>
    </g>`;
  }

  if (c.cat === 'choc_hotswap') {
    if (face === 'B.Cu' && doneMap['choc_hotswap']) {
      const p1 = c.pads.find(p => p.n === '1');
      const p2 = c.pads.find(p => p.n === '2');
      if (!p1 || !p2) return '';
      const [x1, y1] = toViewXY(p1.x, p1.y, face);
      const [x2, y2] = toViewXY(p2.x, p2.y, face);
      const mx = (x1 + x2) / 2, my = (y1 + y2) / 2;
      const dist = Math.hypot(x2 - x1, y2 - y1) || 11.7;
      const ang = Math.atan2(y2 - y1, x2 - x1) * 180 / Math.PI;
      const half = dist / 2;
      return `<g transform="translate(${mx.toFixed(2)} ${my.toFixed(2)}) rotate(${ang.toFixed(1)})" filter="url(#compShadow)" pointer-events="none">
        <rect x="${(-half - 1.25).toFixed(2)}" y="-1.18" width="2.50" height="2.36" rx="0.28" fill="url(#solderGrad)" stroke="#475569" stroke-width="0.14"/>
        <rect x="${(half - 1.25).toFixed(2)}" y="-1.18" width="2.50" height="2.36" rx="0.28" fill="url(#solderGrad)" stroke="#475569" stroke-width="0.14"/>
        <rect x="${(-half + 0.85).toFixed(2)}" y="-2.10" width="${(dist - 1.70).toFixed(2)}" height="4.20" rx="0.75" fill="url(#darkPlasticGrad)" stroke="#475569" stroke-width="0.18"/>
        <circle cx="${(-half + 2.65).toFixed(2)}" cy="0" r="1.15" fill="#0b0e13" stroke="#52525b" stroke-width="0.16"/>
        <circle cx="${(half - 2.65).toFixed(2)}" cy="0" r="1.15" fill="#0b0e13" stroke="#52525b" stroke-width="0.16"/>
        <rect x="${(-half + 2.28).toFixed(2)}" y="-0.36" width="0.74" height="0.72" rx="0.14" fill="#d97706"/>
        <rect x="${(half - 3.02).toFixed(2)}" y="-0.36" width="0.74" height="0.72" rx="0.14" fill="#d97706"/>
      </g>`;
    }
    if (face === 'F.Cu' && doneMap['lcd_final']) {
      const [sx, sy] = toViewXY(38.50, 9.20, face);
      return `<g transform="translate(${sx.toFixed(2)} ${sy.toFixed(2)})" filter="url(#compShadow)" pointer-events="none">
        <rect x="-6.9" y="-6.9" width="13.8" height="13.8" rx="0.8" fill="#1e2430" stroke="#64748b" stroke-width="0.22"/>
        <rect x="-5.4" y="-5.4" width="10.8" height="10.8" rx="0.5" fill="#334155" stroke="#94a3b8" stroke-width="0.15"/>
        <rect x="-4.1" y="-2.2" width="8.2" height="4.4" rx="0.4" fill="#92400e" stroke="#d97706" stroke-width="0.16"/>
        <rect x="-2.65" y="-1.1" width="1.1" height="2.2" fill="#1c1917"/>
        <rect x="1.55" y="-1.1" width="1.1" height="2.2" fill="#1c1917"/>
      </g>`;
    }
    return '';
  }

  if (c.cat === 'exp_header') {
    if (!doneMap['choc_hotswap'] || !onCompFace) return '';
    return `<g transform="translate(${vx.toFixed(2)} ${vy.toFixed(2)})" filter="url(#compShadow)" pointer-events="none">
      <rect x="-5.1" y="-2.54" width="10.2" height="5.08" rx="0.3" fill="url(#darkPlasticGrad)" stroke="#64748b" stroke-width="0.16"/>
      ${[-3.81, -1.27, 1.27, 3.81].map(dx =>
        `<rect x="${(dx - 0.34).toFixed(2)}" y="-1.61" width="0.68" height="0.68" fill="#d4a84f"/>
         <rect x="${(dx - 0.34).toFixed(2)}" y="0.93" width="0.68" height="0.68" fill="#d4a84f"/>`
      ).join('')}
    </g>`;
  }

  if (c.cat === 'tact_front') {
    if (!doneMap['front_tact'] || !onCompFace) return '';
    return `<g transform="translate(${vx.toFixed(2)} ${vy.toFixed(2)})" filter="url(#compShadow)" pointer-events="none">
      <rect x="-2.55" y="-0.95" width="1.05" height="1.90" rx="0.18" fill="url(#solderGrad)"/>
      <rect x="1.50" y="-0.95" width="1.05" height="1.90" rx="0.18" fill="url(#solderGrad)"/>
      <rect x="-1.65" y="-1.45" width="3.30" height="2.90" rx="0.3" fill="#f1f5f9" stroke="#64748b" stroke-width="0.16"/>
      <rect x="-1.25" y="-1.10" width="2.50" height="2.20" rx="0.2" fill="url(#metalGrad)"/>
      <circle cx="0" cy="0" r="0.72" fill="#18181b" stroke="#e2e8f0" stroke-width="0.14"/>
    </g>`;
  }

  if (c.cat === 'controller') {
    if (!doneMap['promicro']) return '';
    const vpts = c.pads.map(p => toViewXY(p.x, p.y, face));
    const xs = vpts.map(v => v[0]), ys = vpts.map(v => v[1]);
    const minX = Math.min(...xs), maxX = Math.max(...xs);
    const minY = Math.min(...ys), maxY = Math.max(...ys);

    if (face === 'F.Cu') {
      return `<g pointer-events="none">
        ${vpts.map(([px, py]) => solderDot(px, py, 0.72, 0.72) + `<circle cx="${px.toFixed(2)}" cy="${py.toFixed(2)}" r="0.22" fill="#f8fafc"/>`).join('')}
        <rect x="${(minX - 1.6).toFixed(2)}" y="${(minY - 1.6).toFixed(2)}" width="${(maxX - minX + 3.2).toFixed(2)}" height="3.2" rx="0.4" fill="url(#kaptonGrad)" stroke="#f59e0b" stroke-width="0.16"/>
        <rect x="${(minX - 1.6).toFixed(2)}" y="${(maxY - 1.6).toFixed(2)}" width="${(maxX - minX + 3.2).toFixed(2)}" height="3.2" rx="0.4" fill="url(#kaptonGrad)" stroke="#f59e0b" stroke-width="0.16"/>
      </g>`;
    }

    // Rear side (B.Cu): Installed 13-pin ProMicro nRF52840 (33.0 x 17.78 mm) with B-/B+ hole #1 unpopulated!
    const p1 = c.pads.find(p => p.n === '1');
    const [p1vx] = p1 ? toViewXY(p1.x, p1.y, face) : [maxX];
    const usbOnLeft = Math.abs(p1vx - minX) < Math.abs(p1vx - maxX);
    const cym = (minY + maxY) / 2;
    const mh = 17.78;
    const bodyLeft = usbOnLeft ? (minX - 3.6) : (minX - 1.5);
    const mw = 33.0;
    const cxm = bodyLeft + mw / 2;
    const usbX = usbOnLeft ? (bodyLeft - 1.1) : (bodyLeft + mw - 5.5);
    const antX = usbOnLeft ? (bodyLeft + mw - 4.0) : (bodyLeft + 0.6);
    const ohX = usbOnLeft ? (minX - 2.54) : (maxX + 2.54);
    return `<g opacity="0.92" filter="url(#compShadow)" pointer-events="none">
      <rect x="${bodyLeft.toFixed(2)}" y="${(cym - mh / 2).toFixed(2)}" width="${mw.toFixed(2)}" height="${mh.toFixed(2)}" rx="0.7" fill="url(#mcuPcbGrad)" stroke="#38bdf8" stroke-width="0.24"/>
      <rect x="${usbX.toFixed(2)}" y="${(cym - 4.45).toFixed(2)}" width="6.60" height="8.90" rx="0.7" fill="url(#metalGrad)" stroke="#475569" stroke-width="0.2"/>
      <rect x="${(cxm - 3.6).toFixed(2)}" y="${(cym - 3.6).toFixed(2)}" width="7.2" height="7.2" rx="0.3" fill="#111827" stroke="#64748b" stroke-width="0.16"/>
      <text x="${cxm.toFixed(2)}" y="${(cym + 0.6).toFixed(2)}" fill="#93c5fd" font-family="monospace" font-size="1.22" text-anchor="middle" font-weight="700">nRF52840</text>
      <rect x="${antX.toFixed(2)}" y="${(cym - 5.2).toFixed(2)}" width="3.2" height="10.4" rx="0.3" fill="rgba(244,114,182,0.28)" stroke="#f472b6" stroke-width="0.28"/>
      ${vpts.map(([px, py]) => `<circle cx="${px.toFixed(2)}" cy="${py.toFixed(2)}" r="0.48" fill="#e2e8f0" stroke="#64748b" stroke-width="0.1"/>`).join('')}
      <!-- Unpopulated 13th hole pair (B- / B+) -->
      <circle cx="${ohX.toFixed(2)}" cy="${minY.toFixed(2)}" r="0.58" fill="#0d1117" stroke="#f87171" stroke-width="0.2" stroke-dasharray="0.5 0.35"/>
      <circle cx="${ohX.toFixed(2)}" cy="${maxY.toFixed(2)}" r="0.58" fill="#0d1117" stroke="#f87171" stroke-width="0.2" stroke-dasharray="0.5 0.35"/>
    </g>`;
  }

  if (c.cat === 'display_header') {
    if (!doneMap['lcd_final']) return '';
    const vpts = c.pads.map(p => toViewXY(p.x, p.y, face));
    if (face === 'B.Cu') {
      return `<g pointer-events="none">${vpts.map(([px, py]) =>
        solderDot(px, py, 0.78, 0.78) + `<circle cx="${px.toFixed(2)}" cy="${py.toFixed(2)}" r="0.24" fill="#f8fafc"/>`
      ).join('')}</g>`;
    }
    const minY = Math.min(...vpts.map(v => v[1])), maxY = Math.max(...vpts.map(v => v[1]));
    const px0 = vpts[0][0];
    const lcdRight = px0 + 2.2;
    const lcdLeft = lcdRight - 62.0;
    const lcdTop = (minY + maxY) / 2 - 18.55;
    return `<g pointer-events="none">
      <g filter="url(#compShadow)">
        <rect x="${(px0 - 1.27).toFixed(2)}" y="${(minY - 1.27).toFixed(2)}" width="2.54" height="${(maxY - minY + 2.54).toFixed(2)}" rx="0.28" fill="url(#darkPlasticGrad)" stroke="#475569" stroke-width="0.18"/>
        ${vpts.map(([px, py]) => `<circle cx="${px.toFixed(2)}" cy="${py.toFixed(2)}" r="0.50" fill="url(#solderGrad)"/>`).join('')}
      </g>
      <g opacity="0.82" filter="url(#compShadow)">
        <rect x="${lcdLeft.toFixed(2)}" y="${lcdTop.toFixed(2)}" width="62.0" height="37.1" rx="1.2" fill="url(#lcdPcbGrad)" stroke="#60a5fa" stroke-width="0.28"/>
        <rect x="${(lcdLeft + 8.0).toFixed(2)}" y="${(lcdTop + 1.8).toFixed(2)}" width="44.8" height="33.5" rx="0.7" fill="#090d16" stroke="#334155" stroke-width="0.2"/>
        <rect x="${(lcdLeft + 10.0).toFixed(2)}" y="${(lcdTop + 3.25).toFixed(2)}" width="40.8" height="30.6" rx="0.4" fill="#0f172a" stroke="#38bdf8" stroke-width="0.22"/>
        <rect x="${(lcdLeft + 10.2).toFixed(2)}" y="${(lcdTop + 3.45).toFixed(2)}" width="40.4" height="3.2" fill="#e2e8f0"/>
        <text x="${(lcdLeft + 12.2).toFixed(2)}" y="${(lcdTop + 5.75).toFixed(2)}" fill="#0f172a" font-family="monospace" font-size="2.1" font-weight="700">SOFLE DONGLE  100%</text>
        <rect x="${(lcdLeft + 24.4).toFixed(2)}" y="${(lcdTop + 11.2).toFixed(2)}" width="12.0" height="12.6" rx="1.2" fill="#e2e8f0" stroke="#38bdf8" stroke-width="0.35"/>
        <rect x="${(lcdLeft + 26.2).toFixed(2)}" y="${(lcdTop + 13.0).toFixed(2)}" width="8.4" height="6.2" rx="0.5" fill="#0f172a"/>
        <circle cx="${(lcdLeft + 28.8).toFixed(2)}" cy="${(lcdTop + 15.6).toFixed(2)}" r="0.55" fill="#38bdf8"/>
        <circle cx="${(lcdLeft + 32.0).toFixed(2)}" cy="${(lcdTop + 15.6).toFixed(2)}" r="0.55" fill="#38bdf8"/>
        <path d="M${(lcdLeft + 28.8).toFixed(2)},${(lcdTop + 17.4).toFixed(2)} Q${(lcdLeft + 30.4).toFixed(2)},${(lcdTop + 18.6).toFixed(2)} ${(lcdLeft + 32.0).toFixed(2)},${(lcdTop + 17.4).toFixed(2)}" fill="none" stroke="#38bdf8" stroke-width="0.45"/>
        <text x="${(lcdLeft + 30.4).toFixed(2)}" y="${(lcdTop + 29.2).toFixed(2)}" fill="#7dd3fc" font-family="monospace" font-size="2.1" text-anchor="middle" font-weight="700">2.0" ST7789V 320×240</text>
      </g>
    </g>`;
  }
  return '';
}

function getActiveRefs(step) {
  const batch = step.batches && step.batches[state.batchIdx];
  const base = (batch && batch.filter) ? batch.filter : step.refs;
  return base.filter(r => compByRef[r] && (isPopulated(compByRef[r]) || step.id === 'prep'));
}

function isStepDoneForRef(ref, steps) {
  for (let i = 1; i < steps.length; i++) {
    const st = steps[i];
    if (st.refs.includes(ref) && state.doneSteps[st.id]) return true;
  }
  return false;
}

// Compute tight view-space bounding box of a component (including pads)
function getCompViewBBox(c, face) {
  if (c.cat === 'choc_hotswap' && face === 'F.Cu') {
    const [x0, y1] = toViewXY(31.6, 2.3, face);
    const [x1, y0] = toViewXY(45.4, 16.1, face);
    return { x0, y0, x1, y1, cx: (x0 + x1) / 2, cy: (y0 + y1) / 2 };
  }
  const pts = [];
  for (const p of c.pads) {
    if (p.t === 'np_thru_hole') continue;
    const [px, py] = toViewXY(p.x, p.y, face);
    pts.push([px - p.w / 2, py - p.h / 2], [px + p.w / 2, py + p.h / 2]);
  }
  if (!pts.length) {
    const [vx, vy] = toViewXY(c.x, c.y, face);
    const hw = Math.max(1.5, (c.bw || 3.0) / 2);
    const hh = Math.max(1.5, (c.bh || 3.0) / 2);
    return { x0: vx - hw, y0: vy - hh, x1: vx + hw, y1: vy + hh, cx: vx, cy: vy };
  }
  let x0 = Infinity, y0 = Infinity, x1 = -Infinity, y1 = -Infinity;
  for (const [x, y] of pts) {
    if (x < x0) x0 = x;
    if (y < y0) y0 = y;
    if (x > x1) x1 = x;
    if (y > y1) y1 = y;
  }
  if (c.cat === 'controller' && face === 'B.Cu') {
    x1 = Math.max(x1, 54.6); // include 13th-pin B-/B+ overhang
  }
  return { x0, y0, x1, y1, cx: (x0 + x1) / 2, cy: (y0 + y1) / 2 };
}

// Measure approximate SVG width in mm for mixed CJK + ASCII callout label
function measureTextMm(str, fontSize) {
  let w = 0;
  for (const ch of str) {
    w += ch.charCodeAt(0) > 255 ? fontSize * 1.05 : fontSize * 0.63;
  }
  return w;
}

// Smart Non-Overlapping Numbered Leader-Line Callout Placer
function computeCalloutLayout(items, face) {
  // items: [{ ref, idx, comp, bbox }]
  const fontSize = 1.24;
  const pillH = 2.55;
  const badgeW = 2.65;
  const padX = 1.15;

  // Obstacles: all active component pad boxes (keep labels clear of pads!)
  const obstacles = items.map(it => ({
    x0: it.bbox.x0 - 0.9,
    y0: it.bbox.y0 - 0.9,
    x1: it.bbox.x1 + 0.9,
    y1: it.bbox.y1 + 0.9,
  }));

  const nodes = items.map(it => {
    const c = it.comp;
    const text = c.callout || c.ref;
    const w = Math.max(8.5, badgeW + measureTextMm(text, fontSize) + padX * 2);
    const h = pillH;
    const ax = it.bbox.cx;
    const ay = it.bbox.cy;

    // Smart initial anchor direction to spread clustered groups cleanly outward (compact & zero-crossing)
    let tx = ax, ty = ay - 4.8;
    if (c.cat === 'controller') {
      tx = ax - 2.0; ty = it.bbox.y0 - 4.5;
    } else if (c.cat === 'display_header') {
      tx = it.bbox.x0 - w / 2 - 3.6; ty = ay - 11.5;
    } else if (c.cat === 'choc_hotswap') {
      tx = ax; ty = it.bbox.y0 - 5.2;
    } else if (c.cat === 'flash_ic') {
      tx = ax - 1.5; ty = it.bbox.y0 - 4.2;
    } else if (c.ref === 'SW2') {
      tx = ax - 5.8; ty = it.bbox.y0 - 4.6;
    } else if (c.ref === 'SW3') {
      tx = ax + 6.4; ty = it.bbox.y0 - 4.6;
    } else if (c.ref === 'SW4') {
      tx = ax; ty = it.bbox.y1 + 4.4;
    } else if (c.ref === 'JP_BAT_RAW') {
      tx = ax + 9.5; ty = ay + 1.0;
    } else if (c.ref === 'PAD_MCU_BPLUS') {
      tx = ax + 11.5; ty = ay - 1.2;
    } else if (ay < 13.5) {
      // Top band (Q_RGB / R_RGB_PU / R_RGB_DIN / C5 / LED8 / LED9 / LED1 / RSW1 / CN1)
      if (ax < 10.5) { tx = -2.2 - w * 0.12; ty = ay - 2.6; }
      else if (ax > 44.0) { tx = 55.5 + w * 0.12; ty = ay - 2.6; }
      else {
        const stagger = (it.idx % 2 === 1) ? -5.6 : -2.8;
        tx = ax + ((ax - 27) * 0.36);
        ty = it.bbox.y0 + stagger;
      }
    } else if (ay > 42.0) {
      // Bottom chin band (LED3..6)
      if (ax < 11.0) { tx = -2.5; ty = ay + 4.4; }
      else if (ax > 43.0) { tx = 55.5; ty = ay + 4.4; }
      else {
        const stagger = (it.idx % 2 === 1) ? 5.2 : 8.2;
        tx = ax + ((ax - 27) * 0.32);
        ty = it.bbox.y1 + stagger;
      }
    } else if (ax < 16.5) {
      // Left corridor (C3, C4, R_FL_CS, R_BL1, R_BL2, SW_PWR, LED7)
      tx = -2.6 - (w * 0.10);
      ty = ay + ((ay - 25) * 0.24);
    } else if (c.ref === 'C1' || c.ref === 'C2') {
      // Keep C1/C2 pills tightly framed near right side so Step 01 never clips on right edge!
      tx = ax + 7.2;
      ty = c.ref === 'C2' ? (ay - 2.2) : (ay + 3.2);
    } else if (ax > 36.0) {
      // Right corridor (LED2)
      tx = 54.5 + (w * 0.10);
      ty = ay + ((ay - 30) * 0.28);
    } else {
      // Center-lower (C6, R_LED_EXP, JP_BAT_RAW, PAD_B+, PAD_B-)
      tx = ax + ((ax - 27) * 0.45);
      ty = ay + (ay < 30 ? -4.8 : 5.4);
    }

    return {
      ref: it.ref,
      idx: it.idx,
      comp: c,
      text,
      ax, ay,
      bx0: it.bbox.x0, by0: it.bbox.y0, bx1: it.bbox.x1, by1: it.bbox.y1,
      x: tx, y: ty,
      prefX: tx, prefY: ty,
      w, h,
    };
  });

  // 55-iteration AABB collision relaxation (callout vs callout + callout vs active pads)
  const minXBound = -13.5, maxXBound = 66.5, minYBound = -9.5, maxYBound = 64.5;
  const gapX = 0.85, gapY = 0.78;
  for (let iter = 0; iter < 55; iter++) {
    // 1. Pairwise callout-callout separation
    for (let i = 0; i < nodes.length; i++) {
      for (let j = i + 1; j < nodes.length; j++) {
        const a = nodes[i], b = nodes[j];
        const dx = b.x - a.x;
        const dy = b.y - a.y;
        const ovX = (a.w + b.w) / 2 + gapX - Math.abs(dx);
        const ovY = (a.h + b.h) / 2 + gapY - Math.abs(dy);
        if (ovX > 0 && ovY > 0) {
          if (ovY <= ovX * 0.95) {
            const dir = dy === 0 ? (i < j ? 1 : -1) : Math.sign(dy);
            const push = ovY * 0.54;
            a.y -= dir * push;
            b.y += dir * push;
          } else {
            const dir = dx === 0 ? (i < j ? 1 : -1) : Math.sign(dx);
            const push = ovX * 0.54;
            a.x -= dir * push;
            b.x += dir * push;
          }
        }
      }
    }
    // 2. Keep callouts clear of all active pad boxes
    for (const n of nodes) {
      for (const ob of obstacles) {
        const ocx = (ob.x0 + ob.x1) / 2, ocy = (ob.y0 + ob.y1) / 2;
        const ohw = (ob.x1 - ob.x0) / 2, ohh = (ob.y1 - ob.y0) / 2;
        const dx = n.x - ocx, dy = n.y - ocy;
        const ovX = n.w / 2 + ohw + 0.45 - Math.abs(dx);
        const ovY = n.h / 2 + ohh + 0.45 - Math.abs(dy);
        if (ovX > 0 && ovY > 0) {
          if (ovY <= ovX) n.y += (dy >= 0 ? 1 : -1) * (ovY + 0.12);
          else n.x += (dx >= 0 ? 1 : -1) * (ovX + 0.12);
        }
      }
      // Gentle elastic pull toward preferred position during early iterations; final 12 iters are strict hard separation
      if (iter < 43) {
        n.x += (n.prefX - n.x) * 0.04;
        n.y += (n.prefY - n.y) * 0.04;
      }
      n.x = Math.max(minXBound + n.w / 2, Math.min(maxXBound - n.w / 2, n.x));
      n.y = Math.max(minYBound + n.h / 2, Math.min(maxYBound - n.h / 2, n.y));
    }
  }
  return { nodes, fontSize, badgeW };
}

// ---------------------------------------------------------------------------
// 13-Pin ProMicro Ghost Overhang + ▲ BOOST Overlay (Step 07 / U1 Focus)
// ---------------------------------------------------------------------------
function renderProMicro13PinOverlay(face) {
  const u1 = compByRef['U1'];
  if (!u1) return '';
  const p1 = u1.pads.find(p => p.n === '1');
  const p24 = u1.pads.find(p => p.n === '24');
  const p22 = u1.pads.find(p => p.n === '22'); // RST
  const p21 = u1.pads.find(p => p.n === '21'); // VCC
  const p12 = u1.pads.find(p => p.n === '12');
  if (!p1 || !p24) return '';

  const [p1x, p1y] = toViewXY(p1.x, p1.y, face);     // B.Cu: (50.92, 13.38)
  const [p24x, p24y] = toViewXY(p24.x, p24.y, face); // B.Cu: (50.92, 28.62)
  const [p12x] = p12 ? toViewXY(p12.x, p12.y, face) : [22.98];
  const [rstX, rstY] = p22 ? toViewXY(p22.x, p22.y, face) : [45.84, 28.62];
  const [vccX] = p21 ? toViewXY(p21.x, p21.y, face) : [43.30];

  const isBot = face === 'B.Cu';
  // Extra 13th pin pair (hole #1: B- beside 006 / B+ beside RAW) is 2.54 mm closer to USB-C edge!
  const ohDir = isBot ? 1 : -1;
  const ohX = p1x + ohDir * 2.54; // B.Cu: 53.46; F.Cu: 0.54
  const midY = (p1y + p24y) / 2;  // 21.00
  const antX = isBot ? (p12x - 2.6) : (p12x + 0.6);
  const boostX = (rstX + vccX) / 2;

  let out = `<g id="u1OverhangOverlay" pointer-events="none">`;

  // Ghost 13-pin ProMicro outline (33.00 x 17.78 mm)
  const ghostLeft = isBot ? (p12x - 2.4) : (ohX - 1.35);
  out += `<rect x="${ghostLeft.toFixed(2)}" y="${(midY - 8.89).toFixed(2)}" width="33.00" height="17.78" rx="0.8"
    fill="rgba(56,189,248,0.06)" stroke="#38bdf8" stroke-width="0.28" stroke-dasharray="1.4 0.7"/>`;

  // Pink antenna region marker on inner end (LEFT in B.Cu, RIGHT in F.Cu)
  out += `<rect x="${antX.toFixed(2)}" y="${(midY - 5.2).toFixed(2)}" width="2.2" height="10.4" rx="0.35"
    fill="rgba(244,114,182,0.22)" stroke="#f472b6" stroke-width="0.25" stroke-dasharray="0.9 0.5"/>
    <text x="${(antX + 1.1).toFixed(2)}" y="${(midY + 0.4).toFixed(2)}" transform="rotate(-90 ${(antX + 1.1).toFixed(2)} ${(midY + 0.4).toFixed(2)})"
      fill="#fbcfe8" font-family="sans-serif" font-size="1.25" font-weight="700" text-anchor="middle">粉色天线</text>`;

  // USB-C ghost port marker at board edge
  const usbGhostX = isBot ? 52.0 : -2.6;
  out += `<rect x="${usbGhostX.toFixed(2)}" y="${(midY - 3.9).toFixed(2)}" width="4.6" height="7.8" rx="0.55"
    fill="rgba(148,163,184,0.22)" stroke="#cbd5e1" stroke-width="0.26" stroke-dasharray="1.0 0.5"/>
    <text x="${(usbGhostX + 2.3).toFixed(2)}" y="${(midY + 0.45).toFixed(2)}" fill="#f8fafc" font-family="monospace" font-size="1.15" font-weight="700" text-anchor="middle">USB-C</text>`;

  // Dashed crimson overhang box for 13th pin pair (Hole #1: B- & B+)
  out += `<rect x="${(ohX - 1.32).toFixed(2)}" y="${(p1y - 1.55).toFixed(2)}" width="2.64" height="${(p24y - p1y + 3.1).toFixed(2)}" rx="0.55"
    fill="rgba(239,68,68,0.18)" stroke="#f87171" stroke-width="0.32" stroke-dasharray="0.9 0.5"/>`;

  // Ghost holes B- (top) and B+ (bottom) with X mark
  for (const [gy, lbl] of [[p1y, 'B-'], [p24y, 'B+']]) {
    out += `<circle cx="${ohX.toFixed(2)}" cy="${gy.toFixed(2)}" r="0.95" fill="rgba(15,17,22,0.88)" stroke="#ef4444" stroke-width="0.3" stroke-dasharray="0.55 0.35"/>
      <line x1="${(ohX - 0.5).toFixed(2)}" y1="${(gy - 0.5).toFixed(2)}" x2="${(ohX + 0.5).toFixed(2)}" y2="${(gy + 0.5).toFixed(2)}" stroke="#fca5a5" stroke-width="0.28"/>
      <line x1="${(ohX + 0.5).toFixed(2)}" y1="${(gy - 0.5).toFixed(2)}" x2="${(ohX - 0.5).toFixed(2)}" y2="${(gy + 0.5).toFixed(2)}" stroke="#fca5a5" stroke-width="0.28"/>`;
    const lx = isBot ? (ohX + 2.45) : (ohX - 2.45);
    out += `<rect x="${(lx - 1.55).toFixed(2)}" y="${(gy - 1.05).toFixed(2)}" width="3.1" height="2.1" rx="0.4" fill="rgba(127,29,29,0.95)" stroke="#f87171" stroke-width="0.18"/>
      <text x="${lx.toFixed(2)}" y="${(gy + 0.45).toFixed(2)}" fill="#fecaca" font-family="monospace" font-size="1.25" font-weight="700" text-anchor="middle">${lbl}</text>`;
  }

  // Exact alignment pin chips for Pin 1 (006) & Pin 24 (RAW) — shifted left of ohX so red overhang leader never crosses them!
  const chipShift = isBot ? -3.8 : 3.8;
  const chip1X = p1x + chipShift;
  const chip24X = p24x + chipShift;
  out += `<polyline points="${p1x.toFixed(2)},${(p1y - 1.05).toFixed(2)} ${p1x.toFixed(2)},${(p1y - 2.55).toFixed(2)} ${chip1X.toFixed(2)},${(p1y - 2.55).toFixed(2)}" fill="none" stroke="#22c55e" stroke-width="0.22"/>
    <rect x="${(chip1X - 4.3).toFixed(2)}" y="${(p1y - 3.6).toFixed(2)}" width="8.6" height="2.0" rx="0.4" fill="rgba(12,18,28,0.96)" stroke="#22c55e" stroke-width="0.2"/>
    <text x="${chip1X.toFixed(2)}" y="${(p1y - 2.15).toFixed(2)}" fill="#86efac" font-family="monospace" font-size="1.12" font-weight="700" text-anchor="middle">006↔Pin1</text>
    <polyline points="${p24x.toFixed(2)},${(p24y + 1.05).toFixed(2)} ${p24x.toFixed(2)},${(p24y + 2.55).toFixed(2)} ${chip24X.toFixed(2)},${(p24y + 2.55).toFixed(2)}" fill="none" stroke="#22c55e" stroke-width="0.22"/>
    <rect x="${(chip24X - 4.5).toFixed(2)}" y="${(p24y + 1.55).toFixed(2)}" width="9.0" height="2.0" rx="0.4" fill="rgba(12,18,28,0.96)" stroke="#22c55e" stroke-width="0.2"/>
    <text x="${chip24X.toFixed(2)}" y="${(p24y + 3.0).toFixed(2)}" fill="#86efac" font-family="monospace" font-size="1.12" font-weight="700" text-anchor="middle">RAW↔Pin24</text>`;

  // Prominent banner calling out the 13th pin pair B-/B+ overhang (clean vertical leader from ohX, zero text collision!)
  const ovBannerX = isBot ? 43.5 : 14.5;
  const ovBannerY = 5.2;
  out += `<path d="M${ohX.toFixed(2)},${(p1y - 1.55).toFixed(2)} L${ohX.toFixed(2)},${(ovBannerY + 2.1).toFixed(2)} L${ovBannerX.toFixed(2)},${(ovBannerY + 2.1).toFixed(2)}"
    fill="none" stroke="#090b0f" stroke-width="0.65" stroke-linejoin="round"/>
    <path d="M${ohX.toFixed(2)},${(p1y - 1.55).toFixed(2)} L${ohX.toFixed(2)},${(ovBannerY + 2.1).toFixed(2)} L${ovBannerX.toFixed(2)},${(ovBannerY + 2.1).toFixed(2)}"
    fill="none" stroke="#f87171" stroke-width="0.28" stroke-linejoin="round"/>
    <g filter="url(#calloutShadow)">
      <rect x="${(ovBannerX - 14.2).toFixed(2)}" y="${(ovBannerY - 2.1).toFixed(2)}" width="28.4" height="4.2" rx="0.65"
        fill="rgba(127,29,29,0.96)" stroke="#f87171" stroke-width="0.26"/>
      <text x="${ovBannerX.toFixed(2)}" y="${(ovBannerY - 0.15).toFixed(2)}" fill="#fef2f2" font-family="sans-serif" font-size="1.36" font-weight="700" text-anchor="middle">✕ 第 1 对孔 B-/B+ 悬空不焊排针</text>
      <text x="${ovBannerX.toFixed(2)}" y="${(ovBannerY + 1.45).toFixed(2)}" fill="#fecaca" font-family="sans-serif" font-size="1.05" text-anchor="middle">只切 2×12P 焊第 2～13 孔 (芯片朝你·Type-C朝右)</text>
    </g>`;

  // Prominent ▲ BOOST 300mA Pre-Solder Callout anchored to RST / VCC pins (B.Cu only)
  if (isBot) {
    const boostBannerX = 36.8;
    const boostBannerY = 36.8;
    const isBoostFocus = state.virtualFocus === 'boost';
    out += `<circle cx="${boostX.toFixed(2)}" cy="${(rstY - 2.6).toFixed(2)}" r="${isBoostFocus ? '2.2' : '1.45'}"
        fill="rgba(16,185,129,0.28)" stroke="#34d399" stroke-width="${isBoostFocus ? '0.45' : '0.3'}" class="active-halo"/>
      <path d="M${boostX.toFixed(2)},${(rstY - 1.1).toFixed(2)} L${boostX.toFixed(2)},${(boostBannerY - 2.2).toFixed(2)} L${boostBannerX.toFixed(2)},${(boostBannerY - 2.2).toFixed(2)}"
        fill="none" stroke="#090b0f" stroke-width="0.65"/>
      <path d="M${boostX.toFixed(2)},${(rstY - 1.1).toFixed(2)} L${boostX.toFixed(2)},${(boostBannerY - 2.2).toFixed(2)} L${boostBannerX.toFixed(2)},${(boostBannerY - 2.2).toFixed(2)}"
        fill="none" stroke="#34d399" stroke-width="0.30"/>
      <g filter="url(#calloutShadow)">
        <rect x="${(boostBannerX - 15.6).toFixed(2)}" y="${(boostBannerY - 2.15).toFixed(2)}" width="31.2" height="4.4" rx="0.68"
          fill="rgba(6,78,59,0.97)" stroke="${isBoostFocus ? '#fde047' : '#34d399'}" stroke-width="${isBoostFocus ? '0.38' : '0.26'}"/>
        <text x="${boostBannerX.toFixed(2)}" y="${(boostBannerY - 0.15).toFixed(2)}" fill="#ecfdf5" font-family="sans-serif" font-size="1.34" font-weight="700" text-anchor="middle">⚡ 焊前先短接主控背面 ▲ BOOST → 300mA</text>
        <text x="${boostBannerX.toFixed(2)}" y="${(boostBannerY + 1.50).toFixed(2)}" fill="#a7f3d0" font-family="sans-serif" font-size="1.02" text-anchor="middle">位于主控背面 RST/VCC 旁 · 焊上载板后将被挡住!</text>
      </g>`;
  }

  out += `</g>`;
  return out;
}

// ---------------------------------------------------------------------------
// Main SVG PCB Renderer (Matte-Black + Spotlight + Reticle + Smart Callouts)
// ---------------------------------------------------------------------------
function renderPCB() {
  const steps = getSteps();
  const curStep = steps[state.stepIdx];
  const face = state.viewFace;
  const W = PCB.width_mm;
  const H = PCB.height_mm;
  const cx = W / 2, cy = H / 2;
  const activeList = getActiveRefs(curStep);
  const activeSet = new Set(activeList);
  const curBatch = (curStep.batches && curStep.batches[state.batchIdx]) || null;
  const focusRef = state.hoverRef || state.selectedRef;

  let svg = '';

  // 1. Real Matte-Black ENIG PCB Image (or dark matte vector fallback)
  if (state.realPcb) {
    svg += `<rect x="0.8" y="1.2" width="${W}" height="${H}" rx="${PCB.corner_r}" fill="#020305" opacity="0.78"/>`;
    svg += `<clipPath id="boardClip"><rect x="0" y="0" width="${W}" height="${H}" rx="${PCB.corner_r}"/></clipPath>`;
    svg += `<image href="${REAL_PCB_IMG[face]}" x="0" y="0" width="${W}" height="${H}" clip-path="url(#boardClip)" preserveAspectRatio="none"/>`;
    if (state.xray) {
      const oppFace = face === 'F.Cu' ? 'B.Cu' : 'F.Cu';
      svg += `<g transform="translate(${W} 0) scale(-1 1)" opacity="0.34" style="mix-blend-mode:screen;" clip-path="url(#boardClip)">
        <image href="${REAL_PCB_IMG[oppFace]}" x="0" y="0" width="${W}" height="${H}" preserveAspectRatio="none"/>
      </g>`;
    }
    svg += `<rect x="0" y="0" width="${W}" height="${H}" rx="${PCB.corner_r}" fill="none" stroke="#475569" stroke-width="0.28"/>`;
  } else {
    svg += `<rect x="0" y="0" width="${W}" height="${H}" rx="${PCB.corner_r}" fill="url(#pcbMatteGrad)" stroke="#4d576a" stroke-width="0.45"/>`;
    for (const mh of PCB.mounting_holes) {
      const [vx, vy] = toViewXY(mh.x, mh.y, face);
      svg += `<circle cx="${vx.toFixed(2)}" cy="${vy.toFixed(2)}" r="1.85" fill="#d4a84f"/>`;
      svg += `<circle cx="${vx.toFixed(2)}" cy="${vy.toFixed(2)}" r="${(mh.drill / 2).toFixed(2)}" fill="#090b0f"/>`;
    }
  }

  // 2. Spotlight Dimming Veil (subtly darkens inactive PCB so current-step gold pads pop!)
  const visibleActiveItems = [];
  let activeIdx = 0;
  for (const r of activeList) {
    const c = compByRef[r];
    if (!c) continue;
    const onThisFace = (c.side === 'top' && face === 'F.Cu') || (c.side === 'bottom' && face === 'B.Cu') ||
      c.cat === 'controller' || c.cat === 'display_header' || (c.cat === 'choc_hotswap' && curStep.id === 'lcd_final');
    if (!onThisFace) continue;
    activeIdx++;
    visibleActiveItems.push({ ref: r, idx: activeIdx, comp: c, bbox: getCompViewBBox(c, face) });
  }

  if (state.spotlight && (visibleActiveItems.length > 0 || focusRef)) {
    const veilAlpha = focusRef ? 0.68 : 0.56;
    let holes = '';
    for (const it of visibleActiveItems) {
      const isFoc = focusRef && focusRef === it.ref;
      const holeFill = focusRef ? (isFoc ? '#000000' : '#7a7a7a') : '#000000';
      const pad = it.comp.cat === 'controller' ? 2.4 : 1.7;
      holes += `<rect x="${(it.bbox.x0 - pad).toFixed(2)}" y="${(it.bbox.y0 - pad).toFixed(2)}"
        width="${(it.bbox.x1 - it.bbox.x0 + pad * 2).toFixed(2)}" height="${(it.bbox.y1 - it.bbox.y0 + pad * 2).toFixed(2)}"
        rx="1.2" fill="${holeFill}"/>`;
    }
    if (focusRef && !activeSet.has(focusRef) && compByRef[focusRef]) {
      const fb = getCompViewBBox(compByRef[focusRef], face);
      holes += `<rect x="${(fb.x0 - 2.0).toFixed(2)}" y="${(fb.y0 - 2.0).toFixed(2)}"
        width="${(fb.x1 - fb.x0 + 4.0).toFixed(2)}" height="${(fb.y1 - fb.y0 + 4.0).toFixed(2)}"
        rx="1.2" fill="#000000"/>`;
    }
    svg += `<mask id="spotlightMask"><rect x="-2" y="-2" width="${W + 4}" height="${H + 4}" fill="#ffffff"/>${holes}</mask>`;
    svg += `<rect x="0" y="0" width="${W}" height="${H}" rx="${PCB.corner_r}" fill="#05070b" opacity="${veilAlpha}" mask="url(#spotlightMask)" pointer-events="none"/>`;
  }

  // 3. Unmistakable 4-Edge Orientation Compass Labels (so user NEVER solders mirrored!)
  const isTop = face === 'F.Cu';
  const topCompass = '↑ 屏幕顶边 (LED8 · LED9 · LED1)';
  const botCompass = '↓ 底边 M2 螺丝孔 (MH1 · MH2)';
  const leftCompass = isTop ? '← USB-C 边 (左侧槽口)' : '← 开关 SW_PWR / 复位 RSW1 边';
  const rightCompass = isTop ? 'J_LCD 8P 排针 / 开关边 →' : 'USB-C 边 (主控 Type-C 出口) →';
  const usbAccent = '#fcd34d';
  const normAccent = '#94a3b8';

  svg += `<g pointer-events="none" opacity="0.92">
    <text x="${cx.toFixed(2)}" y="-11.4" fill="#7dd3fc" font-family="sans-serif" font-size="1.75" text-anchor="middle" font-weight="700">${topCompass}</text>
    <text x="${cx.toFixed(2)}" y="${(H + 11.4).toFixed(2)}" fill="${normAccent}" font-family="sans-serif" font-size="1.65" text-anchor="middle" font-weight="600">${botCompass}</text>
    <text x="-17.1" y="${cy.toFixed(2)}" transform="rotate(-90 -17.1 ${cy.toFixed(2)})" fill="${isTop ? usbAccent : normAccent}" font-family="sans-serif" font-size="1.65" text-anchor="middle" font-weight="700">${leftCompass}</text>
    <text x="${(W + 17.1).toFixed(2)}" y="${cy.toFixed(2)}" transform="rotate(90 ${(W + 17.1).toFixed(2)} ${cy.toFixed(2)})" fill="${isTop ? normAccent : usbAccent}" font-family="sans-serif" font-size="1.65" text-anchor="middle" font-weight="700">${rightCompass}</text>
  </g>`;

  // 4. Live Soldered Physical Component Overlay Layer (Z-ordered)
  if (state.showSoldered) {
    const zOrd = {
      solder_jumper: 1, resistor: 2, resistor_exp: 2, capacitor: 2, mosfet: 2,
      rgb_led: 3, flash_ic: 4, power_switch: 5, reset_switch: 5,
      battery_connector: 5, choc_hotswap: 6, exp_header: 6, tact_front: 6,
      controller: 7, display_header: 8,
    };
    const ordered = [...PCB.components].sort((a, b) => (zOrd[a.cat] || 9) - (zOrd[b.cat] || 9));
    let phys = '';
    for (const c of ordered) {
      phys += renderSolderedPhysical(c, face, state.doneSteps);
    }
    svg += `<g id="solderedPhysicalLayer">${phys}</g>`;
  }

  // 5. Optional Kapton guide overlay when inspecting Front U1 trim batch
  if (curBatch && curBatch.showKaptonGuide && face === 'F.Cu' && !state.doneSteps['promicro']) {
    const u1 = compByRef['U1'];
    const vpts = u1.pads.map(p => toViewXY(p.x, p.y, face));
    const minX = Math.min(...vpts.map(v => v[0])), maxX = Math.max(...vpts.map(v => v[0]));
    const minY = Math.min(...vpts.map(v => v[1])), maxY = Math.max(...vpts.map(v => v[1]));
    svg += `<g pointer-events="none">
      <rect x="${(minX - 1.8).toFixed(2)}" y="${(minY - 1.8).toFixed(2)}" width="${(maxX - minX + 3.6).toFixed(2)}" height="3.6" rx="0.5" fill="rgba(245,158,11,0.3)" stroke="#f59e0b" stroke-width="0.34" stroke-dasharray="1.2 0.7"/>
      <rect x="${(minX - 1.8).toFixed(2)}" y="${(maxY - 1.8).toFixed(2)}" width="${(maxX - minX + 3.6).toFixed(2)}" height="3.6" rx="0.5" fill="rgba(245,158,11,0.3)" stroke="#f59e0b" stroke-width="0.34" stroke-dasharray="1.2 0.7"/>
      <rect x="${((minX + maxX)/2 - 13.0).toFixed(2)}" y="${((minY + maxY)/2 - 1.9).toFixed(2)}" width="26.0" height="3.8" rx="0.7" fill="rgba(127,29,29,0.95)" stroke="#ef4444" stroke-width="0.26"/>
      <text x="${((minX + maxX)/2).toFixed(2)}" y="${((minY + maxY)/2 + 0.65).toFixed(2)}" fill="#fee2e2" font-family="sans-serif" font-size="1.65" font-weight="700" text-anchor="middle">24 针齐根剪 ≤0.7mm + 贴 Kapton</text>
    </g>`;
  }

  // 6. 13-Pin ProMicro Ghost Overhang + ▲ BOOST Overlay on Step 07 (or U1 focus)
  if ((curStep.id === 'promicro' || state.selectedRef === 'U1' || state.virtualFocus === 'boost' || state.virtualFocus === 'bplus')
      && !(curBatch && curBatch.showKaptonGuide)) {
    svg += renderProMicro13PinOverlay(face);
  }

  // 7. Interactive Component Pads, Halos, Pin-1 Polarity Arrows & Target Reticle
  for (const c of PCB.components) {
    const pop = isPopulated(c);
    const isAct = activeSet.has(c.ref);
    const isSel = state.selectedRef === c.ref;
    const isHov = state.hoverRef === c.ref;
    const isDone = isStepDoneForRef(c.ref, steps);
    const [cxv, cyv] = toViewXY(c.x, c.y, face);

    const visiblePads = c.pads.filter(p => p.l === 'Multi' || p.l === face || (!state.realPcb && state.xray));
    let padSvg = '';
    let pin1Svg = '';

    for (const p of visiblePads) {
      const isOpp = (p.l !== 'Multi' && p.l !== face);
      const [px, py] = toViewXY(p.x, p.y, face);
      if (p.t === 'np_thru_hole') {
        if (!state.realPcb) {
          padSvg += `<circle cx="${px.toFixed(2)}" cy="${py.toFixed(2)}" r="${(p.d / 2).toFixed(2)}" fill="#090b0f" stroke="#475569" stroke-width="0.16"/>`;
        }
        continue;
      }

      const isPolarityPin =
        ((c.cat === 'flash_ic' || c.cat === 'battery_connector' || c.cat === 'power_switch' || c.cat === 'display_header' || c.cat === 'rgb_led' || c.cat === 'mosfet') && p.n === '1') ||
        (c.cat === 'controller' && (p.n === '1' || p.n === '24'));

      if (state.realPcb) {
        const hideDone = isDone && state.showSoldered && !isSel && !isHov && !isAct;
        if (isOpp || hideDone || (!isAct && !isSel && !isHov && (!isDone || state.showSoldered))) continue;
        const strokeCol = (isSel || isHov)
          ? (isPolarityPin ? '#f87171' : '#38bdf8')
          : (isAct ? (isPolarityPin ? '#ef4444' : '#f59e0b') : '#22c55e');
        const fillCol = (isSel || isHov)
          ? (isPolarityPin ? 'rgba(239,68,68,0.42)' : 'rgba(56,189,248,0.34)')
          : (isAct ? (isPolarityPin ? 'rgba(239,68,68,0.36)' : 'rgba(245,158,11,0.28)') : 'rgba(34,197,94,0.16)');
        if (p.t === 'thru_hole' || p.sh === 'ELLIPSE') {
          padSvg += `<ellipse cx="${px.toFixed(2)}" cy="${py.toFixed(2)}" rx="${(p.w/2 + 0.16).toFixed(2)}" ry="${(p.h/2 + 0.16).toFixed(2)}" fill="${fillCol}" stroke="${strokeCol}" stroke-width="${(isAct || isSel || isHov) ? '0.32' : '0.20'}"/>`;
        } else {
          padSvg += `<rect x="${(px - p.w/2 - 0.14).toFixed(2)}" y="${(py - p.h/2 - 0.14).toFixed(2)}" width="${(p.w + 0.28).toFixed(2)}" height="${(p.h + 0.28).toFixed(2)}" rx="0.18" fill="${fillCol}" stroke="${strokeCol}" stroke-width="${(isAct || isSel || isHov) ? '0.32' : '0.18'}"/>`;
        }

        // Pin-1 Polarity Ring + Arrow Dot
        if ((isAct || isSel || isHov) && isPolarityPin) {
          const rRing = c.cat === 'rgb_led' ? 0.68 : 1.15;
          pin1Svg += `<circle cx="${px.toFixed(2)}" cy="${py.toFixed(2)}" r="${rRing}" fill="none" stroke="#ef4444" stroke-width="0.36"/>`;
          if (c.cat !== 'controller') {
            const dx = px - cxv, dy = py - cyv;
            const len = Math.hypot(dx, dy) || 1;
            const ux = dx / len, uy = dy / len;
            const tipX = px + ux * (rRing + 0.25), tipY = py + uy * (rRing + 0.25);
            const tailX = px + ux * (rRing + 1.55), tailY = py + uy * (rRing + 1.55);
            pin1Svg += `<line x1="${tailX.toFixed(2)}" y1="${tailY.toFixed(2)}" x2="${tipX.toFixed(2)}" y2="${tipY.toFixed(2)}" stroke="#ef4444" stroke-width="0.34" stroke-linecap="round"/>
              <circle cx="${px.toFixed(2)}" cy="${py.toFixed(2)}" r="0.30" fill="#fef2f2"/>`;
          }
        }

        // De-overlapped pad net labels are rendered cleanly per-component below
        continue;
      }

      // Vector mode
      let fill = '#d4a84f', op = isOpp ? 0.18 : (pop ? 0.82 : 0.24);
      if (isDone && !isOpp) { fill = '#22c55e'; op = 0.78; }
      if (isAct && !isOpp) { fill = isPolarityPin ? '#ef4444' : '#f59e0b'; op = 1.0; }
      if ((isSel || isHov) && !isOpp) { fill = isPolarityPin ? '#f87171' : '#38bdf8'; op = 1.0; }
      if (p.t === 'thru_hole') {
        padSvg += `<ellipse cx="${px.toFixed(2)}" cy="${py.toFixed(2)}" rx="${(p.w/2).toFixed(2)}" ry="${(p.h/2).toFixed(2)}" fill="${fill}" opacity="${op}"/>`;
        padSvg += `<circle cx="${px.toFixed(2)}" cy="${py.toFixed(2)}" r="${(p.d/2).toFixed(2)}" fill="#090b0f"/>`;
      } else {
        padSvg += `<rect x="${(px - p.w/2).toFixed(2)}" y="${(py - p.h/2).toFixed(2)}" width="${p.w.toFixed(2)}" height="${p.h.toFixed(2)}" rx="0.15" fill="${fill}" opacity="${op}"/>`;
      }
    }

    // Highlight Halo + Target Reticle
    let haloSvg = '';
    const onThisFace = (c.side === 'top' && face === 'F.Cu') || (c.side === 'bottom' && face === 'B.Cu') ||
      c.cat === 'controller' || c.cat === 'display_header' || (c.cat === 'choc_hotswap' && curStep.id === 'lcd_final');
    if ((isAct || isSel || isHov) && onThisFace) {
      const bb = getCompViewBBox(c, face);
      const pad = c.cat === 'controller' ? 1.4 : 0.85;
      const x0 = bb.x0 - pad, y0 = bb.y0 - pad, bw = (bb.x1 - bb.x0) + pad * 2, bh = (bb.y1 - bb.y0) + pad * 2;
      const strokeC = (isSel || isHov) ? '#38bdf8' : '#f59e0b';
      const cls = isAct && !isSel && !isHov ? 'class="active-halo"' : '';
      haloSvg += `<rect ${cls} x="${x0.toFixed(2)}" y="${y0.toFixed(2)}" width="${bw.toFixed(2)}" height="${bh.toFixed(2)}" rx="0.7"
        fill="none" stroke="${strokeC}" stroke-width="${(isSel || isHov) ? '0.42' : '0.36'}" stroke-dasharray="1.3 0.65"/>`;

      // Animated Precision Corner-Bracket Target Reticle when clicked/selected or hovered!
      if (isSel || isHov) {
        const m = 1.05;
        const rx0 = x0 - m, ry0 = y0 - m, rx1 = x0 + bw + m, ry1 = y0 + bh + m;
        const arm = Math.min(2.4, Math.max(1.1, Math.min(bw, bh) * 0.35));
        haloSvg += `<g class="reticle-anim" pointer-events="none" stroke="#38bdf8" stroke-width="0.44" fill="none" stroke-linecap="round">
          <path d="M${rx0.toFixed(2)},${(ry0 + arm).toFixed(2)} L${rx0.toFixed(2)},${ry0.toFixed(2)} L${(rx0 + arm).toFixed(2)},${ry0.toFixed(2)}"/>
          <path d="M${(rx1 - arm).toFixed(2)},${ry0.toFixed(2)} L${rx1.toFixed(2)},${ry0.toFixed(2)} L${rx1.toFixed(2)},${(ry0 + arm).toFixed(2)}"/>
          <path d="M${rx0.toFixed(2)},${(ry1 - arm).toFixed(2)} L${rx0.toFixed(2)},${ry1.toFixed(2)} L${(rx0 + arm).toFixed(2)},${ry1.toFixed(2)}"/>
          <path d="M${(rx1 - arm).toFixed(2)},${ry1.toFixed(2)} L${rx1.toFixed(2)},${ry1.toFixed(2)} L${rx1.toFixed(2)},${(ry1 - arm).toFixed(2)}"/>
        </g>`;
      }
    }

    // De-overlapped pad net labels when this exact component is clicked/selected (excluding dense 24-pin U1)
    let padNetSvg = '';
    if (isSel && onThisFace && c.cat !== 'controller' && c.pads.length <= 10) {
      const leftLabels = [], rightLabels = [];
      for (const p of visiblePads) {
        if (p.t === 'np_thru_hole' || !p.net) continue;
        // Skip redundant mechanical GND anchor tabs on SW_PWR (pins 4..7) & CN1 (pins 3..4) to prevent label stacking
        if (c.cat === 'power_switch' && parseInt(p.n, 10) >= 4) continue;
        if (c.cat === 'battery_connector' && parseInt(p.n, 10) >= 3) continue;
        const [px, py] = toViewXY(p.x, p.y, face);
        const isPol = ((c.cat === 'flash_ic' || c.cat === 'battery_connector' || c.cat === 'power_switch' || c.cat === 'display_header' || c.cat === 'rgb_led' || c.cat === 'mosfet') && p.n === '1');
        const extraGap = isPol ? 1.85 : 1.15;
        const lbl = `${p.n ? p.n + ':' : ''}${p.net}`;
        // For edge-mounted components near left edge (SW_PWR, RSW1), place all signal labels cleanly to the RIGHT
        const goRight = (cxv < 6.0) ? true : (cxv > PCB.width_mm - 6.0) ? false : (px >= cxv - 0.05);
        const item = {
          px, py,
          lx: goRight ? (px + p.w / 2 + extraGap) : (px - p.w / 2 - extraGap),
          ly: py + 0.32,
          anchor: goRight ? 'start' : 'end',
          lbl,
          col: isPol ? '#fca5a5' : '#e0f2fe',
        };
        if (goRight) rightLabels.push(item);
        else leftLabels.push(item);
      }
      // Enforce >= 1.75 mm vertical spacing within each side so adjacent pins never overlap
      for (const grp of [leftLabels, rightLabels]) {
        grp.sort((a, b) => a.ly - b.ly);
        for (let k = 1; k < grp.length; k++) {
          if (grp[k].ly - grp[k - 1].ly < 1.75) {
            grp[k].ly = grp[k - 1].ly + 1.75;
          }
        }
        for (const it of grp) {
          padNetSvg += `<text x="${it.lx.toFixed(2)}" y="${it.ly.toFixed(2)}" fill="${it.col}" stroke="#06080d" stroke-width="0.38" paint-order="stroke"
            font-family="monospace" font-size="0.96" font-weight="700" text-anchor="${it.anchor}" pointer-events="none">${it.lbl}</text>`;
        }
      }
    }

    const hitR = c.cat === 'controller' ? 9.5 : (c.cat === 'choc_hotswap' ? 7.2 : (c.cat === 'flash_ic' ? 4.4 : 2.7));
    svg += `<g class="comp-node" data-ref="${c.ref}" style="cursor:pointer"
      onclick="clickCanvasComponent('${c.ref}')"
      onmouseenter="hoverComponent('${c.ref}')"
      onmouseleave="unhoverComponent('${c.ref}')">
      ${haloSvg}${padSvg}${pin1Svg}${padNetSvg}
      <circle cx="${cxv.toFixed(2)}" cy="${cyv.toFixed(2)}" r="${hitR}" fill="transparent"/>
    </g>`;
  }

  // 8. Smart Non-Overlapping Numbered Leader-Line Callout Tags (leaders ALWAYS behind ALL pills!)
  // When a single component is clicked/zoomed (`state.selectedRef`), show ONLY one tight pill directly above its reticle
  // (preventing far-margin callouts from clipping at zoomed canvas edges!).
  const calloutItems = visibleActiveItems.filter(it => !(curStep.id === 'promicro' && it.ref === 'U1'));
  if (state.selectedRef && state.spotlight && !(curStep.id === 'promicro' && state.selectedRef === 'U1')) {
    const sc = compByRef[state.selectedRef];
    if (sc) {
      const bb = getCompViewBBox(sc, face);
      const found = visibleActiveItems.find(it => it.ref === sc.ref);
      const idxTxt = found ? `#${found.idx}` : (sc.side === 'top' ? '正' : '背');
      const text = sc.callout || sc.ref;
      const fontSize = 1.18, pillH = 2.4, badgeW = 2.55;
      const w = Math.max(8.2, badgeW + measureTextMm(text, fontSize) + 2.1);
      const py = bb.y0 > 8.0 ? (bb.y0 - 3.9) : (bb.y1 + 3.9);
      const px = Math.max(w / 2 - 4, Math.min(PCB.width_mm + 4 - w / 2, bb.cx));
      svg += `<g id="calloutPills" pointer-events="none">
        <line x1="${bb.cx.toFixed(2)}" y1="${(bb.y0 > 8.0 ? bb.y0 - 1.4 : bb.y1 + 1.4).toFixed(2)}" x2="${px.toFixed(2)}" y2="${(bb.y0 > 8.0 ? py + pillH/2 : py - pillH/2).toFixed(2)}" stroke="#38bdf8" stroke-width="0.28"/>
        <g transform="rotate(${(-state.rotDeg).toFixed(1)} ${px.toFixed(2)} ${py.toFixed(2)})" filter="url(#calloutShadow)">
          <rect x="${(px - w/2).toFixed(2)}" y="${(py - pillH/2).toFixed(2)}" width="${w.toFixed(2)}" height="${pillH.toFixed(2)}" rx="0.56" fill="rgba(11,24,38,0.97)" stroke="#38bdf8" stroke-width="0.28"/>
          <rect x="${(px - w/2 + 0.18).toFixed(2)}" y="${(py - pillH/2 + 0.18).toFixed(2)}" width="${badgeW.toFixed(2)}" height="${(pillH - 0.36).toFixed(2)}" rx="0.38" fill="#38bdf8"/>
          <text x="${(px - w/2 + 0.18 + badgeW/2).toFixed(2)}" y="${(py + 0.42).toFixed(2)}" fill="#08121c" font-family="monospace" font-size="1.12" font-weight="800" text-anchor="middle">${idxTxt}</text>
          <text x="${(px - w/2 + badgeW + 0.80).toFixed(2)}" y="${(py + 0.42).toFixed(2)}" fill="#e0f2fe" font-family="sans-serif" font-size="${fontSize}" font-weight="700" text-anchor="start">${text}</text>
        </g>
      </g>`;
    }
  } else if (calloutItems.length > 0 && state.spotlight) {
    const { nodes, fontSize, badgeW } = computeCalloutLayout(calloutItems, face);
    let leadersSvg = `<g id="calloutLeaders">`;
    let pillsSvg = `<g id="calloutPills">`;
    for (const n of nodes) {
      const isFoc = focusRef === n.ref;
      const isDimmed = focusRef && !isFoc;
      const accent = isFoc ? '#38bdf8' : '#f59e0b';
      const bgFill = isFoc ? 'rgba(11, 24, 38, 0.97)' : 'rgba(14, 17, 23, 0.96)';
      const badgeFill = isFoc ? '#38bdf8' : '#f59e0b';
      const textFill = isFoc ? '#e0f2fe' : '#fef3c7';

      const px = Math.max(n.x - n.w / 2, Math.min(n.x + n.w / 2, n.ax));
      const py = Math.max(n.y - n.h / 2, Math.min(n.y + n.h / 2, n.ay));
      const midX = Math.abs(n.x - n.ax) > Math.abs(n.y - n.ay) ? px : n.ax;
      const midY = Math.abs(n.x - n.ax) > Math.abs(n.y - n.ay) ? n.ay : py;
      const op = isDimmed ? '0.28' : '1.0';

      leadersSvg += `<g opacity="${op}" pointer-events="none">
        <polyline points="${n.ax.toFixed(2)},${n.ay.toFixed(2)} ${midX.toFixed(2)},${midY.toFixed(2)} ${px.toFixed(2)},${py.toFixed(2)}"
          fill="none" stroke="#06080c" stroke-width="0.62" stroke-linejoin="round" stroke-linecap="round"/>
        <polyline points="${n.ax.toFixed(2)},${n.ay.toFixed(2)} ${midX.toFixed(2)},${midY.toFixed(2)} ${px.toFixed(2)},${py.toFixed(2)}"
          fill="none" stroke="${accent}" stroke-width="${isFoc ? '0.34' : '0.24'}" stroke-linejoin="round" stroke-linecap="round"/>
        <circle cx="${n.ax.toFixed(2)}" cy="${n.ay.toFixed(2)}" r="0.45" fill="${accent}" stroke="#06080c" stroke-width="0.18"/>
      </g>`;

      pillsSvg += `<g class="callout-node" data-ref="${n.ref}" opacity="${op}" style="cursor:pointer"
        onclick="clickCanvasComponent('${n.ref}')"
        onmouseenter="hoverComponent('${n.ref}')"
        onmouseleave="unhoverComponent('${n.ref}')">
        <g transform="rotate(${(-state.rotDeg).toFixed(1)} ${n.x.toFixed(2)} ${n.y.toFixed(2)})" filter="url(#calloutShadow)">
          <rect x="${(n.x - n.w/2).toFixed(2)}" y="${(n.y - n.h/2).toFixed(2)}" width="${n.w.toFixed(2)}" height="${n.h.toFixed(2)}" rx="0.58"
            fill="${bgFill}" stroke="${accent}" stroke-width="${isFoc ? '0.32' : '0.20'}"/>
          <rect x="${(n.x - n.w/2 + 0.18).toFixed(2)}" y="${(n.y - n.h/2 + 0.18).toFixed(2)}" width="${badgeW.toFixed(2)}" height="${(n.h - 0.36).toFixed(2)}" rx="0.40"
            fill="${badgeFill}"/>
          <text x="${(n.x - n.w/2 + 0.18 + badgeW/2).toFixed(2)}" y="${(n.y + 0.44).toFixed(2)}" fill="#0b0f14"
            font-family="monospace" font-size="1.18" font-weight="800" text-anchor="middle">#${n.idx}</text>
          <text x="${(n.x - n.w/2 + badgeW + 0.85).toFixed(2)}" y="${(n.y + 0.44).toFixed(2)}" fill="${textFill}"
            font-family="sans-serif" font-size="${fontSize}" font-weight="700" text-anchor="start">${n.text}</text>
        </g>
      </g>`;
    }
    leadersSvg += `</g>`;
    pillsSvg += `</g>`;
    svg += leadersSvg + pillsSvg;
  }

  const boardGroup = document.getElementById('boardGroup');
  boardGroup.innerHTML = svg;
  boardGroup.setAttribute('transform', `rotate(${state.rotDeg} ${cx.toFixed(2)} ${cy.toFixed(2)})`);
  applyPanZoom();
}

function applyPanZoom() {
  document.getElementById('panZoomGroup').setAttribute(
    'transform',
    `translate(${state.panX.toFixed(2)} ${state.panY.toFixed(2)}) scale(${state.zoom.toFixed(3)})`
  );
}

// Smoothly compute pan & zoom to frame a list of component refs (including callout pills so nothing ever clips!)
function zoomToRefs(refs, opts = {}) {
  const face = state.viewFace;
  const boxes = [];
  const calloutInputs = [];
  let idx = 0;
  for (const r of refs) {
    const c = compByRef[r];
    if (!c) continue;
    const onFace = (c.side === 'top' && face === 'F.Cu') || (c.side === 'bottom' && face === 'B.Cu') ||
      c.cat === 'controller' || c.cat === 'display_header' || (c.cat === 'choc_hotswap' && face === 'F.Cu');
    if (!onFace && !opts.forceAll) continue;
    const bb = getCompViewBBox(c, face);
    boxes.push(bb);
    idx++;
    if (!(r === 'U1' && getSteps()[state.stepIdx].id === 'promicro')) {
      calloutInputs.push({ ref: r, idx, comp: c, bbox: bb });
    }
  }
  if (!boxes.length || opts.fullBoard) {
    state.zoom = 1.0;
    state.panX = 0;
    state.panY = 0;
    return;
  }
  let x0 = Infinity, y0 = Infinity, x1 = -Infinity, y1 = -Infinity;
  for (const b of boxes) {
    if (b.x0 < x0) x0 = b.x0;
    if (b.y0 < y0) y0 = b.y0;
    if (b.x1 > x1) x1 = b.x1;
    if (b.y1 > y1) y1 = b.y1;
  }
  const single = refs.length === 1 && opts.singleZoom;
  // Include actual placed callout pill extents in multi-part step zoom so ZERO pills ever clip at viewport edges!
  if (!single && state.spotlight && calloutInputs.length > 0) {
    const { nodes } = computeCalloutLayout(calloutInputs, face);
    for (const n of nodes) {
      x0 = Math.min(x0, n.x - n.w / 2);
      x1 = Math.max(x1, n.x + n.w / 2);
      y0 = Math.min(y0, n.y - n.h / 2);
      y1 = Math.max(y1, n.y + n.h / 2);
    }
  }
  // Extra space for 13P ghost + B-/B+ pills + BOOST banner in Step 07
  if (refs.length === 1 && refs[0] === 'U1' && face === 'B.Cu') {
    x0 = Math.min(x0, 17.5);
    x1 = Math.max(x1, 59.5);
    y0 = Math.min(y0, 1.5);
    y1 = Math.max(y1, 41.5);
  }
  const padX = single ? 8.5 : 4.5;
  const padY = single ? 8.5 : 5.5;
  const bw = Math.max(10, (x1 - x0) + padX * 2);
  const bh = Math.max(10, (y1 - y0) + padY * 2);
  const maxZ = single ? (opts.maxZoom || 2.65) : (opts.maxZoom || 2.15);
  const minZ = single ? 1.50 : 0.94;
  // Account for top HUD (~64px) and bottom HUD (~50px) inside 92x84 viewBox (-19..73 x -14..70)
  const z = Math.max(minZ, Math.min(maxZ, Math.min(84 / bw, 64 / bh)));
  const [rcx, rcy] = rotatedViewXY((x0 + x1) / 2, (y0 + y1) / 2);
  // When focusing a single small component, offset slightly right-down so top-left Inspector card never covers reticle or labels!
  const targetSvgX = (single && (x1 - x0) < 22) ? 35.0 : 27.0;
  const targetSvgY = (single && (x1 - x0) < 22) ? 31.0 : 29.0;
  state.zoom = z;
  state.panX = targetSvgX - rcx * z;
  state.panY = targetSvgY - rcy * z;
}

// ---------------------------------------------------------------------------
// UI Rendering
// ---------------------------------------------------------------------------
function renderAll() {
  const steps = getSteps();
  const curStep = steps[state.stepIdx];

  // Top controls
  document.getElementById('btnBatConn').classList.toggle('active', state.batMode === 'cn1');
  document.getElementById('btnBatWire').classList.toggle('active', state.batMode === 'wire');
  const expBtn = document.getElementById('btnToggleExp');
  expBtn.textContent = `含扩展口 J_EXP: ${state.populateExp ? '开' : '关'}`;
  expBtn.classList.toggle('active', state.populateExp);

  // Progress bar
  const doneCnt = steps.filter(s => !!state.doneSteps[s.id]).length;
  document.getElementById('progBar').style.width = `${Math.round((doneCnt / steps.length) * 100)}%`;
  document.getElementById('progText').textContent = `${doneCnt} / ${steps.length} 步`;

  // Left Step Rail
  document.getElementById('stepList').innerHTML = steps.map((s, idx) => {
    const isDone = !!state.doneSteps[s.id];
    const isAct = idx === state.stepIdx;
    const fCls = s.face === 'F.Cu' ? 'tag-top' : 'tag-bot';
    return `<button class="step-item ${isAct ? 'active' : ''} ${isDone ? 'done' : ''}" onclick="goStep(${idx})">
      <div class="step-check">${isDone ? '✓' : s.num}</div>
      <div>
        <div class="step-title">${s.shortTitle}</div>
        <div class="step-meta">
          <span class="tag ${fCls}">${s.faceTag}</span>
          <span>${s.heightTag}</span>
          ${s.boostTag ? `<span class="tag tag-boost">⚡${s.boostTag}</span>` : ''}
          ${s.warnTag ? `<span class="tag tag-warn">${s.warnTag}</span>` : ''}
        </div>
      </div>
    </button>`;
  }).join('');

  // High-Contrast Face & Orientation Compass Banner
  const isTop = state.viewFace === 'F.Cu';
  const banner = document.getElementById('faceBanner');
  banner.classList.toggle('top-mode', isTop);
  document.getElementById('faceDot').classList.toggle('top-face', isTop);
  document.getElementById('faceLabel').textContent = isTop
    ? '正面 (Top +Z) · 屏幕面 / USB-C 在左侧'
    : '背面 (Bottom -Z) · USB-C 在右侧';
  document.getElementById('faceCue').textContent = isTop
    ? 'J_LCD 排针在右 · 上额 5 灯焊正面 · 点击清单精准定位'
    : '主控芯片朝你 · 电源/复位在左 · 点击清单放大并标 Pin 1';

  document.getElementById('btnSpotlight').classList.toggle('active', state.spotlight);
  document.getElementById('btnRealPcb').classList.toggle('active', state.realPcb);
  document.getElementById('btnSoldered').classList.toggle('active', state.showSoldered);
  document.getElementById('btnXray').classList.toggle('active', state.xray);

  // Batch Pills
  const bp = document.getElementById('batchPills');
  bp.innerHTML = (curStep.batches || []).map((b, i) =>
    `<button class="batch-btn ${i === state.batchIdx ? 'active' : ''}" onclick="selectBatch(${i})">${b.label}</button>`
  ).join('');

  // Right Detail Panel: Build numbered interactive BOM rows synced with SVG #1..#N callouts!
  const isCurDone = !!state.doneSteps[curStep.id];
  const activeList = getActiveRefs(curStep);
  const idxByRef = {};
  let numSeq = 0;
  for (const r of activeList) {
    const c = compByRef[r];
    if (!c) continue;
    const onThisFace = (c.side === 'top' && state.viewFace === 'F.Cu') || (c.side === 'bottom' && state.viewFace === 'B.Cu') ||
      c.cat === 'controller' || c.cat === 'display_header';
    if (onThisFace) {
      numSeq++;
      idxByRef[r] = numSeq;
    }
  }

  const bomRowsHtml = curStep.refs.map(r => {
    const c = compByRef[r];
    if (!c) return '';
    const pop = isPopulated(c);
    const nBadge = idxByRef[r] ? `#${idxByRef[r]}` : (c.side === 'top' ? '正' : '背');
    const isSel = state.selectedRef === r;
    const isHov = state.hoverRef === r;
    const hasPol = c.polarity && c.polarity.startsWith('★');
    return `<button class="bom-row ${pop ? '' : 'dnp'} ${isSel ? 'selected' : ''} ${isHov ? 'hovered' : ''}"
      data-bom-ref="${r}"
      onclick="focusComponent('${r}')"
      onmouseenter="hoverComponent('${r}')"
      onmouseleave="unhoverComponent('${r}')">
      <div class="bom-num">${nBadge}</div>
      <div class="bom-body">
        <div class="bom-top">
          <span class="bom-ref">${c.ref}</span>
          <span class="bom-val">${c.val || c.fp}</span>
          ${c.lcsc && c.lcsc !== 'DNP' && !c.lcsc.startsWith('USER_') ? `<span class="bom-lcsc">${c.lcsc}</span>` : ''}
          ${!pop ? `<span class="bom-lcsc">(DNP 不焊)</span>` : ''}
        </div>
        <div class="bom-hint ${hasPol ? 'pol' : ''}">${c.polarity || c.desc}</div>
      </div>
      <span class="bom-zoom-tag">🎯 放大</span>
    </button>`;
  }).join('');

  const valTableHtml = curStep.valueTable ? `<table class="ref-table">
    <thead><tr><th>阻容值</th><th>丝印/立创料号</th><th>位号</th></tr></thead>
    <tbody>${curStep.valueTable.map(row =>
      `<tr onclick="selectBatch(${row.batch})"><td>${row.val}</td><td>${row.code}</td><td>${row.refs}</td></tr>`
    ).join('')}</tbody>
  </table>` : '';

  const chkHtml = (curStep.checks || []).map((item, i) => {
    const txt = typeof item === 'string' ? item : item.text;
    const isBoost = typeof item === 'object' && item.boost;
    const k = `${curStep.id}_${i}`;
    const ck = !!state.doneChecks[k];
    return `<label class="chk-row ${ck ? 'checked' : ''} ${isBoost ? 'boost-chk' : ''}">
      <input type="checkbox" ${ck ? 'checked' : ''} onchange="toggleCheck('${k}')"/>
      <span>${txt}</span>
    </label>`;
  }).join('');

  document.getElementById('detailScroll').innerHTML = `
    <div class="step-header-block">
      <div class="step-kicker">
        <span>STEP ${curStep.num} / 08</span>
        <span>${curStep.faceTag}</span>
      </div>
      <h1 class="step-h1">${curStep.title}</h1>
    </div>

    <div class="spec-strip">
      <div class="spec-box"><div class="sk">器件高度</div><div class="sv">${curStep.heightTag}</div></div>
      <div class="spec-box"><div class="sk">建议烙铁温度</div><div class="sv hot">${curStep.temp}</div></div>
      <div class="spec-box"><div class="sk">当前操作焊面</div><div class="sv" style="color:${isTop ? '#38bdf8' : '#fbbf24'}">${state.viewFace === 'F.Cu' ? '正面 F.Cu' : '背面 B.Cu'}</div></div>
    </div>

    ${curStep.boostCard ? `<div id="boostCardBox" class="card card-boost ${state.virtualFocus === 'boost' ? 'flash-ring' : ''}"><div class="card-title"><span>⚡ 300 mA 快充配置（短接 ▲ BOOST）</span><span class="card-title-hint">704050 + 原装 ALPS 300mA</span></div><p>${curStep.boostCard}</p></div>` : ''}

    ${curStep.card13p ? `<div class="card card-13p"><div class="card-title"><span>📌 捷兴泰 13P 主控对齐 &amp; B+/B- 详解</span><span class="card-title-hint">33.00 × 17.78 mm</span></div><p>${curStep.card13p}</p></div>` : ''}

    <div class="card">
      <div class="card-title"><span>本步待焊器件清单（点击自动放大 · 悬停高亮）</span><span class="card-title-hint">编号与画布 # 对应</span></div>
      <div class="bom-list">${bomRowsHtml}</div>
    </div>

    <div class="card">
      <div class="card-title">为什么要排在这一步？</div>
      <p>${curStep.whyOrder}</p>
    </div>

    <div class="card">
      <div class="card-title">实操手法与关键位号</div>
      <ul>${curStep.technique.map(t => `<li>${t}</li>`).join('')}</ul>
      ${valTableHtml}
      ${curStep.diagram ? renderMicroDiagram(curStep.diagram) : ''}
    </div>

    ${curStep.danger ? `<div class="card card-danger"><div class="card-title">⚠ 高危防呆与红线提醒</div><p>${curStep.danger}</p></div>` : ''}

    <div class="card">
      <div class="card-title">本步验收勾选</div>
      <div class="checklist">${chkHtml}</div>
    </div>
  `;

  document.getElementById('btnPrev').disabled = state.stepIdx === 0;
  document.getElementById('btnNext').disabled = state.stepIdx === steps.length - 1;
  const btnDone = document.getElementById('btnToggleDone');
  btnDone.classList.toggle('is-done', isCurDone);
  btnDone.textContent = isCurDone
    ? '✓ 本步已完成（点击取消）'
    : (state.stepIdx < steps.length - 1 ? '完成本步并进入下一步 →' : '✓ 全部完成！标记 Dongle 验收通过');

  renderPCB();
}

// ---------------------------------------------------------------------------
// Actions & Interactions
// ---------------------------------------------------------------------------
function applyStepView(step) {
  const batch = step.batches && step.batches[state.batchIdx];
  state.viewFace = (batch && batch.face) ? batch.face : step.face;
  state.rotDeg = 0;
  if ((batch && batch.fullBoard) || (step.fullBoardDefault && state.batchIdx === 0)) {
    state.zoom = 1.0;
    state.panX = 0;
    state.panY = 0;
  } else {
    const refs = getActiveRefs(step);
    zoomToRefs(refs, { singleZoom: refs.length === 1 });
  }
}

function focusCurrentStep() {
  const step = getSteps()[state.stepIdx];
  state.selectedRef = null;
  state.virtualFocus = null;
  closeInspector();
  applyStepView(step);
  renderAll();
}

function goStep(idx) {
  const steps = getSteps();
  state.stepIdx = Math.max(0, Math.min(steps.length - 1, idx));
  state.batchIdx = 0;
  state.selectedRef = null;
  state.hoverRef = null;
  state.virtualFocus = null;
  closeInspector();
  applyStepView(steps[state.stepIdx]);
  renderAll();
  document.getElementById('detailScroll').scrollTop = 0;
}
function prevStep() { goStep(state.stepIdx - 1); }
function nextStep() { goStep(state.stepIdx + 1); }

function selectBatch(i) {
  state.batchIdx = i;
  state.selectedRef = null;
  state.virtualFocus = null;
  closeInspector();
  applyStepView(getSteps()[state.stepIdx]);
  renderAll();
}

function setBatMode(m) {
  state.batMode = m;
  persist();
  renderAll();
}

function toggleExp() {
  state.populateExp = !state.populateExp;
  persist();
  renderAll();
}

function toggleSpotlight() {
  state.spotlight = !state.spotlight;
  persist();
  renderAll();
}

function rotateBy(delta) {
  state.rotDeg = ((state.rotDeg + delta + 540) % 360) - 180;
  renderPCB();
}
function toggleFace() { state.viewFace = state.viewFace === 'F.Cu' ? 'B.Cu' : 'F.Cu'; renderAll(); }
function toggleRealPcb() { state.realPcb = !state.realPcb; renderAll(); }
function toggleSoldered() { state.showSoldered = !state.showSoldered; renderAll(); }
function toggleXray() { state.xray = !state.xray; renderAll(); }
function resetView() { state.panX = 0; state.panY = 0; state.zoom = 1.0; state.rotDeg = 0; renderPCB(); }

function toggleStepDoneAndAdvance() {
  const steps = getSteps();
  const id = steps[state.stepIdx].id;
  const wasDone = !!state.doneSteps[id];
  state.doneSteps[id] = !wasDone;
  persist();
  if (!wasDone && state.stepIdx < steps.length - 1) goStep(state.stepIdx + 1);
  else renderAll();
}

function toggleCheck(key) {
  state.doneChecks[key] = !state.doneChecks[key];
  persist();
  renderAll();
}

function resetProgress() {
  if (!confirm('确定清空 Sofle-Dongle v1 的全部勾选与完成进度吗？')) return;
  state.doneSteps = {};
  state.doneChecks = {};
  persist();
  renderAll();
}

// Click a BOM row or search item: flip to exact face, smoothly pan/zoom onto it, show reticle + inspector
function focusComponent(ref) {
  const c = compByRef[ref];
  if (!c) return;
  state.virtualFocus = null;
  state.hoverRef = null;
  // Flip to component's solder face (preserve current face if through-hole U1/J_LCD already visible)
  const targetFace = c.side === 'top' ? 'F.Cu' : 'B.Cu';
  state.viewFace = targetFace;
  state.rotDeg = 0;
  state.selectedRef = ref;
  zoomToRefs([ref], { singleZoom: true, maxZoom: (c.cat === 'controller' || c.cat === 'choc_hotswap' || c.cat === 'display_header') ? 2.0 : 2.95 });
  updateInspectorForRef(ref, false);
  renderAll();
}

function clickCanvasComponent(ref) {
  focusComponent(ref);
  const row = document.querySelector(`[data-bom-ref="${ref}"]`);
  if (row) row.scrollIntoView({ behavior: 'smooth', block: 'nearest' });
}

// Bidirectional Hover Sync (BOM row <-> PCB Canvas)
function hoverComponent(ref) {
  if (state.hoverRef === ref) return;
  state.hoverRef = ref;
  document.querySelectorAll('.bom-row.hovered').forEach(el => el.classList.remove('hovered'));
  const row = document.querySelector(`[data-bom-ref="${ref}"]`);
  if (row) row.classList.add('hovered');
  if (!state.selectedRef && !state.virtualFocus) {
    updateInspectorForRef(ref, true);
  }
  renderPCB();
}

function unhoverComponent(ref) {
  if (state.hoverRef !== ref) return;
  state.hoverRef = null;
  document.querySelectorAll('.bom-row.hovered').forEach(el => el.classList.remove('hovered'));
  if (!state.selectedRef && !state.virtualFocus) {
    document.getElementById('inspector').classList.remove('show', 'preview-only');
  }
  renderPCB();
}

function updateInspectorForRef(ref, isPreview) {
  const c = compByRef[ref];
  if (!c) return;
  const pop = isPopulated(c);
  const stepIdx = getPrimaryStepIdxForRef(ref);
  const stepObj = getSteps()[stepIdx];
  const insp = document.getElementById('inspector');
  insp.classList.toggle('preview-only', !!isPreview);
  document.getElementById('inspModeBadge').textContent = isPreview ? '悬停预览' : '已锁定';
  document.getElementById('inspRef').textContent = `${c.ref} · ${c.val}`;
  document.getElementById('inspGrid').innerHTML = `
    <span class="insp-k">封装/料号</span><span class="insp-v">${c.fp}${c.lcsc && !c.lcsc.startsWith('USER_') ? ' · ' + c.lcsc : ''}</span>
    <span class="insp-k">所在焊面</span><span class="insp-v" style="color:${pop ? '#4ade80' : '#f87171'}">${pop ? (c.side === 'top' ? '正面 F.Cu (+Z)' : '背面 B.Cu (-Z)') : '当前配置不焊 (DNP)'}</span>
    <span class="insp-k">所属步骤</span><span class="insp-v">Step ${stepObj.num} · ${stepObj.shortTitle}</span>
    <span class="insp-k">用途说明</span><span class="insp-v" style="font-family:var(--font-sans)">${c.desc}</span>
  `;
  const polEl = document.getElementById('inspPol');
  const isPol = c.polarity && c.polarity.startsWith('★');
  polEl.className = 'insp-pol' + (isPol ? '' : ' neutral');
  polEl.textContent = c.polarity || '无极性';

  const sigPads = c.pads.filter(p => p.t !== 'np_thru_hole');
  const shown = sigPads.slice(0, 10);
  document.getElementById('inspPads').innerHTML = shown.length
    ? shown.map(p => `<div>Pin <b>${p.n || '-'}</b> [${p.l}] → <span style="color:#fcd34d">${p.net || 'NC'}</span></div>`).join('')
      + (sigPads.length > 10 ? `<div style="color:var(--text-mute)">...共 ${sigPads.length} 个电气焊盘</div>` : '')
    : '<div style="color:var(--text-mute)">无电气焊盘</div>';

  insp.classList.add('show');
}

function showVirtualInspector(kind) {
  const insp = document.getElementById('inspector');
  insp.classList.remove('preview-only');
  document.getElementById('inspModeBadge').textContent = '专题定位';
  const polEl = document.getElementById('inspPol');
  polEl.className = 'insp-pol';
  if (kind === 'boost') {
    document.getElementById('inspRef').textContent = '▲ BOOST · 300 mA 快充跳线';
    document.getElementById('inspGrid').innerHTML = `
      <span class="insp-k">所在位置</span><span class="insp-v">ProMicro 主控背面 (RST / VCC 旁)</span>
      <span class="insp-k">当前方案</span><span class="insp-v" style="color:#4ade80">锡桥短接 → 300 mA 快充</span>
      <span class="insp-k">所属步骤</span><span class="insp-v">Step 07 (焊 U1 排针前必做!)</span>
      <span class="insp-k">适配前提</span><span class="insp-v" style="font-family:var(--font-sans)">704050 (1800mAh) + 原装 ALPS C109335 (300mA)</span>
    `;
    polEl.textContent = '★ 不可逆时机：必须在把 U1 焊上载板排针之前短接！焊上载板后主控背面紧贴载板，烙铁无法伸入！';
    document.getElementById('inspPads').innerHTML = `<div>默认 100 mA → 短接 ▲ BOOST 后 <b>300 mA</b> (~6.5–7.5h 充满)</div><div style="color:var(--text-mute)">仅 &lt;500mAh 小电芯或非原装 50mA 开关维持 100mA</div>`;
  } else {
    document.getElementById('inspRef').textContent = '13P B- / B+ · 第 1 对悬空孔';
    document.getElementById('inspGrid').innerHTML = `
      <span class="insp-k">实购型号</span><span class="insp-v">捷兴泰 13P/侧 ProMicro (33×17.78mm)</span>
      <span class="insp-k">装配做法</span><span class="insp-v" style="color:#fca5a5">第 1 对孔 B-/B+ 留空不焊排针!</span>
      <span class="insp-k">所属步骤</span><span class="insp-v">Step 07 · U1 主控对齐</span>
      <span class="insp-k">功能原理</span><span class="insp-v" style="font-family:var(--font-sans)">3.7V 锂电专用口；本板经 SW_PWR→JP_BAT_RAW→RAW(Pin24) 控电</span>
    `;
    polEl.textContent = '★ 对齐口诀：只切 2×12P 焊第 2～13 孔（006↔Pin 1、RAW↔Pin 24），B-/B+ 留空悬空！';
    document.getElementById('inspPads').innerHTML = `<div>上方第 1 孔：<b>B-</b> (GND · 悬空)</div><div>下方第 1 孔：<b>B+</b> (BAT+ · 仅非标板 RAW≠B+ 时接 PAD_MCU_BPLUS)</div>`;
  }
  insp.classList.add('show');
}

function closeInspector() {
  state.selectedRef = null;
  state.virtualFocus = null;
  document.getElementById('inspector').classList.remove('show', 'preview-only');
  document.querySelectorAll('.bom-row.selected').forEach(el => el.classList.remove('selected'));
  renderPCB();
}

// ---------------------------------------------------------------------------
// Instant Search / Quick-Jump Engine
// ---------------------------------------------------------------------------
function buildSearchCatalog() {
  const steps = getSteps();
  const entries = [
    {
      type: 'virtual',
      id: 'boost',
      title: '▲ BOOST (300mA 快充跳线)',
      stepIdx: 7,
      stepLabel: 'Step 07 · 背面',
      sub: '焊排针前必做：短接主控背面 RST/VCC 旁 ▲ BOOST 开启 300mA 快充',
      keywords: 'boost 300ma 充电 快充 电流 焊盘 u1 背面',
    },
    {
      type: 'virtual',
      id: 'bplus',
      title: 'B+ / B- (13P 主控第1对悬空孔)',
      stepIdx: 7,
      stepLabel: 'Step 07 · 背面',
      sub: '捷兴泰 13 孔 ProMicro 对齐：B-/B+ 留空不焊排针，只切 2×12P 焊 006/RAW',
      keywords: 'b+ b- 13p 13针 13孔 悬空 捷兴泰 promicro 排针 raw 对齐',
    },
  ];
  for (const c of PCB.components) {
    const si = getPrimaryStepIdxForRef(c.ref);
    const st = steps[si];
    entries.push({
      type: 'comp',
      ref: c.ref,
      title: `${c.ref} · ${c.val}`,
      stepIdx: si,
      stepLabel: `Step ${st.num} · ${c.side === 'top' ? '正面' : '背面'}`,
      sub: c.desc,
      keywords: `${c.ref} ${c.val} ${c.lcsc} ${c.fp} ${c.desc} ${c.polarity} ${c.callout}`.toLowerCase(),
    });
  }
  return entries;
}

function jumpToVirtual(kind) {
  const steps = getSteps();
  state.stepIdx = 7; // Step 07 promicro
  state.batchIdx = 0;
  state.viewFace = 'B.Cu';
  state.rotDeg = 0;
  state.selectedRef = null;
  state.virtualFocus = kind;
  zoomToRefs(['U1'], { singleZoom: true, maxZoom: 1.68 });
  showVirtualInspector(kind);
  renderAll();
  const scroll = document.getElementById('detailScroll');
  if (scroll) scroll.scrollTop = 0;
}

function jumpToSearchEntry(entry) {
  clearSearch();
  if (entry.type === 'virtual') {
    jumpToVirtual(entry.id);
    return;
  }
  const steps = getSteps();
  const si = entry.stepIdx;
  const st = steps[si];
  state.stepIdx = si;
  // Pick the matching face batch if step has multiple batches (e.g. Step 05 LEDs on B.Cu vs F.Cu)
  const c = compByRef[entry.ref];
  const wantFace = c.side === 'top' ? 'F.Cu' : 'B.Cu';
  let bestBatch = 0;
  if (st.batches && st.batches.length > 1) {
    const bi = st.batches.findIndex(b => b.face === wantFace && (!b.filter || b.filter.includes(entry.ref)));
    if (bi >= 0) bestBatch = bi;
  }
  state.batchIdx = bestBatch;
  focusComponent(entry.ref);
  setTimeout(() => {
    const row = document.querySelector(`[data-bom-ref="${entry.ref}"]`);
    if (row) row.scrollIntoView({ behavior: 'smooth', block: 'center' });
  }, 40);
}

let currentSearchMatches = [];
let searchCursor = 0;

function renderSearchDropdown(query) {
  const box = document.getElementById('searchResults');
  const clearBtn = document.getElementById('searchClear');
  const q = query.trim().toLowerCase();
  clearBtn.classList.toggle('show', q.length > 0);
  if (!q) {
    box.classList.remove('open');
    box.innerHTML = '';
    currentSearchMatches = [];
    return;
  }
  const tokens = q.split(/\s+/).filter(Boolean);
  const catalog = buildSearchCatalog();
  const scored = [];
  for (const item of catalog) {
    const hay = `${item.title.toLowerCase()} ${item.keywords}`;
    if (!tokens.every(t => hay.includes(t))) continue;
    let score = 0;
    const refLow = (item.ref || item.id || '').toLowerCase();
    if (refLow === q) score += 100;
    else if (refLow.startsWith(q)) score += 60;
    else if (item.title.toLowerCase().includes(q)) score += 30;
    else score += 10;
    scored.push({ item, score });
  }
  scored.sort((a, b) => b.score - a.score);
  currentSearchMatches = scored.slice(0, 12).map(s => s.item);
  searchCursor = 0;

  if (!currentSearchMatches.length) {
    box.innerHTML = `<div class="search-empty">未找到匹配 "${query.replace(/</g, '&lt;')}" 的器件或关键词</div>`;
  } else {
    box.innerHTML = currentSearchMatches.map((m, idx) => `
      <button type="button" class="search-item ${idx === 0 ? 'active' : ''}" data-sidx="${idx}">
        <div class="search-item-top">
          <span class="search-ref">${m.title}</span>
          <span class="search-step-pill">${m.stepLabel}</span>
        </div>
        <div class="search-sub">${m.sub}</div>
      </button>
    `).join('');
    box.querySelectorAll('.search-item').forEach(btn => {
      btn.addEventListener('mousedown', e => {
        e.preventDefault();
        const i = parseInt(btn.dataset.sidx, 10);
        if (currentSearchMatches[i]) jumpToSearchEntry(currentSearchMatches[i]);
      });
    });
  }
  box.classList.add('open');
}

function clearSearch() {
  const inp = document.getElementById('searchInput');
  inp.value = '';
  renderSearchDropdown('');
}

// Pan, Zoom, Search & Keyboard Shortcuts
(function bindInteractions() {
  const vp = document.getElementById('canvasViewport');
  const pzg = document.getElementById('panZoomGroup');
  let dragging = false, lastX = 0, lastY = 0;

  vp.addEventListener('pointerdown', e => {
    if (e.target.closest('.comp-node') || e.target.closest('.callout-node')) return;
    dragging = true;
    lastX = e.clientX; lastY = e.clientY;
    document.getElementById('boardGroup').classList.add('no-trans');
    pzg.classList.add('no-trans');
  });
  window.addEventListener('pointermove', e => {
    if (!dragging) return;
    const rect = document.getElementById('pcbSvg').getBoundingClientRect();
    state.panX += (e.clientX - lastX) * (92 / rect.width);
    state.panY += (e.clientY - lastY) * (84 / rect.height);
    lastX = e.clientX; lastY = e.clientY;
    applyPanZoom();
  });
  window.addEventListener('pointerup', () => {
    if (!dragging) return;
    dragging = false;
    document.getElementById('boardGroup').classList.remove('no-trans');
    pzg.classList.remove('no-trans');
  });

  vp.addEventListener('wheel', e => {
    e.preventDefault();
    pzg.classList.add('no-trans');
    const factor = e.deltaY < 0 ? 1.14 : 0.88;
    const newZ = Math.max(0.55, Math.min(5.5, state.zoom * factor));
    const ratio = newZ / state.zoom;
    state.panX = 27 - (27 - state.panX) * ratio;
    state.panY = 28 - (28 - state.panY) * ratio;
    state.zoom = newZ;
    applyPanZoom();
    clearTimeout(vp._wheelT);
    vp._wheelT = setTimeout(() => pzg.classList.remove('no-trans'), 120);
  }, { passive: false });

  vp.addEventListener('dblclick', () => resetView());

  const sInp = document.getElementById('searchInput');
  sInp.addEventListener('input', e => renderSearchDropdown(e.target.value));
  sInp.addEventListener('keydown', e => {
    if (e.key === 'ArrowDown' && currentSearchMatches.length) {
      e.preventDefault();
      searchCursor = (searchCursor + 1) % currentSearchMatches.length;
      document.querySelectorAll('#searchResults .search-item').forEach((el, i) => el.classList.toggle('active', i === searchCursor));
    } else if (e.key === 'ArrowUp' && currentSearchMatches.length) {
      e.preventDefault();
      searchCursor = (searchCursor - 1 + currentSearchMatches.length) % currentSearchMatches.length;
      document.querySelectorAll('#searchResults .search-item').forEach((el, i) => el.classList.toggle('active', i === searchCursor));
    } else if (e.key === 'Enter' && currentSearchMatches.length) {
      e.preventDefault();
      jumpToSearchEntry(currentSearchMatches[searchCursor] || currentSearchMatches[0]);
      sInp.blur();
    } else if (e.key === 'Escape') {
      clearSearch();
      sInp.blur();
    }
  });
  sInp.addEventListener('blur', () => setTimeout(() => document.getElementById('searchResults').classList.remove('open'), 150));
  sInp.addEventListener('focus', () => { if (sInp.value.trim()) renderSearchDropdown(sInp.value); });

  window.addEventListener('keydown', e => {
    if (['INPUT', 'TEXTAREA'].includes(document.activeElement.tagName)) return;
    if (e.key === '/') { e.preventDefault(); sInp.focus(); }
    else if (e.key === 'ArrowRight') nextStep();
    else if (e.key === 'ArrowLeft') prevStep();
    else if (e.key === 'f' || e.key === 'F') toggleFace();
    else if (e.key === 'z' || e.key === 'Z') focusCurrentStep();
    else if (e.key === 'l' || e.key === 'L') toggleSpotlight();
    else if (e.key === 's' || e.key === 'S') toggleSoldered();
    else if (e.key === 'r' || e.key === 'R') rotateBy(90);
    else if (e.key === 'x' || e.key === 'X') toggleXray();
    else if (e.key === 'Escape') closeInspector();
  });
})();

// Init + URL Query Support (?step=0..8&batch=0..&done=all&bat=wire&face=F.Cu&focus=R_BL1)
loadSaved();
(function applyQueryParams() {
  const sp = new URLSearchParams(window.location.search);
  const bm = sp.get('bat');
  if (bm === 'cn1' || bm === 'wire') state.batMode = bm;
  const st = parseInt(sp.get('step'), 10);
  if (!Number.isNaN(st) && st >= 0 && st <= 8) state.stepIdx = st;
  const bt = parseInt(sp.get('batch'), 10);
  if (!Number.isNaN(bt) && bt >= 0) state.batchIdx = bt;
  const dn = sp.get('done');
  if (dn) {
    const allSteps = getSteps();
    const limit = dn === 'all' ? allSteps.length : Math.min(allSteps.length, parseInt(dn, 10) || 0);
    state.doneSteps = {};
    for (let i = 0; i < limit; i++) state.doneSteps[allSteps[i].id] = true;
  }
  const fc = sp.get('face');
  if (fc === 'F.Cu' || fc === 'B.Cu') state.viewFace = fc;
})();
applyStepView(getSteps()[state.stepIdx]);
(function overrideFromQuery() {
  const sp = new URLSearchParams(window.location.search);
  const fc = sp.get('face');
  if (fc === 'F.Cu' || fc === 'B.Cu') state.viewFace = fc;
  const foc = sp.get('focus');
  if (foc && compByRef[foc]) {
    focusComponent(foc);
    return;
  }
  renderAll();
})();
</script>
</body>
</html>
"""


def main() -> None:
    top_png = TOP_ORTHO_PNG if TOP_ORTHO_PNG.exists() else TOP_FALLBACK_PNG
    bot_png = BOT_ORTHO_PNG if BOT_ORTHO_PNG.exists() else BOT_FALLBACK_PNG

    if not top_png.exists() or not bot_png.exists():
        import subprocess
        import sys
        subprocess.run([sys.executable, str(ROOT / "scripts" / "generate_dongle_textures.py")], check=True)
        top_png = TOP_ORTHO_PNG if TOP_ORTHO_PNG.exists() else TOP_FALLBACK_PNG
        bot_png = BOT_ORTHO_PNG if BOT_ORTHO_PNG.exists() else BOT_FALLBACK_PNG

    spec = json.loads(SPEC_PATH.read_text(encoding="utf-8"))
    routed = json.loads(ROUTED_PATH.read_text(encoding="utf-8"))
    payload = build_pcb_payload(spec, routed)

    json_str = json.dumps(payload, ensure_ascii=False, separators=(",", ":"))
    top_b64 = encode_webp_b64(top_png, max_side=1680, quality=92)
    bot_b64 = encode_webp_b64(bot_png, max_side=1680, quality=92)

    html = (
        HTML_TEMPLATE
        .replace("__PCB_JSON__", json_str)
        .replace("__TOP_WEBP_B64__", top_b64)
        .replace("__BOT_WEBP_B64__", bot_b64)
    )
    OUT_HTML.parent.mkdir(parents=True, exist_ok=True)
    OUT_HTML.write_text(html, encoding="utf-8")
    print(
        f"Generated {OUT_HTML} ({OUT_HTML.stat().st_size:,} bytes, "
        f"sources={top_png.name}/{bot_png.name}, "
        f"{len(payload['components'])} comps, {payload['pad_count']} pads, "
        f"{payload['track_count']} tracks, WebP top={len(top_b64)//1024}KB bot={len(bot_b64)//1024}KB)"
    )


if __name__ == "__main__":
    main()
