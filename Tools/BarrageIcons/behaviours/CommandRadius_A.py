"""Command radius, option A: three faceted gold stars floating in an arc over a glowing aura ring on the ground (gunmetal
bezel ring with a hot pale yellow-green line and a faint glowing disc). Elevated 3/4 view.
Run: blender.exe -b --factory-startup --python behaviours/CommandRadius_A.py -- <out_dir> [samples] [res]"""
import math, os, sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pbr_icon_lib as L
import _beh_helpers_b as H


def mat_disc(name, color, strength, alpha):
    """Emissive disc fading out from the centre (spherical gradient in object space, radius 1)."""
    m, nt, b = L.new_mat(name)
    nodes, links = nt.nodes, nt.links
    nodes.remove(b)
    out = nodes["Material Output"]
    tc = nodes.new("ShaderNodeTexCoord")
    grad = nodes.new("ShaderNodeTexGradient")
    grad.gradient_type = 'SPHERICAL'
    links.new(tc.outputs["Object"], grad.inputs["Vector"])
    a = nodes.new("ShaderNodeMath"); a.operation = 'MULTIPLY'; a.inputs[1].default_value = alpha
    links.new(grad.outputs["Fac"], a.inputs[0])
    em = nodes.new("ShaderNodeEmission"); em.inputs["Color"].default_value = (*color, 1)
    em.inputs["Strength"].default_value = strength
    tr = nodes.new("ShaderNodeBsdfTransparent")
    mix = nodes.new("ShaderNodeMixShader")
    links.new(a.outputs["Value"], mix.inputs["Fac"])
    links.new(tr.outputs["BSDF"], mix.inputs[1]); links.new(em.outputs["Emission"], mix.inputs[2])
    links.new(mix.outputs["Shader"], out.inputs["Surface"])
    m.blend_method = 'BLEND'
    return m


def build():
    H.key_light((-5.0, -5.0, 7.0), 240, 2.5, target=(0, 0, 0.6))
    H.exposure(-0.2)
    gold = H.mat_gold()
    glow = L.mat_emit("AuraLine", (0.8, 1.0, 0.25), 1.1)
    R = 1.1
    H.slab("Bezel", [H.circle(R + 0.05), H.circle(R - 0.05)], 0.0, 0.05, 0.018, L.MATS["gunmetal"])
    L.torus("Glow", R, 0.034, (0, 0, 0.055), glow)
    L.torus("Glow2", R * 0.6, 0.014, (0, 0, 0.01), glow)
    disc = H.cyl("Disc", R, 0.004, (0, 0, 0.006), mat_disc("AuraDisc", (0.7, 1.0, 0.25), 1.0, 0.35), verts=96)
    disc.visible_shadow = False
    for i, (x, z, s, ry) in enumerate([(-0.72, 0.95, 0.36, 0.3), (0.72, 0.95, 0.36, -0.3), (0.0, 1.32, 0.46, 0.0)]):
        H.gold_star(f"Star{i}", s, gold, loc=(x, 0.0, z), rot=(math.radians(64), ry, 0))
    return L.make_camera("Cam", False, 55, (0.0, -6.0, 5.0), (0.0, 0.0, 0.7))


L.run("CommandRadius_A", build, rim=(0.9, 1.0, 0.4))
