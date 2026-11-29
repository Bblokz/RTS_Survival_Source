"""Mortar barrage (T_AimAbility_MortarBarrage): D2 look with 8 cm Wurfgranate 34 mortar bombs.
Teardrop bombs (dark olive-grey paint, red marking ring, brass nose fuze, obturator grooves), thin tail boom with a ring
of sheet-metal fins, and a soft, short smoke plume (warm grey, a little orange right behind the fins) instead of the
HE flame. Same -135 deg dive, crosshair, camera and lighting as HEBarrage; big lead bomb last.
Run: blender.exe -b --factory-startup --python designs/MortarBarrage.py -- <out_dir> [samples] [res]"""
import math, os, sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import bpy
import pbr_icon_lib as L

FINS = 8
BOOM_R = 0.045
BOOM_TOP = 0.38


# ---------------------------------------------------------------- materials
def mat_smoke(name, smoke=(0.62, 0.56, 0.5), glow=(1.0, 0.33, 0.03), glow_strength=2.2, density=1.25):
    """Soft smoke plume along local -Z (Generated Z: 0 at the far end, 1 at the bomb). Lit warm grey, orange glow
    only in the last stretch near the bomb, soft silhouette edges, puffy noise breakup."""
    m, nt, b = L.new_mat(name)
    nodes, links = nt.nodes, nt.links
    nodes.remove(b)
    out = nodes["Material Output"]
    tc = nodes.new("ShaderNodeTexCoord")
    sep = nodes.new("ShaderNodeSeparateXYZ")
    links.new(tc.outputs["Generated"], sep.inputs["Vector"])
    # puffs: noise in object space
    nz = nodes.new("ShaderNodeTexNoise")
    nz.inputs["Scale"].default_value = 7.0
    nz.inputs["Detail"].default_value = 4.0
    links.new(tc.outputs["Object"], nz.inputs["Vector"])
    puff = nodes.new("ShaderNodeMapRange")
    puff.inputs["From Min"].default_value = 0.35
    puff.inputs["From Max"].default_value = 0.65
    puff.inputs["To Min"].default_value = 0.45
    puff.inputs["To Max"].default_value = 1.1
    links.new(nz.outputs["Fac"], puff.inputs["Value"])
    # density along the plume
    pw = nodes.new("ShaderNodeMath"); pw.operation = 'POWER'; pw.inputs[1].default_value = 1.25
    links.new(sep.outputs["Z"], pw.inputs[0])
    # soft edges
    lw = nodes.new("ShaderNodeLayerWeight"); lw.inputs["Blend"].default_value = 0.5
    inv = nodes.new("ShaderNodeMath"); inv.operation = 'SUBTRACT'; inv.inputs[0].default_value = 1.0
    links.new(lw.outputs["Facing"], inv.inputs[1])
    edge = nodes.new("ShaderNodeMath"); edge.operation = 'POWER'; edge.inputs[1].default_value = 1.5
    links.new(inv.outputs["Value"], edge.inputs[0])
    a1 = nodes.new("ShaderNodeMath"); a1.operation = 'MULTIPLY'
    links.new(pw.outputs["Value"], a1.inputs[0]); links.new(puff.outputs["Result"], a1.inputs[1])
    a2 = nodes.new("ShaderNodeMath"); a2.operation = 'MULTIPLY'
    links.new(a1.outputs["Value"], a2.inputs[0]); links.new(edge.outputs["Value"], a2.inputs[1])
    a3 = nodes.new("ShaderNodeMath"); a3.operation = 'MULTIPLY'; a3.use_clamp = True
    a3.inputs[1].default_value = density
    links.new(a2.outputs["Value"], a3.inputs[0])
    # lit smoke + glow near the bomb
    dif = nodes.new("ShaderNodeBsdfDiffuse")
    dif.inputs["Color"].default_value = (*smoke, 1)
    gmask = nodes.new("ShaderNodeMapRange")
    gmask.inputs["From Min"].default_value = 0.72
    gmask.inputs["From Max"].default_value = 1.0
    gmask.inputs["To Min"].default_value = 0.0
    gmask.inputs["To Max"].default_value = 1.0
    links.new(sep.outputs["Z"], gmask.inputs["Value"])
    gp = nodes.new("ShaderNodeMath"); gp.operation = 'POWER'; gp.inputs[1].default_value = 2.0
    links.new(gmask.outputs["Result"], gp.inputs[0])
    gs = nodes.new("ShaderNodeMath"); gs.operation = 'MULTIPLY'; gs.inputs[1].default_value = glow_strength
    links.new(gp.outputs["Value"], gs.inputs[0])
    em = nodes.new("ShaderNodeEmission")
    em.inputs["Color"].default_value = (*glow, 1)
    links.new(gs.outputs["Value"], em.inputs["Strength"])
    add = nodes.new("ShaderNodeAddShader")
    links.new(dif.outputs["BSDF"], add.inputs[0]); links.new(em.outputs["Emission"], add.inputs[1])
    tr = nodes.new("ShaderNodeBsdfTransparent")
    mix = nodes.new("ShaderNodeMixShader")
    links.new(a3.outputs["Value"], mix.inputs["Fac"])
    links.new(tr.outputs["BSDF"], mix.inputs[1]); links.new(add.outputs["Shader"], mix.inputs[2])
    links.new(mix.outputs["Shader"], out.inputs["Surface"])
    m.blend_method = 'BLEND'
    return m


def build_mortar_mats():
    L.MATS["mortar_paint"] = L.mat_paint("MortarOlive", (0.10, 0.11, 0.08), 0.4, 0.58)
    L.MATS["fin_paint"] = L.mat_paint("FinOlive", (0.13, 0.14, 0.10), 0.35, 0.5)
    L.MATS["smoke"] = mat_smoke("Smoke")


# ---------------------------------------------------------------- geometry
def smoke_trail(name, length, radius, mat):
    """Puffy lathe plume from the boom end (local z 0) back along -Z; widens behind the bomb, closes at the end."""
    prof = []
    n = 24
    for i in range(n + 1):
        t = i / n
        r = radius * (0.28 + 0.72 * math.sqrt(t)) * (1.0 + 0.07 * math.sin(t * 17.0))
        if i == n:
            r *= 0.6
        prof.append((r, -length * t))
    prof.append((0.0, -length * 1.02))
    o = L.lathe(name, prof, mat, segs=48, smooth=80)
    o.visible_shadow = False
    return o


def bomb(prefix, scale=1.0, paint="mortar_paint", ring="red", fuze="brass"):
    """8 cm Wgr. 34, nose on +Z, base (boom end) at z 0. Returns an empty parent."""
    parent = bpy.data.objects.new(prefix, None)
    L.link(parent)
    parts = []
    # teardrop body, nose down to the boom (widest ~60 % up), with two obturator grooves at the widest point
    R = 0.175
    body = [(0.0, 1.12), (0.05, 1.115), (0.075, 1.10), (0.105, 1.07), (0.13, 1.03), (0.152, 0.98), (0.166, 0.92),
            (R, 0.86), (R, 0.80), (R * 0.95, 0.795), (R * 0.95, 0.778), (R, 0.773), (R, 0.758), (R * 0.95, 0.753),
            (R * 0.95, 0.736), (R, 0.731), (0.172, 0.70), (0.163, 0.64), (0.146, 0.58), (0.122, 0.52),
            (0.094, 0.465), (0.068, 0.42), (0.052, BOOM_TOP + 0.01), (0.0, BOOM_TOP)]
    parts.append(L.lathe(prefix + "_Body", body, L.MATS[paint]))
    # marking ring on the forward shoulder
    r0, r1 = 0.94, 0.99
    def rad(z):  # body radius at z (linear interp) so the ring hugs the curve
        for (ra, za), (rb, zb) in zip(body, body[1:]):
            if zb <= z <= za:
                return ra + (rb - ra) * (za - z) / max(za - zb, 1e-6)
        return R
    rb0, rb1 = rad(r0) * 1.012, rad(r1) * 1.012
    parts.append(L.lathe(prefix + "_Ring", [(rb1, r1), (rb0, r0), (rb0 * 0.9, r0), (rb1 * 0.9, r1), (rb1, r1)],
                         L.MATS[ring], smooth=80))
    # nose fuze (AZ 23-ish): stepped brass cap with a small striker tip
    parts.append(L.lathe(prefix + "_Fuze", [(0.0, 1.235), (0.018, 1.232), (0.03, 1.22), (0.036, 1.205), (0.046, 1.2),
                                            (0.05, 1.17), (0.062, 1.165), (0.066, 1.12), (0.0, 1.10)], L.MATS[fuze]))
    # tail boom with the cartridge cup at the end
    parts.append(L.lathe(prefix + "_Boom", [(BOOM_R, BOOM_TOP + 0.02), (BOOM_R, 0.03), (BOOM_R * 1.25, 0.025),
                                            (BOOM_R * 1.25, 0.0), (0.0, -0.002)], L.MATS["gunmetal"], smooth=60))
    # sheet-metal fins in a ring
    for i in range(FINS):
        a = 2 * math.pi * (i + 0.5) / FINS
        span, h, th = 0.115, 0.27, 0.014
        rc = BOOM_R * 0.8 + span / 2
        f = L.bar(f"{prefix}_Fin{i}", (span, th, h), (rc * math.cos(a), rc * math.sin(a), 0.03 + h / 2),
                  L.MATS["fin_paint"], rot=(0, 0, a), bevel=0.04)
        parts.append(f)
    for p in parts:
        p.parent = parent
    parent.scale = (scale, scale, scale)
    return parent


# ---------------------------------------------------------------- scene
def build():
    build_mortar_mats()
    L.reticle("Ret", (-0.95, -0.95, 0.04), 0.6, L.MATS["emit_orange"], 0.032)
    placements = [(0.85, -0.05, 1.0, 0.75), (-0.05, 0.85, 1.1, 0.75), (0.42, 0.42, 2.3, 1.45)]
    for i, (x, y, z, s) in enumerate(placements):
        b = bomb(f"R{i}", s)
        L.aim(b, (x, y, z), L.DIVE_DIR, roll=0.5 * i)
        tr = smoke_trail(f"Trail{i}", 1.4, 0.22, L.MATS["smoke"])
        tr.parent = b
    return L.default_camera()


L.run("MortarBarrage", build)
