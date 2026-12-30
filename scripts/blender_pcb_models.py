#!/usr/bin/env python3
"""Photorealistic 30-Component 3D PCBA & 2.0" ST7789V LCD Builder for Blender Cycles.

Constructs true multi-part, multi-material 3D CAD geometry for EVERY component in
`pcb/spec/sofle_dongle_v1_spec.json` with 4K PBR copper/soldermask/ENIG/silkscreen
maps generated from the live EasyEDA Pro routed layout (`routed_layout.json`):
  - Carrier PCB (54.0 x 56.0 x 1.60 mm, R2.0, FR-4 edge + 4K Top/Bottom PBR textures)
  - U1: ProMicro nRF52840 (matte navy textured PCB, BLE meander antenna, Nordic QFN-73 IC,
        32 MHz crystal can, brushed USB-C receptacle w/ tongue, 2x12 black headers, 24 gold pins,
        48 silver conical solder fillets)
  - U2: Winbond W25Q128JVSIQ (SOIC-8 208mil beveled epoxy + laser marking + 8 S-curved gull-wing leads)
  - J_LCD + 2.0" GMT020-02 ST7789V IPS Module (blue PCB, 8P header, rear SMD, Kapton FPC ribbon,
        metallic frame, obsidian glass, backlit 4:3 Retro Macintosh 128K UI display)
  - SW1: Kailh Choc V1 low-profile switch (smoky top, charcoal base, terracotta dual-bar stem)
         + Rear Kailh CPG135001S30 hot-swap socket (stepped nylon body + 2 silver spring clips)
  - SW2/SW3/SW4: C26638 3x4x2mm SMD tactile switches (ivory base, brushed metal dome lid, black plunger)
  - LED1/LED2: XL-1615RGBC-RF 1615 RGB LEDs (ceramic base, clear lens, emissive cyan/amber glow)
  - R1..R6, R_FL_CS, R_BL1, R_BL2, R_LED_EXP: 10x 0603 SMD resistors (alumina + black film + tin caps + fillets)
  - C1 (0805) + C2/C3/C4 (0603): 4x MLCC ceramic capacitors (tan dielectric + silver caps + fillets)
  - SW_PWR: ALPS SSSS811101 stainless side-slide switch + grooved black actuator + 7 SMD tabs
  - RSW1: TS-1088 side-actuated reset switch + metallic retaining clip + black plunger
  - CN1: A1254WR-S-2P 1.25mm ultra-thin white nylon battery socket + brass pins + anchor tabs
  - J_EXP: 2x4P 2.54mm SMD expansion header (black shroud + 8 gold square pins + SMT feet)
  - JP_BAT_RAW: glossy silver solder-bridged jumper + PAD_BPLUS / PAD_BMINUS ENIG pads

World coordinate convention (matches `src/dongle_config.py`):
  X_w = x_pcb - 27.00
  Z_w = y_pcb + 6.00
  PCB Top    (+Z_pcb) sits at Y = 9.60 mm (facing -Y toward user)
  PCB Bottom (-Z_pcb) sits at Y = 11.20 mm (facing +Y toward rear shell)
"""

from __future__ import annotations

import json
import math
from pathlib import Path
from typing import Any

import bpy
import bmesh
from mathutils import Euler, Matrix, Vector

import sys
ROOT = Path(__file__).resolve().parent.parent
if str(ROOT / "src") not in sys.path:
    sys.path.insert(0, str(ROOT / "src"))
from dongle_config import MacDongleConfig  # noqa: E402

SPEC_PATH = ROOT / "pcb" / "spec" / "sofle_dongle_v1_spec.json"
LAYOUT_PATH = ROOT / "pcb" / "spec" / "routed_layout.json"
TEX_DIR = ROOT / "out" / "textures"

_CFG = MacDongleConfig()
PCB_W = _CFG.pcb_w
PCB_H = _CFG.pcb_h
PCB_T = _CFG.pcb_thick
PCB_R = 2.00
Y_TOP = _CFG.pcb_front_y
Y_BOT = _CFG.pcb_front_y + _CFG.pcb_thick
U1_HDR_H = _CFG.u1_header_h


def p2w(x_pcb: float, y_pcb: float, y_world: float) -> Vector:
    return Vector((x_pcb - 27.0, y_world, y_pcb + 6.0))


def _load_image(path: Path, colorspace: str = "sRGB") -> bpy.types.Image:
    name = path.name
    if name in bpy.data.images:
        img = bpy.data.images[name]
    else:
        img = bpy.data.images.load(str(path))
    img.colorspace_settings.name = colorspace
    return img


def make_pbr_mat(
    name: str,
    color: tuple[float, float, float, float],
    roughness: float = 0.35,
    metallic: float = 0.0,
    transmission: float = 0.0,
    ior: float = 1.49,
    coat: float = 0.0,
    emission: tuple[float, float, float] | None = None,
    emission_strength: float = 0.0,
    bevel_radius: float = 0.0,
) -> bpy.types.Material:
    if name in bpy.data.materials:
        return bpy.data.materials[name]
    mat = bpy.data.materials.new(name=name)
    mat.use_nodes = True
    nt = mat.node_tree
    bsdf = nt.nodes.get("Principled BSDF")
    if bsdf:
        bsdf.inputs["Base Color"].default_value = color
        bsdf.inputs["Roughness"].default_value = roughness
        bsdf.inputs["Metallic"].default_value = metallic
        if "Transmission Weight" in bsdf.inputs:
            bsdf.inputs["Transmission Weight"].default_value = transmission
        if "IOR" in bsdf.inputs:
            bsdf.inputs["IOR"].default_value = ior
        if coat > 0.0 and "Coat Weight" in bsdf.inputs:
            bsdf.inputs["Coat Weight"].default_value = coat
        if emission is not None and "Emission Color" in bsdf.inputs:
            bsdf.inputs["Emission Color"].default_value = (*emission, 1.0)
            bsdf.inputs["Emission Strength"].default_value = emission_strength
        if bevel_radius > 0.0:
            n_bev = nt.nodes.new("ShaderNodeBevel")
            n_bev.samples = 4
            n_bev.inputs["Radius"].default_value = bevel_radius
            nt.links.new(n_bev.outputs["Normal"], bsdf.inputs["Normal"])
    return mat


def make_pcb_face_material(name: str, side: str) -> bpy.types.Material:
    """Create 4K JLC Matte-Black ENIG PBR material for PCB Top or Bottom (Color + Metallic + Roughness + Bump + Bevel)."""
    if name in bpy.data.materials:
        return bpy.data.materials[name]
    mat = bpy.data.materials.new(name=name)
    mat.use_nodes = True
    nt = mat.node_tree
    bsdf = nt.nodes.get("Principled BSDF")
    if not bsdf:
        return mat

    tex_coord = nt.nodes.new("ShaderNodeTexCoord")

    # Color
    n_col = nt.nodes.new("ShaderNodeTexImage")
    n_col.image = _load_image(TEX_DIR / f"pcb_{side}_color.png", "sRGB")
    nt.links.new(tex_coord.outputs["UV"], n_col.inputs["Vector"])
    nt.links.new(n_col.outputs["Color"], bsdf.inputs["Base Color"])

    # Metallic
    n_met = nt.nodes.new("ShaderNodeTexImage")
    n_met.image = _load_image(TEX_DIR / f"pcb_{side}_metallic.png", "Non-Color")
    nt.links.new(tex_coord.outputs["UV"], n_met.inputs["Vector"])
    nt.links.new(n_met.outputs["Color"], bsdf.inputs["Metallic"])

    # Roughness
    n_rgh = nt.nodes.new("ShaderNodeTexImage")
    n_rgh.image = _load_image(TEX_DIR / f"pcb_{side}_roughness.png", "Non-Color")
    nt.links.new(tex_coord.outputs["UV"], n_rgh.inputs["Vector"])
    nt.links.new(n_rgh.outputs["Color"], bsdf.inputs["Roughness"])

    # Micro-bevel on drilled holes, LED cutouts & board edges chained into copper/silkscreen bump
    n_bev = nt.nodes.new("ShaderNodeBevel")
    n_bev.samples = 4
    n_bev.inputs["Radius"].default_value = 0.075

    # Bump (strongly raised copper traces, ENIG pads, crisp titanium-white silkscreen)
    n_bmp_img = nt.nodes.new("ShaderNodeTexImage")
    n_bmp_img.image = _load_image(TEX_DIR / f"pcb_{side}_bump.png", "Non-Color")
    n_bmp = nt.nodes.new("ShaderNodeBump")
    n_bmp.inputs["Strength"].default_value = 0.65
    n_bmp.inputs["Distance"].default_value = 0.06
    nt.links.new(tex_coord.outputs["UV"], n_bmp_img.inputs["Vector"])
    nt.links.new(n_bmp_img.outputs["Color"], n_bmp.inputs["Height"])
    nt.links.new(n_bev.outputs["Normal"], n_bmp.inputs["Normal"])
    nt.links.new(n_bmp.outputs["Normal"], bsdf.inputs["Normal"])

    # Subtle satin finish over matte-black soldermask (keeps matte look while letting traces catch grazing light)
    if "Coat Weight" in bsdf.inputs:
        bsdf.inputs["Coat Weight"].default_value = 0.10
        bsdf.inputs["Coat Roughness"].default_value = 0.28
    return mat


def make_textured_material(
    name: str,
    img_path: Path,
    roughness: float = 0.30,
    metallic: float = 0.0,
    emission_strength: float = 0.0,
    coat: float = 0.0,
) -> bpy.types.Material:
    if name in bpy.data.materials:
        return bpy.data.materials[name]
    mat = bpy.data.materials.new(name=name)
    mat.use_nodes = True
    nt = mat.node_tree
    bsdf = nt.nodes.get("Principled BSDF")
    tex_coord = nt.nodes.new("ShaderNodeTexCoord")
    n_img = nt.nodes.new("ShaderNodeTexImage")
    n_img.image = _load_image(img_path, "sRGB")
    nt.links.new(tex_coord.outputs["UV"], n_img.inputs["Vector"])
    nt.links.new(n_img.outputs["Color"], bsdf.inputs["Base Color"])
    bsdf.inputs["Roughness"].default_value = roughness
    bsdf.inputs["Metallic"].default_value = metallic
    if coat > 0.0 and "Coat Weight" in bsdf.inputs:
        bsdf.inputs["Coat Weight"].default_value = coat
    if emission_strength > 0.0 and "Emission Color" in bsdf.inputs:
        nt.links.new(n_img.outputs["Color"], bsdf.inputs["Emission Color"])
        bsdf.inputs["Emission Strength"].default_value = emission_strength
    return mat


class MatBank:
    """Shared physically based materials for all 30 PCB components."""

    def __init__(self) -> None:
        # Dark matte-black charcoal FR-4 milled edge / cutout substrate (zero green tint)
        self.fr4_edge = make_pbr_mat("PCB_FR4_Edge", (0.055, 0.060, 0.070, 1.0), roughness=0.58, bevel_radius=0.07)
        self.pth_barrel = make_pbr_mat("PCB_PTH_Barrel", (0.86, 0.68, 0.28, 1.0), roughness=0.22, metallic=0.97, bevel_radius=0.065)
        self.pcb_top = make_pcb_face_material("PCB_Top_4K", "top")
        self.pcb_bot = make_pcb_face_material("PCB_Bot_4K", "bot")
        self.promicro_top = make_textured_material("ProMicro_Top_Tex", TEX_DIR / "promicro_top.png", roughness=0.42, coat=0.06)
        self.promicro_edge = make_pbr_mat("ProMicro_Edge", (0.050, 0.055, 0.064, 1.0), roughness=0.54)
        self.ic_w25 = make_textured_material("IC_W25Q128_Tex", TEX_DIR / "ic_w25q128.png", roughness=0.44)
        self.ic_nrf = make_textured_material("IC_nRF52840_Tex", TEX_DIR / "ic_nrf52840.png", roughness=0.42)
        self.mac_screen = make_textured_material("Mac_IPS_Screen_UI", TEX_DIR / "mac_screen_ui.png", roughness=0.12, emission_strength=1.15, coat=0.45)

        self.epoxy_black = make_pbr_mat("Epoxy_Black", (0.055, 0.060, 0.068, 1.0), roughness=0.42)
        self.plastic_black = make_pbr_mat("Plastic_Black", (0.045, 0.048, 0.055, 1.0), roughness=0.38)
        self.plastic_ivory = make_pbr_mat("Plastic_Ivory", (0.91, 0.89, 0.84, 1.0), roughness=0.36)
        self.choc_smoky = make_pbr_mat("Choc_Smoky_PC", (0.16, 0.17, 0.20, 1.0), roughness=0.18, transmission=0.55, ior=1.58)
        self.choc_stem = make_pbr_mat("Choc_Stem_Terra", (0.58, 0.26, 0.14, 1.0), roughness=0.32)
        self.ceramic_white = make_pbr_mat("Ceramic_Alumina", (0.93, 0.92, 0.89, 1.0), roughness=0.30)
        self.mlcc_tan = make_pbr_mat("MLCC_Tan", (0.54, 0.36, 0.20, 1.0), roughness=0.26, coat=0.25)
        self.solder = make_pbr_mat("Solder_TinSilver", (0.82, 0.84, 0.86, 1.0), roughness=0.14, metallic=0.96)
        self.steel = make_pbr_mat("Brushed_Steel", (0.76, 0.78, 0.81, 1.0), roughness=0.22, metallic=0.94)
        self.gold = make_pbr_mat("ENIG_Gold", (0.88, 0.72, 0.32, 1.0), roughness=0.18, metallic=0.97)
        self.brass = make_pbr_mat("Contact_Brass", (0.85, 0.68, 0.30, 1.0), roughness=0.22, metallic=0.94)
        self.lcd_pcb = make_pbr_mat("LCD_Blue_PCB", (0.04, 0.16, 0.38, 1.0), roughness=0.34, coat=0.15)
        self.lcd_glass = make_pbr_mat("LCD_Glass_Bezel", (0.015, 0.018, 0.024, 1.0), roughness=0.06, coat=0.80)
        self.kapton = make_pbr_mat("Kapton_FPC", (0.68, 0.34, 0.05, 1.0), roughness=0.22, coat=0.35)
        self.led_lens = make_pbr_mat("LED_Clear_Lens", (0.96, 0.98, 1.0, 1.0), roughness=0.08, transmission=0.86, ior=1.50)
        self.led1_glow = make_pbr_mat("LED1_Cyan_Glow", (0.15, 0.92, 0.96, 1.0), roughness=0.15, emission=(0.15, 0.95, 1.0), emission_strength=6.5)
        self.led2_glow = make_pbr_mat("LED2_Amber_Glow", (1.0, 0.62, 0.14, 1.0), roughness=0.15, emission=(1.0, 0.60, 0.12), emission_strength=6.5)
        # 9-LED 360-degree clockwise rainbow spectrum for SK6812MINI-E ring (LED1..LED9)
        rainbow_rgb = [
            (1.00, 0.04, 0.08),  # LED1 Top-Right: Vivid Red
            (1.00, 0.32, 0.00),  # LED2 Mid-Right: Pure Orange
            (1.00, 0.78, 0.00),  # LED3 Floppy Right: Golden Yellow
            (0.24, 0.96, 0.04),  # LED4 Mid-Chin: Vivid Lime
            (0.00, 0.96, 0.45),  # LED5 Bottom-Left: Emerald Mint
            (0.00, 0.80, 1.00),  # LED6 Rainbow Badge: Electric Cyan
            (0.06, 0.28, 1.00),  # LED7 Mid-Left USB-C: Deep Cobalt Blue
            (0.52, 0.04, 1.00),  # LED8 Top-Left: Vivid Violet
            (1.00, 0.04, 0.65),  # LED9 Top-Center: Neon Magenta
        ]
        self.rainbow_glows = [
            make_pbr_mat(f"SK6812_Rainbow_{i+1}", (*rgb, 1.0), roughness=0.14, emission=rgb, emission_strength=2.6)
            for i, rgb in enumerate(rainbow_rgb)
        ]
        self.wire_red = make_pbr_mat("Wire_Red", (0.78, 0.10, 0.09, 1.0), roughness=0.38)
        self.wire_blk = make_pbr_mat("Wire_Black", (0.06, 0.06, 0.07, 1.0), roughness=0.40)


def _new_obj(name: str, bm: bmesh.types.BMesh, mats: list[bpy.types.Material], parent: bpy.types.Object | None = None) -> bpy.types.Object:
    mesh = bpy.data.meshes.new(name)
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new(name, mesh)
    for m in mats:
        obj.data.materials.append(m)
    bpy.context.collection.objects.link(obj)
    if parent is not None:
        obj.parent = parent
    return obj


def _add_box(
    bm: bmesh.types.BMesh,
    center: tuple[float, float, float],
    size: tuple[float, float, float],
    mat_idx: int = 0,
    bevel: float = 0.0,
) -> list[bmesh.types.BMFace]:
    ret = bmesh.ops.create_cube(bm, size=1.0)
    verts = ret["verts"]
    sx, sy, sz = size
    cx, cy, cz = center
    for v in verts:
        v.co.x = v.co.x * sx + cx
        v.co.y = v.co.y * sy + cy
        v.co.z = v.co.z * sz + cz
    faces = list({f for v in verts for f in v.link_faces})
    for f in faces:
        f.material_index = mat_idx
    if bevel > 0.0:
        edges = list({e for f in faces for e in f.edges})
        res = bmesh.ops.bevel(bm, geom=edges, offset=bevel, segments=2, affect="EDGES", clamp_overlap=True)
        for f in res.get("faces", []):
            f.material_index = mat_idx
        faces = [f for f in faces if f.is_valid] + [f for f in res.get("faces", []) if f.is_valid]
    return faces


def _add_cyl(
    bm: bmesh.types.BMesh,
    center: tuple[float, float, float],
    r1: float,
    r2: float,
    depth: float,
    axis: str = "Y",
    segs: int = 16,
    mat_idx: int = 0,
) -> None:
    if axis == "Y":
        rot = Matrix.Rotation(math.radians(90.0), 4, "X")
    elif axis == "X":
        rot = Matrix.Rotation(math.radians(90.0), 4, "Y")
    else:
        rot = Matrix.Identity(4)
    mat = Matrix.Translation(Vector(center)) @ rot
    ret = bmesh.ops.create_cone(
        bm,
        cap_ends=True,
        cap_tris=False,
        segments=segs,
        radius1=r1,
        radius2=r2,
        depth=depth,
        matrix=mat,
    )
    for f in {f for v in ret["verts"] for f in v.link_faces}:
        f.material_index = mat_idx


def _add_solder_fillet(bm: bmesh.types.BMesh, x_pcb: float, y_pcb: float, y_surf: float, direction: float, r_base: float = 0.62, h: float = 0.48, mat_idx: int = 0) -> None:
    """Conical shiny solder fillet resting on `y_surf` and pointing along `direction` (+1 or -1 in Y)."""
    cx = x_pcb - 27.0
    cz = y_pcb + 6.0
    cy = y_surf + direction * (h * 0.5)
    # create_cone rotated +90 deg around X maps +Z -> -Y, -Z -> +Y
    if direction > 0:
        r1, r2 = r_base * 0.35, r_base
    else:
        r1, r2 = r_base, r_base * 0.35
    _add_cyl(bm, (cx, cy, cz), r1, r2, h, axis="Y", segs=14, mat_idx=mat_idx)


def _rounded_rect_loop(x0: float, y0: float, x1: float, y1: float, r: float, arc_steps: int = 8) -> list[tuple[float, float]]:
    r = min(r, 0.48 * (x1 - x0), 0.48 * (y1 - y0))
    pts: list[tuple[float, float]] = []
    corners = [
        (x0 + r, y0 + r, math.pi, 1.5 * math.pi),
        (x1 - r, y0 + r, 1.5 * math.pi, 2.0 * math.pi),
        (x1 - r, y1 - r, 0.0, 0.5 * math.pi),
        (x0 + r, y1 - r, 0.5 * math.pi, math.pi),
    ]
    for cx, cy, a0, a1 in corners:
        for i in range(arc_steps):
            a = a0 + (a1 - a0) * (i / arc_steps)
            pts.append((cx + r * math.cos(a), cy + r * math.sin(a)))
    return pts


def _circle_loop(cx: float, cy: float, r: float, segs: int = 20) -> list[tuple[float, float]]:
    return [(cx + r * math.cos(2.0 * math.pi * i / segs), cy + r * math.sin(2.0 * math.pi * i / segs)) for i in range(segs)]


def build_carrier_pcb_mesh(
    mats: MatBank,
    parent: bpy.types.Object | None,
    include_vias: bool = True,
) -> bpy.types.Object:
    """Build exact 54x56x1.6mm R2.0 carrier PCB with true 3D drilled mounting/PTH/NPTH holes,
    9 LED rectangular cutouts, plated gold barrels, and 1:1 UV-mapped 4K Top & Bottom PBR faces."""
    spec = json.loads(SPEC_PATH.read_text(encoding="utf-8"))
    layout = json.loads(LAYOUT_PATH.read_text(encoding="utf-8"))

    # Build exact 2D board contour + all disjoint hole splines using Blender's native 2D Curve fill
    curve_data = bpy.data.curves.new("PCB_2D_Tmp", type="CURVE")
    curve_data.dimensions = "2D"
    curve_data.fill_mode = "BOTH"
    curve_data.resolution_u = 1

    def _add_poly_loop(pts_xy: list[tuple[float, float]]) -> None:
        sp = curve_data.splines.new("POLY")
        sp.points.add(len(pts_xy) - 1)
        for idx, (px, py) in enumerate(pts_xy):
            sp.points[idx].co = (px, py, 0.0, 1.0)
        sp.use_cyclic_u = True

    # Outer board contour (54.0 x 56.0 mm, R2.0)
    _add_poly_loop(_rounded_rect_loop(0.0, 0.0, PCB_W, PCB_H, PCB_R, arc_steps=12))

    # Track plated hole circles (cx, cy, r) so their 1.6mm inner barrels receive ENIG gold material
    plated_circles: list[tuple[float, float, float]] = []

    # 1. Mounting holes (MH1, MH2: 2.2mm plated)
    for mh in spec["keepouts"]["mounting_holes"]:
        cx, cy, r = float(mh["x"]), float(mh["y"]), float(mh["drill"]) / 2.0
        _add_poly_loop(_circle_loop(cx, cy, r, segs=28))
        plated_circles.append((cx, cy, r))

    # 2. All PTH pad drills (U1 24x, J_LCD 8x, PAD_BPLUS/BMINUS/MCU_BPLUS 3x)
    for p in layout.get("pads", []):
        hd = float(p.get("hole_d", 0.0) or 0.0)
        if hd > 0.05:
            cx, cy, r = float(p["x"]), float(p["y"]), hd / 2.0
            _add_poly_loop(_circle_loop(cx, cy, r, segs=20))
            plated_circles.append((cx, cy, r))

    # 3. SW1 NPTH holes & built-in mechanical locator slots (unplated dark FR-4 walls)
    for npth in spec["keepouts"].get("sw1_npth_holes", []) + spec["keepouts"].get("builtin_footprint_slots", []):
        cx, cy, r = float(npth["x"]), float(npth["y"]), float(npth["drill"]) / 2.0
        segs = 28 if r >= 1.2 else (20 if r >= 0.7 else 16)
        _add_poly_loop(_circle_loop(cx, cy, r, segs=segs))

    # 4. 9x SK6812MINI-E rectangular cutouts (unplated dark FR-4 milled walls)
    for rc in spec["keepouts"].get("builtin_rect_cutouts", []):
        x0, y0, x1, y1 = [float(v) for v in rc["bbox_xy"]]
        _add_poly_loop(_rounded_rect_loop(x0, y0, x1, y1, 0.35, arc_steps=5))

    # 5. Optional 124 plated via drills (0.30 mm)
    if include_vias:
        for v in layout.get("vias", []):
            cx, cy, r = float(v["x"]), float(v["y"]), float(v["drill"]) / 2.0
            _add_poly_loop(_circle_loop(cx, cy, r, segs=10))
            plated_circles.append((cx, cy, r))

    # Tessellate 2D curve cleanly into flat mesh via depsgraph
    curve_obj = bpy.data.objects.new("PCB_2D_TmpObj", curve_data)
    bpy.context.collection.objects.link(curve_obj)
    bpy.context.view_layer.update()
    depsgraph = bpy.context.evaluated_depsgraph_get()
    flat_mesh = bpy.data.meshes.new_from_object(curve_obj.evaluated_get(depsgraph))
    bpy.data.objects.remove(curve_obj, do_unlink=True)
    bpy.data.curves.remove(curve_data, do_unlink=True)

    bm_flat = bmesh.new()
    bm_flat.from_mesh(flat_mesh)
    bpy.data.meshes.remove(flat_mesh, do_unlink=True)
    bmesh.ops.remove_doubles(bm_flat, verts=bm_flat.verts, dist=1e-4)

    # Build final 3D extruded 1.60mm PCB with exact UV registration on Top (-Y) & Bottom (+Y)
    bm = bmesh.new()
    uv_layer = bm.loops.layers.uv.new("UVMap")

    top_map: dict[int, bmesh.types.BMVert] = {}
    bot_map: dict[int, bmesh.types.BMVert] = {}
    xy_map: dict[int, tuple[float, float]] = {}

    bm_flat.verts.index_update()
    for v in bm_flat.verts:
        px, py = float(v.co.x), float(v.co.y)
        xy_map[v.index] = (px, py)
        top_map[v.index] = bm.verts.new(p2w(px, py, Y_TOP))
        bot_map[v.index] = bm.verts.new(p2w(px, py, Y_BOT))

    # Top and Bottom planar faces (zero UV distortion)
    for f in bm_flat.faces:
        vs = list(f.verts)
        if len(vs) < 3:
            continue
        # Ensure consistent CCW orientation in PCB (x, y)
        area2 = 0.0
        for i in range(len(vs)):
            x1, y1 = xy_map[vs[i].index]
            x2, y2 = xy_map[vs[(i + 1) % len(vs)].index]
            area2 += x1 * y2 - x2 * y1
        if abs(area2) < 1e-8:
            continue
        if area2 < 0.0:
            vs.reverse()

        t_verts = [top_map[v.index] for v in vs]
        b_verts = [bot_map[v.index] for v in reversed(vs)]
        try:
            f_top = bm.faces.new(t_verts)
            f_top.material_index = 1
            f_top.smooth = False
            for lp, v_src in zip(f_top.loops, vs):
                px, py = xy_map[v_src.index]
                lp[uv_layer].uv = (px / PCB_W, py / PCB_H)
        except ValueError:
            pass
        try:
            f_bot = bm.faces.new(b_verts)
            f_bot.material_index = 2
            f_bot.smooth = False
            for lp, v_src in zip(f_bot.loops, reversed(vs)):
                px, py = xy_map[v_src.index]
                lp[uv_layer].uv = (1.0 - px / PCB_W, py / PCB_H)
        except ValueError:
            pass

    def _is_plated_wall(mx: float, my: float) -> bool:
        for cx, cy, r in plated_circles:
            dx = mx - cx
            dy = my - cy
            if abs(dx) <= r + 0.07 and abs(dy) <= r + 0.07:
                if abs(math.hypot(dx, dy) - r) <= 0.07:
                    return True
        return False

    # Boundary side walls (outer rim + all drilled holes + 9 LED cutouts)
    for e in bm_flat.edges:
        if len(e.link_faces) != 1:
            continue
        i0, i1 = e.verts[0].index, e.verts[1].index
        x0, y0 = xy_map[i0]
        x1, y1 = xy_map[i1]
        mx, my = 0.5 * (x0 + x1), 0.5 * (y0 + y1)
        plated = _is_plated_wall(mx, my)
        try:
            fw = bm.faces.new([top_map[i1], top_map[i0], bot_map[i0], bot_map[i1]])
            fw.material_index = 3 if plated else 0
            fw.smooth = plated
        except ValueError:
            pass

    bm_flat.free()
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    return _new_obj("PCBA_Carrier_Board", bm, [mats.fr4_edge, mats.pcb_top, mats.pcb_bot, mats.pth_barrel], parent)


def build_promicro_u1(mats: MatBank, parent: bpy.types.Object, spec_comp: dict) -> bpy.types.Object:
    """Build ultra-detailed U1 ProMicro nRF52840 SuperMini + 24P headers + USB-C + QFN + crystal."""
    bm = bmesh.new()
    uv_layer = bm.loops.layers.uv.new("UVMap")
    # Material slots:
    # 0: promicro_edge, 1: promicro_top, 2: plastic_black, 3: gold, 4: solder,
    # 5: epoxy_black, 6: ic_nrf, 7: steel, 8: mlcc_tan
    mat_list = [
        mats.promicro_edge,
        mats.promicro_top,
        mats.plastic_black,
        mats.gold,
        mats.solder,
        mats.epoxy_black,
        mats.ic_nrf,
        mats.steel,
        mats.mlcc_tan,
    ]

    # 1. 2x12 Pin Headers + 24 Square Gold Pins + 48 Conical Solder Fillets
    u1_y0 = Y_BOT + U1_HDR_H
    u1_y1 = u1_y0 + 1.60
    for pad in spec_comp["pads"]:
        px, py = float(pad["x"]), float(pad["y"])
        cx, cz = px - 27.0, py + 6.0
        # Black molded plastic header spacer (Y = Y_BOT .. u1_y0)
        _add_box(bm, (cx, Y_BOT + 0.5 * U1_HDR_H, cz), (2.40, U1_HDR_H, 2.40), mat_idx=2, bevel=0.12)
        # Square 0.64mm gold/tin pin running from trimmed front pin tail (1.15mm) to real rear pin tail (2.06mm)
        pin_y0 = Y_TOP - 1.15
        pin_y1 = u1_y1 + 2.06
        _add_box(bm, (cx, 0.5 * (pin_y0 + pin_y1), cz), (0.64, pin_y1 - pin_y0, 0.64), mat_idx=3)
        # Front-side solder fillet on Carrier PCB front (Y=Y_TOP, facing -Y)
        _add_solder_fillet(bm, px, py, Y_TOP, -1.0, r_base=0.66, h=0.52, mat_idx=4)
        # Rear-side solder fillet on ProMicro back (Y=u1_y1, facing +Y)
        _add_solder_fillet(bm, px, py, u1_y1, +1.0, r_base=0.66, h=0.56, mat_idx=4)

    # 2. ProMicro nRF52840 Matte Navy PCB (x in [0.40, 33.70], y in [26.0, 44.0], Y in [u1_y0, u1_y1])
    x0, x1 = 0.40 - 27.0, 33.70 - 27.0
    z0, z1 = 26.0 + 6.0, 44.0 + 6.0
    y0, y1 = u1_y0, u1_y1
    v000 = bm.verts.new((x0, y0, z0))
    v100 = bm.verts.new((x1, y0, z0))
    v101 = bm.verts.new((x1, y0, z1))
    v001 = bm.verts.new((x0, y0, z1))
    v010 = bm.verts.new((x0, y1, z0))
    v110 = bm.verts.new((x1, y1, z0))
    v111 = bm.verts.new((x1, y1, z1))
    v011 = bm.verts.new((x0, y1, z1))
    # Rear visible face (+Y = y1) gets rear-viewer `promicro_top.png` (u=0 at +X antenna, u=1 at -X USB-C)!
    f_rear = bm.faces.new([v010, v011, v111, v110])
    f_rear.material_index = 1
    uvs_rear = [(1.0, 0.0), (1.0, 1.0), (0.0, 1.0), (0.0, 0.0)]
    for lp, uv in zip(f_rear.loops, uvs_rear):
        lp[uv_layer].uv = uv
    for quad in (
        [v000, v100, v101, v001],
        [v000, v001, v011, v010],
        [v100, v110, v111, v101],
        [v000, v010, v110, v100],
        [v001, v101, v111, v011],
    ):
        f = bm.faces.new(quad)
        f.material_index = 0

    # 3. Nordic nRF52840 QFN-73 IC (7.0 x 7.0 x 0.85 mm at PCB x=17.5, y=35.0)
    ic_cx, ic_cz = 17.5 - 27.0, 35.0 + 6.0
    ic_y_top = y1 + 0.85
    ic_faces = _add_box(bm, (ic_cx, y1 + 0.425, ic_cz), (7.0, 0.85, 7.0), mat_idx=5, bevel=0.08)
    for f in ic_faces:
        if abs(f.calc_center_median().y - ic_y_top) < 0.04 and len(f.loops) >= 4:
            f.material_index = 6
            for lp in f.loops:
                u = (lp.vert.co.x - (ic_cx - 3.5)) / 7.0
                v = (lp.vert.co.z - (ic_cz - 3.5)) / 7.0
                lp[uv_layer].uv = (1.0 - u, v)

    # 4. 32 MHz Metal Crystal Can + Mini Passives + Tiny Reset Tact Switch on ProMicro
    _add_box(bm, (24.5 - 27.0, y1 + 0.35, 37.5 + 6.0), (3.2, 0.70, 2.5), mat_idx=7, bevel=0.06)
    _add_box(bm, (24.5 - 27.0, y1 + 0.30, 33.2 + 6.0), (2.0, 0.60, 1.25), mat_idx=8)
    _add_box(bm, (11.2 - 27.0, y1 + 0.35, 38.2 + 6.0), (2.2, 0.70, 1.4), mat_idx=5)  # LDO regulator
    for dx_p, dz_p in ((11.2, 33.5), (12.8, 33.5), (22.5, 32.0), (26.5, 35.0)):
        _add_box(bm, (dx_p - 27.0, y1 + 0.25, dz_p + 6.0), (1.0, 0.50, 0.60), mat_idx=8)
        _add_box(bm, (dx_p - 27.0 - 0.45, y1 + 0.26, dz_p + 6.0), (0.25, 0.52, 0.62), mat_idx=4)
        _add_box(bm, (dx_p - 27.0 + 0.45, y1 + 0.26, dz_p + 6.0), (0.25, 0.52, 0.62), mat_idx=4)

    # 5. Photogrammetry-Calibrated Mid-Mount Brushed Stainless USB-C Receptacle (Y in [Y_BOT+2.60, Y_BOT+5.80], center Y_BOT+4.20!)
    uc_x = 3.08 - 27.0
    uc_y = Y_BOT + 4.20
    uc_z = 35.0 + 6.0
    # Outer metallic shell (7.35 long X, 3.20 tall Y, 8.94 wide Z)
    _add_box(bm, (uc_x, uc_y, uc_z), (7.35, 3.16, 8.94), mat_idx=7, bevel=0.55)
    # Dark interior recess at -X mouth
    _add_box(bm, (uc_x - 3.55, uc_y, uc_z), (0.35, 2.35, 7.90), mat_idx=2)
    # Central USB-C tongue + gold contact pins inside recess
    _add_box(bm, (uc_x - 3.30, uc_y, uc_z), (1.20, 0.65, 6.40), mat_idx=5)
    _add_box(bm, (uc_x - 3.45, uc_y + 0.34, uc_z), (0.80, 0.08, 5.40), mat_idx=3)
    # Rear row of 12 tiny SMT USB-C pins + solder fillets
    for k in range(8):
        pz = uc_z - 2.8 + k * 0.80
        _add_box(bm, (uc_x + 3.85, y1 + 0.20, pz), (0.65, 0.35, 0.32), mat_idx=4)

    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    return _new_obj("PCBA_U1_ProMicro", bm, mat_list, parent)


def build_w25q128_u2(mats: MatBank, parent: bpy.types.Object, spec: dict | None = None) -> bpy.types.Object:
    """Build Winbond W25Q128JVSIQ (SOIC-8 208mil) with laser-marked epoxy body + 8 S-curved gull-wing leads."""
    bm = bmesh.new()
    uv_layer = bm.loops.layers.uv.new("UVMap")
    mat_list = [mats.epoxy_black, mats.ic_w25, mats.solder]

    u2_x, u2_y = 39.50, 35.50
    if spec:
        u2_c = next((c for c in spec["components"] if c["ref"] == "U2"), None)
        if u2_c:
            u2_x, u2_y = float(u2_c["x"]), float(u2_c["y"])
    cx, cz = u2_x - 27.0, u2_y + 6.0
    # Matte black epoxy package (5.28 x 1.72 x 5.28 mm, seated 0.15 mm off board)
    u2_y_top = Y_BOT + 0.15 + 1.72
    body_faces = _add_box(bm, (cx, Y_BOT + 0.15 + 0.86, cz), (5.28, 1.72, 5.28), mat_idx=0, bevel=0.14)
    for f in body_faces:
        if abs(f.calc_center_median().y - u2_y_top) < 0.04 and len(f.loops) >= 4:
            f.material_index = 1
            for lp in f.loops:
                u = (lp.vert.co.x - (cx - 2.64)) / 5.28
                v = (lp.vert.co.z - (cz - 2.64)) / 5.28
                lp[uv_layer].uv = (1.0 - u, v)

    # 8 True S-Curved Silver Gull-Wing Leads (4 on -X at u2_x-3.53, 4 on +X at u2_x+3.53)
    pin_ys = [u2_y + 1.905, u2_y + 0.635, u2_y - 0.635, u2_y - 1.905]
    for side_sign in (-1.0, +1.0):
        for py in pin_ys:
            pz = py + 6.0
            # Shoulder exiting IC body mid-height (Y = Y_BOT + 0.90)
            _add_box(bm, (cx + side_sign * 2.86, Y_BOT + 0.88, pz), (0.55, 0.22, 0.44), mat_idx=2)
            # Angled knee descending to PCB pad
            knee = bmesh.ops.create_cube(bm, size=1.0)["verts"]
            for v in knee:
                lx, ly, lz = v.co.x * 0.24, v.co.y * 0.88, v.co.z * 0.44
                # Tilt slightly outward toward pad
                v.co.x = cx + side_sign * (3.15 + (0.44 - ly) * 0.26) + lx
                v.co.y = Y_BOT + 0.48 + ly
                v.co.z = pz + lz
            for f in {f for v in knee for f in v.link_faces}:
                f.material_index = 2
            # Flat foot resting on ENIG pad + solder fillet
            _add_box(bm, (cx + side_sign * 3.55, Y_BOT + 0.14, pz), (0.95, 0.28, 0.48), mat_idx=2, bevel=0.04)
            _add_box(bm, (cx + side_sign * 3.92, Y_BOT + 0.18, pz), (0.42, 0.34, 0.56), mat_idx=2, bevel=0.06)

    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    return _new_obj("PCBA_U2_W25Q128", bm, mat_list, parent)


def build_smd_passives_and_leds(mats: MatBank, parent: bpy.types.Object, spec: dict) -> bpy.types.Object:
    """Build ALL Rev 2.2 0603 resistors, MLCC caps, Q_RGB AO3401A SOT-23, 9x SK6812MINI-E rainbow LEDs, JP_BAT_RAW."""
    bm = bmesh.new()
    # 0: ceramic_white, 1: epoxy_black, 2: mlcc_tan, 3: solder,
    # 4: led_lens, 5: led1_glow, 6: led2_glow, 7..15: SK6812 rainbow glows (LED1..LED9)
    mat_list = [
        mats.ceramic_white,
        mats.epoxy_black,
        mats.mlcc_tan,
        mats.solder,
        mats.led_lens,
        mats.led1_glow,
        mats.led2_glow,
        *mats.rainbow_glows,
    ]

    for comp in spec["components"]:
        ref = comp["ref"]
        pkg = comp["package"]
        cx = float(comp["x"]) - 27.0
        cz = float(comp["y"]) + 6.0
        is_top = comp.get("side") == "top"
        is_vert = int(comp.get("rot", 0)) in (90, 270)
        y_base = Y_TOP if is_top else Y_BOT
        y_dir = -1.0 if is_top else +1.0

        if pkg == "R0603":
            # Alumina ceramic body + matte black resistive top film + bright tin end caps + solder fillets
            sx, sz = (0.80, 1.15) if is_vert else (1.15, 0.80)
            _add_box(bm, (cx, y_base + y_dir * 0.24, cz), (sx, 0.44, sz), mat_idx=0)
            _add_box(bm, (cx, y_base + y_dir * 0.46, cz), (sx - 0.06, 0.08, sz - 0.06), mat_idx=1)
            for s in (-1.0, +1.0):
                if is_vert:
                    _add_box(bm, (cx, y_base + y_dir * 0.26, cz + s * 0.66), (0.84, 0.52, 0.34), mat_idx=3, bevel=0.04)
                    _add_box(bm, (cx, y_base + y_dir * 0.16, cz + s * 0.92), (0.86, 0.32, 0.28), mat_idx=3, bevel=0.05)
                else:
                    _add_box(bm, (cx + s * 0.66, y_base + y_dir * 0.26, cz), (0.34, 0.52, 0.84), mat_idx=3, bevel=0.04)
                    _add_box(bm, (cx + s * 0.92, y_base + y_dir * 0.16, cz), (0.28, 0.32, 0.86), mat_idx=3, bevel=0.05)

        elif pkg in ("C0603", "C0805"):
            is_0805 = pkg == "C0805"
            L = 2.00 if is_0805 else 1.60
            W = 1.25 if is_0805 else 0.82
            H = 1.10 if is_0805 else 0.76
            cap_w = 0.44 if is_0805 else 0.34
            if is_vert:
                _add_box(bm, (cx, y_base + y_dir * (H * 0.5), cz), (W, H, L - cap_w * 1.4), mat_idx=2, bevel=0.05)
                for s in (-1.0, +1.0):
                    _add_box(bm, (cx, y_base + y_dir * (H * 0.51), cz + s * (L * 0.5 - cap_w * 0.45)), (W + 0.04, H + 0.04, cap_w), mat_idx=3, bevel=0.05)
                    _add_box(bm, (cx, y_base + y_dir * (H * 0.25), cz + s * (L * 0.5 + 0.14)), (W + 0.06, H * 0.50, 0.28), mat_idx=3, bevel=0.05)
            else:
                _add_box(bm, (cx, y_base + y_dir * (H * 0.5), cz), (L - cap_w * 1.4, H, W), mat_idx=2, bevel=0.05)
                for s in (-1.0, +1.0):
                    _add_box(bm, (cx + s * (L * 0.5 - cap_w * 0.45), y_base + y_dir * (H * 0.51), cz), (cap_w, H + 0.04, W + 0.04), mat_idx=3, bevel=0.05)
                    _add_box(bm, (cx + s * (L * 0.5 + 0.14), y_base + y_dir * (H * 0.25), cz), (0.28, H * 0.50, W + 0.06), mat_idx=3, bevel=0.05)

        elif pkg == "LED_SK6812MINI_E":
            # Official C5149201 SK6812MINI-E reverse-mount LED (3.2 x 2.8 x 1.35 mm + 4 gull-wing legs):
            # Soldered on y_base (0.65mm base flange protrusion); recessed lens shines THROUGH cutout out opposite face!
            led_idx = max(0, min(8, int(ref.replace("LED", "")) - 1)) if ref.startswith("LED") and ref[3:].isdigit() else 0
            glow_mat = 7 + led_idx
            bx, bz = (2.80, 3.20) if is_vert else (3.20, 2.80)
            # White plastic housing protruding 0.62mm on solder side + recessed into PCB cutout
            _add_box(bm, (cx, y_base + y_dir * 0.28, cz), (bx, 0.56, bz), mat_idx=0, bevel=0.06)
            # Glowing addressable RGB emitter visible right inside the PCB cutout window on the EMITTING side!
            y_emit = Y_BOT if is_top else Y_TOP
            emit_dir = +1.0 if is_top else -1.0
            gx, gz = (2.10, 2.50) if is_vert else (2.50, 2.10)
            _add_box(bm, (cx, y_emit - emit_dir * 0.14, cz), (gx, 0.32, gz), mat_idx=glow_mat)
            _add_box(bm, (cx, y_emit - emit_dir * 0.04, cz), (gx + 0.25, 0.18, gz + 0.25), mat_idx=4, bevel=0.04)
            # Soft secondary glow visible on back/solder cup too (real SK6812MINI-E translucent resin glows subtly both sides)
            _add_box(bm, (cx, y_base + y_dir * 0.58, cz), (gx * 0.72, 0.10, gz * 0.72), mat_idx=glow_mat)
            # 4 shiny tin gull-wing legs & solder fillets at exact pad positions
            for p in comp["pads"]:
                px_l = float(p["x"]) - 27.0
                pz_l = float(p["y"]) + 6.0
                lx_s, lz_s = (0.76, 1.55) if is_vert else (1.55, 0.76)
                _add_box(bm, (px_l, y_base + y_dir * 0.14, pz_l), (lx_s, 0.26, lz_s), mat_idx=3, bevel=0.04)

        elif pkg == "SOT23_3":
            # Official C15127 AO3401A P-MOSFET (SOT-23-3: 2.9 x 1.05 x 1.3 mm epoxy + 3 gull-wing leads)
            _add_box(bm, (cx, y_base + y_dir * 0.54, cz), (1.35, 0.96, 2.90), mat_idx=1, bevel=0.08)
            for p in comp["pads"]:
                px_l = float(p["x"]) - 27.0
                pz_l = float(p["y"]) + 6.0
                _add_box(bm, (px_l, y_base + y_dir * 0.18, pz_l), (0.85, 0.32, 0.55), mat_idx=3, bevel=0.04)

        elif pkg == "LED_1615_RGB_4P":
            # XL-1615RGBC-RF (C965840): 1.6x1.5x0.65mm on FRONT (F.Cu) shining through chin/badge/floppy seams!
            _add_box(bm, (cx, y_base + y_dir * 0.18, cz), (1.60, 0.36, 1.50), mat_idx=0, bevel=0.04)
            glow_idx = 5 if ref.startswith("LED1") else 6
            _add_box(bm, (cx, y_base + y_dir * 0.42, cz), (1.10, 0.24, 1.00), mat_idx=glow_idx)
            _add_box(bm, (cx, y_base + y_dir * 0.50, cz), (1.42, 0.36, 1.32), mat_idx=4, bevel=0.08)
            for sx_l in (-0.75, 0.75):
                for sz_l in (-0.42, 0.42):
                    _add_box(bm, (cx + sx_l, y_base + y_dir * 0.12, cz + sz_l), (0.60, 0.22, 0.50), mat_idx=3, bevel=0.03)

        elif pkg == "SJ_2P":
            # JP_BAT_RAW: glossy silver solder-bridge dome uniting Pin 1 & Pin 2
            _add_box(bm, (cx, y_base + y_dir * 0.16, cz), (1.85, 0.32, 1.15), mat_idx=3, bevel=0.12)

    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    return _new_obj("PCBA_Passives_LEDs", bm, mat_list, parent)


def build_switches_and_connectors(mats: MatBank, parent: bpy.types.Object, spec: dict | None = None) -> bpy.types.Object:
    """Build SW1 (Choc V1 + FIXED rear C5333465 hot-swap), SW2/3/4, SW_PWR (C109335), RSW1 (C136662 side), CN1 (C272975), J_EXP."""
    bm = bmesh.new()
    # 0: plastic_black, 1: choc_smoky, 2: choc_stem, 3: plastic_ivory,
    # 4: steel, 5: gold, 6: brass, 7: solder, 8: wire_red, 9: wire_blk
    mat_list = [
        mats.plastic_black,
        mats.choc_smoky,
        mats.choc_stem,
        mats.plastic_ivory,
        mats.steel,
        mats.gold,
        mats.brass,
        mats.solder,
        mats.wire_red,
        mats.wire_blk,
    ]
    spec_by_ref = {c["ref"]: c for c in spec["components"]} if spec else {}

    # --- 1. SW1: Kailh Choc V1 Switch (Front, Y = 10.80 -> 5.80, stem to Y = 2.80) ---
    sx, sz = 38.5 - 27.0, 9.2 + 6.0
    # Lower matte black housing (13.8 x 2.4 x 13.8)
    _add_box(bm, (sx, Y_TOP - 1.20, sz), (13.8, 2.40, 13.8), mat_idx=0, bevel=0.22)
    # Upper smoky translucent polycarbonate housing (13.4 x 2.6 x 13.4, slightly stepped)
    _add_box(bm, (sx, Y_TOP - 3.65, sz), (13.0, 2.55, 13.0), mat_idx=1, bevel=0.35)
    # Center LED window slot on Choc switch
    _add_box(bm, (sx, Y_TOP - 4.90, sz + 4.4), (5.0, 0.35, 1.6), mat_idx=4)
    # Signature Kailh Choc V1 Terracotta-Brown Dual-Bar Stem (extends 3.0mm forward!)
    _add_box(bm, (sx, Y_TOP - 6.20, sz), (9.6, 3.00, 4.4), mat_idx=2, bevel=0.15)
    # Twin dark keycap-leg slots recessed into front of Choc stem
    _add_box(bm, (sx - 2.85, Y_TOP - 7.65, sz), (1.25, 0.35, 3.05), mat_idx=0)
    _add_box(bm, (sx + 2.85, Y_TOP - 7.65, sz), (1.25, 0.35, 3.05), mat_idx=0)

    # --- 1b. SW1 Rear: FIXED Official C5333465 (CPG135001S30) Choc Hot-Swap Socket at (36.00, 4.35) ---
    # Pin 1 pad = (30.224, 5.45), Pin 2 pad = (41.776, 3.25), matching PG1350 holes (33.50, 5.45) & (38.50, 3.25)!
    _add_box(bm, (33.50 - 27.0, Y_BOT + 0.90, 5.45 + 6.0), (5.2, 1.80, 4.6), mat_idx=0, bevel=0.25)
    _add_box(bm, (38.50 - 27.0, Y_BOT + 0.90, 3.25 + 6.0), (5.4, 1.80, 4.6), mat_idx=0, bevel=0.25)
    _add_box(bm, (36.00 - 27.0, Y_BOT + 0.90, 4.35 + 6.0), (6.0, 1.80, 3.8), mat_idx=0, bevel=0.20)
    # Central Choc PCB locating peg protruding slightly on back
    _add_cyl(bm, (sx, Y_BOT + 0.45, sz), 1.65, 1.55, 0.90, axis="Y", segs=20, mat_idx=0)
    # 2 bright silver-plated brass spring-clip wings soldered onto ENIG pads!
    for px_s, py_s in ((30.224, 5.45), (41.776, 3.25)):
        _add_box(bm, (px_s - 27.0, Y_BOT + 0.55, py_s + 6.0), (2.45, 1.10, 2.25), mat_idx=4, bevel=0.10)
        _add_box(bm, (px_s - 27.0, Y_BOT + 0.16, py_s + 6.0), (2.85, 0.32, 2.55), mat_idx=7, bevel=0.06)

    # --- 2. SW2 / SW3 / SW4: C26638 3x4x2mm SMD Tact Switches (Front, Y = 10.80 -> 8.80) ---
    for px_t, py_t in ((15.5, 12.0), (22.5, 12.0), (19.0, 5.8)):
        tx, tz = px_t - 27.0, py_t + 6.0
        _add_box(bm, (tx, Y_TOP - 0.65, tz), (3.0, 1.30, 4.0), mat_idx=3, bevel=0.08)
        _add_box(bm, (tx, Y_TOP - 1.36, tz), (2.6, 0.16, 3.4), mat_idx=4, bevel=0.04)
        _add_box(bm, (tx, Y_TOP - 1.70, tz), (1.45, 0.60, 2.10), mat_idx=0, bevel=0.08)
        for s in (-1.0, +1.0):
            _add_box(bm, (tx + s * 1.95, Y_TOP - 0.16, tz), (0.85, 0.32, 1.60), mat_idx=7, bevel=0.04)

    # --- 3. SW_PWR: Official C109335 ALPS SSSS811101 Side-Slide Switch (Bottom, (51.40, 20.50), rot=270) ---
    swp_c = spec_by_ref.get("SW_PWR", {"x": 51.40, "y": 20.50})
    pwx, pwz = float(swp_c["x"]) - 27.0, float(swp_c["y"]) + 6.0
    # Stamped brushed stainless outer shell (2.6 X x 1.40 Y x 6.70 Z)
    _add_box(bm, (pwx, Y_BOT + 0.70, pwz), (2.60, 1.40, 6.70), mat_idx=4, bevel=0.10)
    # Black inner slider body
    _add_box(bm, (pwx + 0.35, Y_BOT + 0.65, pwz), (2.10, 1.18, 5.80), mat_idx=0)
    # Protruding black sliding actuator nub extending outward along +X (+1.3 .. +3.3 mm -> world X=+27.70)
    _add_box(bm, (pwx + 2.30, Y_BOT + 0.70, pwz + 0.60), (2.00, 1.10, 1.45), mat_idx=0, bevel=0.08)
    # True asymmetric 3 electrical pins (-2.25 / +0.75 / +2.25 in local -> +2.25 / -0.75 / -2.25 in Z!) + 4 anchor tabs
    for dz in (2.25, -0.75, -2.25):
        _add_box(bm, (pwx - 1.55, Y_BOT + 0.16, pwz + dz), (1.30, 0.32, 0.70), mat_idx=7, bevel=0.04)
    for dx_t in (-0.65, 1.55):
        for dz_t in (-3.65, 3.65):
            _add_box(bm, (pwx + dx_t, Y_BOT + 0.16, pwz + dz_t), (0.80, 0.32, 1.00), mat_idx=7, bevel=0.04)

    # --- 4. RSW1: Official C136662 (K2-1114SA-A4SW-06) Side-Actuated Reset Switch (Bottom, (51.80, 51.50), rot=270) ---
    rsw_c = spec_by_ref.get("RSW1", {"x": 51.80, "y": 51.50})
    rx, rz = float(rsw_c["x"]) - 27.0, float(rsw_c["y"]) + 6.0
    # 3.50 (X) x 1.65 (Y) x 4.80 (Z) side-actuated body + brushed metal cover + +X tactile plunger
    _add_box(bm, (rx, Y_BOT + 0.82, rz), (3.50, 1.64, 4.80), mat_idx=3, bevel=0.08)
    _add_box(bm, (rx - 0.10, Y_BOT + 0.90, rz), (3.30, 1.52, 3.80), mat_idx=4, bevel=0.05)
    # Side-facing black tactile plunger pointing toward +X (protrudes +0.85mm past body to world X=+27.40)
    _add_box(bm, (rx + 2.15, Y_BOT + 0.85, rz), (0.85, 1.15, 2.00), mat_idx=0, bevel=0.08)
    for dx_r in (-0.85, 0.85):
        for dz_r in (-2.60, 2.60):
            _add_box(bm, (rx + dx_r, Y_BOT + 0.16, rz + dz_r), (1.00, 0.32, 1.40), mat_idx=7, bevel=0.04)

    # --- 5. CN1: Official C272975 (A1254WR-S-2P) 1.25mm Ultra-Thin Battery Socket (Bottom, (43.50, 46.50)) ---
    cn1_c = spec_by_ref.get("CN1", {"x": 43.50, "y": 46.50})
    cnx, cnz = float(cn1_c["x"]) - 27.0, float(cn1_c["y"]) + 6.0
    _add_box(bm, (cnx, Y_BOT + 0.92, cnz), (4.60, 1.85, 4.80), mat_idx=3, bevel=0.08)
    _add_box(bm, (cnx, Y_BOT + 0.98, cnz + 1.90), (3.20, 1.20, 1.20), mat_idx=0)
    for dx_p in (-0.625, 0.625):
        _add_box(bm, (cnx + dx_p, Y_BOT + 0.95, cnz + 1.70), (0.32, 0.32, 1.20), mat_idx=6)
        _add_box(bm, (cnx + dx_p, Y_BOT + 0.22, cnz - 2.55), (0.50, 0.36, 0.90), mat_idx=7)
    # MP1/MP2 silver mechanical anchor tabs at (cnx ± 3.25, cnz + 2.55)
    for s in (-1.0, +1.0):
        _add_box(bm, (cnx + s * 3.25, Y_BOT + 0.40, cnz + 2.55), (1.80, 0.75, 2.80), mat_idx=4, bevel=0.05)

    # --- 6. J_EXP: Official C9900022998 2x4P 2.54mm SMD Expansion Header (Bottom, (14.50, 8.50)) ---
    jexp_c = spec_by_ref.get("J_EXP", {"x": 14.50, "y": 8.50})
    jx, jz = float(jexp_c["x"]) - 27.0, float(jexp_c["y"]) + 6.0
    _add_box(bm, (jx, Y_BOT + 1.10, jz), (10.16, 2.20, 5.08), mat_idx=0, bevel=0.14)
    for col in range(4):
        px_e = (float(jexp_c["x"]) - 3.81 + col * 2.54) - 27.0
        for dy_e, dir_z in ((3.073, +1.0), (-3.073, -1.0)):
            pz_e = float(jexp_c["y"]) + dy_e + 6.0
            _add_box(bm, (px_e, Y_BOT + 2.35, jz + dir_z * 1.27), (0.64, 2.65, 0.64), mat_idx=5, bevel=0.05)
            _add_box(bm, (px_e, Y_BOT + 0.20, pz_e), (0.95, 0.38, 1.90), mat_idx=7, bevel=0.05)

    # --- 7. J_LCD 1x8P Header Rear Solder Tips (Bottom, x=51.9, y=28.31..46.09) ---
    for i in range(8):
        py_l = 46.09 - i * 2.54
        _add_solder_fillet(bm, 51.9, py_l, Y_BOT, +1.0, r_base=0.68, h=0.62, mat_idx=7)
        _add_box(bm, (51.9 - 27.0, Y_BOT + 1.05, py_l + 6.0), (0.64, 2.10, 0.64), mat_idx=5)

    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    return _new_obj("PCBA_Switches_Connectors", bm, mat_list, parent)


def build_lcd_module_2p0(mats: MatBank, parent: bpy.types.Object) -> tuple[bpy.types.Object, bpy.types.Object]:
    """Build REAL Goldenmorning GMT020-02-8P VER:1.21 2.0" ST7789V 4:3 IPS Module on REAL flush 2.54 mm header."""
    # Part A: Real flush 1x8P 2.54 mm black header spanning carrier front (Y_TOP=11.60) to LCD PCB back (9.06)
    bm_h = bmesh.new()
    hdr_h = _CFG.lcd_hdr_h                               # 2.54 mm
    lcd_pcb_y1 = Y_TOP - hdr_h                           # 9.06 mm
    lcd_pcb_y0 = lcd_pcb_y1 - 1.20                       # 7.86 mm
    lcd_glass_y0 = lcd_pcb_y0 - 2.80                     # 5.06 mm
    for i in range(8):
        py_l = 46.09 - i * 2.54
        cx, cz = 51.9 - 27.0, py_l + 6.0
        _add_box(bm_h, (cx, Y_TOP - 0.5 * hdr_h, cz), (2.48, hdr_h, 2.48), mat_idx=0, bevel=0.10)
        pin_y0, pin_y1 = lcd_pcb_y0 - 1.40, Y_TOP + 0.10
        _add_box(bm_h, (cx, 0.5 * (pin_y0 + pin_y1), cz), (0.64, pin_y1 - pin_y0, 0.64), mat_idx=1)
    bmesh.ops.recalc_face_normals(bm_h, faces=bm_h.faces)
    obj_hdr = _new_obj("PCBA_J_LCD_Header", bm_h, [mats.plastic_black, mats.gold], parent)

    # Part B: Removable REAL 62.0 x 37.1 mm GMT020-02-8P IPS Module
    bm = bmesh.new()
    uv_layer = bm.loops.layers.uv.new("UVMap")
    mat_list = [
        mats.lcd_pcb,
        mats.gold,
        mats.steel,
        mats.lcd_glass,
        mats.mac_screen,
        mats.kapton,
        mats.epoxy_black,
        mats.solder,
    ]

    # Blue GMT020-02-8P PCB (62.00 x 1.20 x 37.10, centered X=-3.30, Z=42.84, Y in [7.86, 9.06])
    _add_box(bm, (-3.30, 0.5 * (lcd_pcb_y0 + lcd_pcb_y1), 42.84), (62.00, 1.20, 37.10), mat_idx=0, bevel=0.18)
    # 4 corner Φ2.50mm mounting holes (58.0 x 28.0 mm spacing around X=-3.30, Z=42.84) with ENIG gold rings
    for sx_h in (-29.0, 29.0):
        for sz_h in (-14.0, 14.0):
            _add_cyl(bm, (-3.30 + sx_h, 0.5 * (lcd_pcb_y0 + lcd_pcb_y1), 42.84 + sz_h), 1.95, 1.95, 1.24, axis="Y", segs=18, mat_idx=1)
            _add_cyl(bm, (-3.30 + sx_h, 0.5 * (lcd_pcb_y0 + lcd_pcb_y1), 42.84 + sz_h), 1.25, 1.25, 1.28, axis="Y", segs=18, mat_idx=6)

    # 8 ENIG gold pads on right edge of LCD PCB + front solder fillets
    for i in range(8):
        py_l = 46.09 - i * 2.54
        _add_cyl(bm, (51.9 - 27.0, lcd_pcb_y0 - 0.04, py_l + 6.0), 0.85, 0.85, 0.12, axis="Y", segs=16, mat_idx=1)
        _add_solder_fillet(bm, 51.9, py_l, lcd_pcb_y0, -1.0, r_base=0.60, h=0.45, mat_idx=7)

    # Rear SMD components on back of LCD PCB (Y = 9.06 .. 10.46, right side near header)
    _add_box(bm, (13.0, lcd_pcb_y1 + 0.70, 48.0), (2.9, 1.40, 1.8), mat_idx=6, bevel=0.06)
    _add_box(bm, (13.0, lcd_pcb_y1 + 0.60, 39.0), (2.9, 1.20, 1.8), mat_idx=6, bevel=0.06)
    for dz in (44.0, 41.8, 36.2, 34.0):
        _add_box(bm, (13.0, lcd_pcb_y1 + 0.27, dz), (1.6, 0.54, 0.80), mat_idx=6)

    # Amber Kapton FPC flex cable looping from left chin of IPS glass around onto back of LCD PCB
    _add_box(bm, (-27.8, lcd_pcb_y0 - 0.25, 42.84), (2.4, 2.80, 18.0), mat_idx=5, bevel=0.08)

    # Brushed metal LCD BL frame (51.20 x 2.58 x 35.70, Y in [5.28, 7.86])
    _add_box(bm, (-3.30, lcd_pcb_y0 - 1.29, 42.84), (51.20, 2.58, 35.70), mat_idx=2, bevel=0.18)
    # Glossy obsidian glass front face (50.6 x 0.24 x 35.1, Y in [5.06, 5.30])
    _add_box(bm, (-3.30, lcd_glass_y0 + 0.12, 42.84), (50.60, 0.24, 35.10), mat_idx=3, bevel=0.06)

    # Backlit 4:3 Active IPS Display Plane (40.80 x 30.60 mm, exact GMT020-02-8P center X=-0.54, Z=42.84, Y=5.03)
    hw, hh = 20.40, 15.30
    y_scr = lcd_glass_y0 - 0.03
    vs0 = bm.verts.new((-0.54 - hw, y_scr, 42.84 - hh))
    vs1 = bm.verts.new((-0.54 + hw, y_scr, 42.84 - hh))
    vs2 = bm.verts.new((-0.54 + hw, y_scr, 42.84 + hh))
    vs3 = bm.verts.new((-0.54 - hw, y_scr, 42.84 + hh))
    f_scr = bm.faces.new([vs0, vs1, vs2, vs3])
    f_scr.material_index = 4
    for lp, uv in zip(f_scr.loops, [(0.0, 0.0), (1.0, 0.0), (1.0, 1.0), (0.0, 1.0)]):
        lp[uv_layer].uv = uv

    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    obj_lcd = _new_obj("PCBA_LCD_2p0_Module", bm, mat_list, parent)
    return obj_hdr, obj_lcd


def build_full_pcba_assembly(parent_name: str = "PCBA_Root", include_lcd: bool = True) -> dict[str, bpy.types.Object]:
    """Create a complete 30-component photorealistic PCBA assembly under `parent_name`.

    Returns dict of created objects:
      root, board, u1, u2, passives, switches, j_lcd_header, lcd_module (optional)
    """
    spec = json.loads(SPEC_PATH.read_text(encoding="utf-8"))
    mats = MatBank()
    root = bpy.data.objects.new(parent_name, None)
    bpy.context.collection.objects.link(root)

    u1_spec = next(c for c in spec["components"] if c["ref"] == "U1")
    board = build_carrier_pcb_mesh(mats, root)
    u1 = build_promicro_u1(mats, root, u1_spec)
    u2 = build_w25q128_u2(mats, root, spec)
    passives = build_smd_passives_and_leds(mats, root, spec)
    switches = build_switches_and_connectors(mats, root, spec)
    j_hdr, lcd_mod = build_lcd_module_2p0(mats, root)
    if not include_lcd:
        lcd_mod.hide_render = True
        lcd_mod.hide_viewport = True

    return {
        "root": root,
        "board": board,
        "u1": u1,
        "u2": u2,
        "passives": passives,
        "switches": switches,
        "j_lcd_header": j_hdr,
        "lcd_module": lcd_mod,
    }
