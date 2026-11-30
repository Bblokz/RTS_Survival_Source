"""AdrenalineShot B v2 (blue hex): hero render of a complete APCBC tank gun round standing diagonally (nose up and to
the right, toward the camera) wrapped by a saturated green emissive swoosh that spirals up around it (passing in front
and behind) and ends in an arrowhead pointing up-right (flat glowing band, ribbon style).
Round: long tapered brass case with shoulder, extractor groove, rim and primer (brass with smudges, fingerprints and
fine scratches), copper driving band, worn field-grey projectile with a black ballistic cap and a thin red band.
v1 (olive auto-injector) is kept as beh_out/preview/AdrenalineShot_B_v1_540.png.
Run: blender.exe -b --factory-startup --python behaviours/AdrenalineShot_B.py -- <out_dir> [samples] [res]"""
import math, os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
sys.path.insert(0, HERE)
import bpy
from mathutils import Vector
import pbr_icon_lib as L
import _beh_helpers_a as H


# ---------------------------------------------------------------- materials
def mat_case_brass():
    """Polished cartridge brass: smudges, fingerprint whorls and fine lengthwise scratches drive roughness, slight
    tarnish darkens the low spots."""
    m, nt, b = L.new_mat("CaseBrass")
    N, Ln = nt.nodes, nt.links
    tc = N.new("ShaderNodeTexCoord")
    tarn = N.new("ShaderNodeTexNoise"); tarn.inputs["Scale"].default_value = 3.5; tarn.inputs["Detail"].default_value = 6
    Ln.new(tc.outputs["Object"], tarn.inputs["Vector"])
    cr = N.new("ShaderNodeValToRGB")
    cr.color_ramp.elements[0].position = 0.2
    cr.color_ramp.elements[0].color = (0.82, 0.55, 0.22, 1)
    cr.color_ramp.elements[1].position = 0.6
    cr.color_ramp.elements[1].color = (1.0, 0.72, 0.32, 1)
    Ln.new(tarn.outputs["Fac"], cr.inputs["Fac"])
    Ln.new(cr.outputs["Color"], b.inputs["Base Color"])
    b.inputs["Metallic"].default_value = 1.0
    # smudges
    sm = N.new("ShaderNodeTexNoise"); sm.inputs["Scale"].default_value = 6.0; sm.inputs["Detail"].default_value = 3
    Ln.new(tc.outputs["Object"], sm.inputs["Vector"])
    smr = N.new("ShaderNodeMapRange")
    smr.inputs["From Min"].default_value = 0.5; smr.inputs["From Max"].default_value = 0.72
    smr.inputs["To Min"].default_value = 0.0; smr.inputs["To Max"].default_value = 0.1
    Ln.new(sm.outputs["Fac"], smr.inputs["Value"])
    # fingerprint whorls: distorted rings, only inside a few blotches
    fp = N.new("ShaderNodeTexWave"); fp.wave_type = 'RINGS'
    fp.inputs["Scale"].default_value = 28.0; fp.inputs["Distortion"].default_value = 3.0; fp.inputs["Detail"].default_value = 2
    Ln.new(tc.outputs["Object"], fp.inputs["Vector"])
    blot = N.new("ShaderNodeTexNoise"); blot.inputs["Scale"].default_value = 2.2
    Ln.new(tc.outputs["Object"], blot.inputs["Vector"])
    blr = N.new("ShaderNodeMapRange")
    blr.inputs["From Min"].default_value = 0.6; blr.inputs["From Max"].default_value = 0.7
    Ln.new(blot.outputs["Fac"], blr.inputs["Value"])
    fpm = N.new("ShaderNodeMath"); fpm.operation = 'MULTIPLY'
    Ln.new(fp.outputs["Fac"], fpm.inputs[0]); Ln.new(blr.outputs["Result"], fpm.inputs[1])
    fps = N.new("ShaderNodeMath"); fps.operation = 'MULTIPLY'; fps.inputs[1].default_value = 0.14
    Ln.new(fpm.outputs["Value"], fps.inputs[0])
    # fine scratches: noise stretched along the case axis (object Z), thresholded into thin lines
    mp = N.new("ShaderNodeMapping"); mp.inputs["Scale"].default_value = (90.0, 90.0, 1.5)
    Ln.new(tc.outputs["Object"], mp.inputs["Vector"])
    sc = N.new("ShaderNodeTexNoise"); sc.inputs["Scale"].default_value = 1.0; sc.inputs["Detail"].default_value = 2
    Ln.new(mp.outputs["Vector"], sc.inputs["Vector"])
    scr = N.new("ShaderNodeMapRange")
    scr.inputs["From Min"].default_value = 0.68; scr.inputs["From Max"].default_value = 0.74
    scr.inputs["To Min"].default_value = 0.0; scr.inputs["To Max"].default_value = 0.2
    Ln.new(sc.outputs["Fac"], scr.inputs["Value"])
    a1 = N.new("ShaderNodeMath"); a1.operation = 'ADD'
    Ln.new(smr.outputs["Result"], a1.inputs[0]); Ln.new(fps.outputs["Value"], a1.inputs[1])
    a2 = N.new("ShaderNodeMath"); a2.operation = 'ADD'
    Ln.new(a1.outputs["Value"], a2.inputs[0]); Ln.new(scr.outputs["Result"], a2.inputs[1])
    a3 = N.new("ShaderNodeMath"); a3.operation = 'ADD'; a3.inputs[1].default_value = 0.17; a3.use_clamp = True
    Ln.new(a2.outputs["Value"], a3.inputs[0])
    Ln.new(a3.outputs["Value"], b.inputs["Roughness"])
    bp = N.new("ShaderNodeBump"); bp.inputs["Strength"].default_value = 0.08; bp.inputs["Distance"].default_value = 0.01
    Ln.new(scr.outputs["Result"], bp.inputs["Height"])
    Ln.new(bp.outputs["Normal"], b.inputs["Normal"])
    return m


def mats():
    M = L.MATS
    M["case"] = mat_case_brass()
    M["proj"] = L.mat_paint("ProjFieldGrey", (0.13, 0.14, 0.13), 0.38, 0.55, wear_metal=(0.6, 0.6, 0.62))
    M["cap"] = L.mat_paint("CapBlack", (0.018, 0.018, 0.02), 0.3, 0.45, wear_metal=(0.5, 0.5, 0.52))
    M["band_red"] = L.mat_paint("BandRed2", (0.45, 0.03, 0.02), 0.38, 0.5)
    M["drive"] = L.mat_metal("DriveCopper", (0.85, 0.4, 0.24), 0.2, 0.34, 0.03)
    M["primer"] = L.mat_metal("Primer", (0.8, 0.55, 0.32), 0.25, 0.4, 0.02)
    M["glow"] = H.mat_glow("SwooshGreen", (0.15, 1.0, 0.04), 1.35)


# ---------------------------------------------------------------- round
def tank_round():
    """Nose on +Z, case mouth at z 0, case base at z -1.28. Returns the parent empty."""
    M = L.MATS
    parts = []
    Rp = 0.2
    parts.append(L.lathe("Proj", [(0.0, 0.78), (0.09, 0.76), (0.15, 0.7), (0.185, 0.62), (Rp, 0.54), (Rp, -0.12),
                                  (Rp * 0.9, -0.14), (0.0, -0.14)], M["proj"]))
    parts.append(L.lathe("RedBand", [(Rp * 1.006, 0.46), (Rp * 1.006, 0.42), (Rp * 0.95, 0.42), (Rp * 0.95, 0.46), (Rp * 1.006, 0.46)], M["band_red"], smooth=80))
    parts.append(L.lathe("Drive", [(Rp, 0.17), (Rp * 1.07, 0.16), (Rp * 1.07, 0.07), (Rp, 0.06), (Rp * 0.9, 0.06), (Rp * 0.9, 0.17)], M["drive"], smooth=60))
    # black ballistic cap: long ogive to a small point
    cap = [(0.0, 1.22), (0.012, 1.215), (0.03, 1.19)]
    n = 14
    for i in range(1, n + 1):
        t = i / n
        z = 1.19 - (1.19 - 0.6) * t
        r = 0.03 + (Rp * 1.01 - 0.03) * math.sin(t * math.pi / 2) ** 1.1
        cap.append((r, z))
    cap += [(Rp * 1.01, 0.55), (Rp * 0.9, 0.54), (0.0, 0.54)]
    parts.append(L.lathe("Cap", cap, M["cap"]))
    # brass case: crimped mouth, neck, shoulder, slightly tapered body, extractor groove, rim, base with primer
    Rn, Rb, Rr = 0.208, 0.25, 0.27
    case = [(Rp * 0.99, 0.03), (Rn, 0.02), (Rn, -0.2), (Rn + 0.006, -0.24), (Rb - 0.01, -0.36), (Rb - 0.006, -0.4),
            (Rb, -1.12), (Rb - 0.004, -1.15), (0.228, -1.17), (0.228, -1.205), (Rr - 0.006, -1.215), (Rr, -1.225),
            (Rr, -1.265), (Rr - 0.008, -1.28), (0.0, -1.28)]
    parts.append(L.lathe("Case", case, M["case"], segs=96))
    parts.append(L.lathe("PrimerRing", [(0.0, -1.282), (0.07, -1.282), (0.07, -1.275), (0.0, -1.275)], M["case"], smooth=80))
    parts.append(L.lathe("Primer", [(0.0, -1.286), (0.045, -1.285), (0.05, -1.278), (0.0, -1.278)], M["primer"], smooth=80))
    return H.parent_all("Round", parts)


# band ends on the upper-left flank of the round (facing the camera), so the arrowhead sits beside the nose
END_ANG = math.pi / 2 - 0.85


def ribbon_mesh(name, secs, mat):
    """Closed band from sections [(P, B, N, w, th)]: P centre, B width axis, N thickness axis (unit vectors)."""
    verts, faces = [], []
    for P, B, N, w, th in secs:
        for sb, sn in ((1, 1), (-1, 1), (-1, -1), (1, -1)):
            verts.append(tuple(P + B * (sb * w / 2) + N * (sn * th / 2)))
    for k in range(len(secs) - 1):
        a, b = 4 * k, 4 * (k + 1)
        for e in range(4):
            f = (e + 1) % 4
            faces.append((a + e, b + e, b + f, a + f))
    faces.append((3, 2, 1, 0))
    m = 4 * (len(secs) - 1)
    faces.append((m, m + 1, m + 2, m + 3))
    me = bpy.data.meshes.new(name)
    me.from_pydata(verts, [], faces)
    me.validate()
    me.update()
    o = bpy.data.objects.new(name, me)
    me.materials.append(mat)
    L.link(o)
    bv = o.modifiers.new("Bevel", 'BEVEL')
    bv.width = 0.008
    bv.segments = 2
    bv.limit_method = 'ANGLE'
    o.visible_shadow = False
    return o


def swoosh(a, b, R, mat, turns=1.15, width=0.26, th=0.035):
    """Flat glowing band spiralling round the axis a->b (lying on a cylinder of radius R, so it passes in front of and
    behind the round), widening toward the end and flowing straight into a big flat arrowhead. The band ends on top of
    the cylinder (facing the camera) and its turn rate eases off, so it leaves heading up-right with no hook."""
    a, b = Vector(a), Vector(b)
    L_ax = (b - a).length
    ax = (b - a).normalized()
    u = Vector((0, 0, 1)).cross(ax).normalized()
    v = ax.cross(u).normalized()

    def pos(t):
        e = 0.82 * math.sin(t * math.pi / 2) + 0.18 * t
        ang = END_ANG + 2 * math.pi * turns * (1.0 - e)
        rad = u * math.cos(ang) + v * math.sin(ang)
        return a + ax * (L_ax * t) + rad * R, rad

    n = 140
    secs = []
    for i in range(n + 1):
        t = i / n
        P, rad = pos(t)
        P2, _ = pos(min(t + 1e-3, 1.0)) if t < 1 else (P, None)
        P0, _ = pos(max(t - 1e-3, 0.0))
        T = (P2 - P0).normalized()
        B = rad.cross(T).normalized()
        N = T.cross(B).normalized()
        w = width * (0.18 + 0.82 * t ** 0.7)
        secs.append((P, B, N, w, th))
    ribbon_mesh("Swoosh", secs, mat)
    # flat arrowhead continuing the band
    P, B, N, w, _ = secs[-1]
    P0 = secs[-3][0]
    T = (P - P0).normalized()
    B = N.cross(T).normalized()
    hw, hl = width * 1.25, 0.46
    base = P - T * 0.01
    tri = [base + B * hw, base - B * hw, P + T * hl]
    verts = [tuple(q + N * (th / 2)) for q in tri] + [tuple(q - N * (th / 2)) for q in tri]
    me = bpy.data.meshes.new("ArrowHead")
    me.from_pydata(verts, [], [(0, 1, 2), (5, 4, 3), (0, 3, 4, 1), (1, 4, 5, 2), (2, 5, 3, 0)])
    me.validate()
    me.update()
    o = bpy.data.objects.new("ArrowHead", me)
    me.materials.append(mat)
    L.link(o)
    bv = o.modifiers.new("Bevel", 'BEVEL')
    bv.width = 0.01
    bv.segments = 2
    o.visible_shadow = False


def build():
    mats()
    # broad soft strip from the upper left: long clean highlight down the brass case
    L.add_area("CaseStrip", (-3.5, 3.0, 4.0), 320, 3.0, (1.0, 0.96, 0.9), target=(0, 0, 0.8))
    r = tank_round()
    d = Vector((0.66, 0.66, 0.26)).normalized()
    c = Vector((0.0, -0.05, 0.8))
    L.aim(r, c, d, roll=math.radians(25))
    swoosh(c - d * 1.1, c + d * 0.72, 0.43, L.MATS["glow"])
    H.install_edge_fade(0.1)
    return H.ortho_cam(4.0)


L.run("AdrenalineShot_B", build, rim=(0.45, 0.7, 1.0))
