# FROST CAB's window art: every amp head, cabinet and pedal the rig has, built in Blender from primitives and rendered
# one at a time on a transparent film (their shadows kept), so the window can stand the chosen ones on the stage.
# His picks 2026-11-22: "more like frost room where you actually switch out the cab head and pedals", "3D like Frost
# Room". 2026-12-08, the owner's ask: the pedals as compact stompboxes "oriented towards you like fl's hardcore plugin" (seen
# from straight above, on a board under the stack), and the stage walls no longer the painted concept pictures ("the
# background is also obviously ai generated and ugly"): the three rooms are built and rendered here too.
#
#   /Applications/Blender.app/Contents/MacOS/Blender -b -P art/build_cab.py -- art/out [samples] [--layout-only] [--only NAME] [--preview]
#   (Windows: "C:/Program Files/Blender Foundation/Blender 5.2/blender.exe" -b -P art/build_cab.py -- art/out 96)
#
# Writes (2x for a Retina screen; the window is 1280 x 800 points):
#   wall-<theme>.jpg     the room behind the stack (ROOMS: hendrix, blues, oasis), the whole window, from the stack camera
#   cab-<k>.png          cabinet k (CABS: the rig's five cabinets, then the rotary speaker as a 122 and as a Vibratone), alone
#   head-<j>-<k>.png     amp head j (the rig's Amp choice j+1) standing on cabinet k's top (k = len(CABS): on the floor)
#   board.jpg            the pedal board under the stack, from the pedal camera (straight down)
#   pedal-<code>.png     each pedal on the board, from the pedal camera, centred on its own front edge (its toe)
#   layout.json          where each picture goes, its click area and each pedal knob's centre, in window points
# Look-alikes, not copies: no logos, no lettering, no downloaded models. Sizes are for the picture, not to scale:
# pedals are drawn bigger than life so their knobs read in front of the stack.
import bpy, bmesh, math, json, os, sys
from mathutils import Vector
from bpy_extras.object_utils import world_to_camera_view

argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
pos = [a for a in argv if not a.startswith("--") and (argv.index(a) == 0 or argv[argv.index(a) - 1] not in ("--only", "--pct"))]
OUT = os.path.abspath(pos[0] if pos else "art/out")
SAMPLES = int(pos[1]) if len(pos) > 1 else 96
PCT = int(argv[argv.index("--pct") + 1]) if "--pct" in argv else 100   # a quick look: --pct 50 renders at half size
ONLY = argv[argv.index("--only") + 1] if "--only" in argv else None
def want(*names):   # --only takes one name or a comma list (cabs, heads, pedals, cab-K, head-J-K, pedal-CODE)
    return ONLY is None or any(n in ONLY.split(",") for n in names)
os.makedirs(OUT, exist_ok=True)
W, H = 1280, 800

bpy.ops.wm.read_factory_settings(use_empty=True)
sc = bpy.context.scene

# ------------------------------------------------------------------ materials
def rgb(h):
    h = h.lstrip("#"); c = [int(h[i:i + 2], 16) / 255 for i in (0, 2, 4)]
    return tuple((x / 12.92 if x <= 0.04045 else ((x + 0.055) / 1.055) ** 2.4) for x in c) + (1,)

def mat(name, col, rough=0.5, metal=0.0, **k):
    m = bpy.data.materials.new(name); m.use_nodes = True
    p = m.node_tree.nodes["Principled BSDF"]
    p.inputs["Base Color"].default_value = col; p.inputs["Roughness"].default_value = rough; p.inputs["Metallic"].default_value = metal
    for key, v in k.items(): p.inputs[key].default_value = v
    return m

def textured(name, rough=0.7, metal=0.0, kind="noise", scale=40.0, stops=(), bump=0.0, coords="Object"):
    """a colour ramp over a procedural pattern, optionally bumped (tolex grain, grille weave, wood)"""
    m = bpy.data.materials.new(name); m.use_nodes = True; nt = m.node_tree; p = nt.nodes["Principled BSDF"]
    p.inputs["Roughness"].default_value = rough; p.inputs["Metallic"].default_value = metal
    tc = nt.nodes.new("ShaderNodeTexCoord")
    if kind == "noise":
        t = nt.nodes.new("ShaderNodeTexNoise"); t.inputs["Scale"].default_value = scale; t.inputs["Detail"].default_value = 10; out = t.outputs["Fac"]
    elif kind == "checker":
        t = nt.nodes.new("ShaderNodeTexChecker"); t.inputs["Scale"].default_value = scale
        t.inputs["Color1"].default_value = (1, 1, 1, 1); t.inputs["Color2"].default_value = (0, 0, 0, 1); out = t.outputs["Fac"]
    elif kind == "wave":
        t = nt.nodes.new("ShaderNodeTexWave"); t.inputs["Scale"].default_value = scale; t.inputs["Distortion"].default_value = 4; out = t.outputs["Fac"]
    elif kind == "ribs":      # fine ribs across a rubber pad (bands along y, no distortion)
        t = nt.nodes.new("ShaderNodeTexWave"); t.wave_type = 'BANDS'; t.bands_direction = 'Y'; t.inputs["Scale"].default_value = scale
        t.inputs["Distortion"].default_value = 0; out = t.outputs["Fac"]
    elif kind == "stripes":   # horizontal slats (wave bands, no distortion)
        t = nt.nodes.new("ShaderNodeTexWave"); t.wave_type = 'BANDS'; t.bands_direction = 'Z'; t.inputs["Scale"].default_value = scale
        t.inputs["Distortion"].default_value = 0; out = t.outputs["Fac"]
    nt.links.new(tc.outputs[coords], t.inputs["Vector"])
    r = nt.nodes.new("ShaderNodeValToRGB"); el = r.color_ramp.elements
    el[0].position, el[0].color = stops[0]; el[1].position, el[1].color = stops[-1]
    for s in stops[1:-1]:
        e = el.new(s[0]); e.color = s[1]
    nt.links.new(out, r.inputs["Fac"]); nt.links.new(r.outputs["Color"], p.inputs["Base Color"])
    if bump > 0:
        b = nt.nodes.new("ShaderNodeBump"); b.inputs["Strength"].default_value = bump
        nt.links.new(out, b.inputs["Height"]); nt.links.new(b.outputs["Normal"], p.inputs["Normal"])
    return m

def glow(name, col, strength):
    m = mat(name, (0, 0, 0, 1)); p = m.node_tree.nodes["Principled BSDF"]
    p.inputs["Emission Color"].default_value = col; p.inputs["Emission Strength"].default_value = strength; return m

tolex = textured("tolex", 0.62, kind="noise", scale=260, stops=[(0, rgb("0c0b0b")), (1, rgb("232120"))], bump=0.35)
tolex_brown = textured("tolex brown", 0.6, kind="noise", scale=220, stops=[(0, rgb("3a2414")), (1, rgb("5e3c22"))], bump=0.3)
basket = textured("basketweave", 0.85, kind="checker", scale=220, stops=[(0, rgb("1c1813")), (0.5, rgb("6b5a3e")), (1, rgb("b39a6b"))], bump=0.25)
silver_grille = textured("silver sparkle", 0.45, metal=0.35, kind="noise", scale=900, stops=[(0, rgb("3e4146")), (0.6, rgb("8b8f96")), (1, rgb("dde0e4"))], bump=0.2)
tan_grille = textured("tan grille", 0.85, kind="checker", scale=260, stops=[(0, rgb("6e5a40")), (1, rgb("b49c74"))], bump=0.2)
wheat = textured("wheat grille", 0.85, kind="checker", scale=200, stops=[(0, rgb("8a6f45")), (1, rgb("d8bd86"))], bump=0.25)
walnut = textured("walnut", 0.4, kind="wave", scale=6, stops=[(0, rgb("3b200f")), (0.5, rgb("6a3b1c")), (1, rgb("8f5428"))], bump=0.05)
louvre = textured("louvres", 0.55, kind="stripes", scale=30, stops=[(0, rgb("140b05")), (0.45, rgb("140b05")), (0.55, rgb("6a3b1c")), (1, rgb("6a3b1c"))])
grey_tweed = textured("grey tweed", 0.7, kind="wave", scale=180, stops=[(0, rgb("1c1d20")), (0.5, rgb("3a3b40")), (1, rgb("5a5b61"))], bump=0.3)
dark_grille = textured("dark grille", 0.85, kind="checker", scale=240, stops=[(0, rgb("0b0b0c")), (1, rgb("2c2d31"))], bump=0.2)
gold = mat("gold panel", rgb("c9a24a"), 0.3, 0.85)
chrome = mat("chrome", rgb("d9dadd"), 0.12, 1.0)
brushed = textured("brushed", 0.32, metal=0.95, kind="noise", scale=600, stops=[(0, rgb("9a9ca0")), (1, rgb("d2d4d8"))])
black = mat("black", rgb("0d0d0e"), 0.4)
blackface = mat("blackface panel", rgb("101012"), 0.25)
piping = mat("piping", rgb("e8e2d2"), 0.4)
rubber = textured("rubber", 0.9, kind="stripes", scale=60, stops=[(0, rgb("060606")), (0.5, rgb("060606")), (0.6, rgb("2a2a2a")), (1, rgb("2a2a2a"))])
knob_black = mat("knob black", rgb("111112"), 0.3)
knob_cream = mat("knob cream", rgb("e9e1c8"), 0.35)
led_on = glow("led", rgb("ff3b2a"), 18)
jewel = glow("jewel", rgb("ff2a1a"), 12)
amber = glow("amber", rgb("ffb547"), 10)

# ------------------------------------------------------------------ shapes, each owned by one collection
COLL = {}
CUR = ["none"]
def coll(name):
    if name not in COLL:
        c = bpy.data.collections.new(name); sc.collection.children.link(c); COLL[name] = c
    return COLL[name]
def own(o):
    for c in list(o.users_collection): c.objects.unlink(o)
    coll(CUR[0]).objects.link(o); return o
def put(o, m):
    o.data.materials.clear(); o.data.materials.append(m); return o
def box(name, size, loc, m, bevel=0.0, rot=(0, 0, 0)):
    bpy.ops.mesh.primitive_cube_add(size=1, location=loc, rotation=rot)
    o = bpy.context.object; o.name = name; o.scale = size; bpy.ops.object.transform_apply(scale=True)
    if bevel > 0:
        b = o.modifiers.new("bevel", "BEVEL"); b.width = bevel; b.segments = 3; b.harden_normals = True
        bpy.ops.object.shade_smooth()
    return own(put(o, m))
def cyl(name, r, depth, loc, m, rot=(0, 0, 0), verts=40, bevel=0.0):
    bpy.ops.mesh.primitive_cylinder_add(vertices=verts, radius=r, depth=depth, location=loc, rotation=rot)
    o = bpy.context.object; o.name = name
    if bevel > 0:
        b = o.modifiers.new("bevel", "BEVEL"); b.width = bevel; b.segments = 2; b.harden_normals = True
    bpy.ops.object.shade_smooth(); return own(put(o, m))
def sphere(name, r, loc, m, scale=(1, 1, 1)):
    bpy.ops.mesh.primitive_uv_sphere_add(radius=r, location=loc, segments=24, ring_count=12)
    o = bpy.context.object; o.name = name; o.scale = scale; bpy.ops.object.shade_smooth(); return own(put(o, m))
def profile(name, pts, x0, x1, m, bevel=0.0):
    """a shape drawn side-on as (y, z) pairs and pushed out from x0 to x1"""
    me = bpy.data.meshes.new(name); bm = bmesh.new()
    L = [bm.verts.new((x0, y, z)) for y, z in pts]; R = [bm.verts.new((x1, y, z)) for y, z in pts]
    bm.faces.new(L[::-1]); bm.faces.new(R)
    for i in range(len(pts)):
        j = (i + 1) % len(pts); bm.faces.new((L[i], L[j], R[j], R[i]))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces); bm.to_mesh(me); bm.free()
    o = bpy.data.objects.new(name, me); sc.collection.objects.link(o)
    if bevel > 0:
        b = o.modifiers.new("bevel", "BEVEL"); b.width = bevel; b.segments = 3; b.harden_normals = True
    return own(put(o, m))
def knob(name, x, y, z, r, m=knob_black, skirt=None, h=None):
    """an amp or pedal knob standing on a face that looks -y (amp front) when y is given as the face's y"""
    h = h or r * 1.1
    cyl(name, r, h, (x, y - h / 2, z), m, rot=(math.pi / 2, 0, 0), bevel=r * 0.15)
    if skirt: cyl(name + " skirt", r * 1.35, h * 0.25, (x, y - h * 0.12, z), skirt, rot=(math.pi / 2, 0, 0))
def top_knob(name, x, y, ztop, r, m=knob_black, h=None):
    """a knob standing up on a pedal's top"""
    h = h or r * 1.0
    cyl(name, r, h, (x, y, ztop + h / 2), m, bevel=r * 0.18)
    box(name + " mark", (r * 0.18, r * 0.9, 0.002), (x, y - r * 0.45, ztop + h + 0.0005), piping)

# ------------------------------------------------------------------ the cabinets (the rig's Cabinet choices, in order)
# Each stands with its front at y = 0, centred on x = 0, on the floor. TOPS[k] = the height a head stands at on it.
CABS = ["marshall_1960a", "vibroverb_1x15", "super_reverb_4x10", "deluxe_1x12", "dumble_4x12", "rotary_122"]
TOPS = {}

def fender_combo_front(w, h, d, grille_h):
    """a blackface Fender cabinet: black tolex box, a black strip on top of the front, a silver grille, white piping"""
    box("box", (w, d, h), (0, d / 2, h / 2), tolex, bevel=0.012)
    box("top strip", (w - 0.04, 0.006, h - grille_h - 0.05), (0, -0.003, h - (h - grille_h - 0.05) / 2 - 0.02), blackface)
    box("grille", (w - 0.05, 0.006, grille_h), (0, -0.003, 0.025 + grille_h / 2), silver_grille)
    for s in (-1, 1):
        box(f"piping v {s}", (0.006, 0.008, grille_h + 0.01), (s * (w - 0.05) / 2, -0.004, 0.025 + grille_h / 2), piping)
    box("piping top", (w - 0.04, 0.008, 0.006), (0, -0.004, 0.03 + grille_h), piping)
    box("handle", (0.2, 0.05, 0.02), (0, d / 2, h + 0.01), black, bevel=0.006)
    for s in (-1, 1):
        box(f"handle cap {s}", (0.03, 0.05, 0.03), (s * 0.11, d / 2, h + 0.008), chrome, bevel=0.005)
    for sx in (-1, 1):   # the corner protectors
        for z in (0.0, h):
            sphere(f"corner {sx} {z}", 0.022, (sx * w / 2, 0.0, z), chrome, scale=(1, 0.7, 0.7))

def cab_marshall_1960a():   # the angled 4x12: slanted top half, basketweave grille, white piping, a top handle each side
    w, d0, d1, h = 0.78, 0.36, 0.26, 0.76
    profile("box", [(0, 0), (d0, 0), (d0, h), (d0 - d1, h), (0, h * 0.5)], -w / 2, w / 2, tolex, bevel=0.012)
    # the grille: lower half flat, upper half on the slant
    slant = math.atan2(d0 - d1, h * 0.5)
    box("grille low", (w - 0.06, 0.006, h * 0.5 - 0.03), (0, -0.003, h * 0.25 + 0.0), basket)
    box("grille high", (w - 0.06, 0.006, h * 0.5 / math.cos(slant) - 0.05), ((0), (d0 - d1) / 2 - 0.003, h * 0.75 - 0.005), basket, rot=(-slant, 0, 0))
    box("piping mid", (w - 0.05, 0.01, 0.006), (0, -0.002, h * 0.5), piping)
    for s in (-1, 1):
        box(f"handle {s}", (0.03, 0.12, 0.03), (s * (w / 2 + 0.012), d0 / 2, h * 0.62), black, bevel=0.008)
    box("logo plate", (0.16, 0.008, 0.035), (0, (d0 - d1) * 0.85 - 0.006, h * 0.9), gold, bevel=0.003, rot=(-slant, 0, 0))
    for sx in (-1, 1):
        sphere(f"corner {sx}", 0.022, (sx * w / 2, 0.0, 0.0), chrome, scale=(1, 0.7, 0.7))
    TOPS["marshall_1960a"] = (h, (d0 - d1) + d1 / 2)

def cab_vibroverb():   # the 1x15 cabinet: silver grille, black strip
    fender_combo_front(0.66, 0.52, 0.26, 0.38); TOPS["vibroverb_1x15"] = (0.52 + 0.02, 0.13)
def cab_super_reverb():   # the tall 4x10
    fender_combo_front(0.62, 0.9, 0.26, 0.74); TOPS["super_reverb_4x10"] = (0.9 + 0.02, 0.13)
def cab_deluxe():   # the small 1x12
    fender_combo_front(0.52, 0.42, 0.24, 0.3); TOPS["deluxe_1x12"] = (0.42 + 0.02, 0.12)
def cab_dumble():   # a closed-back 4x12, black tolex, tan grille, no piping
    w, h, d = 0.76, 0.74, 0.34
    box("box", (w, d, h), (0, d / 2, h / 2), tolex, bevel=0.015)
    box("grille", (w - 0.06, 0.006, h - 0.07), (0, -0.003, h / 2), tan_grille)
    for s in (-1, 1):
        box(f"handle {s}", (0.03, 0.12, 0.03), (s * (w / 2 + 0.012), d / 2, h * 0.6), black, bevel=0.008)
    for sx in (-1, 1):
        for z in (0.0, h):
            sphere(f"corner {sx} {z}", 0.022, (sx * w / 2, 0.0, z), chrome, scale=(1, 0.7, 0.7))
    TOPS["dumble_4x12"] = (h, d / 2)
def cab_rotary():   # the Leslie 122-style rotary speaker: a walnut cabinet, louvres at the top and the bottom, a lid
    w, h, d = 0.68, 0.98, 0.5
    box("body", (w, d, h), (0, d / 2, h / 2), walnut, bevel=0.012)
    box("lid", (w + 0.03, d + 0.03, 0.03), (0, d / 2, h + 0.015), walnut, bevel=0.01)
    box("louvres top", (w - 0.1, 0.006, 0.3), (0, -0.003, h - 0.22), louvre)
    box("louvres low", (w - 0.1, 0.006, 0.26), (0, -0.003, 0.25), louvre)
    box("panel mid", (w - 0.08, 0.008, 0.16), (0, -0.004, 0.5), walnut, bevel=0.004)
    box("plinth", (w - 0.02, d - 0.04, 0.05), (0, d / 2, 0.025), mat("plinth", rgb("1a0f07"), 0.6))
    TOPS["rotary_122"] = (h + 0.03, d / 2)

def cab_vibratone():   # the Vibratone (a Leslie 16 in Fender clothes): a tall black cabinet, a silver grille over the drum's slots
    w, h, d = 0.5, 0.82, 0.4
    box("box", (w, d, h), (0, d / 2, h / 2), tolex, bevel=0.012)
    box("grille", (w - 0.05, 0.006, h - 0.12), (0, -0.003, h / 2 - 0.02), silver_grille)
    for i in range(7):
        box(f"slot {i}", (w - 0.12, 0.008, 0.022), (0, -0.006, 0.14 + i * 0.075), mat("slot", rgb("16171a"), 0.5))
    box("top strip", (w - 0.04, 0.006, 0.07), (0, -0.003, h - 0.05), blackface)
    box("handle", (0.18, 0.05, 0.02), (0, d / 2, h + 0.01), black, bevel=0.006)
    for sx in (-1, 1):
        for z in (0.0, h):
            sphere(f"corner {sx} {z}", 0.02, (sx * w / 2, 0.0, z), chrome, scale=(1, 0.7, 0.7))
    TOPS["vibratone"] = (h + 0.02, d / 2)

CABS.append("vibratone")
CAB_BUILDERS = [cab_marshall_1960a, cab_vibroverb, cab_super_reverb, cab_deluxe, cab_dumble, cab_rotary, cab_vibratone]
for k, f in enumerate(CAB_BUILDERS):
    CUR[0] = f"cab-{k}"; f()

# ------------------------------------------------------------------ the amp heads (the rig's Amp choices 1..3)
HEADS = ["plexi", "blackface", "dumble", "bassbreaker15"]
def head_plexi(z0, yc):   # a 100-watt plexi head: black tolex, white piping, a gold panel across the top of the front
    w, h, d = 0.74, 0.27, 0.22
    y0 = yc - d / 2
    box("box", (w, d, h), (0, yc, z0 + h / 2), tolex, bevel=0.01)
    box("grille", (w - 0.05, 0.006, h * 0.42), (0, y0 - 0.003, z0 + h * 0.26), basket)
    box("panel", (w - 0.05, 0.008, h * 0.36), (0, y0 - 0.004, z0 + h * 0.7), gold, bevel=0.002)
    box("piping", (w - 0.04, 0.01, 0.006), (0, y0 - 0.004, z0 + h * 0.5), piping)
    for i in range(10):
        knob(f"knob {i}", -0.27 + i * 0.054, y0 - 0.008, z0 + h * 0.7, 0.012, knob_black, h=0.016)
    cyl("jewel", 0.009, 0.01, (0.33, y0 - 0.01, z0 + h * 0.7), jewel, rot=(math.pi / 2, 0, 0))
    box("handle", (0.2, 0.04, 0.018), (0, yc, z0 + h + 0.009), black, bevel=0.006)
    return (w, h)
def head_blackface(z0, yc):   # a blackface Fender head: black tolex, the black faceplate with skirted chrome knobs
    w, h, d = 0.64, 0.25, 0.24
    y0 = yc - d / 2
    box("box", (w, d, h), (0, yc, z0 + h / 2), tolex, bevel=0.01)
    box("faceplate", (w - 0.04, 0.008, h * 0.55), (0, y0 - 0.004, z0 + h * 0.55), blackface, bevel=0.002)
    for z in (0.32, 0.78):
        box(f"faceplate line {z}", (w - 0.06, 0.009, 0.003), (0, y0 - 0.005, z0 + h * z), brushed)
    for i in range(9):
        knob(f"knob {i}", -0.24 + i * 0.055, y0 - 0.008, z0 + h * 0.55, 0.011, knob_black, skirt=chrome, h=0.016)
    cyl("jewel", 0.009, 0.01, (0.28, y0 - 0.01, z0 + h * 0.55), jewel, rot=(math.pi / 2, 0, 0))
    box("handle", (0.18, 0.04, 0.018), (0, yc, z0 + h + 0.009), black, bevel=0.006)
    for sx in (-1, 1):
        for z in (z0, z0 + h):
            sphere(f"corner {sx} {z}", 0.016, (sx * w / 2, y0, z), chrome, scale=(1, 0.7, 0.7))
    return (w, h)
def head_dumble(z0, yc):   # a Dumble-style head: black tolex, a tan grille below, a black faceplate with cream knobs
    w, h, d = 0.7, 0.27, 0.25
    y0 = yc - d / 2
    box("box", (w, d, h), (0, yc, z0 + h / 2), tolex, bevel=0.012)
    box("grille", (w - 0.05, 0.006, h * 0.4), (0, y0 - 0.003, z0 + h * 0.25), tan_grille)
    box("faceplate", (w - 0.05, 0.008, h * 0.38), (0, y0 - 0.004, z0 + h * 0.7), blackface, bevel=0.002)
    for i in range(8):
        knob(f"knob {i}", -0.25 + i * 0.065, y0 - 0.008, z0 + h * 0.7, 0.012, knob_cream, h=0.016)
    cyl("jewel", 0.009, 0.01, (0.3, y0 - 0.01, z0 + h * 0.7), amber, rot=(math.pi / 2, 0, 0))
    box("handle", (0.2, 0.04, 0.018), (0, yc, z0 + h + 0.009), black, bevel=0.006)
    return (w, h)
def head_bassbreaker15(z0, yc):   # his Bassbreaker 15 as a head, in its own window's colours: dark grey tweed, a black strap,
    # a silver control strip across the top of the front with black pointer knobs and a white jewel, a dark grille below
    w, h, d = 0.5, 0.25, 0.24
    y0 = yc - d / 2
    box("box", (w, d, h), (0, yc, z0 + h / 2), grey_tweed, bevel=0.012)
    box("strap", (w + 0.002, d * 0.35, 0.02), (0, yc, z0 + h - 0.006), black, bevel=0.004)
    box("strip", (w - 0.04, 0.008, h * 0.3), (0, y0 - 0.004, z0 + h * 0.76), brushed, bevel=0.002)
    box("grille", (w - 0.04, 0.006, h * 0.5), (0, y0 - 0.003, z0 + h * 0.32), dark_grille)
    box("bright", (0.014, 0.012, 0.02), (-0.2, y0 - 0.01, z0 + h * 0.76), black, bevel=0.002)
    for i in range(7):
        x = -0.165 + i * 0.05
        knob(f"knob {i}", x, y0 - 0.008, z0 + h * 0.76, 0.012, knob_black, h=0.016)
        box(f"pointer {i}", (0.002, 0.003, 0.01), (x, y0 - 0.0165, z0 + h * 0.76 + 0.005), piping)
    cyl("jewel", 0.009, 0.01, (0.205, y0 - 0.01, z0 + h * 0.76), mat("white jewel", rgb("f4f6fa"), 0.2), rot=(math.pi / 2, 0, 0))
    box("handle", (0.16, 0.04, 0.018), (0, yc, z0 + h + 0.009), black, bevel=0.006)
    for sx in (-1, 1):
        for z in (z0, z0 + h):
            sphere(f"corner {sx} {z}", 0.015, (sx * w / 2, y0, z), chrome, scale=(1, 0.7, 0.7))
    return (w, h)
HEAD_BUILDERS = [head_plexi, head_blackface, head_dumble, head_bassbreaker15]
# a head on every cabinet, and on the floor when there is none
SEATS = [TOPS[c] for c in CABS] + [(0.0, 0.14)]
for j, f in enumerate(HEAD_BUILDERS):
    for k, (z0, yc) in enumerate(SEATS):
        CUR[0] = f"head-{j}-{k}"; f(z0, yc)

# ------------------------------------------------------------------ the pedals, each alone at PX, its front edge on y = 0
# The owner's ask, 2026-12-08: "it should look more like a real boss stompbox and they should be oriented towards you like fl's
# hardcore plugin". Every pedal on the board is now the same compact stompbox (73 x 129 mm, two of them side by side for a
# twin), seen from straight above with its toe towards you: the knobs in a row across the raised back, the check light at
# its back left, the hinged pedal plate with its ribbed rubber pad and a label strip, the jacks on its sides, the battery
# thumbscrew at its toe. Each keeps its own colour. No lettering on the art: the window writes each pedal's name under it.
# The knob caps carry no pointer: the window draws each pointer at the knob's value (PEDAL_KNOBS: which parameter each
# knob is, by its index in the pedal's own kParams; layout.json gives each knob's centre and radius).
PX = 30.0
CW, CD = 0.073, 0.129          # a compact's footprint
PEDAL_PT, FRONT_Y = 92.0, 600.0   # at full size a compact is PEDAL_PT points wide, its toe on window y FRONT_Y
ORTHO = W / PEDAL_PT * CW          # the pedal camera's view across, in metres
def Y_of(pt_y): return (FRONT_Y - pt_y) / W * ORTHO   # the world y the pedal camera shows at window y pt_y
BOARD_TOP_Y, BOARD_BOTTOM_Y = 420, 650                 # the board, in window points (the knob strip starts at 650)
PANEL_D, PANEL_Z = 0.038, 0.050  # the raised back, where the knobs stand
paint_cache = {}
def paint(hexcol, metal=0.0, rough=0.3):
    key = (hexcol, metal, rough)
    if key not in paint_cache:
        paint_cache[key] = mat("paint " + hexcol, rgb(hexcol), rough, metal, **{"Coat Weight": 0.35, "Coat Roughness": 0.12})
    return paint_cache[key]
pad_rubber = textured("pad rubber", 0.85, kind="ribs", scale=150, stops=[(0, rgb("070707")), (0.5, rgb("0b0b0b")), (1, rgb("1c1c1c"))], bump=0.5)
label_black = mat("label black", rgb("0e0e10"), 0.45)
bezel = mat("bezel", rgb("b8bcc2"), 0.25, 1.0)
led_red = glow("check led", rgb("ff2a1a"), 7)   # at 30 it burned out to pink
knob_body = mat("knob body", rgb("0c0c0d"), 0.42)
knob_top = mat("knob top", rgb("141416"), 0.22, **{"Coat Weight": 0.5, "Coat Roughness": 0.08})

def knurled_knob(name, x, y, z, r, h=0.013):
    """a black knob with a knurled skirt and a smooth domed cap, no pointer (the window draws it)"""
    me = bpy.data.meshes.new(name); bm = bmesh.new(); n = 72
    ring = lambda zz: [bm.verts.new((x + (r if i % 2 == 0 else r * 0.93) * math.cos(2 * math.pi * i / n),
                                     y + (r if i % 2 == 0 else r * 0.93) * math.sin(2 * math.pi * i / n), zz)) for i in range(n)]
    lo, hi = ring(z), ring(z + h * 0.7)
    bm.faces.new(lo[::-1]); bm.faces.new(hi)
    for i in range(n):
        j = (i + 1) % n; bm.faces.new((lo[i], lo[j], hi[j], hi[i]))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces); bm.to_mesh(me); bm.free()
    o = bpy.data.objects.new(name, me); sc.collection.objects.link(o); own(put(o, knob_body))
    cyl(name + " cap", r * 0.74, h * 0.45, (x, y, z + h * 0.7 + h * 0.2), knob_top, verts=64, bevel=r * 0.22)

PEDAL_FACE = {}   # code -> its label strips and where each knob's name goes: the window prints on them (how light
                  # each spot is, for the ink, tools/make_art.sh measures on the rendered picture: the lights lift the paint)
def compact(x0, w, col, knobs, plate=None, strip=None, led=True, big=False):
    """one compact stompbox (or one half of a twin) centred on PX + x0: the body, the raised back with its knobs, the
    hinged plate with its pad and label strip; returns the knob places [(index, x, y, r)] in world metres"""
    m = col if not isinstance(col, str) else paint(col)
    cx = PX + x0
    box("body", (w, CD, 0.026), (cx, CD / 2, 0.013), m, bevel=0.0045)
    box("panel", (w, PANEL_D, PANEL_Z), (cx, CD - PANEL_D / 2, PANEL_Z / 2), m, bevel=0.004)
    box("hinge gap", (w - 0.004, 0.003, 0.03), (cx, CD - PANEL_D - 0.0016, 0.03), black)
    py0, py1 = 0.002, CD - PANEL_D - 0.0032
    pm = plate if plate else m
    profile("plate", [(py0, 0.008), (py1, 0.008), (py1, 0.047), (py0 + 0.004, 0.035), (py0, 0.031)], cx - w / 2 + 0.0012, cx + w / 2 - 0.0012, pm, bevel=0.0028)
    slope = math.atan2(0.047 - 0.035, py1 - py0 - 0.004)
    # the rubber pad on the toe half, raised a hair off the plate and following its slope
    pad_y0, pad_y1 = 0.010, 0.064
    zc = 0.035 + (((pad_y0 + pad_y1) / 2) - py0 - 0.004) * math.tan(slope) + 0.0016
    box("pad", (w - 0.013, pad_y1 - pad_y0, 0.0026), (cx, (pad_y0 + pad_y1) / 2, zc), pad_rubber, bevel=0.0012, rot=(slope, 0, 0))
    # the label strip between the pad and the hinge
    ly0, ly1 = 0.071, 0.083
    zl = 0.035 + (((ly0 + ly1) / 2) - py0 - 0.004) * math.tan(slope) + 0.0008
    sm = mat("strip " + strip, rgb(strip), 0.4) if strip else label_black
    box("label", (w - 0.010, ly1 - ly0, 0.0012), (cx, (ly0 + ly1) / 2, zl), sm, rot=(slope, 0, 0))
    face = PEDAL_FACE.setdefault(CUR[0].removeprefix("pedal-"), {"plates": [], "knobPrint": []})
    face["plates"].append(((cx - (w - 0.010) / 2, ly0, zl + 0.0007), (cx + (w - 0.010) / 2, ly1, zl + 0.0007)))
    # the battery thumbscrew at the toe
    cyl("thumbscrew", 0.0042, 0.006, (cx, -0.0005, 0.016), chrome, rot=(math.pi / 2, 0, 0), verts=24, bevel=0.0008)
    # the knobs, evenly across the raised back (one big one for a single-knob pedal)
    places = []
    n = len(knobs)
    if n:
        r = 0.0115 if big else (0.0082 if n <= 3 else 0.0074)
        span = 0.0 if n == 1 else min(w - 0.024, (n - 1) * 0.0175)
        for i, idx in enumerate(knobs):
            kx = cx - span / 2 + (span * i / (n - 1) if n > 1 else 0.0)
            ky = CD - 0.0195
            knurled_knob(f"knob {x0} {i}", kx, ky, PANEL_Z, r)
            places.append((idx, kx, ky, r))
            # where its name is printed (the owner's pick 2026-12-08, "Add small knob labels"): on the flat of the panel
            # between the knob and the hinge, as a BOSS has it, centred under the knob, and the widest it may be before it
            # runs off the panel (how it shares the row with its neighbours the window works out from their names); the
            # one big knob fills the panel's depth, so its name goes beside it, right of the knob (the light is on the left)
            flat_x0, flat_x1, flat_front = cx - w / 2 + 0.004, cx + w / 2 - 0.004, CD - PANEL_D + 0.004
            if big:
                lx = (kx + r + flat_x1) / 2; ly = ky; lw = flat_x1 - kx - r - 0.002
            else:
                lx, ly = kx, (ky - r + flat_front) / 2
                lw = 2 * min(kx - flat_x0, flat_x1 - kx) - 0.002
            face["knobPrint"].append((lx, ly, lw))
    if led:
        lx, ly = cx - w / 2 + 0.0068, CD - 0.0052
        cyl("led bezel", 0.0026, 0.0012, (lx, ly, PANEL_Z + 0.0006), bezel, verts=32)
        cyl("led", 0.0019, 0.0016, (lx, ly, PANEL_Z + 0.001), led_red, verts=32, bevel=0.0006)
    return places

def stompbox(col, knobs, **k):
    """a compact; the side jacks and the power jack, which the click area leaves out (named 'jack')"""
    places = compact(0.0, CW, col, knobs, **k)
    for s in (-1, 1):
        cyl(f"jack {s}", 0.0045, 0.006, (PX + s * (CW / 2 + 0.0025), CD - 0.032, 0.02), chrome, rot=(0, math.pi / 2, 0), verts=24)
    box("jack power", (0.011, 0.005, 0.011), (PX, CD + 0.0022, 0.03), black, bevel=0.001)
    return places
def twin(col, left, right, **k):
    """two compacts' worth in one box: two plates, a light each, the knobs over each half"""
    w = 2 * CW
    places = compact(-CW / 2, CW, col, left, **k) + compact(CW / 2, CW, col, right, **k)
    box("join", (0.004, CD - 0.004, 0.024), (PX, CD / 2, 0.012), paint(col) if isinstance(col, str) else col)
    for s in (-1, 1):
        cyl(f"jack {s}", 0.0045, 0.006, (PX + s * (w / 2 + 0.0025), CD - 0.032, 0.02), chrome, rot=(0, math.pi / 2, 0), verts=24)
    box("jack power", (0.011, 0.005, 0.011), (PX, CD + 0.0022, 0.03), black, bevel=0.001)
    return places

# Each board pedal by its own code (src/frostcab.hpp kBoard; the window finds each picture by the pedal's subtype): its
# colour, and which of its own parameters (index in its kParams) each knob on its face is, left to right.
brushed_plate = textured("brushed plate", 0.3, metal=1.0, kind="noise", scale=900, stops=[(0, rgb("8e9196")), (1, rgb("d6d8dc"))])
PEDAL_SPECS = [
    ("BsMk", lambda: stompbox("2c2e34", [1, 2, 4, 7], strip="cfc8b4")),        # Bass Maker: Bass, Guitar, Tone, Level
    ("BsPr", lambda: stompbox("262c35", [0, 2, 8, 9], strip="f3ead3")),        # Bass Presence: Sub, Growl, Squash, Output
    ("ChLd", lambda: stompbox("242528", [0, 1, 2, 4], strip="f3ead3")),        # Choir Lead: Wet, Choir, Shimmer, Decay
    ("Gt88", lambda: stompbox(mat("candy red", rgb("b3141b"), 0.2, 0.25, **{"Coat Weight": 0.6, "Coat Roughness": 0.05}),
                              [0, 1, 5, 6], strip="f3ead3")),                  # Guitar 808: Wet, Level, Gate, Length
    ("FWah", lambda: stompbox("1b1b1e", [0, 2, 3], plate=brushed_plate)),      # Icicle: Pedal, Auto, Auto speed
    ("Octv", lambda: stompbox("b4b8be", [1, 0])),                              # Avalanche: Volume, Boost (paint is set below)
    ("BBP9", lambda: twin("227c82", [2, 3, 1], [7, 9])),                       # Deep Freeze: -2, -1, Dry | Fuzz output, Speed
    ("FzFc", lambda: stompbox("a3221b", [1, 0])),                              # Frostbite: Volume, Fuzz
    ("MAmp", lambda: stompbox("eadcb2", [0], big=True)),                       # Icebreaker: Gain
    ("TS80", lambda: stompbox("3d8a47", [0, 1, 2])),                           # Thaw: Drive, Tone, Level
    ("DS1c", lambda: stompbox("ee7f18", [2, 1, 0])),                           # DS-1: Level, Tone, Dist
    ("UVib", lambda: stompbox("5a3a8a", [0, 1, 2])),                           # Snow Globe: Speed, Intensity, Volume
    ("PH3s", lambda: stompbox("2c66ad", [0, 1, 2, 3])),                        # Polar: Rate, Depth, Res, Mode
    ("CE2c", lambda: stompbox("8cc3e6", [0, 1])),                              # Aurora: Rate, Depth
    ("TpEc", lambda: stompbox("6b5b3c", [0, 1, 2, 3])),                        # Glacier: Time, Repeats, Mix, Wow/Flutter
    ("SpRv", lambda: stompbox("7a4529", [0, 1, 2])),                           # Cold Spring: Dwell, Mix, Tone
]
paint_cache[("b4b8be", 0.0, 0.3)] = mat("paint silver", rgb("b4b8be"), 0.26, 0.75, **{"Coat Weight": 0.3, "Coat Roughness": 0.1})
PEDALS = [(code, f) for code, f in PEDAL_SPECS]
PEDAL_KNOBS = {}
for code, f in PEDALS:
    CUR[0] = f"pedal-{code}"; PEDAL_KNOBS[code] = f()

# the board the pedals stand on: black loop carpet, an aluminium rail along its back edge (window points 420..650)
CUR[0] = "board"
carpet = textured("carpet", 1.0, kind="noise", scale=900, stops=[(0, rgb("0d0d0f")), (0.55, rgb("17171a")), (1, rgb("26262a"))], bump=0.6)
rail = textured("rail", 0.32, metal=1.0, kind="noise", scale=1600, stops=[(0, rgb("6e7176")), (1, rgb("b9bcc1"))])
y_top, y_bot, rail_d = Y_of(BOARD_TOP_Y), Y_of(BOARD_BOTTOM_Y + 12), 14 / W * ORTHO
box("carpet", (ORTHO * 1.2, y_top - rail_d - y_bot + 0.002, 0.01), (PX, (y_top - rail_d + y_bot) / 2, -0.006), carpet)
box("rail", (ORTHO * 1.2, rail_d, 0.012), (PX, y_top - rail_d / 2, -0.006), rail, bevel=0.0025)

# ------------------------------------------------------------------ the floors that catch the shadows
CUR[0] = "floor"
box("stage floor", (8, 8, 0.01), (0, 2.0, -0.005), mat("floor", rgb("553322"), 0.8))
box("pedal floor", (2, 2, 0.01), (PX, 0.5, -0.005), mat("floor", rgb("553322"), 0.8))

# ------------------------------------------------------------------ the stage behind the stack: three rooms, rendered
# The owner's picks 2026-11-22 (HENDRIX, BLUES HALL, OASIS) kept as the three themes, but built here instead of the painted walls
# (the owner's ask 2026-12-08: "the background is also obviously ai generated and ugly"): a plain room each, lit like the stack,
# dark enough that white words read on it. Each is its own collection; its lights live in it, so they light only it.
def sock(ss, name, typ='RGBA'): return next(s for s in ss if s.name == name and s.type == typ)
def vec_xz(nt):
    """object coordinates as (x, z, y): a pattern node then lays its rows across a wall standing in the x-z plane"""
    tc = nt.nodes.new("ShaderNodeTexCoord"); sp = nt.nodes.new("ShaderNodeSeparateXYZ"); cb = nt.nodes.new("ShaderNodeCombineXYZ")
    nt.links.new(tc.outputs["Object"], sp.inputs[0])
    nt.links.new(sp.outputs["X"], cb.inputs["X"]); nt.links.new(sp.outputs["Z"], cb.inputs["Y"]); nt.links.new(sp.outputs["Y"], cb.inputs["Z"])
    return cb.outputs[0]
def brick_mat(name, c1, c2, mortar, bw, bh, mortar_w=0.012, rough=0.85, bump=0.35, offset=0.5, xz=True, squash=1.0, noise=0.0, grit=0.0):
    """bricks or tiles: Blender's brick pattern (bw x bh metres each, mortar_w of mortar), a little noise in the colour,
    `grit` a fine dark speckle (soot, wear) over it"""
    m = bpy.data.materials.new(name); m.use_nodes = True; nt = m.node_tree; p = nt.nodes["Principled BSDF"]
    p.inputs["Roughness"].default_value = rough
    b = nt.nodes.new("ShaderNodeTexBrick"); b.offset = offset; b.squash = squash
    b.inputs["Color1"].default_value = rgb(c1); b.inputs["Color2"].default_value = rgb(c2); b.inputs["Mortar"].default_value = rgb(mortar)
    b.inputs["Scale"].default_value = 1.0; b.inputs["Brick Width"].default_value = bw; b.inputs["Row Height"].default_value = bh
    b.inputs["Mortar Size"].default_value = mortar_w; b.inputs["Mortar Smooth"].default_value = 0.3
    if xz: v = vec_xz(nt)
    else:
        tc = nt.nodes.new("ShaderNodeTexCoord"); v = tc.outputs["Object"]
    # the pattern well away from zero: Blender's brick rows meet in a seam where a coordinate changes sign
    sh = nt.nodes.new("ShaderNodeMapping"); sh.inputs["Location"].default_value = (37.31, 11.17, 5.73)
    nt.links.new(v, sh.inputs["Vector"]); nt.links.new(sh.outputs[0], b.inputs["Vector"])
    col = b.outputs["Color"]
    if noise > 0:
        n = nt.nodes.new("ShaderNodeTexNoise"); n.inputs["Scale"].default_value = 9; n.inputs["Detail"].default_value = 8
        mx = nt.nodes.new("ShaderNodeMix"); mx.data_type = 'RGBA'; mx.blend_type = 'MULTIPLY'; mx.inputs["Factor"].default_value = noise
        nt.links.new(col, sock(mx.inputs, 'A')); nt.links.new(n.outputs["Color"], sock(mx.inputs, 'B')); col = sock(mx.outputs, 'Result')
    if grit > 0:
        g = nt.nodes.new("ShaderNodeTexNoise"); g.inputs["Scale"].default_value = 140; g.inputs["Detail"].default_value = 12; g.inputs["Roughness"].default_value = 0.7
        nt.links.new(sh.outputs[0], g.inputs["Vector"])
        gr = nt.nodes.new("ShaderNodeValToRGB"); el = gr.color_ramp.elements
        el[0].position, el[0].color = 0.35, (0.25, 0.25, 0.25, 1); el[1].position, el[1].color = 0.65, (1, 1, 1, 1)
        nt.links.new(g.outputs["Fac"], gr.inputs["Fac"])
        mx = nt.nodes.new("ShaderNodeMix"); mx.data_type = 'RGBA'; mx.blend_type = 'MULTIPLY'; mx.inputs["Factor"].default_value = grit
        nt.links.new(col, sock(mx.inputs, 'A')); nt.links.new(gr.outputs["Color"], sock(mx.inputs, 'B')); col = sock(mx.outputs, 'Result')
    nt.links.new(col, p.inputs["Base Color"])
    if bump > 0:
        bp = nt.nodes.new("ShaderNodeBump"); bp.inputs["Strength"].default_value = bump; bp.invert = True
        nt.links.new(b.outputs["Fac"], bp.inputs["Height"]); nt.links.new(bp.outputs["Normal"], p.inputs["Normal"])
    return m
def plaster_mat(name, c0, c1, scale=3.0, rough=0.9, bump=0.08):
    return textured(name, rough, kind="noise", scale=scale, stops=[(0, rgb(c0)), (1, rgb(c1))], bump=bump)
def spot(name, loc, look, power, color, size_deg, blend=0.5, radius=0.15):
    l = bpy.data.lights.new(name, 'SPOT'); l.energy = power; l.color = color; l.spot_size = math.radians(size_deg); l.spot_blend = blend
    l.shadow_soft_size = radius
    o = bpy.data.objects.new(name, l); sc.collection.objects.link(o); o.location = loc
    o.rotation_euler = (Vector(look) - Vector(loc)).to_track_quat('-Z', 'Y').to_euler(); own(o); return o
def point(name, loc, power, color, radius=0.1):
    l = bpy.data.lights.new(name, 'POINT'); l.energy = power; l.color = color; l.shadow_soft_size = radius
    o = bpy.data.objects.new(name, l); sc.collection.objects.link(o); o.location = loc; own(o); return o
WALL_Y = 1.05   # the back wall, behind the deepest cabinet (the rotary speaker, 0.5 m)
# Only the lowest 1.3-1.5 m of a back wall shows (the stack camera looks down at the stack; the board covers the floor
# from window y 420 and the top bar the top 52 pt), and the stack and the names beside it (AMP HEAD on the left, CABINET
# on the right, 300 pt each) fill the middle: each room's props stand near the window's left and right edges.
def lathe(name, prof, loc, m, segs=48):
    """a round thing turned from its profile [(radius, z)], bottom to top; a radius of 0 closes that end"""
    me = bpy.data.meshes.new(name); bm = bmesh.new(); rings = []
    for r, z in prof:
        rings.append([bm.verts.new((0, 0, z))] if r <= 1e-6 else
                     [bm.verts.new((r * math.cos(2 * math.pi * i / segs), r * math.sin(2 * math.pi * i / segs), z)) for i in range(segs)])
    for a, b in zip(rings, rings[1:]):
        for i in range(segs):
            j = (i + 1) % segs
            if len(a) == 1 and len(b) > 1: bm.faces.new((a[0], b[i], b[j]))
            elif len(b) == 1 and len(a) > 1: bm.faces.new((a[i], b[0], a[j]))
            elif len(a) > 1: bm.faces.new((a[i], a[j], b[j], b[i]))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces); bm.to_mesh(me); bm.free()
    o = bpy.data.objects.new(name, me); sc.collection.objects.link(o); o.location = loc
    for f in me.polygons: f.use_smooth = True
    return own(put(o, m))
def strip_mesh(name, rows, m, smooth=True):
    """a sheet from rows of points (each row the same length): leaves, dunes"""
    me = bpy.data.meshes.new(name); bm = bmesh.new()
    vs = [[bm.verts.new(p) for p in row] for row in rows]
    for a, b in zip(vs, vs[1:]):
        for i in range(len(a) - 1): bm.faces.new((a[i], a[i + 1], b[i + 1], b[i]))
    bm.to_mesh(me); bm.free()
    o = bpy.data.objects.new(name, me); sc.collection.objects.link(o)
    for f in me.polygons: f.use_smooth = smooth
    return own(put(o, m))

def room_blues():   # BLUES HALL: an old sooty brick wall over a dark plank stage, a warm pool behind the amp, a blue rake
    box("wall", (9, 0.05, 5), (0, WALL_Y + 0.025, 2.5), brick_mat("old brick", "4a2219", "7a3f2c", "4d443c", 0.215, 0.068, 0.009,
                                                               rough=0.9, bump=0.6, noise=0.45, grit=0.55))
    box("floor", (9, 8, 0.02), (0, WALL_Y - 4, -0.01), brick_mat("planks", "2e1c11", "45291a", "0d0805", 1.3, 0.11, 0.003, rough=0.45, bump=0.2, xz=False, offset=0.37, noise=0.5, grit=0.3))
    box("skirting", (9, 0.03, 0.12), (0, WALL_Y - 0.015, 0.06), mat("skirting", rgb("140e09"), 0.5))
    spot("spot", (0, -1.0, 3.8), (0, WALL_Y, 1.05), 900, (1.0, 0.68, 0.38), 36, 0.85, 0.2)
    spot("rake left", (-4.4, WALL_Y - 0.6, 3.4), (-1.2, WALL_Y, 1.6), 700, (0.5, 0.62, 1.0), 40, 0.9, 0.3)
    spot("rake right", (4.4, WALL_Y - 0.6, 3.4), (1.4, WALL_Y, 1.6), 450, (1.0, 0.55, 0.3), 40, 0.9, 0.3)
    timber = textured("old timber", 0.7, kind="wave", scale=5, stops=[(0, rgb("140b06")), (0.5, rgb("2c1a0e")), (1, rgb("3d2716"))], bump=0.25)
    for side, xpt in ((-1, 140), (1, 1140)):
        y = WALL_Y - 0.09; x = at_pt(xpt, 250, y).x
        box(f"post {side}", (0.17, 0.17, 4.0), (x, y, 2.0), timber, bevel=0.01)
    bulb = glow("bulb", rgb("ff9a3a"), 2.5); fil = glow("filament", rgb("ffd28a"), 80); brass_s = mat("socket brass", rgb("8a6a2e"), 0.4, 1.0); cord = mat("cord", rgb("0a0a0a"), 0.5)
    for side, xpt in ((-1, 66), (1, 1214)):
        y = WALL_Y - 0.5; c = at_pt(xpt, 150, y)
        sphere(f"bulb {side}", 0.045, (c.x, y, c.z), bulb, scale=(1, 1, 1.35))
        for k in (-1, 1):   # the filament: two glowing loops, seen through the glass
            box(f"filament {side} {k}", (0.003, 0.003, 0.05), (c.x + 0.011 * k, y - 0.046, c.z), fil)
        cyl(f"socket {side}", 0.02, 0.06, (c.x, y, c.z + 0.085), brass_s, verts=24)
        cyl(f"cord {side}", 0.004, 3.0, (c.x, y, c.z + 1.6), cord, verts=8)
        point(f"bulb light {side}", (c.x, y - 0.05, c.z), 40, (1.0, 0.62, 0.28), 0.03)

def room_hendrix():   # HENDRIX: a deep purple velvet drape in heavy folds, raked by magenta and amber stage lights, a black stage
    # (a first try printed an oil-wheel light show on the cloth as glowing blobs: it looked like a texture, not light, so
    # the colour now comes only from the lamps, raking across the folds from the sides as stage lights do)
    me = bpy.data.meshes.new("drape"); bm = bmesh.new(); nx, nz = 720, 2
    for i in range(nx + 1):
        for k in range(nz + 1):
            x = -4.5 + 9 * i / nx
            y = WALL_Y + 0.085 * math.sin(x * 2 * math.pi / 0.34) + 0.03 * math.sin(x * 2 * math.pi / 0.13 + 1.3) + 0.02 * math.sin(x * 2 * math.pi / 0.83 + 0.4)
            bm.verts.new((x, y, 5 * k / nz))
    bm.verts.ensure_lookup_table()
    for i in range(nx):
        for k in range(nz):
            a = i * (nz + 1) + k; bm.faces.new((bm.verts[a], bm.verts[a + nz + 1], bm.verts[a + nz + 2], bm.verts[a + 1]))
    bm.to_mesh(me); bm.free()
    o = bpy.data.objects.new("drape", me); sc.collection.objects.link(o)
    for f in o.data.polygons: f.use_smooth = True
    m = bpy.data.materials.new("velvet"); m.use_nodes = True; nt = m.node_tree; pr = nt.nodes["Principled BSDF"]
    pr.inputs["Base Color"].default_value = rgb("3a1452"); pr.inputs["Roughness"].default_value = 0.9
    pr.inputs["Sheen Weight"].default_value = 1.0; pr.inputs["Sheen Tint"].default_value = rgb("d9a6ff"); pr.inputs["Sheen Roughness"].default_value = 0.3
    own(put(o, m))
    box("floor", (9, 8, 0.02), (0, WALL_Y - 4, -0.01), textured("black stage", 0.45, kind="noise", scale=30, stops=[(0, rgb("09090b")), (1, rgb("1c1a1f"))], bump=0.05))
    spot("magenta rake", (-4.6, WALL_Y - 0.9, 3.2), (-0.4, WALL_Y, 1.5), 1600, (0.85, 0.25, 1.0), 46, 0.85, 0.3)
    spot("amber rake", (4.6, WALL_Y - 0.9, 3.2), (0.4, WALL_Y, 1.5), 1300, (1.0, 0.55, 0.18), 46, 0.85, 0.3)
    spot("pool", (0, -0.6, 4.2), (0, WALL_Y - 0.3, 0.6), 420, (1.0, 0.8, 0.6), 34, 0.9, 0.25)
    # two lava lamps on the floor, one at each edge of the window: a gold cone, the glass with its wax, a gold cap
    lava = bpy.data.materials.new("lava"); lava.use_nodes = True; nt = lava.node_tree; pr = nt.nodes["Principled BSDF"]
    pr.inputs["Base Color"].default_value = rgb("3a0a20"); pr.inputs["Roughness"].default_value = 0.1
    tc = nt.nodes.new("ShaderNodeTexCoord"); mp = nt.nodes.new("ShaderNodeMapping"); mp.inputs["Scale"].default_value = (1, 1, 0.45)
    n = nt.nodes.new("ShaderNodeTexNoise"); n.inputs["Scale"].default_value = 4.5; n.inputs["Detail"].default_value = 0; n.inputs["Roughness"].default_value = 0.3
    nt.links.new(tc.outputs["Object"], mp.inputs["Vector"]); nt.links.new(mp.outputs[0], n.inputs["Vector"])
    ramp = nt.nodes.new("ShaderNodeValToRGB"); el = ramp.color_ramp.elements
    el[0].position, el[0].color = 0.55, rgb("7a0c3e"); el[1].position, el[1].color = 0.58, rgb("ffb13d")   # about a third wax
    nt.links.new(n.outputs["Fac"], ramp.inputs["Fac"]); nt.links.new(ramp.outputs["Color"], pr.inputs["Emission Color"])
    pr.inputs["Emission Strength"].default_value = 3.2
    lamp_gold = mat("lamp gold", rgb("c9a24a"), 0.22, 1.0)
    for side, xpt in ((-1, 92), (1, 1188)):
        y = WALL_Y - 0.45; x = at_pt(xpt, 300, y).x; s = 1.0
        lathe(f"lava base {side}", [(0, 0), (0.115 * s, 0), (0.118 * s, 0.025 * s), (0.072 * s, 0.30 * s), (0.078 * s, 0.31 * s), (0, 0.31 * s)], (x, y, 0), lamp_gold)
        glass = [(0.074 + 0.024 * math.sin(math.pi / 2 * t / 0.4) if t < 0.4 else 0.098 - 0.054 * ((t - 0.4) / 0.6) ** 1.25, 0.31 + 0.55 * t)
                 for t in [i / 24 for i in range(25)]]   # widest 2/5 up, then the long taper
        lathe(f"lava glass {side}", [(0, 0.31 * s)] + [(r * s, z * s) for r, z in glass] + [(0, 0.86 * s)], (x, y, 0), lava)
        lathe(f"lava cap {side}", [(0, 0.855 * s), (0.048 * s, 0.855 * s), (0.03 * s, 0.95 * s), (0, 0.95 * s)], (x, y, 0), lamp_gold)
        point(f"lava glow {side}", (x, y - 0.12, 0.6 * s), 60, (1.0, 0.42, 0.55), 0.08)

def room_oasis():   # OASIS: a night beyond a low courtyard wall (the old painted wall: a desert oasis at night, lanterns, palms, moon)
    SKY_Y = WALL_Y + 5.0
    sky = bpy.data.materials.new("night sky"); sky.use_nodes = True; nt = sky.node_tree
    for n_ in list(nt.nodes): nt.nodes.remove(n_)
    out = nt.nodes.new("ShaderNodeOutputMaterial"); em = nt.nodes.new("ShaderNodeEmission"); em.inputs["Strength"].default_value = 1.7
    tc = nt.nodes.new("ShaderNodeTexCoord"); sp = nt.nodes.new("ShaderNodeSeparateXYZ"); nt.links.new(tc.outputs["Object"], sp.inputs[0])
    mr = nt.nodes.new("ShaderNodeMapRange"); mr.inputs["From Min"].default_value = -1.6; mr.inputs["From Max"].default_value = 1.4
    nt.links.new(sp.outputs["Z"], mr.inputs["Value"])
    ramp = nt.nodes.new("ShaderNodeValToRGB"); el = ramp.color_ramp.elements
    el[0].position, el[0].color = 0.0, rgb("5a78a8"); el[1].position, el[1].color = 1.0, rgb("070b1e")
    e = el.new(0.3); e.color = rgb("21386a")
    nt.links.new(mr.outputs["Result"], ramp.inputs["Fac"])
    # stars: one per 17 cm cell, 5 mm across (about 2 px at the full 2560), each its own brightness
    vo = nt.nodes.new("ShaderNodeTexVoronoi"); vo.inputs["Scale"].default_value = 6; nt.links.new(vec_xz(nt), vo.inputs["Vector"])
    st0 = nt.nodes.new("ShaderNodeValToRGB"); st0.color_ramp.interpolation = 'EASE'; se = st0.color_ramp.elements
    se[0].position, se[0].color = 0.0, (1, 1, 1, 1); se[1].position, se[1].color = 0.032, (0, 0, 0, 1)
    nt.links.new(vo.outputs["Distance"], st0.inputs["Fac"])
    st = nt.nodes.new("ShaderNodeMix"); st.data_type = 'RGBA'; st.blend_type = 'MULTIPLY'; st.inputs["Factor"].default_value = 1.0
    sv = nt.nodes.new("ShaderNodeMath"); sv.operation = 'POWER'; sv.inputs[1].default_value = 3.0
    sep = nt.nodes.new("ShaderNodeSeparateColor"); nt.links.new(vo.outputs["Color"], sep.inputs[0]); nt.links.new(sep.outputs[0], sv.inputs[0])
    sv4 = nt.nodes.new("ShaderNodeMath"); sv4.operation = 'MULTIPLY'; sv4.inputs[1].default_value = 6.0; nt.links.new(sv.outputs[0], sv4.inputs[0])
    nt.links.new(st0.outputs["Color"], sock(st.inputs, 'A')); nt.links.new(sv4.outputs[0], sock(st.inputs, 'B'))
    star_out = sock(st.outputs, 'Result')
    add = nt.nodes.new("ShaderNodeMix"); add.data_type = 'RGBA'; add.blend_type = 'ADD'
    nt.links.new(mr.outputs["Result"], add.inputs["Factor"])
    nt.links.new(ramp.outputs["Color"], sock(add.inputs, 'A')); nt.links.new(star_out, sock(add.inputs, 'B'))
    nt.links.new(sock(add.outputs, 'Result'), em.inputs["Color"]); nt.links.new(em.outputs[0], out.inputs["Surface"])
    box("sky", (24, 0.02, 6), (0, SKY_Y, 1.6), sky)
    # the moon, up on the right, clear of the theme names and the cabinet's name
    mc = at_pt(1070, 104, SKY_Y - 0.05); mr_ = (at_pt(1070 + 26, 104, SKY_Y - 0.05) - mc).length
    moon = glow("moon", rgb("f2eee0"), 5.0)
    cyl("moon", mr_, 0.01, (mc.x, mc.y, mc.z), moon, rot=(math.pi / 2, 0, 0), verts=64)
    halo = bpy.data.materials.new("moon halo"); halo.use_nodes = True; nt = halo.node_tree
    for n_ in list(nt.nodes): nt.nodes.remove(n_)
    out = nt.nodes.new("ShaderNodeOutputMaterial"); mix = nt.nodes.new("ShaderNodeMixShader"); tr = nt.nodes.new("ShaderNodeBsdfTransparent")
    em = nt.nodes.new("ShaderNodeEmission"); em.inputs["Color"].default_value = rgb("9fb4dc"); em.inputs["Strength"].default_value = 1.0
    tc = nt.nodes.new("ShaderNodeTexCoord"); mp = nt.nodes.new("ShaderNodeMapping"); mp.inputs["Scale"].default_value = (1 / (3.2 * mr_),) * 3
    gr = nt.nodes.new("ShaderNodeTexGradient"); gr.gradient_type = 'QUADRATIC_SPHERE'
    nt.links.new(tc.outputs["Object"], mp.inputs["Vector"]); nt.links.new(mp.outputs[0], gr.inputs["Vector"])
    pw = nt.nodes.new("ShaderNodeMath"); pw.operation = 'MULTIPLY'; pw.inputs[1].default_value = 0.55; nt.links.new(gr.outputs["Fac"], pw.inputs[0])
    nt.links.new(pw.outputs[0], mix.inputs["Fac"]); nt.links.new(tr.outputs[0], mix.inputs[1]); nt.links.new(em.outputs[0], mix.inputs[2])
    nt.links.new(mix.outputs[0], out.inputs["Surface"])
    cyl("moon halo", 3.2 * mr_, 0.005, (mc.x, mc.y + 0.03, mc.z), halo, rot=(math.pi / 2, 0, 0), verts=64)
    # dunes: three ridges, nearer ones lower, each a real ridge (a gentle face toward us, a steeper one behind, the crest
    # wandering), so the low moon shades them
    sand = mat("sand", rgb("a88e6a"), 0.95)
    for k, (dy, h0, bumps) in enumerate(((3.6, 0.95, ((0.22, 3.1, 0.4), (0.1, 1.3, 2.0))), (2.6, 0.72, ((0.18, 2.4, 1.7), (0.07, 0.9, 0.2))),
                                         (1.7, 0.5, ((0.12, 1.9, 3.1), (0.05, 0.7, 1.1))))):
        y = WALL_Y + dy; xs = [-7 + 14 * i / 240 for i in range(241)]
        hx = [h0 + sum(a * math.sin(2 * math.pi * x / pd + ph) for a, pd, ph in bumps) for x in xs]
        cx_ = [0.22 * math.sin(2 * math.pi * x / 2.7 + k) + 0.08 * math.sin(2 * math.pi * x / 0.9 + 2 * k) for x in xs]
        rows = []
        for d in [-1.6 + 2.4 * r / 30 for r in range(31)]:
            row = []
            for x, h, c_ in zip(xs, hx, cx_):
                u = d - c_; f = math.exp(-(u / 0.85) ** 2) if u < 0 else math.exp(-(u / 0.45) ** 2)
                row.append((x, y + d, h * f - 0.06))
            rows.append(row)
        strip_mesh(f"dune {k}", rows, sand)
    # two palms leaning out of the frame at its edges, behind the wall
    frond = mat("palm frond", rgb("2c4a2e"), 0.6); bark = textured("palm bark", 0.9, kind="stripes", scale=40, stops=[(0, rgb("1a120b")), (1, rgb("3a2a1a"))], bump=0.4)
    for side, xpt in ((-1, 70), (1, 1210)):
        y = WALL_Y + 1.2; base = at_pt(xpt, 300, y); x0 = base.x; h = 1.55; lean = 0.22 * side
        rings = []
        for k in range(15):
            t = k / 14; r = 0.1 - 0.045 * t
            rings.append([(x0 + lean * t * t + r * math.cos(2 * math.pi * i / 14), y + r * math.sin(2 * math.pi * i / 14), h * t) for i in range(15)])
        strip_mesh(f"palm trunk {side}", rings, bark)
        cx, cz = x0 + lean, h
        for f_ in range(12):
            th = 2 * math.pi * f_ / 12 + 0.25; L = 0.75 + 0.3 * ((f_ * 5) % 4) / 3; droop = 0.7 + 0.35 * abs(math.cos(th))
            rows = []
            for k in range(13):
                t = k / 12; w = 0.13 * math.sin(math.pi * min(1.0, t * 1.08)) + 0.006
                px, py, pz = cx + math.cos(th) * L * t, y + math.sin(th) * L * t * 0.7, cz + 0.22 * t - droop * t * t
                nx_, ny_ = -math.sin(th), math.cos(th) * 0.7
                rows.append([(px + nx_ * w, py + ny_ * w, pz - 0.03 * w), (px, py, pz + 0.02), (px - nx_ * w, py - ny_ * w, pz - 0.03 * w)])
            strip_mesh(f"palm frond {side} {f_}", rows, frond)
    # the low wall: adobe, a zellige band, a dark coping; the terracotta floor in front
    box("low wall", (12, 0.28, 0.56), (0, WALL_Y + 0.14, 0.28), plaster_mat("adobe", "5e3f27", "86603e", scale=3.0, bump=0.18))
    box("coping", (12, 0.34, 0.05), (0, WALL_Y + 0.14, 0.585), mat("coping", rgb("3a271a"), 0.8))
    box("tiles", (12, 0.01, 0.15), (0, WALL_Y - 0.006, 0.19), brick_mat("zellige", "17507a", "2a8574", "d8ccb0", 0.05, 0.05, 0.004, rough=0.25, bump=0.25, offset=0.0, noise=0.6))
    box("tile edge", (12, 0.02, 0.018), (0, WALL_Y - 0.01, 0.272), mat("tile edge", rgb("1b4f6e"), 0.3))
    box("floor", (12, 8, 0.02), (0, WALL_Y - 4, -0.01), brick_mat("terracotta", "6a3520", "7f4329", "3b2418", 0.3, 0.3, 0.006, rough=0.7, bump=0.2, xz=False, offset=0.0, noise=0.4, grit=0.3))
    # two brass lanterns on the wall, their light warm on the plaster; the moon cool on everything
    brass = mat("brass", rgb("b08a3c"), 0.35, 1.0); flame = glow("lantern glass", rgb("ffae45"), 9)
    for side, xpt in ((-1, 150), (1, 1130)):
        y = WALL_Y + 0.08; x = at_pt(xpt, 250, y).x; z0 = 0.61; s = 1.15
        cyl(f"lantern base {side}", 0.072 * s, 0.03 * s, (x, y, z0 + 0.015 * s), brass, verts=6)
        cyl(f"lantern glass {side}", 0.058 * s, 0.18 * s, (x, y, z0 + 0.12 * s), flame, verts=6)
        for i in range(6):
            a = 2 * math.pi * i / 6
            box(f"lantern bar {side} {i}", (0.01 * s, 0.01 * s, 0.18 * s), (x + 0.062 * s * math.cos(a), y + 0.062 * s * math.sin(a), z0 + 0.12 * s), brass)
        lathe(f"lantern dome {side}", [(0, 0), (0.076 * s, 0), (0.05 * s, 0.05 * s), (0.012 * s, 0.1 * s), (0, 0.105 * s)], (x, y, z0 + 0.21 * s), brass, segs=6)
        point(f"lantern light {side}", (x, y - 0.1, z0 + 0.12 * s), 55, (1.0, 0.6, 0.26), 0.05)
    ml = bpy.data.lights.new("moonlight", 'SUN'); ml.energy = 1.1; ml.color = (0.62, 0.72, 1.0); ml.angle = math.radians(1)
    mo = bpy.data.objects.new("moonlight", ml); sc.collection.objects.link(mo)
    mo.rotation_euler = Vector((-0.8, 0.5, -0.33)).to_track_quat('-Z', 'Y').to_euler(); own(mo)   # low, from the moon's side

ROOMS = [("hendrix", room_hendrix), ("blues", room_blues), ("oasis", room_oasis)]   # built below, once the stack camera is placed

# ------------------------------------------------------------------ cameras: the stack, and the pedals (from straight above)
def camera(name, loc, look, lens, shift=(0, 0)):
    d = bpy.data.cameras.new(name); d.lens = lens; d.sensor_width = 36; d.sensor_fit = 'HORIZONTAL'; d.clip_end = 60
    d.shift_x, d.shift_y = shift
    o = bpy.data.objects.new(name, d); sc.collection.objects.link(o); o.location = Vector(loc)
    o.rotation_euler = (Vector(look) - Vector(loc)).to_track_quat('-Z', 'Y').to_euler(); return o
# 2026-12-08: the stack stands a size smaller (the same view, zoomed out) so the pedal board fits under it: its floor line
# at STACK_FLOOR_Y, the tallest stack (a head on the rotary speaker) still clear of the top bar.
STACK_SCALE, STACK_FLOOR_Y = 0.82, 412.0
STACK_CAM = camera("stack cam", (0, -5.2, 1.25), (0, 0, 0.55), 49 * STACK_SCALE, (0, -0.07))
d = bpy.data.cameras.new("pedal cam"); d.type = 'ORTHO'; d.ortho_scale = ORTHO; d.sensor_fit = 'HORIZONTAL'; d.clip_end = 10
PEDAL_CAM = bpy.data.objects.new("pedal cam", d); sc.collection.objects.link(PEDAL_CAM)
PEDAL_CAM.location = (PX, Y_of(H / 2), 2.0); PEDAL_CAM.rotation_euler = (0, 0, 0)   # straight down, the pedal's back up
sc.render.resolution_x, sc.render.resolution_y = W * 2, H * 2
bpy.context.view_layer.update()

def to_pt(cam, pw):
    v = world_to_camera_view(sc, cam, Vector(pw)); return (v.x * W, (1 - v.y) * H)
for _ in range(3):   # put the stack's floor line where the board wants it
    fy = to_pt(STACK_CAM, (0, 0, 0))[1]
    STACK_CAM.data.shift_y -= (fy - STACK_FLOOR_Y) / W
    bpy.context.view_layer.update()
def at_pt(xpt, ypt, plane_y, cam=None):
    """the world point on the plane y = plane_y that the stack camera shows at window point (xpt, ypt): the rooms put
    their lamps, posts and palms where the window has room for them (beside the stack, clear of the names)"""
    cam = cam or STACK_CAM
    bpy.context.view_layer.update()
    tr, br, bl, tl = [cam.matrix_world @ v for v in cam.data.view_frame(scene=sc)]
    q = tl + (tr - tl) * (xpt / W) + (bl - tl) * (ypt / H)
    o = cam.matrix_world.translation; d = q - o
    return o + d * ((plane_y - o.y) / d.y)
_chk = to_pt(STACK_CAM, at_pt(100, 200, 1.0))
assert abs(_chk[0] - 100) < 0.5 and abs(_chk[1] - 200) < 0.5, f"at_pt is not to_pt's inverse: {_chk}"
for key, f in ROOMS:
    CUR[0] = f"room-{key}"; f()
def rect_of(cam, name, skip=()):
    pts = [to_pt(cam, o.matrix_world @ Vector(v)) for o in COLL[name].objects if o.type == 'MESH' and not any(o.name.startswith(s) for s in skip) for v in o.bound_box]
    return [min(p[0] for p in pts), min(p[1] for p in pts), max(p[0] for p in pts), max(p[1] for p in pts)]
MARGIN = 26
def crop_of(r):
    return [max(0, math.floor(r[0] - MARGIN)), max(0, math.floor(r[1] - MARGIN * 0.5)), min(W, math.ceil(r[2] + MARGIN * 1.4)), min(H, math.ceil(r[3] + MARGIN * 0.8))]
def pedal_crop(r):   # the key light is up and to the left: the shadow falls right and towards you (tools/make_art.sh fades 15 pt of edge)
    return [max(0, math.floor(r[0] - 18)), max(0, math.floor(r[1] - 18)), min(W, math.ceil(r[2] + 34)), min(H, math.ceil(r[3] + 30))]

layout = {"W": W, "H": H, "cabs": [], "heads": [], "pedals": []}
for k, key in enumerate(CABS):
    r = rect_of(STACK_CAM, f"cab-{k}"); layout["cabs"].append({"key": key, "hit": r, "crop": crop_of(r)})
for j, key in enumerate(HEADS):
    row = []
    for k in range(len(SEATS)):
        r = rect_of(STACK_CAM, f"head-{j}-{k}"); row.append({"hit": r, "crop": crop_of(r)})
    layout["heads"].append({"key": key, "on": row})
anchor = to_pt(PEDAL_CAM, (PX, 0, 0))
for code, _ in PEDALS:
    hit = rect_of(PEDAL_CAM, f"pedal-{code}", skip=("jack", "thumbscrew"))
    knobs = []
    for idx, kx, ky, kr in PEDAL_KNOBS[code]:
        c = to_pt(PEDAL_CAM, (kx, ky, PANEL_Z + 0.013)); knobs.append([idx, c[0], c[1], kr * W / ORTHO])
    plates = []
    for a, b in PEDAL_FACE[code]["plates"]:
        pa, pb = to_pt(PEDAL_CAM, a), to_pt(PEDAL_CAM, b)
        plates.append([min(pa[0], pb[0]), min(pa[1], pb[1]), max(pa[0], pb[0]), max(pa[1], pb[1])])
    knob_print = []   # each knob's name: its centre and the widest it may be on the panel, in window points (knobs' order)
    for lx, ly, lw in PEDAL_FACE[code]["knobPrint"]:
        a, b = to_pt(PEDAL_CAM, (lx - lw / 2, ly, PANEL_Z)), to_pt(PEDAL_CAM, (lx + lw / 2, ly, PANEL_Z))
        knob_print.append([(a[0] + b[0]) / 2, (a[1] + b[1]) / 2, abs(b[0] - a[0])])
    layout["pedals"].append({"code": code, "hit": hit, "crop": pedal_crop(rect_of(PEDAL_CAM, f"pedal-{code}")), "knobs": knobs,
                             "plates": plates, "knobPrint": knob_print})
layout["pedalAnchor"] = anchor
layout["floorY"] = to_pt(STACK_CAM, (0, 0, 0))[1]
layout["board"] = [0, BOARD_TOP_Y, W, BOARD_BOTTOM_Y]
layout["walls"] = [k for k, _ in ROOMS]
json.dump(layout, open(os.path.join(OUT, "layout.json"), "w"), indent=1)
print("LAYOUT", json.dumps({"cab0": layout["cabs"][0]["hit"], "rot": layout["cabs"][5]["hit"], "head0on5": layout["heads"][0]["on"][5]["hit"],
                            "pedal": layout["pedals"][2]["hit"], "anchor": anchor, "floorY": layout["floorY"], "shift": STACK_CAM.data.shift_y}))
bpy.ops.wm.save_as_mainfile(filepath=os.path.join(OUT, "cab.blend"))
if "--layout-only" in argv:
    sys.exit(0)

# ------------------------------------------------------------------ light: the stack's warm key from the front left, a cool rim;
# the pedals' soft key from above and up-left (their shadows fall right and towards you), a fill, a top light
world = bpy.data.worlds.new("stage"); sc.world = world; world.use_nodes = True
world.node_tree.nodes["Background"].inputs["Color"].default_value = (0.03, 0.025, 0.03, 1)
def area(name, loc, look, size, power, color):
    l = bpy.data.lights.new(name, 'AREA'); l.size = size; l.energy = power; l.color = color
    o = bpy.data.objects.new(name, l); sc.collection.objects.link(o); o.location = loc
    o.rotation_euler = (Vector(look) - Vector(loc)).to_track_quat('-Z', 'Y').to_euler(); o.visible_camera = False
    return o
area("key 0", (-2.0, -2.6, 2.8), (0, 0.1, 0.4), 2.4, 230, (1.0, 0.86, 0.74))
area("fill 0", (2.2, -2.4, 1.4), (0, 0.1, 0.5), 2.5, 60, (0.8, 0.85, 1.0))
area("top 0", (0, -0.4, 3.2), (0, 0.2, 0.3), 2.5, 80, (1.0, 0.95, 0.9))
area("rim 0", (0.8, 1.8, 2.2), (0, 0.1, 0.5), 1.5, 110, (1.0, 0.8, 0.6))
area("pedal key", (PX - 0.55, 0.55, 1.1), (PX, 0.06, 0.0), 0.7, 34, (1.0, 0.93, 0.85))
area("pedal fill", (PX + 0.6, -0.35, 0.7), (PX, 0.06, 0.0), 0.9, 9, (0.82, 0.88, 1.0))
area("pedal top", (PX, 0.06, 1.3), (PX, 0.06, 0.0), 1.2, 14, (1.0, 0.97, 0.94))

sc.render.engine = 'CYCLES'
try:
    prefs = bpy.context.preferences.addons["cycles"].preferences
    for kind in ('METAL', 'OPTIX', 'CUDA', 'ONEAPI', 'HIP'):
        try:
            prefs.compute_device_type = kind; prefs.get_devices()
            if any(dv.type == kind for dv in prefs.devices): break
        except Exception: pass
    for dv in prefs.devices: dv.use = dv.type != 'CPU' or not any(x.type != 'CPU' for x in prefs.devices)
    sc.cycles.device = 'GPU' if any(dv.use and dv.type != 'CPU' for dv in prefs.devices) else 'CPU'
    print("render device:", prefs.compute_device_type, sc.cycles.device, [dv.name for dv in prefs.devices if dv.use])
except Exception as e:
    print("GPU not available:", e)
sc.cycles.samples = SAMPLES; sc.cycles.use_denoising = True; sc.cycles.seed = 5
sc.view_settings.view_transform = 'AgX'
try: sc.view_settings.look = 'AgX - Punchy'
except Exception: pass
def png():
    sc.render.image_settings.file_format = 'PNG'; sc.render.image_settings.color_mode = 'RGBA'; sc.render.film_transparent = True
def jpeg():
    sc.render.image_settings.file_format = 'JPEG'; sc.render.image_settings.color_mode = 'RGB'; sc.render.image_settings.quality = 88
    sc.render.film_transparent = False
png()

def show(names, catchers=()):
    """render only these collections; `catchers` are shown as shadow catchers (the floor, the cab under a head)"""
    for n, c in COLL.items():
        c.hide_render = n not in names and n not in catchers
        for o in c.objects:
            o.is_shadow_catcher = n in catchers
def render_to(path, crop):
    sc.render.use_border = crop is not None; sc.render.use_crop_to_border = crop is not None
    if crop is not None:
        sc.render.border_min_x, sc.render.border_max_x = crop[0] / W, crop[2] / W
        sc.render.border_min_y, sc.render.border_max_y = 1 - crop[3] / H, 1 - crop[1] / H
    sc.render.resolution_percentage = PCT
    sc.render.filepath = path; bpy.ops.render.render(write_still=True)

if "--preview" in argv:   # the biggest stack on each wall and four pedals on the board, for checking the framing
    sc.camera = STACK_CAM; jpeg()
    show(["cab-5", "head-0-5", "room-blues"]); render_to(os.path.join(OUT, "preview-stack.jpg"), None)
    sc.camera = PEDAL_CAM
    show(["board", "pedal-TS80"]); render_to(os.path.join(OUT, "preview-pedal.jpg"), None)
    sys.exit(0)

sc.camera = STACK_CAM
# A room is lit by its own lamps: the stack's key, fill, top and rim light only a fifth as much of it (at full they lit
# every wall flat and even, the brick like a printed pattern), and it is a little out of focus behind the amp, as in a
# photograph focused on the stack (the amps and cabinets render sharp).
STACK_LAMPS = [bpy.data.objects[n] for n in ("key 0", "fill 0", "top 0", "rim 0")]
for key, _ in ROOMS:
    if want("walls", f"wall-{key}"):
        full = [o.data.energy for o in STACK_LAMPS]
        for o in STACK_LAMPS: o.data.energy *= 0.2
        STACK_CAM.data.dof.use_dof = True; STACK_CAM.data.dof.focus_distance = (STACK_CAM.location - Vector((0, 0, 0.55))).length
        STACK_CAM.data.dof.aperture_fstop = 0.7
        jpeg(); show([f"room-{key}"]); render_to(os.path.join(OUT, f"wall-{key}.jpg"), None)
        STACK_CAM.data.dof.use_dof = False
        for o, e in zip(STACK_LAMPS, full): o.data.energy = e
png()
for k in range(len(CABS)):
    if want("cabs", f"cab-{k}"):
        show([f"cab-{k}"], ["floor"]); render_to(os.path.join(OUT, f"cab-{k}.png"), layout["cabs"][k]["crop"])
for j in range(len(HEADS)):
    for k in range(len(SEATS)):
        if want("heads", f"head-{j}-{k}"):
            under = ["floor"] + ([f"cab-{k}"] if k < len(CABS) else [])
            show([f"head-{j}-{k}"], under); render_to(os.path.join(OUT, f"head-{j}-{k}.png"), layout["heads"][j]["on"][k]["crop"])
sc.camera = PEDAL_CAM
if want("board"):
    jpeg(); show(["board"]); render_to(os.path.join(OUT, "board.jpg"), layout["board"]); png()
for i, (code, _) in enumerate(PEDALS):
    if want("pedals", f"pedal-{code}"):
        show([f"pedal-{code}"], ["floor"]); render_to(os.path.join(OUT, f"pedal-{code}.png"), layout["pedals"][i]["crop"])
print("DONE", OUT)
