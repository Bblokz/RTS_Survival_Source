"""Shrapnel parts for the FlakShrapnel_S* behaviour icons (2026-11-30): jagged steel shards with hot edges and short
glowing streaks, cone / ring sprays of them, and a shell cut in two with a torn, glowing rim.
Import after pbr_icon_lib; call inside a run() build."""
import math, random
import bpy, bmesh
from mathutils import Vector, Matrix
import pbr_icon_lib as L


def mat_hot_steel(name, glow=2.2, base=(0.26, 0.26, 0.28)):
    """Metal shard: rough steel whose cavities / one side glow orange (noise-masked emission)."""
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    nt = m.node_tree
    b = nt.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value = (*base, 1)
    b.inputs["Metallic"].default_value = 1.0
    b.inputs["Roughness"].default_value = 0.5
    nz = nt.nodes.new("ShaderNodeTexNoise")
    nz.inputs["Scale"].default_value = 9.0
    nz.inputs["Detail"].default_value = 4.0
    rp = nt.nodes.new("ShaderNodeValToRGB")
    rp.color_ramp.elements[0].position = 0.5
    rp.color_ramp.elements[0].color = (0, 0, 0, 1)
    rp.color_ramp.elements[1].position = 0.68
    rp.color_ramp.elements[1].color = (1.0, 0.42, 0.07, 1)
    nt.links.new(nz.outputs["Fac"], rp.inputs["Fac"])
    nt.links.new(rp.outputs["Color"], b.inputs["Emission Color"])
    b.inputs["Emission Strength"].default_value = glow
    return m


_TRAIL = []


def shard_trail_mat():
    """Dimmer, deeper orange streak than the barrage plume so the steel shards stay the focus."""
    if not _TRAIL:
        _TRAIL.append(L.mat_trail("ShardTrail", (1.0, 0.3, 0.02), 0.7))
    return _TRAIL[0]


def mat_molten(name, strength=7.0):
    return L.mat_emit(name, (1.0, 0.5, 0.1), strength)


def shard(name, loc, direction, length, width, mat, seed=0):
    """Irregular flattened steel splinter, long axis along direction."""
    random.seed(seed)
    bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=1, radius=1.0, location=(0, 0, 0))
    o = bpy.context.active_object
    L.rehome(o)
    o.name = name
    for v in o.data.vertices:
        v.co *= random.uniform(0.6, 1.25)
        v.co.z += random.uniform(-0.25, 0.25)
    o.data.transform(Matrix.Diagonal((width * 0.75, width * random.uniform(0.25, 0.45), length, 1.0)))
    o.data.materials.append(mat)
    L.aim(o, loc, direction, roll=random.uniform(0, 6.28))
    return o


def streak(name, loc, direction, length, radius, mat):
    """Glowing trail behind a shard (wide at the shard, fading back along -direction)."""
    t = L.trail(name, length, radius, mat)
    L.aim(t, loc, direction)
    return t


def _shard_with_streak(prefix, i, origin, v, dist, size, mats, trail_mat, trail_k, rnd):
    p = origin + v * dist
    ln = size * rnd.uniform(2.0, 3.4)
    mat = mats[rnd.randrange(len(mats))]
    shard(f"{prefix}{i}", p, v, ln, size, mat, seed=rnd.randrange(10 ** 6))
    if trail_k > 0:
        streak(f"{prefix}T{i}", p - v * ln * 0.6, v, max(dist * trail_k, 0.08), size * 0.45, trail_mat)


def cone_spray(prefix, origin, direction, count, cone_deg, d_min, d_max, size=0.05, seed=1, trail_k=0.55,
               mats=None, trail_mat=None):
    rnd = random.Random(seed)
    mats = mats or [mat_hot_steel(prefix + "Hot")]
    trail_mat = trail_mat or shard_trail_mat()
    d = Vector(direction).normalized()
    o = Vector(origin)
    made = 0
    while made < count:
        v = Vector((rnd.uniform(-1, 1), rnd.uniform(-1, 1), rnd.uniform(-1, 1)))
        if v.length < 0.1 or v.length > 1.0:
            continue
        v.normalize()
        if math.degrees(v.angle(d)) > cone_deg:
            continue
        _shard_with_streak(prefix, made, o, v, rnd.uniform(d_min, d_max), size * rnd.uniform(0.7, 1.3), mats,
                           trail_mat, trail_k, rnd)
        made += 1


def ring_spray(prefix, origin, axis, count, d_min, d_max, spread_deg=12.0, size=0.05, seed=1, trail_k=0.55,
               mats=None, trail_mat=None):
    """Shards flying out radially in the plane normal to axis (a fragmentation ring)."""
    rnd = random.Random(seed)
    mats = mats or [mat_hot_steel(prefix + "Hot")]
    trail_mat = trail_mat or shard_trail_mat()
    a = Vector(axis).normalized()
    u = a.orthogonal().normalized()
    w = a.cross(u)
    o = Vector(origin)
    for i in range(count):
        ang = (i + rnd.uniform(-0.35, 0.35)) / count * 2 * math.pi
        tilt = math.radians(rnd.uniform(-spread_deg, spread_deg))
        v = (u * math.cos(ang) + w * math.sin(ang)) * math.cos(tilt) + a * math.sin(tilt)
        _shard_with_streak(prefix, i, o, v.normalized(), rnd.uniform(d_min, d_max), size * rnd.uniform(0.7, 1.3),
                           mats, trail_mat, trail_k, rnd)


def cut_shell(prefix, keep, z_cut, jag=0.035, seed=0, scale=1.0, paint="fieldgrey", band="yellow", fuze="brass",
              case=False):
    """L.shell cut at local z_cut. keep='rear' keeps the base, 'nose' the ogive. The torn rim is jagged and a glowing
    cap fills the opening. Returns the parent empty (nose on +Z)."""
    sh = L.shell(prefix, paint, band, case=case, fuze=fuze, scale=scale)
    rnd = random.Random(seed)
    for ch in list(sh.children):
        zs = [v.co.z for v in ch.data.vertices]
        lo, hi = min(zs), max(zs)
        if (keep == "rear" and lo >= z_cut) or (keep == "nose" and hi <= z_cut):
            bpy.data.objects.remove(ch, do_unlink=True)
            continue
        if lo < z_cut < hi:
            bm = bmesh.new()
            bm.from_mesh(ch.data)
            res = bmesh.ops.bisect_plane(bm, geom=bm.verts[:] + bm.edges[:] + bm.faces[:], plane_co=(0, 0, z_cut),
                                         plane_no=(0, 0, 1), clear_outer=(keep == "rear"), clear_inner=(keep == "nose"))
            for v in [g for g in res["geom_cut"] if isinstance(g, bmesh.types.BMVert)]:
                v.co.z += rnd.uniform(-jag, jag) * (1 if keep == "rear" else -1) - (jag if keep == "rear" else -jag)
            bm.to_mesh(ch.data)
            bm.free()
            ch.data.update()
    r = L.SHELL_R * 0.97
    zc = z_cut - 0.04 if keep == "rear" else z_cut + 0.04
    cap = L.lathe(prefix + "_Cap", [(0.0, zc), (r * 0.6, zc + 0.004), (r, zc)], mat_molten(prefix + "Molten"), smooth=80)
    cap.parent = sh
    return sh


def original_round_mats():
    """Recolour L.MATS to the old T_Beh_FlakShrapnel round: deep copper projectile, dark polished brass case.
    Call at the start of build() (after build_mats)."""
    L.MATS["bronze"] = L.mat_metal("OrigBronze", (0.33, 0.11, 0.04), 0.24, 0.4, 0.01)
    L.MATS["brass"] = L.mat_metal("OrigBrass", (0.32, 0.15, 0.05), 0.22, 0.36, 0.01)


def original_round(prefix, keep, z_cut, scale, slim=0.85, jag=0.03, seed=0):
    """The old icon's round (cased, copper, no paint band) cut at z_cut; slimmer than the flak shell like the original."""
    sh = cut_shell(prefix, keep, z_cut, jag=jag, seed=seed, scale=scale, paint="bronze", band=None, fuze="bronze",
                   case=True)
    sh.scale = (scale * slim, scale * slim, scale)
    return sh


def mouth_glow(prefix, parent, z=0.2):
    """Glowing ring at the case mouth like the orange seam on the old icon."""
    r = L.SHELL_R * 1.03
    t = L.lathe(prefix + "_Seam", [(r, z + 0.012), (r * 1.01, z), (r, z - 0.012), (r * 0.95, z)], mat_molten(prefix + "SeamM", 5.0),
                smooth=80)
    t.parent = parent
    return t
