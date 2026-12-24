#!/usr/bin/env python3
"""Generate standalone interactive HTML soldering workbench for Sofle-Dongle v1.

Features (matching Sofle RGB v2.1+ workbench):
- 1:1 millimeter-registered real routed PCB renders (Top +Z & Bottom -Z) from
  `out/textures/pcb_{top,bot}_color.png` (embedded inline as WebP base64).
- Exact pad coordinates, sizes, layers & nets pulled directly from live EasyEDA
  Pro `pcb/spec/routed_layout.json` merged with metadata from
  `pcb/spec/sofle_dongle_v1_spec.json`.
- 9 height-ordered steps (Step 00 Pre-check -> Step 08 2.0" LCD & Cold Test),
  battery wiring mode toggle (CN1 connector vs bare-lead B+/B-), optional J_EXP
  expansion toggle, pan/zoom/rotate/flip/X-ray, live soldered physical component
  overlay (`已焊实物`), floating Component Inspector, checklists & localStorage.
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
TOP_PNG = TEX_DIR / "pcb_top_color.png"
BOT_PNG = TEX_DIR / "pcb_bot_color.png"
OUT_HTML = ROOT / "pcb" / "docs" / "soldering_guide.html"

# Component descriptions & categories for interactive inspector & physical rendering
COMP_META: dict[str, dict[str, Any]] = {
    "U1": {
        "cat": "controller",
        "desc": "主控 ProMicro nRF52840（Bottom rot=270：USB-C 朝左侧板边 x=0，保持默认 100mA 充电）",
    },
    "J_LCD": {
        "cat": "display_header",
        "desc": "2.0 寸 ST7789V 320×240 IPS 彩屏 8P 排针（官方 C492407，GMT020-02-8P 原装塑料座直焊）",
    },
    "SW1": {
        "cat": "choc_hotswap",
        "desc": "凯华 Choc V1 矮轴热插拔座（官方 C5333465，仿麦金塔软驱主按键）",
    },
    "SW2": {"cat": "tact_front", "desc": "正面下巴微动 K2（官方 C26638 3×4×2mm，ESC / 打断）"},
    "SW3": {"cat": "tact_front", "desc": "正面下巴微动 K3（官方 C26638 3×4×2mm，语音 / Vibe 切换）"},
    "SW4": {"cat": "tact_front", "desc": "正面下巴微动 K4（官方 C26638 3×4×2mm，切屏 / USB-BLE 切换）"},
    "LED1": {"cat": "rgb_led", "desc": "顶右反贴彩虹灯珠 SK6812MINI-E（官方 C5149201，正面焊向后发光，Pin 1 斜角脚=GND）"},
    "LED2": {"cat": "rgb_led", "desc": "中右侧翼反贴彩虹灯珠 SK6812MINI-E（官方 C5149201，电源开关旁，正面焊向后发光）"},
    "LED3": {"cat": "rgb_led", "desc": "软驱右侧下巴反贴彩虹灯珠 SK6812MINI-E（官方 C5149201，背面焊向前透光，正面凸起 0mm）"},
    "LED4": {"cat": "rgb_led", "desc": "K3/软驱间下巴反贴彩虹灯珠 SK6812MINI-E（官方 C5149201，背面焊向前透光）"},
    "LED5": {"cat": "rgb_led", "desc": "底部左下巴反贴彩虹灯珠 SK6812MINI-E（官方 C5149201，背面焊向前透光）"},
    "LED6": {"cat": "rgb_led", "desc": "左彩虹徽标反贴彩虹灯珠 SK6812MINI-E（官方 C5149201，背面焊向前透光）"},
    "LED7": {"cat": "rgb_led", "desc": "中左侧翼反贴彩虹灯珠 SK6812MINI-E（官方 C5149201，USB-C 槽下，正面焊向后发光）"},
    "LED8": {"cat": "rgb_led", "desc": "顶左反贴彩虹灯珠 SK6812MINI-E（官方 C5149201，正面焊向后发光）"},
    "LED9": {"cat": "rgb_led", "desc": "顶中反贴彩虹灯珠 SK6812MINI-E（官方 C5149201，正面焊向后发光，DOUT 经 R_LED_EXP 级联至 J_EXP.5）"},
    "Q_RGB": {"cat": "mosfet", "desc": "AO3401A P-MOSFET 灯环硬件断电开关（官方 C15127 SOT-23，P1.04 高阻/高电平 0.000mA 零漏电！）"},
    "R_RGB_PU": {"cat": "resistor", "desc": "Q_RGB 栅极上拉电阻 100kΩ（0603，C25803，保证开机与休眠严格关断灯环）"},
    "R_RGB_DIN": {"cat": "resistor", "desc": "SK6812MINI-E 数据串阻 330Ω（0603，C23138，与 Sofle 同款阻尼防倒灌）"},
    "U2": {"cat": "flash_ic", "desc": "Winbond W25Q128JVSIQ 16MB SPI NOR Flash（官方 C97521，SOIC-8 208mil）"},
    "R_FL_CS": {"cat": "resistor", "desc": "W25Q128 片选 /CS 上拉电阻 10kΩ（0603，C25804）"},
    "R_BL1": {"cat": "resistor", "desc": "ST7789 背光 PWM 串联阻尼电阻 100Ω（0603，C22775）"},
    "R_BL2": {"cat": "resistor", "desc": "ST7789 背光下拉电阻 100kΩ（0603，C25803，防上电闪屏）"},
    "R_LED_EXP": {"cat": "resistor_exp", "desc": "LED9 DOUT → J_EXP.5 外部灯带级联阻尼电阻 330Ω（0603，C23138，默认不焊）"},
    "C1": {"cat": "capacitor", "desc": "主控 3.3V 主储能滤波电容 10µF（0805，C15850）"},
    "C2": {"cat": "capacitor", "desc": "主控 3.3V 高频去耦电容 100nF（0603，C14663）"},
    "C3": {"cat": "capacitor", "desc": "LCD 供电本地去耦电容 100nF（0603，C14663）"},
    "C4": {"cat": "capacitor", "desc": "W25Q128 Flash 本地去耦电容 100nF（0603，C14663）"},
    "C5": {"cat": "capacitor", "desc": "彩虹灯环上额本地去耦电容 100nF（0603，C14663，VCC_RGB ↔ GND）"},
    "C6": {"cat": "capacitor", "desc": "彩虹灯环下巴本地去耦电容 100nF（0603，C14663，VCC_RGB ↔ GND）"},
    "SW_PWR": {"cat": "power_switch", "desc": "原装 ALPS SSSS811101 卧贴拨动开关（官方 C109335，300mA，含 4 个 GND 固定耳）"},
    "RSW1": {"cat": "reset_switch", "desc": "常见侧按复位轻触开关 K2-1114SA-A4SW-06（官方 C136662，4.8×3.5×1.65mm，双击进 Bootloader）"},
    "CN1": {"cat": "battery_connector", "desc": "1.25mm 卧贴锂电池插座 A1254WR-S-2P（官方 C272975，含 MP1/MP2 固定耳）"},
    "J_EXP": {"cat": "exp_header", "desc": "2×4P 2.54mm 贴片扩展接口（官方 C9900022998，位于中下区，后壳封闭默认不焊 DNP）"},
    "JP_BAT_RAW": {"cat": "solder_jumper", "desc": "电池正极通往 U1 Pin24 (RAW) 跳线（默认断开！实测主控 RAW↔B+ 0Ω 导通再短接）"},
    "PAD_BPLUS": {"cat": "battery_pad", "desc": "裸线锂电池正极焊盘 B+（接于 SW_PWR 前 B_RAW_POS，裸线电池同样受开关控制！）"},
    "PAD_BMINUS": {"cat": "battery_pad", "desc": "裸线锂电池负极焊盘 B-（GND）"},
    "PAD_MCU_BPLUS": {"cat": "battery_pad", "desc": "开关后供电输出焊盘 MCU B+（位于 U1 USB-C 端旁；若非标克隆板 RAW≠B+，保持 JP_BAT_RAW 断开并用此焊盘短飞线至主控 B+）"},
}


def encode_webp_b64(png_path: Path, max_side: int = 1400, quality: int = 86) -> str:
    """Downscale 4K PCB texture cleanly to crisp 1350x1400 WebP and base64-encode."""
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
    spec_by_ref = {c["ref"]: c for c in spec["components"]}
    routed_comps = {c["ref"]: c for c in routed["components"]}
    routed_pads_by_ref: dict[str, list[dict[str, Any]]] = defaultdict(list)
    for p in routed["pads"]:
        routed_pads_by_ref[p["ref"]].append(p)

    layer_name = {1: "F.Cu", 2: "B.Cu", 11: "Multi", 12: "Multi"}

    components = []
    for c_spec in spec["components"]:
        ref = c_spec["ref"]
        rc = routed_comps.get(ref, {})
        meta = COMP_META.get(ref, {"cat": "other", "desc": c_spec.get("notes", "")})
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

    # Detect actual U1 Pin 1 / Pin 24 X coordinate from routed_layout.json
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
<title>Sofle-Dongle v1 Rev 2.2.1 · 交互式焊接工作台 (9× SK6812MINI-E 彩虹环版)</title>
<style>
  :root {
    --bg-desk: #111317;
    --bg-panel: #171a20;
    --bg-card: #1e222a;
    --bg-hover: #252a34;
    --border: #2c323e;
    --border-strong: #3c4454;
    --text-main: #ede9e0;
    --text-sub: #a3aab8;
    --text-mute: #6d7585;
    --gold: #d4a84f;
    --gold-bright: #f0c975;
    --amber: #f59e0b;
    --amber-soft: rgba(245, 158, 11, 0.16);
    --emerald: #22c55e;
    --crimson: #ef4444;
    --crimson-soft: rgba(239, 68, 68, 0.14);
    --cyan: #38bdf8;
    --pcb-matte: #0f3a22;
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
    background: linear-gradient(145deg, #2b2517, #1a1711);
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
    background: #12151a;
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
    box-shadow: inset 0 0 0 1px rgba(212, 168, 79, 0.45);
    font-weight: 600;
  }

  .progress-wrap { display: flex; align-items: center; gap: 10px; flex-shrink: 0; }
  .prog-bar-outer {
    width: 104px; height: 7px; background: #101317;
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
    padding: 4px 9px; border-radius: 6px; font-size: 11px; cursor: pointer;
  }
  .btn-ghost:hover { border-color: var(--border-strong); color: var(--text-main); background: var(--bg-card); }
  .btn-ghost.active { border-color: var(--gold); color: var(--gold-bright); background: rgba(212,168,79,0.14); }

  /* 3-Column Layout */
  .main {
    display: grid;
    grid-template-columns: 268px minmax(0, 1fr) 400px;
    min-height: 0;
    overflow: hidden;
  }

  /* Left Step Rail */
  .rail {
    background: var(--bg-panel);
    border-right: 1px solid var(--border);
    display: flex; flex-direction: column;
    min-height: 0; overflow: hidden;
  }
  .rail-head {
    padding: 11px 14px 9px;
    border-bottom: 1px solid var(--border);
    display: flex; justify-content: space-between; align-items: baseline;
  }
  .rail-head h2 { font-size: 12px; font-weight: 600; color: var(--text-sub); letter-spacing: 0.4px; }
  .rail-head span { font-size: 11px; color: var(--text-mute); font-family: var(--font-mono); }
  .step-list { overflow-y: auto; padding: 8px; display: flex; flex-direction: column; gap: 4px; }
  .step-item {
    display: grid; grid-template-columns: 22px 1fr; gap: 8px; align-items: start;
    padding: 9px 10px; border-radius: 8px; border: 1px solid transparent;
    cursor: pointer; background: transparent; text-align: left; color: var(--text-main); width: 100%;
    transition: all 0.14s ease;
  }
  .step-item:hover { background: var(--bg-card); border-color: var(--border); }
  .step-item.active {
    background: #21252e; border-color: rgba(245, 158, 11, 0.55);
    box-shadow: 0 0 0 1px rgba(245, 158, 11, 0.16);
  }
  .step-item.done .step-title { color: var(--text-sub); }
  .step-check {
    width: 20px; height: 20px; border-radius: 5px;
    border: 1px solid var(--border-strong); background: #12151a;
    display: grid; place-items: center;
    font-family: var(--font-mono); font-size: 11px; font-weight: 600; color: var(--text-sub);
    margin-top: 1px; flex-shrink: 0;
  }
  .step-item.active .step-check { border-color: var(--amber); color: var(--amber); background: var(--amber-soft); }
  .step-item.done .step-check { border-color: var(--emerald); background: var(--emerald); color: #09130c; }
  .step-title { font-size: 12.5px; font-weight: 600; line-height: 1.35; margin-bottom: 3px; }
  .step-meta { display: flex; flex-wrap: wrap; gap: 5px; align-items: center; font-size: 10.5px; font-family: var(--font-mono); color: var(--text-mute); }
  .tag {
    padding: 1px 5px; border-radius: 4px; font-size: 10px; font-family: var(--font-mono);
    border: 1px solid var(--border); background: #12151a; color: var(--text-sub);
  }
  .tag-bot { color: #fbbf24; border-color: rgba(251, 191, 36, 0.35); background: rgba(251, 191, 36, 0.08); }
  .tag-top { color: #38bdf8; border-color: rgba(56, 189, 248, 0.35); background: rgba(56, 189, 248, 0.08); }
  .tag-warn { color: #fca5a5; border-color: rgba(239, 68, 68, 0.4); background: rgba(239, 68, 68, 0.12); }

  /* Center Real-PCB Stage */
  .stage-wrap {
    position: relative;
    display: flex; flex-direction: column;
    min-width: 0; min-height: 0; overflow: hidden;
    background-color: var(--bg-desk);
    background-image: radial-gradient(circle at 1px 1px, rgba(255,255,255,0.05) 1px, transparent 0);
    background-size: 24px 24px;
  }
  .stage-hud-top {
    position: absolute; top: 12px; left: 14px; right: 14px;
    display: flex; justify-content: space-between; align-items: flex-start; gap: 10px;
    pointer-events: none; z-index: 10;
  }
  .face-banner {
    pointer-events: auto;
    background: rgba(21, 24, 30, 0.96);
    border: 1px solid var(--border-strong);
    border-radius: 9px; padding: 7px 12px;
    display: flex; flex-direction: column; gap: 2px;
  }
  .face-banner-row { display: flex; align-items: center; gap: 8px; }
  .face-dot { width: 8px; height: 8px; border-radius: 50%; background: var(--amber); box-shadow: 0 0 8px var(--amber); }
  .face-dot.top-face { background: var(--cyan); box-shadow: 0 0 8px var(--cyan); }
  .face-label { font-size: 12.5px; font-weight: 600; }
  .face-cue { font-size: 11px; color: var(--text-sub); font-family: var(--font-mono); }

  .stage-tools { pointer-events: auto; display: flex; flex-wrap: wrap; justify-content: flex-end; gap: 6px; }
  .tool-btn {
    background: rgba(21, 24, 30, 0.96);
    border: 1px solid var(--border-strong); color: var(--text-main);
    padding: 5px 10px; border-radius: 7px; font-size: 11.5px;
    font-family: var(--font-sans); cursor: pointer;
    display: inline-flex; align-items: center; gap: 5px; white-space: nowrap;
    transition: all 0.14s ease;
  }
  .tool-btn:hover { background: var(--bg-hover); border-color: var(--gold); }
  .tool-btn.active { background: rgba(212, 168, 79, 0.18); border-color: var(--gold); color: var(--gold-bright); }

  .canvas-viewport { flex: 1; position: relative; overflow: hidden; cursor: grab; user-select: none; }
  .canvas-viewport:active { cursor: grabbing; }
  #pcbSvg { width: 100%; height: 100%; display: block; }
  #boardGroup { transition: transform 0.3s cubic-bezier(0.22, 1, 0.36, 1); }
  .no-trans { transition: none !important; }

  .stage-hud-bottom {
    position: absolute; bottom: 12px; left: 14px; right: 14px;
    display: flex; justify-content: space-between; align-items: flex-end; gap: 10px;
    pointer-events: none; z-index: 10;
  }
  .batch-pills {
    pointer-events: auto;
    display: inline-flex; flex-wrap: wrap; gap: 4px;
    background: rgba(21, 24, 30, 0.96);
    border: 1px solid var(--border-strong);
    border-radius: 8px; padding: 4px;
  }
  .batch-pills:empty { display: none; }
  .batch-btn {
    background: transparent; border: 1px solid transparent; color: var(--text-sub);
    padding: 4px 9px; border-radius: 5px; font-size: 11.5px; cursor: pointer; white-space: nowrap;
    transition: all 0.14s ease;
  }
  .batch-btn:hover { color: var(--text-main); background: rgba(255,255,255,0.05); }
  .batch-btn.active { background: var(--amber-soft); border-color: rgba(245, 158, 11, 0.55); color: #fcd34d; font-weight: 600; }

  .legend-box {
    pointer-events: auto;
    background: rgba(21, 24, 30, 0.96);
    border: 1px solid var(--border);
    border-radius: 8px; padding: 6px 10px;
    display: flex; gap: 10px; font-size: 11px; color: var(--text-sub); white-space: nowrap;
    margin-left: auto;
  }
  .leg-item { display: inline-flex; align-items: center; gap: 5px; }
  .leg-sw { width: 9px; height: 9px; border-radius: 2px; }

  /* Floating Component Inspector */
  .inspector {
    position: absolute; top: 76px; left: 14px; width: 292px;
    background: rgba(20, 23, 29, 0.97);
    border: 1px solid var(--gold); border-radius: 10px;
    padding: 11px 12px; z-index: 15;
    box-shadow: 0 12px 32px rgba(0, 0, 0, 0.55);
    display: none;
  }
  .inspector.show { display: block; }
  .insp-head { display: flex; justify-content: space-between; align-items: center; margin-bottom: 6px; }
  .insp-ref { font-family: var(--font-mono); font-size: 14px; font-weight: 700; color: var(--gold-bright); }
  .insp-close { background: none; border: none; color: var(--text-mute); cursor: pointer; font-size: 14px; padding: 2px 5px; }
  .insp-close:hover { color: var(--text-main); }
  .insp-grid { display: grid; grid-template-columns: auto 1fr; gap: 3px 10px; font-size: 11px; margin-bottom: 8px; }
  .insp-k { color: var(--text-mute); }
  .insp-v { color: var(--text-main); font-family: var(--font-mono); word-break: break-all; }
  .insp-pads {
    border-top: 1px solid var(--border); padding-top: 6px;
    max-height: 145px; overflow-y: auto;
    font-family: var(--font-mono); font-size: 10.5px; color: var(--text-sub);
    display: flex; flex-direction: column; gap: 2px;
  }

  /* Right Detail Panel */
  .detail {
    background: var(--bg-panel);
    border-left: 1px solid var(--border);
    display: flex; flex-direction: column;
    min-height: 0; overflow: hidden;
  }
  .detail-scroll { flex: 1; overflow-y: auto; padding: 14px 16px 18px; display: flex; flex-direction: column; gap: 12px; }
  .step-header-block { display: flex; flex-direction: column; gap: 5px; }
  .step-kicker { display: flex; justify-content: space-between; align-items: center; font-family: var(--font-mono); font-size: 11px; color: var(--amber); }
  .step-h1 { font-size: 15.5px; font-weight: 700; line-height: 1.3; }

  .spec-strip { display: grid; grid-template-columns: repeat(3, 1fr); gap: 6px; }
  .spec-box { background: var(--bg-card); border: 1px solid var(--border); border-radius: 7px; padding: 6px 8px; }
  .spec-box .sk { font-size: 10px; color: var(--text-mute); margin-bottom: 2px; }
  .spec-box .sv { font-size: 12px; font-weight: 600; font-family: var(--font-mono); color: var(--text-main); }
  .spec-box .sv.hot { color: #fb923c; }

  .card { background: var(--bg-card); border: 1px solid var(--border); border-radius: 8px; padding: 10px 12px; }
  .card-title {
    font-size: 11px; font-weight: 700; color: var(--gold-bright); letter-spacing: 0.3px;
    margin-bottom: 6px; display: flex; justify-content: space-between; align-items: center;
  }
  .card p, .card li { font-size: 12px; color: #d6dbe5; line-height: 1.56; }
  .card ul { padding-left: 16px; display: flex; flex-direction: column; gap: 5px; }
  .card code {
    font-family: var(--font-mono); font-size: 11px;
    background: #12151a; padding: 1px 4px; border-radius: 4px; color: #fcd34d;
  }

  .card-danger { background: var(--crimson-soft); border: 1px solid rgba(239, 68, 68, 0.45); }
  .card-danger .card-title { color: #fca5a5; }
  .card-danger p, .card-danger li { color: #fee2e2; }

  .ref-table {
    width: 100%; border-collapse: collapse; margin-top: 6px; font-size: 11px;
  }
  .ref-table th, .ref-table td {
    border: 1px solid var(--border); padding: 4px 6px; text-align: left; vertical-align: top;
  }
  .ref-table th { background: #14171d; color: var(--gold-bright); font-weight: 600; }
  .ref-table td { color: #d6dbe5; line-height: 1.42; font-family: var(--font-mono); font-size: 10.5px; }
  .ref-table tbody tr { cursor: pointer; }
  .ref-table tbody tr:hover { background: rgba(245, 158, 11, 0.09); }

  .micro-diagram { background: #12151a; border: 1px solid var(--border); border-radius: 7px; padding: 8px; margin-top: 6px; }
  .micro-diagram svg { width: 100%; height: auto; display: block; }

  .checklist { display: flex; flex-direction: column; gap: 5px; }
  .chk-row {
    display: flex; align-items: flex-start; gap: 8px;
    padding: 6px 8px; border-radius: 6px;
    background: #14171d; border: 1px solid var(--border); cursor: pointer;
  }
  .chk-row:hover { border-color: var(--border-strong); }
  .chk-row input { margin-top: 3px; accent-color: var(--emerald); cursor: pointer; }
  .chk-row.checked span { color: var(--text-mute); text-decoration: line-through; }
  .chk-row span { font-size: 12px; line-height: 1.45; }

  .chip-wrap { display: flex; flex-wrap: wrap; gap: 5px; max-height: 108px; overflow-y: auto; }
  .comp-chip {
    font-family: var(--font-mono); font-size: 11px; padding: 2px 7px; border-radius: 5px;
    background: #12151a; border: 1px solid var(--border); color: var(--text-sub); cursor: pointer;
  }
  .comp-chip:hover { border-color: var(--amber); color: var(--amber); }
  .comp-chip.dnp { opacity: 0.42; text-decoration: line-through; }

  .detail-foot {
    padding: 10px 14px; border-top: 1px solid var(--border); background: #14171c;
    display: flex; gap: 8px; align-items: center;
  }
  .btn-nav {
    background: var(--bg-card); border: 1px solid var(--border-strong); color: var(--text-main);
    padding: 8px 12px; border-radius: 7px; font-size: 12px; cursor: pointer;
  }
  .btn-nav:hover:not(:disabled) { border-color: var(--gold); }
  .btn-nav:disabled { opacity: 0.38; cursor: not-allowed; }
  .btn-complete {
    flex: 1; background: linear-gradient(180deg, #d97706, #b45309);
    border: 1px solid #f59e0b; color: #fffbeb; font-weight: 600;
    padding: 8px 14px; border-radius: 7px; font-size: 12.5px; cursor: pointer;
  }
  .btn-complete:hover { filter: brightness(1.08); }
  .btn-complete.is-done { background: linear-gradient(180deg, #15803d, #166534); border-color: #22c55e; }

  @keyframes pulseHalo {
    0%, 100% { opacity: 0.92; stroke-width: 0.48; }
    50% { opacity: 0.35; stroke-width: 0.85; }
  }
  .active-halo { animation: pulseHalo 1.7s ease-in-out infinite; }

  ::-webkit-scrollbar { width: 6px; height: 6px; }
  ::-webkit-scrollbar-track { background: transparent; }
  ::-webkit-scrollbar-thumb { background: #2e3440; border-radius: 3px; }
  ::-webkit-scrollbar-thumb:hover { background: #434c5e; }

  @media (max-width: 1120px) {
    .main { grid-template-columns: 225px minmax(0, 1fr) 340px; }
    .brand-sub { display: none; }
  }
  @media (max-width: 860px) {
    html, body { overflow: auto; }
    .app { height: auto; min-height: 100vh; }
    .main { grid-template-columns: 1fr; grid-template-rows: auto 56vh auto; }
    .rail { max-height: 220px; border-right: none; border-bottom: 1px solid var(--border); }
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
        <div class="brand-title">Sofle-Dongle v1 交互式焊接顺序指南</div>
        <div class="brand-sub">Mini Macintosh 2.0" IPS · 54×56mm 绿油沉金真实走线 · 1:1 坐标映射 · zomosky</div>
      </div>
    </div>

    <div class="controls-group">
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
    <!-- LEFT RAIL: 9 STEPS -->
    <aside class="rail">
      <div class="rail-head">
        <h2>焊接顺序（由矮到高）</h2>
        <span id="railBoardTag">54×56mm</span>
      </div>
      <div id="stepList" class="step-list"></div>
    </aside>

    <!-- CENTER STAGE: REAL RENDERED PCB -->
    <section class="stage-wrap">
      <div class="stage-hud-top">
        <div class="face-banner">
          <div class="face-banner-row">
            <span id="faceDot" class="face-dot"></span>
            <span id="faceLabel" class="face-label">当前朝上：背面 B.Cu (-Z 贴片与主控面)</span>
          </div>
          <div id="faceCue" class="face-cue">LED1/LED2 朝上 · 点击任意器件/焊盘查网络与封装（滚轮缩放 / 拖拽平移）</div>
        </div>

        <div class="stage-tools">
          <button class="tool-btn" onclick="toggleFace()" title="翻面查看正面/背面 (快捷键 F)">翻面</button>
          <button class="tool-btn" onclick="rotateBy(-90)" title="逆时针转 90°">↺ -90°</button>
          <button class="tool-btn" onclick="rotateBy(90)" title="顺时针转 90° (快捷键 R)">↻ +90°</button>
          <button id="btnRealPcb" class="tool-btn active" onclick="toggleRealPcb()" title="切换真实绿油沉金PCB / 纯矢量图">真实PCB图</button>
          <button id="btnSoldered" class="tool-btn active" onclick="toggleSoldered()" title="显示已完成步骤的已焊实物元件 (快捷键 S)">已焊实物</button>
          <button id="btnXray" class="tool-btn" onclick="toggleXray()" title="透视对面真实铜层 (快捷键 X)">透视背面</button>
          <button class="tool-btn" onclick="resetView()" title="双击画布也可复位视图">复位视图</button>
        </div>
      </div>

      <!-- FLOATING COMPONENT INSPECTOR -->
      <div id="inspector" class="inspector">
        <div class="insp-head">
          <span id="inspRef" class="insp-ref">U2</span>
          <button class="insp-close" onclick="closeInspector()">✕</button>
        </div>
        <div id="inspGrid" class="insp-grid"></div>
        <div id="inspPads" class="insp-pads"></div>
      </div>

      <div id="canvasViewport" class="canvas-viewport">
        <svg id="pcbSvg" viewBox="-12 -10 78 76" xmlns="http://www.w3.org/2000/svg">
          <defs>
            <linearGradient id="pcbMatteGrad" x1="0%" y1="0%" x2="100%" y2="100%">
              <stop offset="0%" stop-color="#14532d" />
              <stop offset="100%" stop-color="#092c19" />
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
              <feDropShadow dx="0.18" dy="0.25" stdDeviation="0.24" flood-color="#000000" flood-opacity="0.55" />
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
          <span class="leg-item"><span class="leg-sw" style="background:#cbd5e1;border:1px solid #22c55e;"></span>已焊实物</span>
          <span class="leg-item"><span class="leg-sw" style="background:#ef4444;"></span>Pin 1 / 极性红线</span>
        </div>
      </div>
    </section>

    <!-- RIGHT PANEL: STEP GUIDE & CHECKLIST -->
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

const STORAGE_KEY = 'sofle_dongle_v1_rev22_soldering_workbench';

const state = {
  batMode: 'cn1',     // 'cn1' (Molex 1.25mm connector) | 'wire' (bare wires on PAD_BPLUS/PAD_BMINUS)
  populateExp: false, // J_EXP + R_LED_EXP (DNP by default because rear shell is sealed)
  stepIdx: 0,
  batchIdx: 0,
  viewFace: 'B.Cu',   // 'B.Cu' (rear -Z) | 'F.Cu' (front +Z)
  rotDeg: 0,
  realPcb: true,
  showSoldered: true,
  xray: false,
  panX: 0,
  panY: 0,
  zoom: 1.0,
  selectedRef: null,
  doneSteps: {},
  doneChecks: {},
};

const compByRef = Object.fromEntries(PCB.components.map(c => [c.ref, c]));

// Coordinate transform matching out/textures/pcb_{top,bot}_color.png 100.0%
// Top (F.Cu):   vx = x_mm,           vy = 56 - y_mm
// Bot (B.Cu):   vx = 54 - x_mm,      vy = 56 - y_mm  (rear-viewer natural silkscreen)
function toViewXY(x, y, face) {
  const vx = face === 'B.Cu' ? (PCB.width_mm - x) : x;
  const vy = PCB.height_mm - y;
  return [vx, vy];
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
  } catch (_) {}
}

function persist() {
  try {
    localStorage.setItem(STORAGE_KEY, JSON.stringify({
      doneSteps: state.doneSteps,
      doneChecks: state.doneChecks,
      batMode: state.batMode,
      populateExp: state.populateExp,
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
      title: '焊前核查、充电红线与 Rev 2.2.1 彩虹环自检',
      shortTitle: '焊前核查与红线',
      face: 'B.Cu',
      heightTag: '0.0 mm',
      temp: '暂不开烙铁',
      faceTag: '背面检查',
      warnTag: '必看红线',
      refs: ['U1', 'JP_BAT_RAW', 'PAD_MCU_BPLUS', 'SW_PWR', 'Q_RGB'],
      whyOrder: '开工前花 2 分钟确认 4 个关键点：ProMicro 充电电流（禁止短接 BOOST）、实测主控 RAW↔B+ 通断（决定短接 JP_BAT_RAW 还是飞线 PAD_MCU_BPLUS）、U1 朝向以及 9 颗 Sofle 同款 SK6812MINI-E 控温焊接要点。',
      technique: [
        '<strong>① 禁止短接 ProMicro <code>BOOST</code> 焊盘（硬红线）</strong>：保持 nRF52840 默认 <code>100 mA</code> 充电电流，绝不可短接 <code>BOOST</code>（500 mA），同时 ZMK 固件保持 <code>BRT_MAX=40%</code>，保护 <code>ALPS SSSS811101</code>（300 mA 额定）电源开关。',
        '<strong>② 先测主控 <code>RAW ↔ B+</code> 再决定是否短接 <code>JP_BAT_RAW</code>（锂电安全红线！）</strong>：用万用表蜂鸣档测你手头 ProMicro 主控的 <code>Pin 24 (RAW)</code> 与 <code>B+</code> 焊盘——<strong>若 0 Ω 导通</strong>（标准 nice!nano v2 与标准 SuperMini nRF52840 均为导通），可安全短接 <code>JP_BAT_RAW</code> 实现零飞线；<strong>若不通（部分非标克隆板 RAW=5V VBUS）</strong>，<strong>严禁短接 <code>JP_BAT_RAW</code></strong>，改用板载 <code>PAD_MCU_BPLUS</code> 短飞一根 8 mm 线直连主控 <code>B+</code>！',
        '<strong>③ <code>U1</code> 朝向与 9 颗 <code>SK6812MINI-E</code> + <code>AO3401A</code></strong>：<code>U1</code> 的 <strong>USB-C 口朝左伸出板边</strong>、芯片面朝向后壳；上额/侧翼 5 颗（<code>LED1/2/7/8/9</code>）焊正面照亮半透壳，下巴 4 颗（<code>LED3..LED6</code>）焊背面齐平向前透出正面缝隙；由 <code>Q_RGB (AO3401A)</code> 独立断电，关灯严格 <code>0.000 mA</code> 漏电！',
        '<strong>④ 电池方案已同步</strong>：本页顶部当前选择 <strong>' + (wireBat ? '裸线直焊 B+/B-（适配 704050/804050 裸线电池，受 SW_PWR 控制）' : 'CN1 插座版（官方 C272975 含固定耳，适配 1.25mm 2P 带端子电池）') + '</strong>，下方步骤与高亮已自动联动。',
      ],
      danger: '⚠️ 绝不可短接 ProMicro <code>BOOST</code>；若未用万用表确认手头主控 <code>RAW ↔ B+</code> 为 0 Ω，严禁短接 <code>JP_BAT_RAW</code>！全部 37 颗器件焊完并完成冷态短路排查前，严禁插电池或插 USB！',
      diagram: 'prep_check',
      checks: [
        '已核对 ProMicro nRF52840 板上 BOOST 焊盘保持断开（100 mA 充电）',
        '已用万用表实测手头主控 RAW ↔ B+ 通断（0 Ω 导通→短接 JP_BAT_RAW；不通→保持断开并改接 PAD_MCU_BPLUS）',
        '已核对 Rev 2.2.1 BOM：U2(W25Q128)、9× SK6812MINI-E (C5149201)、Q_RGB (AO3401A C15127)、RSW1 (侧按 C136662)、SW1 (凯华 Choc V1 C5333465) 齐备',
      ],
      batches: [
        { label: '整板背面总览', face: 'B.Cu', filter: null, zoomTo: null },
        { label: '🔍 放大 U1 & PAD_MCU_BPLUS', face: 'B.Cu', filter: ['U1', 'PAD_MCU_BPLUS'], zoomTo: { ref: 'PAD_MCU_BPLUS', zoom: 2.2 } },
        { label: '🔍 放大 JP_BAT_RAW & SW_PWR', face: 'B.Cu', filter: ['JP_BAT_RAW', 'SW_PWR'], zoomTo: { ref: 'JP_BAT_RAW', zoom: 2.6 } },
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
      refs: ['Q_RGB', 'R_RGB_PU', 'R_RGB_DIN', 'R_FL_CS', 'R_BL1', 'R_BL2', 'C1', 'C2', 'C3', 'C4', 'C5', 'C6', 'R_LED_EXP'],
      whyOrder: 'Rev 2.2 升级单线寻址后，背面阻容直接从 20 颗精简至 11 颗阻容 + 1 颗 SOT-23 断电管 Q_RGB（AO3401A），高度仅 0.55–1.25 mm，10 分钟即可全部搞定！',
      technique: [
        '<strong>① <code>Q_RGB</code> (<code>AO3401A</code> · 官方 <code>C15127</code> SOT-23)</strong>：三脚封装天然防呆（1 脚侧单脚 = <code>Pin 3 Drain → VCC_RGB</code>，另一侧双脚 = <code>Pin 1 Gate</code> 与 <code>Pin 2 Source → VCC</code>），先固定单脚对齐再补焊双脚！',
        '<strong>② 彩虹灯环配套阻容（4 颗）</strong>：<code>R_RGB_PU (100kΩ)</code> 紧贴 Q_RGB 右侧防上电误亮；<code>R_RGB_DIN (330Ω)</code> 紧贴 Q_RGB 左侧做数据阻尼与防倒灌；<code>C5 / C6 (100nF)</code> 分别负责上额与下巴 <code>VCC_RGB</code> 去耦。',
        '<strong>③ 唯一 0805 器件</strong>：<code>C1 (10µF)</code> 位于 <code>U1</code> 下方电源入口，体积比 0603 略大一号，肉眼极易辨认。',
        expOn
          ? '<strong>已启用扩展口</strong>：顺手焊上 <code>R_LED_EXP (330Ω)</code>（位于 J_EXP 左侧）。'
          : '<strong>默认封闭后壳</strong>：<code>R_LED_EXP (330Ω)</code> 留空不焊（DNP）。',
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
        { label: '全部背面阻容 & Q_RGB', face: 'B.Cu', filter: null, zoomTo: null },
        { label: '🔍 放大灯环断电区 (Q_RGB)', face: 'B.Cu', filter: ['Q_RGB', 'R_RGB_PU', 'R_RGB_DIN', 'C5'], zoomTo: { ref: 'Q_RGB', zoom: 2.3 } },
        { label: '🔍 Flash & 背光阻容', face: 'B.Cu', filter: ['R_FL_CS', 'R_BL1', 'R_BL2', 'C3', 'C4'], zoomTo: { ref: 'R_BL1', zoom: 2.2 } },
        { label: '🔍 主控与下巴滤波 (C1/C2/C6)', face: 'B.Cu', filter: ['C1', 'C2', 'C6', 'R_LED_EXP'], zoomTo: { ref: 'C1', zoom: 2.0 } },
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
        '<strong>认准 Pin 1 圆点朝向（官方封装实测！）</strong>：在背面 (B.Cu) 视图下，<code>U2</code> 的 <strong>Pin 1 (/CS，红色高亮焊盘)</strong> 位于芯片的<strong>右下角</strong>（靠近 <code>R_FL_CS</code> 与 <code>U1</code> 一侧）；Pin 4 (GND) 在右上角，Pin 5 (MOSI) 在左上角，Pin 8 (VCC) 在左下角。',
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
        { label: '🔍 放大 U2 (SOIC-8)', face: 'B.Cu', filter: ['U2'], zoomTo: { ref: 'U2', zoom: 2.8 } },
        { label: '整板背面', face: 'B.Cu', filter: null, zoomTo: null },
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
      whyOrder: '这组背面机械器件均已导入嘉立创官方封装（含全部定位孔与接地固定耳），高度 1.4–1.85 mm，一次焊完后背面除 Choc 轴座与 U1 主控外全部落定。',
      technique: [
        '<strong>① <code>SW_PWR</code> (原装 ALPS SSSS811101 · C109335)</strong>：先将底部两颗定位柱对准板边两个 0.9mm 定位孔压平，<strong>先焊 4 个金属外壳 GND 固定耳</strong>，再精焊内侧 3 个非对称信号焊盘。实板方向：拨柄<strong>向上拨 = ON</strong>（导通 Pin 1–2），<strong>向下拨 = OFF</strong>！',
        '<strong>② <code>RSW1</code> (常见侧按轻触开关 K2-1114SA-A4SW-06 · C136662)</strong>：4 脚卧贴侧按开关（4.8×3.5×1.65mm），双定位柱入孔、黑色按键帽朝右侧板边伸出，与外壳复位销保留 0.35mm 精准防误触间隙！',
        wireBat
          ? '<strong>③ 裸线锂电池方案（已选）</strong>：<code>CN1</code> 留空不焊！<code>PAD_BPLUS</code> 接在 <code>SW_PWR</code> 之前的 <code>B_RAW_POS</code>（受总开关控制），请留到第 08 步冷态验收无短路后再把电池红线焊到 <code>B+</code>、黑线焊到 <code>B-</code>。'
          : '<strong>③ <code>CN1</code> (A1254WR-S-2P 1.25mm 电池座 · C272975)</strong>：开口朝<strong>上方 (+Y)</strong> 贴装，先焊两侧大面积 <code>MP1/MP2</code> 接地固定耳防插拔掉盘，再精焊下方 2 脚。背面视图中<strong>右脚 = Pin 1 (<code>B+</code> 红线)</strong>、<strong>左脚 = Pin 2 (<code>GND</code> 黑线)</strong>！',
        '<strong>④ 核验后处理 <code>JP_BAT_RAW</code> / <code>PAD_MCU_BPLUS</code></strong>：已测主控 <code>RAW ↔ B+</code> 为 <code>0 Ω</code> 导通时，用饱满锡球短接 <code>JP_BAT_RAW</code>（免飞线）；若非标克隆板 <code>RAW=5V</code> 与 <code>B+</code> 隔离，则<strong>保持 <code>JP_BAT_RAW</code> 断开</strong>，待装好 <code>U1</code> 后用 8 mm 硅胶线连接 <code>PAD_MCU_BPLUS → 主控 B+</code>！',
      ],
      danger: '焊接 <code>SW_PWR</code> 时切勿让助焊剂流进开关滑槽！插接 <code>CN1</code> 电池端子前务必用肉眼和万用表核对红/黑线极性（市售 1.25mm 电池存在正反向两种线序，插反必烧！）。',
      checks: [
        '已焊 SW_PWR (官方 C109335)，双定位柱完全入孔，4 个接地固定耳焊牢，向上 ON / 向下 OFF 拨动清脆',
        '已焊 RSW1 (官方 C136662 侧按轻触开关)，4 脚焊牢、按键帽朝板边回弹清脆',
        wireBat
          ? '已确认 CN1 留空不焊，PAD_B+ / PAD_B- 留待冷态验收后焊裸线电池（受 SW_PWR 控制）'
          : '已焊 CN1 (官方 C272975)，MP1/MP2 固定耳焊牢、开口朝上，已核对右脚 B+ / 左脚 B-',
        '已按实测结果处理 JP_BAT_RAW（RAW==B+ 时锡桥短接；RAW≠B+ 时保持断开并预留 PAD_MCU_BPLUS 飞线）',
      ],
      batches: [
        { label: '本步全部器件', face: 'B.Cu', filter: null, zoomTo: null },
        { label: '🔍 放大 SW_PWR & JP_BAT', face: 'B.Cu', filter: ['SW_PWR', 'JP_BAT_RAW', 'PAD_BPLUS', 'PAD_BMINUS'], zoomTo: { ref: 'SW_PWR', zoom: 2.3 } },
        { label: '🔍 放大 PAD_MCU_BPLUS (主控旁)', face: 'B.Cu', filter: ['PAD_MCU_BPLUS', 'U1'], zoomTo: { ref: 'PAD_MCU_BPLUS', zoom: 2.4 } },
        { label: '🔍 放大 CN1 & RSW1', face: 'B.Cu', filter: ['CN1', 'RSW1'], zoomTo: { ref: 'CN1', zoom: 2.3 } },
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
        '<strong>① 官方封装零镜像误差 (C5333465)</strong>：使用凯华 Choc V1 矮轴热插拔座（非 MX 座！），Rev 2.0 已采用嘉立创官方封装并与正面 5 颗 PG1350 轴孔 100% 精准咬合，两个塑胶定位柱直接卡入 3.0mm 大孔。',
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
        { label: '🔍 放大 SW1 轴座', face: 'B.Cu', filter: ['SW1'], zoomTo: { ref: 'SW1', zoom: 2.3 } },
        { label: '整板背面', face: 'B.Cu', filter: null, zoomTo: null },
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
        '<strong>① 认准唯一红线极性：斜角缺口脚 = Pin 1 (GND，红色高亮焊盘)！</strong>：官方 <code>C5149201</code> 封装实测 <code>1=GND (斜角脚) · 2=DIN · 3=VDD · 4=DOUT</code>。下巴 4 颗存在不同旋转角度（<code>LED3/4: 270°</code>、<code>LED5: 180°</code>、<code>LED6: 90°</code>），<strong>务必逐颗核对画布上的红色高亮圆圈 (Pin 1 GND) 与灯珠金属脚的 45° 斜角缺口完全重合！</strong>',
        '<strong>② 先在背面 (B.Cu) 焊下巴 4 颗 (<code>LED3 / LED4 / LED5 / LED6</code>)</strong>：发光透镜朝下沉入 PCB 槽孔，面向麦金塔正面缝隙（正面凸起 0.00 mm，零干涉且不透光 PETG 亦清晰透光）。',
        '<strong>③ 翻至正面 (F.Cu) 焊上额 & 侧翼 5 颗 (<code>LED1 / LED2 / LED7 / LED8 / LED9</code>)</strong>：5 颗均为 0° 统一朝向，红色 <code>Pin 1 (GND)</code> 全部在<strong>左下角</strong>，发光透镜沉入槽孔向后照亮整片半透 CRT 穹顶与左右侧翼！',
        '<strong>④ Sofle 同款防烫手法（≤ 290°C）</strong>：烙铁降至 <strong>270–290°C</strong>（强烈推荐含铅细锡丝 63/37），每脚接触 <strong>&lt; 2 秒</strong>，焊完一脚立刻停顿散热再焊对角，切忌长时间炙烤环氧灯体！',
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
        { label: '① 背面 B.Cu 下巴 4 颗 (LED3–6)', face: 'B.Cu', filter: ['LED3', 'LED4', 'LED5', 'LED6'], zoomTo: null },
        { label: '② 翻面 F.Cu 上额/侧翼 5 颗 (LED1/2/7/8/9)', face: 'F.Cu', filter: ['LED1', 'LED2', 'LED7', 'LED8', 'LED9'], zoomTo: null },
        { label: '🔍 放大顶额 3 颗 (LED8/9/1)', face: 'F.Cu', filter: ['LED8', 'LED9', 'LED1'], zoomTo: { ref: 'LED9', zoom: 2.0 } },
        { label: '🔍 放大下巴 4 颗 (LED3–6)', face: 'B.Cu', filter: ['LED3', 'LED4', 'LED5', 'LED6'], zoomTo: { ref: 'LED4', zoom: 1.7 } },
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
        { label: '🔍 放大下巴微动区', face: 'F.Cu', filter: ['SW2', 'SW3', 'SW4'], zoomTo: { ref: 'SW3', zoom: 2.5 } },
        { label: '整板正面', face: 'F.Cu', filter: null, zoomTo: null },
      ],
    },
    {
      id: 'promicro',
      num: '07',
      title: '主控 U1 ProMicro 焊接 & 正面强制剪脚 ≤0.7mm',
      shortTitle: 'U1 主控 & 剪脚绝缘',
      face: 'B.Cu',
      heightTag: '7.34 mm',
      temp: '340–350°C',
      faceTag: '背面装/正面剪',
      warnTag: '剪脚绝缘红线',
      refs: ['U1'],
      whyOrder: 'U1 ProMicro nRF52840 装在背面 (B.Cu) 且整体高度 7.34 mm，必须在所有贴片件焊完之后、2.0" 彩屏盖住正面之前焊接——因为必须翻到正面把穿板 24 根排针脚齐根剪平并贴 Kapton 胶带！',
      technique: [
        '<strong>① 核对 Rev 2.0 朝向（USB-C 朝左板边、元件面朝外！）</strong>：将两排 1×12P 2.54mm 排针从背面插入 <code>U1</code>，放上 ProMicro nRF52840，使 <strong>USB-C 接口位于板边 <code>x=0</code>（背面视图右侧边缘）</strong>、芯片与 USB-C 朝向后壳。焊前最后用万用表确认 <code>RAW</code> 对准 <code>Pin 24</code>！',
        '<strong>② 保持平行贴合</strong>：先点焊对角 2 针（Pin 1 与 Pin 13），检查 ProMicro 与载板完全平行无歪斜，再将其余 22 针正反两面焊牢。',
        '<strong>③ 翻至正面齐根剪脚 ≤ 0.7 mm（强制！）</strong>：点击下方「切至正面检查剪脚」按钮，用锋利水口钳贴着正面焊点将 24 根多余针脚<strong>全部剪至 ≤ 0.7 mm 高度</strong>！',
        '<strong>④ 贴 Kapton 高温绝缘胶带（强制！）</strong>：在正面 <code>U1</code> 两排剪平焊点上方（及彩屏模组背面）横向粘贴 <strong>Kapton 高温绝缘胶带</strong>，杜绝 2.0" 彩屏背面 SMD 与主控针脚短路！',
      ],
      danger: '<strong>双重红线：</strong>① 2.0 寸彩屏正压在 <code>U1</code> 正面 24 针上方，若不剪脚至 ≤ 0.7 mm 且不贴 Kapton 胶带，彩屏背面极易短路！② 剪脚时用手指轻压针尖防飞溅伤眼。',
      diagram: 'trim_kapton',
      checks: [
        '已确认 ProMicro USB-C 朝左侧板边 (x=0)、芯片朝外，RAW 脚对准 Pin 24，且 BOOST 保持未短接',
        'U1 24 根排针正反两面均已焊牢无连锡（重点复查 VCC / RST / GND / RAW）',
        '已翻至正面将全部 24 根穿板针脚齐根剪至 ≤ 0.7 mm',
        '已在正面 U1 焊点区贴好 Kapton 高温绝缘胶带',
      ],
      batches: [
        { label: '背面 B.Cu 安装 U1', face: 'B.Cu', filter: ['U1'], zoomTo: { ref: 'U1', zoom: 1.7 } },
        { label: '🔄 切至正面 F.Cu 剪脚 & 贴绝缘', face: 'F.Cu', filter: ['U1'], zoomTo: { ref: 'U1', zoom: 1.7 }, showKaptonGuide: true },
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
        '<strong>① 原装 2.54mm 8P 排针保留塑料座直焊（零魔改！）</strong>：将随屏附带的 1×8P 2.54mm 排针<strong>保留黑色塑料隔柱原样</strong>穿过正面右侧 <code>J_LCD</code> 8 孔，外型已与 <code>67.6 × 36.8 × 65.6 mm</code> 麦金塔外壳 74/74 项 3D 零干涉验证通过。',
        '<strong>② 逐脚核对 8P 线序（从上到下）</strong>：<code>1:GND · 2:VCC · 3:SCL · 4:SDA · 5:RES · 6:DC · 7:CS · 8:BLK</code>——与金逸晨 <code>GMT020-02-8P</code> 丝印 100% 一致！',
        '<strong>③ 调平再满焊</strong>：先仅焊 <code>Pin 1 (GND)</code> 1 脚 → 目测彩屏四边与载板平行无歪斜 → 再焊完其余 7 脚，并修剪背面 <code>J_LCD</code> 过长针脚。',
        '<strong>④ 插入凯华 Choc V1 矮轴</strong>：左手从背面稳稳托住 <code>SW1</code> 热插拔座，右手从正面将 Choc V1 茶轴垂直压入到底。',
        '<strong>⑤ 通电前冷态 4 项必检（断电测！）</strong>：逐一核对下方勾选清单，全部过关后再插/焊电池（603450 / 704050 / 804050 均兼容，隔板防穿刺）并插 USB-C 刷入 <code>sofle_v21_dongle_studio.uf2</code>！',
      ],
      danger: '<strong>通电前必测！</strong>若 <code>VCC ↔ GND</code>、<code>VCC_RGB ↔ GND</code> 或 <code>B+ ↔ B-</code> 阻值接近 0 Ω，严禁插 USB 或锂电池，先查 <code>U1</code>、<code>U2</code>、<code>Q_RGB</code>、9× <code>SK6812MINI-E</code> 与 <code>J_LCD</code> 连锡！',
      diagram: 'lcd_pinout',
      checks: [
        '已确认 J_LCD 8 针顺序（上→下）：GND / VCC / SCL / SDA / RES / DC / CS / BLK 与彩屏丝印完全一致',
        '彩屏已保留原装 2.54mm 黑色塑料座直焊且水平无歪斜，背面 J_LCD 针脚已修剪',
        '【冷态必检 1】万用表测 VCC ↔ GND 与 VCC_RGB ↔ GND 阻值均 > 10 kΩ（无短路）',
        '【冷态必检 2】万用表测电池 B+ ↔ B- 阻值 > 10 kΩ，拨动 SW_PWR 向上 ON 导通、向下 OFF 断开',
        '【冷态必检 3】托住背面 SW1 座压入 Choc V1 矮轴，按下 SW1.1 ↔ GND 导通；SW2/3/4 正常触发',
        '【上电首测】先不接电池仅插 USB-C：双击侧按 RSW1 弹出 NICENANO U 盘，刷入固件确认彩屏与 9 颗 360° 彩虹灯环点亮后再接电池装壳！',
      ],
      batches: [
        { label: '正面 F.Cu 安装 2.0" 彩屏', face: 'F.Cu', filter: ['J_LCD', 'SW1'], zoomTo: null },
        { label: '🔍 放大 J_LCD 8P 排针', face: 'F.Cu', filter: ['J_LCD'], zoomTo: { ref: 'J_LCD', zoom: 2.3 } },
        { label: '🔄 切至背面检查 J_LCD 剪脚', face: 'B.Cu', filter: ['J_LCD'], zoomTo: { ref: 'J_LCD', zoom: 2.3 } },
      ],
    },
  ];
}

// ---------------------------------------------------------------------------
// Inline Micro-Diagrams (Right Detail Panel)
// ---------------------------------------------------------------------------
function renderMicroDiagram(kind) {
  if (kind === 'prep_check') {
    return `<div class="micro-diagram"><svg viewBox="0 0 320 96" xmlns="http://www.w3.org/2000/svg">
      <rect x="4" y="6" width="148" height="84" rx="6" fill="#171b23" stroke="#ef4444" stroke-width="1"/>
      <text x="78" y="22" fill="#fca5a5" font-size="10.5" font-weight="700" text-anchor="middle">ProMicro 充电红线</text>
      <rect x="18" y="34" width="17" height="14" rx="2" fill="#d4a84f"/>
      <rect x="41" y="34" width="17" height="14" rx="2" fill="#d4a84f"/>
      <line x1="38" y1="30" x2="38" y2="52" stroke="#ef4444" stroke-width="1.6" stroke-dasharray="2 2"/>
      <text x="38" y="62" fill="#fca5a5" font-family="monospace" font-size="8" text-anchor="middle">BOOST 保持断开</text>
      <text x="112" y="43" fill="#4ade80" font-family="monospace" font-size="10" font-weight="700" text-anchor="middle">100 mA</text>
      <text x="112" y="57" fill="#94a3b8" font-size="8" text-anchor="middle">保护 300mA ALPS</text>
      <text x="78" y="80" fill="#cbd5e1" font-size="8.5" text-anchor="middle">绝不短接 500mA 加速焊盘</text>

      <rect x="166" y="6" width="150" height="84" rx="6" fill="#171b23" stroke="#f59e0b" stroke-width="1"/>
      <text x="241" y="22" fill="#fcd34d" font-size="10.5" font-weight="700" text-anchor="middle">JP_BAT_RAW 电池通断</text>
      <rect x="184" y="36" width="22" height="16" rx="2" fill="#d4a84f"/>
      <rect x="214" y="36" width="22" height="16" rx="2" fill="#d4a84f"/>
      <ellipse cx="210" cy="44" rx="16" ry="8" fill="rgba(203,213,225,0.88)" stroke="#38bdf8" stroke-width="1.1"/>
      <text x="275" y="42" fill="#e2e8f0" font-family="monospace" font-size="9" text-anchor="middle">先测 RAW↔B+</text>
      <text x="275" y="54" fill="#94a3b8" font-family="monospace" font-size="8" text-anchor="middle">0Ω才短接</text>
      <text x="241" y="79" fill="#cbd5e1" font-size="8.5" text-anchor="middle">若不通则断开改飞 PAD_MCU_B+</text>
    </svg></div>`;
  }
  if (kind === 'rgb_sk6812') {
    return `<div class="micro-diagram"><svg viewBox="0 0 320 96" xmlns="http://www.w3.org/2000/svg">
      <text x="160" y="14" fill="#93c5fd" font-size="10" font-weight="700" text-anchor="middle">SK6812MINI-E (官方 C5149201) 焊面俯视极性图（270–290°C）</text>
      <g transform="translate(96, 55)">
        <!-- PCB cutout slot -->
        <rect x="-24" y="-20" width="48" height="40" rx="5" fill="#090b0f" stroke="#475569" stroke-width="1" stroke-dasharray="3 2"/>
        <!-- White LED reverse-mount body sitting in slot -->
        <rect x="-20" y="-16" width="40" height="32" rx="3" fill="#f8fafc" stroke="#64748b" stroke-width="1.2"/>
        <circle cx="0" cy="0" r="9" fill="#38bdf8" opacity="0.55" stroke="#a78bfa" stroke-width="1.2"/>
        <!-- 4 official C5149201 legs: Pin 1 (BL, chamfered!) = GND, Pin 2 (TL) = DIN, Pin 3 (TR) = VDD, Pin 4 (BR) = DOUT -->
        <rect x="-38" y="-14" width="18" height="8" rx="1.5" fill="#d4a84f"/>
        <polygon points="-38,6 -20,6 -20,14 -33,14 -38,10" fill="#ef4444" stroke="#fca5a5" stroke-width="1"/>
        <rect x="20" y="-14" width="18" height="8" rx="1.5" fill="#d4a84f"/>
        <rect x="20" y="6" width="18" height="8" rx="1.5" fill="#d4a84f"/>
        <text x="-43" y="-8" fill="#38bdf8" font-family="monospace" font-size="9" text-anchor="end">2:DIN</text>
        <text x="-43" y="13" fill="#fca5a5" font-family="monospace" font-size="9" font-weight="700" text-anchor="end">1:GND ★</text>
        <text x="43" y="-8" fill="#fcd34d" font-family="monospace" font-size="9" text-anchor="start">3:VDD</text>
        <text x="43" y="13" fill="#4ade80" font-family="monospace" font-size="9" text-anchor="start">4:DOUT</text>
      </g>
      <text x="242" y="40" fill="#fca5a5" font-size="9.5" font-weight="700" text-anchor="middle">★ 斜角缺口脚 = Pin 1 GND</text>
      <text x="242" y="56" fill="#e2e8f0" font-size="8.8" text-anchor="middle">逐颗对准画布红色圆圈</text>
      <text x="242" y="72" fill="#fcd34d" font-size="8.8" text-anchor="middle">≤290°C · 单脚 &lt; 2 秒</text>
    </svg></div>`;
  }
  if (kind === 'u2_soic8') {
    return `<div class="micro-diagram"><svg viewBox="0 0 320 98" xmlns="http://www.w3.org/2000/svg">
      <text x="160" y="14" fill="#93c5fd" font-size="10" font-weight="700" text-anchor="middle">W25Q128JVSIQ (SOIC-8) 背面 B.Cu 真实管脚图</text>
      <g transform="translate(160, 56)">
        <rect x="-26" y="-26" width="52" height="52" rx="3" fill="#1e2430" stroke="#64748b" stroke-width="1.2"/>
        <text x="0" y="3" fill="#cbd5e1" font-family="monospace" font-size="8.5" text-anchor="middle" font-weight="700">W25Q128</text>
        <!-- Pin 1 dot at BOTTOM-RIGHT -->
        <circle cx="17" cy="18" r="3.4" fill="#ef4444" stroke="#fecaca" stroke-width="0.9"/>
        <!-- Left pins: top->bot = 5, 6, 7, 8 -->
        <rect x="-40" y="-21" width="14" height="6" rx="1" fill="#cbd5e1"/><text x="-45" y="-15" fill="#93c5fd" font-family="monospace" font-size="8.5" text-anchor="end">5:SDA</text>
        <rect x="-40" y="-9" width="14" height="6" rx="1" fill="#cbd5e1"/><text x="-45" y="-3" fill="#93c5fd" font-family="monospace" font-size="8.5" text-anchor="end">6:SCL</text>
        <rect x="-40" y="3" width="14" height="6" rx="1" fill="#cbd5e1"/><text x="-45" y="9" fill="#fcd34d" font-family="monospace" font-size="8.5" text-anchor="end">7:VCC</text>
        <rect x="-40" y="15" width="14" height="6" rx="1" fill="#cbd5e1"/><text x="-45" y="21" fill="#fcd34d" font-family="monospace" font-size="8.5" text-anchor="end">8:VCC</text>
        <!-- Right pins: top->bot = 4, 3, 2, 1 -->
        <rect x="26" y="-21" width="14" height="6" rx="1" fill="#cbd5e1"/><text x="45" y="-15" fill="#94a3b8" font-family="monospace" font-size="8.5" text-anchor="start">4:GND</text>
        <rect x="26" y="-9" width="14" height="6" rx="1" fill="#cbd5e1"/><text x="45" y="-3" fill="#fcd34d" font-family="monospace" font-size="8.5" text-anchor="start">3:VCC</text>
        <rect x="26" y="3" width="14" height="6" rx="1" fill="#cbd5e1"/><text x="45" y="9" fill="#93c5fd" font-family="monospace" font-size="8.5" text-anchor="start">2:MISO</text>
        <rect x="26" y="15" width="14" height="6" rx="1" fill="#ef4444"/><text x="45" y="21" fill="#fca5a5" font-family="monospace" font-size="8.5" font-weight="700" text-anchor="start">1:/CS ★</text>
      </g>
    </svg></div>`;
  }
  if (kind === 'trim_kapton') {
    return `<div class="micro-diagram"><svg viewBox="0 0 320 94" xmlns="http://www.w3.org/2000/svg">
      <text x="160" y="14" fill="#fcd34d" font-size="10" font-weight="700" text-anchor="middle">侧面剖视：U1 穿板剪脚 ≤ 0.7 mm + Kapton 绝缘隔离</text>
      <!-- 2.0" LCD above -->
      <rect x="36" y="22" width="248" height="12" rx="2" fill="#1e3a8a" stroke="#60a5fa" stroke-width="1"/>
      <text x="160" y="31" fill="#dbeafe" font-family="monospace" font-size="8.5" text-anchor="middle">2.0" GMT020-02-8P 彩屏（原装 2.54mm 塑料座支撑）</text>
      <!-- Kapton strip -->
      <rect x="52" y="42" width="180" height="5" rx="1" fill="#f59e0b" opacity="0.88"/>
      <text x="242" y="47" fill="#fcd34d" font-size="8.5">← Kapton 绝缘带</text>
      <!-- Trimmed pins <=0.7mm -->
      <path d="M70,54 L76,47 L82,54 M102,54 L108,47 L114,54 M134,54 L140,47 L146,54 M166,54 L172,47 L178,54 M198,54 L204,47 L210,54" fill="#cbd5e1" stroke="#94a3b8" stroke-width="0.8"/>
      <!-- Main PCB 1.6mm -->
      <rect x="26" y="54" width="268" height="10" rx="1.5" fill="#14532d" stroke="#22c55e" stroke-width="0.8"/>
      <text x="160" y="62" fill="#bbf7d0" font-family="monospace" font-size="8" text-anchor="middle">载板 PCB (1.6mm) · 正面焊点 ≤ 0.7mm</text>
      <!-- ProMicro below -->
      <rect x="56" y="72" width="166" height="13" rx="2" fill="#172742" stroke="#38bdf8" stroke-width="0.9"/>
      <text x="139" y="81.5" fill="#93c5fd" font-family="monospace" font-size="8.5" text-anchor="middle">背面 U1 ProMicro nRF52840</text>
    </svg></div>`;
  }
  if (kind === 'lcd_pinout') {
    const pins = ['1:GND', '2:VCC', '3:SCL', '4:SDA', '5:RES', '6:DC', '7:CS', '8:BLK'];
    const cols = ['#94a3b8', '#ef4444', '#38bdf8', '#22c55e', '#f59e0b', '#a78bfa', '#f472b6', '#fde047'];
    return `<div class="micro-diagram"><svg viewBox="0 0 320 76" xmlns="http://www.w3.org/2000/svg">
      <text x="160" y="14" fill="#93c5fd" font-size="10" font-weight="700" text-anchor="middle">J_LCD 8P 排针线序核对（正面 F.Cu 右侧 · 从上到下）</text>
      ${pins.map((lbl, i) => {
        const x = 18 + i * 36.5;
        return `<rect x="${x}" y="24" width="32" height="22" rx="4" fill="#171b23" stroke="${cols[i]}" stroke-width="1"/>
          <circle cx="${x + 16}" cy="35" r="4.5" fill="#d4a84f"/><circle cx="${x + 16}" cy="35" r="2.2" fill="#0d1117"/>
          <text x="${x + 16}" y="61" fill="${cols[i]}" font-family="monospace" font-size="8.5" font-weight="700" text-anchor="middle">${lbl}</text>`;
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

  // 1. 0603 / 0805 Resistors & Capacitors (Step 01)
  if (['resistor', 'resistor_exp', 'capacitor'].includes(c.cat)) {
    if (!doneMap['passives'] || !onCompFace) return '';
    const is0805 = c.fp === 'C0805';
    const isCap = c.cat === 'capacitor';
    const bw = is0805 ? 2.15 : 1.65;
    const bh = is0805 ? 1.32 : 0.88;
    const capW = is0805 ? 0.52 : 0.38;
    const codeMap = { '1k': '102', '1.5k': '152', '680R': '681', '2.2k': '222', '10k': '103', '100R': '101', '100k': '104', '330R': '331' };
    const code = codeMap[c.val] || '';
    const isVert = Math.abs(c.rot % 180 - 90) < 15;
    return `<g transform="translate(${vx.toFixed(2)} ${vy.toFixed(2)})${isVert ? ' rotate(90)' : ''}" filter="url(#compShadow)" pointer-events="none">
      <rect x="${(-bw/2 - 0.14).toFixed(2)}" y="${(-bh/2 - 0.08).toFixed(2)}" width="${(capW + 0.18).toFixed(2)}" height="${(bh + 0.16).toFixed(2)}" rx="0.14" fill="url(#solderGrad)"/>
      <rect x="${(bw/2 - capW - 0.04).toFixed(2)}" y="${(-bh/2 - 0.08).toFixed(2)}" width="${(capW + 0.18).toFixed(2)}" height="${(bh + 0.16).toFixed(2)}" rx="0.14" fill="url(#solderGrad)"/>
      <rect x="${(-bw/2 + capW * 0.65).toFixed(2)}" y="${(-bh/2).toFixed(2)}" width="${(bw - capW * 1.3).toFixed(2)}" height="${bh.toFixed(2)}" rx="0.1" fill="${isCap ? 'url(#mlccGrad)' : '#171a21'}" stroke="#334155" stroke-width="0.08"/>
      ${!isCap && code ? `<text x="0" y="0.22" fill="#e2e8f0" font-family="monospace" font-size="0.58" text-anchor="middle" font-weight="700">${code}</text>` : ''}
    </g>`;
  }

  // 1b. Q_RGB AO3401A SOT-23 MOSFET (Step 01)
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

  // 2. 9x Perimeter SK6812MINI-E Addressable Rainbow LEDs (Step 05: visible from BOTH faces via cutout!)
  if (c.cat === 'rgb_led') {
    if (!doneMap['rgb_led']) return '';
    const idx = Math.max(0, Math.min(8, parseInt(c.ref.replace('LED', ''), 10) - 1 || 0));
    const rainbowCols = ['#f43f5e', '#fb923c', '#facc15', '#84cc16', '#10b981', '#06b6d4', '#3b82f6', '#8b5cf6', '#ec4899'];
    const glow = rainbowCols[idx];
    const isVert = Math.abs(c.rot % 180 - 90) < 15;
    const bw = isVert ? 2.85 : 3.25;
    const bh = isVert ? 3.25 : 2.85;
    if (!onCompFace) {
      // Opposite (emitting lens!) side: glowing rainbow lens shining straight out the 3.5x3.1mm cutout!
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

  // 3. U2 W25Q128JVSIQ SOIC-8 208mil (Step 03)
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

  // 4. SW_PWR ALPS SSSS811101 (Step 04)
  if (c.cat === 'power_switch') {
    if (!doneMap['rear_mech'] || !onCompFace) return '';
    const sigPads = c.pads.filter(p => p.n);
    const sigSolder = sigPads.map(p => {
      const [px, py] = toViewXY(p.x, p.y, face);
      return `<rect x="${(px - 0.72).toFixed(2)}" y="${(py - 0.36).toFixed(2)}" width="1.44" height="0.72" rx="0.14" fill="url(#solderGrad)"/>`;
    }).join('');
    return `<g pointer-events="none">${sigSolder}
      <g transform="translate(${vx.toFixed(2)} ${vy.toFixed(2)})" filter="url(#compShadow)">
        <!-- Black slide actuator sticking out left (-X_view = right board flank) -->
        <rect x="-3.15" y="-0.80" width="1.65" height="1.55" rx="0.22" fill="#18181b" stroke="#52525b" stroke-width="0.15"/>
        <!-- Brushed stainless shell -->
        <rect x="-1.55" y="-3.35" width="2.75" height="6.70" rx="0.26" fill="url(#metalGrad)" stroke="#475569" stroke-width="0.18"/>
        <circle cx="-0.15" cy="-1.5" r="0.32" fill="#64748b"/>
        <circle cx="-0.15" cy="1.5" r="0.32" fill="#64748b"/>
        <text x="-0.15" y="0.28" transform="rotate(-90 -0.15 0.28)" fill="#1e293b" font-family="monospace" font-size="0.95" text-anchor="middle" font-weight="700">ALPS</text>
      </g>
    </g>`;
  }

  // 5. RSW1 Side-Actuated Reset Switch K2-1114SA-A4SW-06 (Official C136662, 4.8x3.5mm, Step 03)
  if (c.cat === 'reset_switch') {
    if (!doneMap['rear_mech'] || !onCompFace) return '';
    return `<g transform="translate(${vx.toFixed(2)} ${vy.toFixed(2)})" filter="url(#compShadow)" pointer-events="none">
      <rect x="-1.35" y="-3.15" width="1.00" height="1.20" rx="0.16" fill="url(#solderGrad)"/>
      <rect x="0.35" y="-3.15" width="1.00" height="1.20" rx="0.16" fill="url(#solderGrad)"/>
      <rect x="-1.35" y="1.95" width="1.00" height="1.20" rx="0.16" fill="url(#solderGrad)"/>
      <rect x="0.35" y="1.95" width="1.00" height="1.20" rx="0.16" fill="url(#solderGrad)"/>
      <!-- Side-facing black tactile plunger sticking left (-X_view = +X board edge) -->
      <rect x="-2.60" y="-1.00" width="0.95" height="2.00" rx="0.22" fill="#18181b" stroke="#94a3b8" stroke-width="0.14"/>
      <rect x="-1.75" y="-2.40" width="3.50" height="4.80" rx="0.32" fill="url(#metalGrad)" stroke="#475569" stroke-width="0.16"/>
      <circle cx="0" cy="0" r="0.72" fill="#475569"/>
    </g>`;
  }

  // 6. CN1 A1254WR-S-2P Battery Socket (Step 04)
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

  // 7. JP_BAT_RAW Solder Bridge (Step 04)
  if (c.cat === 'solder_jumper') {
    if (!doneMap['rear_mech'] || !onCompFace) return '';
    return `<g filter="url(#compShadow)" pointer-events="none">
      <rect x="${(vx - 1.15).toFixed(2)}" y="${(vy - 0.62).toFixed(2)}" width="2.30" height="1.24" rx="0.56" fill="url(#solderGrad)" stroke="#38bdf8" stroke-width="0.16"/>
    </g>`;
  }

  // 8. SW1 Kailh Choc V1 Hot-Swap (Rear Step 05) + Choc V1 Brown Switch (Front Step 08)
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
        <!-- Choc V1 Brown dual-slot tactile stem -->
        <rect x="-4.1" y="-2.2" width="8.2" height="4.4" rx="0.4" fill="#92400e" stroke="#d97706" stroke-width="0.16"/>
        <rect x="-2.65" y="-1.1" width="1.1" height="2.2" fill="#1c1917"/>
        <rect x="1.55" y="-1.1" width="1.1" height="2.2" fill="#1c1917"/>
      </g>`;
    }
    return '';
  }

  // 9. J_EXP Optional 2x4P Header (Step 05)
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

  // 10. Front Tactile Switches SW2/SW3/SW4 (Step 06)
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

  // 11. U1 ProMicro nRF52840 (Step 07)
  if (c.cat === 'controller') {
    if (!doneMap['promicro']) return '';
    const vpts = c.pads.map(p => toViewXY(p.x, p.y, face));
    const xs = vpts.map(v => v[0]), ys = vpts.map(v => v[1]);
    const minX = Math.min(...xs), maxX = Math.max(...xs);
    const minY = Math.min(...ys), maxY = Math.max(...ys);

    if (face === 'F.Cu') {
      // Front side: 24 neatly trimmed silver solder domes (<=0.7mm) + translucent amber Kapton strip!
      return `<g pointer-events="none">
        ${vpts.map(([px, py]) => solderDot(px, py, 0.72, 0.72) + `<circle cx="${px.toFixed(2)}" cy="${py.toFixed(2)}" r="0.22" fill="#f8fafc"/>`).join('')}
        <rect x="${(minX - 1.6).toFixed(2)}" y="${(minY - 1.6).toFixed(2)}" width="${(maxX - minX + 3.2).toFixed(2)}" height="3.2" rx="0.4" fill="url(#kaptonGrad)" stroke="#f59e0b" stroke-width="0.16"/>
        <rect x="${(minX - 1.6).toFixed(2)}" y="${(maxY - 1.6).toFixed(2)}" width="${(maxX - minX + 3.2).toFixed(2)}" height="3.2" rx="0.4" fill="url(#kaptonGrad)" stroke="#f59e0b" stroke-width="0.16"/>
      </g>`;
    }

    // Rear side (B.Cu): Installed ProMicro nRF52840 with USB-C positioned at actual routed Pin 1/24 end!
    const p1 = c.pads.find(p => p.n === '1');
    const [p1vx] = p1 ? toViewXY(p1.x, p1.y, face) : [minX];
    const usbOnLeft = Math.abs(p1vx - minX) < Math.abs(p1vx - maxX);
    const cxm = (minX + maxX) / 2, cym = (minY + maxY) / 2;
    const mw = (maxX - minX) + 5.2, mh = (maxY - minY) + 2.75;
    const usbX = usbOnLeft ? (cxm - mw / 2 - 1.0) : (cxm + mw / 2 - 5.6);
    const antX = usbOnLeft ? (cxm + mw / 2 - 4.2) : (cxm - mw / 2 + 0.6);
    return `<g opacity="0.90" filter="url(#compShadow)" pointer-events="none">
      <rect x="${(cxm - mw / 2).toFixed(2)}" y="${(cym - mh / 2).toFixed(2)}" width="${mw.toFixed(2)}" height="${mh.toFixed(2)}" rx="0.7" fill="url(#mcuPcbGrad)" stroke="#38bdf8" stroke-width="0.24"/>
      <!-- USB-C metal shell at exact Pin 1/24 end -->
      <rect x="${usbX.toFixed(2)}" y="${(cym - 4.45).toFixed(2)}" width="6.60" height="8.90" rx="0.7" fill="url(#metalGrad)" stroke="#475569" stroke-width="0.2"/>
      <!-- Nordic nRF52840 QFN chip -->
      <rect x="${(cxm - 3.6).toFixed(2)}" y="${(cym - 3.6).toFixed(2)}" width="7.2" height="7.2" rx="0.3" fill="#111827" stroke="#64748b" stroke-width="0.16"/>
      <text x="${cxm.toFixed(2)}" y="${(cym + 0.6).toFixed(2)}" fill="#93c5fd" font-family="monospace" font-size="1.25" text-anchor="middle" font-weight="700">nRF52840</text>
      <!-- Gold BLE antenna end -->
      <rect x="${antX.toFixed(2)}" y="${(cym - 5.2).toFixed(2)}" width="3.6" height="10.4" rx="0.3" fill="none" stroke="#d4a84f" stroke-width="0.35" stroke-dasharray="1.2 0.7"/>
      <!-- 24 castellation solder joints -->
      ${vpts.map(([px, py]) => `<circle cx="${px.toFixed(2)}" cy="${py.toFixed(2)}" r="0.48" fill="#e2e8f0" stroke="#64748b" stroke-width="0.1"/>`).join('')}
    </g>`;
  }

  // 12. J_LCD 2.0" ST7789V GMT020-02-8P (Step 08)
  if (c.cat === 'display_header') {
    if (!doneMap['lcd_final']) return '';
    const vpts = c.pads.map(p => toViewXY(p.x, p.y, face));
    if (face === 'B.Cu') {
      return `<g pointer-events="none">${vpts.map(([px, py]) =>
        solderDot(px, py, 0.78, 0.78) + `<circle cx="${px.toFixed(2)}" cy="${py.toFixed(2)}" r="0.24" fill="#f8fafc"/>`
      ).join('')}</g>`;
    }
    // Front side: 8P plastic header + semi-transparent 62.0 x 37.1mm GMT020-02-8P 2.0" IPS screen preview!
    const minY = Math.min(...vpts.map(v => v[1])), maxY = Math.max(...vpts.map(v => v[1]));
    const px0 = vpts[0][0];
    // Real GMT020-02-8P: 62.0W x 37.1H mm, header on right (+X), glass active area 40.8 x 30.6 mm centered left of header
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
        <!-- 40.8 x 30.6 mm Active 4:3 IPS Window -->
        <rect x="${(lcdLeft + 10.0).toFixed(2)}" y="${(lcdTop + 3.25).toFixed(2)}" width="40.8" height="30.6" rx="0.4" fill="#0f172a" stroke="#38bdf8" stroke-width="0.22"/>
        <!-- Retro Mac Menu Bar + Happy Mac Preview -->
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

// ---------------------------------------------------------------------------
// Main SVG PCB Renderer
// ---------------------------------------------------------------------------
function renderPCB() {
  const steps = getSteps();
  const curStep = steps[state.stepIdx];
  const face = state.viewFace;
  const W = PCB.width_mm;
  const H = PCB.height_mm;
  const cx = W / 2, cy = H / 2;
  const activeSet = new Set(getActiveRefs(curStep));
  const curBatch = (curStep.batches && curStep.batches[state.batchIdx]) || null;

  let svg = '';
  if (state.realPcb) {
    svg += `<rect x="0.8" y="1.2" width="${W}" height="${H}" rx="${PCB.corner_r}" fill="#050608" opacity="0.72"/>`;
    svg += `<clipPath id="boardClip"><rect x="0" y="0" width="${W}" height="${H}" rx="${PCB.corner_r}"/></clipPath>`;
    svg += `<image href="${REAL_PCB_IMG[face]}" x="0" y="0" width="${W}" height="${H}" clip-path="url(#boardClip)" preserveAspectRatio="none"/>`;
    if (state.xray) {
      const oppFace = face === 'F.Cu' ? 'B.Cu' : 'F.Cu';
      svg += `<g transform="translate(${W} 0) scale(-1 1)" opacity="0.34" style="mix-blend-mode:screen;" clip-path="url(#boardClip)">
        <image href="${REAL_PCB_IMG[oppFace]}" x="0" y="0" width="${W}" height="${H}" preserveAspectRatio="none"/>
      </g>`;
    }
    svg += `<rect x="0" y="0" width="${W}" height="${H}" rx="${PCB.corner_r}" fill="none" stroke="#3f4c5e" stroke-width="0.28"/>`;
  } else {
    svg += `<rect x="0" y="0" width="${W}" height="${H}" rx="${PCB.corner_r}" fill="url(#pcbMatteGrad)" stroke="#4d576a" stroke-width="0.45"/>`;
    for (const mh of PCB.mounting_holes) {
      const [vx, vy] = toViewXY(mh.x, mh.y, face);
      svg += `<circle cx="${vx.toFixed(2)}" cy="${vy.toFixed(2)}" r="1.85" fill="#d4a84f"/>`;
      svg += `<circle cx="${vx.toFixed(2)}" cy="${vy.toFixed(2)}" r="${(mh.drill / 2).toFixed(2)}" fill="#090b0f"/>`;
    }
  }

  // Board orientation edge cue labels
  const topLbl = face === 'B.Cu' ? '▲ 顶部 (RSW1 侧按 · CN1 · 3× 上额彩虹灯)' : '▲ 顶部 (2.0" 彩屏 · 9× SK6812 彩虹环)';
  svg += `<text x="${cx.toFixed(2)}" y="-2.2" transform="rotate(${(-state.rotDeg).toFixed(1)} ${cx.toFixed(2)} -2.2)" fill="#7dd3fc" font-family="monospace" font-size="2.0" text-anchor="middle" font-weight="700">${topLbl}</text>`;
  const sideLbl = face === 'B.Cu' ? '右侧板边 (SW_PWR / RSW1)' : '右侧板边 (J_LCD 8P)';
  const sideX = face === 'B.Cu' ? -2.4 : (W + 2.4);
  svg += `<text x="${sideX.toFixed(2)}" y="${cy.toFixed(2)}" transform="rotate(${(face === 'B.Cu' ? -90 : 90)} ${sideX.toFixed(2)} ${cy.toFixed(2)})" fill="#94a3b8" font-family="monospace" font-size="1.65" text-anchor="middle">${sideLbl}</text>`;

  // Live Soldered Physical Component Overlay Layer (in proper Z-order)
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

  // Optional Kapton guide overlay when inspecting Front U1 trim batch
  if (curBatch && curBatch.showKaptonGuide && face === 'F.Cu' && !state.doneSteps['promicro']) {
    const u1 = compByRef['U1'];
    const vpts = u1.pads.map(p => toViewXY(p.x, p.y, face));
    const minX = Math.min(...vpts.map(v => v[0])), maxX = Math.max(...vpts.map(v => v[0]));
    const minY = Math.min(...vpts.map(v => v[1])), maxY = Math.max(...vpts.map(v => v[1]));
    svg += `<g pointer-events="none">
      <rect x="${(minX - 1.8).toFixed(2)}" y="${(minY - 1.8).toFixed(2)}" width="${(maxX - minX + 3.6).toFixed(2)}" height="3.6" rx="0.5" fill="rgba(245,158,11,0.28)" stroke="#f59e0b" stroke-width="0.32" stroke-dasharray="1.2 0.7"/>
      <rect x="${(minX - 1.8).toFixed(2)}" y="${(maxY - 1.8).toFixed(2)}" width="${(maxX - minX + 3.6).toFixed(2)}" height="3.6" rx="0.5" fill="rgba(245,158,11,0.28)" stroke="#f59e0b" stroke-width="0.32" stroke-dasharray="1.2 0.7"/>
      <rect x="${((minX + maxX)/2 - 12.5).toFixed(2)}" y="${((minY + maxY)/2 - 1.8).toFixed(2)}" width="25.0" height="3.6" rx="0.7" fill="rgba(127,29,29,0.92)" stroke="#ef4444" stroke-width="0.22"/>
      <text x="${((minX + maxX)/2).toFixed(2)}" y="${((minY + maxY)/2 + 0.65).toFixed(2)}" fill="#fee2e2" font-family="sans-serif" font-size="1.65" font-weight="700" text-anchor="middle">24 针全剪 ≤0.7mm + 贴 Kapton</text>
    </g>`;
  }

  // Interactive Component Highlights, Pin-1 Markers & Click Targets
  for (const c of PCB.components) {
    const pop = isPopulated(c);
    const isAct = activeSet.has(c.ref);
    const isSel = state.selectedRef === c.ref;
    const isDone = isStepDoneForRef(c.ref, steps);
    const [cxv, cyv] = toViewXY(c.x, c.y, face);

    const visiblePads = c.pads.filter(p => p.l === 'Multi' || p.l === face || (!state.realPcb && state.xray));
    let padSvg = '';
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
        const hideDone = isDone && state.showSoldered && !isSel && !isAct;
        if (isOpp || hideDone || (!isAct && !isSel && (!isDone || state.showSoldered))) continue;
        const strokeCol = isAct ? (isPolarityPin ? '#ef4444' : '#f59e0b') : (isSel ? '#38bdf8' : '#22c55e');
        const fillCol = isAct ? (isPolarityPin ? 'rgba(239,68,68,0.34)' : 'rgba(245,158,11,0.22)') : (isSel ? 'rgba(56,189,248,0.22)' : 'rgba(34,197,94,0.16)');
        if (p.t === 'thru_hole' || p.sh === 'ELLIPSE') {
          padSvg += `<ellipse cx="${px.toFixed(2)}" cy="${py.toFixed(2)}" rx="${(p.w/2 + 0.14).toFixed(2)}" ry="${(p.h/2 + 0.14).toFixed(2)}" fill="${fillCol}" stroke="${strokeCol}" stroke-width="${isAct ? '0.28' : '0.20'}"/>`;
        } else {
          padSvg += `<rect x="${(px - p.w/2 - 0.12).toFixed(2)}" y="${(py - p.h/2 - 0.12).toFixed(2)}" width="${(p.w + 0.24).toFixed(2)}" height="${(p.h + 0.24).toFixed(2)}" rx="0.16" fill="${fillCol}" stroke="${strokeCol}" stroke-width="${isAct ? '0.28' : '0.18'}"/>`;
        }
        if (isAct && isPolarityPin) {
          padSvg += `<circle cx="${px.toFixed(2)}" cy="${py.toFixed(2)}" r="${c.cat === 'rgb_led' ? '0.55' : '1.15'}" fill="none" stroke="#ef4444" stroke-width="0.32"/>`;
        }
        continue;
      }

      // Vector mode
      let fill = '#d4a84f', op = isOpp ? 0.18 : (pop ? 0.80 : 0.24);
      if (isDone && !isOpp) { fill = '#22c55e'; op = 0.78; }
      if (isAct && !isOpp) { fill = isPolarityPin ? '#ef4444' : '#f59e0b'; op = 1.0; }
      if (p.t === 'thru_hole') {
        padSvg += `<ellipse cx="${px.toFixed(2)}" cy="${py.toFixed(2)}" rx="${(p.w/2).toFixed(2)}" ry="${(p.h/2).toFixed(2)}" fill="${fill}" opacity="${op}"/>`;
        padSvg += `<circle cx="${px.toFixed(2)}" cy="${py.toFixed(2)}" r="${(p.d/2).toFixed(2)}" fill="#090b0f"/>`;
      } else {
        padSvg += `<rect x="${(px - p.w/2).toFixed(2)}" y="${(py - p.h/2).toFixed(2)}" width="${p.w.toFixed(2)}" height="${p.h.toFixed(2)}" rx="0.15" fill="${fill}" opacity="${op}"/>`;
      }
    }

    // Highlight Halo
    let haloSvg = '';
    if (isAct || isSel) {
      const strokeC = isSel ? '#38bdf8' : '#f59e0b';
      const cls = isAct && !isSel ? 'class="active-halo"' : '';
      if (c.cat === 'controller') {
        const vpts = c.pads.map(p => toViewXY(p.x, p.y, face));
        const minX = Math.min(...vpts.map(v => v[0])), maxX = Math.max(...vpts.map(v => v[0]));
        const minY = Math.min(...vpts.map(v => v[1])), maxY = Math.max(...vpts.map(v => v[1]));
        haloSvg += `<rect ${cls} x="${(minX - 1.6).toFixed(2)}" y="${(minY - 1.6).toFixed(2)}" width="${(maxX - minX + 3.2).toFixed(2)}" height="${(maxY - minY + 3.2).toFixed(2)}" rx="0.9" fill="none" stroke="${strokeC}" stroke-width="0.38" stroke-dasharray="1.6 0.8"/>`;
      } else if (c.cat === 'display_header') {
        const vpts = c.pads.map(p => toViewXY(p.x, p.y, face));
        const minY = Math.min(...vpts.map(v => v[1])), maxY = Math.max(...vpts.map(v => v[1]));
        const px0 = vpts[0][0];
        haloSvg += `<rect ${cls} x="${(px0 - 1.6).toFixed(2)}" y="${(minY - 1.6).toFixed(2)}" width="3.2" height="${(maxY - minY + 3.2).toFixed(2)}" rx="0.7" fill="none" stroke="${strokeC}" stroke-width="0.36" stroke-dasharray="1.3 0.7"/>`;
      } else if (c.cat === 'choc_hotswap') {
        haloSvg += `<rect ${cls} x="${(cxv - 7.6).toFixed(2)}" y="${(cyv - 7.2).toFixed(2)}" width="15.2" height="14.4" rx="1.0" fill="none" stroke="${strokeC}" stroke-width="0.36" stroke-dasharray="1.5 0.8"/>`;
      } else {
        const rw = Math.max(2.6, (c.bw || 3.0) + 1.0);
        const rh = Math.max(2.2, (c.bh || 2.4) + 1.0);
        haloSvg += `<rect ${cls} x="${(cxv - rw/2).toFixed(2)}" y="${(cyv - rh/2).toFixed(2)}" width="${rw.toFixed(2)}" height="${rh.toFixed(2)}" rx="0.65" fill="none" stroke="${strokeC}" stroke-width="0.32" stroke-dasharray="1.1 0.6"/>`;
      }
    }

    // Crisp Floating Ref Badge for active/selected components
    let labelSvg = '';
    if ((isAct || isSel) && (pop || isAct)) {
      const yOff = c.cat === 'controller' ? -10.8 : (c.cat === 'choc_hotswap' ? -8.5 : (c.cat === 'flash_ic' ? -4.8 : (c.cat === 'display_header' ? -11.4 : -2.6)));
      const lblY = cyv + yOff;
      const bw = Math.max(3.6, c.ref.length * 0.92 + 1.4);
      const bh = 2.05;
      labelSvg = `<g transform="rotate(${(-state.rotDeg).toFixed(1)} ${cxv.toFixed(2)} ${lblY.toFixed(2)})" pointer-events="none">
        <rect x="${(cxv - bw/2).toFixed(2)}" y="${(lblY - 1.48).toFixed(2)}" width="${bw.toFixed(2)}" height="${bh}" rx="0.45" fill="rgba(12,15,20,0.92)" stroke="${isSel ? '#38bdf8' : '#f59e0b'}" stroke-width="0.18"/>
        <text x="${cxv.toFixed(2)}" y="${lblY.toFixed(2)}" fill="#fef3c7" font-family="monospace" font-size="1.45" font-weight="700" text-anchor="middle">${c.ref}</text>
      </g>`;
    }

    const hitR = c.cat === 'controller' ? 9.5 : (c.cat === 'choc_hotswap' ? 7.2 : (c.cat === 'flash_ic' ? 4.4 : 2.6));
    svg += `<g class="comp-node" data-ref="${c.ref}" style="cursor:pointer" onclick="selectComponent('${c.ref}')">
      ${haloSvg}${padSvg}${labelSvg}
      <circle cx="${cxv.toFixed(2)}" cy="${cyv.toFixed(2)}" r="${hitR}" fill="transparent"/>
    </g>`;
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
          ${s.warnTag ? `<span class="tag tag-warn">${s.warnTag}</span>` : ''}
        </div>
      </div>
    </button>`;
  }).join('');

  // Stage HUD
  const isTop = state.viewFace === 'F.Cu';
  document.getElementById('faceDot').classList.toggle('top-face', isTop);
  document.getElementById('faceLabel').textContent = isTop
    ? '当前朝上：正面 F.Cu (+Z 彩屏与按键面)'
    : '当前朝上：背面 B.Cu (-Z 贴片与主控面)';
  document.getElementById('faceCue').textContent = isTop
    ? 'J_LCD 8P 在右侧 · 上额/侧翼 5 颗 SK6812 焊正面 · 下巴 4 颗自背面透光（点击器件查引脚）'
    : 'RSW1 左上 / CN1 顶上 / Q_RGB 断电管在顶中 · 下巴 4 颗 SK6812 焊背面（点击器件查引脚）';

  document.getElementById('btnRealPcb').classList.toggle('active', state.realPcb);
  document.getElementById('btnSoldered').classList.toggle('active', state.showSoldered);
  document.getElementById('btnXray').classList.toggle('active', state.xray);

  // Batch Pills
  const bp = document.getElementById('batchPills');
  bp.innerHTML = (curStep.batches || []).map((b, i) =>
    `<button class="batch-btn ${i === state.batchIdx ? 'active' : ''}" onclick="selectBatch(${i})">${b.label}</button>`
  ).join('');

  // Right Detail Panel
  const isCurDone = !!state.doneSteps[curStep.id];
  const valTableHtml = curStep.valueTable ? `<table class="ref-table">
    <thead><tr><th>阻容值</th><th>丝印/立创料号</th><th>位号</th></tr></thead>
    <tbody>${curStep.valueTable.map(row =>
      `<tr onclick="selectBatch(${row.batch})"><td>${row.val}</td><td>${row.code}</td><td>${row.refs}</td></tr>`
    ).join('')}</tbody>
  </table>` : '';

  const chipsHtml = curStep.refs.map(r => {
    const c = compByRef[r];
    if (!c) return '';
    const pop = isPopulated(c);
    return `<button class="comp-chip ${pop ? '' : 'dnp'}" onclick="focusComponent('${r}')">${r}${c.val ? ' · ' + c.val : ''}${pop ? '' : ' (DNP)'}</button>`;
  }).join('');

  const chkHtml = (curStep.checks || []).map((txt, i) => {
    const k = `${curStep.id}_${i}`;
    const ck = !!state.doneChecks[k];
    return `<label class="chk-row ${ck ? 'checked' : ''}">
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
      <div class="spec-box"><div class="sk">操作焊面</div><div class="sv">${curStep.face}</div></div>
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
      <div class="card-title">本步涉及位号（点击放大定位）</div>
      <div class="chip-wrap">${chipsHtml}</div>
    </div>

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
  if (batch && batch.zoomTo && compByRef[batch.zoomTo.ref]) {
    const c = compByRef[batch.zoomTo.ref];
    const [vx, vy] = toViewXY(c.x, c.y, state.viewFace);
    const z = batch.zoomTo.zoom || 2.4;
    // Center in viewBox (-12..66 -> cx=27, -10..66 -> cy=28)
    state.zoom = z;
    state.panX = 27 - vx * z;
    state.panY = 28 - vy * z;
  } else {
    state.zoom = 1.0;
    state.panX = 0;
    state.panY = 0;
  }
}

function goStep(idx) {
  const steps = getSteps();
  state.stepIdx = Math.max(0, Math.min(steps.length - 1, idx));
  state.batchIdx = 0;
  state.selectedRef = null;
  closeInspector();
  applyStepView(steps[state.stepIdx]);
  renderAll();
  document.getElementById('detailScroll').scrollTop = 0;
}
function prevStep() { goStep(state.stepIdx - 1); }
function nextStep() { goStep(state.stepIdx + 1); }

function selectBatch(i) {
  state.batchIdx = i;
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

function focusComponent(ref) {
  const c = compByRef[ref];
  if (!c) return;
  state.viewFace = c.side === 'top' ? 'F.Cu' : 'B.Cu';
  const [vx, vy] = toViewXY(c.x, c.y, state.viewFace);
  state.zoom = 2.4;
  state.panX = 27 - vx * state.zoom;
  state.panY = 28 - vy * state.zoom;
  selectComponent(ref);
  renderAll();
}

function selectComponent(ref) {
  const c = compByRef[ref];
  if (!c) return;
  state.selectedRef = ref;
  const pop = isPopulated(c);
  document.getElementById('inspRef').textContent = `${c.ref} · ${c.val}`;
  document.getElementById('inspGrid').innerHTML = `
    <span class="insp-k">用途说明</span><span class="insp-v" style="font-family:var(--font-sans)">${c.desc}</span>
    <span class="insp-k">封装/料号</span><span class="insp-v">${c.fp}${c.lcsc ? ' · ' + c.lcsc : ''}</span>
    <span class="insp-k">装配状态</span><span class="insp-v" style="color:${pop ? '#4ade80' : '#f87171'}">${pop ? '需焊 (' + (c.side === 'top' ? '正面 F.Cu' : '背面 B.Cu') + ')' : '当前配置不焊 (DNP)'}</span>
    <span class="insp-k">坐标/高度</span><span class="insp-v">(${c.x}, ${c.y}) mm · H=${c.h} mm</span>
  `;

  const sigPads = c.pads.filter(p => p.t !== 'np_thru_hole');
  const shown = sigPads.slice(0, 14);
  document.getElementById('inspPads').innerHTML = shown.length
    ? shown.map(p => `<div>Pin <b>${p.n || '-'}</b> [${p.l}] → <span style="color:#fcd34d">${p.net || 'NC'}</span></div>`).join('')
      + (sigPads.length > 14 ? `<div style="color:var(--text-mute)">...共 ${sigPads.length} 个电气焊盘</div>` : '')
    : '<div style="color:var(--text-mute)">无电气焊盘</div>';

  document.getElementById('inspector').classList.add('show');
  renderPCB();
}

function closeInspector() {
  state.selectedRef = null;
  document.getElementById('inspector').classList.remove('show');
}

// Pan, Zoom & Keyboard Shortcuts
(function bindInteractions() {
  const vp = document.getElementById('canvasViewport');
  let dragging = false, lastX = 0, lastY = 0;

  vp.addEventListener('pointerdown', e => {
    if (e.target.closest('.comp-node')) return;
    dragging = true;
    lastX = e.clientX; lastY = e.clientY;
    document.getElementById('boardGroup').classList.add('no-trans');
  });
  window.addEventListener('pointermove', e => {
    if (!dragging) return;
    const rect = document.getElementById('pcbSvg').getBoundingClientRect();
    state.panX += (e.clientX - lastX) * (78 / rect.width);
    state.panY += (e.clientY - lastY) * (76 / rect.height);
    lastX = e.clientX; lastY = e.clientY;
    applyPanZoom();
  });
  window.addEventListener('pointerup', () => {
    if (!dragging) return;
    dragging = false;
    document.getElementById('boardGroup').classList.remove('no-trans');
  });

  vp.addEventListener('wheel', e => {
    e.preventDefault();
    const factor = e.deltaY < 0 ? 1.14 : 0.88;
    const newZ = Math.max(0.55, Math.min(5.5, state.zoom * factor));
    const ratio = newZ / state.zoom;
    state.panX = 27 - (27 - state.panX) * ratio;
    state.panY = 28 - (28 - state.panY) * ratio;
    state.zoom = newZ;
    applyPanZoom();
  }, { passive: false });

  vp.addEventListener('dblclick', () => resetView());

  window.addEventListener('keydown', e => {
    if (['INPUT', 'TEXTAREA'].includes(document.activeElement.tagName)) return;
    if (e.key === 'ArrowRight') nextStep();
    else if (e.key === 'ArrowLeft') prevStep();
    else if (e.key === 'f' || e.key === 'F') toggleFace();
    else if (e.key === 's' || e.key === 'S') toggleSoldered();
    else if (e.key === 'r' || e.key === 'R') rotateBy(90);
    else if (e.key === 'x' || e.key === 'X') toggleXray();
    else if (e.key === 'Escape') { closeInspector(); renderPCB(); }
  });
})();

// Init + URL Query Support (?step=0..8&batch=0..&done=all&bat=wire&face=F.Cu)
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
(function overrideFaceFromQuery() {
  const fc = new URLSearchParams(window.location.search).get('face');
  if (fc === 'F.Cu' || fc === 'B.Cu') state.viewFace = fc;
})();
renderAll();
</script>
</body>
</html>
"""


def main() -> None:
    if not TOP_PNG.exists() or not BOT_PNG.exists():
        import subprocess
        import sys
        subprocess.run([sys.executable, str(ROOT / "scripts" / "generate_dongle_textures.py")], check=True)

    spec = json.loads(SPEC_PATH.read_text(encoding="utf-8"))
    routed = json.loads(ROUTED_PATH.read_text(encoding="utf-8"))
    payload = build_pcb_payload(spec, routed)

    json_str = json.dumps(payload, ensure_ascii=False, separators=(",", ":"))
    top_b64 = encode_webp_b64(TOP_PNG, max_side=1400, quality=86)
    bot_b64 = encode_webp_b64(BOT_PNG, max_side=1400, quality=86)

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
        f"{len(payload['components'])} comps, {payload['pad_count']} pads, "
        f"{payload['track_count']} tracks, WebP top={len(top_b64)//1024}KB bot={len(bot_b64)//1024}KB)"
    )


if __name__ == "__main__":
    main()
