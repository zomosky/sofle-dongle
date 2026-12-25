#!/usr/bin/env python3
"""Render 1:1 millimeter-registered Blender Cycles orthographic photorealistic
JLC Matte-Black ENIG bare-board photos for Sofle-Dongle v1.

Outputs in `out/textures/`:
  - pcb_black_top_ortho.png  (1620 x 1680 px = exact 30 px/mm for 54.0 x 56.0 mm)
  - pcb_black_bot_ortho.png  (1620 x 1680 px = exact 30 px/mm, rear-viewer flipped L->R)

Coordinate convention (matches `pcb/docs/generate_soldering_guide.py` 100.0%):
  - Top (+Z): x_mm=0 at u=0 (left),  x_mm=54 at u=1620 (right), y_mm=56 at v=0 (top), y_mm=0 at v=1680 (bottom)
  - Bot (-Z): x_mm=54 at u=0 (left), x_mm=0  at u=1620 (right), y_mm=56 at v=0 (top), y_mm=0 at v=1680 (bottom)

Usage:
  /Applications/Blender.app/Contents/MacOS/Blender --background --python scripts/render_real_pcb_ortho.py
"""

from __future__ import annotations

import math
import sys
from pathlib import Path

import bpy
from mathutils import Matrix, Vector

SCRIPT_DIR = Path(__file__).resolve().parent
ROOT = SCRIPT_DIR.parent
TEX_DIR = ROOT / "out" / "textures"
sys.path.insert(0, str(SCRIPT_DIR))

from blender_pcb_models import (  # noqa: E402
    PCB_H,
    PCB_W,
    Y_BOT,
    Y_TOP,
    MatBank,
    build_carrier_pcb_mesh,
    make_pbr_mat,
)

PX_PER_MM = 30
RES_X = int(round(PCB_W * PX_PER_MM))  # 1620
RES_Y = int(round(PCB_H * PX_PER_MM))  # 1680
Z_LIFT = 3.2  # PCB center Z above studio mat (2.4 mm air gap below bottom face for crisp hole depth shadows)


def configure_ortho_cycles(samples: int = 96) -> None:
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

    scene.cycles.samples = samples
    scene.cycles.use_denoising = True
    try:
        scene.cycles.denoiser = "OPENIMAGEDENOISE"
    except Exception:
        pass
    scene.cycles.max_bounces = 8
    scene.cycles.diffuse_bounces = 4
    scene.cycles.glossy_bounces = 4
    scene.cycles.transmission_bounces = 4
    scene.cycles.sample_clamp_indirect = 8.0

    scene.render.resolution_x = RES_X
    scene.render.resolution_y = RES_Y
    scene.render.resolution_percentage = 100
    scene.render.pixel_aspect_x = 1.0
    scene.render.pixel_aspect_y = 1.0
    scene.render.image_settings.file_format = "PNG"
    scene.render.image_settings.color_mode = "RGB"
    scene.render.image_settings.color_depth = "8"
    scene.render.film_transparent = False

    scene.view_settings.view_transform = "AgX"
    try:
        scene.view_settings.look = "AgX - Medium High Contrast"
    except Exception:
        pass
    scene.view_settings.exposure = 0.30


def setup_ortho_macro_studio() -> None:
    scene = bpy.context.scene
    world = bpy.data.worlds.new("OrthoPCBStudio")
    scene.world = world
    world.use_nodes = True
    bg = world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs[0].default_value = (0.22, 0.24, 0.27, 1.0)
        bg.inputs[1].default_value = 0.65

    # Deep matte charcoal studio backdrop mat at z = 0 (visible subtly inside drilled holes & 9 LED cutouts)
    bpy.ops.mesh.primitive_plane_add(size=240.0, location=(0.0, 0.0, 0.0))
    mat_plane = bpy.context.active_object
    mat_plane.name = "OrthoStudioBackdrop"
    mat_plane.data.materials.append(make_pbr_mat("DarkStudioMat", (0.010, 0.012, 0.015, 1.0), roughness=0.90))

    # Studio macro lighting rig tailored for overhead ortho Matte-Black ENIG photography:
    # - OverheadGoldSoftbox (slightly upper-left): makes all 139 metallic ENIG pads sparkle rich warm gold
    #   with a natural studio softbox gradient across the matte-black satin surface
    # - GrazingKeySoftbox (upper-left ~34 deg): rakes across all 598 raised copper traces & hole bevels
    # - GrazingRimSoftbox (lower-right low): crisp cool rim light along opposite trace shoulders & cutout edges
    # - CrossAccentSoftbox (upper-right): catches perpendicular traces & illuminates plated gold PTH barrels
    lights = [
        # (name, loc, target, energy, size_x, size_y, color)
        ("OverheadGoldSoftbox", (-14.0, 18.0, 92.0), (0.0, 0.0, 4.0), 36000.0, 125.0, 125.0, (1.0, 0.985, 0.945)),
        ("GrazingKeySoftbox", (-72.0, 62.0, 52.0), (0.0, 0.0, 4.0), 52000.0, 80.0, 58.0, (1.0, 0.98, 0.92)),
        ("GrazingRimSoftbox", (86.0, -68.0, 34.0), (0.0, 0.0, 4.0), 36000.0, 85.0, 55.0, (0.88, 0.94, 1.0)),
        ("CrossAccentSoftbox", (62.0, 68.0, 62.0), (0.0, 0.0, 4.0), 24000.0, 70.0, 70.0, (0.98, 0.99, 1.0)),
    ]
    for name, loc, target, energy, sx, sy, col in lights:
        ld = bpy.data.lights.new(name, type="AREA")
        ld.shape = "RECTANGLE"
        ld.size = sx
        ld.size_y = sy
        ld.energy = energy
        ld.color = col
        lo = bpy.data.objects.new(name, ld)
        lo.location = loc
        direction = Vector(target) - Vector(loc)
        lo.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()
        lo.visible_camera = False
        bpy.context.collection.objects.link(lo)


def place_bare_pcb_ortho(board: bpy.types.Object, side: str) -> bpy.types.Object:
    """Orient bare carrier PCB centered at (0, 0, Z_LIFT) facing straight +Z with exact 1:1 framing."""
    pivot = bpy.data.objects.new(f"OrthoPivot_{side}", None)
    bpy.context.collection.objects.link(pivot)
    board.parent = pivot

    y_mid = 0.5 * (Y_TOP + Y_BOT)  # 11.60 mm
    board.location = (0.0, -y_mid, -34.0)

    if side == "top":
        # local (-Y_orig) -> +Z_world, local (+Z_orig) -> +Y_world, local (+X_orig) -> +X_world
        # x_mm in [0, 54] -> X_w in [-27, +27]; y_mm in [0, 56] -> Y_w in [-28, +28]
        m_rot = Matrix.Rotation(math.radians(-90.0), 4, "X")
    else:
        # local (+Y_orig) -> +Z_world, local (+Z_orig) -> +Y_world, local (+X_orig) -> -X_world (rear viewer L->R)
        # x_mm=54 -> X_w=-27 (left), x_mm=0 -> X_w=+27 (right); y_mm in [0, 56] -> Y_w in [-28, +28]
        m_rot = Matrix.Rotation(math.radians(180.0), 4, "Z") @ Matrix.Rotation(math.radians(90.0), 4, "X")

    pivot.matrix_world = Matrix.Translation(Vector((0.0, 0.0, Z_LIFT))) @ m_rot
    return pivot


def render_side(side: str, out_path: Path, samples: int = 96) -> None:
    bpy.ops.wm.read_factory_settings(use_empty=True)
    configure_ortho_cycles(samples=samples)
    setup_ortho_macro_studio()

    mats = MatBank()
    board = build_carrier_pcb_mesh(mats, parent=None, include_vias=True)
    place_bare_pcb_ortho(board, side=side)

    # Exact zero-perspective orthographic camera matching 54.0 x 56.0 mm edge-to-edge
    cd = bpy.data.cameras.new(f"OrthoCam_{side}")
    cd.type = "ORTHO"
    cd.sensor_fit = "VERTICAL"
    cd.ortho_scale = PCB_H  # 56.0 mm vertical -> 56.0 * (1620/1680) = 54.000000 mm horizontal!
    cd.shift_x = 0.0
    cd.shift_y = 0.0
    cd.clip_start = 0.1
    cd.clip_end = 500.0

    cam = bpy.data.objects.new(f"OrthoCam_{side}", cd)
    cam.location = (0.0, 0.0, 60.0)
    cam.rotation_euler = (0.0, 0.0, 0.0)  # Looks straight down -Z, +X right, +Y up
    bpy.context.collection.objects.link(cam)
    bpy.context.scene.camera = cam

    bpy.context.scene.render.filepath = str(out_path)
    bpy.ops.render.render(write_still=True)
    print(f"[ORTHO] Rendered {out_path} ({RES_X}x{RES_Y}, side={side}, device={bpy.context.scene.cycles.device})")


def main() -> int:
    TEX_DIR.mkdir(parents=True, exist_ok=True)
    samples = 96
    for arg in sys.argv:
        if arg.startswith("--samples="):
            samples = int(arg.split("=", 1)[1])

    render_side("top", TEX_DIR / "pcb_black_top_ortho.png", samples=samples)
    render_side("bot", TEX_DIR / "pcb_black_bot_ortho.png", samples=samples)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
