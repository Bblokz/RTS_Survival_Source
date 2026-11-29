"""Molotov cocktail (T_AB_Molotov): grenade family, built 2026-11-29.
Green glass bottle (transmission + coat) part-filled with amber fuel, paper label, a cloth rag stuffed in the neck and
burning: emissive flame tongues flicker out behind it like the barrage plumes (pbr_icon_lib.mat_trail).
Layout (pbr_icon_lib.throw_scene) like StickGrenade: crosshair lower left, dashed throw arc, the bottle tumbling with
its neck trailing so the flame streams back along the arc.
Run: blender.exe -b --factory-startup --python designs/Molotov.py -- <out_dir> [samples] [res]"""
import math, os, sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import pbr_icon_lib as L
from mathutils import Vector

RAG_TIP = (0.0, 0.0, 2.02)


def mat_glass(name, color):
    m, nt, b = L.new_mat(name)
    b.inputs["Base Color"].default_value = (*color, 1)
    L.bsdf_set(b, "Transmission Weight", 1.0)
    L.bsdf_set(b, "Transmission", 1.0)
    b.inputs["IOR"].default_value = 1.5
    L.bsdf_set(b, "Coat Weight", 0.6)
    L.bsdf_set(b, "Coat Roughness", 0.03)
    L.rough_from_noise(nt, b, 0.02, 0.1, 6.0)
    return m


def mat_liquid(name, color):
    m, nt, b = L.new_mat(name)
    b.inputs["Base Color"].default_value = (*color, 1)
    L.bsdf_set(b, "Transmission Weight", 1.0)
    L.bsdf_set(b, "Transmission", 1.0)
    b.inputs["IOR"].default_value = 1.2
    b.inputs["Roughness"].default_value = 0.05
    return m


def mat_rag(name):
    """Dirty off-white cloth, charred toward the burning tip (Generated Z = 1 at the top)."""
    m, nt, b = L.new_mat(name)
    tc = nt.nodes.new("ShaderNodeTexCoord")
    sep = nt.nodes.new("ShaderNodeSeparateXYZ")
    nt.links.new(tc.outputs["Generated"], sep.inputs["Vector"])
    n = L.noise(nt, 12.0, 6.0)
    add = nt.nodes.new("ShaderNodeMath")
    add.operation = 'ADD'
    nt.links.new(sep.outputs["Z"], add.inputs[0])
    mr = nt.nodes.new("ShaderNodeMapRange")
    mr.inputs["To Min"].default_value = -0.25
    mr.inputs["To Max"].default_value = 0.25
    nt.links.new(n.outputs["Fac"], mr.inputs["Value"])
    nt.links.new(mr.outputs["Result"], add.inputs[1])
    ramp = nt.nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].position = 0.45
    ramp.color_ramp.elements[0].color = (0.52, 0.45, 0.34, 1)
    ramp.color_ramp.elements[1].position = 0.85
    ramp.color_ramp.elements[1].color = (0.03, 0.025, 0.02, 1)
    nt.links.new(add.outputs["Value"], ramp.inputs["Fac"])
    nt.links.new(ramp.outputs["Color"], b.inputs["Base Color"])
    b.inputs["Roughness"].default_value = 0.92
    L.bsdf_set(b, "Sheen Weight", 0.4)
    L.bump(nt, b, 0.3, 40.0)
    return m


def mat_label(name):
    """Cream paper label with two red stripes (Generated Z across the band)."""
    m, nt, b = L.new_mat(name)
    tc = nt.nodes.new("ShaderNodeTexCoord")
    sep = nt.nodes.new("ShaderNodeSeparateXYZ")
    nt.links.new(tc.outputs["Generated"], sep.inputs["Vector"])
    ramp = nt.nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.interpolation = 'CONSTANT'
    cream, red = (0.72, 0.66, 0.52, 1), (0.5, 0.05, 0.04, 1)
    els = ramp.color_ramp.elements
    els[0].color = cream
    els[1].position = 0.86
    els[1].color = cream
    for pos, col in ((0.14, red), (0.2, cream), (0.8, red)):
        e = els.new(pos)
        e.color = col
    nt.links.new(sep.outputs["Z"], ramp.inputs["Fac"])
    nt.links.new(ramp.outputs["Color"], b.inputs["Base Color"])
    b.inputs["Roughness"].default_value = 0.75
    L.bump(nt, b, 0.05, 50.0)
    return m


def bottle(prefix, s):
    glass = mat_glass("BottleGlass", (0.28, 0.6, 0.3))
    fuel = mat_liquid("Fuel", (0.95, 0.65, 0.25))
    parent = L.bpy.data.objects.new(prefix, None)
    L.link(parent)
    rb, rn = 0.27, 0.085
    parts = [
        L.lathe(prefix + "_Glass", [(0.0, 1.78), (rn * 1.25, 1.78), (rn * 1.3, 1.75), (rn * 1.25, 1.71), (rn, 1.69), (rn, 1.45),
                                    (rn * 1.15, 1.3), (rb * 0.75, 1.12), (rb * 0.97, 1.0), (rb, 0.92), (rb, 0.08), (rb * 0.95, 0.02),
                                    (rb * 0.8, 0.0), (0.12, 0.0), (0.0, 0.04)], glass, smooth=40),
        # fuel: a little over half full
        L.lathe(prefix + "_Fuel", [(0.0, 0.62), (rb * 0.93, 0.62), (rb * 0.93, 0.08), (rb * 0.85, 0.045), (0.0, 0.06)], fuel, smooth=40),
        L.lathe(prefix + "_Label", [(rb * 1.006, 0.72), (rb * 1.006, 0.3), (rb * 0.99, 0.3), (rb * 0.99, 0.72), (rb * 1.006, 0.72)],
                mat_label("Label"), smooth=80),
    ]
    rag = mat_rag("Rag")
    # wad stuffed in the neck and flaring out of the mouth, then a strip hanging down the neck
    wad = L.lathe(prefix + "_Rag", [(0.0, RAG_TIP[2]), (0.07, 2.0), (0.12, 1.94), (0.14, 1.86), (0.12, 1.79), (rn * 0.95, 1.74),
                                    (rn * 0.9, 1.5), (0.0, 1.5)], rag, segs=24, smooth=60)
    d = wad.modifiers.new("Crumple", 'DISPLACE')
    tex = L.bpy.data.textures.new("RagCrumple", 'CLOUDS')
    tex.noise_scale = 0.08
    d.texture = tex
    d.strength = 0.035
    d.mid_level = 0.5
    parts.append(wad)
    strip = L.bar(prefix + "_Strip", (0.11, 0.02, 0.42), (rn * 1.35, 0.0, 1.6), rag, rot=(0, math.radians(-8), 0), bevel=0.008)
    parts.append(strip)
    for p in parts:
        p.parent = parent
    parent.scale = (s, s, s)
    return parent


def mat_flame(name, strength, hue_shift=0.0):
    """Emissive flame tongue: hot yellow at the source (Generated Z 0), orange, then dark red tips fading out at Z 1;
    noise breaks the edge and the alpha into licks."""
    m, nt, b = L.new_mat(name)
    out = nt.nodes["Material Output"]
    tc = nt.nodes.new("ShaderNodeTexCoord")
    sep = nt.nodes.new("ShaderNodeSeparateXYZ")
    nt.links.new(tc.outputs["Generated"], sep.inputs["Vector"])
    inv = nt.nodes.new("ShaderNodeMath")
    inv.operation = 'SUBTRACT'
    inv.inputs[0].default_value = 1.0
    nt.links.new(sep.outputs["Z"], inv.inputs[1])
    nz = L.noise(nt, 4.5, 4.0)
    nt.links.new(tc.outputs["Object"], nz.inputs["Vector"])
    mr = nt.nodes.new("ShaderNodeMapRange")
    mr.inputs["To Min"].default_value = 0.55
    mr.inputs["To Max"].default_value = 1.35
    nt.links.new(nz.outputs["Fac"], mr.inputs["Value"])
    mul = nt.nodes.new("ShaderNodeMath")
    mul.operation = 'MULTIPLY'
    mul.use_clamp = True
    nt.links.new(inv.outputs["Value"], mul.inputs[0])
    nt.links.new(mr.outputs["Result"], mul.inputs[1])
    ramp = nt.nodes.new("ShaderNodeValToRGB")
    els = ramp.color_ramp.elements
    els[0].color = (0.35, 0.03, 0.0, 1)
    els[1].position = 0.92
    els[1].color = (1.0, 0.85, 0.45, 1)
    e = els.new(0.5)
    e.color = (1.0, 0.36 + hue_shift, 0.03, 1)
    nt.links.new(mul.outputs["Value"], ramp.inputs["Fac"])
    em = nt.nodes.new("ShaderNodeEmission")
    nt.links.new(ramp.outputs["Color"], em.inputs["Color"])
    em.inputs["Strength"].default_value = strength
    al = nt.nodes.new("ShaderNodeMapRange")
    al.inputs["From Min"].default_value = 0.12
    al.inputs["From Max"].default_value = 0.6
    nt.links.new(mul.outputs["Value"], al.inputs["Value"])
    tr = nt.nodes.new("ShaderNodeBsdfTransparent")
    mix = nt.nodes.new("ShaderNodeMixShader")
    nt.links.new(al.outputs["Result"], mix.inputs["Fac"])
    nt.links.new(tr.outputs["BSDF"], mix.inputs[1])
    nt.links.new(em.outputs["Emission"], mix.inputs[2])
    nt.links.new(mix.outputs["Shader"], out.inputs["Surface"])
    m.blend_method = 'BLEND'
    return m


def tongue(name, length, radius, mat, seed):
    """Teardrop flame lick along +Z: round at the source (z 0), drawn out to a point at z = length, wavy."""
    prof = [(0.0, length)]
    n = 18
    for i in range(n - 1, 0, -1):
        u = i / n
        prof.append((radius * (u ** 0.18 if u < 0.15 else 1.0) * min(1.0, (1 - u) * 1.6) ** 1.2 * (0.5 + 0.5 * math.sin(min(u * 6, math.pi / 2))), u * length))
    prof.append((radius * 0.35, -radius * 0.25))
    prof.append((0.0, -radius * 0.45))
    o = L.lathe(name, prof, mat, segs=32, smooth=80)
    o.visible_shadow = False
    d = o.modifiers.new("Lick", 'DISPLACE')
    tex = L.bpy.data.textures.new(name + "_N", 'CLOUDS')
    tex.noise_scale = 0.35
    d.texture = tex
    d.texture_coords = 'GLOBAL'
    d.strength = radius * 0.9
    d.direction = 'X'
    return o


def flame(obj, scale, up_dir):
    """Burning rag: flame licks from the wick streaming up and back (up_dir), a hot core around the wad."""
    L.bpy.context.view_layer.update()
    tip = obj.matrix_world @ Vector(RAG_TIP)
    base = obj.matrix_world @ Vector((0, 0, 1.84))
    mats = [mat_flame("FlameA", 3.0), mat_flame("FlameB", 3.4, 0.12)]
    up = Vector(up_dir).normalized()
    side = up.cross(Vector((0, 0, 1))).normalized()
    # (offset along side, length, radius, lean toward side, start blend tip->base)
    licks = [(0.0, 0.95, 0.2, 0.0, 0.1), (0.1, 0.68, 0.15, 0.4, 0.5), (-0.09, 0.6, 0.14, -0.38, 0.6),
             (0.04, 0.42, 0.17, 0.15, 0.9), (-0.03, 0.78, 0.12, -0.12, 0.2)]
    for i, (off, ln, r, lean, blend) in enumerate(licks):
        t = tongue(f"Flame{i}", ln * scale, r * scale, mats[i % 2], i)
        start = tip.lerp(base, blend) + side * off * scale
        L.aim(t, start, (up + side * lean + Vector((0, 0, 0.3))).normalized(), roll=1.3 * i)
    g = L.lathe("FlameCore", [(0.0, 0.12), (0.08, 0.1), (0.12, 0.0), (0.08, -0.1), (0.0, -0.12)],
                L.mat_emit("FlameCore", (1.0, 0.55, 0.15), 3.0), segs=24)
    g.visible_shadow = False
    g.location = tip.lerp(base, 0.4)
    g.scale = (scale * 1.0,) * 3


def build():
    at_t = 0.3
    obj = L.throw_scene(bottle, scale=1.12, at_t=at_t, gap_t=0.1, half_len=0.95, tilt_deg=320.0, spin_deg=20.0)
    end = (-0.95, -0.95, 0.06)
    tan = L.quad_tangent(L.THROW_START, L.THROW_PEAK, end, at_t)
    flame(obj, 1.12, (0.35, 1.0, 0.0))
    return L.default_camera()


L.run("Molotov", build)
