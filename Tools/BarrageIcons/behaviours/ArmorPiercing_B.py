"""ArmorPiercing B (blue hex): one black-capped AP shot punching out through a thick bolted steel armour plate:
round half through, torn steel petals curling up around the exit hole, a thin glowing hot rim at the breach.
Seen from a little in front (ortho, tilted) so the plate thickness shows.
Run: blender.exe -b --factory-startup --python behaviours/ArmorPiercing_B.py -- <out_dir> [samples] [res]"""
import math, os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
sys.path.insert(0, HERE)
import bpy
from mathutils import Vector
import pbr_icon_lib as L
import _beh_helpers_a as H

TOP = 0.95
THICK = 0.36


def petal(name, cx, cy, a, rh, width, length, mat, rise=1.0):
    """Torn steel petal rooted on the hole rim at angle a, curling up and outward."""
    n = 6
    verts, faces = [], []
    ox, oy = math.cos(a), math.sin(a)
    tx, ty = -oy, ox
    for k in range(n + 1):
        f = k / n
        th = math.radians(78 - 50 * f)
        dist = sum(length / n * math.cos(math.radians(78 - 50 * (j + 0.5) / n)) for j in range(k))
        hz = sum(length / n * math.sin(math.radians(78 - 50 * (j + 0.5) / n)) for j in range(k)) * rise
        w = width * (1 - f) ** 0.75 + 0.012
        r = rh + dist
        jag = 0.03 * math.sin(k * 2.3 + a * 5)
        verts.append((cx + ox * r + tx * w, cy + oy * r + ty * w, TOP - 0.02 + hz + jag))
        verts.append((cx + ox * r - tx * w, cy + oy * r - ty * w, TOP - 0.02 + hz - jag))
    for k in range(n):
        i = 2 * k
        faces.append((i, i + 1, i + 3, i + 2))
    me = bpy.data.meshes.new(name)
    me.from_pydata(verts, [], faces)
    me.update()
    o = bpy.data.objects.new(name, me)
    me.materials.append(mat)
    L.link(o)
    s = o.modifiers.new("Solid", 'SOLIDIFY')
    s.thickness = 0.045
    s.offset = 0.0
    b = o.modifiers.new("Bevel", 'BEVEL')
    b.width = 0.012
    b.segments = 2
    for p in me.polygons:
        p.use_smooth = True
    return o


def build():
    M = L.MATS
    armour = L.mat_paint("Armour", (0.13, 0.14, 0.13), 0.42, 0.58)
    torn = L.mat_metal("Torn", (0.8, 0.8, 0.82), 0.18, 0.32, 0.04)
    hot = H.mat_glow("Hot", (1.0, 0.3, 0.02), 2.0)
    hx, hy, rh = -0.16, -0.1, 0.44
    plate = H.xform(H.offset(H.rounded_rect(1.1, 0.8, 0.06), 0.0), rot=math.radians(-6))
    hole = H.circle(rh, 48, hx, hy)
    H.slab("Plate", [plate, hole], TOP - THICK, THICK, 0.05, armour, res=3)
    for i, (x, y) in enumerate(((-0.9, 0.66), (0.94, 0.56), (-0.92, -0.58), (0.9, -0.68))):
        nut = H.faceted(f"Nut{i}", H.circle(0.08, 6), TOP, 0.06, 0.03, M["steel"], bevel=0.01)
        nut.location = (x, y, 0)
        nut.rotation_euler.z = 0.3 * i
    for i in range(7):
        a = 2 * math.pi * i / 7 + 0.25
        petal(f"Petal{i}", hx, hy, a, rh - 0.02, 0.24, 0.46 + 0.08 * math.sin(i * 1.7), torn, rise=0.9)
    L.torus("HotRim", rh - 0.01, 0.04, (hx, hy, TOP + 0.005), hot)
    # the shot: nose up and to the upper right, toward the camera
    d = Vector((0.55, 0.45, 0.72)).normalized()
    sc = 2.3
    r = H.ap_round("Shot", case=False, scale=sc)
    base = Vector((hx, hy, TOP)) - d * 0.42 * sc
    L.aim(r, base, d, roll=0.4)
    H.install_edge_fade()
    return H.ortho_cam(3.2, 10.0, 3.5)


L.run("ArmorPiercing_B", build, rim=(0.45, 0.7, 1.0))
