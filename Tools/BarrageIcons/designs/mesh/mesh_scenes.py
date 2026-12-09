"""Shared scene parts for the mesh action icons (designs/mesh/<Icon>_<A|B|C>.py): game-mesh assemblies placed as in
game (layout from Saved/MeshIconsPBR/src/layout.json), physical accent arrows, a front key light for 3/4 cameras and
auto-framing. Import after pbr_icon_lib; call inside build() (L.MATS / L.COLL exist only there).
Assembly frames: Unreal pivot, metres, +X = vehicle front, Z up, standing on z 0."""
import math
import os
import sys

import bpy
from mathutils import Euler, Matrix, Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(os.path.dirname(HERE), "cmd"))
import pbr_icon_lib as L  # noqa: E402
import game_mesh as GM  # noqa: E402
import base_parts as P  # noqa: E402  (slab / curved_arrow / straight_arrow from the command icons)

D = math.radians


# ---------------------------------------------------------------- light / camera
def front_key(energy=520, loc=(-4.5, -5.5, 6.0), size=3.0, target=(0, 0, 0.4)):
    """The lib rig keys from +Y (made for top-down cameras); 3/4 cameras from -Y need a key from the front left."""
    L.add_area("FrontKey", loc, energy, size, (1.0, 0.96, 0.9), target)


def exposure(ev):
    bpy.context.scene.view_settings.exposure = ev


def frame(objs, az=-35.0, el=32.0, lens=50.0, margin=1.08, target_shift=(0, 0, 0)):
    """Camera looking at the objs' bounding-box centre from azimuth az (deg; 0 = from -Y/front-of-screen, negative =
    from the left) and elevation el, far enough that the bounding sphere fits the frame."""
    bpy.context.view_layer.update()
    lo, hi = GM.bounds(objs)
    c = (lo + hi) / 2 + Vector(target_shift)
    r = (hi - lo).length / 2
    fov = 2 * math.atan(18.0 / lens)
    dist = r / math.sin(fov / 2) * margin
    d = Vector((math.sin(D(az)) * math.cos(D(el)), -math.cos(D(az)) * math.cos(D(el)), math.sin(D(el))))
    return L.make_camera("Cam", False, lens, tuple(c + d * dist), tuple(c))


# ---------------------------------------------------------------- materials
def glow(name, color, strength=3.0, base=None):
    """Emissive accent; base (default near black) keeps the light from washing the colour to white."""
    m = L.mat_emit(name, color, strength)
    m.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (*(base or (0.02, 0.02, 0.02)), 1)
    return m


def accent(hexname):
    """Arrow material per hex: green hex -> pale mint glow, blue/red hex -> the barrage emissive orange."""
    if hexname == "green":
        return glow("AccentMint", (0.16, 1.0, 0.3), 1.0)
    return glow("AccentOrange", (1.0, 0.3, 0.035), 1.0)


# ---------------------------------------------------------------- arrows (bevelled slabs, made in XY, then posed)
def pose(o, loc=(0, 0, 0), rot=(0, 0, 0)):
    o.rotation_euler = tuple(D(a) for a in rot)
    o.location = loc
    return o


def arrow_straight(name, length, width, head_len, head_w, mat, depth=0.12, bevel=0.03, loc=(0, 0, 0), rot=(0, 0, 0)):
    """Straight arrow pointing +X in its local XY plane (tail at -length/2), depth along local Z, centred."""
    pts = P.straight_arrow(-length / 2, 0, length / 2, 0, width, head_len, head_w)
    o = P.slab(name, [pts], depth, bevel, mat, z0=-depth / 2)
    o.visible_shadow = False
    return pose(o, loc, rot)


def arrow_curved(name, R, width, a0, a1, head_len, head_w, mat, depth=0.12, bevel=0.03, loc=(0, 0, 0), rot=(0, 0, 0)):
    """Arc arrow around the local origin from angle a0 to a1 (deg)."""
    pts = P.curved_arrow(0, 0, R, width, D(a0), D(a1), head_len, head_w)
    o = P.slab(name, [pts], depth, bevel, mat, z0=-depth / 2)
    o.visible_shadow = False
    return pose(o, loc, rot)


def cycle_arrows(name, R, width, mat, gap=26.0, start=90.0, head_len=None, head_w=None, depth=0.12, loc=(0, 0, 0),
                 rot=(0, 0, 0)):
    """Two arc arrows chasing each other round a circle (recycle / reload symbol)."""
    hl = head_len or width * 1.7
    hw = head_w or width * 2.3
    root = L.link(bpy.data.objects.new(name, None))
    for k in range(2):
        a0 = start + k * 180 + gap / 2
        a1 = start + k * 180 + 180 - gap / 2 - math.degrees(hl / R)
        a = arrow_curved("%s_%d" % (name, k), R, width, a0, a1, hl, hw, mat, depth)
        a.parent = root
    return pose(root, loc, rot)


# ---------------------------------------------------------------- assemblies (Unreal pivots, as in the Blueprints)
def pz4_tank(wall=True, turret_yaw=0.0, sink=0.0, wall_mesh="SM_Ger_MediumTank_Wall1"):
    """Ger_Vehicle_PanzerIV_G: hull at (1, 2, -4), turret on hull socket Turret (0, 0, 190), tracks at 0;
    BP_DiginWall_GerMedium wall at (0, 0, -15). sink (cm) lowers the tank into the dig-in (wall stays)."""
    hull = GM.load("SM_PanzerIV_Hull"); hull.location = GM.ue((1, 2, -4 - sink))
    tur = GM.load("SK_PanzerIV_Turret"); tur.location = GM.ue((1, 2, 186 - sink))
    tur.rotation_euler = (0, 0, D(-turret_yaw))
    trk = GM.load("SK_PanzerIV_Tracks"); trk.location = GM.ue((0, 0, -sink))
    objs = [hull, tur, trk]
    if wall:
        w = GM.load(wall_mesh); w.location = GM.ue((0, 0, -15))
        objs.append(w)
    return objs


def harvester(cargo="crystals"):
    """Ger_Harvester_PanzerIV: hull (1, 2, -4), HarvestArm (SK_PZ4Harvester_Equipment, ref pose) at 0, cargo on hull
    socket Crystals (-84, 0, 200), Panzer IV tracks."""
    hull = GM.load("SM_PZ4Harvester_Hull"); hull.location = GM.ue((1, 2, -4))
    arm = GM.load("SK_PZ4Harvester_Equipment")
    trk = GM.load("SK_PanzerIV_Tracks")
    objs = [hull, arm, trk]
    if cargo:
        c = GM.load("SM_PZ4Harvester_CrystalsAt100" if cargo == "crystals" else "SM_PZ4Harvester_MetalAt100")
        c.location = GM.ue((1 - 84, 2, 196))
        objs.append(c)
    return objs


def tiger_wreck(turret=True):
    """Env_Dest_Tiger1: hull + engine deck at the origin; the turret seated on the hull (socket Exp1, z 168)."""
    objs = [GM.load("SM_Destroyed_Tiger1_Hull"), GM.load("SM_Destroyed_Tiger1_EngineDeck")]
    if turret:
        t = GM.load("SM_Destroyed_Tiger1_Turret"); t.location = GM.ue((0, 0, 168))
        objs.append(t)
    return objs


def placed(name, objs, size, loc=(0, 0, 0), rot=(0, 0, 0), ground=True):
    """Groups objs, scales them so their largest extent is size, recentres on the origin, then moves/rotates."""
    root = GM.group(name, objs)
    GM.fit(root, objs, size, ground=ground)
    root.location += Vector(loc)
    root.rotation_euler = tuple(D(a) for a in rot)
    return root


def piece(mesh, size, loc, rot=(0, 0, 0), mats=None, drop=()):
    """One game mesh as a loose prop: its own bounding-box centre at loc, largest extent = size, rotated (deg)."""
    o = GM.load(mesh, mats=mats, drop_slots=drop)
    bb = [Vector(c) for c in o.bound_box]
    lo = Vector((min(v.x for v in bb), min(v.y for v in bb), min(v.z for v in bb)))
    hi = Vector((max(v.x for v in bb), max(v.y for v in bb), max(v.z for v in bb)))
    o.location = -(lo + hi) / 2
    root = L.link(bpy.data.objects.new("P_" + mesh, None))
    o.parent = root
    k = size / max(hi - lo)
    root.scale = (k, k, k)
    root.location = loc
    root.rotation_euler = tuple(D(a) for a in rot)
    return root


def objs_of(root):
    return [c for c in root.children_recursive if c.type == 'MESH']
