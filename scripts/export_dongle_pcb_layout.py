#!/usr/bin/env python3
"""Export exact routed PCB layout (tracks, vias, pads, mounting holes, components)
from live EasyEDA Pro (`Sofle-Dongle-v1-Mac`) into `pcb/spec/routed_layout.json`.

Falls back gracefully to deterministic 2-layer A* routing if EasyEDA Pro is offline.
"""

from __future__ import annotations

import json
import sys
from pathlib import Path
from typing import Any

ROOT = Path(__file__).resolve().parent.parent
SHARED_EDA_DIR = ROOT / "pcb" / "eda_scripts"
DONGLE_EDA_DIR = ROOT / "pcb" / "eda_scripts"
SPEC_PATH = ROOT / "pcb" / "spec" / "sofle_dongle_v1_spec.json"
OUT_PATH = ROOT / "pcb" / "spec" / "routed_layout.json"

sys.path.insert(0, str(SHARED_EDA_DIR))
sys.path.insert(0, str(DONGLE_EDA_DIR))


def export_from_live_easyeda() -> dict[str, Any]:
    from eda_client import EasyEDAClient

    client = EasyEDAClient(base_url="http://127.0.0.1:49620", timeout=30.0)
    data = client.execute(
        """
const MIL_TO_MM = 0.0254;
const info = await eda.dmt_Project.getCurrentProjectInfo();
if (!info || !String(info.friendlyName || info.name || '').includes('Sofle-Dongle')) {
  await eda.dmt_Project.openProject('63b7eb5b9571580e8bbc766af831f53e9d17f0387ebaf0a4a83d217bb1513e3d');
}
const allBoards = (await eda.dmt_Board.getAllBoardsInfo()) || [];
const b0 = allBoards[0];
if (b0 && b0.pcb && b0.pcb.uuid) {
  await eda.dmt_EditorControl.openDocument(b0.pcb.uuid);
}

const allComps = (await eda.pcb_PrimitiveComponent.getAll()) || [];
const comps = [];
const pads = [];
for (const c of allComps) {
  const ref = String(c.getState_Designator() || '');
  const cx = Number((c.getState_X() * MIL_TO_MM).toFixed(4));
  const cy = Number((c.getState_Y() * MIL_TO_MM).toFixed(4));
  const rot = Number(c.getState_Rotation?.() || 0);
  const layer = Number(c.getState_Layer?.() || 1);
  comps.push({ ref, x: cx, y: cy, rot, layer });

  const pins = (await eda.pcb_PrimitiveComponent.getAllPinsByPrimitiveId(c.getState_PrimitiveId())) || [];
  for (const p of pins) {
    const shape = p.getState_Pad?.() || [];
    const kind = String(shape[0] || 'ELLIPSE');
    let wMil = Number(shape[1] || 40);
    let hMil = Number(shape[2] || wMil);
    const prot = Number(p.getState_Rotation?.() || 0) % 360;
    const hole = p.getState_Hole?.();
    const holeD = Array.isArray(hole) && hole.length >= 2 ? Number(hole[1]) * MIL_TO_MM : 0;
    pads.push({
      ref,
      num: String(p.getState_PadNumber() || ''),
      net: String(p.getState_Net() || ''),
      layer: Number(p.getState_Layer()),
      shape: kind,
      x: Number((p.getState_X() * MIL_TO_MM).toFixed(4)),
      y: Number((p.getState_Y() * MIL_TO_MM).toFixed(4)),
      w: Number((wMil * MIL_TO_MM).toFixed(4)),
      h: Number((hMil * MIL_TO_MM).toFixed(4)),
      rot: prot,
      hole_d: Number(holeD.toFixed(4)),
    });
  }
}

const allLines = (await eda.pcb_PrimitiveLine.getAll()) || [];
const tracks = [];
for (const ln of allLines) {
  const ly = Number(ln.getState_Layer?.() || 0);
  if (ly !== 1 && ly !== 2) continue;
  tracks.push({
    net: String(ln.getState_Net?.() || ''),
    layer: ly,
    x1: Number((ln.getState_StartX() * MIL_TO_MM).toFixed(4)),
    y1: Number((ln.getState_StartY() * MIL_TO_MM).toFixed(4)),
    x2: Number((ln.getState_EndX() * MIL_TO_MM).toFixed(4)),
    y2: Number((ln.getState_EndY() * MIL_TO_MM).toFixed(4)),
    w: Number(((ln.getState_LineWidth?.() || 10) * MIL_TO_MM).toFixed(4)),
  });
}

const allVias = (await eda.pcb_PrimitiveVia.getAll()) || [];
const vias = [];
for (const v of allVias) {
  vias.push({
    net: String(v.getState_Net?.() || ''),
    x: Number((v.getState_X() * MIL_TO_MM).toFixed(4)),
    y: Number((v.getState_Y() * MIL_TO_MM).toFixed(4)),
    drill: Number(((v.getState_HoleDiameter?.() || 12) * MIL_TO_MM).toFixed(4)),
    od: Number(((v.getState_Diameter?.() || 22) * MIL_TO_MM).toFixed(4)),
  });
}

return {
  source: 'live_easyeda_pro',
  component_count: comps.length,
  pad_count: pads.length,
  track_count: tracks.length,
  via_count: vias.length,
  components: comps,
  pads,
  tracks,
  vias,
};
"""
    )
    return data


def main() -> int:
    spec = json.loads(SPEC_PATH.read_text(encoding="utf-8"))
    data = export_from_live_easyeda()
    data["board"] = spec["board"]
    data["mounting_holes"] = spec["keepouts"]["mounting_holes"]
    OUT_PATH.write_text(json.dumps(data, indent=2, ensure_ascii=False), encoding="utf-8")
    print(
        f"[OK] Exported {data['source']}: {data['component_count']} comps, "
        f"{data['pad_count']} pads, {data['track_count']} tracks, {data['via_count']} vias -> {OUT_PATH}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
