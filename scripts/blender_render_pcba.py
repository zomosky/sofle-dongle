#!/usr/bin/env python3
"""Studio-Lit Photorealistic Macro PCBA Renders (Top, Bottom & Dual Showcase) for Sofle-Dongle v1.

Produces:
  - renders/10_pcb_dual_showcase.png  (Angled Front+Rear dual-board studio hero)
  - renders/11_pcb_front_detail.png   (Side-by-side Front Assembled w/ 2.0" IPS UI vs Bare Carrier Top)
  - renders/12_pcb_rear_detail.png    (High-res Rear 25-component full PCBA macro)
"""

from __future__ import annotations

import math
import sys
from pathlib import Path

import bpy
from mathutils import Vector

SCRIPT_DIR = Path(__file__).resolve().parent
ROOT = SCRIPT_DIR.parent
RENDER_DIR = ROOT / "renders"
sys.path.insert(0, str(SCRIPT_DIR))

from blender_pcb_models import build_full_pcba_assembly, make_pbr_mat  # noqa: E402


def configure_cycles(samples: int = 80, res_x: int = 1600, res_y: int = 1200) -> None:
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    # Try Apple Silicon Metal GPU first, fallback gracefully to CPU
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

    scene.cycles.samples = samples
    scene.cycles.use_denoising = True
    try:
        scene.cycles.denoiser = "OPENIMAGEDENOISE"
    except Exception:
        pass
    scene.cycles.max_bounces = 8
    scene.cycles.transmission_bounces = 8
    scene.cycles.glossy_bounces = 4
    scene.render.resolution_x = res_x
    scene.render.resolution_y = res_y
    scene.view_settings.view_transform = "AgX"
    try:
        scene.view_settings.look = "AgX - Medium High Contrast"
    except Exception:
        pass
    scene.view_settings.exposure = 0.15


def setup_macro_studio() -> None:
    scene = bpy.context.scene
    world = bpy.data.worlds.new("MacroStudio")
    scene.world = world
    world.use_nodes = True
    bg = world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs[0].default_value = (0.86, 0.88, 0.91, 1.0)
        bg.inputs[1].default_value = 0.55

    # Clean matte light-slate studio sweep desk
    bpy.ops.mesh.primitive_plane_add(size=800.0, location=(0.0, 0.0, 0.0))
    floor = bpy.context.active_object
    floor.name = "MacroStudioFloor"
    floor.data.materials.append(make_pbr_mat("MacroFloor", (0.78, 0.80, 0.84, 1.0), roughness=0.62))

    # Crisp 3-point photography softboxes + top overhead highlight (makes ENIG gold & solder sparkle!)
    lights = [
        ("KeySoftbox", (85, -95, 130), 28000, 90.0, (1.0, 0.98, 0.95)),
        ("FillSoftbox", (-110, -55, 95), 18000, 110.0, (0.93, 0.97, 1.0)),
        ("RimLight", (15, 110, 95), 22000, 85.0, (1.0, 0.99, 0.97)),
        ("TopGlint", (-10, -10, 145), 14000, 70.0, (1.0, 1.0, 1.0)),
    ]
    for name, loc, energy, size, col in lights:
        ld = bpy.data.lights.new(name, type="AREA")
        ld.energy = energy
        ld.size = size
        ld.color = col
        lo = bpy.data.objects.new(name, ld)
        lo.location = loc
        direction = Vector((0, 0, 18)) - Vector(loc)
        lo.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()
        bpy.context.collection.objects.link(lo)


def render_cam(out_path: Path, loc: tuple[float, float, float], target: tuple[float, float, float], lens: float = 65.0) -> None:
    cd = bpy.data.cameras.new("MacroCam")
    cd.lens = lens
    cd.clip_start = 0.5
    cd.clip_end = 2000.0
    cam = bpy.data.objects.new("MacroCam", cd)
    cam.location = loc
    direction = Vector(target) - Vector(loc)
    cam.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()
    bpy.context.collection.objects.link(cam)
    bpy.context.scene.camera = cam
    bpy.context.scene.render.filepath = str(out_path)
    bpy.ops.render.render(write_still=True)
    bpy.data.objects.remove(cam, do_unlink=True)


def place_board_flat_facing_up(root: bpy.types.Object, side: str, dx: float, dy: float, z_lift: float, tilt_x_deg: float = 0.0, yaw_z_deg: float = 0.0) -> None:
    """Reposition a PCBA assembly (built vertically in X=[-27,27], Y=[9.6,11.2], Z=[6,62])
    so its 'top' (-Y) or 'bot' (+Y) face points upward (+Z) on the studio table, upright (+Z_local -> +Y_world)!
    """
    from mathutils import Matrix

    pivot = bpy.data.objects.new(f"Pivot_{root.name}", None)
    bpy.context.collection.objects.link(pivot)
    root.parent = pivot
    root.location = (0.0, -10.4, -34.0)

    if side == "top":
        # local (-Y) -> +Z (UP), local (+Z) -> +Y (upright), local (+X) -> +X (right)
        m_base = Matrix.Rotation(math.radians(-90.0), 4, "X")
    else:
        # R_z(180) @ R_x(+90): local (+Y) -> +Z (UP), local (+Z) -> +Y (upright), local (+X) -> -X (rear viewer L->R)
        m_base = Matrix.Rotation(math.radians(180.0), 4, "Z") @ Matrix.Rotation(math.radians(90.0), 4, "X")

    m_world = (
        Matrix.Translation(Vector((dx, dy, z_lift)))
        @ Matrix.Rotation(math.radians(yaw_z_deg), 4, "Z")
        @ Matrix.Rotation(math.radians(tilt_x_deg), 4, "X")
        @ m_base
    )
    pivot.matrix_world = m_world


def main() -> int:
    RENDER_DIR.mkdir(parents=True, exist_ok=True)
    skip_11 = "--only-10-12" in sys.argv

    # --- RENDER 12: Rear 25-Component Full PCBA Macro (High-res hero close-up) ---
    bpy.ops.wm.read_factory_settings(use_empty=True)
    configure_cycles(samples=88, res_x=1500, res_y=1500)
    setup_macro_studio()
    pcba_r = build_full_pcba_assembly("PCBA_Rear", include_lcd=True)
    place_board_flat_facing_up(pcba_r["root"], side="bot", dx=0.0, dy=0.0, z_lift=10.0)
    render_cam(RENDER_DIR / "12_pcb_rear_detail.png", (0.0, -26.0, 146.0), (0.0, 0.0, 11.0), lens=66.0)

    if not skip_11:
        # --- RENDER 11: Front Side-by-Side (Left: Assembled w/ 2.0" IPS UI | Right: Bare Carrier Top) ---
        bpy.ops.wm.read_factory_settings(use_empty=True)
        configure_cycles(samples=80, res_x=1800, res_y=1100)
        setup_macro_studio()
        pcba_f1 = build_full_pcba_assembly("PCBA_Front_Full", include_lcd=True)
        place_board_flat_facing_up(pcba_f1["root"], side="top", dx=-32.5, dy=0.0, z_lift=10.5)
        pcba_f2 = build_full_pcba_assembly("PCBA_Front_Bare", include_lcd=False)
        place_board_flat_facing_up(pcba_f2["root"], side="top", dx=+32.5, dy=0.0, z_lift=10.5)
        render_cam(RENDER_DIR / "11_pcb_front_detail.png", (0.0, -36.0, 194.0), (0.0, 0.0, 11.0), lens=56.0)

    # --- RENDER 10: Dual-Side PCBA Studio Showcase (Angled 3/4 macro showing BOTH faces!) ---
    bpy.ops.wm.read_factory_settings(use_empty=True)
    configure_cycles(samples=96, res_x=1800, res_y=1100)
    setup_macro_studio()
    pcba_s1 = build_full_pcba_assembly("PCBA_Show_Top", include_lcd=True)
    place_board_flat_facing_up(pcba_s1["root"], side="top", dx=-33.0, dy=0.0, z_lift=17.0, tilt_x_deg=22.0, yaw_z_deg=11.0)
    pcba_s2 = build_full_pcba_assembly("PCBA_Show_Bot", include_lcd=True)
    place_board_flat_facing_up(pcba_s2["root"], side="bot", dx=+33.0, dy=0.0, z_lift=17.0, tilt_x_deg=22.0, yaw_z_deg=-11.0)
    render_cam(RENDER_DIR / "10_pcb_dual_showcase.png", (0.0, -162.0, 146.0), (0.0, 0.0, 16.0), lens=52.0)

    print("[OK] Rendered 10_pcb_dual_showcase.png, 11_pcb_front_detail.png, 12_pcb_rear_detail.png")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
