"""Crew stunned, option B (v3): the game's own Panzer IV turret (SK_PanzerIV_Turret + Panzer_IV_G PBR maps, read-only
export) knocked silly - the gun (split off the mesh at the mantlet) droops and swings off line, grey smoke curls up out
of the cupola, a tilted ring of small spinning gold stars and blue-white electric stun arcs + sparks crackle around the
cupola. 3/4 view from above, turret yawed the other way than A.
Run: blender.exe -b --factory-startup --python behaviours/CrewStunned_B.py -- <out_dir> [samples] [res]"""
import math, os, random, sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pbr_icon_lib as L
import _beh_helpers_b as H
import _pz4_turret as P
from mathutils import Vector


def mat_wisp(name, color=(0.55, 0.53, 0.5), density=0.85):
    """Soft grey smoke: alpha fades toward the top (Generated Z) and toward silhouette edges."""
    m, nt, b = L.new_mat(name)
    nodes, links = nt.nodes, nt.links
    nodes.remove(b)
    out = nodes["Material Output"]
    tc = nodes.new("ShaderNodeTexCoord")
    sep = nodes.new("ShaderNodeSeparateXYZ")
    links.new(tc.outputs["Generated"], sep.inputs["Vector"])
    inv = nodes.new("ShaderNodeMath"); inv.operation = 'SUBTRACT'; inv.inputs[0].default_value = 1.0
    links.new(sep.outputs["Z"], inv.inputs[1])
    nz = L.noise(nt, 6.0, 4.0)
    links.new(tc.outputs["Object"], nz.inputs["Vector"])
    puff = nodes.new("ShaderNodeMapRange")
    puff.inputs["From Min"].default_value = 0.35; puff.inputs["From Max"].default_value = 0.65
    puff.inputs["To Min"].default_value = 0.35; puff.inputs["To Max"].default_value = 1.1
    links.new(nz.outputs["Fac"], puff.inputs["Value"])
    lw = nodes.new("ShaderNodeLayerWeight"); lw.inputs["Blend"].default_value = 0.5
    e = nodes.new("ShaderNodeMath"); e.operation = 'SUBTRACT'; e.inputs[0].default_value = 1.0
    links.new(lw.outputs["Facing"], e.inputs[1])
    a1 = nodes.new("ShaderNodeMath"); a1.operation = 'MULTIPLY'
    links.new(inv.outputs["Value"], a1.inputs[0]); links.new(puff.outputs["Result"], a1.inputs[1])
    a2 = nodes.new("ShaderNodeMath"); a2.operation = 'MULTIPLY'
    links.new(a1.outputs["Value"], a2.inputs[0]); links.new(e.outputs["Value"], a2.inputs[1])
    a3 = nodes.new("ShaderNodeMath"); a3.operation = 'MULTIPLY'; a3.use_clamp = True; a3.inputs[1].default_value = density
    links.new(a2.outputs["Value"], a3.inputs[0])
    dif = nodes.new("ShaderNodeBsdfDiffuse"); dif.inputs["Color"].default_value = (*color, 1)
    tr = nodes.new("ShaderNodeBsdfTransparent")
    mix = nodes.new("ShaderNodeMixShader")
    links.new(a3.outputs["Value"], mix.inputs["Fac"])
    links.new(tr.outputs["BSDF"], mix.inputs[1]); links.new(dif.outputs["BSDF"], mix.inputs[2])
    links.new(mix.outputs["Shader"], out.inputs["Surface"])
    m.blend_method = 'BLEND'
    return m


def jag(a, b, n, amp, rnd):
    a, b = Vector(a), Vector(b)
    d = b - a
    side = d.cross(Vector((0, 0, 1)))
    side = side.normalized() if side.length > 1e-6 else Vector((1, 0, 0))
    up = d.cross(side).normalized()
    pts = []
    for i in range(n + 1):
        t = i / n
        p = a + d * t
        if 0 < i < n:
            w = math.sin(math.pi * t)
            p += side * rnd.uniform(-amp, amp) * w + up * rnd.uniform(-amp, amp) * w
        pts.append(tuple(p))
    return pts


def build():
    rnd = random.Random(3)
    H.key_light((-5.0, -4.0, 6.0), 450, 3.0, target=(0, 0, 0.4))
    H.exposure(0.3)
    mat = P.mat_pz4(metal=0.05, dust=0.25, tint=(1.3, 1.22, 1.08))
    gold = H.mat_gold()
    bolt = L.mat_emit("Bolt", (0.25, 0.55, 1.0), 2.0)
    boltc = L.mat_emit("BoltCore", (0.75, 0.9, 1.0), 1.4)
    Sc = 0.0075
    body, gun = P.turret(mat, Sc, split_gun_x=112.0, barrel_k=0.45)
    gun.rotation_euler = (0, math.radians(16), math.radians(22))
    body.location = (0.1, 0.2, 0.02)
    body.rotation_euler = (math.radians(3), math.radians(-2), math.radians(172))
    cup = body.matrix_basis @ Vector((-60 * Sc, 0.0, 96 * Sc))
    # smoke curling up out of the cupola, leaning back
    prof = []
    n = 20
    for i in range(n + 1):
        t = i / n
        r = 0.12 + 0.22 * t ** 0.8 + 0.03 * math.sin(t * 11)
        prof.append((r, 1.1 * t))
    prof = [(0.0, 1.12)] + list(reversed(prof)) + [(0.0, 0.0)]
    w = L.lathe("Wisp", prof, mat_wisp("Wisp"), segs=40, smooth=80)
    w.location = (cup.x, cup.y, cup.z - 0.02)
    w.rotation_euler = (math.radians(-12), math.radians(-14), 0)
    w.visible_shadow = False
    # tilted ring of small spinning stars around the cupola
    ring = H.empty("StarRing", (cup.x, cup.y, cup.z + 0.32), (math.radians(14), math.radians(8), 0))
    R = 0.7
    for i in range(6):
        a = 2 * math.pi * i / 6 + 0.3
        s = H.gold_star(f"Star{i}", 0.19, gold, loc=(R * math.cos(a), R * 0.8 * math.sin(a), 0),
                        rot=(math.radians(60), a, a * 2))
        s.parent = ring
    # blue-white stun arcs + sparks around the cupola
    c = Vector((cup.x, cup.y, cup.z + 0.1))
    for k, (a0, a1, z0, z1) in enumerate([(200, 290, 0.05, 0.4), (310, 30, 0.35, 0.0), (60, 150, 0.0, 0.3)]):
        p0 = c + Vector((0.62 * math.cos(math.radians(a0)), 0.5 * math.sin(math.radians(a0)), z0))
        p1 = c + Vector((0.62 * math.cos(math.radians(a1)), 0.5 * math.sin(math.radians(a1)), z1))
        pts = jag(p0, p1, 8, 0.1, rnd)
        for nm, rad, mm in ((f"Bolt{k}", 0.032, bolt), (f"BoltC{k}", 0.009, boltc)):
            o = H.tube(nm, pts, rad, mm)
            o.visible_shadow = False
        for e, p in enumerate((p0, p1)):
            sp = H.sphere(f"Spk{k}{e}", 0.04, tuple(p), boltc, segs=16)
            sp.visible_shadow = False
    for i in range(6):
        a = rnd.uniform(0, 2 * math.pi)
        p = c + Vector((0.6 * math.cos(a), 0.5 * math.sin(a), rnd.uniform(-0.05, 0.45)))
        sp = H.sphere(f"Spark{i}", rnd.uniform(0.015, 0.025), tuple(p), boltc, segs=12)
        sp.visible_shadow = False
    return L.make_camera("Cam", False, 50, (0.5, -3.6, 7.6), (-0.1, 0.1, 0.35))


L.run("CrewStunned_B", build)
