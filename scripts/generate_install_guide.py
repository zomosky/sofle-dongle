#!/usr/bin/env python3
"""Generate standalone offline interactive HTML installation & build guide for Sofle-Dongle v1.

Output:
    docs/dongle_install_guide.html

Features:
- 100% offline self-contained single HTML file (renders embedded as crisp WebP base64).
- 7 chronological workbench stages with persistent localStorage checkbox progress.
- Live hardware option toggles (0.6mm PETG lens vs 1.5mm acrylic, bare-wire vs CN1 battery,
  standard JP_BAT_RAW bridge vs non-standard PAD_MCU_BPLUS jumper wire).
- 3 crisp inline SVG engineering diagrams (8P screen & SK6812MINI-E Pin-1 chamfer,
  multimeter RAW/B+ decision tree, 10-magnet polarity diagram).
- One-click command copy buttons, image lightbox viewer, direct link to the interactive
  PCB soldering workbench (`../pcb/docs/soldering_guide.html`), and searchable FAQ.
"""

from __future__ import annotations

import base64
import io
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
RENDERS_DIR = ROOT / "renders"
OUT_HTML = ROOT / "docs" / "dongle_install_guide.html"


def encode_render_webp(filename: str, max_w: int = 1280, quality: int = 84) -> str:
    path = RENDERS_DIR / filename
    if not path.is_file():
        raise FileNotFoundError(f"Missing render asset: {path}")
    with Image.open(path) as img:
        im = img.convert("RGB")
        if im.width > max_w:
            nh = int(im.height * max_w / im.width)
            im = im.resize((max_w, nh), Image.Resampling.LANCZOS)
        buf = io.BytesIO()
        im.save(buf, format="WEBP", quality=quality, method=6)
        b64 = base64.b64encode(buf.getvalue()).decode("ascii")
        return f"data:image/webp;base64,{b64}"


SVG_PINOUT = """<svg viewBox="0 0 760 220" xmlns="http://www.w3.org/2000/svg" class="eng-svg" role="img" aria-label="GMT020-02-8P 8脚线序与 SK6812MINI-E 极性图">
  <rect width="760" height="220" rx="12" fill="#0d131c" stroke="#283548" stroke-width="1.5"/>
  <!-- Left: 2.0" ST7789V GMT020-02-8P 8-Pin Header -->
  <text x="24" y="30" fill="#38bdf8" font-size="13" font-weight="700" font-family="ui-monospace,SFMono-Regular,monospace">1. GMT020-02-8P 正面朝己 · 右侧 8P 排针自上而下</text>
  <rect x="28" y="48" width="166" height="148" rx="8" fill="#132b47" stroke="#38bdf8" stroke-width="1.5"/>
  <rect x="42" y="62" width="106" height="120" rx="4" fill="#080c12" stroke="#60a5fa" stroke-width="1.2"/>
  <text x="95" y="118" text-anchor="middle" fill="#f1ecdc" font-size="12" font-weight="700">2.0" IPS 4:3</text>
  <text x="95" y="136" text-anchor="middle" fill="#8b98a9" font-size="10">ST7789V 320×240</text>
  <!-- 8 pins on right edge of screen PCB -->
  <g font-family="ui-monospace,SFMono-Regular,monospace" font-size="11" font-weight="600">
    <circle cx="176" cy="60" r="4.5" fill="#fbbf24" stroke="#0d131c" stroke-width="1.2"/><line x1="181" y1="60" x2="210" y2="60" stroke="#475569"/><text x="216" y="64" fill="#cbd5e1">1: GND</text>
    <circle cx="176" cy="78" r="4.5" fill="#ef4444" stroke="#0d131c" stroke-width="1.2"/><line x1="181" y1="78" x2="210" y2="78" stroke="#475569"/><text x="216" y="82" fill="#fca5a5">2: VCC (3.3V)</text>
    <circle cx="176" cy="96" r="4.5" fill="#38bdf8" stroke="#0d131c" stroke-width="1.2"/><line x1="181" y1="96" x2="210" y2="96" stroke="#475569"/><text x="216" y="100" fill="#7dd3fc">3: SCL (P0.20)</text>
    <circle cx="176" cy="114" r="4.5" fill="#34d399" stroke="#0d131c" stroke-width="1.2"/><line x1="181" y1="114" x2="210" y2="114" stroke="#475569"/><text x="216" y="118" fill="#6ee7b7">4: SDA (P0.17)</text>
    <circle cx="176" cy="132" r="4.5" fill="#a78bfa" stroke="#0d131c" stroke-width="1.2"/><line x1="181" y1="132" x2="210" y2="132" stroke="#475569"/><text x="216" y="136" fill="#c4b5fd">5: RES (P0.02)</text>
    <circle cx="176" cy="150" r="4.5" fill="#fb923c" stroke="#0d131c" stroke-width="1.2"/><line x1="181" y1="150" x2="210" y2="150" stroke="#475569"/><text x="216" y="154" fill="#fdba74">6: DC  (P1.15)</text>
    <circle cx="176" cy="168" r="4.5" fill="#f472b6" stroke="#0d131c" stroke-width="1.2"/><line x1="181" y1="168" x2="210" y2="168" stroke="#475569"/><text x="216" y="172" fill="#f9a8d4">7: CS  (P1.13)</text>
    <circle cx="176" cy="186" r="4.5" fill="#fde047" stroke="#0d131c" stroke-width="1.2"/><line x1="181" y1="186" x2="210" y2="186" stroke="#475569"/><text x="216" y="190" fill="#fef08a">8: BLK (P0.29)</text>
  </g>
  <!-- Divider -->
  <line x1="382" y1="22" x2="382" y2="198" stroke="#263345" stroke-dasharray="4 4"/>
  <!-- Right: SK6812MINI-E Pin-1 Chamfer Reference -->
  <text x="394" y="30" fill="#fbbf24" font-size="11.6" font-weight="700" font-family="ui-monospace,SFMono-Regular,monospace">2. SK6812MINI-E (C5149201) 反贴脚位 · 焊温 ≤300°C</text>
  <!-- Pads -->
  <rect x="444" y="64" width="38" height="22" rx="3" fill="#b45309" stroke="#fbbf24" stroke-width="1.4"/>
  <polygon points="444,64 456,64 444,76" fill="#0d131c"/>
  <rect x="444" y="128" width="38" height="22" rx="3" fill="#1e3a5f" stroke="#38bdf8" stroke-width="1.4"/>
  <rect x="614" y="64" width="38" height="22" rx="3" fill="#14532d" stroke="#34d399" stroke-width="1.4"/>
  <rect x="614" y="128" width="38" height="22" rx="3" fill="#7f1d1d" stroke="#f87171" stroke-width="1.4"/>
  <!-- LED Body -->
  <rect x="482" y="58" width="132" height="98" rx="10" fill="#f1ecdc" stroke="#94a3b8" stroke-width="2"/>
  <rect x="506" y="72" width="84" height="70" rx="8" fill="#1e293b" stroke="#64748b" stroke-width="1.5"/>
  <circle cx="548" cy="107" r="21" fill="#0f172a" stroke="#38bdf8" stroke-width="1.5"/>
  <circle cx="540" cy="102" r="4" fill="#ef4444"/><circle cx="555" cy="102" r="4" fill="#22c55e"/><circle cx="548" cy="115" r="4" fill="#3b82f6"/>
  <!-- Pin Callouts -->
  <g font-family="ui-monospace,SFMono-Regular,monospace" font-size="11.5" font-weight="700">
    <text x="404" y="56" fill="#fbbf24">★ Pin 1 斜角缺口 = GND</text>
    <text x="404" y="168" fill="#7dd3fc">Pin 2 = DIN</text>
    <text x="612" y="56" fill="#6ee7b7">Pin 4 = DOUT</text>
    <text x="612" y="168" fill="#fca5a5">Pin 3 = VDD</text>
  </g>
  <rect x="404" y="182" width="332" height="24" rx="5" fill="#1c2432" stroke="#334155"/>
  <text x="570" y="198" text-anchor="middle" fill="#cbd5e1" font-size="11">正面焊 LED1/2/7/8/9（向后透光） · 背面焊 LED3..6（向前透光）</text>
</svg>"""

SVG_POWER_CHECK = """<svg viewBox="0 0 760 190" xmlns="http://www.w3.org/2000/svg" class="eng-svg" role="img" aria-label="主控 RAW 与 B+ 通断判定安全流程图">
  <rect width="760" height="190" rx="12" fill="#0d131c" stroke="#283548" stroke-width="1.5"/>
  <text x="24" y="28" fill="#f87171" font-size="13" font-weight="700" font-family="ui-monospace,SFMono-Regular,monospace">安全红线：焊前用万用表蜂鸣档测未焊主控 ProMicro 的 RAW (Pin 24) ↔ B+</text>
  <!-- Start box -->
  <rect x="24" y="54" width="200" height="82" rx="10" fill="#17202e" stroke="#38bdf8" stroke-width="1.6"/>
  <text x="124" y="82" text-anchor="middle" fill="#f0f4f8" font-size="12.5" font-weight="700">万用表蜂鸣 / 电阻档</text>
  <text x="124" y="102" text-anchor="middle" fill="#7dd3fc" font-size="11.5" font-family="ui-monospace,SFMono-Regular,monospace">测 ProMicro RAW ↔ B+</text>
  <text x="124" y="122" text-anchor="middle" fill="#34d399" font-size="10">704050+原装ALPS：焊前短接▲BOOST</text>
  <!-- Branch Top (0 Ohm) -->
  <path d="M 224 80 L 274 80 L 274 64 L 314 64" fill="none" stroke="#34d399" stroke-width="2"/>
  <rect x="314" y="42" width="422" height="54" rx="8" fill="#0f2922" stroke="#34d399" stroke-width="1.5"/>
  <text x="330" y="63" fill="#34d399" font-size="12" font-weight="700">✓ 实测 0 Ω 导通（标准 nice!nano v2 / SuperMini）</text>
  <text x="330" y="83" fill="#d1fae5" font-size="11.5">直接用锡桥短接背面 JP_BAT_RAW → 零飞线完成开关控电与充电</text>
  <!-- Branch Bottom (Open) -->
  <path d="M 224 112 L 274 112 L 274 134 L 314 134" fill="none" stroke="#fbbf24" stroke-width="2"/>
  <rect x="314" y="108" width="422" height="60" rx="8" fill="#2b1e10" stroke="#fbbf24" stroke-width="1.5"/>
  <text x="330" y="130" fill="#fbbf24" font-size="12" font-weight="700">⚠ 实测不通（部分非标克隆板将 RAW 接至 5V VBUS）</text>
  <text x="330" y="150" fill="#fef3c7" font-size="11.5">保持 JP_BAT_RAW 断开！改从 PAD_MCU_BPLUS 飞一根细线至主控 B+ 孔</text>
</svg>"""

SVG_PROMICRO_13P = """<svg viewBox="0 0 760 236" xmlns="http://www.w3.org/2000/svg" class="eng-svg" role="img" aria-label="13孔 ProMicro nRF52840 对齐与背面短接 BOOST 开启 300mA 充电示意图">
  <rect width="760" height="236" rx="12" fill="#0d131c" stroke="#283548" stroke-width="1.5"/>
  <!-- Left: 13-pin ProMicro alignment -->
  <text x="22" y="28" fill="#38bdf8" font-size="13" font-weight="700" font-family="ui-monospace,SFMono-Regular,monospace">1. 捷兴泰 13P/侧 ProMicro 对齐（载板背面朝你 · 只焊 2×12P）</text>
  <!-- Carrier PCB U1 footprint box -->
  <text x="38" y="48" fill="#94a3b8" font-size="10.2" font-family="ui-monospace,monospace">载板 U1 2×12P 焊盘区域</text>
  <rect x="38" y="54" width="320" height="122" rx="8" fill="#11151d" stroke="#334155" stroke-width="1.4" stroke-dasharray="4 3"/>
  <!-- ProMicro 13-pin PCB body -->
  <rect x="46" y="76" width="340" height="82" rx="6" fill="#132645" stroke="#60a5fa" stroke-width="1.8"/>
  <!-- Pink antenna on left -->
  <rect x="52" y="92" width="24" height="50" rx="3" fill="#be185d" opacity="0.72" stroke="#f472b6" stroke-width="1"/>
  <text x="64" y="121" text-anchor="middle" fill="#fce7f3" font-size="9" font-weight="700" transform="rotate(-90 64 121)">粉色天线</text>
  <!-- nRF52840 chip -->
  <rect x="172" y="98" width="44" height="38" rx="3" fill="#0f172a" stroke="#64748b"/>
  <text x="194" y="116" text-anchor="middle" fill="#93c5fd" font-size="9" font-family="ui-monospace,monospace" font-weight="700">nRF52</text>
  <text x="194" y="128" text-anchor="middle" fill="#93c5fd" font-size="9" font-family="ui-monospace,monospace" font-weight="700">840</text>
  <!-- USB-C connector on right -->
  <rect x="358" y="97" width="36" height="40" rx="4" fill="#94a3b8" stroke="#e2e8f0" stroke-width="1.4"/>
  <text x="376" y="120" text-anchor="middle" fill="#0f172a" font-size="9" font-weight="700">USB-C</text>
  <!-- 12 soldered pin pairs (holes #2..13) -->
  <g fill="#d4a84f" stroke="#22c55e" stroke-width="1.2">
    <circle cx="96" cy="84" r="4.5"/><circle cx="118" cy="84" r="4.5"/><circle cx="140" cy="84" r="4.5"/><circle cx="162" cy="84" r="4.5"/>
    <circle cx="184" cy="84" r="4.5"/><circle cx="206" cy="84" r="4.5"/><circle cx="228" cy="84" r="4.5"/><circle cx="250" cy="84" r="4.5"/>
    <circle cx="272" cy="84" r="4.5"/><circle cx="294" cy="84" r="4.5"/><circle cx="316" cy="84" r="4.5"/><circle cx="338" cy="84" r="4.5"/>
    <circle cx="96" cy="150" r="4.5"/><circle cx="118" cy="150" r="4.5"/><circle cx="140" cy="150" r="4.5"/><circle cx="162" cy="150" r="4.5"/>
    <circle cx="184" cy="150" r="4.5"/><circle cx="206" cy="150" r="4.5"/><circle cx="228" cy="150" r="4.5"/><circle cx="250" cy="150" r="4.5"/>
    <circle cx="272" cy="150" r="4.5"/><circle cx="294" cy="150" r="4.5"/><circle cx="316" cy="150" r="4.5"/><circle cx="338" cy="150" r="4.5"/>
  </g>
  <!-- 13th extra hole pair (#1 B- / B+) dashed NO-PIN -->
  <g>
    <rect x="350" y="74" width="22" height="86" rx="4" fill="rgba(239,68,68,0.14)" stroke="#ef4444" stroke-width="1.3" stroke-dasharray="3 2"/>
    <circle cx="361" cy="84" r="5" fill="#1e1b2e" stroke="#ef4444" stroke-width="1.5" stroke-dasharray="2 1.5"/>
    <line x1="358" y1="81" x2="364" y2="87" stroke="#fca5a5" stroke-width="1.4"/><line x1="364" y1="81" x2="358" y2="87" stroke="#fca5a5" stroke-width="1.4"/>
    <circle cx="361" cy="150" r="5" fill="#1e1b2e" stroke="#ef4444" stroke-width="1.5" stroke-dasharray="2 1.5"/>
    <line x1="358" y1="147" x2="364" y2="153" stroke="#fca5a5" stroke-width="1.4"/><line x1="364" y1="147" x2="358" y2="153" stroke="#fca5a5" stroke-width="1.4"/>
  </g>
  <!-- Pin labels -->
  <g font-family="ui-monospace,monospace" font-size="9.5" font-weight="700">
    <text x="96" y="72" text-anchor="middle" fill="#86efac">106</text>
    <text x="334" y="72" text-anchor="middle" fill="#86efac">006↔P1</text>
    <text x="368" y="68" text-anchor="start" fill="#fca5a5">B- 悬空</text>
    <text x="96" y="170" text-anchor="middle" fill="#86efac">009</text>
    <text x="328" y="170" text-anchor="middle" fill="#86efac">RAW↔P24</text>
    <text x="368" y="170" text-anchor="start" fill="#fca5a5">B+ 悬空</text>
  </g>
  <rect x="24" y="186" width="402" height="36" rx="6" fill="#17202e" stroke="#334155"/>
  <text x="36" y="201" fill="#e2e8f0" font-size="10.5">口诀：芯片面朝你 · Type-C 朝右 · 粉色天线朝左</text>
  <text x="36" y="216" fill="#fca5a5" font-size="10.5" font-weight="700">★ 第 1 对孔 B-/B+ 悬空不焊排针，只切 2×12P 焊第 2～13 孔！</text>

  <!-- Divider -->
  <line x1="444" y1="20" x2="444" y2="218" stroke="#263345" stroke-dasharray="4 4"/>

  <!-- Right: Pre-solder 300mA ▲ BOOST bridge on ProMicro backside -->
  <text x="462" y="28" fill="#34d399" font-size="13" font-weight="700" font-family="ui-monospace,SFMono-Regular,monospace">2. 焊排针前必做！背面短接 ▲ BOOST</text>
  <rect x="462" y="46" width="276" height="114" rx="8" fill="#132238" stroke="#34d399" stroke-width="1.6"/>
  <text x="600" y="66" text-anchor="middle" fill="#93c5fd" font-size="11" font-family="ui-monospace,monospace">ProMicro 背面（贴向载板的一侧）</text>
  <!-- RST / VCC pin cues -->
  <g font-family="ui-monospace,monospace" font-size="10" fill="#cbd5e1">
    <circle cx="512" cy="142" r="5" fill="#d4a84f"/><text x="512" y="128" text-anchor="middle">RAW</text>
    <circle cx="546" cy="142" r="5" fill="#d4a84f"/><text x="546" y="128" text-anchor="middle">GND</text>
    <circle cx="580" cy="142" r="5" fill="#d4a84f"/><text x="580" y="128" text-anchor="middle" fill="#fde047">RST</text>
    <circle cx="614" cy="142" r="5" fill="#d4a84f"/><text x="614" y="128" text-anchor="middle" fill="#fde047">VCC</text>
  </g>
  <!-- ▲ BOOST bridged solder pads -->
  <rect x="568" y="80" width="22" height="16" rx="2" fill="#d4a84f" stroke="#fde047" stroke-width="1.2"/>
  <rect x="600" y="80" width="22" height="16" rx="2" fill="#d4a84f" stroke="#fde047" stroke-width="1.2"/>
  <ellipse cx="595" cy="88" rx="19" ry="9" fill="#e2e8f0" opacity="0.92" stroke="#34d399" stroke-width="1.8"/>
  <text x="632" y="92" fill="#34d399" font-size="11.5" font-weight="700" font-family="ui-monospace,monospace">▲ BOOST 锡桥短接</text>
  <text x="480" y="92" fill="#fbbf24" font-size="10.5" font-weight="700">300mA</text>

  <rect x="462" y="170" width="276" height="52" rx="6" fill="#0f2922" stroke="#34d399" stroke-width="1.3"/>
  <text x="474" y="188" fill="#6ee7b7" font-size="10.8" font-weight="700">✓ 704050 (1800mAh) + 原装 ALPS 300mA 开关</text>
  <text x="474" y="203" fill="#d1fae5" font-size="10.2">充满缩至 6.5–7.5h！焊上载板后背面将被挡住，</text>
  <text x="474" y="216" fill="#fde047" font-size="10.2" font-weight="700">务必在焊接 2×12P 排针前先短接 ▲ BOOST！</text>
</svg>"""

SVG_MAGNETS = """<svg viewBox="0 0 760 250" xmlns="http://www.w3.org/2000/svg" class="eng-svg" role="img" aria-label="12颗 Φ4x2mm 统一 53x20mm 磁铁极性装配示意图">
  <rect width="760" height="250" rx="12" fill="#0d131c" stroke="#283548" stroke-width="1.5"/>
  <text x="24" y="28" fill="#a78bfa" font-size="12.5" font-weight="700" font-family="ui-monospace,SFMono-Regular,monospace">12 颗 Φ4×2 mm N52 磁铁统一 53.0×20.0 mm 2×2 磁阵（底部 4 + 背部 4 + 拱桥 4）</text>
  <!-- Left: mac_back + bottom plinth -->
  <text x="150" y="54" text-anchor="middle" fill="#cbd5e1" font-size="12" font-weight="700">① 主机背部 4 颗 + 底脚 4 颗（均全 N 极朝外）</text>
  <rect x="52" y="64" width="196" height="156" rx="12" fill="#182232" stroke="#60a5fa" stroke-width="1.6"/>
  <!-- Battery bay outline -->
  <rect x="92" y="76" width="116" height="106" rx="6" fill="#101824" stroke="#475569" stroke-dasharray="4 3"/>
  <text x="150" y="122" text-anchor="middle" fill="#94a3b8" font-size="11">704050 电池仓</text>
  <text x="150" y="140" text-anchor="middle" fill="#fbbf24" font-size="10">53.0 × 20.0 mm</text>
  <text x="150" y="156" text-anchor="middle" fill="#fbbf24" font-size="10">先装 4 颗背柱暗孔磁铁！</text>
  <!-- 4 rear column magnets (N pole facing OUT of shell back!) -->
  <g>
    <circle cx="72" cy="96" r="11" fill="#ef4444" stroke="#fecaca" stroke-width="1.5"/><text x="72" y="100" text-anchor="middle" fill="#fff" font-size="10.5" font-weight="700">N外</text>
    <circle cx="228" cy="96" r="11" fill="#ef4444" stroke="#fecaca" stroke-width="1.5"/><text x="228" y="100" text-anchor="middle" fill="#fff" font-size="10.5" font-weight="700">N外</text>
    <circle cx="72" cy="166" r="11" fill="#ef4444" stroke="#fecaca" stroke-width="1.5"/><text x="72" y="170" text-anchor="middle" fill="#fff" font-size="10.5" font-weight="700">N外</text>
    <circle cx="228" cy="166" r="11" fill="#ef4444" stroke="#fecaca" stroke-width="1.5"/><text x="228" y="170" text-anchor="middle" fill="#fff" font-size="10.5" font-weight="700">N外</text>
  </g>
  <!-- 4 bottom feet magnets matching 53x20mm grid (2 in mac_front + 2 in mac_back) -->
  <rect x="64" y="196" width="172" height="18" rx="4" fill="#0f293a" stroke="#38bdf8"/>
  <text x="150" y="209" text-anchor="middle" fill="#7dd3fc" font-size="9.5" font-weight="700">底脚 4×Φ4×2（前2+后2 · 同53×20 · 全N朝下）</text>
  <text x="150" y="236" text-anchor="middle" fill="#94a3b8" font-size="10.5">底脚内缩 0.15 mm 防刮桌面 · 底部与背部规格完全互通</text>

  <!-- Center Attraction Arrows -->
  <g stroke="#34d399" stroke-width="2" fill="none">
    <line x1="268" y1="110" x2="328" y2="110"/><polyline points="320,104 328,110 320,116"/>
    <line x1="268" y1="164" x2="328" y2="164"/><polyline points="320,158 328,164 320,170"/>
  </g>
  <text x="298" y="98" text-anchor="middle" fill="#34d399" font-size="11" font-weight="700">异性相吸</text>
  <text x="298" y="142" text-anchor="middle" fill="#6ee7b7" font-size="10">N ↔ S</text>
  <text x="298" y="186" text-anchor="middle" fill="#94a3b8" font-size="10">53×20同距</text>

  <!-- Right: mac_mag_wedge mating face -->
  <text x="454" y="54" text-anchor="middle" fill="#cbd5e1" font-size="12" font-weight="700">② 磁吸拱桥 mac_mag_wedge（4 颗 Φ4×2）</text>
  <rect x="356" y="64" width="196" height="156" rx="12" fill="#182232" stroke="#a78bfa" stroke-width="1.6"/>
  <rect x="404" y="84" width="100" height="116" rx="14" fill="#0d131c" stroke="#334155"/>
  <text x="454" y="146" text-anchor="middle" fill="#64748b" font-size="11">镂空减重拱桥</text>
  <g>
    <circle cx="378" cy="96" r="11" fill="#2563eb" stroke="#bfdbfe" stroke-width="1.5"/><text x="378" y="100" text-anchor="middle" fill="#fff" font-size="10.5" font-weight="700">S面</text>
    <circle cx="530" cy="96" r="11" fill="#2563eb" stroke="#bfdbfe" stroke-width="1.5"/><text x="530" y="100" text-anchor="middle" fill="#fff" font-size="10.5" font-weight="700">S面</text>
    <circle cx="378" cy="166" r="11" fill="#2563eb" stroke="#bfdbfe" stroke-width="1.5"/><text x="378" y="170" text-anchor="middle" fill="#fff" font-size="10.5" font-weight="700">S面</text>
    <circle cx="530" cy="166" r="11" fill="#2563eb" stroke="#bfdbfe" stroke-width="1.5"/><text x="530" y="170" text-anchor="middle" fill="#fff" font-size="10.5" font-weight="700">S面</text>
  </g>
  <text x="454" y="236" text-anchor="middle" fill="#94a3b8" font-size="10.5">4 颗全 S 极朝向贴合面（同 53.0×20.0 mm 间距）</text>

  <!-- Far right tip box -->
  <rect x="574" y="64" width="166" height="156" rx="10" fill="#141c28" stroke="#334155"/>
  <text x="588" y="88" fill="#fbbf24" font-size="12" font-weight="700">防装反 3 步秘诀</text>
  <text x="588" y="112" fill="#cbd5e1" font-size="11">1. 先粘主机背柱 4 颗与</text>
  <text x="588" y="128" fill="#cbd5e1" font-size="11">   底脚 4 颗（全N朝外）；</text>
  <text x="588" y="152" fill="#cbd5e1" font-size="11">2. 另 4 颗隔后壳自然吸</text>
  <text x="588" y="168" fill="#cbd5e1" font-size="11">   合定位，在朝外一面</text>
  <text x="588" y="184" fill="#fca5a5" font-size="11">   用记号笔点红点；</text>
  <text x="588" y="206" fill="#6ee7b7" font-size="11">3. 红点朝拱桥槽底压入！</text>
</svg>"""


def build_html() -> str:
    imgs = {
        "hero": encode_render_webp("01_mac_front_hero.png", max_w=1280),
        "opaque": encode_render_webp("14_opaque_lightring_edition.png", max_w=1200),
        "rear": encode_render_webp("02_mac_rear_louvers.png", max_w=1080),
        "plates": encode_render_webp("13_bambu_x2d_plates.png", max_w=1200),
        "pcb_front": encode_render_webp("11_pcb_front_detail.png", max_w=1080),
        "pcb_rear": encode_render_webp("12_pcb_rear_detail.png", max_w=1080),
        "exploded": encode_render_webp("03_mac_exploded.png", max_w=1280),
        "yz_cut": encode_render_webp("05_section_yz_stackup.png", max_w=1080),
        "xy_cut": encode_render_webp("06_section_xy_usbc_battery.png", max_w=1080),
        "poses": encode_render_webp("04_mac_three_poses.png", max_w=1280),
    }

    return f"""<!DOCTYPE html>
<html lang="zh-CN">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1.0">
<title>Sofle-Dongle v1 交互式安装与搭建指南</title>
<style>
:root {{
  --bg: #0b0f16;
  --panel: #131924;
  --panel-alt: #1a2230;
  --border: #283446;
  --text: #eef2f7;
  --muted: #8b98a9;
  --cyan: #38bdf8;
  --blue: #60a5fa;
  --green: #34d399;
  --amber: #fbbf24;
  --coral: #fb7185;
  --purple: #a78bfa;
  --mac: #f1ecdc;
  --code-bg: #090d14;
}}
* {{ box-sizing: border-box; }}
html {{ scroll-behavior: smooth; }}
body {{
  margin: 0;
  background: var(--bg);
  color: var(--text);
  font-family: -apple-system, BlinkMacSystemFont, "PingFang SC", "Hiragino Sans GB", "Microsoft YaHei", sans-serif;
  line-height: 1.65;
  font-size: 15px;
}}
.layout {{
  display: grid;
  grid-template-columns: 280px minmax(0, 1fr);
  min-height: 100vh;
}}
.sidebar {{
  position: sticky;
  top: 0;
  height: 100vh;
  overflow-y: auto;
  background: #0f141e;
  border-right: 1px solid var(--border);
  padding: 20px 16px;
  display: flex;
  flex-direction: column;
  gap: 16px;
}}
.brand {{
  display: flex;
  align-items: center;
  gap: 10px;
  padding-bottom: 12px;
  border-bottom: 1px solid var(--border);
}}
.mac-badge {{
  width: 34px;
  height: 38px;
  border-radius: 6px;
  background: var(--mac);
  border: 2px solid var(--cyan);
  display: flex;
  flex-direction: column;
  align-items: center;
  justify-content: center;
  gap: 4px;
  flex-shrink: 0;
}}
.mac-badge .scr {{
  width: 22px;
  height: 15px;
  border-radius: 2px;
  background: #0d131c;
  display: flex;
  align-items: center;
  justify-content: center;
  color: var(--cyan);
  font-size: 9px;
  font-family: ui-monospace, monospace;
}}
.mac-badge .slot {{
  width: 14px;
  height: 2px;
  background: #334155;
  border-radius: 1px;
}}
.brand h1 {{
  margin: 0;
  font-size: 15px;
  color: var(--text);
  line-height: 1.3;
}}
.brand p {{
  margin: 2px 0 0;
  font-size: 12px;
  color: var(--muted);
}}
.progress-box {{
  background: var(--panel);
  border: 1px solid var(--border);
  border-radius: 10px;
  padding: 12px;
}}
.progress-top {{
  display: flex;
  justify-content: space-between;
  align-items: center;
  font-size: 12.5px;
  margin-bottom: 8px;
}}
.progress-pct {{
  color: var(--green);
  font-weight: 700;
  font-family: ui-monospace, monospace;
}}
.progress-bar {{
  height: 8px;
  border-radius: 99px;
  background: #090d14;
  overflow: hidden;
}}
.progress-fill {{
  height: 100%;
  width: 0%;
  background: linear-gradient(90deg, var(--cyan), var(--green));
  transition: width 0.25s ease;
}}
.reset-btn {{
  margin-top: 8px;
  width: 100%;
  background: transparent;
  border: 1px solid var(--border);
  color: var(--muted);
  font-size: 11.5px;
  padding: 5px 8px;
  border-radius: 6px;
  cursor: pointer;
}}
.reset-btn:hover {{ color: var(--coral); border-color: var(--coral); }}

.config-box {{
  background: var(--panel);
  border: 1px solid var(--border);
  border-radius: 10px;
  padding: 12px;
  display: flex;
  flex-direction: column;
  gap: 10px;
}}
.config-box h3 {{
  margin: 0;
  font-size: 12px;
  color: var(--amber);
  letter-spacing: 0.03em;
}}
.toggle-group label {{
  display: block;
  font-size: 11.5px;
  color: var(--muted);
  margin-bottom: 4px;
}}
.seg {{
  display: grid;
  grid-template-columns: 1fr 1fr;
  background: #090d14;
  border: 1px solid var(--border);
  border-radius: 7px;
  padding: 2px;
  gap: 2px;
}}
.seg button {{
  border: none;
  background: transparent;
  color: var(--muted);
  font-size: 11px;
  padding: 5px 4px;
  border-radius: 5px;
  cursor: pointer;
  transition: all 0.15s;
}}
.seg button.active {{
  background: #1d3247;
  color: var(--cyan);
  font-weight: 600;
}}

.nav-list {{
  display: flex;
  flex-direction: column;
  gap: 4px;
}}
.nav-item {{
  display: flex;
  align-items: center;
  justify-content: space-between;
  text-decoration: none;
  color: var(--muted);
  padding: 7px 10px;
  border-radius: 7px;
  font-size: 12.5px;
  transition: all 0.15s;
}}
.nav-item:hover {{ background: var(--panel); color: var(--text); }}
.nav-badge {{
  font-size: 11px;
  font-family: ui-monospace, monospace;
  padding: 1px 6px;
  border-radius: 99px;
  background: var(--panel-alt);
  color: var(--muted);
}}
.nav-badge.done {{ background: rgba(52, 211, 153, 0.16); color: var(--green); }}

.quick-link {{
  display: block;
  text-align: center;
  text-decoration: none;
  background: linear-gradient(135deg, #1b3650, #1c273b);
  border: 1px solid var(--cyan);
  color: var(--cyan);
  padding: 9px 10px;
  border-radius: 8px;
  font-size: 12.5px;
  font-weight: 600;
}}
.quick-link:hover {{ background: #1e3f5e; }}

.main {{
  padding: 28px 36px 72px;
  max-width: 1060px;
}}
.hero {{
  background: linear-gradient(145deg, #131b28, #0f141e);
  border: 1px solid var(--border);
  border-radius: 14px;
  padding: 24px 26px;
  margin-bottom: 26px;
}}
.hero h2 {{
  margin: 0 0 8px;
  font-size: 24px;
  color: var(--text);
}}
.hero p {{
  margin: 0 0 16px;
  color: #b7c3d4;
  font-size: 14.5px;
}}
.rainbow-strip {{
  display: grid;
  grid-template-columns: repeat(6, 1fr);
  height: 4px;
  border-radius: 99px;
  overflow: hidden;
  margin-bottom: 18px;
}}
.rainbow-strip span:nth-child(1) {{ background: #61bb46; }}
.rainbow-strip span:nth-child(2) {{ background: #fdb827; }}
.rainbow-strip span:nth-child(3) {{ background: #f5821f; }}
.rainbow-strip span:nth-child(4) {{ background: #e03a3e; }}
.rainbow-strip span:nth-child(5) {{ background: #963d97; }}
.rainbow-strip span:nth-child(6) {{ background: #009ddc; }}

.pill-row {{
  display: flex;
  flex-wrap: wrap;
  gap: 8px;
  margin-bottom: 16px;
}}
.pill {{
  font-size: 12px;
  padding: 4px 10px;
  border-radius: 99px;
  background: var(--panel-alt);
  border: 1px solid var(--border);
  color: #cbd5e1;
}}
.pill.hi {{ border-color: rgba(56,189,248,0.45); color: var(--cyan); }}
.pill.warn {{ border-color: rgba(251,191,36,0.45); color: var(--amber); }}

.stage {{
  background: var(--panel);
  border: 1px solid var(--border);
  border-radius: 14px;
  padding: 22px 24px;
  margin-bottom: 24px;
}}
.stage-head {{
  display: flex;
  align-items: center;
  gap: 12px;
  margin-bottom: 14px;
  padding-bottom: 12px;
  border-bottom: 1px solid var(--border);
}}
.stage-num {{
  background: rgba(56, 189, 248, 0.14);
  color: var(--cyan);
  border: 1px solid rgba(56, 189, 248, 0.35);
  font-family: ui-monospace, monospace;
  font-weight: 700;
  font-size: 12.5px;
  padding: 3px 9px;
  border-radius: 6px;
}}
.stage-head h2 {{
  margin: 0;
  font-size: 18.5px;
}}
h3 {{
  margin: 18px 0 10px;
  font-size: 15px;
  color: var(--cyan);
}}
.img-grid {{
  display: grid;
  grid-template-columns: repeat(auto-fit, minmax(300px, 1fr));
  gap: 12px;
  margin: 14px 0;
}}
figure {{
  margin: 0;
  background: #0c1018;
  border: 1px solid var(--border);
  border-radius: 10px;
  overflow: hidden;
}}
figure img {{
  display: block;
  width: 100%;
  height: auto;
  cursor: zoom-in;
}}
figcaption {{
  padding: 8px 12px;
  font-size: 12px;
  color: var(--muted);
  border-top: 1px solid var(--border);
}}
.eng-svg {{
  width: 100%;
  height: auto;
  display: block;
  margin: 14px 0;
}}
.callout {{
  border-radius: 9px;
  padding: 12px 14px;
  margin: 12px 0;
  font-size: 13.5px;
  border-left: 3.5px solid var(--cyan);
  background: rgba(56, 189, 248, 0.08);
}}
.callout.warn {{
  border-left-color: var(--amber);
  background: rgba(251, 191, 36, 0.08);
}}
.callout.danger {{
  border-left-color: var(--coral);
  background: rgba(251, 113, 133, 0.10);
}}
.callout.ok {{
  border-left-color: var(--green);
  background: rgba(52, 211, 153, 0.08);
}}
.variant-box {{
  border: 1px dashed var(--border);
  border-radius: 9px;
  padding: 11px 14px;
  margin: 10px 0;
  background: #101622;
  transition: all 0.2s;
}}
.variant-box.selected {{
  border-style: solid;
  border-color: var(--cyan);
  background: rgba(56, 189, 248, 0.09);
}}
.variant-box.dimmed {{
  opacity: 0.42;
}}
.variant-tag {{
  display: inline-block;
  font-size: 11px;
  font-weight: 700;
  padding: 1px 7px;
  border-radius: 4px;
  margin-right: 6px;
  background: #1d3247;
  color: var(--cyan);
}}

.checklist {{
  list-style: none;
  padding: 0;
  margin: 10px 0;
  display: flex;
  flex-direction: column;
  gap: 7px;
}}
.check-item {{
  display: flex;
  align-items: flex-start;
  gap: 10px;
  padding: 9px 12px;
  background: var(--panel-alt);
  border: 1px solid var(--border);
  border-radius: 8px;
  cursor: pointer;
  transition: border-color 0.15s, opacity 0.15s;
}}
.check-item:hover {{ border-color: #42546e; }}
.check-item.checked {{
  opacity: 0.65;
  border-color: rgba(52, 211, 153, 0.4);
}}
.check-item.checked .check-text {{
  text-decoration: line-through;
  color: var(--muted);
}}
.check-item input {{
  margin-top: 3px;
  accent-color: var(--green);
  width: 16px;
  height: 16px;
  flex-shrink: 0;
}}
.check-text {{ font-size: 13.8px; }}
.check-text code {{
  background: #0d131c;
  padding: 1px 5px;
  border-radius: 4px;
  color: #7dd3fc;
  font-family: ui-monospace, SFMono-Regular, monospace;
  font-size: 12.5px;
}}

table {{
  width: 100%;
  border-collapse: collapse;
  margin: 12px 0;
  font-size: 13px;
}}
th, td {{
  border: 1px solid var(--border);
  padding: 8px 10px;
  text-align: left;
  vertical-align: top;
}}
th {{
  background: #17202e;
  color: var(--cyan);
  font-weight: 600;
}}
tr:nth-child(even) td {{ background: rgba(255,255,255,0.015); }}
td code, p code, li code {{
  background: #0c121b;
  padding: 1px 5px;
  border-radius: 4px;
  color: #93c5fd;
  font-family: ui-monospace, SFMono-Regular, monospace;
  font-size: 12.5px;
}}

.code-card {{
  position: relative;
  background: var(--code-bg);
  border: 1px solid var(--border);
  border-radius: 9px;
  margin: 12px 0;
  overflow: hidden;
}}
.code-bar {{
  display: flex;
  justify-content: space-between;
  align-items: center;
  padding: 6px 12px;
  background: #111826;
  border-bottom: 1px solid var(--border);
  font-size: 11.5px;
  color: var(--muted);
  font-family: ui-monospace, monospace;
}}
.copy-btn {{
  background: #1b283b;
  color: var(--cyan);
  border: 1px solid #304561;
  border-radius: 5px;
  padding: 3px 9px;
  font-size: 11.5px;
  cursor: pointer;
}}
.copy-btn:hover {{ background: #233650; }}
.copy-btn.copied {{ color: var(--green); border-color: var(--green); }}
pre {{
  margin: 0;
  padding: 12px 14px;
  overflow-x: auto;
  font-family: ui-monospace, SFMono-Regular, Menlo, monospace;
  font-size: 12.8px;
  line-height: 1.55;
  color: #dbe7f5;
}}

.faq-search {{
  width: 100%;
  padding: 9px 12px;
  border-radius: 8px;
  border: 1px solid var(--border);
  background: #0c111a;
  color: var(--text);
  font-size: 13.5px;
  margin-bottom: 12px;
}}
details.faq {{
  background: var(--panel-alt);
  border: 1px solid var(--border);
  border-radius: 8px;
  margin-bottom: 8px;
  padding: 10px 14px;
}}
details.faq summary {{
  cursor: pointer;
  font-weight: 600;
  font-size: 13.8px;
  color: var(--text);
}}
details.faq p {{
  margin: 8px 0 2px;
  font-size: 13.3px;
  color: #cbd5e1;
}}

.lightbox {{
  display: none;
  position: fixed;
  inset: 0;
  background: rgba(5, 8, 13, 0.92);
  z-index: 999;
  align-items: center;
  justify-content: center;
  padding: 24px;
  cursor: zoom-out;
}}
.lightbox.open {{ display: flex; }}
.lightbox img {{
  max-width: 95vw;
  max-height: 92vh;
  border-radius: 10px;
  border: 1px solid #3c4d66;
}}

@media (max-width: 900px) {{
  .layout {{ grid-template-columns: 1fr; }}
  .sidebar {{ position: static; height: auto; border-right: none; border-bottom: 1px solid var(--border); }}
  .main {{ padding: 18px 16px 48px; }}
}}
</style>
</head>
<body>
<div class="layout">
  <aside class="sidebar">
    <div class="brand">
      <div class="mac-badge"><div class="scr">^ ^</div><div class="slot"></div></div>
      <div>
        <h1>Sofle-Dongle v1</h1>
        <p>完整安装与搭建工作台</p>
      </div>
    </div>

    <div class="progress-box">
      <div class="progress-top">
        <span>整机搭建进度</span>
        <span class="progress-pct" id="totalPct">0%</span>
      </div>
      <div class="progress-bar"><div class="progress-fill" id="totalBar"></div></div>
      <button class="reset-btn" id="resetBtn" type="button">重置全部勾选进度</button>
    </div>

    <div class="config-box">
      <h3>当前装机配置切换</h3>
      <div class="toggle-group">
        <label>外壳外观版本</label>
        <div class="seg" data-opt="shell">
          <button type="button" data-val="trans" class="active">全半透磨砂壳</button>
          <button type="button" data-val="opaque">不透明+导光环</button>
        </div>
      </div>
      <div class="toggle-group">
        <label>护屏方案</label>
        <div class="seg" data-opt="lens">
          <button type="button" data-val="petg" class="active">0.6mm PETG片</button>
          <button type="button" data-val="acrylic">1.5mm 亚克力</button>
        </div>
      </div>
      <div class="toggle-group">
        <label>704050 电池接线</label>
        <div class="seg" data-opt="bat">
          <button type="button" data-val="cn1" class="active">1.25mm CN1座(推荐)</button>
          <button type="button" data-val="wire">裸线直焊 B+/B-</button>
        </div>
      </div>
      <div class="toggle-group">
        <label>主控 RAW ↔ B+ 实测</label>
        <div class="seg" data-opt="raw">
          <button type="button" data-val="std" class="active">0Ω导通(短接)</button>
          <button type="button" data-val="fly">不通(飞线B+)</button>
        </div>
      </div>
      <div class="toggle-group">
        <label>充电电流 (▲ BOOST)</label>
        <div class="seg" data-opt="chg">
          <button type="button" data-val="300ma" class="active">300mA快充(短接)</button>
          <button type="button" data-val="100ma">100mA慢充(小电芯)</button>
        </div>
      </div>
    </div>

    <nav class="nav-list" id="navList">
      <a class="nav-item" href="#s1"><span>1. 物料清点与复用</span><span class="nav-badge" data-stage-badge="s1">0/0</span></a>
      <a class="nav-item" href="#s2"><span>2. 3D 打印与护屏片</span><span class="nav-badge" data-stage-badge="s2">0/0</span></a>
      <a class="nav-item" href="#s3"><span>3. PCB 焊接与安检</span><span class="nav-badge" data-stage-badge="s3">0/0</span></a>
      <a class="nav-item" href="#s4"><span>4. 亮机刷机与配对</span><span class="nav-badge" data-stage-badge="s4">0/0</span></a>
      <a class="nav-item" href="#s5"><span>5. 磁铁与防穿刺合壳</span><span class="nav-badge" data-stage-badge="s5">0/0</span></a>
      <a class="nav-item" href="#s6"><span>6. Vibe 桥接与字库</span><span class="nav-badge" data-stage-badge="s6">0/0</span></a>
      <a class="nav-item" href="#s7"><span>7. 速查与故障排查</span><span class="nav-badge" data-stage-badge="s7">FAQ</span></a>
    </nav>

    <a class="quick-link" href="../pcb/docs/soldering_guide.html" target="_blank">打开交互式 PCB 焊接工作台 ↗</a>
  </aside>

  <main class="main">
    <section class="hero">
      <div class="rainbow-strip"><span></span><span></span><span></span><span></span><span></span><span></span></div>
      <h2>Sofle-Dongle v1 完整安装与搭建指南</h2>
      <p>面向回板收件后的实操手册：严格遵循 <strong>「清点物料 → 3D 打印 → PCB 分步焊接 → 裸板亮机与 1 拖 2 刷机配对 → 磁铁与防穿刺合壳 → macOS Vibe Bridge 搭建与中文字库烧录」</strong> 顺序推进，勾选进度会自动保存在本地浏览器。</p>
      <div class="pill-row">
        <span class="pill hi">Rev 2.2.1 · 哑光黑沉金 PCBA</span>
        <span class="pill hi">Rev 5.2 · 零死锁外推盲插 USB-C 漏斗 · 半透/导光环双版</span>
        <span class="pill hi">12× Φ4×2 统一 53×20 mm 磁阵</span>
        <span class="pill hi">四角 4× M2×12 铜柱 + 4× M2×6 KM (Ø4.9 兼容 4mm 批头)</span>
        <span class="pill hi">9× SK6812MINI-E + AO3401A</span>
        <span class="pill hi">300mA 快充 (短接 ▲ BOOST)</span>
        <span class="pill">捷兴泰 13P 主控 (B-/B+ 留空)</span>
        <span class="pill">704050 (1800 mAh) 宽松防穿刺电池仓</span>
        <span class="pill warn">铁律：先裸板亮机配对，再合壳粘电池</span>
      </div>
      <div class="img-grid">
        <figure>
          <img src="{imgs['hero']}" alt="Sofle-Dongle v1 半透磨砂 PETG 整机实景" class="zoomable">
          <figcaption>标准半透磨砂 PETG 版 · Rev 5.2 三围 68.8 × 36.6 × 68.3 mm（独立盲插 USB-C 漏斗 · 42.2×32 零遮挡屏幕窗 · 15/15 水密 · 120/120 BVH 零干涉）</figcaption>
        </figure>
        <figure>
          <img src="{imgs['opaque']}" alt="不透明复古双拼壳 + 中缝透明 PETG 导光环版实景" class="zoomable">
          <figcaption>可选「不透明复古双拼壳 + 中缝 1.57 mm 透明 PETG 导光环版」· 零切槽全厚前壳与 360° 合缝柔光灯带</figcaption>
        </figure>
      </div>
    </section>

    <!-- STAGE 1 -->
    <section class="stage" id="s1">
      <div class="stage-head"><span class="stage-num">STAGE 01</span><h2>物料清点、复用核对与工具准备</h2></div>
      <p>拆开嘉立创 PCB 与淘宝快递后，按“新购物料 / 复用 Sofle 备件”逐项点验，特别核对 2.0" 屏幕 8 脚线序与 704050 电池外形。</p>

      <h3>1.1 本次新购物料核对</h3>
      <ul class="checklist" data-stage="s1">
        <li class="check-item"><input type="checkbox" data-id="s1_pcb"><span class="check-text"><strong>Rev 2.2.1 载板 PCB</strong>（<code>54.0 × 56.0 × 1.60 mm</code>，2 层板）外观无划伤断线</span></li>
        <li class="check-item"><input type="checkbox" data-id="s1_lcd"><span class="check-text"><strong>2.0" ST7789V 彩屏</strong>（<code>GMT020-02-8P VER:1.21</code> 蓝板 <code>62.0×37.1 mm</code>，不焊针）正面朝己、8P 在右时自上而下丝印确认为 <code>GND-VCC-SCL-SDA-RES-DC-CS-BLK</code></span></li>
        <li class="check-item"><input type="checkbox" data-id="s1_flash"><span class="check-text"><strong>16 MB Flash</strong> <code>W25Q128JVSIQ</code>（SOIC-8 208mil）×1 + <strong>断电管</strong> <code>AO3401A</code>（SOT-23）×1</span></li>
        <li class="check-item"><input type="checkbox" data-id="s1_sw"><span class="check-text"><strong>凯华 Choc V1 热插拔轴座</strong>（<code>CPG135001S30</code>，与 Sofle MX 轴座不通用）×1 + <strong>Choc V1 矮轴</strong> ×1 + <strong>贴片微动</strong>（<code>3×4×2 mm</code>）×3 + <strong>侧按复位微动</strong>（<code>C136662 / HY-C-01</code>）×1</span></li>
        <li class="check-item"><input type="checkbox" data-id="s1_res"><span class="check-text"><strong>0603 电阻</strong>：<code>100 kΩ</code> ×2（<code>R_RGB_PU / R_BL2</code>）、<code>10 kΩ</code> ×1（<code>R_FL_CS</code>）、<code>100 Ω</code> ×1（<code>R_BL1</code>）</span></li>
        <li class="check-item"><input type="checkbox" data-id="s1_bat"><span class="check-text"><strong>704050 锂电池（1800 mAh，亦兼容 603450 / 604050）</strong>×1，游标卡尺确认含保护板及双面胶后 <code>≤ 41.0 × 54.0 × 8.0 mm</code>（Rev 5.2 宽松电池仓 120/120 BVH 实模验证）</span></li>
      </ul>

      <h3>1.2 从 Sofle 备件直接复用</h3>
      <ul class="checklist" data-stage="s1">
        <li class="check-item"><input type="checkbox" data-id="s1_reuse_mcu"><span class="check-text"><strong>ProMicro nRF52840 主控</strong>（实购 <code>捷兴泰电子 · Promicro NRF52840</code>，<code>33.00 × 17.78 mm</code>，<strong>每侧 13 孔</strong>，附 2.54 mm 排针）×1：最靠 USB-C 的第 1 对孔 <code>B-/B+</code> 留空不焊排针，仅切 <code>2×12P</code> 焊第 2～13 孔；<strong>焊排针前先短接主控背面 <code>▲ BOOST</code> 开启 <code>300 mA</code> 快充</strong>（适配 <code>704050</code> + 原装 ALPS <code>C109335</code> 300 mA 开关；仅 <code>&lt;500 mAh</code> 小电芯或 50 mA 开关维持 100 mA）</span></li>
        <li class="check-item"><input type="checkbox" data-id="s1_reuse_parts"><span class="check-text"><strong>SK6812MINI-E 反贴灯珠</strong> ×9（建议备 12 颗）、<strong>ALPS SSSS811101</strong> 电源开关 ×1、<code>0603 330Ω</code> ×1、<code>0805 10µF</code> ×1、<code>0603 100nF</code> ×5、<strong>统一 <code>Φ4×2 mm</code> N52 磁铁 ×12</strong>（底脚 4 + 背柱 4 + 拱桥 4，共享 <code>53×20 mm</code> 网格；如用插头再备 <code>A1254WR-S-2P</code> ×1）</span></li>
        <li class="check-item"><input type="checkbox" data-id="s1_reuse_hw"><span class="check-text"><strong>M2 紧固五金（100% 复用 Sofle 备件，四角全金属绝不滑丝！）</strong>：<strong><code>M2 × 6 mm</code> 90° KM 沉头螺丝</strong>（也兼容平头/盘头）×<strong>4 颗</strong> + <strong><code>M2 × 12 × Φ3.0 mm</code> 圆形双通铜柱</strong> ×<strong>4 颗</strong>（粘入前壳全部四角 <code>Φ3.38 × 12.2 mm</code> 宽松水滴导胶盲孔；后壳 <code>Ø4.90 mm</code> 通道兼容 4 mm 精密批头）</span></li>
        <li class="check-item"><input type="checkbox" data-id="s1_tools"><span class="check-text">备齐<strong>控温烙铁（280–300 °C）</strong>、斜口水口钳、万用表、<strong>Kapton 高温绝缘胶带</strong>、薄双面胶与 401 胶</span></li>
      </ul>
    </section>

    <!-- STAGE 2 -->
    <section class="stage" id="s2">
      <div class="stage-head"><span class="stage-num">STAGE 02</span><h2>3D 打印指南（Bambu X2D 全套 15 款，含盲插漏斗与不透明透光环版）</h2></div>
      <p>双击工程根目录 <code>sofle_dongle_v1_bambu_plated.3mf</code>（AMS 多色 + PLA 异料支撑 <strong>5 盘版</strong>：第 2 盘 5 组同色逐件仅 9 次换色 / <code>1h 40m</code> / <code>21.0 g</code>，不透明前/后壳拆分第 4/5 盘直省 7h+ 与 89 g 废料）或 <code>sofle_dongle_v1_bambu_mono.3mf</code>（单色同料 <strong>3 盘极速版</strong>），两份工程均通过 <strong>BambuStudio CLI 02.09.02.65 全 8 盘完整 G-code 切片验收</strong>（全 PETG 槽严格 <code>245/250 °C</code>、内部盲孔/磁槽/M2 孔 <strong>0 卡支撑</strong>）。</p>

      <div class="variant-box" data-vgroup="shell" data-vval="trans">
        <span class="variant-tag">当前外壳方案：全半透磨砂 PETG 壳</span>
        打印 AMS <strong>第 1 盘（半透 <code>mac_front</code> + <code>mac_back</code>，<code>6h 11m</code>）+ 第 2 盘（四色 10 件逐件，<code>1h 40m / 21.0 g</code>）</strong>（单色版直接打第 1 盘 12 件，<code>5h 34m</code>），9 颗 <code>SK6812MINI-E</code> 柔光穿透整机壳壁。
      </div>
      <div class="variant-box" data-vgroup="shell" data-vval="opaque">
        <span class="variant-tag">当前外壳方案：1984 不透明复古双拼壳 + 中缝透明导光环</span>
        打印 AMS <strong>第 4 盘（双色米白前壳，仅 6 换色 <code>3h 37m</code>）+ 第 5 盘（深岩灰后壳，0 换色 <code>3h 03m</code>）+ 第 2 盘（四色配件）+ 第 3 盘（必打槽 1 透明 PETG <code>mac_light_ring</code>，<code>1.57 mm</code> 平躺 0 支撑）</strong>（单色版打第 3 盘 + 第 2 盘导光环 + 第 1 盘配件）。
      </div>

      <div class="variant-box" data-vgroup="lens" data-vval="petg">
        <span class="variant-tag">当前护屏方案：透明 PETG 打印片 0.6 mm</span>
        单独导入 <code>out/step/mac_petg_lens_0p6mm.step</code>（或 <code>stl/</code>），使用<strong>光滑 PEI 板</strong>、层高 <code>0.10–0.12 mm</code>、<strong>100% 同向直线（Aligned Rectilinear）</strong>填充、流量 <code>101%</code>、慢速 <code>20–30 mm/s</code>、<strong>完全关闭冷却风扇</strong>、喷嘴加温 <code>+5~10 °C</code>（<code>250–260 °C</code>）直打，可获得最佳透明度。
      </div>
      <div class="variant-box" data-vgroup="lens" data-vval="acrylic">
        <span class="variant-tag">备选护屏方案：1.5 mm 定制亚克力</span>
        向淘宝激光切割店按全整数尺寸定制 <code>44 × 34 × 1.5 mm</code>（四角 <code>R2</code>）透明或浅茶色亚克力（与 Sofle 主键盘同厚），无需打印 <code>mac_petg_lens_0p6mm</code>。
      </div>

      <figure>
        <img src="{imgs['plates']}" alt="Bambu X2D 双方案打印排版总览" class="zoomable">
        <figcaption>Bambu X2D 双方案排版总览：AMS 5 盘版（逐件第 2 盘 9 换色 + 不透明前/后壳独立第 4/5 盘）与单色 3 盘版，全 8 盘通过 BambuStudio CLI G-code 实测</figcaption>
      </figure>

      <table>
        <thead><tr><th>零件文件（out/step/）</th><th>数量</th><th>推荐耗材</th><th>摆放与关键参数</th></tr></thead>
        <tbody>
          <tr><td><code>mac_front.step</code> / <code>mac_back.step</code></td><td>各 1</td><td>半透磨砂自然色 PETG</td><td><code>68.80×18.70×68.30</code> / <code>68.80×23.20×68.30 mm</code>；正立同向打印，<code>42.2×32.0 R0.70</code> 零遮挡屏幕窗 + 开放后口侧控 U 槽 + 四角 <code>Φ3.38</code> 宽松铜柱盲孔 + 后壳 <code>Ø4.90 mm</code> 4mm 批头兼容沉孔 + <code>0.85 mm</code> 加厚背皮磁槽（零暂停）</td></tr>
          <tr><td><code>mac_front_opaque</code> / <code>mac_back_opaque</code> / <code>mac_light_ring</code> <em>(可选)</em></td><td>各 1</td><td>不透明米白 / 深岩灰 + 透明 PETG 环</td><td><code>68.80×18.70×68.30</code> / <code>68.80×23.20×68.30</code> / <code>68.60×61.98×1.57 mm</code>；零切槽全厚前壳 + 3 内定位舌；<code>mac_light_ring</code> 平躺 0 支撑直打（<code>0.22 mm</code> 宽松滑配 + 防象脚倒角）</td></tr>
          <tr><td><code>mac_usbc_funnel.step</code> <em>(新增)</em></td><td>1</td><td>深岩灰 PETG（4 层墙）</td><td><code>19.20×12.00×10.00 mm</code>；<strong>独立 0 支撑外推式盲插 USB-C 漏斗</strong>，<code>8.0×14.0 R2.2</code> 宽井 + <code>0.65 mm</code> 封闭防偏底壁（<code>5.2×11.2 R1.7</code> 口），装完 PCBA 后从左侧外壁直推入壳</td></tr>
          <tr><td><code>mac_battery_shield.step</code></td><td>1</td><td>亮橙/自然色 PETG</td><td><code>63.40×53.30×1.20 mm</code>；<strong>必须平躺贴床直打（零支撑）</strong>，<code>shield_y0 = 20.95 mm</code>（距剪脚排针尾 <code>≥ 2.11 mm</code>），带 <code>0.20 mm/侧</code> 温柔卡扣与顶部 <code>11×2.6 mm</code> 易拆拉手缺口</td></tr>
          <tr><td><code>mac_mag_wedge.step</code></td><td>1</td><td>同色半透 PETG / 深岩灰</td><td><code>62.00×51.14×14.20 mm</code>；<code>51.1 mm</code> 脊背贴床零支撑直打，<code>45°</code> 六角拱形减重窗 + 真实 <code>2.05 mm</code> 平齐磁槽，4 层墙</td></tr>
          <tr><td><code>mac_floppy_choc_keycap.step</code></td><td>1</td><td>复古米白 PETG/PLA+</td><td><code>17.00×8.60×9.90 mm</code>；<code>5.20 mm</code> 防透缝键帽 + <code>1.40 mm</code> 实心止位桥，<strong>6 层墙实心 Choc 轴脚</strong>，<code>0.38 mm/边</code> 宽松框</td></tr>
          <tr><td><code>mac_chin_k23</code>(×2) / <code>k4</code> / <code>badge_inlay</code></td><td>共 4</td><td>深灰 / 活力橙 / 海蓝</td><td><code>4.40×4.40×10.25</code> / <code>11.60×4.40×10.25</code> / <code>3.95×4.75×0.60 mm</code>；零支撑直打（微键带 <code>0.20 mm</code> 外裙边），顶平直 + 底 <code>-Z</code> 单侧 45° 防脱凸边（<code>0.28 mm/边</code> 宽松滑配）</td></tr>
          <tr><td><code>mac_power_slider</code> / <code>mac_reset_pin</code></td><td>各 1</td><td>活力橙 / 深灰 PETG</td><td><code>6.60×8.20×4.75</code> / <code>6.40×3.55×3.85 mm</code>；零支撑直打；<strong>装完 PCBA 后直落装入开放后口 U 槽</strong>：<code>2.10 mm</code> 宽叉口拨片 + 顶部 <code>+Z</code> 单侧防呆复位键（<code>0.50 mm</code> 防预压气隙）</td></tr>
          <tr><td><code>mac_petg_lens_0p6mm.step</code></td><td>1</td><td>高透自然色 PETG</td><td><code>44.00×34.00×0.60 mm</code>；光滑 PEI 板 + 关风扇 + 100% 同向直线慢打（首版免买亚克力）</td></tr>
        </tbody>
      </table>

      <ul class="checklist" data-stage="s2">
        <li class="check-item"><input type="checkbox" data-id="s2_shell"><span class="check-text">完成 <code>mac_front</code>、<code>mac_back</code>、<code>mac_mag_wedge</code> 及 <code>mac_battery_shield</code>（平躺光面）打印并确认内部盲孔/磁槽 0 卡支撑</span></li>
        <li class="check-item"><input type="checkbox" data-id="s2_btns"><span class="check-text">完成全部配件（含独立盲插 <code>mac_usbc_funnel</code>、6 墙软驱键帽、K2/K3×2、K4、电源拨杆、防呆复位键、左下铭牌）打印，试放前壳均顺滑无卡滞</span></li>
        <li class="check-item"><input type="checkbox" data-id="s2_lens"><span class="check-text">准备好首版 <code>0.6 mm</code> 透明 PETG 护屏片（或 <code>44×34×1.5 mm R2</code> 亚克力）并拭净指纹灰尘</span></li>
      </ul>
    </section>

    <!-- STAGE 3 -->
    <section class="stage" id="s3">
      <div class="stage-head"><span class="stage-num">STAGE 03</span><h2>PCB 分步焊接、强制剪脚与冷态安检</h2></div>
      <div class="callout">
        <strong>建议双屏对照焊接：</strong>点击左侧蓝色按钮或在下方打开 <a href="../pcb/docs/soldering_guide.html" target="_blank" style="color:var(--cyan);font-weight:700;">pcb/docs/soldering_guide.html</a>，可按步骤高亮每一颗器件的精确焊盘与极性方向。
      </div>

      {SVG_POWER_CHECK}

      <div class="variant-box" data-vgroup="raw" data-vval="std">
        <span class="variant-tag">主控 RAW↔B+ = 0 Ω（标准板）</span>
        在 Step 3 直接用锡桥短接背面 <code>JP_BAT_RAW</code> 即可实现开关后零飞线供电。
      </div>
      <div class="variant-box" data-vgroup="raw" data-vval="fly">
        <span class="variant-tag">主控 RAW↔B+ 不通（非标板）</span>
        <strong>务必保持 <code>JP_BAT_RAW</code> 断开！</strong>在 Step 6 焊完主控后，从背面 <code>PAD_MCU_BPLUS</code> 飞一根细硅胶线直连主控第 1 对孔的 <code>B+</code> 焊盘，严防 5 V 倒灌锂电。
      </div>

      <div class="variant-box" data-vgroup="chg" data-vval="300ma">
        <span class="variant-tag" style="background:#0f3a2e;color:#34d399;">当前已启用：300 mA 快充（短接主控背面 ▲ BOOST）</span>
        本机采用 <code>704050</code>（<code>1800 mAh &gt; 500 mAh</code>）+ <strong>原装 ALPS <code>SSSS811101</code>（<code>C109335</code>，额定 <code>300 mA</code>）</strong> 开关，完全承受 <code>300 mA</code> 充电电流（充满缩至约 <strong>6.5–7.5 小时</strong>）。<strong>务必在把 <code>U1</code> 焊上载板排针之前</strong>，先翻转主控背面用锡桥短接 <code>RST / VCC</code> 旁的 <code>▲ BOOST</code> 双焊盘（焊上载板后背面紧贴载板无法再用烙铁触及！满流充电时避免高频带载拨动开关）。
      </div>
      <div class="variant-box" data-vgroup="chg" data-vval="100ma">
        <span class="variant-tag">仅小电芯/非原装开关：维持 100 mA（BOOST 断开）</span>
        仅当你更换 <code>&lt; 500 mAh</code> 小电芯、非原装 <code>50 mA</code> 拨动开关（或正版 <code>500 mA</code> nice!nano v2）时，才保持主控背面 <code>▲ BOOST</code> 断开维持 <code>100 mA</code> 慢充。
      </div>

      <div class="callout ok">
        <strong>13 孔 ProMicro 多出的 <code>B+ / B-</code> 是干什么的？</strong> 捷兴泰 <code>33.00 × 17.78 mm</code> 开发板把 3.7V 锂电池专用充放电正负极 <code>B- / B+</code> 移到了最靠 USB-C 的第 1 对外排孔（板上 <code>B+</code> 与 <code>RAW</code> 内部相通均为 <code>BATTERY+</code>，<code>B-</code> 为 <code>GND</code>）。采用本载板 <code>SW_PWR</code> 电源总开关方案时，电池正极经 <code>CN1 / PAD_BPLUS → SW_PWR → JP_BAT_RAW → RAW (Pin 24)</code> 供电，因此 <strong>第 1 对孔 <code>B-/B+</code> 不要插排针，留空悬空即可</strong>，只切 <code>2×12P</code> 排针焊在第 2～13 孔（<code>006 ↔ Pin 1</code>、<code>RAW ↔ Pin 24</code>）；仅当遇到非标板 <code>RAW ≠ B+</code> 时才从 <code>PAD_MCU_BPLUS</code> 飞线到这个 <code>B+</code> 孔。
      </div>

      {SVG_PROMICRO_13P}

      {SVG_PINOUT}

      <div class="img-grid">
        <figure><img src="{imgs['pcb_front']}" alt="哑光黑沉金 PCBA 正面装屏与裸板对照" class="zoomable"><figcaption>哑光黑沉金 PCBA 正面：2.0" 彩屏、SW1 软驱矮轴、SW2..4 微动及上额/侧翼 5 颗反贴灯</figcaption></figure>
        <figure><img src="{imgs['pcb_rear']}" alt="哑光黑沉金 PCBA 背面全底层元件" class="zoomable"><figcaption>哑光黑沉金 PCBA 背面：ProMicro 主控、W25Q128、AO3401A、ALPS 开关、侧按复位与下巴 4 颗灯</figcaption></figure>
      </div>

      <h3>按高度由低到高逐项焊接</h3>
      <ul class="checklist" data-stage="s3">
        <li class="check-item"><input type="checkbox" data-id="s3_smd"><span class="check-text"><strong>Step 1 背面阻容与 Q_RGB</strong>：焊 <code>R_RGB_PU (100k)</code>、<code>R_RGB_DIN (330Ω)</code>、<code>R_FL_CS (10k)</code>、<code>R_BL1 (100Ω)</code>、<code>R_BL2 (100k)</code>、<code>C1 (10µF)</code>、<code>C2..C6 (100nF)</code> 与 <code>Q_RGB (AO3401A)</code>；<code>R_LED_EXP</code> / <code>J_EXP</code> 保持空焊</span></li>
        <li class="check-item"><input type="checkbox" data-id="s3_u2"><span class="check-text"><strong>Step 2 背面 Flash U2</strong>：核对 <code>W25Q128JVSIQ</code> Pin 1 圆点朝向丝印，拖焊 8 脚并目检无连锡</span></li>
        <li class="check-item"><input type="checkbox" data-id="s3_edge"><span class="check-text"><strong>Step 3 背面开关、复位与跳线</strong>：焊 <code>SW_PWR</code>（先固 4 接地耳再焊 3 脚）、侧按 <code>RSW1</code>（按钮朝右板边）、按配置处理 <code>CN1</code> 与 <code>JP_BAT_RAW</code></span></li>
        <li class="check-item"><input type="checkbox" data-id="s3_led_bot"><span class="check-text"><strong>Step 4 背面下巴 4 灯与轴座</strong>：烙铁调 <strong>≤ 300 °C</strong>，单脚 &lt; 2 s 焊 <code>LED3..LED6</code>（斜角脚 = Pin 1 GND，发光面朝前）与 <code>SW1</code> Choc V1 热插拔轴座</span></li>
        <li class="check-item"><input type="checkbox" data-id="s3_led_top"><span class="check-text"><strong>Step 5 正面 5 灯与 3 微动</strong>：翻至正面控温焊 <code>LED1 / LED2 / LED7 / LED8 / LED9</code>（向后透光）及摆正焊接 <code>SW2 / SW3 / SW4</code></span></li>
        <li class="check-item"><input type="checkbox" data-id="s3_boost"><span class="check-text"><strong>Step 6a（焊排针前必做！）短接主控背面 <code>▲ BOOST</code> 开启 300 mA 快充</strong>：翻转 <code>ProMicro nRF52840</code> 背面朝上，用锡桥短接 <code>RST / VCC</code> 旁的 <code>▲ BOOST</code> 双焊盘（适配 <code>704050</code> + 原装 ALPS <code>C109335</code> 300 mA；一旦焊上载板主控背面将被挡住无法补焊！）</span></li>
        <li class="check-item"><input type="checkbox" data-id="s3_u1"><span class="check-text"><strong>Step 6b 焊 13P 主控 U1（留空 <code>B-/B+</code>）并正反双面强制剪脚</strong>：载板背面朝你（USB-C 边在右）→ 主控芯片面朝你、Type-C 朝右、粉色天线朝左 → 仅切 <code>2×12P</code> 排针焊第 2～13 孔（<code>006 ↔ Pin 1</code>、<code>RAW ↔ Pin 24</code>），第 1 对孔 <code>B-/B+</code> 留空悬空；<strong>正面</strong> 24 根排针剪短至 <strong>≤ 0.7 mm</strong>，同时将<strong>背面</strong>（朝向电池仓侧）24 根排针余尾剪短至 <strong>≤ 1.5 mm</strong>（留足 <code>≥ 2.11 mm</code> 隔板安全间隙）</span></li>
        <li class="check-item"><input type="checkbox" data-id="s3_lcd"><span class="check-text"><strong>Step 7 贴绝缘并焊 2.0" 彩屏</strong>：屏幕蓝板背面贴满 <strong>Kapton 高温绝缘胶带</strong>，保留原装黑色塑胶座直焊 <code>1×8P 2.54 mm</code> 排针到右侧 <code>J_LCD</code>（可在屏幕左半背面垫一片 <code>~2.5 mm</code> 软 EVA 泡棉避开 SMD 元件，防单边排针微倾）</span></li>
        <li class="check-item"><input type="checkbox" data-id="s3_cold"><span class="check-text"><strong>Step 8 上电前万用表 5 项冷态必检</strong>：① <code>VCC↔GND &gt; 10kΩ</code> ② <code>VCC_RGB↔GND &gt; 10kΩ</code> ③ <code>U2.1(/CS)↔VCC ≈ 10kΩ</code> ④ <code>SW_PWR</code> 拨上导通/拨下断开 ⑤ 核对电池正负极丝印</span></li>
      </ul>
    </section>

    <!-- STAGE 4 -->
    <section class="stage" id="s4">
      <div class="stage-head"><span class="stage-num">STAGE 04</span><h2>裸板亮机自检 + 刷写三端固件 + 1 拖 2 配对</h2></div>
      <div class="callout warn">
        <strong>为什么必须合壳前刷机？</strong>未封壳前可直接触碰排针与焊盘，一旦发现屏幕批次方向倒置 180° 或某颗灯虚焊，2 分钟就能修完；当前 <code>firmware/out/</code> 预编译产物已就绪为 <strong>FW 2.5.0</strong>（1984 麦金塔开机/唤醒过场 + 8 套全彩 7s 彩蛋 + <strong>22 套高清主题含 RX-0 独角兽三机体变形</strong> + OLED 对等遥测三进度条 + <code>RAND/SEQ/LOCK</code> 轮播 + 4 组机身双键组合 + 纯电池单灯 ECO；Dongle <code>.uf2</code> 约 <code>1.3 MB</code>）。
      </div>

      <div class="callout danger">
        <strong>首次必查 · nRF52840 Bootloader 升级（需 ≥ 0.9.0，推荐 0.11.0）：</strong>双击复位键打开 <code>NICENANO</code> 盘内的 <code>INFO_UF2.TXT</code>；若为老版 <strong><code>0.6.0</code></strong>（用户区上限仅 <code>540 KB</code>，装不下约 <code>654 KB</code> 的 FW 2.5.0 固件，会导致 U 盘不退出、红蓝灯闪黑屏），须先拖入官方 <code>update-nice_nano_bootloader-0.11.0_nosd.uf2</code> 升级至 <code>0.11.0</code>（空间扩至 <code>796 KB</code>）后再继续！
      </div>

      <table>
        <thead><tr><th>步骤</th><th>刷入目标</th><th>拖入 NICENANO 的 .uf2 文件（firmware/out/）</th></tr></thead>
        <tbody>
          <tr><td>① 清旧配对</td><td>Dongle + 左手 + 右手（三端各一次）</td><td><code>sofle_v21_settings_reset.uf2</code></td></tr>
          <tr><td>② 刷接收器</td><td>Sofle-Dongle 主机（Central）</td><td><code>sofle_v21_dongle_studio.uf2</code></td></tr>
          <tr><td>③ 刷左手从机</td><td>Sofle 左半手（Peripheral）</td><td><code>sofle_v21_left_periph.uf2</code></td></tr>
          <tr><td>④ 刷右手从机</td><td>Sofle 右半手（Peripheral）</td><td><code>sofle_v21_right_periph.uf2</code></td></tr>
        </tbody>
      </table>

      <ul class="checklist" data-stage="s4">
        <li class="check-item"><input type="checkbox" data-id="s4_boot"><span class="check-text"><strong>核对 Dongle Bootloader 版本</strong>：双击 <code>RSW1</code> 检查 <code>NICENANO/INFO_UF2.TXT</code>；若显示 <code>0.6.0</code>，先拖入 <code>update-nice_nano_bootloader-0.11.0_nosd.uf2</code> 升级至 <code>0.11.0</code></span></li>
        <li class="check-item"><input type="checkbox" data-id="s4_reset"><span class="check-text">三端依次插 USB-C、快速双击复位键弹出 <code>NICENANO</code> 盘，各刷一次 <code>sofle_v21_settings_reset.uf2</code> 清空旧绑定</span></li>
        <li class="check-item"><input type="checkbox" data-id="s4_flash"><span class="check-text">再次双击进 Bootloader，分别刷入 <code>dongle_studio</code>、<code>left_periph</code>、<code>right_periph</code> 三个正式固件</span></li>
        <li class="check-item"><input type="checkbox" data-id="s4_verify"><span class="check-text"><strong>裸板四项亮机验收</strong>：① 2.0" 彩屏清晰正立显示 <code>USB / BASE</code> ② 9 颗 <code>SK6812MINI-E</code> 全环流畅亮彩 ③ K1–K4 四键均可触发/切页 ④ 同时打开 Sofle 左右开关，3–5 秒内显示 <code>Lxx% Rxx%</code> 且左右手打字正常</span></li>
      </ul>

      <div class="code-card">
        <div class="code-bar"><span>如需翻转屏幕方向（修改 sofle_dongle.overlay 中 mdac 0xA0 ↔ 0x60）或重编固件</span><button class="copy-btn" type="button">复制命令</button></div>
        <pre>cd firmware
./build_local.sh dongle_only
# 一次编齐 Dongle + 左从机 + 右从机：
./build_local.sh dongle</pre>
      </div>
    </section>

    <!-- STAGE 5 -->
    <section class="stage" id="s5">
      <div class="stage-head"><span class="stage-num">STAGE 05</span><h2>四角 4 颗铜柱、12 颗 Φ4×2 同距磁铁粘装与防穿刺整机合壳</h2></div>

      {SVG_MAGNETS}

      <div class="callout warn">
        <strong>Rev 5.2 零死锁装配顺序说明（关键！）：</strong>左侧盲插通道已拆分为独立 0 支撑外推式漏斗 <code>mac_usbc_funnel</code>，右侧 <code>mac_power_slider</code> 与 <code>mac_reset_pin</code> 升级为<strong>开放后口 U 槽后装结构</strong>。请严格按 <strong>① 粘四角 4 颗铜柱（<code>Φ3.38 mm</code> 宽松盲孔）与 12 颗 <code>Φ4×2</code> 磁铁 → ② 前壳放入护屏片与单侧防呆微键 → ③ 完整 PCBA+彩屏垂直 <code>-Y</code> 0° 一键落位 → ④ 外推装入 <code>mac_usbc_funnel</code>（内侧 <code>±Z</code> 防脱翼朝后壳）、直落装入 <code>mac_power_slider</code> 与 <code>mac_reset_pin</code>（顶部防呆键朝上！）→ ⑤ 后壳装电池隔板（不透明版落入 <code>mac_light_ring</code>）合壳，用 4 mm 精密批头锁紧 4 颗 <code>M2×6</code> 螺丝</strong> 推进！
      </div>

      <div class="img-grid">
        <figure><img src="{imgs['exploded']}" alt="Sofle-Dongle v1 完整机械爆炸装配图" class="zoomable"><figcaption>Rev 5.2 爆炸装配图（独立盲插 USB-C 漏斗、开放后口双侧控键、5.2 mm 实心止位桥软驱帽、四角 4 铜柱、带拉手缺口隔板与 704050 电池）</figcaption></figure>
        <figure><img src="{imgs['rear']}" alt="背部 3/4 视角：45°底座、四角 Ø4.90mm 水滴M2沉孔与外推盲插 USB-C 漏斗" class="zoomable"><figcaption>背部视角：45° 无悬垂底座、四角统一 Ø4.90 mm 4mm 批头兼容沉孔、独立深岩灰盲插 USB-C 漏斗与 0.85 mm 加厚背皮磁阵</figcaption></figure>
        <figure><img src="{imgs['yz_cut']}" alt="Y-Z 纵剖面防穿刺电池隔板与真实2.54mm屏幕排针堆叠" class="zoomable"><figcaption>Y-Z 纵剖面：42.2×32 零遮挡屏幕窗、真实 2.54 mm 排针堆叠、shield_y0 = 20.95 mm（距剪脚排针尾 ≥ 2.11 mm）与宽松 704050 电芯</figcaption></figure>
        <figure><img src="{imgs['xy_cut']}" alt="X-Y 横剖面独立盲插 USB-C 漏斗与四角 M2x12 铜柱" class="zoomable"><figcaption>X-Y 横剖面：独立盲插 USB-C 漏斗（8.0×14.0 宽井 + 0.65 mm 封闭防偏底壁）、四角 Φ3.38 铜柱盲孔与 Ø4.90 螺孔通道</figcaption></figure>
      </div>

      <div class="variant-box" data-vgroup="bat" data-vval="wire">
        <span class="variant-tag">电池接线方案 B：裸线直焊 PAD_B+ / PAD_B-</span>
        <strong>务必预留 ≥ 80 mm 软硅胶线</strong>，先穿好防穿刺隔板右上 <code>7.6×5.0 mm</code> 过线槽再把红线焊至背面 <code>PAD_BPLUS</code>、黑线焊至 <code>PAD_BMINUS</code>（均经 <code>SW_PWR</code> 总开关控制），贴 Kapton 胶带绝缘后再把电池贴入后壳！
      </div>
      <div class="variant-box" data-vgroup="bat" data-vval="cn1">
        <span class="variant-tag" style="background:#0f3a2e;color:#34d399;">优先推荐：1.25mm CN1 插头直插</span>
        电池线改压 <code>A1254H-2P</code> 超薄端子并核对红正黑负与 PCB 丝印完全一致，贴好电池、卡上隔板后经右上 <code>7.6×5.0 mm</code> 过线槽插入 <code>CN1</code>，日后维护拆壳最顺手！
      </div>

      <ul class="checklist" data-stage="s5">
        <li class="check-item"><input type="checkbox" data-id="s5_standoff_mag"><span class="check-text"><strong>粘装四角 4 颗铜柱与 12 颗 Φ4×2 同距磁铁</strong>：用微量 401 胶将 <strong>4 颗 <code>M2×12×Φ3.0 mm</code> 圆铜柱</strong>压入前壳顶部 2 处 + 底脚 2 处 <code>Φ3.38 mm</code> 宽松水滴盲孔（与合缝面 <code>Y=17.38</code> 齐平、勿堵螺纹）；再按统一 <code>53×20 mm</code> 磁阵粘装前壳底面 2 颗 + 后壳底面 2 颗（<code>Φ4.38</code> 槽、内缩 <code>0.15 mm</code>、全 N 朝下）与后壳背柱 4 颗（<code>0.85 mm</code> 加厚背皮、全 N 朝外），隔壳标红点压入 <code>mac_mag_wedge</code> 4 颗（<code>2.05 mm</code> 平齐槽、全 S 朝机身）</span></li>
        <li class="check-item"><input type="checkbox" data-id="s5_front_all"><span class="check-text"><strong>零死锁装入前壳面板件、PCBA+彩屏与三件后装侧控</strong>：粘左下彩虹铭牌 → 内侧落入护屏片（光滑面朝外，留 <code>1.26 mm</code> 气隙）→ 面朝下放单侧防呆微键 <code>K2/K3</code>(×2) 与 <code>K4</code>（<strong>平直面朝上、45° 台阶凸边朝下！</strong>）→ 确认 <code>SW_PWR</code> 在 <strong>OFF</strong>、插稳 Choc 矮轴 → 对准底部 2 颗 <code>Ø1.80 mm</code> 导柱<strong>垂直 <code>-Y</code> 直落</strong>完整 PCBA+彩屏 → <strong>从左侧外壁推入 <code>mac_usbc_funnel</code>（<code>±Z</code> 防脱翼朝后壳）→ 直落套上 <code>mac_power_slider</code> → 直落放入 <code>mac_reset_pin</code>（顶部防呆键朝上！）</strong>→ 正面扣上 <code>5.2 mm</code> 防透缝软驱键帽（弹出缺口朝右）验收手感</span></li>
        <li class="check-item"><input type="checkbox" data-id="s5_bat"><span class="check-text"><strong>在后壳装防穿刺电池仓</strong>：优先用 <code>CN1</code> 插头（若裸线直焊 <code>PAD_B+/B-</code> 先留 <code>≥ 80 mm</code> 线穿隔板焊好）→ 双面胶立贴 <code>704050</code> 电池于后壳居中位 → <strong>平印光滑面朝电池、顶部 <code>11×2.6 mm</code> 拉手缺口朝上</strong>，直落轻按卡入 4 处 <code>0.20 mm/侧</code> 温柔卡扣（距剪脚排针尾留 <code>≥ 2.11 mm</code>）→ 接好电池（不透明版顺手将 <code>mac_light_ring</code> 缺口朝左落入 <code>mac_back_opaque</code> 单侧导光槽）</span></li>
        <li class="check-item"><input type="checkbox" data-id="s5_close"><span class="check-text"><strong>合壳、用 4 mm 精密批头锁四角 4 颗 M2×6 全金属螺丝并验收三姿态</strong>：理顺导线沿企口（不透明版 3 内定位舌）合壳，同步锁牢 USB-C 漏斗防脱翼、双侧控键与载板压坡 → 从背部 4 处统一 <code>Ø4.90 mm</code> 通道（直接兼容 4 mm 精密六角批头）锁入 <strong><code>4 颗 M2×6 mm</code> 90° KM 螺丝</strong>（四角咬入实心铜柱 ~8.2 牙）→ 拨 <code>SW_PWR</code> 至 <strong>ON</strong> 脱线开机 → 吸合拱桥实测 <strong>0° / 30° / 23.7°</strong> 三姿态稳固无晃动</span></li>
      </ul>

      <figure>
        <img src="{imgs['poses']}" alt="0度、30度、23.7度三种磁吸姿态" class="zoomable">
        <figcaption>一底座双倾角：无需拆翻底座，直接后仰即可在 30° 桌面小终端与 23.7° Stream-Deck 微宏键盘间切换</figcaption>
      </figure>
    </section>

    <!-- STAGE 6 -->
    <section class="stage" id="s6">
      <div class="stage-head"><span class="stage-num">STAGE 06</span><h2>macOS Vibe Bridge 搭建、中文字库烧录与 AI 联调</h2></div>
      <p>插上 USB-C 数据线连接 Mac，按顺序执行以下 4 组命令即可打通 <strong>W25Q128 16 px 中文字库</strong>、<strong>Claude Code Hooks</strong>、<strong>Antigravity / Codex 自动监听</strong> 与 <strong>拔线 BLE GATT 自动切换</strong>。</p>

      <div class="code-card">
        <div class="code-bar"><span>Step 1 · 安装依赖并探测第二路 Vibe 串口与 W25Q128 Flash</span><button class="copy-btn" type="button">复制命令</button></div>
        <pre>cd host/vibe_bridge
uv sync --extra dev
uv run vibe-bridge probe</pre>
      </div>

      <div class="code-card">
        <div class="code-bar"><span>Step 2 · 一键打包并经 USB 串口烧录 16px GB2312 中文字库（约 20–30 秒）</span><button class="copy-btn" type="button">复制命令</button></div>
        <pre>uv run vibe-bridge flash-font --preset gb2312
# 烧完复查字形数（应显示 ~7650 glyphs）：
uv run vibe-bridge probe</pre>
      </div>

      <div class="code-card">
        <div class="code-bar"><span>Step 3 · 接入 Claude Code Hooks 并前台试跑双通道守护进程</span><button class="copy-btn" type="button">复制命令</button></div>
        <pre># 先预览，再加 --apply 合并到 ~/.claude/settings.json
uv run vibe-bridge install-claude-hooks
uv run vibe-bridge install-claude-hooks --apply

# 启动守护进程（USB 优先，拔线自动切加密 BLE GATT；同步监听 Antigravity & Codex）
uv run vibe-bridge run</pre>
      </div>

      <div class="code-card">
        <div class="code-bar"><span>Step 4 · 新开终端手动推送中文状态验收屏幕与灯效</span><button class="copy-btn" type="button">复制命令</button></div>
        <pre>cd host/vibe_bridge
uv run vibe-ctl report think --agent CLAUDE --title "正在重构固件" --detail "编译 ZMK 4.1" --progress 60
uv run vibe-ctl report wait  --agent AGY    --title "等待审批执行" --detail "pytest tests/"
uv run vibe-ctl report err   --agent CODEX  --title "构建失败"     --detail "exit code 1"
uv run vibe-ctl report done  --agent CLAUDE --title "全部通过"     --detail "12/12 tests"
uv run vibe-ctl report idle</pre>
      </div>

      <div class="code-card">
        <div class="code-bar"><span>Step 5 · 注册 macOS LaunchAgent 开机自启</span><button class="copy-btn" type="button">复制命令</button></div>
        <pre>uv run vibe-bridge install-launchd --apply
launchctl load -w ~/Library/LaunchAgents/com.zomosky.sofle-vibe-bridge.plist</pre>
      </div>

      <ul class="checklist" data-stage="s6">
        <li class="check-item"><input type="checkbox" data-id="s6_probe"><span class="check-text"><code>vibe-bridge probe</code> 正常握手 <code>PONG</code> 并识别 16 MB <code>W25Q128</code></span></li>
        <li class="check-item"><input type="checkbox" data-id="s6_font"><span class="check-text"><code>flash-font --preset gb2312</code> CRC32 全校验通过，手动推送中文标题清晰无乱码</span></li>
        <li class="check-item"><input type="checkbox" data-id="s6_ble"><span class="check-text">拔掉 USB 切纯电池蓝牙后，<code>vibe-bridge</code> 自动切至 BLE GATT 推送成功，且灯环按策略收敛为 <code>LED6 12%</code> 单灯指示</span></li>
        <li class="check-item"><input type="checkbox" data-id="s6_launchd"><span class="check-text">已配置 Claude Code Hooks 与 LaunchAgent 开机自启</span></li>
      </ul>
    </section>

    <!-- STAGE 7 -->
    <section class="stage" id="s7">
      <div class="stage-head"><span class="stage-num">STAGE 07</span><h2>日常快捷键速查与故障排查 FAQ</h2></div>

      <h3>机身 4 键 8 动作 & 供电策略速查</h3>
      <table>
        <thead><tr><th>按键 / 模式</th><th>短按 / 活跃态</th><th>长按 / 省电态</th></tr></thead>
        <tbody>
          <tr><td><code>K1</code> 软驱 Choc 矮轴</td><td><code>Enter</code> + <code>ACCEPT</code>（一键批准）</td><td><code>Cmd+Enter</code> + <code>ACCEPT_ALL</code>（全部采纳）</td></tr>
          <tr><td><code>K2</code> 左上微动</td><td><code>ESC</code> + <code>ABORT</code>（温柔打断）</td><td><code>Ctrl+C</code> + <code>KILL</code>（硬中止）</td></tr>
          <tr><td><code>K3</code> 中上微动</td><td>语音听写开关（青色声纳）</td><td><code>Shift+Tab</code> + <code>MODE_CYCLE</code>（切 Plan/Auto）</td></tr>
          <tr><td><code>K4</code> 左下宽胶囊键</td><td>切换屏幕页面（<code>DASH / PET / SOFLE / VIBE</code>）</td><td>有 AI 审批时聚焦窗口；其余情况全局切下一套（22 套高清主题）并跳转 <code>PET</code> 舞台</td></tr>
          <tr><td><strong>机身 4 组双键组合</strong></td><td><code>K2+K3</code> 切 9 灯彩虹环效 · <code>K3+K4</code> 切 USB/BLE</td><td><code>K2+K4</code> 上一套高清主题 · <code>K1+K4</code> 切换 <code>RAND / SEQ / LOCK</code> 自动轮播模式</td></tr>
          <tr><td><strong>USB 插线模式</strong></td><td>~18 FPS 高刷 + 360° 彩虹环（40% 限幅）</td><td>10 min 转 4 FPS 防烧屏屏保；永不深休眠；<strong>300 mA 快充（短接 ▲ BOOST，~6.5–7.5 h 充满 704050）</strong></td></tr>
          <tr><td><strong>纯电池模式（默认 ECO）</strong></td><td>按键瞬闪 280 ms / 通知瞬闪 1.6 s / 单颗 <code>LED6</code> 12% 状态</td><td>空闲 <code>AO3401A</code> 断电 <strong>0.000 mA</strong>；10 min 浅休眠 → 60 min 深休眠（约 24–30 天续航）</td></tr>
        </tbody>
      </table>

      <h3>常见故障排查 FAQ（支持关键词筛选）</h3>
      <input class="faq-search" id="faqSearch" type="search" placeholder="输入关键词快速排查，如：倒置、配对、不亮灯、串口、Flash、电池、雾面...">
      <div id="faqList">
        <details class="faq"><summary>0. 刷入 Dongle 固件后 U 盘不自动退出、红蓝灯闪且黑屏无反应？</summary><p>SuperMini / 兼容版 ProMicro 出厂常预装老版 <strong><code>UF2 Bootloader 0.6.0</code></strong>（用户区上限仅 <code>540 KB</code>，装不下约 <code>654 KB</code> 的 FW 2.5.0 固件）。双击 <code>RSW1</code> 进入 <code>NICENANO</code>，先拖入 Adafruit 官方 <code>update-nice_nano_bootloader-0.11.0_nosd.uf2</code> 升级至 <code>0.11.0</code>（确认 <code>INFO_UF2.TXT</code> 已更新），再重刷 <code>settings_reset</code> 与 <code>dongle_studio.uf2</code> 即可秒亮。</p></details>
        <details class="faq"><summary>1. 插 USB 屏幕全白或黑屏无背光？</summary><p>立刻断电核对 <code>GMT020-02-8P</code> 8 脚丝印是否自上而下为 <code>GND-VCC-SCL-SDA-RES-DC-CS-BLK</code>；检查主控正面 24 根排针是否已剪至 ≤0.7 mm 并贴好 Kapton 胶带；补焊 <code>J_LCD</code> 与 <code>R_BL1 (100Ω) / R_BL2 (100kΩ)</code>。</p></details>
        <details class="faq"><summary>2. 屏幕画面正常但上下倒置 180°？</summary><p>个别批次 2.0" ST7789V 面板扫描方向相反。打开 <code>firmware/config/boards/shields/sofle_dongle/sofle_dongle.overlay</code>，将 <code>mdac = &lt;0xA0&gt;</code> 改为 <code>&lt;0x60&gt;</code>，执行 <code>cd firmware &amp;&amp; ./build_local.sh dongle_only</code> 重刷即可。</p></details>
        <details class="faq"><summary>3. 9 颗 SK6812MINI-E 全不亮，或只亮到第 N 颗就断链？</summary><p>先确认插着 USB（拔线默认关闭彩虹环，仅瞬闪或单灯 <code>LED6</code>）。若插线仍全暗，检查 <code>Q_RGB (AO3401A)</code>、<code>R_RGB_PU (100k)</code> 与 <code>R_RGB_DIN (330Ω)</code>；若前 N 颗亮、第 N+1 颗不亮，重点补焊或更换第 N 颗 <code>DOUT</code> 与第 N+1 颗 <code>DIN</code>（烙铁严格 ≤300 °C）。</p></details>
        <details class="faq"><summary>4. 1 拖 2 无线配对不上，只连上左手或右手？</summary><p>旧的 BLE 绑定或“左手主控”角色残留在 NVS 分区。将 Dongle、左手、右手<strong>三端全部重刷一遍 <code>sofle_v21_settings_reset.uf2</code></strong>，再分别刷回 <code>dongle_studio</code> / <code>left_periph</code> / <code>right_periph</code>，先给 Dongle 上电再同时打开左右手开关。</p></details>
        <details class="faq"><summary>5. <code>vibe-bridge probe</code> 找不到 Vibe 串口？</summary><p>确认使用的是支持数据传输的 USB-C 线（非纯充电线）；在终端执行 <code>ls /dev/cu.usbmodem*</code> 应看到两路串口（ZMK Studio + Vibe）；若后台已跑着旧的 <code>vibe-bridge</code> 守护进程占用串口，先停止它再运行 <code>probe</code> 或 <code>flash-font</code>。</p></details>
        <details class="faq"><summary>6. <code>flash-font</code> 报错或识别不到 W25Q128 16MB Flash？</summary><p>断电测 <code>U2.1 (/CS) ↔ VCC</code> 应为约 <code>10 kΩ</code>；检查 <code>U2 (W25Q128JVSIQ)</code> Pin 1 圆点方向是否装反，加助焊膏拖焊 8 脚消除虚焊或连锡后重试。</p></details>
        <details class="faq"><summary>7. 拔掉 USB 立刻关机，纯电池开不了机？</summary><p>① 确认右侧 <code>SW_PWR</code> 已拨至上方 <code>ON</code>；② 核对是否已短接 <code>JP_BAT_RAW</code>（标准板）或飞线 <code>PAD_MCU_BPLUS → B+</code>（非标板）；③ 新买电池可能处于保护板休眠锁死状态，插 USB 充 10 秒激活后再拔线。</p></details>
        <details class="faq"><summary>8. 打印的 0.6 mm 透明 PETG 护屏片发白偏雾？</summary><p>透明 PETG 必须使用<strong>光滑 PEI 板</strong>、<strong>关闭冷却风扇</strong>、层高 <code>0.10–0.12 mm</code>、100% 同向直线慢打；若追求水晶透亮质感，随时可无损替换为 <code>44 × 34 × 1.5 mm</code>（四角 <code>R2</code>）激光切割亚克力。</p></details>
        <details class="faq"><summary>9. 13 孔捷兴泰 ProMicro 的 B+ / B- 是干什么的？要不要焊排针？</summary><p><code>B+ / B-</code> 是 3.7V 锂电池专用充放电正负极（板上 <code>B+</code> 与 <code>RAW</code> 相通均为 <code>BATTERY+</code>，<code>B-</code> 为 <code>GND</code>）。采用本载板 <code>SW_PWR</code> 电源总开关方案时，锂电池经 <code>CN1/PAD_BPLUS → SW_PWR → JP_BAT_RAW → RAW (Pin 24)</code> 进入主控，所以 <strong>第 1 对孔 <code>B-/B+</code> 不要插排针，直接留空悬空即可</strong>，只切 <code>2×12P</code> 排针焊在第 2～13 孔（<code>006 ↔ Pin 1</code>、<code>RAW ↔ Pin 24</code>）；仅当遇到非标板 <code>RAW ≠ B+</code> 时才从 <code>PAD_MCU_BPLUS</code> 飞线到这个 <code>B+</code> 孔。</p></details>
        <details class="faq"><summary>10. 如何开启 300 mA 快充（短接 ▲ BOOST）？忘记提前焊怎么办？</summary><p><strong>务必在把 <code>U1</code> 焊上载板排针之前</strong>翻转主控背面，用锡桥短接 <code>RST / VCC</code> 旁的 <code>▲ BOOST</code> 双焊盘（适配 <code>704050</code> 1800 mAh + 原装 ALPS <code>C109335</code> 300 mA 开关，充满仅约 6.5–7.5 小时）。一旦 <code>U1</code> 焊死在载板上，主控背面面向载板且间距很小，烙铁无法伸入，只能维持默认 <code>100 mA</code> 充电或拆下排针补焊。</p></details>
      </div>
    </section>
  </main>
</div>

<div class="lightbox" id="lightbox"><img id="lightboxImg" alt="放大预览"></div>

<script>
(() => {{
  const KEY_CHK = 'sofle_dongle_install_checks_v1';
  const KEY_OPT = 'sofle_dongle_install_opts_v1';
  const defaultOpts = {{ shell: 'trans', lens: 'petg', bat: 'cn1', raw: 'std', chg: '300ma' }};

  const loadJSON = (k, fallback) => {{
    try {{ return Object.assign({{}}, fallback, JSON.parse(localStorage.getItem(k) || '{{}}')); }}
    catch {{ return Object.assign({{}}, fallback); }}
  }};
  const saveJSON = (k, v) => {{
    try {{ localStorage.setItem(k, JSON.stringify(v)); }} catch {{}}
  }};

  // 1. Checklist persistence + per-stage & total progress
  const checks = loadJSON(KEY_CHK, {{}});
  const allBoxes = Array.from(document.querySelectorAll('.check-item input[type="checkbox"]'));

  function refreshProgress() {{
    let doneAll = 0;
    allBoxes.forEach(cb => {{
      const li = cb.closest('.check-item');
      li.classList.toggle('checked', cb.checked);
      if (cb.checked) doneAll++;
    }});
    const pct = allBoxes.length ? Math.round((doneAll / allBoxes.length) * 100) : 0;
    document.getElementById('totalPct').textContent = pct + '%';
    document.getElementById('totalBar').style.width = pct + '%';

    ['s1', 's2', 's3', 's4', 's5', 's6'].forEach(sid => {{
      const sBoxes = Array.from(document.querySelectorAll(`.checklist[data-stage="${{sid}}"] input[type="checkbox"]`));
      const sDone = sBoxes.filter(b => b.checked).length;
      const badge = document.querySelector(`[data-stage-badge="${{sid}}"]`);
      if (badge) {{
        badge.textContent = `${{sDone}}/${{sBoxes.length}}`;
        badge.classList.toggle('done', sBoxes.length > 0 && sDone === sBoxes.length);
      }}
    }});
  }}

  allBoxes.forEach(cb => {{
    const id = cb.dataset.id;
    if (checks[id]) cb.checked = true;
    cb.addEventListener('change', () => {{
      checks[id] = cb.checked;
      saveJSON(KEY_CHK, checks);
      refreshProgress();
    }});
    cb.closest('.check-item').addEventListener('click', (e) => {{
      if (e.target.tagName !== 'INPUT' && e.target.tagName !== 'A') {{
        cb.checked = !cb.checked;
        cb.dispatchEvent(new Event('change'));
      }}
    }});
  }});

  document.getElementById('resetBtn').addEventListener('click', () => {{
    if (!confirm('确认清空所有已勾选的搭建进度？')) return;
    allBoxes.forEach(cb => {{ cb.checked = false; delete checks[cb.dataset.id]; }});
    saveJSON(KEY_CHK, {{}});
    refreshProgress();
  }});
  refreshProgress();

  // 2. Interactive hardware variant toggles
  const opts = loadJSON(KEY_OPT, defaultOpts);
  function applyVariants() {{
    document.querySelectorAll('.seg').forEach(seg => {{
      const key = seg.dataset.opt;
      seg.querySelectorAll('button').forEach(btn => {{
        btn.classList.toggle('active', btn.dataset.val === opts[key]);
      }});
    }});
    document.querySelectorAll('.variant-box').forEach(box => {{
      const match = opts[box.dataset.vgroup] === box.dataset.vval;
      box.classList.toggle('selected', match);
      box.classList.toggle('dimmed', !match);
    }});
  }}
  document.querySelectorAll('.seg button').forEach(btn => {{
    btn.addEventListener('click', () => {{
      const key = btn.closest('.seg').dataset.opt;
      opts[key] = btn.dataset.val;
      saveJSON(KEY_OPT, opts);
      applyVariants();
    }});
  }});
  applyVariants();

  // 3. One-click copy buttons
  document.querySelectorAll('.copy-btn').forEach(btn => {{
    btn.addEventListener('click', async () => {{
      const code = btn.closest('.code-card').querySelector('pre').innerText;
      try {{
        await navigator.clipboard.writeText(code);
      }} catch {{
        const ta = document.createElement('textarea');
        ta.value = code;
        document.body.appendChild(ta);
        ta.select();
        document.execCommand('copy');
        ta.remove();
      }}
      btn.textContent = '已复制 ✓';
      btn.classList.add('copied');
      setTimeout(() => {{
        btn.textContent = '复制命令';
        btn.classList.remove('copied');
      }}, 1600);
    }});
  }});

  // 4. FAQ instant search
  document.getElementById('faqSearch').addEventListener('input', (e) => {{
    const q = e.target.value.trim().toLowerCase();
    document.querySelectorAll('#faqList details.faq').forEach(item => {{
      const txt = item.innerText.toLowerCase();
      const show = !q || txt.includes(q);
      item.style.display = show ? '' : 'none';
      if (q && show) item.open = true;
    }});
  }});

  // 5. Image Lightbox
  const lb = document.getElementById('lightbox');
  const lbImg = document.getElementById('lightboxImg');
  document.querySelectorAll('img.zoomable').forEach(img => {{
    img.addEventListener('click', () => {{
      lbImg.src = img.src;
      lb.classList.add('open');
    }});
  }});
  lb.addEventListener('click', () => lb.classList.remove('open'));
  document.addEventListener('keydown', (e) => {{
    if (e.key === 'Escape') lb.classList.remove('open');
  }});
}})();
</script>
</body>
</html>
"""


def main() -> None:
    OUT_HTML.parent.mkdir(parents=True, exist_ok=True)
    html = build_html()
    OUT_HTML.write_text(html, encoding="utf-8")
    size_kb = OUT_HTML.stat().st_size / 1024
    print(f"GENERATED: {OUT_HTML} ({size_kb:.1f} KB)")


if __name__ == "__main__":
    main()
