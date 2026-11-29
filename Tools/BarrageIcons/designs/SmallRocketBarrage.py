"""Small rocket barrage (T_AimAbility_SmallRocketBarrage), look D2 like HEBarrage.
A loose salvo of 8 cm Raketen-Sprenggranate rockets (long light-grey motor tube, olive warhead with a yellow band,
alu nose fuze, four chunky tail fins, dark nozzle) diving at -135 deg onto the glowing crosshair, each with a long
exhaust plume: white-yellow core at the nozzle, orange, then smoke. Big lead rocket last (closest to camera).
Run: blender.exe -b --factory-startup --python designs/SmallRocketBarrage.py -- <out_dir> [samples] [res]"""
import os, sys, math
import bpy
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import pbr_icon_lib as L

R = 0.112          # rocket calibre radius in scene units; profile below is in calibre radii (from render_rounds.py)
Z = 2.0 * R        # render_rounds Z_SCALE 2 -> ~7.2 calibres long


def mats():
    if "motor" in L.MATS:
        return
    L.MATS["motor"] = L.mat_paint("RocketMotor", (0.36, 0.37, 0.35), 0.35, 0.5, wear_metal=(0.62, 0.63, 0.65))
    L.MATS["rhead"] = L.mat_paint("RocketHead", (0.13, 0.15, 0.08), 0.4, 0.55)
    L.MATS["nozzle"] = L.mat_metal("Nozzle", (0.08, 0.08, 0.085), 0.35, 0.55, 0.04)
    L.MATS["nozzle_glow"] = L.mat_emit("NozzleGlow", (1.0, 0.85, 0.55), 12.0)
    L.MATS["plume"] = mat_plume("RocketPlume", 2.4)
    L.MATS["core"] = mat_core("RocketCore", 9.0)


def _gen_z(nt):
    tc = nt.nodes.new("ShaderNodeTexCoord")
    sep = nt.nodes.new("ShaderNodeSeparateXYZ")
    nt.links.new(tc.outputs["Generated"], sep.inputs["Vector"])
    return sep.outputs["Z"]


def mat_plume(name, strength):
    """Long exhaust: Generated Z 0 at the tail, 1 at the nozzle. White-yellow -> orange -> dark smoke, fading out."""
    m, nt, b = L.new_mat(name)
    out = nt.nodes["Material Output"]
    z = _gen_z(nt)
    # break the cone into tongues
    nz = L.noise(nt, 4.0, 3.0)
    mr = nt.nodes.new("ShaderNodeMapRange")
    mr.inputs["To Min"].default_value = 0.9
    mr.inputs["To Max"].default_value = 1.06
    nt.links.new(nz.outputs["Fac"], mr.inputs["Value"])
    mul = nt.nodes.new("ShaderNodeMath")
    mul.operation = 'MULTIPLY'
    nt.links.new(z, mul.inputs[0])
    nt.links.new(mr.outputs["Result"], mul.inputs[1])
    t = mul.outputs["Value"]
    # flame colour
    ramp = nt.nodes.new("ShaderNodeValToRGB")
    els = ramp.color_ramp.elements
    els[0].position = 0.25
    els[0].color = (0.5, 0.08, 0.01, 1)
    els[1].position = 1.0
    els[1].color = (1.0, 0.97, 0.85, 1)
    e = els.new(0.6)
    e.color = (1.0, 0.42, 0.04, 1)
    e = els.new(0.85)
    e.color = (1.0, 0.78, 0.3, 1)
    nt.links.new(t, ramp.inputs["Fac"])
    em = nt.nodes.new("ShaderNodeEmission")
    em.inputs["Strength"].default_value = strength
    nt.links.new(ramp.outputs["Color"], em.inputs["Color"])
    # smoke: grey diffuse in the back part
    smoke = nt.nodes.new("ShaderNodeBsdfDiffuse")
    smoke.inputs["Color"].default_value = (0.3, 0.28, 0.26, 1)
    heat = nt.nodes.new("ShaderNodeMapRange")
    heat.inputs["From Min"].default_value = 0.3
    heat.inputs["From Max"].default_value = 0.55
    nt.links.new(t, heat.inputs["Value"])
    mix_fs = nt.nodes.new("ShaderNodeMixShader")
    nt.links.new(heat.outputs["Result"], mix_fs.inputs["Fac"])
    nt.links.new(smoke.outputs["BSDF"], mix_fs.inputs[1])
    nt.links.new(em.outputs["Emission"], mix_fs.inputs[2])
    # opacity: smoke stays thin, flame dense near the nozzle
    op = nt.nodes.new("ShaderNodeValToRGB")
    oe = op.color_ramp.elements
    oe[0].position = 0.0
    oe[0].color = (0, 0, 0, 1)
    oe[1].position = 1.0
    oe[1].color = (1, 1, 1, 1)
    o2 = oe.new(0.3)
    o2.color = (0.42, 0.42, 0.42, 1)
    o3 = oe.new(0.55)
    o3.color = (0.6, 0.6, 0.6, 1)
    nt.links.new(t, op.inputs["Fac"])
    tr = nt.nodes.new("ShaderNodeBsdfTransparent")
    mix = nt.nodes.new("ShaderNodeMixShader")
    nt.links.new(op.outputs["Color"], mix.inputs["Fac"])
    nt.links.new(tr.outputs["BSDF"], mix.inputs[1])
    nt.links.new(mix_fs.outputs["Shader"], mix.inputs[2])
    nt.links.new(mix.outputs["Shader"], out.inputs["Surface"])
    m.blend_method = 'BLEND'
    return m


def mat_core(name, strength):
    """Short white-hot core right behind the nozzle, fading fast."""
    m, nt, b = L.new_mat(name)
    out = nt.nodes["Material Output"]
    z = _gen_z(nt)
    pw = nt.nodes.new("ShaderNodeMath")
    pw.operation = 'POWER'
    pw.inputs[1].default_value = 1.6
    nt.links.new(z, pw.inputs[0])
    em = nt.nodes.new("ShaderNodeEmission")
    em.inputs["Color"].default_value = (1.0, 0.93, 0.7, 1)
    em.inputs["Strength"].default_value = strength
    tr = nt.nodes.new("ShaderNodeBsdfTransparent")
    mix = nt.nodes.new("ShaderNodeMixShader")
    nt.links.new(pw.outputs["Value"], mix.inputs["Fac"])
    nt.links.new(tr.outputs["BSDF"], mix.inputs[1])
    nt.links.new(em.outputs["Emission"], mix.inputs[2])
    nt.links.new(mix.outputs["Shader"], out.inputs["Surface"])
    m.blend_method = 'BLEND'
    return m


def fin(name, k, mat):
    """Chunky swept tail fin (flat box), in rocket-local units, fin k of 4 rotated about Z."""
    z0, z1, ri, ro, th, sw = 0.0, 1.3 * Z, 0.8 * R, 2.15 * R, 0.17 * R, 0.35 * Z
    a = math.pi / 2 * k + math.pi / 4
    c, s = math.cos(a), math.sin(a)
    prof = [(ri, z0), (ro, z0 + 0.05 * Z), (ro, z1 - sw), (ri, z1)]
    verts = []
    for side in (-1, 1):
        for r, z in prof:
            x, y = r, side * th * 0.5
            verts.append((x * c - y * s, x * s + y * c, z))
    faces = [(0, 1, 2, 3), (7, 6, 5, 4), (0, 4, 5, 1), (1, 5, 6, 2), (2, 6, 7, 3), (3, 7, 4, 0)]
    me = bpy.data.meshes.new(name)
    me.from_pydata(verts, [], faces)
    me.validate()
    me.update()
    me.materials.append(mat)
    o = L.link(bpy.data.objects.new(name, me))
    bv = o.modifiers.new("Bevel", 'BEVEL')
    bv.width = 0.03 * R
    bv.segments = 2
    return o


def rocket(prefix, scale=1.0):
    """8 cm Wurfgranate-style rocket: nose on +Z, nozzle base at z 0."""
    mats()
    parent = bpy.data.objects.new(prefix, None)
    L.link(parent)
    parts = []
    # motor tube (top-down profile), shoulder up to the warhead
    parts.append(L.lathe(prefix + "_Motor", [(0.0, 4.62 * Z), (0.9 * R, 4.62 * Z), (0.9 * R, 0.15 * Z),
                                            (0.82 * R, 0.0), (0.0, 0.0)], L.MATS["motor"]))
    # olive warhead with ogive
    head = [(0.0, 7.0 * Z), (0.3 * R, 6.9 * Z), (0.5 * R, 6.7 * Z), (0.66 * R, 6.45 * Z), (0.82 * R, 6.2 * Z),
            (0.93 * R, 5.9 * Z), (1.0 * R, 5.6 * Z), (1.0 * R, 4.68 * Z), (0.9 * R, 4.6 * Z), (0.0, 4.6 * Z)]
    parts.append(L.lathe(prefix + "_Head", head, L.MATS["rhead"]))
    # yellow HE band on the warhead
    b0, b1, rb = 5.05 * Z, 5.3 * Z, 1.006 * R
    parts.append(L.lathe(prefix + "_Band", [(rb, b1), (rb, b0), (0.9 * R, b0), (0.9 * R, b1), (rb, b1)],
                         L.MATS["yellow"], smooth=80))
    # nose fuze
    parts.append(L.lathe(prefix + "_Fuze", [(0.0, 7.22 * Z), (0.1 * R, 7.2 * Z), (0.2 * R, 7.12 * Z),
                                           (0.3 * R, 6.95 * Z), (0.34 * R, 6.85 * Z), (0.0, 6.85 * Z)],
                         L.MATS["alu"]))
    # nozzle bell + hot throat
    parts.append(L.lathe(prefix + "_Nozzle", [(0.0, 0.02 * Z), (0.78 * R, 0.02 * Z), (0.6 * R, -0.1 * Z),
                                             (0.7 * R, -0.28 * Z), (0.62 * R, -0.3 * Z), (0.42 * R, -0.12 * Z),
                                             (0.0, -0.1 * Z)], L.MATS["nozzle"], smooth=60))
    parts.append(L.lathe(prefix + "_Throat", [(0.0, -0.11 * Z), (0.44 * R, -0.13 * Z), (0.0, -0.14 * Z)],
                         L.MATS["nozzle_glow"]))
    for k in range(4):
        parts.append(fin(f"{prefix}_Fin{k}", k, L.MATS["motor"]))
    for p in parts:
        p.parent = parent
    parent.scale = (scale, scale, scale)
    return parent


def cone(name, length, r_near, r_far, mat, start=0.0):
    """Cone from local z start (radius r_near) back along -Z to start-length (radius r_far)."""
    bpy.ops.mesh.primitive_cone_add(vertices=48, radius1=r_far, radius2=r_near, depth=length,
                                    location=(0, 0, start - length / 2))
    o = bpy.context.active_object
    L.rehome(o)
    o.name = name
    o.data.materials.append(mat)
    o.visible_shadow = False
    bpy.ops.object.shade_smooth()
    return o


PLUME_LEN = 2.9
CORE_LEN = 0.55


def build():
    # back to front; lead rocket last (closest to camera)
    placements = [
        (1.5, 0.35, 0.5, 0.6),
        (0.35, 1.5, 0.55, 0.6),
        (1.05, -0.5, 1.0, 0.75),
        (-0.5, 1.05, 1.05, 0.75),
        (0.72, 0.72, 2.47, 1.42),
    ]
    rockets = L.dive_scene(rocket, placements, trail_len=0)
    for i, rk in enumerate(rockets):
        nz = -0.25 * Z
        pl = cone(f"Plume{i}", PLUME_LEN, 0.65 * R, 2.7 * R, L.MATS["plume"], start=nz)
        pl.parent = rk
        co = cone(f"Core{i}", CORE_LEN, 0.55 * R, 0.85 * R, L.MATS["core"], start=nz)
        co.parent = rk
    return L.default_camera()


if __name__ == "__main__":
    L.run("SmallRocketBarrage", build)
