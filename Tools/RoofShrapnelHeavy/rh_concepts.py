"""Heavy roof shrapnel cannon concepts (2026-12-15): six larger versions of the Roof Shrapnel Cannon field kit for
heavy German vehicles (hosts to be decided). Each design reuses the wall turret's own parts (SM_Shrapnel_Base,
_Swivel, _Yoke, _Slide, _Case, painted with the German MI_RoofShrapnel) at a larger scale; new parts (plates, cupola,
pedestal, platform) are modelled here on the same 4x4 atlas (tiles as in ShrapnelArt/model.py), so no new textures.

Run: D:/Blender/BlenderSoftware/5/Blender5.0.exe -b --factory-startup -P rh_concepts.py
Writes Saved/RoofShrapnelHeavy/scenes/<id>.json (+ <id>.fbx with the new parts, mount space: x forward, z 0 = roof).
Render with rh_render.py. The current kit is scale 0.38 (EmbeddedShrapnelTurret.cpp RoofStation::Scale).
"""
import json
import math
import os
from math import cos, pi, radians, sin

import bpy
import mathutils

OUT = "D:/UE5Projects/RTS_Survival/Saved/RoofShrapnelHeavy/scenes/"
os.makedirs(OUT, exist_ok=True)
ART = "/Game/RTS_Survival/Blueprints/Turrets/StandaloneTurrets/RusShrapnel/"
PAINT = "/Game/RTS_Survival/Blueprints/Turrets/EmbInfantryTurrets/German/MI_RoofShrapnel"
VEH = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/"
SOLDIER = "/Game/RTS_Survival/Blueprints/Squads/SquadUnits/Skeletons/PostApocalyptic/Mesh/SK_PostApoSoldier"
IDLE = "/Game/RTS_Survival/Blueprints/Squads/SquadUnits/Anims/TeamWeaponAnims/Idle/Anim_TW_StandingIdle"
LOADER = "/Game/RTS_Survival/Blueprints/Squads/SquadUnits/Anims/TeamWeaponAnims/Crew/PaK40/AN_TW_PaK40_Loader_Idle"
PIVOT = 142.0           # swivel/slide pivot above the base at scale 1
HATCH = -55.0           # a gunner standing in a roof hatch: feet this far under the roof
# Hosts: the vehicle Blueprints (the training preview meshes draw as wireframes). mount = roof spot traced in the renderer.
KT = {"name": "King Tiger", "bp": VEH + "Ger_Heavy/TigerII/Ger_Vehicle_TigerII", "loc": [0, 0, 0], "mount": [-70, 0]}
JP = {"name": "Jagdpanther", "bp": VEH + "Ger_Heavy/JagdPanther/Ger_Vehicle_JagdPanther", "loc": [0, 1100, 0], "mount": [-140, 0]}
JPZ = {"name": "Jagdpanzer IV/70 (today)", "bp": VEH + "Ger_Medium/JagdPanzerIV70/Ger_Vehicle_JagdPanzerIV70",
       "loc": [0, -1000, 0], "mount": [-6, 42]}


# ---------------------------------------------------------------- Blender helpers (as ShrapnelArt/model.py)
def point(x, y, z):
    return mathutils.Vector((x, -y, z)) / 100


def uv(tile, u, v):
    return ((tile % 4 + .03 + .94 * u) / 4, 1 - (tile // 4 + .03 + .94 * (1 - v)) / 4)


MAT = None


def finish(o, c, t, b, rot, roundpart=False, face=None):
    verts = o.data.vertices
    layer = o.data.uv_layers.active or o.data.uv_layers.new()
    dims = o.dimensions[:]
    for f in o.data.polygons:
        axis = max(range(3), key=lambda j: abs(f.normal[j]))
        idx = [j for j in range(3) if j != axis]
        decal = face is not None and axis == 0 and f.normal.x > .99
        for k in f.loop_indices:
            p = verts[o.data.loops[k].vertex_index].co
            u, v = [p[j] / max(dims[j], 1e-4) + .5 for j in idx]
            if roundpart and abs(f.normal.z) < .01:
                mid = math.atan2(f.normal.y, f.normal.x)
                ang = math.atan2(p.y, p.x)
                u = (mid + pi + math.atan2(sin(ang - mid), cos(ang - mid))) / (2 * pi)
                v = p.z / max(dims[2], 1e-4) + .5
            layer.data[k].uv = uv(face if decal else t, u, v)
    o.location = point(*c)
    o.rotation_euler = tuple(map(radians, rot))
    o.data.materials.append(MAT)
    if b:
        m = o.modifiers.new("rim", "BEVEL")
        m.width = b / 100
        m.segments = 2
        m.limit_method = "ANGLE"
        m.angle_limit = .57
        m.harden_normals = True
        o.modifiers.new("wn", "WEIGHTED_NORMAL")
    return o


def box(c, size, t=0, b=.6, rot=(0, 0, 0), face=None):
    bpy.ops.mesh.primitive_cube_add(size=1)
    o = bpy.context.object
    o.dimensions = [d / 100 for d in size]
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    return finish(o, c, t, b, rot, face=face)


def cyl(c, r, h, t=1, axis="z", b=.35, n=32, r2=None):
    bpy.ops.mesh.primitive_cone_add(radius1=r / 100, radius2=(r if r2 is None else r2) / 100, depth=h / 100, vertices=n)
    o = bpy.context.object
    for f in o.data.polygons:
        f.use_smooth = abs(f.normal.z) < .5
    return finish(o, c, t, b, {"x": (0, 90, 0), "y": (90, 0, 0), "z": (0, 0, 0)}[axis], True)


def reset():
    global MAT
    bpy.ops.wm.read_factory_settings(use_empty=True)
    MAT = bpy.data.materials.new("M_RoofShrapnel")


def export(did):
    objs = [o for o in bpy.data.objects if o.type == "MESH"]
    if not objs:
        return False
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.export_scene.fbx(filepath=OUT + did + ".fbx", use_selection=True, object_types={"MESH"}, global_scale=1.0,
                             apply_unit_scale=True, apply_scale_options="FBX_SCALE_NONE", axis_forward="X", axis_up="Z",
                             mesh_smooth_type="FACE", use_tspace=False, bake_anim=False, use_mesh_modifiers=True)
    return True


# ---------------------------------------------------------------- scene parts (mount space)
def sm(name, loc, s, rot=(0, 0, 0), scale=None):
    return {"mesh": ART + name, "loc": list(loc), "rot": list(rot), "scale": list(scale or (s, s, s)), "materials": {"0": PAINT}}


def station(s, x=0.0, y=0.0, z=0.0, twin=False, swivel=True, swivel_scale=None):
    """The wall turret's parts at scale s, base on z. Returns statics; the gun pivot is at z + PIVOT * s."""
    pz = z + PIVOT * s
    out = [sm("SM_Shrapnel_Base", (x, y, z), s)]
    if swivel:
        out.append(sm("SM_Shrapnel_Swivel", (x, y, pz), s, scale=swivel_scale))
    offsets = [-(28 * s + 4), 28 * s + 4] if twin else [0.0]
    for dy in offsets:
        out.append(sm("SM_Shrapnel_Slide", (x, y + dy, pz), s))
        out.append(sm("SM_Shrapnel_Yoke", (x, y + dy, pz), s))
    return out


def case_rack(x, y, z, n, s, along="x"):
    out = []
    for i in range(n):
        d = (i - (n - 1) / 2) * 26 * s
        px, py = (x + d, y) if along == "x" else (x, y + d)
        out.append(sm("SM_Shrapnel_Case", (px, py, z + 29 * s), s))
    return out


def crew(x, y, z, anim=IDLE, yaw=-90):
    return {"mesh": SOLDIER, "loc": [x, y, z], "rot": [0, yaw, 0], "anim": anim}


CAMS = [
    {"name": "kt", "cam": [620, -560, 600], "target": [-70, 0, 340]},
    {"name": "close", "cam": [-430, -380, 520], "target": [-70, 0, 360]},
    {"name": "jp", "cam": [600, 1100 - 560, 520], "target": [-140, 1100, 260]},
    {"name": "cmp", "cam": [1900, 50, 650], "target": [-80, 50, 230]},
]

def write(did, title, doc, notes, station_parts, skeletal, hosts=(KT, JP, JPZ), small_ref=True):
    has_fbx = export(did)
    spec = {"id": did, "title": title, "doc": doc, "notes": notes, "hosts": [], "cameras": CAMS}
    for h in hosts:
        if h is JPZ:
            parts = {"statics": station(0.38), "skeletal": [crew(-60, 0, HATCH)], "fbx": False} if small_ref else None
        else:
            parts = {"statics": station_parts, "skeletal": skeletal, "fbx": has_fbx}
        spec["hosts"].append(dict(h, station=parts))
    json.dump(spec, open(OUT + did + ".json", "w"), indent=1)
    print("RH_CONCEPT", did, title, "fbx" if has_fbx else "no fbx")


# ---------------------------------------------------------------- designs
def design_a():
    """A: the same cannon at 0.6 (1.6x today's), a ready rack of shrapnel canisters on the roof beside it."""
    reset()
    s = .6
    parts = station(s) + case_rack(-25, -90, 0, 4, .7)
    box((-25, -90, 3), (4 * 26 * .7 + 14, 30, 6), 1, .6)          # rack floor
    for dx in (-1, 1):
        box((-25 + dx * (2 * 26 * .7 + 5), -90, 22), (4, 30, 40), 12, .4)
    box((-25, -103, 30), (4 * 26 * .7 + 14, 3, 14), 12, .3)        # retaining strap
    write("RH_A", "Schwere Dachkanone", "Today's cannon scaled to 0.6 (1.6x): wider shield, longer barrel; a rack of four ready canisters on the roof.",
          ["Same cannon, 1.6x larger (shield about 1.3 m wide)", "Ready rack: 4 shrapnel canisters beside it",
           "Gunner stands in the roof hatch as today", "Cheapest: no new model, only a bigger scale"],
          parts, [crew(-(86 * s + 30), 0, HATCH)])


def design_b():
    """B: twin cannon. Two slides on one widened swivel."""
    reset()
    s = .55
    parts = station(s, twin=True, swivel_scale=(s, s * 1.3, s))
    # shared front cradle plate tying the two barrels
    box((62 * s, 0, PIVOT * s - 22 * s), (10, 2 * (28 * s + 4) + 40, 10), 10, .6)
    parts += case_rack(-55, 0, 0, 2, .6, along="y")
    write("RH_B", "Zwillingskanone", "Two barrels on one widened swivel (0.55 scale): a double fan per volley, alternating fire.",
          ["Twin barrels on one widened swivel (0.55)", "Double fan per volley, or alternating shots",
           "Two ready canisters behind the breech", "Gunner in the hatch"],
          parts, [crew(-(86 * s + 40), 0, HATCH)])


def design_c():
    """C: armoured cupola. Base and gun inside a closed riveted cupola with vision blocks, barrel through a mantlet."""
    reset()
    s = .55
    pz = PIVOT * s
    r = 68.0
    cyl((0, 0, 30 + 40), r, 80, 10, n=40, b=.8)                     # cupola wall z 30..110
    cyl((0, 0, 110 + 7), r - 4, 14, 10, n=40, r2=r - 22, b=.8)        # sloped roof
    cyl((0, 0, 126), 24, 6, 1, n=24)                                  # hatch lid
    cyl((-8, 22, 131), 4, 8, 2, "y", n=8)                             # hatch hinge
    cyl((0, 0, 30), r + 6, 8, 1, n=40)                                # foot ring
    for j in range(20):
        a = j * pi / 10
        cyl(((r + 5) * cos(a), (r + 5) * sin(a), 36), 2.2, 4, 2, n=6)  # ring bolts
    box((r - 6, 0, pz), (26, 58, 54), 10, 1.2)                        # mantlet
    cyl((r + 9, 0, pz), 20, 8, 1, "x", n=24)
    for a in (-50, 50, 130, -130, 180):
        x, y = (r - 3) * cos(radians(a)), (r - 3) * sin(radians(a))
        box((x, y, 96), (10, 22, 7), 3, .4, (0, 0, a))                 # vision blocks
    box((-r + 2, 0, 70), (6, 40, 50), 8, .5, face=8)                  # rear plate with the cross
    parts = [sm("SM_Shrapnel_Base", (0, 0, 0), s)] + [p for p in station(s, swivel=False) if "Base" not in p["mesh"]]
    write("RH_C", "Panzerkuppel", "A closed riveted cupola around the cannon (no open shield): the gunner sits inside, the barrel runs through a mantlet.",
          ["Closed armoured cupola (1.4 m) with vision blocks", "Barrel through a mantlet; the cupola turns",
           "Gunner protected from small arms and shrapnel", "New model: cupola, mantlet, hatch"],
          parts, [])


def design_d():
    """D: turntable platform with a loader. Steel deck ring with railing, the cannon on a short stool, gunner + loader."""
    reset()
    s = .5
    deck = 12.0
    cyl((0, 0, deck / 2), 135, deck, 1, n=48, b=.8)                   # turntable deck
    cyl((0, 0, deck + 1), 128, 2, 14, n=48, b=0)                      # tread plate
    for j in range(24):
        a = j * pi / 12
        cyl((131 * cos(a), 131 * sin(a), deck + 1.5), 2.4, 3, 2, n=6)
    stool = 42.0
    cyl((40, 0, deck + stool / 2), 40, stool, 12, n=24, r2=34)        # stool under the cannon
    for j in range(13):                                               # railing, rear half
        a = radians(70 + j * 220 / 12)
        cyl((128 * cos(a), 128 * sin(a), deck + 45), 2, 90, 2, n=8)
    pts = [radians(70 + k * 220 / 36) for k in range(37)]
    for k in range(36):
        a0, a1 = pts[k], pts[k + 1]
        x0, y0, x1, y1 = 128 * cos(a0), 128 * sin(a0), 128 * cos(a1), 128 * sin(a1)
        ln = math.hypot(x1 - x0, y1 - y0)
        box(((x0 + x1) / 2, (y0 + y1) / 2, deck + 88), (ln + 1, 3.5, 3.5), 2, .2, (0, 0, -math.degrees(math.atan2(y1 - y0, x1 - x0))))
    box((-60, -95, deck + 25), (70, 22, 50), 5, .6)                   # ammunition chest
    parts = station(s, 40, 0, deck + stool) + case_rack(-60, -95, deck + 50, 3, .6)
    write("RH_D", "Drehbuehne mit Ladeschuetze", "A turning steel deck with a rear railing; the cannon on a stool at the front, a gunner and a loader stand on the deck.",
          ["Turning steel deck (2.7 m) with a rear railing", "Cannon (0.5) on a stool, gunner + loader standing",
           "Ammunition chest and ready canisters on the deck", "Two crew: faster reload, more targets for the enemy"],
          parts, [crew(-30, 0, deck), crew(-60, -60, deck, LOADER, 0)])


def design_e():
    """E: high mount. The cannon on a braced pedestal so it fires over the main gun and turret."""
    reset()
    s = .5
    ped = 95.0
    cyl((0, 0, ped / 2), 24, ped, 12, n=24, r2=18)                    # column
    cyl((0, 0, 4), 46, 8, 1, n=32)                                    # foot flange
    for j in range(8):
        a = j * pi / 4
        cyl((40 * cos(a), 40 * sin(a), 9), 3, 4, 2, n=6)
    for a in (45, 135, 225, 315):                                     # braces
        x, y = 30 * cos(radians(a)), 30 * sin(radians(a))
        box((x, y, 30), (6, 40, 5), 10, .3, (0, -48, -a + 90) if False else (48, 0, a - 90))
    cyl((0, 0, ped - 3), 32, 6, 1, n=32)                              # top flange
    box((-62, 0, 40), (24, 46, 4), 1, .4)                             # gunner's step
    box((-50, 0, 20), (4, 40, 40), 12, .3)
    parts = station(s, 0, 0, ped)
    write("RH_E", "Hochlafette", "The cannon (0.5) on a braced 95 cm pedestal: the gun pivot is 1.65 m over the roof and clears the main gun and turret all round.",
          ["Cannon (0.5) on a braced 95 cm pedestal", "Fires over the turret / casemate all round",
           "Gunner stands on the roof (or a step) behind it", "Tallest silhouette; small new model (column, braces)"],
          parts, [crew(-(86 * s + 40), 0, 0)])


def design_f():
    """F: shield wall. The cannon (0.55) inside a wrap-around open-top armour screen: angled front plates, side wings."""
    reset()
    s = .55
    h, z0 = 100.0, 0.0
    segs = [(-60, 115), (-25, 115), (25, 115), (60, 115), (100, 100), (-100, 100)]
    for a, r in segs:
        x, y = r * cos(radians(a)) * .9, r * sin(radians(a))
        face = 8 if a in (-25, 25) else None
        box((x, y, z0 + h / 2), (8, 62, h), 0 if not face else 0, 1.0, (0, -10, a), face=face)
    cyl((0, 0, 3), 118, 6, 1, n=40)                                   # foot ring
    for a in (-60, -25, 25, 60, 100, -100):
        x, y = 112 * cos(radians(a)) * .9, 112 * sin(radians(a))
        cyl((x, y, h - 6), 2.5, 8, 2, "x", n=6)
    parts = station(s)
    write("RH_F", "Schildwall", "An open-top wrap-around armour screen of six angled plates around the cannon (0.55); the rear stays open for the hatch.",
          ["Six angled armour plates round the cannon (0.55)", "Open top and rear: the gunner climbs out of the hatch",
           "Cross on the two front plates", "Heaviest look; a mini open turret on the roof"],
          parts, [crew(-(86 * s + 30), 0, HATCH)])


for fn in (design_a, design_b, design_c, design_d, design_e, design_f):
    fn()
