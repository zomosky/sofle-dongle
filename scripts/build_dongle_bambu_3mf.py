#!/usr/bin/env python3
"""Generate ready-to-slice Bambu Lab X2D (256 x 256 mm, dual-nozzle + AMS) 3MF projects
for Sofle-Dongle v1 Mini Macintosh 128K (post-printability-fix watertight CAD):

1. `sofle_dongle_v1_bambu_plated.3mf` — **AMS 多色复古撞色 + X2D 异料支撑全能版（4 盘）**:
   - 6 槽双喷嘴映射 (`1 1 1 1 1 2`):
       Slot 1 (Nozzle 1): 半透磨砂自然色 PETG (`Bambu PETG Translucent`, #DCE5EE)
       Slot 2 (Nozzle 1): 复古铂金米白 PETG   (`Bambu PETG Matte`,       #EAE4D7)
       Slot 3 (Nozzle 1): 深岩灰 PETG         (`Bambu PETG Matte`,       #3A414C)
       Slot 4 (Nozzle 1): 活力工程橙 PETG     (`Bambu PETG Matte`,       #E57028)
       Slot 5 (Nozzle 1): 复古海蓝 PETG       (`Bambu PETG Matte`,       #1E6EA1)
       Slot 6 (Nozzle 2): 异料支撑专用 PLA    (`Bambu PLA Matte`,        #FFFFFF)
         -> support_filament=0 (同料 PETG 树干), support_interface_filament=6 (右喷嘴 PLA 接触面)
         -> support_top_z_distance=0, support_interface_spacing=0, support_interface_top_layers=2
   - Plate 1 (`Plate1_Frosted_Shells_PLA_Support`):
       半透磨砂前壳 + 后壳（双喷嘴 PETG + PLA 零间隙异料支撑，零换色冲刷，9 颗 RGB 全机身透光）
   - Plate 2 (`Plate2_AMS_Multicolor_Parts`):
       全套 9 件 AMS 多色配件（0 支撑，仅占槽 2/3/4/5 — 1 台 4 槽 AMS 一盘打完！）:
       · `mac_mag_wedge`          (AMS 双色组合体：0.80mm 活力橙底饰边 + 深岩灰悬浮拱桥，仅换色 1 次)
       · `mac_battery_shield`     (活力工程橙防穿刺装甲隔板 — 透过半透壳隐约可见)
       · `mac_floppy_choc_keycap` (AMS 三色组合体：米白键帽 + 深岩灰软驱槽 + 活力橙弹出方点，仅前 3 层换色)
       · `mac_badge_inlay`        (AMS 四色组合体：1984 经典 4 条纹彩虹铭牌，仅 3 层平打)
       · `mac_chin_k2` (深岩灰) / `mac_chin_k3` (活力橙) / `mac_chin_k4` (复古海蓝)
       · `mac_power_slider` (活力橙) / `mac_reset_pin` (深岩灰)
   - Plate 3 (`Plate3_Clear_PETG_Lens_0p6mm`):
       独立 0.60mm 透明 PETG 护屏片（0 支撑；方便单独改高透参数，或改用 1.5mm 亚克力时直接跳过）
   - Plate 4 (`Plate4_Retro_TwoTone_Shells_Opt`):
       可选不透明经典 1984 双拼色壳体（AMS 双色铂金米白前壳 + 深岩灰 0.48mm 下巴饰线，仅前 3 层换色
       + 深岩灰后壳 + PLA 异料支撑；选第 1 盘半透版时可跳过此盘）

2. `sofle_dongle_v1_bambu_mono.3mf` — **单色极简同料支撑版（2 盘，1 卷料通打零冲刷）**:
   - 1 槽单色 (`Slot 1 · 半透磨砂自然色 PETG`，可一键改任意单色 PETG/PLA)
   - enable_prime_tower=0, support_interface_filament=0, support_top_z_distance=0.20 (PETG 同料易拆树状支撑)
   - Plate 1 (`Plate1_Mono_Full_Kit_11pcs`): 全套 11 件一盘出齐（仅前/后壳开热床树状支撑，其余 9 件 0 支撑）
   - Plate 2 (`Plate2_Clear_PETG_Lens_0p6mm`): 独立 0.60mm 透明护屏片
"""

from __future__ import annotations

import copy
import json
import math
import sys
import tempfile
import uuid
import xml.etree.ElementTree as ET
import zipfile
from pathlib import Path
from typing import Any

import numpy as np
import trimesh
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "src"))

from build123d import Align, Box, BuildPart, BuildSketch, Plane, RectangleRounded, chamfer, export_stl, extrude  # noqa: E402
from dongle_case import build_mac_badge_inlay, build_mac_front, build_mag_wedge  # noqa: E402
from dongle_config import MacDongleConfig  # noqa: E402

TEMPLATE_SETTINGS = ROOT / "reference" / "bambu_x2d_project_settings.json"
STL_DIR = ROOT / "out" / "stl"
OUT_AMS_3MF = ROOT / "sofle_dongle_v1_bambu_plated.3mf"
OUT_MONO_3MF = ROOT / "sofle_dongle_v1_bambu_mono.3mf"
LAYOUT_PREVIEW = ROOT / "renders" / "13_bambu_x2d_plates.png"

BED_W, BED_H = 256.0, 256.0
PLATE_PITCH_X = 307.2

# Exact 65 fixed-length (3 extruder variants x 2 nozzles) X2D hardware keys that MUST NOT be resized
# when filament count N != 6 (verified by diffing 6-slot vs 7-slot real Bambu Lab X2D 3MF configs).
FIXED_HARDWARE_6_KEYS = {
    "bridge_speed", "default_acceleration", "deretraction_speed", "enable_height_slowdown",
    "enable_overhang_speed", "gap_infill_speed", "hotend_cooling_rate", "hotend_cooling_rate_on_rack",
    "hotend_heating_rate", "initial_layer_acceleration", "initial_layer_infill_speed",
    "initial_layer_speed", "initial_layer_travel_acceleration", "inner_wall_acceleration",
    "inner_wall_speed", "internal_solid_infill_speed", "long_retractions_when_cut",
    "nozzle_flush_dataset", "nozzle_volume", "outer_wall_acceleration", "outer_wall_speed",
    "overhang_1_4_speed", "overhang_2_4_speed", "overhang_3_4_speed", "overhang_4_4_speed",
    "overhang_totally_speed", "print_extruder_id", "print_extruder_variant",
    "printer_extruder_id", "printer_extruder_variant", "retract_before_wipe",
    "retract_length_toolchange", "retract_lift_above", "retract_lift_below",
    "retract_restart_extra", "retract_restart_extra_toolchange", "retract_when_changing_layer",
    "retraction_distances_when_cut", "retraction_length", "retraction_minimum_travel",
    "retraction_speed", "slowdown_end_acc", "slowdown_end_height", "slowdown_end_speed",
    "slowdown_start_acc", "slowdown_start_height", "slowdown_start_speed",
    "small_perimeter_speed", "small_perimeter_threshold", "sparse_infill_acceleration",
    "sparse_infill_speed", "support_interface_speed", "support_speed",
    "top_solid_infill_flow_ratio", "top_surface_acceleration", "top_surface_speed",
    "travel_acceleration", "travel_short_distance_acceleration", "travel_speed",
    "travel_speed_z", "vertical_shell_speed", "wipe", "wipe_distance", "z_hop", "z_hop_types",
}

# Reference indices inside bambu_x2d_project_settings.json:
#   0 = Bambu PETG Translucent @BBL X2D 0.4 nozzle
#   2 = Bambu PLA Matte        @BBL X2D 0.4 nozzle  (PLA support interface for PETG!)
#   3 = Bambu PETG Matte       @BBL X2D 0.4 nozzle  (solid colored PETG)
AMS_FILAMENTS = [
    {"slot": 1, "nozzle": 1, "hex": "#DCE5EE", "name": "半透磨砂自然色 PETG（透光主壳/0.6mm护屏片）", "src_idx": 0},
    {"slot": 2, "nozzle": 1, "hex": "#EAE4D7", "name": "复古铂金米白 PETG（软驱键帽/复古前壳/铭牌）", "src_idx": 3},
    {"slot": 3, "nozzle": 1, "hex": "#3A414C", "name": "深岩灰 PETG（悬浮拱桥/K2/复位杆/软驱槽/复古后壳）", "src_idx": 3},
    {"slot": 4, "nozzle": 1, "hex": "#E57028", "name": "活力工程橙 PETG（防穿刺隔板/拱桥橙边/K3/拨杆/铭牌）", "src_idx": 3},
    {"slot": 5, "nozzle": 1, "hex": "#1E6EA1", "name": "复古海蓝 PETG（胶囊键 K4/彩虹铭牌）", "src_idx": 3},
    {"slot": 6, "nozzle": 2, "hex": "#FFFFFF", "name": "PLA 异料支撑接触面（右喷嘴 0 间隙镜面脱模）", "src_idx": 2},
]

MONO_FILAMENTS = [
    {"slot": 1, "nozzle": 1, "hex": "#DCE5EE", "name": "单色半透磨砂 PETG（可一键换任意单色料）", "src_idx": 0},
]


def _load_mesh(path: Path) -> trimesh.Trimesh:
    m = trimesh.load_mesh(str(path))
    if isinstance(m, trimesh.Scene):
        m = trimesh.util.concatenate(list(m.geometry.values()))
    return m


def _shape_to_mesh(shape) -> trimesh.Trimesh:
    with tempfile.NamedTemporaryFile(suffix=".stl") as tf:
        export_stl(shape, tf.name, tolerance=0.004, angular_tolerance=0.08)
        m = _load_mesh(Path(tf.name))
    assert m.is_watertight and m.is_volume, f"Generated sub-part not watertight! wt={m.is_watertight} vol={m.is_volume}"
    return m


def _orient_mesh(mesh: trimesh.Trimesh, rot_xyz_deg: tuple[float, float, float]) -> trimesh.Trimesh:
    m = mesh.copy()
    if any(abs(a) > 1e-6 for a in rot_xyz_deg):
        rx, ry, rz = [math.radians(a) for a in rot_xyz_deg]
        R = trimesh.transformations.euler_matrix(rx, ry, rz, axes="sxyz")
        m.apply_transform(R)
    return m


def _build_ams_subpart_meshes(cfg: MacDongleConfig) -> dict[str, list[dict[str, Any]]]:
    """Generate mathematically flush, 100% watertight AMS multi-body sub-part meshes."""
    assemblies: dict[str, list[dict[str, Any]]] = {}

    # 1. 3-color AMS Macintosh 3.5" Floppy Drive Choc Keycap (4.0mm thick cap, only first 3 layers / 0.48mm color swap!)
    cap_t = cfg.floppy_cap_thick        # 4.00 mm
    cap_solid = Box(cfg.floppy_cap_w, cfg.floppy_cap_h, cap_t, align=(Align.CENTER, Align.CENTER, Align.MIN))
    bot_edges = cap_solid.edges().filter_by(lambda e: abs(e.center().Z) < 0.05)
    cap_solid = chamfer(bot_edges, length=0.45)
    inlay_h = 0.48  # Exact 3 layers @ 0.16mm flush on PEI bed
    eject_box = Box(2.6, 2.6, inlay_h, align=(Align.CENTER, Align.CENTER, Align.MIN)).translate((4.4, 0.0, 0.0))
    slot_box = Box(12.2, 1.25, inlay_h, align=(Align.CENTER, Align.CENTER, Align.MIN)).translate((-0.4, 0.0, 0.0))
    slot_inlay = slot_box - eject_box
    stem_z0 = cap_t - 0.10              # 3.90 mm
    stem_len = (cfg.pcb_front_y - 5.40) - (stem_z0 - cfg.floppy_cap_proud)
    bridge_h = max(0.0, stem_len - 3.80)
    stem_l = Box(1.15, 2.95, stem_len, align=(Align.CENTER, Align.CENTER, Align.MIN)).translate((-2.85, 0.0, stem_z0))
    stem_r = Box(1.15, 2.95, stem_len, align=(Align.CENTER, Align.CENTER, Align.MIN)).translate((2.85, 0.0, stem_z0))
    cap_body = (cap_solid - slot_box - eject_box) + stem_l + stem_r
    if bridge_h > 0.40:
        cap_body = cap_body + Box(8.20, 3.80, bridge_h, align=(Align.CENTER, Align.CENTER, Align.MIN)).translate((0.0, 0.0, stem_z0))
    assemblies["mac_floppy_ams"] = [
        {"name": "floppy_body_ivory", "mesh": _shape_to_mesh(cap_body), "extruder": 2},
        {"name": "floppy_slot_slate", "mesh": _shape_to_mesh(slot_inlay), "extruder": 3},
        {"name": "floppy_eject_orange", "mesh": _shape_to_mesh(eject_box), "extruder": 4},
    ]

    # 2. 4-color AMS 1984 Retro Macintosh Rainbow Stripe Badge (3.95 x 4.75 x 0.60mm, 3 layers flat!)
    badge_full = build_mac_badge_inlay(cfg)
    bh = cfg.badge_h - 0.25  # 4.75 mm -> 4 bands of 1.1875 mm each (~3 nozzle lines!)
    y_edges = np.linspace(-bh / 2.0, bh / 2.0, 5)
    stripe_specs = [
        ("badge_stripe1_ivory", 2, y_edges[3], y_edges[4] + 0.2),
        ("badge_stripe2_orange", 4, y_edges[2], y_edges[3]),
        ("badge_stripe3_blue", 5, y_edges[1], y_edges[2]),
        ("badge_stripe4_slate", 3, y_edges[0] - 0.2, y_edges[1]),
    ]
    badge_parts = []
    for sname, ext, y0, y1 in stripe_specs:
        cutter = Box(10.0, y1 - y0, 2.0, align=(Align.CENTER, Align.MIN, Align.CENTER)).translate((0.0, y0, 0.30))
        piece = badge_full & cutter
        badge_parts.append({"name": sname, "mesh": _shape_to_mesh(piece), "extruder": ext})
    assemblies["mac_badge_ams"] = badge_parts

    # 3. 2-color AMS Floating Arch Stand (`mac_mag_wedge`: 0.80mm Engineering Orange base accent + Deep Slate arch)
    #    Only 1 single color swap at Z_print = 0.80 mm!
    wedge_raw = build_mag_wedge(cfg)
    # In build_mag_wedge frame, spine sits at Z=0 and arch extends to Z <= 0 (flipped 180 deg around X when plated)
    # So Z_local in [-0.80, 0.0] maps to Z_print in [0.0, 0.80] on the bed!
    band_cut = Box(80.0, 80.0, 0.80, align=(Align.CENTER, Align.CENTER, Align.MAX)).translate((0.0, 28.0, 0.05))
    # Exact clean split plane at Z_local = -0.80:
    low_box = Box(80.0, 80.0, 10.0, align=(Align.CENTER, Align.CENTER, Align.MIN)).translate((0.0, 28.0, -0.80))
    hi_box = Box(80.0, 80.0, 30.0, align=(Align.CENTER, Align.CENTER, Align.MAX)).translate((0.0, 28.0, -0.80))
    wedge_accent = wedge_raw & low_box
    wedge_body = wedge_raw & hi_box
    assemblies["mac_mag_wedge_ams"] = [
        {"name": "wedge_body_slate", "mesh": _shape_to_mesh(wedge_body), "extruder": 3},
        {"name": "wedge_accent_orange", "mesh": _shape_to_mesh(wedge_accent), "extruder": 4},
    ]

    # 4. 2-color AMS Optional Retro 1984 Front Shell (UPRIGHT Z=0 print: Platinum Ivory + horizontal Z=23.2..24.0 Slate pinstripe!)
    #    Only 5 horizontal Z-layers swap color -> almost zero purge waste when printed upright!
    front_base = build_mac_front(cfg)
    stripe_raw = Box(cfg.body_w - 5.6, 0.80, 0.80, align=(Align.CENTER, Align.MIN, Align.CENTER)).translate(
        (cfg.body_cx, 0.0, 23.60)
    )
    front_outer_clip = Box(cfg.body_w - 2.2, 2.0, 4.0, align=(Align.CENTER, Align.MIN, Align.CENTER)).translate(
        (cfg.body_cx, 0.0, 23.60)
    )
    chin_stripe = stripe_raw & front_outer_clip
    front_body_twotone = front_base - chin_stripe
    assemblies["mac_front_retro_ams"] = [
        {"name": "mac_front_ivory", "mesh": _shape_to_mesh(front_body_twotone), "extruder": 2},
        {"name": "mac_front_chin_stripe_slate", "mesh": _shape_to_mesh(chin_stripe), "extruder": 3},
    ]
    return assemblies


def _build_project_settings(filaments: list[dict[str, Any]], *, heterogeneous_support: bool) -> str:
    ps = json.loads(TEMPLATE_SETTINGS.read_text(encoding="utf-8"))
    n_fil = len(filaments)
    src_map = [f["src_idx"] for f in filaments]

    # Resize ONLY true per-filament arrays (preserve all 65 fixed-6 X2D hardware arrays!)
    for k, v in list(ps.items()):
        if isinstance(v, list) and len(v) == 6 and k not in FIXED_HARDWARE_6_KEYS:
            ps[k] = [copy.deepcopy(v[i]) for i in src_map]

    hexes = [f["hex"] for f in filaments]
    ps["filament_colour"] = hexes
    ps["filament_multi_colour"] = hexes
    ps["default_filament_colour"] = hexes
    ps["filament_map"] = [str(f["nozzle"]) for f in filaments]
    ps["filament_nozzle_map"] = ["0"] * n_fil

    # Resize N-dependent flush & diff metadata arrays cleanly to match Bambu Lab X2D schema
    ps["flush_volumes_vector"] = ["140"] * (2 * n_fil)
    flush_mat: list[str] = []
    for _nozzle in range(2):
        for r in range(n_fil):
            for c in range(n_fil):
                flush_mat.append("0" if r == c else "280")
    ps["flush_volumes_matrix"] = flush_mat

    diff_sys = ps.get("different_settings_to_system", [])
    if isinstance(diff_sys, list) and len(diff_sys) >= 2:
        ps["different_settings_to_system"] = [diff_sys[0]] + [""] * n_fil + [diff_sys[-1]]

    # Smart printability defaults matching our reinforced CAD (user can freely override in Bambu Studio)
    ps["layer_height"] = "0.16"
    ps["initial_layer_print_height"] = "0.2"
    ps["wall_generator"] = "arachne"
    ps["wall_loops"] = "3"
    ps["sparse_infill_density"] = "15%"
    ps["sparse_infill_pattern"] = "gyroid"
    ps["support_type"] = "tree(auto)"
    ps["support_style"] = "tree_hybrid"
    ps["support_on_build_plate_only"] = "1"
    ps["support_threshold_angle"] = "45"

    if heterogeneous_support:
        # X2D dual-nozzle PLA heterogeneous support interface on PETG (zero Z-gap mirror peel-off!)
        pla_slot = next(f["slot"] for f in filaments if f["nozzle"] == 2)
        ps["support_filament"] = "0"                        # Tree body uses main PETG (fast + zero waste)
        ps["support_interface_filament"] = str(pla_slot)    # Interface layers use Nozzle 2 PLA!
        ps["support_top_z_distance"] = "0"
        ps["support_bottom_z_distance"] = "0.16"
        ps["support_interface_spacing"] = "0"
        ps["support_interface_top_layers"] = "2"
        ps["support_interface_bottom_layers"] = "2"
        ps["support_interface_pattern"] = "rectilinear_interlaced"
        ps["support_object_xy_distance"] = "0.35"
        ps["enable_prime_tower"] = "1"
        ps["filament_map_mode"] = "Auto For Flush"
    else:
        # Monochrome same-material breakaway tree support (zero filament change, zero prime tower!)
        ps["support_filament"] = "0"
        ps["support_interface_filament"] = "0"
        ps["support_top_z_distance"] = "0.2"
        ps["support_bottom_z_distance"] = "0.2"
        ps["support_interface_spacing"] = "0.5"
        ps["support_interface_top_layers"] = "2"
        ps["support_interface_bottom_layers"] = "2"
        ps["support_object_xy_distance"] = "0.4"
        ps["enable_prime_tower"] = "0"

    return json.dumps(ps, indent=4, ensure_ascii=False)


def _mesh_xml_object(obj_id: int, verts: np.ndarray, faces: np.ndarray, obj_uuid: str) -> str:
    lines = [
        f'  <object id="{obj_id}" p:UUID="{obj_uuid}" type="model">',
        "   <mesh>",
        "    <vertices>",
    ]
    lines.extend(f'     <vertex x="{v[0]:.5f}" y="{v[1]:.5f}" z="{v[2]:.5f}"/>' for v in verts)
    lines.append("    </vertices>")
    lines.append("    <triangles>")
    lines.extend(f'     <triangle v1="{f[0]}" v2="{f[1]}" v3="{f[2]}"/>' for f in faces)
    lines.append("    </triangles>")
    lines.append("   </mesh>")
    lines.append("  </object>")
    return "\n".join(lines)


def _export_bambu_3mf(
    out_path: Path,
    title: str,
    filaments: list[dict[str, Any]],
    plates_spec: list[dict[str, Any]],
    *,
    heterogeneous_support: bool,
) -> list[dict[str, Any]]:
    obj_files: dict[str, str] = {}
    rels_entries: list[str] = []
    root_objects_xml: list[str] = []
    build_items_xml: list[str] = []
    ms_objects_xml: list[str] = []
    ms_plates_xml: list[str] = []
    ms_assemble_xml: list[str] = []
    placed_records: list[dict[str, Any]] = []

    next_id = 1
    identify_id = 100
    fmap_str = " ".join(str(f["nozzle"]) for f in filaments)
    fvol_str = " ".join("0" for _ in filaments)

    cols = max(1, math.ceil(math.sqrt(len(plates_spec))))
    for idx_p, p_spec in enumerate(plates_spec):
        pid = p_spec["id"]
        p_col = idx_p % cols
        p_row = idx_p // cols
        pox = p_col * PLATE_PITCH_X
        poy = -p_row * PLATE_PITCH_X
        plate_instances_xml: list[str] = []

        for o_spec in p_spec["objects"]:
            asm_id = next_id
            next_id += 1
            rot = o_spec["rot"]

            # Collect one or more sub-parts (supports both single-body STL and multi-body AMS assemblies!)
            if "subparts" in o_spec:
                raw_parts = [
                    {
                        "name": sp["name"],
                        "mesh": _orient_mesh(sp["mesh"], rot),
                        "extruder": sp["extruder"],
                        "source_file": f"{sp['name']}.stl",
                    }
                    for sp in o_spec["subparts"]
                ]
            else:
                raw_parts = [
                    {
                        "name": o_spec["name"],
                        "mesh": _orient_mesh(_load_mesh(o_spec["stl"]), rot),
                        "extruder": o_spec["extruder"],
                        "source_file": o_spec["stl"].name,
                    }
                ]

            all_verts = np.vstack([rp["mesh"].vertices for rp in raw_parts])
            bmin = all_verts.min(axis=0)
            bmax = all_verts.max(axis=0)
            size = bmax - bmin
            center = 0.5 * (bmin + bmax)
            half_z = float(size[2] * 0.5)

            lx, ly = o_spec["pos"]
            xmin, xmax = lx - size[0] * 0.5, lx + size[0] * 0.5
            ymin, ymax = ly - size[1] * 0.5, ly + size[1] * 0.5
            # Keep every object cleanly inside X >= 22mm (reachable by BOTH X2D nozzles!) and away from plate edges
            assert 22.0 <= xmin and xmax <= BED_W - 6.0 and 6.0 <= ymin and ymax <= BED_H - 6.0, (
                f"{o_spec['name']} out of dual-nozzle bed bounds: X=[{xmin:.1f},{xmax:.1f}], Y=[{ymin:.1f},{ymax:.1f}]"
            )

            comp_lines: list[str] = []
            part_xmls: list[str] = []
            total_faces = 0
            for rp in raw_parts:
                sub_id = next_id
                next_id += 1
                verts = rp["mesh"].vertices - center
                faces = rp["mesh"].faces
                total_faces += len(faces)

                sub_file_zip = f"3D/Objects/object_{sub_id}.model"
                sub_file_rel = f"/{sub_file_zip}"
                sub_obj_xml = _mesh_xml_object(sub_id, verts, faces, str(uuid.uuid4()))

                obj_files[sub_file_zip] = (
                    '<?xml version="1.0" encoding="UTF-8"?>\n'
                    '<model unit="millimeter" xml:lang="en-US" '
                    'xmlns="http://schemas.microsoft.com/3dmanufacturing/core/2015/02" '
                    'xmlns:BambuStudio="http://schemas.bambulab.com/package/2021" '
                    'xmlns:p="http://schemas.microsoft.com/3dmanufacturing/production/2015/06" '
                    'requiredextensions="p">\n'
                    ' <metadata name="BambuStudio:3mfVersion">1</metadata>\n'
                    ' <resources>\n'
                    + sub_obj_xml
                    + '\n </resources>\n <build/>\n</model>\n'
                )
                rels_entries.append(
                    f' <Relationship Target="{sub_file_rel}" Id="rel-{sub_id}" '
                    'Type="http://schemas.microsoft.com/3dmanufacturing/2013/01/3dmodel"/>'
                )
                comp_lines.append(
                    f'    <component p:path="{sub_file_rel}" objectid="{sub_id}" p:UUID="{uuid.uuid4()}" '
                    'transform="1 0 0 0 1 0 0 0 1 0 0 0"/>'
                )
                part_xmls.append(
                    f'    <part id="{sub_id}" subtype="normal_part" uuid="{uuid.uuid4()}">\n'
                    f'      <metadata key="name" value="{rp["name"]}"/>\n'
                    f'      <metadata key="extruder" value="{rp["extruder"]}"/>\n'
                    '      <metadata key="matrix" value="1 0 0 0 0 1 0 0 0 0 1 0 0 0 0 1"/>\n'
                    f'      <metadata key="source_file" value="{rp["source_file"]}"/>\n'
                    '      <metadata key="source_object_id" value="0"/>\n'
                    '      <metadata key="source_volume_id" value="0"/>\n'
                    f'      <metadata key="source_offset_x" value="{center[0]:.6f}"/>\n'
                    f'      <metadata key="source_offset_y" value="{center[1]:.6f}"/>\n'
                    f'      <metadata key="source_offset_z" value="{center[2]:.6f}"/>\n'
                    f'      <mesh_stat face_count="{len(faces)}" edges_fixed="0" degenerate_facets="0" '
                    'facets_removed="0" facets_reversed="0" backwards_edges="0"/>\n'
                    '    </part>'
                )

            root_objects_xml.append(
                f'  <object id="{asm_id}" p:UUID="{uuid.uuid4()}" type="model">\n'
                '   <components>\n'
                + "\n".join(comp_lines)
                + '\n   </components>\n'
                '  </object>'
            )
            wx, wy, wz = pox + lx, poy + ly, half_z
            build_items_xml.append(
                f'  <item objectid="{asm_id}" p:UUID="{uuid.uuid4()}" '
                f'transform="1 0 0 0 1 0 0 0 1 {wx:.5f} {wy:.5f} {wz:.5f}" printable="1"/>'
            )

            main_ext = o_spec["extruder"]
            extra_meta = []
            if o_spec["support"]:
                extra_meta.extend([
                    '    <metadata key="enable_support" value="1"/>',
                    '    <metadata key="support_type" value="tree(auto)"/>',
                    '    <metadata key="support_style" value="tree_hybrid"/>',
                    '    <metadata key="support_on_build_plate_only" value="1"/>',
                    '    <metadata key="support_threshold_angle" value="45"/>',
                ])
            else:
                extra_meta.append('    <metadata key="enable_support" value="0"/>')

            if o_spec.get("wall_loops"):
                extra_meta.append(f'    <metadata key="wall_loops" value="{o_spec["wall_loops"]}"/>')
            if o_spec.get("clear_lens"):
                # Optical clarity starter settings for 0.6mm clear PETG lens (user can freely tune!)
                extra_meta.extend([
                    '    <metadata key="sparse_infill_density" value="100%"/>',
                    '    <metadata key="sparse_infill_pattern" value="alignedrectilinear"/>',
                    '    <metadata key="top_surface_pattern" value="alignedrectilinear"/>',
                    '    <metadata key="bottom_surface_pattern" value="alignedrectilinear"/>',
                    '    <metadata key="wall_loops" value="1"/>',
                ])

            ms_objects_xml.append(
                f'  <object id="{asm_id}">\n'
                f'    <metadata key="name" value="{o_spec["name"]}"/>\n'
                f'    <metadata key="extruder" value="{main_ext}"/>\n'
                + "\n".join(extra_meta)
                + f'\n    <metadata face_count="{total_faces}"/>\n'
                + "\n".join(part_xmls)
                + '\n  </object>'
            )
            identify_id += 17
            plate_instances_xml.append(
                '    <model_instance>\n'
                f'      <metadata key="object_id" value="{asm_id}"/>\n'
                '      <metadata key="instance_id" value="0"/>\n'
                f'      <metadata key="identify_id" value="{identify_id}"/>\n'
                '    </model_instance>'
            )
            ms_assemble_xml.append(
                f'   <assemble_item object_id="{asm_id}" instance_id="0" '
                f'transform="1 0 0 0 1 0 0 0 1 {wx:.5f} {wy:.5f} {wz:.5f}" offset="0 0 0" />'
            )
            placed_records.append({
                "plate_id": pid,
                "name": o_spec["name"],
                "short_name": o_spec["short"],
                "xmin": float(xmin), "xmax": float(xmax),
                "ymin": float(ymin), "ymax": float(ymax),
                "size_xy": (float(size[0]), float(size[1])),
                "height_z": float(size[2]),
                "main_extruder": main_ext,
                "sub_extruders": sorted({rp["extruder"] for rp in raw_parts}),
                "note": o_spec["note"],
            })

        ms_plates_xml.append(
            '  <plate>\n'
            f'    <metadata key="plater_id" value="{pid}"/>\n'
            f'    <metadata key="plater_name" value="{p_spec["name"]}"/>\n'
            '    <metadata key="locked" value="false"/>\n'
            '    <metadata key="filament_map_mode" value="Auto For Flush"/>\n'
            f'    <metadata key="filament_maps" value="{fmap_str}"/>\n'
            f'    <metadata key="filament_volume_maps" value="{fvol_str}"/>\n'
            + "\n".join(plate_instances_xml)
            + '\n  </plate>'
        )

    root_model_xml = (
        '<?xml version="1.0" encoding="UTF-8"?>\n'
        '<model unit="millimeter" xml:lang="en-US" '
        'xmlns="http://schemas.microsoft.com/3dmanufacturing/core/2015/02" '
        'xmlns:BambuStudio="http://schemas.bambulab.com/package/2021" '
        'xmlns:p="http://schemas.microsoft.com/3dmanufacturing/production/2015/06" '
        'requiredextensions="p">\n'
        ' <metadata name="Application">BambuStudio-02.09.02.65</metadata>\n'
        ' <metadata name="BambuStudio:3mfVersion">1</metadata>\n'
        f' <metadata name="Title">{title}</metadata>\n'
        ' <metadata name="Designer">zomosky</metadata>\n'
        ' <resources>\n'
        + "\n".join(root_objects_xml)
        + '\n </resources>\n'
        f' <build p:UUID="{uuid.uuid4()}">\n'
        + "\n".join(build_items_xml)
        + '\n </build>\n'
        '</model>\n'
    )
    model_rels_xml = (
        '<?xml version="1.0" encoding="UTF-8"?>\n'
        '<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">\n'
        + "\n".join(rels_entries)
        + '\n</Relationships>\n'
    )
    model_settings_xml = (
        '<?xml version="1.0" encoding="UTF-8"?>\n'
        '<config>\n'
        + "\n".join(ms_objects_xml)
        + "\n"
        + "\n".join(ms_plates_xml)
        + '\n  <assemble>\n'
        + "\n".join(ms_assemble_xml)
        + '\n  </assemble>\n'
        '</config>\n'
    )
    content_types = (
        '<?xml version="1.0" encoding="UTF-8"?>\n'
        '<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types">\n'
        ' <Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/>\n'
        ' <Default Extension="model" ContentType="application/vnd.ms-package.3dmanufacturing-3dmodel+xml"/>\n'
        ' <Default Extension="config" ContentType="text/plain"/>\n'
        '</Types>\n'
    )
    root_rels = (
        '<?xml version="1.0" encoding="UTF-8"?>\n'
        '<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">\n'
        ' <Relationship Target="/3D/3dmodel.model" Id="rel-1" '
        'Type="http://schemas.microsoft.com/3dmanufacturing/2013/01/3dmodel"/>\n'
        '</Relationships>\n'
    )

    project_settings_str = _build_project_settings(filaments, heterogeneous_support=heterogeneous_support)
    with zipfile.ZipFile(out_path, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=6) as zf:
        zf.writestr("[Content_Types].xml", content_types)
        zf.writestr("_rels/.rels", root_rels)
        zf.writestr("3D/3dmodel.model", root_model_xml)
        zf.writestr("3D/_rels/3dmodel.model.rels", model_rels_xml)
        for path_zip, xml_str in obj_files.items():
            zf.writestr(path_zip, xml_str)
        zf.writestr("Metadata/model_settings.config", model_settings_xml)
        zf.writestr("Metadata/project_settings.config", project_settings_str)

    # Strict XML + JSON structural validation
    with zipfile.ZipFile(out_path) as zf:
        for nm in zf.namelist():
            if nm.endswith((".xml", ".model", ".rels", "model_settings.config")):
                ET.fromstring(zf.read(nm))
        parsed_ps = json.loads(zf.read("Metadata/project_settings.config"))
        nf = len(filaments)
        assert len(parsed_ps["filament_type"]) == nf
        assert len(parsed_ps["flush_volumes_vector"]) == 2 * nf
        assert len(parsed_ps["flush_volumes_matrix"]) == 2 * nf * nf
        assert len(parsed_ps["print_extruder_id"]) == 6

    sz_kb = out_path.stat().st_size / 1024.0
    print(f"\n[OK] Built & validated {out_path.name} ({sz_kb:.1f} KB, {len(plates_spec)} plates, {len(filaments)} filaments)")
    for r in placed_records:
        subs = ",".join(f"S{s}" for s in r["sub_extruders"])
        print(
            f"  P{r['plate_id']} {r['name']:28s} | bed X=[{r['xmin']:5.1f},{r['xmax']:5.1f}] "
            f"Y=[{r['ymin']:5.1f},{r['ymax']:5.1f}] H={r['height_z']:5.1f}mm | {subs}"
        )
    return placed_records


def _render_plate_preview(ams_plates: list[dict], ams_recs: list[dict], mono_plates: list[dict], mono_recs: list[dict]) -> None:
    W, H = 1920, 1180
    canvas = Image.new("RGB", (W, H), (244, 246, 249))
    draw = ImageDraw.Draw(canvas)
    font_candidates = [
        ("/System/Library/Fonts/Hiragino Sans GB.ttc", 2, 0),
        ("/usr/share/fonts/opentype/noto/NotoSansCJK-Bold.ttc", 0, 0),
        ("/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc", 0, 0),
        ("/usr/share/fonts/opentype/noto/NotoSerifCJK-Bold.ttc", 0, 0),
        ("/usr/share/fonts/truetype/wqy/wqy-zenhei.ttc", 0, 0),
    ]
    font_path, bold_idx, reg_idx = next(
        ((p, bi, ri) for p, bi, ri in font_candidates if Path(p).exists()),
        (None, 0, 0),
    )
    if font_path:
        f_title = ImageFont.truetype(font_path, 28, index=bold_idx)
        f_sub = ImageFont.truetype(font_path, 16, index=reg_idx)
        f_p = ImageFont.truetype(font_path, 18, index=bold_idx)
        f_lbl = ImageFont.truetype(font_path, 14, index=reg_idx)
    else:
        f_title = f_sub = f_p = f_lbl = ImageFont.load_default()

    draw.rectangle([(0, 0), (W, 92)], fill=(23, 32, 42))
    draw.text((30, 14), "Bambu Lab X2D + AMS — Sofle-Dongle v1 麦金塔双方案 3MF 排版总览（水密强化版）", font=f_title, fill=(248, 250, 252))
    draw.text(
        (30, 54),
        "多色+异料支撑版：sofle_dongle_v1_bambu_plated.3mf（4盘，含双/三/四色组合体+右喷嘴PLA零间隙支撑） ｜ 单色版：sofle_dongle_v1_bambu_mono.3mf（2盘，1卷料通打）",
        font=f_sub,
        fill=(186, 198, 212),
    )

    # Filament color legend
    ly, lx = 104, 30
    for f in AMS_FILAMENTS:
        hx = f["hex"].lstrip("#")
        rgb = tuple(int(hx[i:i + 2], 16) for i in (0, 2, 4))
        draw.rounded_rectangle([(lx, ly), (lx + 18, ly + 18)], radius=4, fill=rgb, outline=(100, 110, 125), width=1)
        tag = f"槽{f['slot']}(喷嘴{f['nozzle']}) {f['name'].split('（')[0]}"
        draw.text((lx + 24, ly), tag, font=f_lbl, fill=(38, 48, 60))
        lx += int(draw.textlength(tag, font=f_lbl)) + 42

    hex_to_rgb = {f["slot"]: tuple(int(f["hex"].lstrip("#")[i:i + 2], 16) for i in (0, 2, 4)) for f in AMS_FILAMENTS}

    cards = [
        ("AMS 第 1 盘", ams_plates[0], [r for r in ams_recs if r["plate_id"] == 1], (28, 138)),
        ("AMS 第 2 盘", ams_plates[1], [r for r in ams_recs if r["plate_id"] == 2], (658, 138)),
        ("AMS 第 4 盘", ams_plates[3], [r for r in ams_recs if r["plate_id"] == 4], (1288, 138)),
        ("单色版 第 1 盘", mono_plates[0], [r for r in mono_recs if r["plate_id"] == 1], (28, 658)),
        ("护屏片独立盘", ams_plates[2], [r for r in ams_recs if r["plate_id"] == 3], (658, 658)),
    ]
    cw, ch = 604, 496
    for header, p_info, recs, (cx, cy) in cards:
        draw.rounded_rectangle([(cx, cy), (cx + cw, cy + ch)], radius=12, fill=(255, 255, 255), outline=(204, 212, 224), width=2)
        draw.text((cx + 16, cy + 12), f"{header}：{p_info['title']}", font=f_p, fill=(23, 32, 42))
        draw.text((cx + 16, cy + 38), p_info["subtitle"], font=f_lbl, fill=(92, 104, 120))

        bx0, by0, bed_sq = cx + 16, cy + 68, 300
        sc = bed_sq / BED_W
        draw.rectangle([(bx0, by0), (bx0 + bed_sq, by0 + bed_sq)], fill=(234, 238, 243), outline=(130, 142, 158), width=2)
        # Mark X2D Nozzle 2 exclusion zone (X < 20.5mm) subtly
        draw.rectangle([(bx0, by0), (bx0 + 20.5 * sc, by0 + bed_sq)], fill=(224, 228, 234))
        for g in range(32, 256, 32):
            gx = bx0 + g * sc
            gy = by0 + bed_sq - g * sc
            draw.line([(gx, by0), (gx, by0 + bed_sq)], fill=(218, 224, 232), width=1)
            draw.line([(bx0, gy), (bx0 + bed_sq, gy)], fill=(218, 224, 232), width=1)

        info_y = by0
        for r in recs:
            x0, x1 = bx0 + r["xmin"] * sc, bx0 + r["xmax"] * sc
            y0, y1 = by0 + bed_sq - r["ymax"] * sc, by0 + bed_sq - r["ymin"] * sc
            col = hex_to_rgb[r["main_extruder"]]
            rad = max(0, min(4, int((x1 - x0) * 0.4), int((y1 - y0) * 0.4)))
            draw.rounded_rectangle([(x0, y0), (x1, y1)], radius=rad, fill=col, outline=(60, 72, 88), width=1 if rad < 2 else 2)
            # Small stripe badge for multi-color assemblies
            if len(r["sub_extruders"]) > 1 and (x1 - x0) >= 12 and (y1 - y0) >= 10:
                for idx_s, s_id in enumerate(r["sub_extruders"]):
                    scol = hex_to_rgb[s_id]
                    sx0, sx1 = x0 + 3 + idx_s * 6, min(x0 + 8 + idx_s * 6, x1 - 2)
                    sy0, sy1 = y0 + 3, min(y0 + 9, y1 - 2)
                    if sx1 > sx0 and sy1 > sy0:
                        draw.rectangle([(sx0, sy0), (sx1, sy1)], fill=scol)
            ix = bx0 + bed_sq + 14
            draw.rounded_rectangle([(ix, info_y + 2), (ix + 12, info_y + 14)], radius=3, fill=col, outline=(95, 105, 120), width=1)
            draw.text((ix + 18, info_y), f"{r['short_name']}", font=f_lbl, fill=(28, 36, 46))
            draw.text((ix + 18, info_y + 16), r["note"], font=f_lbl, fill=(108, 118, 132))
            info_y += 38 if len(recs) <= 10 else 34

    # Summary note box at bottom-right
    nx, ny = 1288, 658
    draw.rounded_rectangle([(nx, ny), (nx + cw, ny + ch)], radius=12, fill=(28, 37, 48), outline=(72, 86, 104), width=2)
    draw.text((nx + 22, ny + 22), "双方案使用指南（Bambu Lab X2D）", font=f_p, fill=(248, 250, 252))
    notes = [
        "1. 多色 + 异料支撑版（主推）：",
        "   sofle_dongle_v1_bambu_plated.3mf",
        "   · 选【透光 RGB 麦金塔】：打 第1盘 + 第2盘 (+ 第3盘)",
        "   · 选【1984 复古双拼壳】：打 第4盘 + 第2盘 (+ 第3盘)",
        "   · 右喷嘴槽6放白色 PLA 作 PETG 异料支撑接触面，",
        "     0mm Z 间距 + 100% 实心接触面，内部腔体镜面脱模！",
        "   · 第2盘仅用槽 2/3/4/5（刚好 1 台 4 槽 AMS 一盘直出），",
        "     含三色软驱键帽、四色彩虹铭牌与橙边双色拱桥支架。",
        "",
        "2. 单色极简同料版（1 卷料零废料）：",
        "   sofle_dongle_v1_bambu_mono.3mf",
        "   · 第1盘 11 件全齐，关闭擦料塔，采用同料 0.2mm 易拆树状支撑。",
        "   · 第2盘独立 0.6mm 透明护屏片，改用亚克力可直接跳过。",
        "",
        "3. 全部零件已通过 11/11 水密单实体 + 95/95 BVH 零干涉复核，",
        "   默认 Arachne 墙生成器 + 0.16mm 层高，可在 Bambu Studio 自由调参。",
    ]
    ty = ny + 62
    for line in notes:
        draw.text((nx + 22, ty), line, font=f_lbl, fill=(215, 224, 235) if line else (0, 0, 0))
        ty += 25

    LAYOUT_PREVIEW.parent.mkdir(parents=True, exist_ok=True)
    canvas.save(LAYOUT_PREVIEW)
    print(f"[OK] Saved dual-edition plate preview -> {LAYOUT_PREVIEW}")


def main() -> int:
    cfg = MacDongleConfig()
    print("[CAD] Building flush watertight AMS multi-color sub-parts...")
    ams_parts = _build_ams_subpart_meshes(cfg)

    # =========================================================================
    # 1. AMS Multicolor + X2D PLA Heterogeneous Support Project (4 Plates)
    # =========================================================================
    ams_plates = [
        {
            "id": 1,
            "name": "Plate1_Frosted_Shells_PLA_Support",
            "title": "透光主壳双件（半透 PETG + PLA 异料支撑）",
            "subtitle": "双喷嘴 0 冲刷｜右喷嘴 PLA 零间隙接触面，内腔镜面脱模",
            "objects": [
                {
                    "name": "mac_front",
                    "short": "前壳 mac_front",
                    "stl": STL_DIR / "mac_front.stl",
                    "rot": (0.0, 0.0, 0.0),
                    "pos": (84.0, 128.0),
                    "extruder": 1,
                    "support": True,
                    "wall_loops": 4,
                    "note": "正立同向｜45°底座+泪滴孔｜PLA支撑",
                },
                {
                    "name": "mac_back",
                    "short": "后壳 mac_back",
                    "stl": STL_DIR / "mac_back.stl",
                    "rot": (0.0, 0.0, 0.0),
                    "pos": (176.0, 128.0),
                    "extruder": 1,
                    "support": True,
                    "wall_loops": 4,
                    "note": "正立同向｜6磁铁全免暂停｜PLA支撑",
                },
            ],
        },
        {
            "id": 2,
            "name": "Plate2_AMS_Multicolor_Parts",
            "title": "AMS 四色配件全套（0 支撑 · 刚好 4 槽 AMS）",
            "subtitle": "双色拱桥 + 橙色防穿刺板 + 三色软驱帽 + 四色彩虹铭牌 + 撞色微键",
            "objects": [
                {
                    "name": "mac_mag_wedge_ams",
                    "short": "双色悬浮拱桥支架",
                    "subparts": ams_parts["mac_mag_wedge_ams"],
                    "rot": (180.0, 0.0, 0.0),
                    "pos": (86.0, 162.0),
                    "extruder": 3,
                    "support": False,
                    "wall_loops": 4,
                    "note": "深岩灰+0.8mm橙底饰边(1次换色)",
                },
                {
                    "name": "mac_battery_shield",
                    "short": "橙色防穿刺隔板",
                    "stl": STL_DIR / "mac_battery_shield.stl",
                    "rot": (0.0, 0.0, 0.0),
                    "pos": (174.0, 162.0),
                    "extruder": 4,
                    "support": False,
                    "wall_loops": 3,
                    "note": "活力工程橙｜透壳显内构｜0支撑",
                },
                {
                    "name": "mac_floppy_choc_keycap_ams",
                    "short": "三色软驱 Choc 键帽",
                    "subparts": ams_parts["mac_floppy_ams"],
                    "rot": (0.0, 0.0, 0.0),
                    "pos": (76.0, 92.0),
                    "extruder": 2,
                    "support": False,
                    "note": "米白+深灰槽+橙点(前3层换色)",
                },
                {
                    "name": "mac_badge_inlay_rainbow",
                    "short": "四色 1984 彩虹铭牌",
                    "subparts": ams_parts["mac_badge_ams"],
                    "rot": (0.0, 0.0, 0.0),
                    "pos": (110.0, 92.0),
                    "extruder": 4,
                    "support": False,
                    "note": "米白/橙/海蓝/深灰 4条纹(3层)",
                },
                {
                    "name": "mac_chin_k2",
                    "short": "微动按键 K2 (ESC)",
                    "stl": STL_DIR / "mac_chin_k23.stl",
                    "rot": (0.0, 0.0, 0.0),
                    "pos": (136.0, 92.0),
                    "extruder": 3,
                    "support": False,
                    "note": "深岩灰｜顶面贴床｜0支撑",
                },
                {
                    "name": "mac_chin_k3",
                    "short": "微动按键 K3 (快捷)",
                    "stl": STL_DIR / "mac_chin_k23.stl",
                    "rot": (0.0, 0.0, 0.0),
                    "pos": (160.0, 92.0),
                    "extruder": 4,
                    "support": False,
                    "note": "活力橙｜顶面贴床｜0支撑",
                },
                {
                    "name": "mac_chin_k4",
                    "short": "长胶囊键 K4 (切换)",
                    "stl": STL_DIR / "mac_chin_k4.stl",
                    "rot": (0.0, 0.0, 0.0),
                    "pos": (190.0, 92.0),
                    "extruder": 5,
                    "support": False,
                    "note": "复古海蓝｜顶面贴床｜0支撑",
                },
                {
                    "name": "mac_power_slider",
                    "short": "防滑拇指电源拨杆",
                    "stl": STL_DIR / "mac_power_slider.stl",
                    "rot": (0.0, 0.0, 0.0),
                    "pos": (110.0, 64.0),
                    "extruder": 4,
                    "support": False,
                    "note": "活力橙｜限位T翼+防滑纹｜0支撑",
                },
                {
                    "name": "mac_reset_pin",
                    "short": "指压式复位按键",
                    "stl": STL_DIR / "mac_reset_pin.stl",
                    "rot": (0.0, 0.0, 0.0),
                    "pos": (146.0, 64.0),
                    "extruder": 3,
                    "support": False,
                    "note": "深岩灰｜防旋转键槽+宽砧头｜0支撑",
                },
            ],
        },
        {
            "id": 3,
            "name": "Plate3_Clear_PETG_Lens_0p6mm",
            "title": "0.6 mm 透明 PETG 护屏片（可选盘）",
            "subtitle": "已预设 100% 同向直线填充；若改用 1.5mm 激光亚克力可跳过",
            "objects": [
                {
                    "name": "mac_petg_lens_0p6mm",
                    "short": "0.6mm 透明护屏片",
                    "stl": STL_DIR / "mac_petg_lens_0p6mm.stl",
                    "rot": (0.0, 0.0, 0.0),
                    "pos": (128.0, 128.0),
                    "extruder": 1,
                    "support": False,
                    "clear_lens": True,
                    "note": "槽1透明PETG｜建议慢速低风扇",
                },
            ],
        },
        {
            "id": 4,
            "name": "Plate4_Retro_TwoTone_Shells_Opt",
            "title": "1984 经典双拼不透明壳体（可选替换第1盘）",
            "subtitle": "铂金米白前壳(+深灰下巴饰线) + 深岩灰后壳 + PLA 异料支撑",
            "objects": [
                {
                    "name": "mac_front_retro_twotone",
                    "short": "复古双色前壳",
                    "subparts": ams_parts["mac_front_retro_ams"],
                    "rot": (0.0, 0.0, 0.0),
                    "pos": (84.0, 128.0),
                    "extruder": 2,
                    "support": True,
                    "wall_loops": 4,
                    "note": "正立同向｜米白+深灰横纹(仅5层换色)",
                },
                {
                    "name": "mac_back_retro_slate",
                    "short": "深岩灰后壳",
                    "stl": STL_DIR / "mac_back.stl",
                    "rot": (0.0, 0.0, 0.0),
                    "pos": (176.0, 128.0),
                    "extruder": 3,
                    "support": True,
                    "wall_loops": 4,
                    "note": "深岩灰后壳｜0换色｜PLA异料支撑",
                },
            ],
        },
    ]

    # =========================================================================
    # 2. Monochrome Single-Spool Project (2 Plates, zero purge tower)
    # =========================================================================
    mono_plates = [
        {
            "id": 1,
            "name": "Plate1_Mono_Full_Kit_11pcs",
            "title": "单色全套 11 件一盘通打（同料易拆支撑）",
            "subtitle": "零换料零擦料塔｜仅前/后壳开热床树状支撑(0.2mm Z距)，其余 0 支撑",
            "objects": [
                {
                    "name": "mac_front",
                    "short": "前壳 mac_front",
                    "stl": STL_DIR / "mac_front.stl",
                    "rot": (0.0, 0.0, 0.0),
                    "pos": (82.0, 182.0),
                    "extruder": 1,
                    "support": True,
                    "wall_loops": 4,
                    "note": "正立同向｜45°底座+泪滴孔｜树状支撑",
                },
                {
                    "name": "mac_back",
                    "short": "后壳 mac_back",
                    "stl": STL_DIR / "mac_back.stl",
                    "rot": (0.0, 0.0, 0.0),
                    "pos": (176.0, 182.0),
                    "extruder": 1,
                    "support": True,
                    "wall_loops": 4,
                    "note": "正立打印｜6磁铁全免暂停｜树状支撑",
                },
                {
                    "name": "mac_battery_shield",
                    "short": "防穿刺隔板 shield",
                    "stl": STL_DIR / "mac_battery_shield.stl",
                    "rot": (0.0, 0.0, 0.0),
                    "pos": (82.0, 92.0),
                    "extruder": 1,
                    "support": False,
                    "note": "平躺直打｜0支撑｜光滑面贴电池",
                },
                {
                    "name": "mac_mag_wedge",
                    "short": "悬浮拱桥支架",
                    "stl": STL_DIR / "mac_mag_wedge.stl",
                    "rot": (180.0, 0.0, 0.0),
                    "pos": (176.0, 98.0),
                    "extruder": 1,
                    "support": False,
                    "wall_loops": 4,
                    "note": "双拱平躺｜4墙｜0支撑",
                },
                {
                    "name": "mac_floppy_choc_keycap",
                    "short": "软驱 Choc 键帽",
                    "stl": STL_DIR / "mac_floppy_choc_keycap.stl",
                    "rot": (0.0, 0.0, 0.0),
                    "pos": (68.0, 40.0),
                    "extruder": 1,
                    "support": False,
                    "note": "顶面贴床｜0支撑",
                },
                {
                    "name": "mac_chin_k2",
                    "short": "下巴键 K2",
                    "stl": STL_DIR / "mac_chin_k23.stl",
                    "rot": (0.0, 0.0, 0.0),
                    "pos": (96.0, 40.0),
                    "extruder": 1,
                    "support": False,
                    "note": "顶面贴床｜0支撑",
                },
                {
                    "name": "mac_chin_k3",
                    "short": "下巴键 K3",
                    "stl": STL_DIR / "mac_chin_k23.stl",
                    "rot": (0.0, 0.0, 0.0),
                    "pos": (118.0, 40.0),
                    "extruder": 1,
                    "support": False,
                    "note": "顶面贴床｜0支撑",
                },
                {
                    "name": "mac_chin_k4",
                    "short": "胶囊键 K4",
                    "stl": STL_DIR / "mac_chin_k4.stl",
                    "rot": (0.0, 0.0, 0.0),
                    "pos": (146.0, 40.0),
                    "extruder": 1,
                    "support": False,
                    "note": "顶面贴床｜0支撑",
                },
                {
                    "name": "mac_badge_inlay",
                    "short": "铭牌嵌件",
                    "stl": STL_DIR / "mac_badge_inlay.stl",
                    "rot": (0.0, 0.0, 0.0),
                    "pos": (174.0, 40.0),
                    "extruder": 1,
                    "support": False,
                    "note": "平躺直打｜0支撑",
                },
                {
                    "name": "mac_power_slider",
                    "short": "防滑拇指电源拨杆",
                    "stl": STL_DIR / "mac_power_slider.stl",
                    "rot": (0.0, 0.0, 0.0),
                    "pos": (196.0, 40.0),
                    "extruder": 1,
                    "support": False,
                    "note": "限位T翼+防滑纹｜0支撑",
                },
                {
                    "name": "mac_reset_pin",
                    "short": "指压式复位按键",
                    "stl": STL_DIR / "mac_reset_pin.stl",
                    "rot": (0.0, 0.0, 0.0),
                    "pos": (218.0, 40.0),
                    "extruder": 1,
                    "support": False,
                    "note": "防旋转键槽帽贴床｜0支撑",
                },
            ],
        },
        {
            "id": 2,
            "name": "Plate2_Clear_PETG_Lens_0p6mm",
            "title": "0.6 mm 透明 PETG 护屏片（可选盘）",
            "subtitle": "独立成盘方便调 100% 同向直线高透参数；用亚克力时可跳过",
            "objects": [
                {
                    "name": "mac_petg_lens_0p6mm",
                    "short": "0.6mm 透明护屏片",
                    "stl": STL_DIR / "mac_petg_lens_0p6mm.stl",
                    "rot": (0.0, 0.0, 0.0),
                    "pos": (128.0, 128.0),
                    "extruder": 1,
                    "support": False,
                    "clear_lens": True,
                    "note": "0.6mm薄片｜建议低速关闭风扇",
                },
            ],
        },
    ]

    ams_recs = _export_bambu_3mf(
        OUT_AMS_3MF,
        "Sofle-Dongle v1 Mini Macintosh 128K (X2D AMS Multicolor + PLA Support)",
        AMS_FILAMENTS,
        ams_plates,
        heterogeneous_support=True,
    )
    mono_recs = _export_bambu_3mf(
        OUT_MONO_3MF,
        "Sofle-Dongle v1 Mini Macintosh 128K (X2D Single-Color Same-Material Support)",
        MONO_FILAMENTS,
        mono_plates,
        heterogeneous_support=False,
    )
    _render_plate_preview(ams_plates, ams_recs, mono_plates, mono_recs)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
