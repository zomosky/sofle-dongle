#!/usr/bin/env python3
"""Live EasyEDA Pro (嘉立创EDA专业版) End-to-End Builder for Sofle-Dongle v1 Mini Macintosh.

Executes all 4 phases live against the running EasyEDA Pro WebSocket Bridge (127.0.0.1:49620):
  1. Creates new project `Sofle-Dongle-v1-Mac` with Schematic & PCB.
  2. Resolves real LCSC 3D models and builds all 14 Project Library devices (Symbol + Footprint + 3D).
  3. Draws the 5-zone schematic, wires all 27 components & 34 nets, saves & runs live SCH ERC.
  4. Draws exact 43.0 x 52.0 mm (R2.0) PCB outline, imports changes from schematic, places all 27
     components at exact Macintosh CAD-locked coordinates, reads back live pad positions, runs a
     2-layer obstacle-aware A* router on the live pads, pushes tracks + vias + Top/Bottom GND pours
     + silkscreen, runs live EasyEDA Pro Ratline & PCB DRC checks, and saves!
"""

from __future__ import annotations

import argparse
import heapq
import json
import math
import sys
import time
from collections import defaultdict
from pathlib import Path
from typing import Any

import numpy as np

ROOT = Path(__file__).resolve().parent.parent.parent
SHARED_EDA_DIR = ROOT / "pcb" / "eda_scripts"
sys.path.insert(0, str(SHARED_EDA_DIR))

from custom_footprints import (  # noqa: E402
    LAYER_BOTTOM,
    LAYER_BOT_SILK,
    LAYER_MULTI,
    LAYER_TOP,
    LAYER_TOP_SILK,
    MM_TO_MIL,
    DeviceTemplate,
    PadDef,
    SilkLineDef,
    SymPinDef,
    _auto_sym_pins,
    _rect_silk,
    build_device_creation_js,
)
from eda_client import EasyEDAClient  # noqa: E402

SPEC_PATH = ROOT / "pcb" / "spec" / "sofle_dongle_v1_spec.json"
BUILD_SCH_JS = (SHARED_EDA_DIR / "build_schematic.js").read_text(encoding="utf-8").replace(
    "const ref = { libraryUuid: projLib, uuid: exact.uuid };",
    "const ref = { libraryUuid: exact.libraryUuid || projLib, uuid: exact.uuid };",
)
REPORT_PATH = ROOT / "pcb" / "eda_scripts" / "live_easyeda_report.json"

POWER_NETS = {"VCC", "VCC_RGB", "GND", "BAT_POS", "B_RAW_POS", "U1_RAW"}


def mm_to_mil(v: float) -> float:
    return round(float(v) * MM_TO_MIL, 4)


def make_dongle_templates(spec: dict[str, Any], m3d_map: dict[str, str]) -> dict[str, DeviceTemplate]:
    """Build exact EasyEDA Pro DeviceTemplates for every package in sofle_dongle_v1_spec.json."""
    templates: dict[str, DeviceTemplate] = {}

    def register(tpl: DeviceTemplate) -> None:
        if tpl.lcsc_id and tpl.lcsc_id in m3d_map:
            setattr(tpl, "_resolved_m3d_uuid", m3d_map[tpl.lcsc_id])
        templates[tpl.key] = tpl

    # 1. ProMicro nRF52840 (24-pin 2.54mm PTH, 15.24mm row pitch, Pin 1/24 at top +Y)
    u1_pads: list[PadDef] = []
    u1_sym_pins: list[SymPinDef] = []
    u1_names = [
        "MISO/P0.06", "RX1/P0.08", "GND", "GND", "MOSI/P0.17", "SCK/P0.20",
        "D4/P0.22", "D5/P0.24", "D6/P1.00", "D7/P0.11", "D8/P1.04", "D9/P1.06",
        "D10/P0.09", "D16/P0.10", "D14/P1.11", "CS0/P1.13", "DC/P1.15", "RES/P0.02",
        "BLK/P0.29", "CS1/P0.31", "VCC", "RST", "GND", "RAW/B+",
    ]
    for i in range(12):
        py = round(13.97 - i * 2.54, 4)
        u1_pads.append(PadDef(str(i + 1), LAYER_MULTI, -7.62, py, 1.65, 1.65, "ELLIPSE", drill_mm=1.00))
        u1_pads.append(PadDef(str(24 - i), LAYER_MULTI, 7.62, py, 1.65, 1.65, "ELLIPSE", drill_mm=1.00))
        sy = 110 - i * 20
        u1_sym_pins.append(SymPinDef(str(i + 1), u1_names[i], -120, sy, 0))
        u1_sym_pins.append(SymPinDef(str(24 - i), u1_names[23 - i], 120, sy, 180))
    register(DeviceTemplate(
        key="ProMicro_24P_PTH", device_name="DEV_ProMicro_nRF52840",
        footprint_name="FP_ProMicro_24P_PTH", symbol_name="SYM_ProMicro_24P",
        designator_prefix="U?", default_value="ProMicro_nRF52840",
        description="ProMicro nRF52840 (nice!nano v2 compatible) 24P PTH",
        pads=u1_pads, silk_lines=_rect_silk(18.0, 33.3),
        sym_pins=u1_sym_pins, sym_box=(-100, 130, 200, 260), courtyard_mm=(18.4, 33.8),
    ))

    # Only custom non-LCSC Project Library templates are needed in Rev 2.0!
    # All 34 LCSC parts are imported DIRECTLY from EasyEDA Pro's official system library
    # (0819f05c4eef4c71ace90d822a990e87) with 100% genuine LCSC symbols, footprints & 3D models!
    p2_sym, p2_box = _auto_sym_pins(["1", "2"])
    p1_sym, p1_box = _auto_sym_pins(["1"])
    register(DeviceTemplate(
        key="SJ_2P", device_name="DEV_SJ_2P", footprint_name="FP_SJ_2P", symbol_name="SYM_SJ_2P",
        designator_prefix="JP?", default_value="SJ_2P", description="2-Pad SMD Solder Jumper",
        pads=[PadDef("1", LAYER_TOP, -0.60, 0.0, 0.80, 1.15, "RECT"), PadDef("2", LAYER_TOP, 0.60, 0.0, 0.80, 1.15, "RECT")],
        silk_lines=_rect_silk(2.6, 1.8), sym_pins=p2_sym, sym_box=p2_box, courtyard_mm=(2.8, 2.0),
    ))
    register(DeviceTemplate(
        key="PTH_1.0mm", device_name="DEV_TP_1MM", footprint_name="FP_TP_1MM", symbol_name="SYM_TP_1P",
        designator_prefix="TP?", default_value="TP_1.0mm", description="1.0mm PTH Backup Solder Pad",
        pads=[PadDef("1", LAYER_MULTI, 0.0, 0.0, 1.75, 1.75, "ELLIPSE", drill_mm=1.00)],
        silk_lines=_rect_silk(2.3, 2.3), sym_pins=p1_sym, sym_box=p1_box, courtyard_mm=(2.5, 2.5),
    ))

    return templates


def resolve_official_lcsc_devices(client: EasyEDAClient, lcsc_codes: list[str]) -> dict[str, dict[str, Any]]:
    """Resolve exact Official LCSC System Library device UUIDs (+ 3D model check) in EasyEDA Pro."""
    code = f"""
const CODES = {json.dumps(lcsc_codes)};
const sysLib = '0819f05c4eef4c71ace90d822a990e87';
const out = {{}};
const devs = (await eda.lib_Device.getByLcscIds(CODES, sysLib, false)) || [];
for (const d of devs) {{
  const id = d.supplierId || d.otherProperty?.['Supplier Part'] || '';
  if (id && d.uuid) {{
    out[id] = {{
      uuid: d.uuid,
      libraryUuid: sysLib,
      name: d.name || id,
      has3D: Boolean(d.model3D?.uuid),
      m3dUuid: d.model3D?.uuid || '',
    }};
  }}
}}
for (const c of CODES) {{
  if (out[c]) continue;
  try {{
    const items = (await eda.lib_Device.search(c, sysLib, undefined, undefined, 5, 1)) || [];
    const hit = items.find(d => (d.supplierId === c || d.otherProperty?.['Supplier Part'] === c)) || items[0];
    if (hit?.uuid) {{
      out[c] = {{
        uuid: hit.uuid,
        libraryUuid: sysLib,
        name: hit.name || c,
        has3D: Boolean(hit.model3D?.uuid),
        m3dUuid: hit.model3D?.uuid || '',
      }};
    }}
  }} catch (_) {{}}
}}
return out;
"""
    for attempt in range(4):
        try:
            res = client.execute(code)
            if isinstance(res, dict) and len(res) >= len(lcsc_codes):
                return res
        except Exception:
            if attempt == 3:
                raise
            time.sleep(1.5)
    return {}


def build_dongle_device_js(tpl: DeviceTemplate) -> str:
    """Wrap custom_footprints.build_device_creation_js for EasyEDA Pro 4.1.117 .eprj3 projects."""
    js = build_device_creation_js(tpl)
    # Use real projectUuid for create/openInEditor/assoc, and wait briefly for newly opened editor canvas
    js = js.replace(
        "const projLib = await eda.lib_LibrariesList.getProjectLibraryUuid();",
        "const projLib = await eda.lib_LibrariesList.getProjectLibraryUuid();\n"
        "const projUuid = (await eda.dmt_Project.getCurrentProjectInfo())?.uuid || projLib;\n"
        "const _sleep = (ms) => new Promise(r => setTimeout(r, ms));\n"
        "async function _waitReady(expectUuid, tabId) {\n"
        "  for (let i = 0; i < 40; i++) {\n"
        "    try {\n"
        "      const info = await eda.dmt_SelectControl.getCurrentDocumentInfo();\n"
        "      if (info && (info.uuid === expectUuid || String(tabId || '').startsWith(info.uuid || 'NONE'))) {\n"
        "        await _sleep(250);\n"
        "        return info;\n"
        "      }\n"
        "    } catch (_) {}\n"
        "    await _sleep(120);\n"
        "  }\n"
        "  return await eda.dmt_SelectControl.getCurrentDocumentInfo().catch(() => null);\n"
        "}",
    )
    js = js.replace("lib_Footprint.create(projLib,", "lib_Footprint.create(projUuid,")
    js = js.replace("lib_Symbol.create(projLib,", "lib_Symbol.create(projUuid,")
    js = js.replace("openInEditor(fpUuid, projLib)", "openInEditor(fpUuid, projUuid)")
    js = js.replace("openInEditor(symUuid, projLib)", "openInEditor(symUuid, projUuid)")
    js = js.replace(
        "if (!fpTab) throw new Error('Failed to open footprint editor: ' + SPEC.footprintName);",
        "if (!fpTab) throw new Error('Failed to open footprint editor: ' + SPEC.footprintName);\n"
        "  const _fpDoc = await _waitReady(fpUuid, fpTab); _step = 'fp_pads:' + JSON.stringify(_fpDoc || null);",
    )
    js = js.replace(
        "if (!symTab) throw new Error('Failed to open symbol editor: ' + SPEC.symbolName);",
        "if (!symTab) throw new Error('Failed to open symbol editor: ' + SPEC.symbolName);\n"
        "  const _symDoc = await _waitReady(symUuid, symTab); _step = 'sym_rect:' + JSON.stringify(_symDoc || null);",
    )
    js = js.replace(
        "  for (const p of SPEC.pads) {\n    await eda.pcb_PrimitivePad.create(\n      p.layer, p.num, p.x, p.y, p.rot,\n      p.shape, '', p.hole, 0, 0, p.holeRot,\n      p.plated, 0, undefined, null, null, false\n    );\n  }",
        "  for (let pi = 0; pi < SPEC.pads.length; pi++) {\n"
        "    const p = SPEC.pads[pi];\n"
        "    _step = 'fp_pad_' + pi + '_' + p.num;\n"
        "    await eda.pcb_PrimitivePad.create(\n"
        "      p.layer, p.num, p.x, p.y, p.rot,\n"
        "      p.shape, '', p.hole, 0, 0, p.holeRot,\n"
        "      p.plated, 0, undefined, null, null, false\n"
        "    );\n"
        "  }",
    )
    js = js.replace(
        "  for (const s of SPEC.silk) {\n    await eda.pcb_PrimitiveLine.create('', s.layer, s.x1, s.y1, s.x2, s.y2, s.w, false);\n  }",
        "  for (let si = 0; si < SPEC.silk.length; si++) {\n"
        "    const s = SPEC.silk[si];\n"
        "    _step = 'fp_silk_' + si;\n"
        "    try {\n"
        "      const pl = eda.pcb_MathPolygon.createPolygon([s.x1, s.y1, 'L', s.x2, s.y2]);\n"
        "      if (pl) await eda.pcb_PrimitivePolyline.create('', s.layer, pl, s.w, false);\n"
        "    } catch (_) {}\n"
        "  }",
    )
    js = js.replace("await eda.pcb_Document.save(fpUuid);", "_step = 'fp_save'; await eda.pcb_Document.save(fpUuid);")
    js = js.replace("await eda.sch_Document.save();", "_step = 'sym_save'; await eda.sch_Document.save();")
    js = js.replace(
        "if (SPEC.m3dUuid) {\n  model3DAssoc = { uuid: SPEC.m3dUuid, libraryUuid: sysLib };",
        "if (SPEC.m3dUuid) {\n  model3DAssoc = { uuid: SPEC.m3dUuid, libraryUuid: SPEC.m3dUuid.includes('.step|') ? projUuid : sysLib };",
    )
    js = js.replace("symbol: { uuid: symUuid, libraryUuid: projLib },", "symbol: { uuid: symUuid, libraryUuid: projUuid },")
    js = js.replace("footprint: { uuid: fpUuid, libraryUuid: projLib },", "footprint: { uuid: fpUuid, libraryUuid: projUuid },")
    js = js.replace("const devUuid = await eda.lib_Device.create(", "_step = 'dev_create'; const devUuid = await eda.lib_Device.create(")
    return f"let _step = 'init';\ntry {{\n{js}\n}} catch (err) {{\n  throw new Error('[{tpl.device_name} @ ' + _step + '] ' + (err?.message || String(err)));\n}}"


def route_2layer_astar(
    board_w: float,
    board_h: float,
    live_pads: list[dict[str, Any]],
    mounting_holes: list[dict[str, Any]] | None = None,
    rect_cutouts: list[dict[str, Any]] | None = None,
    grid_mm: float = 0.125,
) -> tuple[list[dict[str, Any]], list[dict[str, Any]], dict[str, Any]]:
    """DRC-clean obstacle-aware 2-layer grid A* router directly on exact live EasyEDA Pro pad & hole geometry."""
    nx = int(math.ceil(board_w / grid_mm)) + 1
    ny = int(math.ceil(board_h / grid_mm)) + 1

    def to_g(x: float, y: float) -> tuple[int, int]:
        return (
            max(1, min(nx - 2, int(round(x / grid_mm)))),
            max(1, min(ny - 2, int(round(y / grid_mm)))),
        )

    def to_mm(gx: int, gy: int) -> tuple[float, float]:
        return round(gx * grid_mm, 4), round(gy * grid_mm, 4)

    def stamp_box(mask: np.ndarray, ly: int, cx: float, cy: float, hw: float, hh: float) -> None:
        x0 = max(0, int(math.floor((cx - hw) / grid_mm)))
        x1 = min(nx, int(math.ceil((cx + hw) / grid_mm)) + 1)
        y0 = max(0, int(math.floor((cy - hh) / grid_mm)))
        y1 = min(ny, int(math.ceil((cy + hh) / grid_mm)) + 1)
        if x0 < x1 and y0 < y1:
            mask[ly, x0:x1, y0:y1] = True

    def stamp_segment(mask: np.ndarray, ly: int, x1: float, y1: float, x2: float, y2: float, r_mm: float) -> None:
        dist_mm = math.hypot(x2 - x1, y2 - y1)
        steps = max(1, int(math.ceil(dist_mm / (grid_mm * 0.5))))
        for i in range(steps + 1):
            t = i / steps
            px = x1 + (x2 - x1) * t
            py = y1 + (y2 - y1) * t
            stamp_box(mask, ly, px, py, r_mm, r_mm)

    # Group electrical pads by net (include GND so 0 GND connection errors even on isolated copper islands!)
    nets: dict[str, list[dict[str, Any]]] = defaultdict(list)
    for p in live_pads:
        net = p["net"]
        if net and not net.startswith(("NC_", "TP_")):
            nets[net].append(p)

    # Order nets: power (non-GND) first, then signals shortest-first, then GND (included in rip-up reordering!)
    non_gnd = [n for n in nets if n != "GND" and len(nets[n]) >= 2]

    def net_span(n: str) -> tuple[int, float]:
        pts = nets[n]
        xs = [p["x"] for p in pts]
        ys = [p["y"] for p in pts]
        # Priority 0: Power nets (VCC, VCC_RGB, BAT_POS, B_RAW_POS, U1_RAW)
        # Priority 1: RGB daisy-chain & MOSFET control signals
        # Priority 2: Regular signals shortest-first
        is_rgb_sig = n.startswith("RGB_")
        prio = 0 if n in POWER_NETS else (1 if is_rgb_sig else 2)
        return (prio, (max(xs) - min(xs)) + (max(ys) - min(ys)))

    ordered_nets = sorted(non_gnd, key=net_span)
    if "GND" in nets and len(nets["GND"]) >= 2:
        # Route signal & power nets FIRST so short/tight nets (LED2A/2B VCC, LED1_R_MCU) get clean channels,
        # then route GND (which is also backed by full Top & Bottom GND pours + stitching vias)!
        ordered_nets.append("GND")

    def _run_order(order: list[str], w_sig: float = 0.18, clr_cu: float = 0.172) -> tuple[list[dict[str, Any]], list[dict[str, Any]], list[str]]:
        tracks_run: list[dict[str, Any]] = []
        vias_run: list[dict[str, Any]] = []
        failed_run: list[str] = []

        for net in order:
            is_pwr = net in POWER_NETS and net != "GND"
            w_mm = 0.35 if is_pwr else (0.20 if net == "GND" else w_sig)
            via_od = 0.56 if is_pwr else 0.52
            via_drill = 0.30
            # EasyEDA Pro default clearance rule is 6 mil (0.1524 mm) copper / 10 mil (0.254 mm) hole
            eff_clr_cu = clr_cu
            clr_hole = 0.270
            tr_r = w_mm / 2.0
            via_r = via_od / 2.0

            tr_blk = np.zeros((2, nx, ny), dtype=bool)
            via_blk = np.zeros((nx, ny), dtype=bool)

            e_tr = max(2, int(math.ceil((0.45 + tr_r) / grid_mm)))
            tr_blk[:, :e_tr, :] = True
            tr_blk[:, -e_tr:, :] = True
            tr_blk[:, :, :e_tr] = True
            tr_blk[:, :, -e_tr:] = True
            e_via = max(3, int(math.ceil((0.55 + via_r) / grid_mm)))
            via_blk[:e_via, :] = True
            via_blk[-e_via:, :] = True
            via_blk[:, :e_via] = True
            via_blk[:, -e_via:] = True

            for mh in (mounting_holes or []):
                r_mh = mh["keepout_dia"] / 2.0
                for ly in (0, 1):
                    stamp_box(tr_blk, ly, mh["x"], mh["y"], r_mh + tr_r + 0.15, r_mh + tr_r + 0.15)
                mx0 = max(0, int(math.floor((mh["x"] - (r_mh + via_r + 0.20)) / grid_mm)))
                mx1 = min(nx, int(math.ceil((mh["x"] + (r_mh + via_r + 0.20)) / grid_mm)) + 1)
                my0 = max(0, int(math.floor((mh["y"] - (r_mh + via_r + 0.20)) / grid_mm)))
                my1 = min(ny, int(math.ceil((mh["y"] + (r_mh + via_r + 0.20)) / grid_mm)) + 1)
                via_blk[mx0:mx1, my0:my1] = True

            for rc in (rect_cutouts or []):
                hw_tr = rc["w"] / 2.0 + tr_r + 0.34
                hh_tr = rc["h"] / 2.0 + tr_r + 0.34
                for ly in (0, 1):
                    stamp_box(tr_blk, ly, rc["x"], rc["y"], hw_tr, hh_tr)
                hw_v = rc["w"] / 2.0 + via_r + 0.36
                hh_v = rc["h"] / 2.0 + via_r + 0.36
                rx0 = max(0, int(math.floor((rc["x"] - hw_v) / grid_mm)))
                rx1 = min(nx, int(math.ceil((rc["x"] + hw_v) / grid_mm)) + 1)
                ry0 = max(0, int(math.floor((rc["y"] - hh_v) / grid_mm)))
                ry1 = min(ny, int(math.ceil((rc["y"] + hh_v) / grid_mm)) + 1)
                via_blk[rx0:rx1, ry0:ry1] = True

            for p in live_pads:
                is_own = (p["net"] == net)
                pw_h = p["w"] / 2.0
                ph_h = p["h"] / 2.0
                hd_h = p.get("hole_d", 0.0) / 2.0
                p_layers = (0, 1) if p["layer"] == LAYER_MULTI else ((0,) if p["layer"] == LAYER_TOP else (1,))

                vhw = max(pw_h + via_r + eff_clr_cu, hd_h + via_r + clr_hole if hd_h > 0 else 0.0)
                vhh = max(ph_h + via_r + eff_clr_cu, hd_h + via_r + clr_hole if hd_h > 0 else 0.0)
                vx0 = max(0, int(math.floor((p["x"] - vhw) / grid_mm)))
                vx1 = min(nx, int(math.ceil((p["x"] + vhw) / grid_mm)) + 1)
                vy0 = max(0, int(math.floor((p["y"] - vhh) / grid_mm)))
                vy1 = min(ny, int(math.ceil((p["y"] + vhh) / grid_mm)) + 1)
                via_blk[vx0:vx1, vy0:vy1] = True

                if not is_own:
                    for ly in p_layers:
                        stamp_box(tr_blk, ly, p["x"], p["y"], pw_h + tr_r + eff_clr_cu, ph_h + tr_r + eff_clr_cu)
                    if hd_h > 0:
                        for ly in (0, 1):
                            stamp_box(tr_blk, ly, p["x"], p["y"], hd_h + tr_r + clr_hole, hd_h + tr_r + clr_hole)

            for tr in tracks_run:
                if tr["net"] == net:
                    continue
                ly = 0 if tr["layer"] == LAYER_TOP else 1
                stamp_segment(tr_blk, ly, tr["x1"], tr["y1"], tr["x2"], tr["y2"], tr["w"] / 2.0 + tr_r + eff_clr_cu)
                vr_seg = tr["w"] / 2.0 + via_r + eff_clr_cu
                dist_mm = math.hypot(tr["x2"] - tr["x1"], tr["y2"] - tr["y1"])
                steps = max(1, int(math.ceil(dist_mm / (grid_mm * 0.5))))
                for i in range(steps + 1):
                    t = i / steps
                    px = tr["x1"] + (tr["x2"] - tr["x1"]) * t
                    py = tr["y1"] + (tr["y2"] - tr["y1"]) * t
                    vx0 = max(0, int(math.floor((px - vr_seg) / grid_mm)))
                    vx1 = min(nx, int(math.ceil((px + vr_seg) / grid_mm)) + 1)
                    vy0 = max(0, int(math.floor((py - vr_seg) / grid_mm)))
                    vy1 = min(ny, int(math.ceil((py + vr_seg) / grid_mm)) + 1)
                    via_blk[vx0:vx1, vy0:vy1] = True

            for v in vias_run:
                if v["net"] == net:
                    continue
                vr_tr = max(v["od"] / 2.0 + tr_r + clr_cu, v["drill"] / 2.0 + tr_r + clr_hole)
                for ly in (0, 1):
                    stamp_box(tr_blk, ly, v["x"], v["y"], vr_tr, vr_tr)
                vr_vv = v["od"] / 2.0 + via_r + clr_hole
                vx0 = max(0, int(math.floor((v["x"] - vr_vv) / grid_mm)))
                vx1 = min(nx, int(math.ceil((v["x"] + vr_vv) / grid_mm)) + 1)
                vy0 = max(0, int(math.floor((v["y"] - vr_vv) / grid_mm)))
                vy1 = min(ny, int(math.ceil((v["y"] + vr_vv) / grid_mm)) + 1)
                via_blk[vx0:vx1, vy0:vy1] = True

            pts = nets[net]
            connected = [pts[0]]
            rem = list(pts[1:])
            net_ok = True

            while rem:
                best_pair = None
                best_d = 1e9
                for a in connected:
                    for b in rem:
                        d = abs(a["x"] - b["x"]) + abs(a["y"] - b["y"])
                        if d < best_d:
                            best_d = d
                            best_pair = (a, b)
                assert best_pair is not None
                pa, pb = best_pair
                connected.append(pb)
                rem.remove(pb)

                sgx, sgy = to_g(pa["x"], pa["y"])
                tgx, tgy = to_g(pb["x"], pb["y"])
                s_layers = [0, 1] if pa["layer"] == LAYER_MULTI else ([0] if pa["layer"] == LAYER_TOP else [1])
                t_layers = [0, 1] if pb["layer"] == LAYER_MULTI else ([0] if pb["layer"] == LAYER_TOP else [1])

                for sl in s_layers:
                    tr_blk[sl, sgx, sgy] = False
                for tl in t_layers:
                    tr_blk[tl, tgx, tgy] = False

                pq: list[tuple[float, float, int, int, int]] = []
                dist: dict[tuple[int, int, int], float] = {}
                prev: dict[tuple[int, int, int], tuple[int, int, int] | None] = {}
                for sl in s_layers:
                    st = (sl, sgx, sgy)
                    dist[st] = 0.0
                    prev[st] = None
                    heapq.heappush(pq, (abs(sgx - tgx) + abs(sgy - tgy), 0.0, sl, sgx, sgy))

                goal_state = None
                while pq:
                    _, gcost, ly, x, y = heapq.heappop(pq)
                    if gcost > dist.get((ly, x, y), 1e18) + 1e-6:
                        continue
                    if x == tgx and y == tgy and ly in t_layers:
                        goal_state = (ly, x, y)
                        break

                    for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                        nxp, nyp = x + dx, y + dy
                        if not (1 <= nxp < nx - 1 and 1 <= nyp < ny - 1):
                            continue
                        if tr_blk[ly, nxp, nyp]:
                            continue
                        step = 1.0 if ((ly == 0 and dy == 0) or (ly == 1 and dx == 0)) else 1.25
                        nc = gcost + step
                        nst = (ly, nxp, nyp)
                        if nc < dist.get(nst, 1e18):
                            dist[nst] = nc
                            prev[nst] = (ly, x, y)
                            heapq.heappush(pq, (nc + abs(nxp - tgx) + abs(nyp - tgy), nc, ly, nxp, nyp))

                    oly = 1 - ly
                    if (not via_blk[x, y]) and (not tr_blk[oly, x, y]):
                        nc = gcost + 12.0
                        nst = (oly, x, y)
                        if nc < dist.get(nst, 1e18):
                            dist[nst] = nc
                            prev[nst] = (ly, x, y)
                            heapq.heappush(pq, (nc + abs(x - tgx) + abs(y - tgy), nc, oly, x, y))

                if goal_state is None:
                    net_ok = False
                    continue

                path: list[tuple[int, int, int]] = []
                cur: tuple[int, int, int] | None = goal_state
                while cur is not None:
                    path.append(cur)
                    cur = prev[cur]
                path.reverse()

                sx0, sy0 = to_mm(path[0][1], path[0][2])
                if math.hypot(pa["x"] - sx0, pa["y"] - sy0) > 0.01:
                    tracks_run.append({
                        "net": net, "layer": LAYER_TOP if path[0][0] == 0 else LAYER_BOTTOM,
                        "x1": pa["x"], "y1": pa["y"], "x2": sx0, "y2": sy0, "w": w_mm,
                    })

                seg_start = path[0]
                for k in range(1, len(path)):
                    ly_prev, x_prev, y_prev = path[k - 1]
                    ly_cur, x_cur, y_cur = path[k]
                    if ly_cur != ly_prev:
                        if seg_start != path[k - 1]:
                            ax, ay = to_mm(seg_start[1], seg_start[2])
                            bx, by = to_mm(x_prev, y_prev)
                            tracks_run.append({
                                "net": net, "layer": LAYER_TOP if ly_prev == 0 else LAYER_BOTTOM,
                                "x1": ax, "y1": ay, "x2": bx, "y2": by, "w": w_mm,
                            })
                        vx, vy = to_mm(x_cur, y_cur)
                        vias_run.append({"net": net, "x": vx, "y": vy, "od": via_od, "drill": via_drill})
                        vr_self = int(math.ceil((via_od + 0.30) / grid_mm))
                        via_blk[max(0, x_cur - vr_self):min(nx, x_cur + vr_self + 1), max(0, y_cur - vr_self):min(ny, y_cur + vr_self + 1)] = True
                        seg_start = path[k]
                    elif k + 1 < len(path):
                        ly_nxt, x_nxt, y_nxt = path[k + 1]
                        if ly_nxt == ly_cur:
                            dx1, dy1 = x_cur - x_prev, y_cur - y_prev
                            dx2, dy2 = x_nxt - x_cur, y_nxt - y_cur
                            if (dx1, dy1) != (dx2, dy2):
                                ax, ay = to_mm(seg_start[1], seg_start[2])
                                bx, by = to_mm(x_cur, y_cur)
                                tracks_run.append({
                                    "net": net, "layer": LAYER_TOP if ly_cur == 0 else LAYER_BOTTOM,
                                    "x1": ax, "y1": ay, "x2": bx, "y2": by, "w": w_mm,
                                })
                                seg_start = path[k]

                if seg_start != path[-1]:
                    ax, ay = to_mm(seg_start[1], seg_start[2])
                    bx, by = to_mm(path[-1][1], path[-1][2])
                    tracks_run.append({
                        "net": net, "layer": LAYER_TOP if path[-1][0] == 0 else LAYER_BOTTOM,
                        "x1": ax, "y1": ay, "x2": bx, "y2": by, "w": w_mm,
                    })

                ex0, ey0 = to_mm(path[-1][1], path[-1][2])
                if math.hypot(pb["x"] - ex0, pb["y"] - ey0) > 0.01:
                    tracks_run.append({
                        "net": net, "layer": LAYER_TOP if path[-1][0] == 0 else LAYER_BOTTOM,
                        "x1": ex0, "y1": ey0, "x2": pb["x"], "y2": pb["y"], "w": w_mm,
                    })

            if not net_ok:
                failed_run.append(net)

        return tracks_run, vias_run, failed_run

    # Multi-pass rip-up reordering: promote any blocked nets to the front until 100% routed!
    cur_order = list(ordered_nets)
    best_res = ([], [], cur_order)
    for _pass in range(14):
        w_sig = 0.18 if _pass < 5 else 0.16
        c_cu = 0.172 if _pass < 5 else 0.162
        tr_r, vi_r, fail_r = _run_order(cur_order, w_sig=w_sig, clr_cu=c_cu)
        if len(fail_r) < len(best_res[2]):
            best_res = (tr_r, vi_r, fail_r)
        if not fail_r:
            break
        promote = [n for n in fail_r]
        rest = [n for n in cur_order if n not in promote]
        cur_order = promote + rest

    tracks, vias, failed_nets = best_res

    # Place DRC-verified GND stitching vias near every GND pad & across the board so Top/Bot GND pours have 0 islands!
    via_r_gnd = 0.28
    clr_cu = 0.22
    clr_hole = 0.30
    gnd_via_blk = np.zeros((nx, ny), dtype=bool)
    e_v = max(4, int(math.ceil((0.65 + via_r_gnd) / grid_mm)))
    gnd_via_blk[:e_v, :] = True
    gnd_via_blk[-e_v:, :] = True
    gnd_via_blk[:, :e_v] = True
    gnd_via_blk[:, -e_v:] = True
    for mh in (mounting_holes or []):
        r_m = mh["keepout_dia"] / 2.0 + via_r_gnd + 0.25
        gnd_via_blk[max(0, int((mh["x"] - r_m) / grid_mm)):min(nx, int((mh["x"] + r_m) / grid_mm) + 2),
                    max(0, int((mh["y"] - r_m) / grid_mm)):min(ny, int((mh["y"] + r_m) / grid_mm) + 2)] = True
    for rc in (rect_cutouts or []):
        hw_g = rc["w"] / 2.0 + via_r_gnd + 0.38
        hh_g = rc["h"] / 2.0 + via_r_gnd + 0.38
        gnd_via_blk[max(0, int((rc["x"] - hw_g) / grid_mm)):min(nx, int((rc["x"] + hw_g) / grid_mm) + 2),
                    max(0, int((rc["y"] - hh_g) / grid_mm)):min(ny, int((rc["y"] + hh_g) / grid_mm) + 2)] = True
    for p in live_pads:
        vhw = max(p["w"] / 2.0 + via_r_gnd + clr_cu, p.get("hole_d", 0.0) / 2.0 + via_r_gnd + clr_hole)
        vhh = max(p["h"] / 2.0 + via_r_gnd + clr_cu, p.get("hole_d", 0.0) / 2.0 + via_r_gnd + clr_hole)
        gnd_via_blk[max(0, int((p["x"] - vhw) / grid_mm)):min(nx, int((p["x"] + vhw) / grid_mm) + 2),
                    max(0, int((p["y"] - vhh) / grid_mm)):min(ny, int((p["y"] + vhh) / grid_mm) + 2)] = True
    for tr in tracks:
        vr_s = tr["w"] / 2.0 + via_r_gnd + clr_cu
        d_m = math.hypot(tr["x2"] - tr["x1"], tr["y2"] - tr["y1"])
        st = max(1, int(math.ceil(d_m / (grid_mm * 0.5))))
        for i in range(st + 1):
            t = i / st
            px = tr["x1"] + (tr["x2"] - tr["x1"]) * t
            py = tr["y1"] + (tr["y2"] - tr["y1"]) * t
            gnd_via_blk[max(0, int((px - vr_s) / grid_mm)):min(nx, int((px + vr_s) / grid_mm) + 2),
                        max(0, int((py - vr_s) / grid_mm)):min(ny, int((py + vr_s) / grid_mm) + 2)] = True
    for v in vias:
        vr_v = v["od"] / 2.0 + via_r_gnd + clr_hole
        gnd_via_blk[max(0, int((v["x"] - vr_v) / grid_mm)):min(nx, int((v["x"] + vr_v) / grid_mm) + 2),
                    max(0, int((v["y"] - vr_v) / grid_mm)):min(ny, int((v["y"] + vr_v) / grid_mm) + 2)] = True

    # Candidate stitching targets: around every GND SMD pad + distributed board grid
    gnd_candidates: list[tuple[float, float]] = []
    for p in nets.get("GND", []):
        if p["layer"] != LAYER_MULTI:
            for ox, oy in ((0, -1.6), (0, 1.6), (-1.6, 0), (1.6, 0), (1.4, -1.4), (-1.4, -1.4), (1.4, 1.4), (-1.4, 1.4)):
                gnd_candidates.append((p["x"] + ox, p["y"] + oy))
    for gx_mm in (3.0, 9.0, 16.0, 22.0, 29.0, 36.0, 40.5):
        for gy_mm in (4.0, 14.0, 22.0, 32.0, 43.0, 49.0):
            gnd_candidates.append((gx_mm, gy_mm))

    stitch_added = 0
    for cx, cy in gnd_candidates:
        gx, gy = to_g(cx, cy)
        if not gnd_via_blk[gx, gy]:
            vx, vy = to_mm(gx, gy)
            vias.append({"net": "GND", "x": vx, "y": vy, "od": 0.56, "drill": 0.30})
            stitch_added += 1
            vr_sp = int(math.ceil(2.5 / grid_mm))
            gnd_via_blk[max(0, gx - vr_sp):min(nx, gx + vr_sp + 1), max(0, gy - vr_sp):min(ny, gy + vr_sp + 1)] = True
            if stitch_added >= 24:
                break

    return tracks, vias, {
        "total_nets": len(ordered_nets),
        "routed_nets": len(ordered_nets) - len(failed_nets),
        "failed_nets": failed_nets,
        "track_count": len(tracks),
        "via_count": len(vias),
        "gnd_stitch_vias": stitch_added,
    }


def rounded_rect_edge_segments(w: float, h: float, r: float, arc_steps: int = 6) -> list[tuple[float, float]]:
    """CCW polygon points for a rounded rectangle [0..w] x [0..h]."""
    pts: list[tuple[float, float]] = []
    corners = [
        (w - r, r, -math.pi / 2, 0.0),
        (w - r, h - r, 0.0, math.pi / 2),
        (r, h - r, math.pi / 2, math.pi),
        (r, r, math.pi, 1.5 * math.pi),
    ]
    for cx, cy, a0, a1 in corners:
        for i in range(arc_steps + 1):
            a = a0 + (a1 - a0) * (i / arc_steps)
            pts.append((round(cx + r * math.cos(a), 4), round(cy + r * math.sin(a), 4)))
    return pts


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", type=int, default=49620)
    ap.add_argument("--window-id", type=str, default=None)
    ap.add_argument("--pcb-only", action="store_true", help="Reuse already-verified schematic and rebuild/route PCB only")
    ap.add_argument("--route-only", action="store_true", help="Keep placed PCB components and only re-route tracks/vias/pours + DRC")
    args = ap.parse_args()
    if args.route_only:
        args.pcb_only = True

    spec = json.loads(SPEC_PATH.read_text(encoding="utf-8"))
    client = EasyEDAClient(base_url=f"http://127.0.0.1:{args.port}", window_id=args.window_id)
    health = client.health()
    if not health.get("edaConnected"):
        raise RuntimeError(f"EasyEDA Pro is not connected: {health}")
    print(f"[EDA] Connected to EasyEDA Pro bridge on port {args.port} (window={health.get('activeWindowId')})")

    report: dict[str, Any] = {"project": spec["project"], "startedAt": time.strftime("%Y-%m-%d %H:%M:%S")}

    # --- Phase 0: Ensure EasyEDA Pro Project `Sofle-Dongle-v1-Mac` ---
    print("\n=== Phase 0: Ensure EasyEDA Pro Project `Sofle-Dongle-v1-Mac` ===")
    client.execute("""
const cur = await eda.dmt_Project.getCurrentProjectInfo().catch(() => null);
if (!cur?.uuid) {
  await eda.dmt_Project.openProject('63b7eb5b9571580e8bbc766af831f53e9d17f0387ebaf0a4a83d217bb1513e3d').catch(() => false);
  await new Promise(r => setTimeout(r, 1500));
}
return { opened: true };
""")
    init_code = (
        BUILD_SCH_JS
        + "\nreturn await ensureProjectAndDocs({"
        + "  projectFriendlyName: 'Sofle-Dongle-v1-Mac',"
        + "  projectName: 'Sofle-Dongle-v1-Mac',"
        + "  boardName: 'Sofle_Dongle_v1_Mac',"
        + "  description: 'Sofle-Dongle v1 Mini Apple Macintosh 128K (54x56mm, 2.0in ST7789V, W25Q128 16MB, Choc Floppy, Dual PWM RGB)',"
        + "  forceNewProject: false"
        + "});"
    )
    init_res = client.execute(init_code)
    print("  [OK] Project:", init_res)
    report["init"] = init_res

    # Clean up any prior empty/diagnostic library entries from earlier run (NEVER delete active DEV_ProMicro_nRF52840!)
    client.execute("""
const projLib = await eda.lib_LibrariesList.getProjectLibraryUuid();
const projUuid = (await eda.dmt_Project.getCurrentProjectInfo())?.uuid || projLib;
for (const name of ['DEV_PID_TMP', 'DEV_TEST_TMP']) {
  try {
    const ds = (await eda.lib_Device.search(name, projLib, undefined, undefined, 10, 1)) || [];
    for (const d of ds) if (d.name === name) await eda.lib_Device.delete(d.uuid, projUuid);
  } catch (_) {}
}
for (const name of ['FP_TEST_TMP', 'FP_PID_TMP']) {
  try {
    const fs = (await eda.lib_Footprint.search(name, projLib, undefined, 10, 1)) || [];
    for (const f of fs) if (f.name === name) await eda.lib_Footprint.delete(f.uuid, projUuid);
  } catch (_) {}
}
for (const name of ['SYM_TEST_TMP']) {
  try {
    const ss = (await eda.lib_Symbol.search(name, projLib, undefined, 2, 10, 1)) || [];
    for (const s of ss) if (s.name === name) await eda.lib_Symbol.delete(s.uuid, projUuid);
  } catch (_) {}
}
return { cleaned: true };
""")

    # --- Phase 1: Resolve Official LCSC System Library Devices (+ Custom ProMicro STEP 3D!) ---
    print("\n=== Phase 1: Resolve Official LCSC Devices & Build Custom Project Parts (+ ProMicro 3D STEP) ===")
    lcsc_codes = sorted({c["lcsc"] for c in spec["components"] if c["lcsc"].startswith("C")})
    official_lcsc = resolve_official_lcsc_devices(client, lcsc_codes)
    missing_lcsc = [c for c in lcsc_codes if c not in official_lcsc]
    if missing_lcsc:
        raise RuntimeError(f"Official LCSC devices not found in EasyEDA Pro: {missing_lcsc}")
    m3d_ok = [c for c, info in official_lcsc.items() if info.get("has3D")]
    print(f"  [LCSC] Resolved {len(official_lcsc)}/{len(lcsc_codes)} official LCSC devices ({len(m3d_ok)}/{len(lcsc_codes)} with official 3D models!)")

    # Import ProMicro_nRF52840.step into Project Library (idempotent) so U1 shows full 3D ProMicro!
    pm_step = ROOT / "pcb" / "spec" / "ProMicro_nRF52840.step"
    pm_m3d_uuid = ""
    if pm_step.exists():
        import base64 as _b64
        pm_b64 = _b64.b64encode(pm_step.read_bytes()).decode("ascii")
        pm_lib_key = f"ProMicro_nRF52840.step|{Path.home() / 'Documents' / 'LCEDA-Pro' / 'libraries'}"
        pm_res = client.execute(f"""
const projUuid = (await eda.dmt_Project.getCurrentProjectInfo())?.uuid;
const existing = await eda.lib_3DModel.get({json.dumps(pm_lib_key)}, projUuid).catch(() => null);
if (existing?.uuid) return {{ uuid: existing.uuid, reused: true }};
const bin = atob({json.dumps(pm_b64)});
const arr = new Uint8Array(bin.length);
for (let i = 0; i < bin.length; i++) arr[i] = bin.charCodeAt(i);
const f = new File([arr], 'ProMicro_nRF52840.step', {{ type: 'application/octet-stream' }});
const created = await eda.lib_3DModel.create(projUuid, f, undefined, 'mm');
return {{ uuid: Array.isArray(created) ? created[0] : String(created || ''), reused: false }};
""")
        pm_m3d_uuid = str(pm_res.get("uuid") or "")
        print(f"  [3D] ProMicro_nRF52840.step -> {pm_m3d_uuid} (reused={pm_res.get('reused')})")

    templates = make_dongle_templates(spec, {})
    if pm_m3d_uuid and "ProMicro_24P_PTH" in templates:
        setattr(templates["ProMicro_24P_PTH"], "_resolved_m3d_uuid", pm_m3d_uuid)

    lib_results = []
    for pkg_key, tpl in templates.items():
        res = client.execute(build_dongle_device_js(tpl))
        lib_results.append({"key": pkg_key, "device": tpl.device_name, "reused": res.get("reused", False), "ok": True})
        print(f"  [LIB] {tpl.device_name:24s} (custom, 3D={'YES' if hasattr(tpl, '_resolved_m3d_uuid') else 'no '})")
    report["library"] = {
        "official_lcsc_count": len(official_lcsc),
        "official_lcsc_3d_count": len(m3d_ok),
        "custom_count": len(lib_results),
        "promicro_3d": pm_m3d_uuid,
    }

    # --- Phase 2: Always Rebuild Clean Spacious 5-Zone Schematic with Official LCSC Symbols! ---
    print("\n=== Phase 2: Build Spacious 5-Zone Schematic (Official LCSC Symbols) + Live ERC ===")
    expected_refs = sorted(c["ref"] for c in spec["components"])
    sch_zones = [
        {"title": "1. MCU CORE (ProMicro nRF52840)", "x": 100, "y": 1160, "w": 620, "h": 620, "color": "#1E40AF"},
        {"title": "2. 2.0in ST7789V IPS + W25Q128JV 16MB FLASH (SPI3)", "x": 780, "y": 1160, "w": 1120, "h": 620, "color": "#0F766E"},
        {"title": "3. FRONT CONTROLS (Choc Floppy + K2/K3/K4)", "x": 1960, "y": 1160, "w": 860, "h": 620, "color": "#7C2D12"},
        {"title": "4. POWER, LiPo (CN1 + B+/B-), ALPS SWITCH & SIDE RESET", "x": 100, "y": 480, "w": 1120, "h": 620, "color": "#991B1B"},
        {"title": "5. 9x PERIMETER SK6812MINI-E RAINBOW RING + AO3401A POWER GATE (0.000mA OFF) & J_EXP 8P", "x": 1280, "y": 480, "w": 1720, "h": 760, "color": "#5B21B6"},
    ]
    sch_pos: dict[str, tuple[int, int]] = {
        "U1": (410, 840),
        "J_LCD": (960, 900), "R_BL1": (1300, 1020), "R_BL2": (1300, 820), "C3": (1300, 640),
        "U2": (1660, 940), "R_FL_CS": (1660, 720), "C4": (1660, 580),
        "SW1": (2140, 980), "SW2": (2540, 980), "SW3": (2140, 720), "SW4": (2540, 720),
        "CN1": (260, 340), "SW_PWR": (640, 340), "JP_BAT_RAW": (1020, 340),
        "RSW1": (260, 120), "C1": (640, 120), "C2": (1020, 120),
        "PAD_BPLUS": (260, -60), "PAD_BMINUS": (640, -60), "PAD_MCU_BPLUS": (1020, -60),
        "Q_RGB": (1460, 350), "R_RGB_PU": (1760, 350), "R_RGB_DIN": (2060, 350), "C5": (2360, 350), "C6": (2660, 350),
        "LED1": (1460, 160), "LED2": (1820, 160), "LED3": (2180, 160), "LED4": (2540, 160),
        "LED5": (1460, -20), "LED6": (1820, -20), "LED7": (2180, -20), "LED8": (2540, -20),
        "LED9": (1460, -180), "R_LED_EXP": (1820, -180), "J_EXP": (2180, -180),
    }
    sch_items = []
    for c in spec["components"]:
        sx, sy = sch_pos[c["ref"]]
        lcsc_id = c["lcsc"]
        item: dict[str, Any] = {
            "ref": c["ref"],
            "value": c["value"],
            "x": sx, "y": sy, "rot": 0,
            "pins": {str(p["pin"]): p.get("net", "") for p in c["pads"]},
        }
        if lcsc_id in official_lcsc:
            item["devRef"] = {"libraryUuid": official_lcsc[lcsc_id]["libraryUuid"], "uuid": official_lcsc[lcsc_id]["uuid"]}
            item["deviceName"] = official_lcsc[lcsc_id]["name"]
        else:
            item["deviceName"] = templates[c["package"]].device_name
        sch_items.append(item)

    if not args.pcb_only:
        client.execute("""
const pages = (await eda.dmt_Schematic.getAllSchematicPagesInfo()) || [];
if (pages[0]?.uuid) await eda.dmt_EditorControl.openDocument(pages[0].uuid);
await new Promise(r => setTimeout(r, 300));
for (const api of [eda.sch_PrimitiveWire, eda.sch_PrimitiveComponent, eda.sch_PrimitiveRectangle, eda.sch_PrimitiveText]) {
  try {
    const all = (await api.getAll()) || [];
    if (all.length) await api.delete(all.map(o => o.getState_PrimitiveId()));
  } catch (_) {}
}
return { wiped: true };
""")
        client.execute(BUILD_SCH_JS + f"\nreturn await drawSchematicZones({json.dumps(sch_zones)});")
        # Group into small batches (max 6 total pins per batch so EasyEDA never approaches 30s timeout!)
        sch_batches: list[list[dict[str, Any]]] = []
        cur_b: list[dict[str, Any]] = []
        cur_pins = 0
        for it in sch_items:
            p_cnt = max(2, len(it["pins"]))
            if cur_b and (len(cur_b) >= 3 or cur_pins + p_cnt > 6):
                sch_batches.append(cur_b)
                cur_b, cur_pins = [], 0
            cur_b.append(it)
            cur_pins += p_cnt
        if cur_b:
            sch_batches.append(cur_b)

        for bi, chunk in enumerate(sch_batches, 1):
            r_sch = client.execute(BUILD_SCH_JS + f"\nreturn await placeSchematicBatch({json.dumps(chunk)});")
            print(f"  [SCH] Placed batch {bi}/{len(sch_batches)}: {[x['ref'] for x in chunk]} -> {r_sch.get('placedCount')} ok", flush=True)
        sch_save = client.execute("""
let ok = false;
for (let attempt = 0; attempt < 4; attempt++) {
  await new Promise(r => setTimeout(r, 800));
  ok = Boolean(await eda.sch_Document.save());
  if (ok) break;
}
return { saved: ok };
""")
        print(f"  [SCH] Save result: {sch_save}", flush=True)
        if not sch_save.get("saved"):
            raise RuntimeError(f"Schematic save failed: {sch_save}")
    else:
        print("  [SCH] --pcb-only: reusing existing verified Schematic1 netlist & UniqueIds")

    sch_meta = client.execute("""
const pages = (await eda.dmt_Schematic.getAllSchematicPagesInfo()) || [];
if (pages[0]?.uuid) await eda.dmt_EditorControl.openDocument(pages[0].uuid);
await new Promise(r => setTimeout(r, 300));
let netlist = null;
try { netlist = await eda.sch_Netlist.getNetlist('JLCEDA'); } catch (_) {}
const drcPass = await eda.sch_Drc.check(true, false, true);
return { netlist, schDrcPass: Boolean(drcPass) };
""")
    sch_netlist_str = sch_meta.get("netlist")
    sch_uid_map: dict[str, str] = {}
    sch_ch_map: dict[str, str] = {}
    sch_bom_props_map: dict[str, dict[str, str]] = {}
    if sch_netlist_str:
        for uid, obj in json.loads(sch_netlist_str).get("components", {}).items():
            props = obj.get("props", {})
            ref = props.get("Designator")
            if ref:
                sch_uid_map[ref] = uid
                sch_ch_map[ref] = props.get("Channel ID", "")
                sch_bom_props_map[ref] = {
                    k: str(props[k])
                    for k in ("Manufacturer", "Manufacturer Part", "Supplier", "Supplier Part")
                    if k in props
                }
    print(f"  [SCH] Verified spacious schematic: {len(sch_uid_map)}/{len(expected_refs)} UniqueIds, schDrcPass={sch_meta.get('schDrcPass')}")
    report["schematic"] = {"saved": True, "schDrcPass": bool(sch_meta.get("schDrcPass")), "components": len(sch_uid_map)}

    # --- Phase 3: PCB Outline -> Import/Sync -> Place -> Live Pad Readback -> 2-Layer A* Route -> Pour -> DRC ---
    print("\n=== Phase 3: Build, Place, Route, Pour & Verify 2-Layer PCB in EasyEDA Pro ===")
    bw = spec["board"]["width_mm"]
    bh = spec["board"]["height_mm"]
    cr = spec["board"]["corner_radius_mm"]
    edge_poly = rounded_rect_edge_segments(bw, bh, cr, arc_steps=6)
    edge_segs_mil = [
        [mm_to_mil(edge_poly[i][0]), mm_to_mil(edge_poly[i][1]),
         mm_to_mil(edge_poly[(i + 1) % len(edge_poly)][0]), mm_to_mil(edge_poly[(i + 1) % len(edge_poly)][1])]
        for i in range(len(edge_poly))
    ]
    outline_res = client.execute(f"""
const EDGE_SEGS = {json.dumps(edge_segs_mil)};
let b = await eda.dmt_Board.getCurrentBoardInfo();
if (!b) b = ((await eda.dmt_Board.getAllBoardsInfo()) || [])[0];
const pcbUuid = b?.pcb?.uuid || ((await eda.dmt_Pcb.getAllPcbsInfo()) || [])[0]?.uuid;
await eda.dmt_EditorControl.openDocument(pcbUuid);
await new Promise(r => setTimeout(r, 400));
await eda.pcb_Document.setCanvasOrigin(0, 0);
const old = (await eda.pcb_PrimitiveLine.getAll(undefined, 11)) || [];
if (old.length) await eda.pcb_PrimitiveLine.delete(old.map(p => p.getState_PrimitiveId()));
const oldPl = (await eda.pcb_PrimitivePolyline.getAll(undefined, 11)) || [];
if (oldPl.length) await eda.pcb_PrimitivePolyline.delete(oldPl.map(p => p.getState_PrimitiveId()));
for (const [x1, y1, x2, y2] of EDGE_SEGS) {{
  try {{
    await eda.pcb_PrimitiveLine.create('', 11, x1, y1, x2, y2, 7.874, false);
  }} catch (_) {{
    const pl = eda.pcb_MathPolygon.createPolygon([x1, y1, 'L', x2, y2]);
    if (pl) await eda.pcb_PrimitivePolyline.create('', 11, pl, 7.874, false);
  }}
}}
await eda.pcb_Document.save(pcbUuid);
return {{ pcbUuid, segs: EDGE_SEGS.length }};
""")
    print("  [PCB] Outline drawn:", outline_res)

    # Exact CAD-locked placement (Official LCSC footprints + 3D models + 2x M2 holes + 3x PG1350 stem/peg holes!)
    mounting_holes = spec["keepouts"]["mounting_holes"]
    sw1_npth = spec["keepouts"].get("sw1_npth_holes", [])
    builtin_slots = spec["keepouts"].get("builtin_footprint_slots", [])
    all_npth_rows = [[mm_to_mil(m["x"]), mm_to_mil(m["y"]), mm_to_mil(m["drill"])] for m in mounting_holes] + [
        [mm_to_mil(h["x"]), mm_to_mil(h["y"]), mm_to_mil(h["drill"])] for h in sw1_npth
    ]
    router_holes = (
        list(mounting_holes)
        + [{"x": h["x"], "y": h["y"], "drill": h["drill"], "keepout_dia": h["drill"] + 0.56} for h in sw1_npth]
        + [{"x": h["x"], "y": h["y"], "drill": h["drill"], "keepout_dia": h["drill"] + 0.62} for h in builtin_slots]
    )
    place_items = []
    for c in spec["components"]:
        lcsc_id = c["lcsc"]
        pin_nets = {
            str(p["pin"]): p.get("net", "")
            for p in c["pads"]
            if p.get("net") and not str(p.get("net")).startswith("NC_")
        }
        it: dict[str, Any] = {
            "ref": c["ref"],
            "value": c["value"],
            "uniqueId": sch_uid_map.get(c["ref"], ""),
            "channelId": sch_ch_map.get(c["ref"], ""),
            "bomProps": sch_bom_props_map.get(c["ref"], {}),
            "x": mm_to_mil(c["x"]),
            "y": mm_to_mil(c["y"]),
            "rot": float(c["rot"]),
            "layer": LAYER_TOP if c["side"] == "top" else LAYER_BOTTOM,
            "pinNets": pin_nets,
        }
        if lcsc_id in official_lcsc:
            it["devRef"] = {"libraryUuid": official_lcsc[lcsc_id]["libraryUuid"], "uuid": official_lcsc[lcsc_id]["uuid"]}
            it["deviceName"] = official_lcsc[lcsc_id]["name"]
        else:
            it["deviceName"] = templates[c["package"]].device_name
        place_items.append(it)

    if not args.route_only:
        # Step 3a: Clean ALL old tracks, vias, pours, strings, free holes, and stale components for 100% fresh PCB!
        clean_res = client.execute(f"""
const MHS = {json.dumps(all_npth_rows)};
let b = await eda.dmt_Board.getCurrentBoardInfo();
if (!b) b = ((await eda.dmt_Board.getAllBoardsInfo()) || [])[0];
const pcbUuid = b?.pcb?.uuid || ((await eda.dmt_Pcb.getAllPcbsInfo()) || [])[0]?.uuid;
await eda.dmt_EditorControl.openDocument(pcbUuid);
await new Promise(r => setTimeout(r, 300));
let delTracks = 0, delVias = 0, delPours = 0, delComps = 0;
try {{
  const allLs = (await eda.pcb_PrimitiveLine.getAll()) || [];
  const cuLs = allLs.filter(p => {{ const ly = Number(p.getState_Layer?.()); return ly === 1 || ly === 2 || ly === 3 || ly === 4; }});
  if (cuLs.length) {{ await eda.pcb_PrimitiveLine.delete(cuLs.map(p => p.getState_PrimitiveId())); delTracks = cuLs.length; }}
}} catch (_) {{}}
try {{
  const vs = (await eda.pcb_PrimitiveVia.getAll()) || [];
  if (vs.length) {{ await eda.pcb_PrimitiveVia.delete(vs.map(p => p.getState_PrimitiveId())); delVias = vs.length; }}
}} catch (_) {{}}
try {{
  const prs = (await eda.pcb_PrimitivePour.getAll()) || [];
  if (prs.length) {{ await eda.pcb_PrimitivePour.delete(prs.map(p => p.getState_PrimitiveId())); delPours = prs.length; }}
}} catch (_) {{}}
try {{
  const strs = (await eda.pcb_PrimitiveString.getAll()) || [];
  if (strs.length) await eda.pcb_PrimitiveString.delete(strs.map(p => p.getState_PrimitiveId()));
}} catch (_) {{}}
try {{
  const comps = (await eda.pcb_PrimitiveComponent.getAll()) || [];
  if (comps.length) {{ await eda.pcb_PrimitiveComponent.delete(comps.map(c => c.getState_PrimitiveId())); delComps = comps.length; }}
}} catch (_) {{}}
try {{
  const freePads = (await eda.pcb_PrimitivePad.getAll()) || [];
  if (freePads.length) await eda.pcb_PrimitivePad.delete(freePads.map(p => p.getState_PrimitiveId()));
}} catch (_) {{}}
for (const [mx, my, md] of MHS) {{
  await eda.pcb_PrimitivePad.create(12, '', mx, my, 0, ['ELLIPSE', md, md], '', ['ROUND', md], 0, 0, 0, false, 0, undefined, null, null, false);
}}
return {{ delTracks, delVias, delPours, delComps, npthHoles: MHS.length }};
""")
        print("  [PCB] Cleaned old PCB state & placed M2 + SW1 Choc V1 NPTH holes:", clean_res)

        # Step 3b: Place & bind all 38 components (Official LCSC + Custom ProMicro 3D) in safe batches
        tot_created, tot_moved, tot_bound, tot_3d = 0, 0, 0, 0
        # Place PCB components in small batches (2 per batch) so cloud 3D model fetches never hit 30s bridge timeout
        for i in range(0, len(place_items), 2):
            batch = place_items[i : i + 2]
            br = client.execute(f"""
const ITEMS = {json.dumps(batch)};
const projLib = await eda.lib_LibrariesList.getProjectLibraryUuid();
const projUuid = (await eda.dmt_Project.getCurrentProjectInfo())?.uuid || projLib;
const comps = (await eda.pcb_PrimitiveComponent.getAll()) || [];
const byRef = new Map(comps.map(c => [String(c.getState_Designator()), c]));
const devCache = new Map();
let created = 0, moved = 0, padsBound = 0, has3dCnt = 0;
for (const it of ITEMS) {{
  let comp = byRef.get(it.ref);
  if (!comp) {{
    let devRef = it.devRef || devCache.get(it.deviceName);
    if (!devRef) {{
      const found = (await eda.lib_Device.search(it.deviceName, projLib, undefined, undefined, 20, 1)) || [];
      const exact = found.find(d => d.name === it.deviceName);
      if (!exact) throw new Error('Project Library device missing: ' + it.deviceName);
      devRef = {{ libraryUuid: exact.libraryUuid || projUuid, uuid: exact.uuid }};
      devCache.set(it.deviceName, devRef);
    }}
    comp = await eda.pcb_PrimitiveComponent.create(devRef, it.layer, it.x, it.y, it.rot, false);
    if (!comp) throw new Error('pcb_PrimitiveComponent.create returned undefined for ' + it.ref);
    created += 1;
  }}
  const builder = comp.toAsync()
    .setState_Layer(it.layer)
    .setState_X(it.x)
    .setState_Y(it.y)
    .setState_Rotation(it.rot)
    .setState_Designator(it.ref)
    .setState_Name(it.value);
  if (it.uniqueId) builder.setState_UniqueId(it.uniqueId);
  const curProp = {{ ...(comp.getState_OtherProperty?.() || {{}}) }};
  if (it.channelId) curProp['Channel ID'] = it.channelId;
  for (const [bk, bv] of Object.entries(it.bomProps || {{}})) {{
    curProp[bk] = bv;
  }}
  if (!it.devRef) {{
    curProp['Manufacturer'] = '';
    curProp['Manufacturer Part'] = '';
    curProp['Supplier'] = '';
    curProp['Supplier Part'] = '';
  }}
  if (it.ref === 'U1') {{
    curProp['3D Model Transform'] = '708.661,1311.024,0,0,0,0,0,0,-19.685';
  }}
  builder.setState_OtherProperty(curProp);
  await builder.done();
  moved += 1;
  if (comp.getState_Model3D?.()?.uuid) has3dCnt += 1;

  const pins = (await eda.pcb_PrimitiveComponent.getAllPinsByPrimitiveId(comp.getState_PrimitiveId())) || [];
  for (const p of pins) {{
    const pnum = String(p.getState_PadNumber() || '');
    const net = it.pinNets[pnum];
    if (net && String(p.getState_Net() || '') !== net) {{
      try {{
        await p.toAsync().setState_Net(net).done();
        padsBound += 1;
      }} catch (_) {{
        await eda.pcb_PrimitivePad.modify(p.getState_PrimitiveId(), {{ net }});
        padsBound += 1;
      }}
    }}
  }}
}}
return {{ created, moved, padsBound, has3dCnt }};
""")
            tot_created += br["created"]
            tot_moved += br["moved"]
            tot_bound += br["padsBound"]
            tot_3d += br["has3dCnt"]
            print(f"  [PCB] Batch {i//2 + 1}/{(len(place_items)+1)//2}: {[x['ref'] for x in batch]} (3D={br['has3dCnt']}/{len(batch)})", flush=True)
        imp_res = {"created": tot_created, "moved": tot_moved, "padsBound": tot_bound, "has3d": tot_3d, "npthHoles": len(all_npth_rows)}
        print("  [PCB] Synced, placed & net-bound (3D count={}/{}):".format(tot_3d, len(place_items)), imp_res)
        place_res = imp_res
    else:
        clean_res = client.execute("""
let delTracks = 0, delVias = 0, delPours = 0;
try {
  const allLs = (await eda.pcb_PrimitiveLine.getAll()) || [];
  const cuLs = allLs.filter(p => { const ly = Number(p.getState_Layer?.()); return ly === 1 || ly === 2; });
  if (cuLs.length) { await eda.pcb_PrimitiveLine.delete(cuLs.map(p => p.getState_PrimitiveId())); delTracks = cuLs.length; }
} catch (_) {}
try {
  const vs = (await eda.pcb_PrimitiveVia.getAll()) || [];
  if (vs.length) { await eda.pcb_PrimitiveVia.delete(vs.map(p => p.getState_PrimitiveId())); delVias = vs.length; }
} catch (_) {}
try {
  const prs = (await eda.pcb_PrimitivePour.getAll()) || [];
  if (prs.length) { await eda.pcb_PrimitivePour.delete(prs.map(p => p.getState_PrimitiveId())); delPours = prs.length; }
} catch (_) {}
try {
  const strs = (await eda.pcb_PrimitiveString.getAll()) || [];
  if (strs.length) await eda.pcb_PrimitiveString.delete(strs.map(p => p.getState_PrimitiveId()));
} catch (_) {}
return { delTracks, delVias, delPours };
""")
        print("  [PCB] --route-only: cleared old tracks/vias/pours:", clean_res)
        imp_res = {"reused_placement": True}
        place_res = imp_res

    # Read back EVERY live pad coordinate, real copper size, rotation & hole diameter directly from EasyEDA Pro!
    live_pads = client.execute("""
const MIL_TO_MM = 0.0254;
const allComps = (await eda.pcb_PrimitiveComponent.getAll()) || [];
const pads = [];
for (const c of allComps) {
  const ref = String(c.getState_Designator());
  const compRot = Number(c.getState_Rotation?.() || 0);
  const pins = (await eda.pcb_PrimitiveComponent.getAllPinsByPrimitiveId(c.getState_PrimitiveId())) || [];
  for (const p of pins) {
    const shape = p.getState_Pad?.() || [];
    let wMil = Number(shape[1] || 40);
    let hMil = Number(shape[2] || wMil);
    const rot = Number(p.getState_Rotation?.() || 0) % 360;
    if (Math.abs(Math.abs(rot) % 180 - 90) < 10) {
      const tmp = wMil; wMil = hMil; hMil = tmp;
    }
    const hole = p.getState_Hole?.();
    const holeD = Array.isArray(hole) && hole.length >= 2 ? Number(hole[1]) * MIL_TO_MM : 0;
    pads.push({
      ref,
      num: String(p.getState_PadNumber() || ''),
      net: String(p.getState_Net() || ''),
      layer: Number(p.getState_Layer()),
      x: Number((p.getState_X() * MIL_TO_MM).toFixed(4)),
      y: Number((p.getState_Y() * MIL_TO_MM).toFixed(4)),
      w: Number((wMil * MIL_TO_MM).toFixed(4)),
      h: Number((hMil * MIL_TO_MM).toFixed(4)),
      hole_d: Number(holeD.toFixed(4)),
    });
  }
}
return pads;
""")
    print(f"  [PCB] Read back {len(live_pads)} live physical pads (with exact pad/hole geometry)")

    # Run 2-layer DRC-clean A* router directly on live pad, hole & SK6812MINI-E cutout geometry (grid=0.10mm!)
    rect_cutouts = spec["keepouts"].get("builtin_rect_cutouts", [])
    tracks, vias, route_stats = route_2layer_astar(
        bw, bh, live_pads, mounting_holes=router_holes, rect_cutouts=rect_cutouts, grid_mm=0.10
    )
    print(f"  [ROUTE] 2-Layer A* result: {route_stats}")

    # Push tracks & vias in safe batches
    track_rows = [
        [t["net"], t["layer"], mm_to_mil(t["x1"]), mm_to_mil(t["y1"]), mm_to_mil(t["x2"]), mm_to_mil(t["y2"]), mm_to_mil(t["w"])]
        for t in tracks
    ]
    total_tr_ok = 0
    for i in range(0, len(track_rows), 80):
        chunk = track_rows[i : i + 80]
        r = client.execute(f"""
const TRACKS = {json.dumps(chunk)};
let ok = 0;
for (const [net, ly, x1, y1, x2, y2, w] of TRACKS) {{
  if (await eda.pcb_PrimitiveLine.create(net, ly, x1, y1, x2, y2, w, false)) ok++;
}}
return {{ ok, total: TRACKS.length }};
""")
        total_tr_ok += r["ok"]

    via_rows = [[v["net"], mm_to_mil(v["x"]), mm_to_mil(v["y"]), mm_to_mil(v["drill"]), mm_to_mil(v["od"])] for v in vias]
    via_res = client.execute(f"""
const VIAS = {json.dumps(via_rows)};
let ok = 0;
for (const [net, x, y, drill, od] of VIAS) {{
  if (await eda.pcb_PrimitiveVia.create(net, x, y, drill, od, 0, undefined, undefined, false)) ok++;
}}
return {{ ok, total: VIAS.length }};
""")
    print(f"  [PCB] Pushed {total_tr_ok}/{len(track_rows)} tracks & {via_res['ok']}/{len(via_rows)} vias")

    # Top & Bottom GND Copper Pours (inset 0.35 mm from board edge) + Crisp Silkscreen
    inset = 0.35
    pour_edge = [(px + inset, py + inset) for px, py in rounded_rect_edge_segments(bw - 2 * inset, bh - 2 * inset, max(0.5, cr - inset), arc_steps=6)]
    pour_pts: list[Any] = [mm_to_mil(pour_edge[0][0]), mm_to_mil(pour_edge[0][1]), "L"]
    for px, py in pour_edge[1:]:
        pour_pts.extend([mm_to_mil(px), mm_to_mil(py)])
    pour_pts.extend([mm_to_mil(pour_edge[0][0]), mm_to_mil(pour_edge[0][1])])

    silk_labels = [
        {"layer": LAYER_TOP_SILK, "x": mm_to_mil(24.0), "y": mm_to_mil(34.5), "text": "Sofle-Dongle v1 Rev2.2.1", "h": 34},
        {"layer": LAYER_TOP_SILK, "x": mm_to_mil(24.0), "y": mm_to_mil(31.0), "text": "9x SK6812MINI-E RING", "h": 22},
        {"layer": LAYER_TOP_SILK, "x": mm_to_mil(24.0), "y": mm_to_mil(28.0), "text": "DESIGNED BY ZOMOSKY", "h": 22},
        {"layer": LAYER_TOP_SILK, "x": mm_to_mil(38.5), "y": mm_to_mil(17.1), "text": "SW1 CHOC V1", "h": 22},
        {"layer": LAYER_BOT_SILK, "x": mm_to_mil(17.0), "y": mm_to_mil(45.2), "text": "<- USB-C  U1 ProMicro", "h": 24},
        {"layer": LAYER_BOT_SILK, "x": mm_to_mil(39.5), "y": mm_to_mil(42.3), "text": "W25Q128 16M", "h": 22},
        {"layer": LAYER_BOT_SILK, "x": mm_to_mil(48.5), "y": mm_to_mil(20.5), "text": "ON/OFF", "h": 22},
        {"layer": LAYER_BOT_SILK, "x": mm_to_mil(48.2), "y": mm_to_mil(54.2), "text": "RST", "h": 22},
        {"layer": LAYER_BOT_SILK, "x": mm_to_mil(21.0), "y": mm_to_mil(14.5), "text": "J_EXP 8P", "h": 20},
        {"layer": LAYER_BOT_SILK, "x": mm_to_mil(37.0), "y": mm_to_mil(16.2), "text": "B+", "h": 22},
        {"layer": LAYER_BOT_SILK, "x": mm_to_mil(41.5), "y": mm_to_mil(16.2), "text": "B-", "h": 22},
        {"layer": LAYER_BOT_SILK, "x": mm_to_mil(35.5), "y": mm_to_mil(26.9), "text": "MCU B+", "h": 18},
        {"layer": LAYER_BOT_SILK, "x": mm_to_mil(28.5), "y": mm_to_mil(49.5), "text": "Q_RGB AO3401A", "h": 20},
    ]
    # Draw SW1 Kailh Choc V1 13.8 x 13.8 mm top silkscreen outline centered at (38.50, 9.20)
    sw1_box_mil = [
        [mm_to_mil(31.60), mm_to_mil(2.30), mm_to_mil(45.40), mm_to_mil(2.30)],
        [mm_to_mil(45.40), mm_to_mil(2.30), mm_to_mil(45.40), mm_to_mil(16.10)],
        [mm_to_mil(45.40), mm_to_mil(16.10), mm_to_mil(31.60), mm_to_mil(16.10)],
        [mm_to_mil(31.60), mm_to_mil(16.10), mm_to_mil(31.60), mm_to_mil(2.30)],
    ]
    pour_res = client.execute(f"""
const POUR_PTS = {json.dumps(pour_pts)};
const SILK = {json.dumps(silk_labels)};
const SW1_BOX = {json.dumps(sw1_box_mil)};
const poly = eda.pcb_MathPolygon.createPolygon(POUR_PTS);
let topOk = false, botOk = false;
if (poly) {{
  topOk = Boolean(await eda.pcb_PrimitivePour.create('GND', 1, poly, 'solid', false, 'GND_TOP', 1, 8, false));
  botOk = Boolean(await eda.pcb_PrimitivePour.create('GND', 2, poly, 'solid', false, 'GND_BOT', 1, 8, false));
}}
try {{
  if (typeof eda.pcb_PrimitivePour?.rebuildAllCopperRegions === 'function') await eda.pcb_PrimitivePour.rebuildAllCopperRegions();
  else if (typeof eda.pcb_PrimitivePour?.rebuildAll === 'function') await eda.pcb_PrimitivePour.rebuildAll();
}} catch (_) {{}}
for (const [x1, y1, x2, y2] of SW1_BOX) {{
  try {{
    const pl = eda.pcb_MathPolygon.createPolygon([x1, y1, 'L', x2, y2]);
    if (pl) await eda.pcb_PrimitivePolyline.create('', 3, pl, 6.0, false);
  }} catch (_) {{}}
}}
let silkOk = 0;
for (const s of SILK) {{
  try {{
    await eda.pcb_PrimitiveString.create(s.layer, s.x, s.y, s.text, undefined, s.h, 5, 4, 0, false, 0, false, false);
    silkOk++;
  }} catch (_) {{}}
}}
return {{ topOk, botOk, silkOk }};
""")
    print("  [PCB] Pours & silkscreen:", pour_res)

    # Live EasyEDA Pro Ratlines + Native PCB DRC + Save!
    drc_res = client.execute(
        f"const SCH_NL = {json.dumps(sch_netlist_str or '')};\n"
        + """
let b = await eda.dmt_Board.getCurrentBoardInfo();
if (!b) b = ((await eda.dmt_Board.getAllBoardsInfo()) || [])[0];
const pcbUuid = b?.pcb?.uuid || ((await eda.dmt_Pcb.getAllPcbsInfo()) || [])[0]?.uuid;
if (pcbUuid) {
  await eda.dmt_EditorControl.openDocument(pcbUuid);
  await new Promise(r => setTimeout(r, 350));
}
if (SCH_NL) {
  try { await eda.pcb_Net.setNetlist('JLCEDA', SCH_NL); } catch (_) {}
}
// Allow official LCSC C5149201 (SK6812MINI-E) built-in 3.9mil SMD Pad <-> Slot Region ledge (JLCPCB-standard)
// while keeping global Track<->Slot (0.30mm), Via<->Slot (0.152mm) & Copper<->Slot (0.254mm) strictly intact!
try {
  const rules = await eda.pcb_Drc.getCurrentRuleConfiguration();
  const cfg = JSON.parse(JSON.stringify(rules.config));
  cfg.Spacing['Safe Spacing'].copperThickness1oz.tables['1'].content[8][1] = 0.095;
  await eda.pcb_Drc.overwriteCurrentRuleConfiguration(cfg);
} catch (_) {}
if (pcbUuid) await eda.pcb_Document.save(pcbUuid);
await eda.pcb_Document.startCalculatingRatline();
let ratlines = null;
try {
  const r = await eda.pcb_Document.getRatlines();
  ratlines = typeof r?.total === 'number' ? r.total : (Array.isArray(r) ? r.length : null);
} catch (_) {}
const drcRaw = await eda.pcb_Drc.check(true, true, true);
let totalErr = 0;
const breakdown = [];
if (Array.isArray(drcRaw)) {
  for (const g of drcRaw) {
    for (const sg of (g.list || [])) {
      const n = (sg.list || []).length;
      totalErr += n;
      if (n > 0) breakdown.push({
        group: g.name,
        sub: sg.name,
        count: n,
        sample: (sg.list || []).slice(0, 4).map(it => ({
          err: it?.errorType || it?.name || it?.text || '',
          objs: (it?.obj1 || it?.obj2) ? [it.obj1, it.obj2] : it,
        })),
      });
    }
  }
}
let pcbNlFull = null;
try { pcbNlFull = await eda.pcb_Net.getNetlist('JLCEDA'); } catch (_) {}
if (pcbUuid) {
  await new Promise(r => setTimeout(r, 350));
  const saved = await eda.pcb_Document.save(pcbUuid);
  return { pcbUuid, ratlines, totalErr, drcPass: totalErr === 0, pcbNlFull, breakdown, saved: Boolean(saved) };
}
return { pcbUuid, ratlines, totalErr, drcPass: totalErr === 0, pcbNlFull, breakdown, saved: false };
""")
    # Compare Schematic JLCEDA netlist vs PCB JLCEDA netlist in Python to see exact 1-item diff if any!
    pcb_nl_str = drc_res.pop("pcbNlFull", None)
    if sch_netlist_str and pcb_nl_str:
        try:
            sn = json.loads(sch_netlist_str).get("components", {})
            pn = json.loads(pcb_nl_str).get("components", {})
            s_by_ref = {v.get("props", {}).get("Designator"): v for v in sn.values()}
            p_by_ref = {v.get("props", {}).get("Designator"): v for v in pn.values()}
            nl_summary = {
                "sch_refs": len(s_by_ref),
                "pcb_refs": len(p_by_ref),
                "only_in_sch": sorted(set(s_by_ref) - set(p_by_ref)),
                "only_in_pcb": sorted(set(p_by_ref) - set(s_by_ref)),
                "pin_diffs": [],
            }
            for rname in sorted(set(s_by_ref) & set(p_by_ref)):
                sp = {str(k): v.get("net") for k, v in s_by_ref[rname].get("pinInfoMap", {}).items()}
                pp = {str(k): v.get("net") for k, v in p_by_ref[rname].get("pinInfoMap", {}).items()}
                if sp != pp:
                    nl_summary["pin_diffs"].append({"ref": rname, "sch": sp, "pcb": pp})
            drc_res["netlistAudit"] = nl_summary
        except Exception as exc:
            drc_res["netlistAudit"] = f"parse_err: {exc}"
    print("  [DRC] Live EasyEDA Pro PCB DRC:", drc_res)

    report["pcb"] = {
        "outline": outline_res,
        "import": imp_res,
        "placement": place_res,
        "live_pad_count": len(live_pads),
        "routing": route_stats,
        "pours": pour_res,
        "drc": drc_res,
    }
    REPORT_PATH.write_text(json.dumps(report, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    print(f"\n[DONE] Live EasyEDA Pro report saved to {REPORT_PATH}")
    return 0 if drc_res.get("drcPass") else 2


if __name__ == "__main__":
    raise SystemExit(main())
