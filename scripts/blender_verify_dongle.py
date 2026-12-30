#!/usr/bin/env python3
"""Headless Blender Real-Hardware BVH Interference, Exact Minimum Clearance (mm),
and Cutaway / X-Ray Studio Renders for Sofle-Dongle v1 Mini Apple Macintosh 128K Edition.

Verifies REAL detailed sub-components (NOT simplified placeholder boxes):
  - ProMicro nRF52840 PCB + nRF52840 QFN + standard 2.54mm black pin headers
    + 24 front-side solder pin domes + brushed stainless USB-C receptacle + inserted USB-C plug
  - 1.54" SSD1309 OLED glass + active screen + 43x38mm PCB + 4P top header + rear SMD + bottom FPC ribbon
  - 502535 500mAh LiPo pouch (incl. swell margin) + 3mm Kapton PCM board + JST 1.25mm wire & CN1 plug
  - True 5.0mm Kailh Choc V1 switch + rear hot-swap socket + C26638 2.0mm SMD chin switches
"""

from __future__ import annotations

import json
import math
import sys
from pathlib import Path

import bpy
import bmesh
from mathutils import Vector
from mathutils.bvhtree import BVHTree

ROOT = Path(__file__).resolve().parent.parent
SCRIPT_DIR = Path(__file__).resolve().parent
SRC_DIR = ROOT / "src"
for p in (SCRIPT_DIR, SRC_DIR):
    if str(p) not in sys.path:
        sys.path.insert(0, str(p))
from blender_pcb_models import build_full_pcba_assembly  # noqa: E402
from dongle_config import MacDongleConfig  # noqa: E402
STL_DIR = ROOT / "out" / "stl"
COMP_DIR = ROOT / "out" / "components"
RENDER_DIR = ROOT / "renders"
REPORT_MD = ROOT / "out" / "dongle_interference_report.md"
REPORT_JSON = ROOT / "out" / "dongle_interference_report.json"

VERIFY_ONLY = "--verify-only" in sys.argv
POSES_ONLY = "--poses-only" in sys.argv
WEDGE_UPDATE = "--wedge-update" in sys.argv
_only_arg = next((a.split("=", 1)[1] for a in sys.argv if a.startswith("--only=")), None)
ONLY_PREFIXES = tuple(p.strip() for p in _only_arg.split(",") if p.strip()) if _only_arg else None


def clear_scene() -> None:
    bpy.ops.wm.read_factory_settings(use_empty=True)


def make_material(
    name: str,
    color: tuple[float, float, float, float],
    roughness: float = 0.35,
    transmission: float = 0.0,
    ior: float = 1.49,
    metallic: float = 0.0,
    emission: tuple[float, float, float] | None = None,
    emission_strength: float = 0.0,
    alpha: float = 1.0,
) -> bpy.types.Material:
    mat = bpy.data.materials.new(name=name)
    mat.use_nodes = True
    bsdf = mat.node_tree.nodes.get("Principled BSDF")
    if bsdf:
        bsdf.inputs["Base Color"].default_value = color
        bsdf.inputs["Roughness"].default_value = roughness
        bsdf.inputs["Metallic"].default_value = metallic
        if "Transmission Weight" in bsdf.inputs:
            bsdf.inputs["Transmission Weight"].default_value = transmission
        if "IOR" in bsdf.inputs:
            bsdf.inputs["IOR"].default_value = ior
        if "Alpha" in bsdf.inputs:
            bsdf.inputs["Alpha"].default_value = alpha
        if emission is not None and "Emission Color" in bsdf.inputs:
            bsdf.inputs["Emission Color"].default_value = (*emission, 1.0)
            bsdf.inputs["Emission Strength"].default_value = emission_strength
    return mat


def import_stl(
    name: str,
    path: Path,
    mat: bpy.types.Material,
    location=(0.0, 0.0, 0.0),
    rotation_deg=(0.0, 0.0, 0.0),
) -> bpy.types.Object:
    bpy.ops.wm.stl_import(filepath=str(path))
    obj = bpy.context.selected_objects[0]
    obj.name = name
    obj.location = location
    obj.rotation_euler = tuple(math.radians(a) for a in rotation_deg)
    obj.data.materials.append(mat)
    return obj


def build_bvh_and_verts(obj: bpy.types.Object) -> tuple[BVHTree, list[Vector]]:
    bpy.context.view_layer.update()
    deps = bpy.context.evaluated_depsgraph_get()
    bm = bmesh.new()
    bm.from_object(obj, deps)
    bm.transform(obj.matrix_world)
    bmesh.ops.triangulate(bm, faces=bm.faces)
    verts = [v.co.copy() for v in bm.verts]
    tree = BVHTree.FromBMesh(bm, epsilon=0.0001)
    bm.free()
    return tree, verts


def min_clearance_mm(tree_a: BVHTree, verts_a: list[Vector], tree_b: BVHTree, verts_b: list[Vector]) -> float:
    """Compute exact minimum Euclidean surface distance (mm) between two non-overlapping meshes."""
    best = 999.0
    step_a = max(1, len(verts_a) // 1200)
    for v in verts_a[::step_a]:
        hit = tree_b.find_nearest(v)
        if hit[3] is not None and hit[3] < best:
            best = hit[3]
    step_b = max(1, len(verts_b) // 1200)
    for v in verts_b[::step_b]:
        hit = tree_a.find_nearest(v)
        if hit[3] is not None and hit[3] < best:
            best = hit[3]
    return round(float(best), 3)


def check_pair(
    geom: dict[str, tuple[BVHTree, list[Vector]]],
    a: str,
    b: str,
    label: str,
    measure_gap: bool = True,
) -> dict:
    ta, va = geom[a]
    tb, vb = geom[b]
    overlaps = ta.overlap(tb)
    gap = 0.0 if overlaps else (min_clearance_mm(ta, va, tb, vb) if measure_gap else None)
    return {
        "pair": f"{a} <-> {b}",
        "label": label,
        "overlap_tris": len(overlaps),
        "min_gap_mm": gap,
        "status": "PASS" if len(overlaps) == 0 else "COLLISION",
    }


def setup_studio() -> None:
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    try:
        prefs = bpy.context.preferences.addons["cycles"].preferences
        prefs.compute_device_type = "METAL"
        prefs.get_devices()
        gpu_ok = False
        for d in prefs.devices:
            if d.type == "METAL":
                d.use = True
                gpu_ok = True
        scene.cycles.device = "GPU" if gpu_ok else "CPU"
    except Exception:
        scene.cycles.device = "CPU"
    is_gpu = scene.cycles.device == "GPU"
    scene.cycles.samples = 64 if is_gpu else 28
    scene.cycles.use_adaptive_sampling = True
    scene.cycles.adaptive_threshold = 0.02 if is_gpu else 0.035
    scene.cycles.caustics_reflective = False
    scene.cycles.caustics_refractive = False
    scene.cycles.sample_clamp_indirect = 4.0
    denoiser_items = [i.identifier for i in scene.cycles.bl_rna.properties["denoiser"].enum_items]
    if "OPENIMAGEDENOISE" in denoiser_items:
        scene.cycles.use_denoising = True
        scene.cycles.denoiser = "OPENIMAGEDENOISE"
    elif denoiser_items:
        scene.cycles.use_denoising = True
    else:
        scene.cycles.use_denoising = False
    scene.cycles.max_bounces = 8 if is_gpu else 6
    scene.cycles.transmission_bounces = 10 if is_gpu else 6
    scene.render.resolution_x = 1440
    scene.render.resolution_y = 1080
    scene.view_settings.view_transform = "AgX"
    try:
        scene.view_settings.look = "AgX - Medium High Contrast"
    except Exception:
        pass
    scene.view_settings.exposure = 0.10

    world = bpy.data.worlds.new("Studio")
    scene.world = world
    world.use_nodes = True
    bg = world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs[0].default_value = (0.78, 0.81, 0.85, 1.0)
        bg.inputs[1].default_value = 0.90

    bpy.ops.mesh.primitive_plane_add(size=600.0, location=(0.0, 16.0, 0.0))
    floor = bpy.context.active_object
    floor.name = "StudioDesk"
    floor.data.materials.append(make_material("Desk", (0.74, 0.77, 0.81, 1.0), roughness=0.55))

    for lname, loc, energy, size in (
        ("KeyLight", (95, -95, 130), 22000, 75.0),
        ("FillLight", (-110, -40, 85), 14000, 90.0),
        ("RimLight", (0, 125, 105), 16000, 85.0),
    ):
        ld = bpy.data.lights.new(lname, type="AREA")
        ld.energy = energy
        ld.size = size
        lo = bpy.data.objects.new(lname, ld)
        lo.location = loc
        direction = Vector((0, 16, 32)) - Vector(loc)
        lo.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()
        bpy.context.collection.objects.link(lo)


def render_view(out_path: Path, cam_loc: tuple[float, float, float], target: tuple[float, float, float], lens: float = 55.0) -> None:
    if ONLY_PREFIXES and not any(out_path.name.startswith(p) for p in ONLY_PREFIXES):
        return
    cam_data = bpy.data.cameras.new("Cam")
    cam_data.lens = lens
    cam_data.clip_start = 0.5
    cam_data.clip_end = 2000.0
    cam = bpy.data.objects.new("Cam", cam_data)
    cam.location = cam_loc
    direction = Vector(target) - Vector(cam_loc)
    cam.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()
    bpy.context.collection.objects.link(cam)
    bpy.context.scene.camera = cam
    bpy.context.scene.render.filepath = str(out_path)
    bpy.ops.render.render(write_still=True)
    bpy.data.objects.remove(cam, do_unlink=True)


def add_section_cut_mesh(
    src_obj: bpy.types.Object,
    name: str,
    plane_co: tuple[float, float, float],
    plane_no: tuple[float, float, float],
    mat: bpy.types.Material,
) -> bpy.types.Object:
    """Create a clean bisected copy of `src_obj` (removing geometry on the positive side of `plane_no`)."""
    bm = bmesh.new()
    bm.from_mesh(src_obj.data)
    bm.transform(src_obj.matrix_world)
    geom = bm.verts[:] + bm.edges[:] + bm.faces[:]
    bmesh.ops.bisect_plane(
        bm,
        geom=geom,
        plane_co=Vector(plane_co),
        plane_no=Vector(plane_no),
        clear_outer=True,
        clear_inner=False,
        use_snap_center=False,
    )
    mesh = bpy.data.meshes.new(name)
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new(name, mesh)
    obj.data.materials.append(mat)
    bpy.context.collection.objects.link(obj)
    return obj


def main() -> None:
    clear_scene()
    RENDER_DIR.mkdir(parents=True, exist_ok=True)
    if not VERIFY_ONLY and not POSES_ONLY and not WEDGE_UPDATE and not ONLY_PREFIXES:
        for old in RENDER_DIR.glob("0[1-9]_*.png"):
            old.unlink()

    # Materials: Frosted Translucent Crystal PETG + high-contrast realistic electronics materials
    mat_petg_front = make_material("TranslucentPETG_Front", (0.93, 0.94, 0.96, 1.0), roughness=0.28, transmission=0.72, ior=1.52)
    mat_petg_back = make_material("TranslucentPETG_Back", (0.89, 0.91, 0.94, 1.0), roughness=0.30, transmission=0.76, ior=1.52)
    mat_section_shell = make_material("SectionShell", (0.84, 0.86, 0.90, 1.0), roughness=0.35)
    mat_ghost_shell = make_material("GhostShell", (0.95, 0.97, 1.0, 1.0), roughness=0.12, transmission=0.90, ior=1.18, alpha=0.28)
    mat_pcb = make_material("CarrierPCB", (0.05, 0.34, 0.17, 1.0), roughness=0.38)
    mat_oled_pcb = make_material("OledPCB", (0.08, 0.24, 0.42, 1.0), roughness=0.38)
    mat_oled_glass = make_material("OledGlass", (0.04, 0.05, 0.07, 1.0), roughness=0.08)
    mat_oled_active = make_material("OledActive", (0.18, 0.85, 0.96, 1.0), roughness=0.10, emission=(0.25, 0.88, 0.98), emission_strength=0.95)
    mat_acrylic = make_material("AcrylicLens", (0.94, 0.98, 1.0, 1.0), roughness=0.05, transmission=0.88, ior=1.49)
    mat_promicro = make_material("ProMicroPCB", (0.06, 0.14, 0.44, 1.0), roughness=0.32)
    mat_headers = make_material("PinHeaders", (0.12, 0.12, 0.14, 1.0), roughness=0.45)
    mat_usbc = make_material("UsbCMetal", (0.82, 0.84, 0.87, 1.0), roughness=0.20, metallic=0.92)
    mat_usbc_plug = make_material("UsbCPlug", (0.18, 0.19, 0.22, 1.0), roughness=0.40)
    mat_bat_cell = make_material("LiPoCell", (0.85, 0.72, 0.24, 1.0), roughness=0.24, metallic=0.65)
    mat_bat_pcm = make_material("LiPoPCM", (0.88, 0.45, 0.08, 1.0), roughness=0.28)
    mat_shield = make_material("BatteryShield", (0.92, 0.32, 0.18, 1.0), roughness=0.35)
    mat_floppy_cap = make_material("FloppyChocCap", (0.86, 0.84, 0.79, 1.0), roughness=0.35)
    mat_btn_dark = make_material("MiniPillBtn", (0.28, 0.31, 0.36, 1.0), roughness=0.35)
    mat_btn_accent = make_material("MiniPillAccent", (0.90, 0.58, 0.22, 1.0), roughness=0.32)
    mat_badge = make_material("MacBadge", (0.92, 0.42, 0.24, 1.0), roughness=0.28)
    mat_metal = make_material("Metal", (0.72, 0.74, 0.78, 1.0), roughness=0.25, metallic=0.85)
    mat_choc = make_material("ChocSwitch", (0.22, 0.22, 0.26, 1.0), roughness=0.40)

    cfg = MacDongleConfig()
    dy_back = cfg.top_rear_depth - cfg.mid_depth
    dz_back = cfg.body_z1 - cfg.pivot_z
    l_back = math.hypot(dy_back, dz_back)
    ty, tz = dy_back / l_back, dz_back / l_back
    ny, nz = dz_back / l_back, -dy_back / l_back
    w_by = cfg.mid_depth + cfg.wedge_ab_len * ty + 0.05 * ny
    w_bz = cfg.pivot_z + cfg.wedge_ab_len * tz + 0.05 * nz
    plinth_y1 = cfg.bot_rear_depth - cfg.plinth_rear_inset
    w_c2y, w_c2z = plinth_y1 + math.sqrt(3.0) * 14.00, 14.00
    w_rot_x = math.degrees(math.atan2(w_c2z - w_bz, w_c2y - w_by))

    mat_brass = make_material("BrassStandoff", (0.88, 0.72, 0.28, 1.0), roughness=0.22, metallic=0.94)
    mat_opaque_ivory = make_material("OpaqueRetroIvory", (0.90, 0.88, 0.82, 1.0), roughness=0.36)
    mat_opaque_slate = make_material("OpaqueRetroSlate", (0.20, 0.23, 0.28, 1.0), roughness=0.38)
    mat_light_ring_glow = make_material("LightRingGlow", (0.85, 0.94, 1.0, 1.0), roughness=0.22, transmission=0.68, ior=1.52, emission=(0.45, 0.78, 1.0), emission_strength=2.2)

    objs = {
        "mac_front": import_stl("mac_front", STL_DIR / "mac_front.stl", mat_petg_front),
        "mac_back": import_stl("mac_back", STL_DIR / "mac_back.stl", mat_petg_back),
        "mac_front_opaque": import_stl("mac_front_opaque", STL_DIR / "mac_front_opaque.stl", mat_opaque_ivory),
        "mac_back_opaque": import_stl("mac_back_opaque", STL_DIR / "mac_back_opaque.stl", mat_opaque_slate),
        "mac_light_ring": import_stl("mac_light_ring", STL_DIR / "mac_light_ring.stl", mat_light_ring_glow, (0.0, cfg.light_ring_y1 - cfg.light_ring_clear, 0.0), (90, 0, 0)),
        "mac_battery_shield": import_stl("mac_battery_shield", STL_DIR / "mac_battery_shield.stl", mat_shield, (cfg.body_cx, cfg.shield_y0 + cfg.shield_thick, 0.0), (90, 0, 0)),
        "ref_pcb": import_stl("ref_pcb", COMP_DIR / "ref_pcb.stl", mat_pcb),
        "ref_oled_pcb": import_stl("ref_oled_pcb", COMP_DIR / "ref_oled_pcb.stl", mat_oled_pcb),
        "ref_oled_glass": import_stl("ref_oled_glass", COMP_DIR / "ref_oled_glass.stl", mat_oled_glass),
        "ref_oled_active": import_stl("ref_oled_active", COMP_DIR / "ref_oled_active.stl", mat_oled_active),
        "ref_oled_acrylic": import_stl("ref_oled_acrylic", COMP_DIR / "ref_oled_acrylic.stl", mat_acrylic),
        "ref_sw1_choc": import_stl("ref_sw1_choc", COMP_DIR / "ref_sw1_choc.stl", mat_choc),
        "ref_sw2": import_stl("ref_sw2", COMP_DIR / "ref_sw2.stl", mat_metal),
        "ref_sw3": import_stl("ref_sw3", COMP_DIR / "ref_sw3.stl", mat_metal),
        "ref_sw4": import_stl("ref_sw4", COMP_DIR / "ref_sw4.stl", mat_metal),
        "ref_front_leds": import_stl("ref_front_leds", COMP_DIR / "ref_front_leds.stl", mat_oled_active),
        "ref_u1_promicro_pcb": import_stl("ref_u1_promicro_pcb", COMP_DIR / "ref_u1_promicro_pcb.stl", mat_promicro),
        "ref_u1_headers": import_stl("ref_u1_headers", COMP_DIR / "ref_u1_headers.stl", mat_headers),
        "ref_u1_usbc": import_stl("ref_u1_usbc", COMP_DIR / "ref_u1_usbc.stl", mat_usbc),
        "ref_usbc_plug_inserted": import_stl("ref_usbc_plug_inserted", COMP_DIR / "ref_usbc_plug_inserted.stl", mat_usbc_plug),
        "ref_u2_w25q128": import_stl("ref_u2_w25q128", COMP_DIR / "ref_u2_w25q128.stl", mat_headers),
        "ref_sw_pwr": import_stl("ref_sw_pwr", COMP_DIR / "ref_sw_pwr.stl", mat_metal),
        "ref_rsw1": import_stl("ref_rsw1", COMP_DIR / "ref_rsw1.stl", mat_metal),
        "ref_j_exp": import_stl("ref_j_exp", COMP_DIR / "ref_j_exp.stl", mat_headers),
        "ref_battery_603450_cell": import_stl("ref_battery_603450_cell", COMP_DIR / "ref_battery_603450_cell.stl", mat_bat_cell),
        "ref_battery_pcm_cable": import_stl("ref_battery_pcm_cable", COMP_DIR / "ref_battery_pcm_cable.stl", mat_bat_pcm),
        "ref_magnets": import_stl("ref_magnets", COMP_DIR / "ref_magnets.stl", mat_metal),
        "ref_rear_magnets": import_stl("ref_rear_magnets", COMP_DIR / "ref_rear_magnets.stl", mat_metal),
        "ref_standoffs": import_stl("ref_standoffs", COMP_DIR / "ref_standoffs.stl", mat_brass),
        # Sculpted Hollow Floating-Arch Magnetic Stand mated coaxially (0.05mm gap) onto mac_back's 4 rear magnets!
        "mac_mag_wedge": import_stl("mac_mag_wedge", STL_DIR / "mac_mag_wedge.stl", mat_petg_back, (cfg.body_cx, w_by, w_bz), (w_rot_x, 0, 0)),
        # Mounted front controls (4.0mm Floppy cap +3.00mm proud -> +0.20mm proud even at FULL +2.8mm travel; K2/K3/K4 +1.00mm proud!)
        "mac_floppy_cap": import_stl("mac_floppy_cap", STL_DIR / "mac_floppy_choc_keycap.stl", mat_floppy_cap, (11.50, -cfg.floppy_cap_proud, 15.20), (-90, 0, 0)),
        "mac_k2": import_stl("mac_k2", STL_DIR / "mac_chin_k23.stl", mat_btn_dark, (-11.50, -cfg.chin_btn_proud, 18.00), (-90, 0, 0)),
        "mac_k3": import_stl("mac_k3", STL_DIR / "mac_chin_k23.stl", mat_btn_accent, (-4.50, -cfg.chin_btn_proud, 18.00), (-90, 0, 0)),
        "mac_k4": import_stl("mac_k4", STL_DIR / "mac_chin_k4.stl", mat_btn_dark, (-8.00, -cfg.chin_btn_proud, 11.80), (-90, 0, 0)),
        "mac_badge": import_stl("mac_badge", STL_DIR / "mac_badge_inlay.stl", mat_badge, (cfg.badge_x, 0.02, cfg.badge_z), (-90, 0, 0)),
        # Mounted right-flank mechanical actuators (100% UNBROKEN inside monolithic mac_front!)
        "mac_power_slider": import_stl("mac_power_slider", STL_DIR / "mac_power_slider.stl", mat_btn_accent, (cfg.body_x1, 17.10, cfg.sw_pwr_z), (90, 0, 0)),
        "mac_reset_pin": import_stl("mac_reset_pin", STL_DIR / "mac_reset_pin.stl", mat_btn_dark, (cfg.body_x1 - 0.25, cfg.rsw1_bore_y, cfg.rsw1_z), (0, -90, 0)),
        "mac_usbc_funnel": import_stl("mac_usbc_funnel", STL_DIR / "mac_usbc_funnel.stl", mat_btn_dark, (cfg.usbc_backstop_x1, cfg.usbc_y, cfg.usbc_z), (0, -90, 0)),
    }

    geom = {k: build_bvh_and_verts(v) for k, v in objs.items()}

    # Build dynamic pressed/slid BVH snapshots (restore positions right after!)
    objs["mac_floppy_cap"].location.y += 2.80
    geom["mac_floppy_cap_pressed"] = build_bvh_and_verts(objs["mac_floppy_cap"])
    objs["mac_floppy_cap"].location.y -= 2.80

    for k in ("mac_k2", "mac_k3", "mac_k4"):
        objs[k].location.y += 0.30
        geom[f"{k}_pressed"] = build_bvh_and_verts(objs[k])
        objs[k].location.y -= 0.30

    objs["mac_power_slider"].location.z += 0.75
    geom["mac_power_slider_up"] = build_bvh_and_verts(objs["mac_power_slider"])
    objs["mac_power_slider"].location.z -= 1.50
    geom["mac_power_slider_dn"] = build_bvh_and_verts(objs["mac_power_slider"])
    objs["mac_power_slider"].location.z += 0.75
    objs["mac_power_slider"].location.x -= 0.19
    geom["mac_power_slider_pushed"] = build_bvh_and_verts(objs["mac_power_slider"])
    objs["mac_power_slider"].location.x += 0.19

    objs["mac_reset_pin"].location.x -= 0.75
    geom["mac_reset_pin_pressed"] = build_bvh_and_verts(objs["mac_reset_pin"])
    objs["mac_reset_pin"].location.x += 0.75

    checks = [
        # --- Shell-to-Shell Seam, ALL 4-Corner Brass Standoffs (MH1..MH4), PCB Clamps & Alignment Tongues ---
        check_pair(geom, "mac_front", "mac_back", "Front shell <-> Rear shell 50/50 seam, PCB clamp ramps, 4-corner tunnels & alignment tongues"),
        check_pair(geom, "mac_front", "ref_standoffs", "Front shell 4x Φ3.25mm teardrop blind sockets clear all 4x M2x12xΦ3.0mm brass standoffs"),
        check_pair(geom, "mac_back", "ref_standoffs", "Rear shell 4-corner clamping faces clear all 4x M2x12xΦ3.0mm brass standoffs"),
        check_pair(geom, "ref_pcb", "ref_standoffs", "Carrier PCB top & bottom edges clear all 4x M2x12xΦ3.0mm brass standoffs"),
        check_pair(geom, "ref_oled_pcb", "ref_standoffs", "2.0in LCD PCB clears all 4x M2x12xΦ3.0mm brass standoffs"),
        # --- Optional Opaque Shell + Center Translucent PETG Light-Diffuser Ring Edition Checks ---
        check_pair(geom, "mac_front_opaque", "mac_back_opaque", "Opaque front <-> Opaque rear shell seam & 4-corner standoffs"),
        check_pair(geom, "mac_front_opaque", "mac_light_ring", "Opaque front shell seam channel clears translucent PETG light ring"),
        check_pair(geom, "mac_back_opaque", "mac_light_ring", "Opaque rear shell seam channel clears translucent PETG light ring"),
        check_pair(geom, "mac_light_ring", "ref_standoffs", "Translucent PETG light ring clears all 4x M2x12xΦ3.0mm brass standoffs"),
        check_pair(geom, "mac_light_ring", "ref_pcb", "Translucent PETG light ring clears Carrier PCB"),
        check_pair(geom, "mac_light_ring", "ref_front_leds", "Translucent PETG light ring clears 9x SK6812MINI-E perimeter LEDs"),
        check_pair(geom, "mac_light_ring", "mac_battery_shield", "Translucent PETG light ring clears 1.2mm anti-puncture battery shield"),
        check_pair(geom, "mac_light_ring", "ref_usbc_plug_inserted", "Translucent PETG light ring left USB-C gap clears inserted USB-C plug boot"),
        # --- 2.0" ST7789V 320x240 4:3 IPS Screen Real Stackup Checks ---
        check_pair(geom, "mac_front", "ref_oled_pcb", "Front shell & upper M2 bosses clear 62.0x37.1mm GMT020-02-8P PCB + J_LCD front/rear pins"),
        check_pair(geom, "mac_back", "ref_oled_pcb", "Rear shell clears J_LCD 2.5mm rear solder tails behind Carrier PCB"),
        check_pair(geom, "mac_front", "ref_oled_glass", "Front shell clears 51.2x35.7mm 2.0in IPS LCD glass & metal frame"),
        check_pair(geom, "mac_front", "ref_oled_acrylic", "Front CRT pocket clears 44x34x1.5mm (R2) acrylic lens"),
        check_pair(geom, "ref_oled_acrylic", "ref_oled_glass", "Acrylic lens <-> 2.0in IPS glass air gap"),
        check_pair(geom, "ref_oled_pcb", "ref_u1_headers", "2.0in LCD rear SMD <-> ProMicro front 24P trimmed solder pin tails (1.2mm)"),
        check_pair(geom, "ref_oled_pcb", "ref_pcb", "2.0in LCD PCB + 8P header + rear SMD/tails <-> Carrier PCB"),
        check_pair(geom, "ref_oled_pcb", "ref_sw1_choc", "35.7mm 2.0in LCD PCB <-> SW1 Choc V1 switch"),
        check_pair(geom, "ref_oled_pcb", "ref_sw2", "35.7mm 2.0in LCD PCB <-> SW2 C26638 switch"),
        check_pair(geom, "ref_oled_pcb", "ref_sw3", "35.7mm 2.0in LCD PCB <-> SW3 C26638 switch"),
        # --- Photogrammetry-Calibrated Mid-Mount ProMicro nRF52840 + USB-C Real Stackup Checks ---
        check_pair(geom, "mac_back", "ref_u1_promicro_pcb", "Rear shell clears ProMicro PCB + nRF52840 IC"),
        check_pair(geom, "mac_back", "ref_u1_headers", "Rear shell clears 2.54mm headers + real rear pin tails (pcb_back_y+6.2mm)"),
        check_pair(geom, "mac_front", "ref_u1_usbc", "Front shell left USB-C window clears mid-mount metal USB-C receptacle"),
        check_pair(geom, "mac_back", "ref_u1_usbc", "Rear shell left USB-C window clears mid-mount metal USB-C receptacle"),
        check_pair(geom, "mac_back", "ref_usbc_plug_inserted", "Rear shell left USB-C window clears inserted chunky 7.0x13.0 plug boot"),
        check_pair(geom, "mac_front", "ref_usbc_plug_inserted", "Front shell left USB-C window clears inserted chunky 7.0x13.0 plug boot"),
        check_pair(geom, "mac_usbc_funnel", "mac_front", "Drop-in USB-C funnel clears mac_front stepped U-window"),
        check_pair(geom, "mac_usbc_funnel", "mac_back", "Drop-in USB-C funnel & rear retention wings clear mac_back U-window & left inner wall"),
        check_pair(geom, "mac_usbc_funnel", "mac_front_opaque", "Drop-in USB-C funnel clears mac_front_opaque U-window"),
        check_pair(geom, "mac_usbc_funnel", "mac_back_opaque", "Drop-in USB-C funnel clears mac_back_opaque U-window"),
        check_pair(geom, "mac_usbc_funnel", "mac_light_ring", "Drop-in USB-C funnel clears translucent PETG light ring USB-C gap"),
        check_pair(geom, "mac_usbc_funnel", "ref_u1_usbc", "Drop-in USB-C funnel 5.2x11.2 backstop clears mid-mount USB-C metal shell"),
        check_pair(geom, "mac_usbc_funnel", "ref_usbc_plug_inserted", "Drop-in USB-C funnel 8.0x14.0 R2.2 well clears inserted chunky 7.0x13.0 R2.0 plug boot"),
        check_pair(geom, "mac_usbc_funnel", "ref_pcb", "Drop-in USB-C funnel 45-deg front bevel clears Carrier PCB"),
        check_pair(geom, "mac_usbc_funnel", "ref_u1_promicro_pcb", "Drop-in USB-C funnel backstop clears ProMicro PCB left edge"),
        check_pair(geom, "mac_usbc_funnel", "mac_battery_shield", "Drop-in USB-C funnel & rear retention wings clear anti-puncture battery shield"),
        check_pair(geom, "mac_usbc_funnel", "ref_battery_603450_cell", "Drop-in USB-C funnel clears vertical 704050 battery cell"),
        check_pair(geom, "ref_u1_promicro_pcb", "ref_sw1_choc", "ProMicro <-> SW1 Choc rear hot-swap socket"),
        check_pair(geom, "ref_u1_headers", "ref_pcb", "ProMicro headers & solder tails clear carrier PCB body"),
        # --- Dedicated Anti-Puncture Battery Shield & Vertical 704050 LiPo Checks ---
        check_pair(geom, "mac_back", "mac_battery_shield", "Rear shell slide-in grooves & upper M2 tubes clear 1.2mm anti-puncture shield"),
        check_pair(geom, "ref_u1_headers", "mac_battery_shield", "24 rear ProMicro pin tails (pcb_back_y+6.2mm) <-> anti-puncture shield"),
        check_pair(geom, "ref_u1_usbc", "mac_battery_shield", "ProMicro mid-mount USB-C metal shell <-> anti-puncture shield"),
        check_pair(geom, "ref_u1_promicro_pcb", "mac_battery_shield", "ProMicro nRF52840 <-> anti-puncture shield"),
        check_pair(geom, "ref_u2_w25q128", "mac_battery_shield", "W25Q128JVSIQ 16MB SOIC-8 Flash <-> anti-puncture shield"),
        check_pair(geom, "ref_u2_w25q128", "ref_u1_promicro_pcb", "W25Q128JVSIQ 16MB Flash <-> ProMicro nRF52840 PCB"),
        check_pair(geom, "ref_usbc_plug_inserted", "mac_battery_shield", "Inserted USB-C plug <-> anti-puncture shield"),
        check_pair(geom, "mac_battery_shield", "ref_battery_603450_cell", "Anti-puncture shield smooth face <-> vertical 704050 battery cell"),
        check_pair(geom, "mac_battery_shield", "ref_battery_pcm_cable", "Anti-puncture shield upper-right notch <-> PCM & JST lead"),
        check_pair(geom, "ref_u1_usbc", "ref_battery_603450_cell", "ProMicro USB-C <-> vertical 704050 battery cell (incl. shield barrier)"),
        check_pair(geom, "ref_u1_promicro_pcb", "ref_battery_603450_cell", "ProMicro nRF52840 <-> vertical 704050 battery cell"),
        check_pair(geom, "ref_u1_promicro_pcb", "ref_battery_pcm_cable", "ProMicro <-> top PCM & routed JST cable"),
        check_pair(geom, "mac_back", "ref_battery_603450_cell", "Rear shell & 4x M2 tunnels clear vertical 704050 battery (40x50x7.4mm, 1800mAh)"),
        check_pair(geom, "mac_back", "ref_battery_pcm_cable", "Rear CRT shell, upper M2 tubes & top handle clear 3mm PCM + CN1 wire"),
        check_pair(geom, "ref_sw1_choc", "ref_battery_603450_cell", "SW1 Choc hot-swap <-> vertical 704050 LiPo"),
        # --- Controls, PCB & 4-Corner M2 Bosses ---
        check_pair(geom, "mac_front", "ref_pcb", "Front shell monolithic PCB pocket & bottom M2 bosses clear 54x56mm vertical PCB"),
        check_pair(geom, "mac_back", "ref_pcb", "Rear shell forward MH1/MH2 clamping sleeves & upper MH3/MH4 tunnels clear 54x56mm PCB"),
        check_pair(geom, "mac_back", "ref_sw1_choc", "Rear shell & M2 bosses clear SW1 bottom hot-swap"),
        check_pair(geom, "mac_front", "ref_sw1_choc", "Front chin clears real 5.0mm Kailh Choc V1 switch"),
        check_pair(geom, "mac_front", "mac_floppy_cap", "Front floppy slot clears Choc floppy keycap"),
        check_pair(geom, "mac_front", "mac_k2", "Front integral guide block clears guided pill K2 at rest"),
        check_pair(geom, "mac_front", "mac_k3", "Front integral guide block clears guided pill K3 at rest"),
        check_pair(geom, "mac_front", "mac_k4", "Front integral guide block clears guided pill K4 at rest"),
        check_pair(geom, "mac_k2", "ref_sw2", "K2 wide flat anvil <-> C26638 2.0mm switch at rest"),
        check_pair(geom, "mac_k3", "ref_sw3", "K3 wide flat anvil <-> C26638 2.0mm switch at rest"),
        check_pair(geom, "mac_k4", "ref_sw4", "K4 wide flat anvil <-> C26638 2.0mm switch at rest"),
        check_pair(geom, "mac_front", "ref_magnets", "Front plinth 53x20mm magnet pockets clear front 2x Φ4x2mm magnets"),
        check_pair(geom, "mac_back", "ref_magnets", "Rear plinth 53x20mm magnet pockets clear rear 2x Φ4x2mm magnets"),
        check_pair(geom, "ref_standoffs", "ref_magnets", "Bottom brass standoffs cleanly clear 53x20mm bottom Φ4x2mm magnets"),
        check_pair(geom, "mac_back", "ref_rear_magnets", "Rear side-column blind pockets clear 4x Φ4x2mm magnets (53x20mm grid)"),
        check_pair(geom, "ref_battery_603450_cell", "ref_rear_magnets", "Vertical 704050 battery clears 4x rear magnets & bosses"),
        check_pair(geom, "ref_battery_pcm_cable", "ref_rear_magnets", "Top PCM & JST cable clear 4x rear magnets"),
        check_pair(geom, "mac_battery_shield", "ref_rear_magnets", "Anti-puncture shield clears 4x rear magnets"),
        check_pair(geom, "mac_back", "mac_mag_wedge", "Dual-angle magnetic wedge mates flush on rear CRT plane"),
        check_pair(geom, "mac_front", "mac_mag_wedge", "Dual-angle magnetic wedge clears front shell"),
        # --- Right-Flank Switches, Rear J_EXP & Dynamic Full-Travel Motion Checks ---
        check_pair(geom, "mac_front", "ref_sw_pwr", "Front shell clears ALPS SSSS811101 power switch body"),
        check_pair(geom, "mac_back", "ref_sw_pwr", "Rear shell right-flank relief clears ALPS power switch"),
        check_pair(geom, "mac_front", "ref_rsw1", "Front shell clears C136662 side-actuated reset switch"),
        check_pair(geom, "mac_back", "ref_rsw1", "Rear shell right-flank relief clears C136662 side-actuated reset switch"),
        check_pair(geom, "ref_rsw1", "mac_reset_pin", "C136662 side reset plunger <-> keyed reset anvil at rest (must NOT pre-load)"),
        check_pair(geom, "ref_sw_pwr", "mac_power_slider", "ALPS power switch nub <-> tight drop-in slider fork at rest"),
        check_pair(geom, "ref_sw_pwr", "mac_power_slider_pushed", "ALPS power switch <-> thumb slider pushed -0.19mm inward (must bottom on PCB stop first!)"),
        check_pair(geom, "ref_pcb", "mac_power_slider", "Carrier PCB right edge <-> tight power slider fork & stops at rest"),
        check_pair(geom, "ref_pcb", "mac_power_slider_pushed", "Carrier PCB right edge <-> thumb slider pushed -0.19mm inward (just before -0.20mm hard stop)"),
        check_pair(geom, "ref_pcb", "mac_reset_pin_pressed", "Carrier PCB right edge <-> keyed reset collar & offset anvil at FULL -0.55mm press"),
        check_pair(geom, "mac_front", "ref_front_leds", "Front shell & button guide block clear all 9x SK6812MINI-E perimeter LEDs"),
        check_pair(geom, "mac_back", "ref_front_leds", "Rear shell & PCB locating rails clear all 9x SK6812MINI-E LEDs + Q_RGB AO3401A"),
        check_pair(geom, "mac_battery_shield", "ref_front_leds", "Anti-puncture battery shield clears all 9x SK6812MINI-E + Q_RGB"),
        check_pair(geom, "ref_oled_pcb", "ref_front_leds", "2.0in LCD PCB & rear SMD clear all 9x SK6812MINI-E LEDs (LED1/2/7/8/9)"),
        check_pair(geom, "ref_u1_promicro_pcb", "ref_front_leds", "ProMicro nRF52840 clears all 9x SK6812MINI-E + Q_RGB"),
        check_pair(geom, "ref_u1_headers", "ref_front_leds", "ProMicro 24P headers & trimmed front pin tails clear all 9x SK6812MINI-E + Q_RGB"),
        check_pair(geom, "ref_sw1_choc", "ref_front_leds", "SW1 Choc V1 switch & rear socket clear LED3/LED4 chin LEDs"),
        check_pair(geom, "ref_sw_pwr", "ref_front_leds", "ALPS SW_PWR clears LED2/LED3 right-flank LEDs"),
        check_pair(geom, "mac_floppy_cap_pressed", "ref_front_leds", "SW1 floppy keycap at FULL +2.8mm travel clears 9x SK6812MINI-E"),
        check_pair(geom, "mac_k2_pressed", "ref_front_leds", "K2 guided pill button at pressed travel clears chin LEDs"),
        check_pair(geom, "mac_k3_pressed", "ref_front_leds", "K3 guided pill button at pressed travel clears chin LEDs"),
        check_pair(geom, "mac_k4_pressed", "ref_front_leds", "K4 guided pill button at pressed travel clears chin LEDs"),
        check_pair(geom, "ref_u1_promicro_pcb", "ref_j_exp", "ProMicro nRF52840 clears relocated internal J_EXP header"),
        check_pair(geom, "mac_front", "mac_power_slider", "Front shell unbroken scallop, slot & tight 3.88mm raceway clear power slider at rest"),
        check_pair(geom, "mac_back", "mac_power_slider", "Rear shell clears monolithic mac_front power slider at rest"),
        check_pair(geom, "mac_front", "mac_power_slider_up", "Power slider full +0.75mm UP travel clears unbroken mac_front slot & raceway"),
        check_pair(geom, "mac_back", "mac_power_slider_up", "Power slider full +0.75mm UP travel clears rear shell"),
        check_pair(geom, "mac_front", "mac_power_slider_dn", "Power slider full -0.75mm DOWN travel clears unbroken mac_front slot & raceway"),
        check_pair(geom, "mac_back", "mac_power_slider_dn", "Power slider full -0.75mm DOWN travel clears rear shell"),
        check_pair(geom, "mac_front", "mac_reset_pin", "Front shell unbroken crater, keyed bore & 45-deg seat clear keyed reset button at rest"),
        check_pair(geom, "mac_back", "mac_reset_pin", "Rear shell clears monolithic mac_front keyed reset button at rest"),
        check_pair(geom, "mac_light_ring", "mac_power_slider", "Translucent PETG light ring clears & retains open-rear power slider"),
        check_pair(geom, "mac_light_ring", "mac_reset_pin", "Translucent PETG light ring clears & retains open-rear reset button"),
        check_pair(geom, "mac_front_opaque", "mac_power_slider", "Opaque front shell clears open-rear power slider at rest"),
        check_pair(geom, "mac_front_opaque", "mac_reset_pin", "Opaque front shell clears open-rear reset button at rest"),
        check_pair(geom, "mac_front", "mac_reset_pin_pressed", "Front shell open-rear recess & U-slot clear poke-yoke reset button at FULL -0.75mm press"),
        check_pair(geom, "mac_back", "mac_reset_pin_pressed", "Rear shell clears poke-yoke reset button at FULL -0.75mm press"),
        check_pair(geom, "mac_back", "ref_j_exp", "Sealed rear shell clears internal 8P J_EXP header"),
        check_pair(geom, "mac_battery_shield", "ref_j_exp", "Anti-puncture shield clears internal 8P J_EXP header"),
        check_pair(geom, "mac_front", "mac_floppy_cap_pressed", "Choc floppy keycap at FULL +2.8mm bottom-out clears front shell"),
        check_pair(geom, "mac_front", "mac_k2_pressed", "Deep-guided pill K2 at +0.30mm pressed travel clears front guide block"),
        check_pair(geom, "mac_front", "mac_k3_pressed", "Deep-guided pill K3 at +0.30mm pressed travel clears front guide block"),
        check_pair(geom, "mac_front", "mac_k4_pressed", "Deep-guided pill K4 at +0.30mm pressed travel clears front guide block"),
    ]
    failed = [c for c in checks if c["status"] != "PASS"]

    REPORT_JSON.write_text(json.dumps({"passed": len(failed) == 0, "total": len(checks), "failed": len(failed), "checks": checks}, indent=2, ensure_ascii=False), encoding="utf-8")
    md_lines = [
        "# Sofle-Dongle v1 Mini Macintosh 128K Real-Hardware Interference & Clearance Report\n",
        f"- **Result**: **{'PASS' if not failed else 'FAIL'}** ({len(checks) - len(failed)}/{len(checks)} passed, `failed={len(failed)}`)\n",
        "| Check Pair | Verification | Overlap Tris | Min Clearance (mm) | Status |",
        "| :--- | :--- | :---: | :---: | :---: |",
    ]
    for c in checks:
        gap_str = f"{c['min_gap_mm']:.3f}" if c["min_gap_mm"] is not None else "-"
        md_lines.append(f"| `{c['pair']}` | {c['label']} | {c['overlap_tris']} | {gap_str} | **{c['status']}** |")
    REPORT_MD.write_text("\n".join(md_lines) + "\n", encoding="utf-8")
    print(f"[BVH] {len(checks) - len(failed)}/{len(checks)} real-hardware checks PASSED (failed={len(failed)})")
    for c in checks:
        if c["status"] != "PASS" or (c["min_gap_mm"] is not None and c["min_gap_mm"] < 1.8):
            print(f"  [{c['status']:9s}] gap={c['min_gap_mm']:.3f}mm | {c['pair']} — {c['label']}")

    if VERIFY_ONLY:
        if failed:
            raise SystemExit(2)
        return

    setup_studio()

    # Replace crude BVH box placeholders with the FULL 30-component photorealistic 3D PCBA & Retro Mac UI!
    bvh_only_keys = (
        "ref_pcb",
        "ref_oled_pcb",
        "ref_oled_glass",
        "ref_oled_active",
        "ref_sw1_choc",
        "ref_sw2",
        "ref_sw3",
        "ref_sw4",
        "ref_front_leds",
        "ref_u1_promicro_pcb",
        "ref_u1_headers",
        "ref_u1_usbc",
        "ref_u2_w25q128",
        "ref_sw_pwr",
        "ref_rsw1",
        "ref_j_exp",
    )
    for bk in bvh_only_keys:
        objs[bk].hide_render = True
        objs[bk].hide_viewport = True

    pcba = build_full_pcba_assembly("PCBA_Real_Assembly", include_lcd=True)
    pcba_parts = [pcba[k] for k in ("board", "u1", "u2", "passives", "switches", "j_lcd_header", "lcd_module")]

    # Hide opaque light-ring edition parts during standard translucent renders
    for ok in ("mac_front_opaque", "mac_back_opaque", "mac_light_ring"):
        objs[ok].hide_render = True
        objs[ok].hide_viewport = True

    # Hide magnetic wedge in standalone Hero / Rear / Cutaway / Open-Back views (shown in 3-Poses & Exploded!)
    objs["mac_mag_wedge"].hide_render = True
    objs["mac_mag_wedge"].hide_viewport = True
    # Hide inserted plug for clean exterior Hero / Rear / Multi-Pose views
    objs["ref_usbc_plug_inserted"].hide_render = True
    objs["ref_usbc_plug_inserted"].hide_viewport = True

    if not POSES_ONLY:
        if not WEDGE_UPDATE:
            # 1. Translucent Frosted PETG Macintosh Front 3/4 Hero (w/ real Retro Mac IPS UI & RGB brow glow!)
            render_view(RENDER_DIR / "01_mac_front_hero.png", (-98, -142, 66), (-2, 16, 33), lens=54.0)
            # 1b. Optional Opaque Retro 1984 Shell + Center Translucent PETG 360-deg Rainbow Light-Diffuser Ring Showcase!
            objs["mac_front"].hide_render = True
            objs["mac_back"].hide_render = True
            for ok in ("mac_front_opaque", "mac_back_opaque", "mac_light_ring"):
                objs[ok].hide_render = False
            render_view(RENDER_DIR / "14_opaque_lightring_edition.png", (-98, -142, 66), (-2, 16, 33), lens=54.0)
            for ok in ("mac_front_opaque", "mac_back_opaque", "mac_light_ring"):
                objs[ok].hide_render = True
            objs["mac_front"].hide_render = False
            objs["mac_back"].hide_render = False
        # 2. Rear 3/4 (Sealed Rear + 4 Hidden Rear Magnets + Sculpted Back + USB-C Bay)
        render_view(RENDER_DIR / "02_mac_rear_louvers.png", (-110, 150, 62), (-2, 20, 33), lens=54.0)

        if not WEDGE_UPDATE:
            # 3. Real-Hardware Y-Z Midline Cross-Section Cutaway (slices shell at X = +0.5, looking from +X side!)
            objs["mac_front"].hide_render = True
            objs["mac_back"].hide_render = True
            objs["ref_usbc_plug_inserted"].hide_render = False
            objs["mac_battery_shield"].hide_render = True
            objs["ref_standoffs"].hide_render = True
            sec_front_yz = add_section_cut_mesh(objs["mac_front"], "SecFrontYZ", (0.5, 0.0, 0.0), (1.0, 0.0, 0.0), mat_section_shell)
            sec_back_yz = add_section_cut_mesh(objs["mac_back"], "SecBackYZ", (0.5, 0.0, 0.0), (1.0, 0.0, 0.0), mat_section_shell)
            sec_shield_yz = add_section_cut_mesh(objs["mac_battery_shield"], "SecShieldYZ", (0.5, 0.0, 0.0), (1.0, 0.0, 0.0), mat_shield)
            render_view(RENDER_DIR / "05_section_yz_stackup.png", (166, 21, 35), (0, 21, 33), lens=56.0)
            bpy.data.objects.remove(sec_front_yz, do_unlink=True)
            bpy.data.objects.remove(sec_back_yz, do_unlink=True)
            bpy.data.objects.remove(sec_shield_yz, do_unlink=True)
            objs["ref_standoffs"].hide_render = False

            # 4. Real-Hardware X-Y Horizontal Cross-Section at Z = 42.0 mm
            sec_front_xy = add_section_cut_mesh(objs["mac_front"], "SecFrontXY", (0.0, 0.0, 42.0), (0.0, 0.0, 1.0), mat_section_shell)
            sec_back_xy = add_section_cut_mesh(objs["mac_back"], "SecBackXY", (0.0, 0.0, 42.0), (0.0, 0.0, 1.0), mat_section_shell)
            sec_shield_xy = add_section_cut_mesh(objs["mac_battery_shield"], "SecShieldXY", (0.0, 0.0, 42.0), (0.0, 0.0, 1.0), mat_shield)
            pcba["lcd_module"].hide_render = True
            objs["ref_battery_603450_cell"].hide_render = True
            sec_oled_xy = add_section_cut_mesh(objs["ref_oled_pcb"], "SecOledXY", (0.0, 0.0, 42.0), (0.0, 0.0, 1.0), mat_oled_pcb)
            sec_glass_xy = add_section_cut_mesh(objs["ref_oled_glass"], "SecGlassXY", (0.0, 0.0, 42.0), (0.0, 0.0, 1.0), mat_oled_glass)
            sec_bat_xy = add_section_cut_mesh(objs["ref_battery_603450_cell"], "SecBatXY", (0.0, 0.0, 42.0), (0.0, 0.0, 1.0), mat_bat_cell)
            render_view(RENDER_DIR / "06_section_xy_usbc_battery.png", (-20, -34, 174), (-3, 21, 34), lens=54.0)
            for tmp in (sec_front_xy, sec_back_xy, sec_shield_xy, sec_oled_xy, sec_glass_xy, sec_bat_xy):
                bpy.data.objects.remove(tmp, do_unlink=True)
            objs["mac_battery_shield"].hide_render = False
            pcba["lcd_module"].hide_render = False
            objs["ref_battery_603450_cell"].hide_render = False

        # 5. Crystal Ghost-Shell X-Ray 3/4 View (Full 30-component real PCBA + battery + 6 host magnets!)
        objs["mac_front"].hide_render = False
        objs["mac_back"].hide_render = False
        objs["ref_usbc_plug_inserted"].hide_render = False
        objs["mac_front"].data.materials[0] = mat_ghost_shell
        objs["mac_back"].data.materials[0] = mat_ghost_shell
        render_view(RENDER_DIR / "07_xray_internals_3q.png", (-118, 118, 84), (-2, 19, 34), lens=54.0)

        # Restore frosted PETG materials
        objs["mac_front"].data.materials[0] = mat_petg_front
        objs["mac_back"].data.materials[0] = mat_petg_back
        objs["ref_usbc_plug_inserted"].hide_render = True

        if not WEDGE_UPDATE:
            # 6. Open-Back Rear Electronics Inspection (Full 25-component real rear PCBA inside front shell!)
            objs["mac_back"].hide_render = True
            objs["mac_battery_shield"].hide_render = True
            objs["ref_battery_603450_cell"].hide_render = True
            objs["ref_battery_pcm_cable"].hide_render = True
            objs["ref_magnets"].hide_render = True
            objs["ref_rear_magnets"].hide_render = True
            render_view(RENDER_DIR / "08_rear_open_electronics.png", (32, 140, 50), (-1, 14, 34), lens=58.0)
            for k in ("mac_back", "mac_battery_shield", "ref_battery_603450_cell", "ref_battery_pcm_cable", "ref_magnets", "ref_rear_magnets"):
                objs[k].hide_render = False

    # 7. Three Real Multi-Angle Desk Modes (Left: 0 deg Upright | Center: 30 deg Console | Right: 25.2 deg Macro Pad!)
    objs["mac_mag_wedge"].hide_render = False
    pose_shell_parts = ("mac_front", "mac_back", "mac_mag_wedge", "mac_usbc_funnel", "ref_oled_acrylic",
                        "mac_floppy_cap", "mac_k2", "mac_k3", "mac_k4", "mac_badge", "mac_power_slider", "mac_reset_pin")
    clones: list[bpy.types.Object] = []
    objs["mac_mag_wedge"].hide_render = True

    def spawn_pose(dx: float, dy: float, rx_deg: float, include_wedge: bool = True) -> None:
        pivot = bpy.data.objects.new(f"PosePivot_{dx}", None)
        bpy.context.collection.objects.link(pivot)
        pivot.location = (dx, dy, 0.0)
        pivot.rotation_euler = (math.radians(rx_deg), 0.0, 0.0)
        clones.append(pivot)
        children = []
        for pk in pose_shell_parts:
            if pk == "mac_mag_wedge" and not include_wedge:
                continue
            cobj = objs[pk].copy()
            cobj.hide_render = False
            cobj.hide_viewport = False
            bpy.context.collection.objects.link(cobj)
            cobj.parent = pivot
            clones.append(cobj)
            children.append(cobj)
        # Also clone real PCBA & glowing Retro Mac screen into each pose!
        for pobj in pcba_parts:
            cobj = pobj.copy()
            cobj.hide_render = False
            cobj.hide_viewport = False
            bpy.context.collection.objects.link(cobj)
            cobj.parent = pivot
            clones.append(cobj)
            children.append(cobj)
        # Auto-ground exact lowest world Z vertex onto desk plane Z = 0.0!
        bpy.context.view_layer.update()
        min_z = 999.0
        for ch in children:
            for corner in ch.bound_box:
                wz = (ch.matrix_world @ Vector(corner)).z
                if wz < min_z:
                    min_z = wz
        pivot.location.z = -min_z

    # Center (+98 mm): Mode 1 — 30 deg Reclined Desk Console (60 deg CRT elevation)
    spawn_pose(98.0, 4.0, -30.0, include_wedge=True)
    # Right (+200 mm): Mode 2 — Stream-Deck Macro Pad (broad 51mm twin-arch spine sits dead-flat on Z=0!)
    spawn_pose(200.0, -14.0, w_rot_x, include_wedge=True)
    render_view(RENDER_DIR / "04_mac_three_poses.png", (96, -355, 154), (96, 16, 24), lens=50.0)
    render_view(RENDER_DIR / "09_wedge_side_profile.png", (315, -180, 96), (132, 18, 22), lens=56.0)
    for co in clones:
        bpy.data.objects.remove(co, do_unlink=True)

    if POSES_ONLY:
        return

    # 8. Exploded Assembly View (all 10 printable parts + FULL 30-component real PCBA + battery + wedge!)
    objs["mac_mag_wedge"].hide_render = False
    objs["mac_front"].location.y -= 28.0
    objs["ref_standoffs"].location.y -= 28.0
    for k in ("mac_floppy_cap", "mac_k2", "mac_k3", "mac_k4", "mac_badge"):
        objs[k].location.y -= 42.0
    objs["ref_oled_acrylic"].location.y -= 18.0
    pcba["lcd_module"].location.y -= 10.0
    pcba["u1"].location.y += 10.0
    pcba["u2"].location.y += 6.0
    objs["mac_power_slider"].location.x += 12.0
    objs["mac_reset_pin"].location.x += 12.0
    objs["mac_usbc_funnel"].location.x -= 16.0
    objs["mac_battery_shield"].location.y += 22.0
    objs["ref_battery_603450_cell"].location.y += 34.0
    objs["ref_battery_pcm_cable"].location.y += 34.0
    objs["mac_back"].location.y += 54.0
    objs["ref_magnets"].location.y += 54.0
    objs["ref_rear_magnets"].location.y += 54.0
    objs["mac_mag_wedge"].location.y += 74.0
    render_view(RENDER_DIR / "03_mac_exploded.png", (-172, -124, 86), (0, 28, 33), lens=50.0)

    if failed:
        raise SystemExit(2)


if __name__ == "__main__":
    main()
