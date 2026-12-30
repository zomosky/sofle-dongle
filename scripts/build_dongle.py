#!/usr/bin/env python3
"""Export all Sofle-Dongle v1 Mini Macintosh 128K printable STEP/STL parts and ref meshes."""

from __future__ import annotations

import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "src"))

from build123d import export_step, export_stl  # noqa: E402
import trimesh  # noqa: E402

from dongle_case import (  # noqa: E402
    build_battery_shield,
    build_chin_pill,
    build_exp_plug,
    build_floppy_choc_keycap,
    build_light_ring,
    build_mac_back,
    build_mac_back_opaque,
    build_mac_badge_inlay,
    build_mac_front,
    build_mac_front_opaque,
    build_mag_wedge,
    build_petg_lens_0p6mm,
    build_power_slider,
    build_reference_components,
    build_reset_pin,
    build_usbc_funnel,
)
from dongle_config import MacDongleConfig  # noqa: E402


def main() -> None:
    cfg = MacDongleConfig()
    out_dir = ROOT / "out"
    step_dir = out_dir / "step"
    stl_dir = out_dir / "stl"
    comp_dir = out_dir / "components"
    for d in (step_dir, stl_dir, comp_dir):
        d.mkdir(parents=True, exist_ok=True)
        for old in d.glob("*"):
            old.unlink()

    printable = {
        "mac_front": build_mac_front(cfg),
        "mac_back": build_mac_back(cfg),
        "mac_battery_shield": build_battery_shield(cfg),
        "mac_floppy_choc_keycap": build_floppy_choc_keycap(cfg),
        "mac_chin_k23": build_chin_pill(cfg.k23_w, cfg.k23_h, cfg),
        "mac_chin_k4": build_chin_pill(cfg.k4_w, cfg.k4_h, cfg),
        "mac_badge_inlay": build_mac_badge_inlay(cfg),
        "mac_power_slider": build_power_slider(cfg),
        "mac_reset_pin": build_reset_pin(cfg),
        "mac_usbc_funnel": build_usbc_funnel(cfg),
        "mac_mag_wedge": build_mag_wedge(cfg),
        "mac_petg_lens_0p6mm": build_petg_lens_0p6mm(cfg),
        "mac_front_opaque": build_mac_front_opaque(cfg),
        "mac_back_opaque": build_mac_back_opaque(cfg),
        "mac_light_ring": build_light_ring(cfg),
    }
    if cfg.expose_jexp_hatch:
        printable["mac_exp_plug"] = build_exp_plug(cfg)

    manifest = {
        "style": "Mini Apple Macintosh 128K (Translucent Frosted PETG Edition)",
        "outer_dimensions_mm": {
            "width": round(cfg.body_w, 2),
            "depth": round(cfg.total_depth, 2),
            "height": round(cfg.body_z1, 2),
        },
        "printable_parts": {},
    }

    for name, solid in printable.items():
        stp = step_dir / f"{name}.step"
        stl = stl_dir / f"{name}.stl"
        export_step(solid, str(stp))
        export_stl(solid, str(stl), tolerance=0.02, angular_tolerance=0.1)
        # Weld any OCCT seam duplicate vertices so raw STL passes strict unwelded manifold checks too
        m_weld = trimesh.load_mesh(str(stl), process=True)
        m_weld.export(str(stl))
        bb = solid.bounding_box()
        manifest["printable_parts"][name] = {
            "step": str(stp.relative_to(ROOT)),
            "stl": str(stl.relative_to(ROOT)),
            "size_mm": [round(bb.size.X, 2), round(bb.size.Y, 2), round(bb.size.Z, 2)],
        }
        print(f"  [EXPORT] {name:24s} -> {bb.size.X:.2f} x {bb.size.Y:.2f} x {bb.size.Z:.2f} mm")

    refs = build_reference_components(cfg)
    for name, solid in refs.items():
        export_stl(solid, str(comp_dir / f"{name}.stl"), tolerance=0.03, angular_tolerance=0.15)
        print(f"  [REF]    {name}")

    (out_dir / "dongle_manifest.json").write_text(
        json.dumps(manifest, indent=2, ensure_ascii=False) + "\n", encoding="utf-8"
    )
    print(f"[OK] Mini Macintosh 128K CAD exported ({len(printable)} printable parts, {len(refs)} ref meshes).")
    print(f"     Silhouette: {cfg.body_w:.1f} W x {cfg.total_depth:.1f} D x {cfg.body_z1:.1f} H mm")


if __name__ == "__main__":
    main()
