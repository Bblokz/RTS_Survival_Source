"""BeingCommanded B (blue hex): bright gold faceted star inside a brass laurel wreath (two branches of faceted
leaves with a midrib, joined at the bottom by a gold stud). No national or political symbols.
Run: blender.exe -b --factory-startup --python behaviours/BeingCommanded_B.py -- <out_dir> [samples] [res]"""
import math, os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
sys.path.insert(0, HERE)
import bpy
from mathutils import Vector
import pbr_icon_lib as L
import _beh_helpers_a as H


def leaf(name, length, width, height, mat, n=10):
    """Pointed leaf along local +X from 0 to length, two faceted halves meeting at a raised midrib."""
    verts, faces = [], []
    for i in range(n + 1):
        t = i / n
        w = width * (math.sin(math.pi * t) ** 0.9) * (1.0 - 0.35 * t)
        h = height * (math.sin(math.pi * t) ** 0.7)
        x = length * t
        verts += [(x, w, 0.0), (x, 0.0, h), (x, -w, 0.0)]
    for i in range(n):
        a, b = 3 * i, 3 * (i + 1)
        faces.append((a, b, b + 1, a + 1))
        faces.append((a + 1, b + 1, b + 2, a + 2))
    me = bpy.data.meshes.new(name)
    me.from_pydata(verts, [], faces)
    me.update()
    if sum(p.normal.z for p in me.polygons) < 0:
        me.flip_normals()
    o = bpy.data.objects.new(name, me)
    me.materials.append(mat)
    L.link(o)
    return o


def branch(prefix, side, R, mat):
    """Leaf pairs along an arc from the bottom up one side. side = +1 right, -1 left."""
    a0, a1 = math.radians(-78), math.radians(62)
    n = 8
    stem = []
    for k in range(25):
        a = a0 + (a1 - a0) * k / 24
        stem.append((side * R * math.cos(a), R * math.sin(a), 0.05))
    H.tube_curve(prefix + "_Stem", stem, 0.024, mat)

    def tangent_angle(a):
        t = Vector((-math.sin(a) * side, math.cos(a), 0)).normalized()
        return math.atan2(t.y, t.x)

    for i in range(n):
        t = (i + 0.4) / n
        a = a0 + (a1 - a0) * t
        p = Vector((side * R * math.cos(a), R * math.sin(a), 0.045))
        sc = 1.0 - 0.3 * t
        for j, off in enumerate((0.55, -0.55)):
            o = leaf(f"{prefix}_Leaf{i}_{j}", 0.38 * sc, 0.105 * sc, 0.055 * sc, mat)
            o.location = p
            o.rotation_euler = (0, 0, tangent_angle(a) + off)
    p = Vector((side * R * math.cos(a1), R * math.sin(a1), 0.045))
    o = leaf(prefix + "_LeafTop", 0.3, 0.09, 0.05, mat)
    o.location = p
    o.rotation_euler = (0, 0, tangent_angle(a1))


def build():
    M = L.MATS
    gold = L.mat_metal("Gold", (1.0, 0.76, 0.33), 0.08, 0.2, 0.01)
    leafm = L.mat_metal("LeafBrass", (0.78, 0.55, 0.26), 0.22, 0.36, 0.02)
    R = 0.86
    branch("L", -1, R, leafm)
    branch("R", 1, R, leafm)
    H.dome("Tie", 0, -R * 0.97, 0.04, 0.11, gold, flat=0.8)
    st = H.star(0.68, 0.27, cy=0.02)
    H.faceted("StarBack", H.offset(st, -0.04), 0.0, 0.08, 0.0, M["gunmetal"], bevel=0.01)
    H.faceted("Star", st, 0.06, 0.06, 0.24, gold)
    H.install_edge_fade()
    return H.ortho_cam(3.0)


L.run("BeingCommanded_B", build, rim=(0.45, 0.7, 1.0))
