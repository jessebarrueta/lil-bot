#!/usr/bin/env python3
"""
Render a studio product-photography hero image of Lil Bot (Radio / 02)
directly from the SolidCraft STL meshes using Blender Cycles.

Usage:
  /Applications/Blender.app/Contents/MacOS/Blender --background \
    --python scripts/render-hero-blender.py -- \
    --out dist/order/radio-concept.png --samples 256 --res 1536x1024
"""

import argparse
import glob
import math
import os
import struct
import sys
import zlib

import bmesh
import bpy
from mathutils import Euler, Matrix, Vector


def parse_args():
    argv = sys.argv
    if "--" in argv:
        argv = argv[argv.index("--") + 1 :]
    else:
        argv = []
    parser = argparse.ArgumentParser()
    parser.add_argument(
        "--mesh-dir",
        default="/Users/jessebarrueta/Documents/Personal/lil-bot/dist/assets/meshes",
    )
    parser.add_argument(
        "--out",
        default="/Users/jessebarrueta/.gemini/antigravity/brain/b37dbadf-29f8-4d29-8f7a-1e61a8db6dc7/scratch/hero_draft.png",
    )
    parser.add_argument("--save-blend", default="")
    parser.add_argument("--samples", type=int, default=64)
    parser.add_argument("--res", default="1536x1024")
    parser.add_argument("--eye-mood", default="curious", choices=["curious", "playful", "happy"])
    parser.add_argument("--dial-deg", type=float, default=26.0)
    return parser.parse_args(argv)


def srgb_to_linear(c):
    if c <= 0.04045:
        return c / 12.92
    return ((c + 0.055) / 1.055) ** 2.4


def hex_to_rgba(h, alpha=1.0):
    h = h.lstrip("#")
    r = srgb_to_linear(int(h[0:2], 16) / 255.0)
    g = srgb_to_linear(int(h[2:4], 16) / 255.0)
    b = srgb_to_linear(int(h[4:6], 16) / 255.0)
    return (r, g, b, alpha)


def set_input(node, name, value):
    if name in node.inputs:
        node.inputs[name].default_value = value


def write_png(filepath, width, height, rgba_bytes):
    """Minimal pure-Python RGBA PNG writer (no PIL dependency)."""
    def chunk(tag, data):
        crc = zlib.crc32(tag + data) & 0xFFFFFFFF
        return struct.pack("!I", len(data)) + tag + data + struct.pack("!I", crc)

    raw = bytearray()
    stride = width * 4
    for y in range(height):
        raw.append(0)
        start = y * stride
        raw.extend(rgba_bytes[start : start + stride])

    ihdr = struct.pack("!IIBBBBB", width, height, 8, 6, 0, 0, 0)
    png = b"\x89PNG\r\n\x1a\n"
    png += chunk(b"IHDR", ihdr)
    png += chunk(b"IDAT", zlib.compress(bytes(raw), 6))
    png += chunk(b"IEND", b"")
    os.makedirs(os.path.dirname(filepath), exist_ok=True)
    with open(filepath, "wb") as f:
        f.write(png)


def generate_oled_texture(filepath, mood="curious"):
    """
    Generate a crisp 128x64 monochrome OLED pixel-matrix face texture (upscaled 8x -> 1024x512)
    with authentic dark pixel pitch and warm ivory phosphor glow.
    """
    gw, gh = 128, 64
    scale = 8
    W, H = gw * scale, gh * scale

    grid = [[0.0] * gw for _ in range(gh)]

    def draw_rounded_rect(x0, y0, x1, y1, r):
        for y in range(max(0, int(y0)), min(gh, int(y1) + 1)):
            for x in range(max(0, int(x0)), min(gw, int(x1) + 1)):
                cx = min(max(x + 0.5, x0 + r), x1 - r)
                cy = min(max(y + 0.5, y0 + r), y1 - r)
                if math.hypot((x + 0.5) - cx, (y + 0.5) - cy) <= r:
                    grid[y][x] = 1.0

    def clear_rect(x0, y0, x1, y1):
        for y in range(max(0, int(y0)), min(gh, int(y1) + 1)):
            for x in range(max(0, int(x0)), min(gw, int(x1) + 1)):
                grid[y][x] = 0.0

    if mood == "curious":
        # Friendly, crisp Lil Bot Studio eyes with subtle gaze toward camera
        eye_w, eye_h = 20, 28
        cy = 32
        for cx in (39, 85):
            draw_rounded_rect(cx - eye_w / 2, cy - eye_h / 2, cx + eye_w / 2, cy + eye_h / 2, 5.5)
    elif mood == "playful":
        eye_w, eye_h = 21, 21
        cy = 35
        for cx in (39, 85):
            draw_rounded_rect(cx - eye_w / 2, cy - eye_h / 2, cx + eye_w / 2, cy + eye_h / 2, 5.5)
            clear_rect(cx - eye_w / 2 - 1, cy - eye_h / 2 - 1, cx + eye_w / 2 + 1, cy - 3)
            draw_rounded_rect(cx - eye_w / 2, cy - 11, cx + eye_w / 2, cy - 8, 1.0)
    else:
        for cx in (39, 85):
            for y in range(gh):
                for x in range(gw):
                    d = math.hypot(x - cx, y - 37)
                    if 9.5 <= d <= 14.0 and y <= 37:
                        grid[y][x] = 1.0

    bg = (2, 3, 3)
    dim_grid = (5, 7, 6)
    fg = (255, 238, 194)  # Warm ivory-amber OLED phosphor glow

    buf = bytearray(W * H * 4)
    for py in range(H):
        gy = py // scale
        ly = py % scale
        row_off = py * W * 4
        for px in range(W):
            gx = px // scale
            lx = px % scale
            in_cell = (1 <= lx <= scale - 2) and (1 <= ly <= scale - 2)
            lit = grid[gy][gx] > 0.5
            if lit and in_cell:
                r, g, b = fg
            elif lit:
                r, g, b = (110, 100, 82)
            elif in_cell:
                r, g, b = dim_grid
            else:
                r, g, b = bg
            i = row_off + px * 4
            buf[i] = r
            buf[i + 1] = g
            buf[i + 2] = b
            buf[i + 3] = 255

    write_png(filepath, W, H, buf)
    return filepath


def configure_cycles(scene, samples, width, height):
    scene.render.engine = "CYCLES"
    scene.cycles.samples = samples
    scene.cycles.use_adaptive_sampling = True
    scene.cycles.adaptive_threshold = 0.012
    scene.cycles.use_denoising = True
    try:
        scene.cycles.denoiser = "OPENIMAGEDENOISE"
        scene.cycles.denoising_input_passes = "RGB_ALBEDO_NORMAL"
    except Exception:
        pass

    scene.cycles.max_bounces = 12
    scene.cycles.diffuse_bounces = 6
    scene.cycles.glossy_bounces = 6
    scene.cycles.transmission_bounces = 8
    scene.cycles.transparent_max_bounces = 8
    scene.cycles.volume_bounces = 2
    scene.cycles.sample_clamp_indirect = 10.0

    try:
        prefs = bpy.context.preferences.addons["cycles"].preferences
        prefs.compute_device_type = "METAL"
        prefs.get_devices()
        gpu_found = False
        for d in prefs.devices:
            if d.type == "METAL":
                d.use = True
                gpu_found = True
            else:
                d.use = False
        scene.cycles.device = "GPU" if gpu_found else "CPU"
        print(f"Cycles device: {'METAL GPU' if gpu_found else 'CPU'}")
    except Exception as e:
        scene.cycles.device = "CPU"
        print(f"Cycles device fallback CPU ({e})")

    scene.render.resolution_x = width
    scene.render.resolution_y = height
    scene.render.resolution_percentage = 100
    scene.render.image_settings.file_format = "PNG"
    scene.render.image_settings.color_mode = "RGB"
    scene.render.image_settings.color_depth = "8"

    scene.view_settings.view_transform = "AgX"
    try:
        scene.view_settings.look = "AgX - Medium High Contrast"
    except Exception:
        scene.view_settings.look = "None"
    scene.view_settings.exposure = -0.10


def new_node_material(name):
    mat = bpy.data.materials.new(name)
    if mat.node_tree is None:
        mat.use_nodes = True
    nt = mat.node_tree
    nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])
    return mat, nt, bsdf, out


def make_matte_pla_material(
    name,
    hex_color,
    roughness=0.48,
    subsurface=0.04,
    layer_bump_strength=0.024,
    grain_strength=0.030,
    coat=0.0,
):
    mat, nt, bsdf, _ = new_node_material(name)

    set_input(bsdf, "Base Color", hex_to_rgba(hex_color))
    set_input(bsdf, "Metallic", 0.0)
    set_input(bsdf, "IOR", 1.46)
    set_input(bsdf, "Specular IOR Level", 0.42)
    set_input(bsdf, "Subsurface Weight", subsurface)
    set_input(bsdf, "Subsurface Scale", 0.0022)
    set_input(bsdf, "Coat Weight", coat)
    set_input(bsdf, "Coat Roughness", 0.22)

    tex_coord = nt.nodes.new("ShaderNodeTexCoord")

    # Fine matte polymer micro-grain
    noise_grain = nt.nodes.new("ShaderNodeTexNoise")
    noise_grain.inputs["Scale"].default_value = 980.0
    noise_grain.inputs["Detail"].default_value = 6.0
    noise_grain.inputs["Roughness"].default_value = 0.65
    nt.links.new(tex_coord.outputs["Object"], noise_grain.inputs["Vector"])

    rough_map = nt.nodes.new("ShaderNodeMapRange")
    rough_map.inputs["From Min"].default_value = 0.25
    rough_map.inputs["From Max"].default_value = 0.75
    rough_map.inputs["To Min"].default_value = max(0.18, roughness - 0.05)
    rough_map.inputs["To Max"].default_value = min(0.85, roughness + 0.05)
    nt.links.new(noise_grain.outputs["Fac"], rough_map.inputs["Value"])
    nt.links.new(rough_map.outputs["Result"], bsdf.inputs["Roughness"])

    # Subtle 0.20mm FDM layer lines along Z
    sep_xyz = nt.nodes.new("ShaderNodeSeparateXYZ")
    nt.links.new(tex_coord.outputs["Object"], sep_xyz.inputs["Vector"])

    mult_z = nt.nodes.new("ShaderNodeMath")
    mult_z.operation = "MULTIPLY"
    mult_z.inputs[1].default_value = 2.0 * math.pi / 0.00020
    nt.links.new(sep_xyz.outputs["Z"], mult_z.inputs["Value"])

    sin_z = nt.nodes.new("ShaderNodeMath")
    sin_z.operation = "SINE"
    nt.links.new(mult_z.outputs["Value"], sin_z.inputs["Value"])

    bump_layers = nt.nodes.new("ShaderNodeBump")
    bump_layers.inputs["Strength"].default_value = layer_bump_strength
    bump_layers.inputs["Distance"].default_value = 0.00004
    nt.links.new(sin_z.outputs["Value"], bump_layers.inputs["Height"])

    bump_grain = nt.nodes.new("ShaderNodeBump")
    bump_grain.inputs["Strength"].default_value = grain_strength
    bump_grain.inputs["Distance"].default_value = 0.00008
    nt.links.new(noise_grain.outputs["Fac"], bump_grain.inputs["Height"])
    nt.links.new(bump_layers.outputs["Normal"], bump_grain.inputs["Normal"])

    nt.links.new(bump_grain.outputs["Normal"], bsdf.inputs["Normal"])
    return mat


def make_sg90_servo_material(name="SG90_Translucent_Blue"):
    """Authentic translucent cobalt-blue polycarbonate TowerPro SG90 shell with volumetric tint."""
    mat, nt, bsdf, out = new_node_material(name)

    set_input(bsdf, "Base Color", hex_to_rgba("#1A4CE0"))
    set_input(bsdf, "Metallic", 0.0)
    set_input(bsdf, "Roughness", 0.14)
    set_input(bsdf, "IOR", 1.56)
    set_input(bsdf, "Specular IOR Level", 0.58)
    set_input(bsdf, "Transmission Weight", 0.68)
    set_input(bsdf, "Coat Weight", 0.45)
    set_input(bsdf, "Coat Roughness", 0.06)

    # Real volumetric cobalt absorption so thick corners look rich royal blue while thin walls reveal internal motor/gears
    vol = nt.nodes.new("ShaderNodeVolumeAbsorption")
    vol.inputs["Color"].default_value = hex_to_rgba("#09289C")
    vol.inputs["Density"].default_value = 95.0
    nt.links.new(vol.outputs["Volume"], out.inputs["Volume"])
    return mat


def make_simple_material(name, hex_color, metallic=0.0, roughness=0.35, coat=0.0):
    mat, _, bsdf, _ = new_node_material(name)
    set_input(bsdf, "Base Color", hex_to_rgba(hex_color))
    set_input(bsdf, "Metallic", metallic)
    set_input(bsdf, "Roughness", roughness)
    set_input(bsdf, "Coat Weight", coat)
    return mat


def make_oled_glass_material(name="OLED_Glass"):
    mat, _, bsdf, _ = new_node_material(name)
    set_input(bsdf, "Base Color", hex_to_rgba("#010202"))
    set_input(bsdf, "Roughness", 0.08)
    set_input(bsdf, "IOR", 1.46)
    set_input(bsdf, "Specular IOR Level", 0.14)
    set_input(bsdf, "Coat Weight", 0.22)
    set_input(bsdf, "Coat Roughness", 0.05)
    return mat


def make_oled_emissive_material(tex_path, name="OLED_Face_Emissive"):
    mat, nt, bsdf, _ = new_node_material(name)

    tex = nt.nodes.new("ShaderNodeTexImage")
    img = bpy.data.images.load(tex_path)
    img.colorspace_settings.name = "sRGB"
    tex.image = img
    tex.interpolation = "Linear"

    set_input(bsdf, "Base Color", hex_to_rgba("#010202"))
    set_input(bsdf, "Roughness", 0.08)
    set_input(bsdf, "IOR", 1.46)
    set_input(bsdf, "Specular IOR Level", 0.14)
    set_input(bsdf, "Coat Weight", 0.20)
    set_input(bsdf, "Coat Roughness", 0.05)
    set_input(bsdf, "Emission Strength", 5.2)
    nt.links.new(tex.outputs["Color"], bsdf.inputs["Emission Color"])
    return mat


def clean_cad_stl(obj, split_angle_deg=34.0):
    """Weld STL duplicate vertices, smooth curved fillets, and keep crisp CAD edges."""
    mesh = obj.data
    bm = bmesh.new()
    bm.from_mesh(mesh)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-5)
    for f in bm.faces:
        f.smooth = True
    bm.to_mesh(mesh)
    bm.free()
    mesh.update()

    mod = obj.modifiers.new(name="EdgeSplit", type="EDGE_SPLIT")
    mod.use_edge_angle = True
    mod.split_angle = math.radians(split_angle_deg)
    mod.use_edge_sharp = False


def add_rounded_box(scene, name, center, size, mat, bevel_width=0.0007, segments=3):
    mesh = bpy.data.meshes.new(name)
    obj = bpy.data.objects.new(name, mesh)
    scene.collection.objects.link(obj)
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    bmesh.ops.scale(bm, vec=Vector(size), verts=bm.verts)
    for f in bm.faces:
        f.smooth = True
    bm.to_mesh(mesh)
    bm.free()
    obj.location = Vector(center)
    obj.data.materials.append(mat)
    if bevel_width > 0:
        bev = obj.modifiers.new("Bevel", "BEVEL")
        bev.width = bevel_width
        bev.segments = segments
        bev.limit_method = "ANGLE"
        bev.angle_limit = math.radians(30.0)
    es = obj.modifiers.new("EdgeSplit", "EDGE_SPLIT")
    es.use_edge_angle = True
    es.split_angle = math.radians(35.0)
    return obj


def add_cylinder(scene, name, center, radius, depth, axis, mat, bevel_width=0.0002):
    mesh = bpy.data.meshes.new(name)
    obj = bpy.data.objects.new(name, mesh)
    scene.collection.objects.link(obj)
    bm = bmesh.new()
    bmesh.ops.create_cone(
        bm, cap_ends=True, cap_tris=False, segments=32, radius1=radius, radius2=radius, depth=depth
    )
    for f in bm.faces:
        f.smooth = True
    bm.to_mesh(mesh)
    bm.free()
    obj.location = Vector(center)
    if axis == "X":
        obj.rotation_euler = Euler((0.0, math.pi / 2.0, 0.0), "XYZ")
    elif axis == "Y":
        obj.rotation_euler = Euler((math.pi / 2.0, 0.0, 0.0), "XYZ")
    obj.data.materials.append(mat)
    if bevel_width > 0:
        bev = obj.modifiers.new("Bevel", "BEVEL")
        bev.width = bevel_width
        bev.segments = 2
        bev.limit_method = "ANGLE"
        bev.angle_limit = math.radians(40.0)
    es = obj.modifiers.new("EdgeSplit", "EDGE_SPLIT")
    es.use_edge_angle = True
    es.split_angle = math.radians(35.0)
    return obj


def add_m2_screw(scene, name, pos, axis, mat_steel, mat_slot):
    """Realistic M2 stainless pan-head screw with recessed cross/socket drive."""
    head_r = 0.00185
    head_h = 0.0012
    add_cylinder(scene, f"{name}_head", pos, head_r, head_h, axis, mat_steel, bevel_width=0.00028)

    # Dark cross recess on the exposed face
    offset = Vector((0, 0, 0))
    if axis == "X":
        offset = Vector((head_h * 0.52, 0, 0))
        s1 = (0.00025, 0.0019, 0.00042)
        s2 = (0.00025, 0.00042, 0.0019)
    elif axis == "Y+":
        offset = Vector((0, head_h * 0.52, 0))
        s1 = (0.0019, 0.00025, 0.00042)
        s2 = (0.00042, 0.00025, 0.0019)
        axis = "Y"
    elif axis == "Y-":
        offset = Vector((0, -head_h * 0.52, 0))
        s1 = (0.0019, 0.00025, 0.00042)
        s2 = (0.00042, 0.00025, 0.0019)
        axis = "Y"
    else:
        return
    add_rounded_box(scene, f"{name}_slot1", Vector(pos) + offset, s1, mat_slot, bevel_width=0.00005, segments=1)
    add_rounded_box(scene, f"{name}_slot2", Vector(pos) + offset, s2, mat_slot, bevel_width=0.00005, segments=1)


def build_detailed_sg90_servo(
    scene, name, cx, zc, side_sign, mat_blue, mat_motor, mat_pcb, mat_gear, mat_steel, mat_slot
):
    """
    Build an accurate TowerPro SG90 micro-servo seated flush on the thigh face at y = side_sign * 41.0mm.
    Exact dimensions matched to r02_mj_thigh_servos_L/R:
      X span: 22.5 mm centered at cx (output shaft at cx + 5.65 mm)
      Z span: 12.2 mm centered at zc
      Y span: inner boss y = 34..41 mm, flange ears y = 41.0..43.5 mm, main housing y = 41.0..59.2 mm
    """
    s = side_sign  # +1 for Left (+Y), -1 for Right (-Y)
    # 1. Main lower/mid blue translucent case (from thigh outer wall y=41.0 to tail y=58.8mm)
    # Split into main body + slightly recessed bottom cap seam so it looks authentically injection-molded
    add_rounded_box(
        scene, f"{name}_body_main",
        center=(cx, s * 0.0488, zc),
        size=(0.0225, 0.0156, 0.0122),
        mat=mat_blue, bevel_width=0.00075, segments=3,
    )
    add_rounded_box(
        scene, f"{name}_tail_cap",
        center=(cx, s * 0.0580, zc),
        size=(0.0221, 0.0036, 0.0118),
        mat=mat_blue, bevel_width=0.00055, segments=2,
    )
    # 2. Inner gear-head housing tucked inside the thigh pocket (y = 35.0..41.2mm)
    add_rounded_box(
        scene, f"{name}_gear_cap",
        center=(cx, s * 0.0384, zc),
        size=(0.0220, 0.0056, 0.0118),
        mat=mat_blue, bevel_width=0.0006, segments=2,
    )
    # 3. Signature TowerPro SG90 mounting flange ears (32.2mm wide along X, 2.4mm thick along Y)
    add_rounded_box(
        scene, f"{name}_flange",
        center=(cx, s * 0.0422, zc),
        size=(0.0322, 0.0024, 0.0120),
        mat=mat_blue, bevel_width=0.00045, segments=2,
    )
    # Two stainless M2 flange mounting screws (pointing outward along +/-Y)
    for dx in (-0.0136, 0.0136):
        add_m2_screw(
            scene, f"{name}_ear_screw_{'f' if dx > 0 else 'b'}",
            pos=(cx + dx, s * 0.0436, zc),
            axis="Y+" if s > 0 else "Y-",
            mat_steel=mat_steel, mat_slot=mat_slot,
        )

    # 4. Stepped cylindrical output gear boss on the inner side (aligned with joint shaft at cx + 5.65mm)
    shaft_x = cx + 0.00565
    add_cylinder(
        scene, f"{name}_gear_boss",
        center=(shaft_x, s * 0.0348, zc),
        radius=0.0056, depth=0.0038, axis="Y", mat=mat_blue, bevel_width=0.0003,
    )
    # Small white nylon spline collar peeking at the joint
    add_cylinder(
        scene, f"{name}_spline",
        center=(shaft_x, s * 0.0332, zc),
        radius=0.0024, depth=0.0022, axis="Y", mat=mat_gear, bevel_width=0.00015,
    )

    # 5. Internal hardware visible through the translucent polycarbonate blue housing!
    # Brushed steel DC micro-motor cylinder (back half of servo)
    add_cylinder(
        scene, f"{name}_dc_motor",
        center=(cx - 0.0048, s * 0.0496, zc),
        radius=0.0047, depth=0.0125, axis="Y", mat=mat_motor, bevel_width=0.0002,
    )
    # White nylon reduction gear stack (front half of servo, near shaft)
    add_cylinder(
        scene, f"{name}_gear1",
        center=(shaft_x, s * 0.0445, zc),
        radius=0.0046, depth=0.0042, axis="Y", mat=mat_gear, bevel_width=0.0001,
    )
    add_cylinder(
        scene, f"{name}_gear2",
        center=(cx + 0.0005, s * 0.0462, zc),
        radius=0.0036, depth=0.0035, axis="Y", mat=mat_gear, bevel_width=0.0001,
    )
    # Tiny dark-green controller PCB inside the tail cap
    add_rounded_box(
        scene, f"{name}_pcb",
        center=(cx, s * 0.0568, zc),
        size=(0.0195, 0.0014, 0.0095),
        mat=mat_pcb, bevel_width=0.0001, segments=1,
    )


def add_servo_wire_ribbon(scene, name, points, mats_rgb):
    """Clean 3-strand SG90 servo wire ribbon (brown / red / orange) curving gently into the lower torso."""
    for idx, (mat, offset_x) in enumerate(zip(mats_rgb, (-0.0011, 0.0, 0.0011))):
        curve_data = bpy.data.curves.new(f"{name}_strand_{idx}", type="CURVE")
        curve_data.dimensions = "3D"
        curve_data.bevel_depth = 0.00052
        curve_data.bevel_resolution = 4
        curve_data.resolution_u = 20

        spline = curve_data.splines.new("BEZIER")
        spline.bezier_points.add(len(points) - 1)
        for i, p in enumerate(points):
            bp = spline.bezier_points[i]
            bp.co = Vector((p[0] + offset_x, p[1], p[2]))
            bp.handle_left_type = "AUTO"
            bp.handle_right_type = "AUTO"

        obj = bpy.data.objects.new(f"{name}_strand_{idx}", curve_data)
        scene.collection.objects.link(obj)
        obj.data.materials.append(mat)


def build_cyclorama(scene):
    """Warm editorial matte paper studio sweep."""
    mesh = bpy.data.meshes.new("StudioBackdrop")
    obj = bpy.data.objects.new("StudioBackdrop", mesh)
    scene.collection.objects.link(obj)

    bm = bmesh.new()
    width = 2.8
    pts = [(0.95, 0.0), (0.0, 0.0), (-0.18, 0.0)]
    r = 0.36
    cx, cz = -0.18, r
    steps = 24
    for i in range(1, steps + 1):
        a = -math.pi / 2.0 - (math.pi / 2.0) * (i / steps)
        pts.append((cx + r * math.cos(a), cz + r * math.sin(a)))
    pts.append((cx - r, 1.40))

    rows = []
    for x_p, z_p in pts:
        v_left = bm.verts.new((x_p, -width / 2.0, z_p))
        v_right = bm.verts.new((x_p, width / 2.0, z_p))
        rows.append((v_left, v_right))

    for i in range(len(rows) - 1):
        f = bm.faces.new((rows[i][0], rows[i][1], rows[i + 1][1], rows[i + 1][0]))
        f.smooth = True

    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(mesh)
    bm.free()

    obj.rotation_euler = Euler((0.0, 0.0, math.radians(35.0)), "XYZ")

    mat, nt, bsdf, _ = new_node_material("Backdrop_WarmPaper")
    set_input(bsdf, "Base Color", hex_to_rgba("#BAB0A5"))
    set_input(bsdf, "Roughness", 0.90)
    set_input(bsdf, "Specular IOR Level", 0.14)

    tc = nt.nodes.new("ShaderNodeTexCoord")
    noise = nt.nodes.new("ShaderNodeTexNoise")
    noise.inputs["Scale"].default_value = 340.0
    noise.inputs["Detail"].default_value = 4.0
    nt.links.new(tc.outputs["Object"], noise.inputs["Vector"])

    bump = nt.nodes.new("ShaderNodeBump")
    bump.inputs["Strength"].default_value = 0.014
    bump.inputs["Distance"].default_value = 0.0001
    nt.links.new(noise.outputs["Fac"], bump.inputs["Height"])
    nt.links.new(bump.outputs["Normal"], bsdf.inputs["Normal"])

    obj.data.materials.append(mat)
    return obj


def add_area_light(scene, name, location, target, energy, color_hex, size_x, size_y, spread_deg=95.0):
    ld = bpy.data.lights.new(name=name, type="AREA")
    ld.energy = energy
    ld.shape = "RECTANGLE"
    ld.size = size_x
    ld.size_y = size_y
    rgb = hex_to_rgba(color_hex)
    ld.color = (rgb[0], rgb[1], rgb[2])
    if hasattr(ld, "spread"):
        ld.spread = math.radians(spread_deg)

    obj = bpy.data.objects.new(name=name, object_data=ld)
    scene.collection.objects.link(obj)
    obj.location = Vector(location)
    direction = Vector(target) - obj.location
    obj.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()
    return obj


def build_oled_face_plane(scene, tex_path):
    w = 0.0280
    h = 0.0146
    x = 0.03208
    z_center = 0.1070

    mesh = bpy.data.meshes.new("OLED_Face_Plane")
    obj = bpy.data.objects.new("OLED_Face_Plane", mesh)
    scene.collection.objects.link(obj)

    bm = bmesh.new()
    v0 = bm.verts.new((x, -w / 2.0, z_center - h / 2.0))
    v1 = bm.verts.new((x, +w / 2.0, z_center - h / 2.0))
    v2 = bm.verts.new((x, +w / 2.0, z_center + h / 2.0))
    v3 = bm.verts.new((x, -w / 2.0, z_center + h / 2.0))
    face = bm.faces.new((v0, v1, v2, v3))

    uv_layer = bm.loops.layers.uv.new("UVMap")
    for loop, uv in zip(face.loops, [(0.0, 0.0), (1.0, 0.0), (1.0, 1.0), (0.0, 1.0)]):
        loop[uv_layer].uv = uv

    bm.to_mesh(mesh)
    bm.free()

    obj.data.materials.append(make_oled_emissive_material(tex_path))
    return obj


def main():
    args = parse_args()
    width, height = [int(x) for x in args.res.lower().split("x")]

    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    configure_cycles(scene, args.samples, width, height)

    # Subtle neutral warm studio ambient
    world = bpy.data.worlds.new("StudioWorld")
    scene.world = world
    bg = world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs["Color"].default_value = hex_to_rgba("#CFC7BC")
        bg.inputs["Strength"].default_value = 0.05

    # Physically-based Warm Signal materials
    mats = {
        "cream": make_matte_pla_material(
            "PLA_WarmCream", "#E2D8C7", roughness=0.47, subsurface=0.04, layer_bump_strength=0.026, grain_strength=0.032
        ),
        "charcoal": make_matte_pla_material(
            "PLA_MatteCharcoal", "#232527", roughness=0.43, subsurface=0.01, layer_bump_strength=0.020, grain_strength=0.030
        ),
        "foot": make_matte_pla_material(
            "PLA_WarmStoneGrey", "#756F67", roughness=0.48, subsurface=0.02, layer_bump_strength=0.022, grain_strength=0.032
        ),
        "accent": make_matte_pla_material(
            "PLA_MandarinOrange", "#D94408", roughness=0.50, subsurface=0.04, layer_bump_strength=0.016, grain_strength=0.025, coat=0.0
        ),
        "teal": make_matte_pla_material(
            "PLA_TealAccent", "#1E968B", roughness=0.34, subsurface=0.04, layer_bump_strength=0.010, grain_strength=0.015, coat=0.08
        ),
        "servo": make_sg90_servo_material(),
        "hardware": make_simple_material("Hardware_Stainless", "#C6CBD0", metallic=0.96, roughness=0.23),
        "screw_slot": make_simple_material("Screw_Slot_Dark", "#2A2C2E", metallic=0.6, roughness=0.55),
        "motor_can": make_simple_material("SG90_Motor_Steel", "#8E9299", metallic=0.88, roughness=0.35),
        "pcb_green": make_simple_material("SG90_PCB_Green", "#13472A", metallic=0.1, roughness=0.45),
        "nylon_gear": make_simple_material("SG90_Nylon_White", "#ECE9E2", metallic=0.0, roughness=0.36),
        "oled_glass": make_oled_glass_material(),
        "wire_brown": make_simple_material("Wire_Brown", "#4B2C1B", metallic=0.0, roughness=0.42),
        "wire_red": make_simple_material("Wire_Red", "#B8291E", metallic=0.0, roughness=0.40),
        "wire_orange": make_simple_material("Wire_Orange", "#DC6414", metallic=0.0, roughness=0.40),
    }

    def material_for(stem):
        if stem == "r02_mj_torso_cream":
            return mats["cream"]
        if stem in ("r02_mj_torso_dial", "r02_mj_toe_L", "r02_mj_toe_R"):
            return mats["accent"]
        if stem == "r02_mj_torso_teal":
            return mats["teal"]
        if "servos" in stem:
            return mats["servo"]
        if stem == "r02_mj_torso_hardware":
            return mats["hardware"]
        if stem == "r02_mj_oled_screen":
            return mats["oled_glass"]
        if stem.startswith("r02_mj_foot_"):
            return mats["foot"]
        return mats["charcoal"]

    # Import authentic Radio / 02 SolidCraft STL meshes (skip simplified thigh servo bounding boxes
    # so we can seat detailed TowerPro SG90 hardware models in their exact positions)
    stl_paths = sorted(glob.glob(os.path.join(args.mesh_dir, "r02_mj_*.stl")))
    if not stl_paths:
        raise RuntimeError(f"No r02_mj_*.stl meshes found in {args.mesh_dir}")

    for p in stl_paths:
        stem = os.path.splitext(os.path.basename(p))[0]
        if stem in ("r02_mj_thigh_servos_L", "r02_mj_thigh_servos_R"):
            continue
        bpy.ops.wm.stl_import(filepath=p, global_scale=0.001)
        obj = bpy.context.active_object
        obj.name = stem
        clean_cad_stl(obj, split_angle_deg=34.0)
        if stem == "r02_mj_torso_servos":
            bev = obj.modifiers.new(name="ServoBevel", type="BEVEL")
            bev.width = 0.00055
            bev.segments = 3
            bev.limit_method = "ANGLE"
            bev.angle_limit = math.radians(35.0)
        obj.data.materials.clear()
        obj.data.materials.append(material_for(stem))

        if stem in ("r02_mj_torso_dial", "r02_mj_torso_dial_indicator") and abs(args.dial_deg) > 0.01:
            obj.rotation_euler = Euler((0.0, 0.0, math.radians(args.dial_deg)), "XYZ")

    # Seat accurate off-the-shelf TowerPro SG90 servos at exact Radio / 02 thigh coordinates
    for side_label, s in (("L", +1), ("R", -1)):
        # Upper (hip pitch) SG90: X=[-12.9..9.6] -> cx=-1.65mm, Z=[59.4..71.6] -> zc=65.5mm
        build_detailed_sg90_servo(
            scene, f"SG90_HipPitch_{side_label}",
            cx=-0.00165, zc=0.0655, side_sign=s,
            mat_blue=mats["servo"], mat_motor=mats["motor_can"], mat_pcb=mats["pcb_green"],
            mat_gear=mats["nylon_gear"], mat_steel=mats["hardware"], mat_slot=mats["screw_slot"],
        )
        # Lower (knee) SG90: X=[-30.7..-8.2] -> cx=-19.45mm, Z=[31.4..43.6] -> zc=37.5mm
        build_detailed_sg90_servo(
            scene, f"SG90_Knee_{side_label}",
            cx=-0.01945, zc=0.0375, side_sign=s,
            mat_blue=mats["servo"], mat_motor=mats["motor_can"], mat_pcb=mats["pcb_green"],
            mat_gear=mats["nylon_gear"], mat_steel=mats["hardware"], mat_slot=mats["screw_slot"],
        )
        # Front hip-roll M2 stainless pan-head screw seated in the front hip bracket hole
        add_m2_screw(
            scene, f"HipRoll_Screw_{side_label}",
            pos=(0.0246, s * 0.0175, 0.0655),
            axis="X",
            mat_steel=mats["hardware"], mat_slot=mats["screw_slot"],
        )
        # Clean 3-wire servo ribbon looping gently from upper servo tail into the lower charcoal tub
        wire_pts = [
            (-0.0110, s * 0.0560, 0.0705),
            (-0.0080, s * 0.0550, 0.0805),
            (-0.0040, s * 0.0445, 0.0848),
            (0.0000, s * 0.0305, 0.0820),
        ]
        add_servo_wire_ribbon(
            scene, f"ServoWire_Hip_{side_label}",
            wire_pts,
            [mats["wire_brown"], mats["wire_red"], mats["wire_orange"]],
        )
        # Subtle lower (knee) servo 3-wire ribbon tucked neatly up the back of the thigh into the tub
        knee_wire_pts = [
            (-0.0290, s * 0.0555, 0.0422),
            (-0.0265, s * 0.0495, 0.0555),
            (-0.0180, s * 0.0385, 0.0745),
            (-0.0090, s * 0.0295, 0.0805),
        ]
        add_servo_wire_ribbon(
            scene, f"ServoWire_Knee_{side_label}",
            knee_wire_pts,
            [mats["wire_brown"], mats["wire_red"], mats["wire_orange"]],
        )

    # Crisp OLED display
    tex_path = os.path.join(os.path.dirname(os.path.abspath(args.out)), "oled_face_tex.png")
    generate_oled_texture(tex_path, mood=args.eye_mood)
    build_oled_face_plane(scene, tex_path)

    # Seamless warm paper cyclorama
    build_cyclorama(scene)

    # Studio 3-point + subtle servo accent lighting calibrated for 13cm tabletop miniature
    target = (0.0, 0.0, 0.065)
    # 1. Warm Key Softbox (angled off top specular plane so orange dial & all 4 top screws read rich and crisp)
    add_area_light(
        scene, "Key_Softbox",
        location=(0.28, -0.58, 0.44),
        target=target,
        energy=4.4,
        color_hex="#FFF5E6",
        size_x=0.46, size_y=0.40,
        spread_deg=72.0,
    )
    # 2. Gentle Cool Fill Card (camera-right -> reveals ribbed cream wall & charcoal leg structure without flattening)
    add_area_light(
        scene, "Fill_Softbox",
        location=(0.24, 0.65, 0.30),
        target=target,
        energy=0.78,
        color_hex="#ECF3FC",
        size_x=0.54, size_y=0.42,
        spread_deg=105.0,
    )
    # 3. Edge Rim / Kicker (behind-left, kisses silhouette & bevels without washing out top orange dial)
    add_area_light(
        scene, "Rim_Kicker",
        location=(-0.54, 0.10, 0.38),
        target=(0.0, 0.0, 0.082),
        energy=1.45,
        color_hex="#FFFBF2",
        size_x=0.30, size_y=0.18,
        spread_deg=60.0,
    )
    # 4. Subtle Back-Left Translucency Accent for cobalt blue SG90 shells
    add_area_light(
        scene, "Servo_Backlight",
        location=(-0.26, -0.34, 0.16),
        target=(0.0, 0.0, 0.055),
        energy=0.60,
        color_hex="#F0F5FF",
        size_x=0.20, size_y=0.16,
        spread_deg=85.0,
    )

    # Camera: classic elevated 3/4 product portrait (85mm studio lens, f/8.0 crisp macro focus)
    cam_data = bpy.data.cameras.new("HeroCamera")
    cam_data.lens = 85.0
    cam_data.sensor_width = 36.0
    cam_data.clip_start = 0.01
    cam_data.clip_end = 20.0
    cam_data.dof.use_dof = True
    cam_data.dof.aperture_fstop = 8.0

    cam_obj = bpy.data.objects.new("HeroCamera", cam_data)
    scene.collection.objects.link(cam_obj)
    scene.camera = cam_obj

    cam_target = Vector((0.0, 0.0, 0.063))
    cam_pos = Vector((0.500, 0.355, 0.282))
    cam_obj.location = cam_pos
    cam_obj.rotation_euler = (cam_target - cam_pos).to_track_quat("-Z", "Y").to_euler()
    cam_data.dof.focus_distance = (Vector((0.025, 0.0, 0.092)) - cam_pos).length

    if args.save_blend:
        os.makedirs(os.path.dirname(os.path.abspath(args.save_blend)), exist_ok=True)
        bpy.ops.wm.save_as_mainfile(filepath=os.path.abspath(args.save_blend))
        print(f"Saved blend: {args.save_blend}")

    os.makedirs(os.path.dirname(os.path.abspath(args.out)), exist_ok=True)
    scene.render.filepath = os.path.abspath(args.out)
    bpy.ops.render.render(write_still=True)
    print(f"Rendered hero image: {args.out}")


if __name__ == "__main__":
    main()
