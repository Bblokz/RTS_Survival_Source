"""AP barrage (T_AimAbility_APBarrage): D2 family icon, same layout as HEBarrage.
Three 7.5 cm Pzgr. 39 APCBC projectiles (black-painted body, pointed ballistic cap over the AP cap, copper driving
band, glowing red tracer base) diving at -135 deg onto the glowing crosshair with slim red-orange tracer streaks;
big lead round last. Profile borrowed from Rebuild/render_rounds.py round_ap (z * 2 in calibre-radius units).
Run: blender.exe -b --factory-startup --python designs/APBarrage.py -- <out_dir> [samples] [res]"""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import pbr_icon_lib as L

# radius unit and axial unit: Pzgr. 39 is ~4.4 calibres long; total length here ~1.05 (HE shell ~1.0)
U = L.SHELL_R
ZU = 1.05 / 4.6


def ap_mats():
    m = {}
    # body: black paint, a touch glossier than the HE field grey so the key light draws a clear highlight
    m["body"] = L.mat_paint("APBlack", (0.022, 0.022, 0.024), 0.26, 0.4, wear_metal=(0.5, 0.5, 0.52))
    for n in m["body"].node_tree.nodes:   # fewer bare-steel chips than the shared paint: reads black, not speckled grey
        if n.type == 'VALTORGB':
            n.color_ramp.elements[0].position = 0.74
            n.color_ramp.elements[1].position = 0.78
    # ballistic cap: dark blued steel so the cap reads as a separate piece against the painted body
    m["cap"] = L.mat_metal("APCap", (0.16, 0.165, 0.18), 0.12, 0.22, 0.01)
    # thin bright seam between AP cap and windshield
    m["seam"] = L.mat_metal("APSeam", (0.45, 0.46, 0.48), 0.2, 0.3, 0.0)
    m["tracer"] = L.mat_emit("APTracer", (1.0, 0.16, 0.05), 14.0)
    m["trail"] = mat_tracer_trail("APTrail", 1.15)
    return m


def mat_tracer_trail(name, strength):
    """Hotter, slimmer tracer streak: white-hot core at the base, red-orange body, deep red tail.
    Same mechanics as pbr_icon_lib.mat_trail (Generated Z 0 at tail -> 1 at the shell) but tighter falloff."""
    m, nt, b = L.new_mat(name)
    out = nt.nodes["Material Output"]
    tc = nt.nodes.new("ShaderNodeTexCoord")
    sep = nt.nodes.new("ShaderNodeSeparateXYZ")
    nt.links.new(tc.outputs["Generated"], sep.inputs["Vector"])
    nz = L.noise(nt, 4.0, 2.0)
    mr = nt.nodes.new("ShaderNodeMapRange")
    mr.inputs["To Min"].default_value = 0.96
    mr.inputs["To Max"].default_value = 1.03
    nt.links.new(nz.outputs["Fac"], mr.inputs["Value"])
    mul = nt.nodes.new("ShaderNodeMath")
    mul.operation = 'MULTIPLY'
    nt.links.new(sep.outputs["Z"], mul.inputs[0])
    nt.links.new(mr.outputs["Result"], mul.inputs[1])
    ramp = nt.nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].color = (0.45, 0.0, 0.0, 1)
    ramp.color_ramp.elements[1].position = 1.0
    ramp.color_ramp.elements[1].color = (1.0, 0.62, 0.3, 1)
    e = ramp.color_ramp.elements.new(0.6)
    e.color = (1.0, 0.07, 0.01, 1)
    e = ramp.color_ramp.elements.new(0.88)
    e.color = (1.0, 0.25, 0.03, 1)
    nt.links.new(mul.outputs["Value"], ramp.inputs["Fac"])
    pw = nt.nodes.new("ShaderNodeMath")
    pw.operation = 'POWER'
    pw.inputs[1].default_value = 1.6
    nt.links.new(mul.outputs["Value"], pw.inputs[0])
    em = nt.nodes.new("ShaderNodeEmission")
    em.inputs["Strength"].default_value = strength
    nt.links.new(ramp.outputs["Color"], em.inputs["Color"])
    tr = nt.nodes.new("ShaderNodeBsdfTransparent")
    mix = nt.nodes.new("ShaderNodeMixShader")
    nt.links.new(pw.outputs["Value"], mix.inputs["Fac"])
    nt.links.new(tr.outputs["BSDF"], mix.inputs[1])
    nt.links.new(em.outputs["Emission"], mix.inputs[2])
    nt.links.new(mix.outputs["Shader"], out.inputs["Surface"])
    m.blend_method = 'BLEND'
    return m


def P(z, r):
    """render_rounds.py profile point (z, r in calibre-radius units, base at 0) -> pbr_icon_lib (radius, z)."""
    return (r * U, z * ZU)


def ap_round(prefix, M, scale=1.0):
    parent = L.bpy.data.objects.new(prefix, None)
    L.link(parent)
    parts = []
    # body: boat-tail-free flat base with small chamfer, straight wall, short ogive up to the AP cap shoulder
    body = [(0.0, 3.47 * ZU), P(3.47, 0.6), P(3.45, 0.62), P(3.3, 0.72), P(3.1, 0.83), P(2.9, 0.92), P(2.65, 0.98),
            P(2.4, 1.0), P(0.65, 1.0), P(0.08, 0.98), P(0.0, 0.9), (0.0, 0.0)]
    parts.append(L.lathe(prefix + "_Body", body, M["body"]))
    # ballistic cap (windshield): long pointed cone with a slight convex curve, sharp tip
    cap = [(0.0, 4.6 * ZU), P(4.57, 0.04), P(4.45, 0.13), P(4.3, 0.22), P(4.1, 0.32), P(3.9, 0.42), P(3.68, 0.52),
           P(3.5, 0.6), P(3.44, 0.62), (0.0, 3.44 * ZU)]
    parts.append(L.lathe(prefix + "_Cap", cap, M["cap"]))
    # crimp seam where the windshield meets the AP cap
    parts.append(L.lathe(prefix + "_Seam", [P(3.56, 0.585), P(3.52, 0.605), P(3.48, 0.615), P(3.44, 0.6)], M["seam"], smooth=80))
    # copper driving band (raised)
    parts.append(L.lathe(prefix + "_Drive", [P(0.62, 1.0), P(0.6, 1.07), P(0.32, 1.07), P(0.3, 1.0), P(0.3, 0.9),
                                            P(0.62, 0.9), P(0.62, 1.0)], L.MATS["copper"], smooth=60))
    # tracer: glowing red pellet recessed in the base
    parts.append(L.lathe(prefix + "_Tracer", [(0.0, -0.004), P(-0.02, 0.5), P(0.04, 0.55), (0.0, 0.04 * ZU)], M["tracer"], smooth=80))
    for p in parts:
        p.parent = parent
    parent.scale = (scale, scale, scale)
    return parent


def build():
    M = ap_mats()
    L.MATS["trail"] = M["trail"]   # dive_scene puts MATS["trail"] on the plumes

    def ap(prefix, s):
        return ap_round(prefix, M, s)

    # same placements and plume length as HEBarrage; plume slimmer (tracer streak)
    L.dive_scene(ap, [(0.85, -0.05, 1.0, 0.85), (-0.05, 0.85, 1.1, 0.85), (0.3, 0.3, 2.3, 1.6)],
                 trail_len=1.7, trail_r=U * 0.5)
    return L.default_camera()


L.run("APBarrage", build)
