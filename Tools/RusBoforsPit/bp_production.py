"""Game meshes of the crewed Soviet Bofors pit, design A "Zvezda" (owner's pick 2026-12-23).

Writes Saved/RusBoforsPit/production/<name>.fbx:
  SM_RusBoforsPit             octagon wall with cast stars, shell shelves, crew steps and the drum under the turntable
  SM_RusBoforsPit_At66/_At33  the same pit damaged (cracked crest, missing rounds, rubble), swapped in by the BXP's health event
  SM_RusBoforsPit_Turntable   steel disc, rail, ready rack, clip crates; rides on the gun's PitOrigin (z 0 = the deck = gun origin)
Slots: BP_Conc, BP_ConcDark, BP_Steel, BP_Brass, BP_Paint, BP_Wood (red and white share BP_Paint: white has U < -32).
Skirt to -60 cm. Places of crate and rack = KIT, shared with D_Refined/clips/aa_pit_bofors.py (Blender Y = -Unreal Y).
Run: Blender5.0.exe -b --factory-startup -P bp_production.py [-- name,name]"""
import math, os, sys
_argv, sys.argv = sys.argv, sys.argv[:1] + ["--", "none"]     # only the helpers of the concept file, no scenes
sys.path[:0] = [os.path.dirname(os.path.abspath(__file__))]
import bp_concepts as c  # noqa: E402
sys.argv = _argv
import bmesh, bpy  # noqa: E402
from mathutils import Vector  # noqa: E402
pc = c.pc
OUT = "D:/UE5Projects/RTS_Survival/Saved/RusBoforsPit/production"
os.makedirs(OUT, exist_ok=True)
SLOTS = ["BP_Conc", "BP_ConcDark", "BP_Steel", "BP_Brass", "BP_Paint", "BP_Wood"]
PLANK = pc.REGIONS["plank"][1]
pc.REGIONS = {"conc": (0, None, 4.0), "cap": (1, None, 4.0), "steel": (2, None, 1.0), "dark": (2, None, 1.0), "tip": (2, None, 1.0), "brass": (3, None, .5),
              "red": (4, None, 2.0), "white": (4, None, 2.0), "plank": (5, PLANK, 4.5)}
BURY, DECK, TOP, RIN = -60.0, c.DECK, c.TOP, c.RIN
KIT = {"crate": (-150.0, -165.0), "crate_z": 58.0, "rack": (-125.0, 190.0), "rack_z": 68.0}
box, beam, island, rt, rbox, sweep, mesh = c.box, c.beam, c.island, c.rt, c.rbox, c.sweep, c.mesh
RNG = pc.RNG


def tube(p0, p1, r0, r1, reg, segs=6):
    """Side faces and the far cap only: thousands of rounds stand on their shelf."""
    m, ln = pc.frame(p0, p1)
    t = bmesh.new()
    bmesh.ops.create_cone(t, cap_ends=True, cap_tris=False, segments=segs, radius1=r0 / 100, radius2=r1 / 100, depth=ln, matrix=m)
    d = (pc.P(p1) - pc.P(p0)).normalized()
    bmesh.ops.delete(t, geom=[f for f in t.faces if f.normal.dot(d) < -.7], context="FACES")
    pc.commit(t, reg)


def shell(x, y, z, k=1.0):
    tube((x, y, z), (x, y, z + 31 * k), 3.6 * k, 3.3 * k, "brass")
    tube((x, y, z + 31 * k), (x, y, z + 45 * k), 2.3 * k, .5 * k, "red" if RNG.random() < .3 else "tip")


def shells(a, r, z, rows, cols, dr, dt, keep=1.0):
    with island():
        for i in range(rows):
            for j in range(cols):
                if RNG.random() < keep:
                    shell(*rt(a, r + (i - (rows - 1) / 2) * dr, (j - (cols - 1) / 2) * dt), z)


def lying_pack(x, y, z, yaw):
    """Four rounds side by side, the size of the clip the men carry (28.6 long)."""
    for j in range(4):
        oy = (j - 1.5) * 8.0
        p = lambda d: (x + rt(yaw, d, oy)[0], y + rt(yaw, d, oy)[1], z)  # noqa: E731
        tube(p(-14), p(5), 2.8, 2.7, "brass"); tube(p(5), p(14.5), 1.9, .4, "tip")
    a, b = rt(yaw, -10, -15), rt(yaw, -10, 15)
    beam((x + a[0], y + a[1], z + 3), (x + b[0], y + b[1], z + 3), 2, "dark")


def cracked(crest, amount):
    return crest - (RNG.uniform(.35, 1.0) * amount if RNG.random() < .7 else 0)


def facet(a, kind, damage):
    """One side of the octagon; damage 0 to 3 breaks its crest into uneven blocks."""
    k = 1 / math.cos(math.radians(22.5))
    n = 1 if not damage else 4
    a0, a1 = a - 22, a + 22
    toe, rc = 52.0, 350.0
    for i in range(n):
        b0, b1 = a0 + (a1 - a0) * i / n, a0 + (a1 - a0) * (i + 1) / n
        # the outline stays the flat side of the octagon when it is cut into blocks
        flat = lambda q: math.cos(math.radians(22.5)) / math.cos(math.radians(q - a))  # noqa: E731
        crest = TOP if not damage else cracked(TOP, 9 + 16 * damage)
        pr = lambda p: [(r * k, z) for r, z in p]  # noqa: E731
        out = [(rc, crest), (478, toe), (490, toe - 10), (500, BURY)]
        inner = RIN + 34 if kind == "shelf" else RIN
        sweep(pr([(inner, -10), (inner, crest - 6), (inner + 6, crest)] + out), b0, b1, steps=1, plan=flat)
    if kind == "shelf":
        sweep(pr([(RIN - 2, -10), (RIN - 2, 76), (RIN + 36, 76), (RIN + 36, -10)]), a0, a1, "cap", steps=1)
        for d in (-22.0, 20.4):
            sweep(pr([(RIN - 2, 70), (RIN - 2, TOP), (RIN + 40, TOP), (RIN + 40, 70)]), a + d, a + d + 1.6, steps=1)
        shells(a, RIN + 15, 76, 2, 16, 13, 13, (1.0, .75, .4, .12)[damage])
    s = Vector((rc - 478, 0, TOP - toe))
    w = lambda d: Vector(rt(a, d.x, d.y) + (d.z,))  # noqa: E731
    return tuple(w(Vector(((rc + 478) / 2, 0, (TOP + toe) / 2)))), tuple(w(Vector((TOP - toe, 0, 478 - rc)).normalized())), tuple(w(s)), s.length


def rubble(damage):
    with island():
        for _ in range(14 * damage):
            a, r, s = RNG.uniform(-150, 150), RNG.uniform(475, 545), RNG.uniform(9, 26)
            x, y = c.pol(a, r)
            t = bmesh.new()
            bmesh.ops.create_cube(t, size=s / 100)
            for v in t.verts:
                v.co = pc.P((x, y, s * .25)) + v.co * RNG.uniform(.6, 1.25)
            pc.commit(t, "conc")


def pit(damage=0):
    pc.prism((0, 0), 332, 332, -30, 8, 24, "cap")
    pc.prism((0, 0), 256, 250, 8, DECK - 9, 24, "conc")
    c.entrance()
    for a in (0, 90, -90):
        inf = facet(a, "full", damage)
        hurt = damage == 3 or damage == 2 and a == 90 or damage and a == -90
        if not hurt:
            c.frame_on(a, inf, 150)
        if damage < 3 or a == 0:
            c.star(inf[0], inf[1], inf[2], 56)
    for a in (45, -45, 135, -135):
        inf = facet(a, "shelf", damage)
        ctr, n, u = Vector(inf[0]), Vector(inf[1]), Vector(inf[2]).normalized()
        e = u.cross(n)
        with island():
            for q in (-95, 95):     # lifting lugs
                beam(tuple(ctr + e * q - u * 20 + n * 8), tuple(ctr + e * q + u * 20 + n * 8), 7, "dark")
                for v in (-20, 20):
                    beam(tuple(ctr + e * q + u * v - n * 4), tuple(ctr + e * q + u * v + n * 9), 7, "dark")
    rubble(damage)
    # the open rear: steps and cheeks reach down like the walls
    for s in (-1, 1):
        c.poly([(-496, s * 94), (-296, s * 94), (-296, s * 121), (-496, s * 200)], BURY, -29, "conc")
    box((-466, -92, BURY), (-290, 92, -29), "cap")


def wreck():
    """What is left when the pit dies: broken walls, shelves blown empty, the turntable tilted off its drum. The gun wreck is a
    second component in BP_RusBoforsPit_Destroyed."""
    pit(3)
    verts = []
    top = [(*c.pol(30 * i, 262), DECK - 4 + 26 * math.sin(math.radians(30 * i + 20))) for i in range(12)]
    low = [(x, y, z - 9) for x, y, z in top]
    verts = top + low
    mesh(verts, [tuple(range(12)), tuple(range(12, 24))] + [(i, (i + 1) % 12, 12 + (i + 1) % 12, 12 + i) for i in range(12)], "steel")


def turntable():
    """Gun space: z 0 = the deck the crew stands on, +X = where the gun points."""
    pc.prism((0, 0), 268, 268, -9, 0, 32, "steel")
    with island():
        for i in range(12):
            p, q = c.pol(30 * i + 15, 95), c.pol(30 * i + 15, 256)
            beam((*p, .4), (*q, .4), 3, "dark", 2)
        for i in range(32):
            p, q = c.pol(360 * i / 32, 263), c.pol(360 * (i + 1) / 32, 263)
            beam((*p, 2), (*q, 2), 6, "dark", 5)
    cx, cy = KIT["crate"]
    yaw = math.degrees(math.atan2(cy, cx))
    q = lambda lx, ly: (cx + rt(yaw, lx, ly)[0], cy + rt(yaw, lx, ly)[1])  # noqa: E731
    def pb(x0, x1, y0, y1, z0, z1, reg):
        c.poly([q(x0, y0), q(x1, y0), q(x1, y1), q(x0, y1)], z0, z1, reg)
    # open clip crate on a stand: 60 along the ring; the runner takes the pack in its middle, 3 more lie beside and below it
    L, W, z0, h = 24.0, 56.0, 34.0, 26.0
    for lx in (-L + 4, L - 4):
        for ly in (-W + 6, W - 6):
            pb(lx - 3, lx + 3, ly - 3, ly + 3, 0, z0, "dark")
    pb(-L, L, -W, W, z0, z0 + 3, "plank")
    for x0, x1, y0, y1 in ((-L, -L + 3, -W, W), (L - 3, L, -W, W), (-L, L, -W, -W + 3), (-L, L, W - 3, W)):
        pb(x0, x1, y0, y1, z0, z0 + h - 8, "plank")
    with island():
        for ly in (-36, 0, 36):
            for lift in ((40.0, 46.0, 52.0) if ly else (40.0, 46.0, 51.5)):
                px, py = q(0, ly)
                lying_pack(px, py, lift, yaw)
    # the loader's ready rack, where the runner lays the pack down
    rx, ry = KIT["rack"]
    ryaw = math.degrees(math.atan2(ry, rx))
    r = lambda lx, ly: (rx + rt(ryaw, lx, ly)[0], ry + rt(ryaw, lx, ly)[1])  # noqa: E731
    def rb(x0, x1, y0, y1, z0_, z1_, reg):
        c.poly([r(x0, y0), r(x1, y0), r(x1, y1), r(x0, y1)], z0_, z1_, reg)
    for lx in (-14, 14):
        for ly in (-46, 46):
            rb(lx - 2.5, lx + 2.5, ly - 2.5, ly + 2.5, 0, 60 if lx < 0 else 74, "dark")
    for zz in (34, 60):
        rb(-18, 18, -50, 50, zz, zz + 3, "steel")
    rb(16, 19, -50, 50, 68, 73, "dark")
    with island():
        for ly in (-34, 34):
            for lift in (66.0, 72.0):
                lying_pack(*r(0, ly), lift, ryaw)
        for ly in (-34, 0, 34):
            lying_pack(*r(0, ly), 40.0, ryaw)
    # standing rounds along the rear edge, out of the way of the runner's feet
    for a, cols in ((-62, 7), (62, 7)):
        w = cols * 9.5 / 2 + 4
        with island():
            rbox(a, 226, 252, -w, w, 0, 3, "dark")
            for x0, x1, y0, y1 in ((226, 229, -w, w), (249, 252, -w, w), (226, 252, -w, -w + 3), (226, 252, w - 3, w)):
                rbox(a, x0, x1, y0, y1, 0, 22, "dark")
        shells(a, 239, 3, 2, cols, 9.5, 9.5)


UCX = []


def hull(points):
    UCX.append([pc.P(p) for p in points])


def pit_hulls():
    k = 1 / math.cos(math.radians(22.5))
    prism = lambda pts, z0, z1: hull([(x, y, z) for x, y in pts for z in (z0, z1)])  # noqa: E731
    prism([c.pol(30 * i, 266) for i in range(12)], BURY, DECK - 2)
    for a in (0, 45, -45, 90, -90, 135, -135):
        inner = RIN + (34 if abs(a) in (45, 135) else 0)
        hull([(*c.pol(a + d, r * k), z) for d in (-22, 22) for r, z in ((inner, BURY), (inner, TOP), (350, TOP), (478, 52), (500, BURY))])
        if inner > RIN:
            hull([(*c.pol(a + d, r * k), z) for d in (-22, 22) for r in (RIN, inner) for z in (BURY, 100)])
    for s in (-1, 1):
        prism([(-496, s * 94), (-296, s * 94), (-296, s * 121), (-496, s * 200)], BURY, 96)
    for i in range(4):
        prism([(-470 + 45 * i, -92), (-285, -92), (-285, 92), (-470 + 45 * i, 92)], BURY, 15 + 15 * i)


def build(name, fn, hulls=None):
    pc.reset(); pc.BM = bmesh.new(); pc.GROUPS.clear(); pc._ISL[0] = 0; RNG.seed(11); UCX.clear()
    fn()
    pc.assign_uvs()
    uv = pc.BM.loops.layers.uv.active
    for (isl, key, reg), items in pc.GROUPS.items():
        if reg == "white":
            for f, _ in items:
                for lp in f.loops:
                    lp[uv].uv.x -= 64.0
    bmesh.ops.triangulate(pc.BM, faces=pc.BM.faces[:], quad_method="BEAUTY", ngon_method="EAR_CLIP")
    me = bpy.data.meshes.new(name); pc.BM.to_mesh(me); pc.BM.free()
    for s in SLOTS:
        me.materials.append(bpy.data.materials.get(s) or bpy.data.materials.new(s))
    me.polygons.foreach_set("use_smooth", [False] * len(me.polygons))
    ob = bpy.data.objects.new(name, me); bpy.context.scene.collection.objects.link(ob)
    objects = [ob]
    if hulls:
        hulls()
    for i, pts in enumerate(UCX):
        hm = bpy.data.meshes.new("UCX_%s_%02d" % (name, i)); bm = bmesh.new()
        for p in pts:
            bm.verts.new(p)
        bmesh.ops.convex_hull(bm, input=bm.verts[:]); bm.to_mesh(hm); bm.free()
        ho = bpy.data.objects.new(hm.name, hm); bpy.context.scene.collection.objects.link(ho); objects.append(ho)
    bpy.ops.object.select_all(action="DESELECT")
    for o in objects:
        o.select_set(True)
    bpy.context.view_layer.objects.active = ob
    co = [v.co for v in me.vertices]
    per = [sum(1 for p in me.polygons if p.material_index == i) for i in range(len(SLOTS))]
    print("BP_PROD %s tris=%d per slot=%s hulls=%d size cm x %.0f..%.0f y %.0f..%.0f z %.0f..%.0f" % (
        name, len(me.polygons), per, len(UCX), *[f(v[i] for v in co) * 100 for i in range(3) for f in (min, max)]))
    bpy.ops.export_scene.fbx(filepath=os.path.join(OUT, name + ".fbx"), use_selection=True, object_types={"MESH"}, global_scale=1.0, apply_unit_scale=True,
                             apply_scale_options="FBX_SCALE_NONE", axis_forward="X", axis_up="Z", mesh_smooth_type="FACE", use_tspace=False, bake_anim=False)


MESHES = {"SM_RusBoforsPit": (lambda: pit(0), pit_hulls), "SM_RusBoforsPit_At66": (lambda: pit(1), pit_hulls),
          "SM_RusBoforsPit_At33": (lambda: pit(2), pit_hulls), "SM_RusBoforsPit_Wreck": (wreck, pit_hulls), "SM_RusBoforsPit_Turntable": (turntable, None)}
if __name__ == "__main__":
    want = sys.argv[sys.argv.index("--") + 1].split(",") if "--" in sys.argv else list(MESHES)
    for name in want:
        build(name, *MESHES[name])
