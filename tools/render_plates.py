"""render_plates.py - Bladez's panels, keys and slider caps as 3D models, baked in Blender 5.1 (Cycles).

    python tools/panel_paint.py
    blender -b -P tools/render_plates.py -- --all [--draft]          every page at rest and lit, and the caps
    blender -b -P tools/render_plates.py -- --page PLAY [--draft]    one page
    blender -b -P tools/render_plates.py -- --caps

Each page is baked twice, with its keys at rest and with every key pressed and lit; make_skin.py cuts both pictures of a key
from the two plates, so light and shadow always match. Slider caps are baked on their own with a clear background.
"""
import math
import sys
from pathlib import Path

import bmesh
import bpy
from mathutils import Vector

TOOLS = Path(__file__).resolve().parent
sys.path.insert(0, str(TOOLS))
import panel_geom as G  # noqa: E402

ARGS = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
DRAFT = "--draft" in ARGS
OUT = TOOLS / "chassis"
T = math.radians(G.TILT)
ST, CT = math.sin(T), math.cos(T)
Z = G.PANEL_Z


def wx(px):
    return (px - G.W / 2.0) / G.PPU


def wy(py, z):
    return ((G.H / 2.0 - py) / G.PPU - z * ST) / CT


def srgb(c):
    return tuple(((v / 255.0) / 12.92) if v / 255.0 <= 0.04045 else (((v / 255.0) + 0.055) / 1.055) ** 2.4 for v in c)


def setup_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.samples = 48 if DRAFT else 160
    scene.cycles.use_denoising = True
    prefs = bpy.context.preferences.addons["cycles"].preferences
    for backend in ("OPTIX", "CUDA", "HIP", "METAL"):
        try:
            prefs.compute_device_type = backend
            prefs.refresh_devices()
            if any(dev.type == backend for dev in prefs.devices):
                for dev in prefs.devices:
                    dev.use = dev.type == backend
                scene.cycles.device = "GPU"
                break
        except (TypeError, RuntimeError):
            continue
    scene.render.resolution_x, scene.render.resolution_y = G.W, G.H
    scene.render.resolution_percentage = 100
    scene.render.image_settings.color_mode = "RGB"
    scene.world = bpy.data.worlds.new("Studio")
    scene.world.use_nodes = True
    scene.world.node_tree.nodes["Background"].inputs[0].default_value = (0.19, 0.17, 0.15, 1)
    scene.world.node_tree.nodes["Background"].inputs[1].default_value = 0.55
    scene.view_settings.view_transform = "Standard"
    scene.view_settings.look = "None"
    scene.view_settings.exposure = 0.40
    return scene


def material(name, color, metal=0.0, rough=0.4, coat=0.0, spec=None):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    p = m.node_tree.nodes["Principled BSDF"]
    p.inputs["Base Color"].default_value = (*color, 1)
    p.inputs["Metallic"].default_value = metal
    p.inputs["Roughness"].default_value = rough
    if coat:
        p.inputs["Coat Weight"].default_value = coat
        p.inputs["Coat Roughness"].default_value = 0.12
    if spec is not None:
        p.inputs["Specular IOR Level"].default_value = spec
    return m


def grain(m, scale, strength):
    nt = m.node_tree
    noise = nt.nodes.new("ShaderNodeTexNoise")
    noise.inputs["Scale"].default_value = scale
    bump = nt.nodes.new("ShaderNodeBump")
    bump.inputs["Strength"].default_value = strength
    bump.inputs["Distance"].default_value = 0.01
    nt.links.new(noise.outputs["Fac"], bump.inputs["Height"])
    nt.links.new(bump.outputs["Normal"], nt.nodes["Principled BSDF"].inputs["Normal"])
    return m


def projected(m, picture, x0, y0, w, h, z, top_only=None, emit=0.0):
    nt = m.node_tree
    bsdf = nt.nodes["Principled BSDF"]
    geo = nt.nodes.new("ShaderNodeNewGeometry")
    mp = nt.nodes.new("ShaderNodeMapping")
    mp.inputs["Scale"].default_value = (G.PPU / w, G.PPU * CT / h, 1)
    mp.inputs["Location"].default_value = ((G.W / 2.0 - x0) / w, 1.0 - (G.H / 2.0 - y0) / h + z * ST * G.PPU / h, 0)
    tex = nt.nodes.new("ShaderNodeTexImage")
    tex.image = bpy.data.images.load(str(OUT / picture))
    tex.extension = "EXTEND"
    tex.interpolation = "Cubic"
    nt.links.new(geo.outputs["Position"], mp.inputs["Vector"])
    nt.links.new(mp.outputs["Vector"], tex.inputs["Vector"])
    out = tex.outputs["Color"]
    if top_only is not None:
        sep = nt.nodes.new("ShaderNodeSeparateXYZ")
        top = nt.nodes.new("ShaderNodeMapRange")
        top.inputs["From Min"].default_value, top.inputs["From Max"].default_value = 0.55, 0.90
        mix = nt.nodes.new("ShaderNodeMix")
        mix.data_type = "RGBA"
        mix.inputs["A"].default_value = (*top_only, 1)
        nt.links.new(geo.outputs["Normal"], sep.inputs["Vector"])
        nt.links.new(sep.outputs["Z"], top.inputs["Value"])
        nt.links.new(top.outputs["Result"], mix.inputs["Factor"])
        nt.links.new(out, mix.inputs["B"])
        out = mix.outputs["Result"]
    nt.links.new(out, bsdf.inputs["Base Color"])
    if emit:
        nt.links.new(out, bsdf.inputs["Emission Color"])
        bsdf.inputs["Emission Strength"].default_value = emit
    return m


def walnut():
    """Oiled red-brown wood: the Strataz walnut with a warmer stain."""
    m = material("Walnut", (0.10, 0.06, 0.035), 0.0, 0.70, 0.0, 0.08)
    nt = m.node_tree
    bsdf = nt.nodes["Principled BSDF"]
    geo = nt.nodes.new("ShaderNodeNewGeometry")
    mp = nt.nodes.new("ShaderNodeMapping")
    mp.inputs["Scale"].default_value = (5.2, 0.30, 5.0)
    wave = nt.nodes.new("ShaderNodeTexWave")
    wave.wave_type = "BANDS"
    wave.bands_direction = "X"
    wave.inputs["Scale"].default_value = 1.7
    wave.inputs["Distortion"].default_value = 5.5
    wave.inputs["Detail"].default_value = 4.5
    wave.inputs["Detail Scale"].default_value = 1.4
    fine = nt.nodes.new("ShaderNodeTexNoise")
    fine.inputs["Scale"].default_value = 28.0
    fine.inputs["Detail"].default_value = 6.0
    add = nt.nodes.new("ShaderNodeMath")
    add.operation = "MULTIPLY_ADD"
    add.inputs[1].default_value = 0.35
    ramp = nt.nodes.new("ShaderNodeValToRGB")
    e = ramp.color_ramp.elements
    e[0].position, e[0].color = 0.16, (*srgb((46, 20, 13)), 1)
    e[1].position, e[1].color = 0.94, (*srgb((152, 78, 46)), 1)
    mid = ramp.color_ramp.elements.new(0.54)
    mid.color = (*srgb((98, 46, 27)), 1)
    bump = nt.nodes.new("ShaderNodeBump")
    bump.inputs["Strength"].default_value = 0.06
    bump.inputs["Distance"].default_value = 0.01
    nt.links.new(geo.outputs["Position"], mp.inputs["Vector"])
    nt.links.new(mp.outputs["Vector"], wave.inputs["Vector"])
    nt.links.new(mp.outputs["Vector"], fine.inputs["Vector"])
    nt.links.new(fine.outputs["Fac"], add.inputs[0])
    nt.links.new(wave.outputs["Fac"], add.inputs[2])
    nt.links.new(add.outputs["Value"], ramp.inputs["Fac"])
    nt.links.new(ramp.outputs["Color"], bsdf.inputs["Base Color"])
    nt.links.new(fine.outputs["Fac"], bump.inputs["Height"])
    nt.links.new(bump.outputs["Normal"], bsdf.inputs["Normal"])
    return m


def finish(o, name, mat, bevel=0.0, segments=4):
    o.name = name
    o.data.materials.append(mat)
    if bevel:
        mod = o.modifiers.new("Rolled edge", "BEVEL")
        mod.width, mod.segments = bevel, segments
        normal = o.modifiers.new("Machined normals", "WEIGHTED_NORMAL")
        normal.keep_sharp = True
    return o


def box(name, loc, dims, mat, bevel=0.03, segments=4):
    bpy.ops.mesh.primitive_cube_add(size=1, location=loc)
    o = bpy.context.object
    o.dimensions = dims
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    return finish(o, name, mat, bevel, segments)


def slab(name, x0, y0, x1, y1, z1, h, mat, bevel=0.03, segments=4):
    ya, yb = wy(y0, z1), wy(y1, z1)
    return box(name, (wx((x0 + x1) / 2.0), (ya + yb) / 2.0, z1 - h / 2.0),
               ((x1 - x0) / G.PPU, ya - yb, h), mat, bevel, segments)


def lathe(scene, name, x, y, z0, profile, mat, flutes=0, depth=0.0, seg=200):
    bm = bmesh.new()
    loops = []
    for zf, rf, kw in profile:
        loop = []
        for i in range(seg):
            a = i * math.tau / seg
            g = (0.5 - 0.5 * math.cos(flutes * a)) ** 1.6 if flutes else 0.0
            r = rf * (1.0 - depth * kw * g)
            loop.append(bm.verts.new((r * math.cos(a), r * math.sin(a), zf)))
        loops.append(loop)
    for la, lb in zip(loops, loops[1:]):
        for i in range(seg):
            j = (i + 1) % seg
            bm.faces.new((la[i], la[j], lb[j], lb[i]))
    bm.faces.new(loops[-1])
    bm.faces.new(list(reversed(loops[0])))
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    for f in me.polygons:
        f.use_smooth = len(f.vertices) == 4
    o = bpy.data.objects.new(name, me)
    o.location = (x, y, z0)
    scene.collection.objects.link(o)
    me.materials.append(mat)
    return o


def area(name, loc, power, color, size, height, aim=(0, 0, 0.3)):
    bpy.ops.object.light_add(type="AREA", location=loc)
    o = bpy.context.object
    o.name = name
    o.rotation_euler = (Vector(aim) - o.location).to_track_quat("-Z", "Y").to_euler()
    o.data.energy, o.data.color = power, color
    o.data.shape = "RECTANGLE"
    o.data.size, o.data.size_y = size, height


def studio(scene, wide):
    area("Key softbox", (-8, 6, 15), 900, (1.0, 0.96, 0.90), 9, 6)
    area("Front fill", (2, -12, 9), 330, (1.0, 0.98, 0.95), 14, 4)
    area("Right edge", (12, 2, 7), 250, (0.94, 0.96, 1.0), 4, 8)
    area("Back strip", (0, 10, 7), 260, (1.0, 0.95, 0.86), 13, 1.2)
    bpy.ops.object.camera_add(location=(0, -ST * 40, CT * 40), rotation=(T, 0, 0))
    cam = bpy.context.object
    cam.data.type = "ORTHO"
    cam.data.ortho_scale = wide / G.PPU
    cam.data.clip_end = 500
    scene.camera = cam


def glow(m, color, strength):
    p = m.node_tree.nodes["Principled BSDF"]
    p.inputs["Emission Color"].default_value = (*color, 1)
    p.inputs["Emission Strength"].default_value = strength
    return m


def frame(q, w, z, h, mat, bevel):
    x0, y0, x1, y1 = q
    for a in ((x0 - w, y0 - w, x1 + w, y0), (x0 - w, y1, x1 + w, y1 + w), (x0 - w, y0 - w, x0, y1 + w), (x1, y0 - w, x1 + w, y1 + w)):
        slab("Rim", *a, z, h, mat, bevel, 3)


def render_page(name, lit):
    scene = setup_scene()
    slug = name.lower().replace(" ", "_")
    PANEL = srgb((66, 68, 62))
    slot = material("Slot", (0.002, 0.002, 0.002), 0.0, 0.8, 0.0, 0.05)
    rim = material("Rim", (0.010, 0.010, 0.009), 0.0, 0.34, 0.2)
    glass = material("Readout glass", (0.006, 0.006, 0.005), 0.0, 0.45, 0.0, 0.10)
    steel = material("Steel", (0.62, 0.61, 0.57), 1.0, 0.30)
    base = material("Chassis", (0.010, 0.010, 0.010), 0.0, 0.6)
    wood = walnut()
    slab("Chassis", -120, -120, G.W + 120, G.H + 160, 0.10, 0.4, base, 0)
    face = grain(projected(material("Panel", PANEL, 0.0, 0.66, 0.0, 0.14), "print_%s.png" % slug, 0, 0, G.W, G.H, Z, top_only=PANEL), 260.0, 0.05)
    slab("Panel", G.CHEEK - 2, -60, G.W - G.CHEEK + 2, G.H + 90, Z, 0.30, face, 0.02, 3)
    slab("Cheek L", -80, -90, G.CHEEK, G.H + 140, Z + 0.34, 0.9, wood, 0.06, 8)
    slab("Cheek R", G.W - G.CHEEK, -90, G.W + 80, G.H + 140, Z + 0.34, 0.9, wood, 0.06, 8)

    _, sliders, keys, _ = G.layout(name)
    for s in sliders:
        p = G.slider_parts(s)
        a, b = p["travel"]
        w = 5 * p["scale"]
        q = (p["cx"] - w, a - 20, p["cx"] + w, b + 20)
        slab("Track", *q, Z + 0.004, 0.02, slot, 0)
        frame(q, 2.6, Z + 0.022, 0.04, rim, 0.008)
        slab("Glass", *p["window"], Z + 0.008, 0.02, glass, 0)
        frame(p["window"], 1.8, Z + 0.030, 0.05, rim, 0.010)

    top = Z + (0.105 if lit else 0.150)
    sheet = projected(material("Key", (0.5, 0.5, 0.5), 0.0, 0.60, 0.0, 0.18), "keys_%s.png" % slug, 0, 0, G.W, G.H, top, emit=0.42 if lit else 0.0)
    led = material("Lamp", (0.10, 0.012, 0.008), 0.0, 0.30, 0.4)
    if lit:
        glow(led, (1.0, 0.16, 0.05), 5.0)
    for pid, opt, text, col, b in keys:
        f = G.key_face(b)
        slab("Key well", f[0] - 2.4, f[1] - 2.4, f[2] + 2.4, f[3] + 2.4, Z + 0.006, 0.02, slot, 0)
        slab("Key", *f, top, 0.17, sheet, 0.030, 5)
        c = (f[0] + f[2]) / 2.0
        slab("Lamp", c - 11, f[1] + 5, c + 11, f[1] + 10, top + 0.012, 0.03, led, 0.010, 3)

    if name == "PLAY":
        jewel = material("Jewel", (0.16, 0.050, 0.012), 0.0, 0.16, 0.8)
        if lit:
            glow(jewel, (1.0, 0.42, 0.08), 3.6)
        for px, py in G.LAMPS:
            x, y = wx(px), wy(py, Z)
            r = G.LAMP_R / G.PPU
            lathe(scene, "Lamp ring", x, y, Z, [(0, 1.32 * r, 0), (0.030, 1.32 * r, 0), (0.042, 1.18 * r, 0), (0.042, 1.02 * r, 0)], steel, seg=64)
            lathe(scene, "Lamp dome", x, y, Z + 0.03, [(0.0, r, 0), (0.022, 0.94 * r, 0), (0.044, 0.72 * r, 0), (0.056, 0.40 * r, 0), (0.060, 0.02 * r, 0)], jewel, seg=64)
        felt = projected(material("Felt", srgb((70, 30, 26)), 0.0, 0.95, 0.0, 0.03), "felt.png", *G.RIBBON[:2], G.RIBBON[2] - G.RIBBON[0], G.RIBBON[3] - G.RIBBON[1], Z + 0.02)
        slab("Felt", *G.RIBBON, Z + 0.020, 0.05, felt, 0)
        frame(G.RIBBON, 5, Z + 0.075, 0.10, steel, 0.018)

    studio(scene, G.W)
    scene.render.filepath = str(OUT / ("%s_%s_%s.png" % ("draft" if DRAFT else "plate", slug, "lit" if lit else "rest")))
    bpy.ops.render.render(write_still=True)


def render_cap(colour, rgb, big):
    scene = setup_scene()
    scene.cycles.samples = 256
    scene.render.film_transparent = True
    scene.render.image_settings.color_mode = "RGBA"
    scene.render.resolution_x, scene.render.resolution_y = G.thumb(big)      # same view, more pixels
    m = material("Cap", srgb(rgb), 0.0, 0.42, 0.10, 0.30)
    dark = sum(rgb) > 330
    index = material("Index", srgb((24, 23, 21) if dark else (240, 236, 222)), 0.0, 0.5)
    high = 0.215
    py = G.H / 2.0 + high * 0.75 * ST * G.PPU                 # so the index line, not the foot, is at the picture's centre
    x, y = 0.0, wy(py, Z)
    w, d = G.CAP[0] / G.PPU / 2.0, G.CAP[1] / G.PPU / CT / 2.0
    prof = [(-d, 0.0), (-0.97 * d, 0.62 * high), (-0.80 * d, 0.97 * high), (-0.62 * d, high), (-0.34 * d, 0.80 * high), (0.0, 0.73 * high),
            (0.34 * d, 0.80 * high), (0.62 * d, high), (0.80 * d, 0.97 * high), (0.97 * d, 0.62 * high), (d, 0.0)]
    bm = bmesh.new()
    rings = [[bm.verts.new((sx * w * (1.0 - 0.10 * z / high), yy, z)) for yy, z in prof] for sx in (-1, 1)]
    for i in range(len(prof) - 1):
        bm.faces.new((rings[0][i], rings[0][i + 1], rings[1][i + 1], rings[1][i]))
    bm.faces.new(rings[1])
    bm.faces.new(list(reversed(rings[0])))
    bm.normal_update()
    me = bpy.data.meshes.new("Cap")
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(me)
    bm.free()
    o = bpy.data.objects.new("Cap", me)
    o.location = (x, y, Z)
    scene.collection.objects.link(o)
    finish(o, "Cap", m, 0.012, 3)
    box("Index", (x, y, Z + 0.735 * high), (1.84 * w, 0.030, 0.012), index, 0)
    floor = slab("Catcher", 0, 0, G.W, G.H, Z, 0.05, material("Floor", srgb((66, 68, 62)), 0.0, 0.7), 0)
    floor.is_shadow_catcher = True
    studio(scene, G.THUMB_W)
    scene.render.filepath = str(OUT / ("cap_%s%s.png" % (colour, "_big" if big else "")))
    bpy.ops.render.render(write_still=True)


if "--caps" in ARGS or "--all" in ARGS:
    for c, rgb in G.CAPS.items():
        render_cap(c, rgb, False)
        render_cap(c, rgb, True)
for p in (G.PAGES if "--all" in ARGS else [b for a, b in zip(ARGS, ARGS[1:]) if a == "--page"]):
    for state in (False, True):
        render_page(p, state)
