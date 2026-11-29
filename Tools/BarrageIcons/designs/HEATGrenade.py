"""HEAT grenade (T_AB_HEATGrenade): Panzerwurfmine (L), grenade family, built 2026-11-29.
Shaped-charge AT hand mine: dark-yellow sheet-steel conical head with a flat nose cap, taper into a steel tube, wooden
handle and four spring-steel ribs carrying the cloth stabiliser fins (deployed, as in flight).
Layout (pbr_icon_lib.throw_scene) like StickGrenade: crosshair lower left, dashed throw arc, the mine tumbling.
Run: blender.exe -b --factory-startup --python designs/HEATGrenade.py -- <out_dir> [samples] [res]"""
import math, os, sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import pbr_icon_lib as L


def mat_cloth(name, color):
    m, nt, b = L.new_mat(name)
    n = L.noise(nt, 22.0, 8.0)
    ramp = nt.nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].color = (color[0] * 0.6, color[1] * 0.6, color[2] * 0.6, 1)
    ramp.color_ramp.elements[1].color = (*color, 1)
    nt.links.new(n.outputs["Fac"], ramp.inputs["Fac"])
    nt.links.new(ramp.outputs["Color"], b.inputs["Base Color"])
    b.inputs["Roughness"].default_value = 0.9
    L.bsdf_set(b, "Sheen Weight", 0.5)
    L.bump(nt, b, 0.12, 90.0)
    return m


def fin(name, mat, a, z0, z1, r_in, r_out0, r_out1):
    """Flat cloth panel in the plane at angle a: from the handle (r_in) out to a rib, z0 (rear) to z1 (front)."""
    c, s = math.cos(a), math.sin(a)
    pts = [(r_in, z0), (r_out0, z0 + 0.04), (r_out1, z1), (r_in, z1 + 0.08)]
    verts = [(r * c, r * s, z) for r, z in pts]
    me = L.bpy.data.meshes.new(name)
    me.from_pydata(verts, [], [(0, 1, 2, 3)])
    me.materials.append(mat)
    o = L.link(L.bpy.data.objects.new(name, me))
    sol = o.modifiers.new("Solid", 'SOLIDIFY')
    sol.thickness = 0.012
    sub = o.modifiers.new("Sub", 'SUBSURF')
    sub.levels = 2
    sub.subdivision_type = 'SIMPLE'
    # cloth sags a little between the ribs
    dsp = o.modifiers.new("Wave", 'DISPLACE')
    tex = L.bpy.data.textures.new(name + "_N", 'CLOUDS')
    tex.noise_scale = 0.25
    dsp.texture = tex
    dsp.strength = 0.03
    return o


def pwm(prefix, s):
    wood = L.mat_wood()
    yellow = L.mat_paint("OliveGrey", (0.085, 0.09, 0.07), 0.38, 0.55)
    cloth = mat_cloth("FinCloth", (0.2, 0.17, 0.1))
    parent = L.bpy.data.objects.new(prefix, None)
    L.link(parent)
    rh = 0.075
    parts = [
        L.lathe(prefix + "_Handle", [(0.0, 0.0), (rh * 0.96, 0.0), (rh, 0.03), (rh, 0.95), (0.0, 0.95)], wood),
        L.lathe(prefix + "_EndCap", [(0.0, -0.05), (rh * 1.15, -0.05), (rh * 1.18, -0.02), (rh * 1.18, 0.07), (0.0, 0.07)], L.MATS["steel"], smooth=60),
        L.lathe(prefix + "_Ferrule", [(rh * 1.0, 0.86), (rh * 1.2, 0.88), (rh * 1.2, 1.02), (0.0, 1.02)], L.MATS["steel"], smooth=60),
        # tube and cone: narrow at the handle, flaring out to the wide charge just behind the nose
        L.lathe(prefix + "_Body", [(0.0, 1.0), (0.1, 1.0), (0.1, 1.12), (0.13, 1.2), (0.2, 1.36), (0.28, 1.52), (0.32, 1.6),
                                   (0.33, 1.64), (0.33, 1.7), (0.31, 1.74), (0.0, 1.74)], yellow, smooth=35),
        # flat nose cap with a rolled seam
        L.lathe(prefix + "_Nose", [(0.0, 1.8), (0.2, 1.795), (0.27, 1.78), (0.31, 1.755), (0.335, 1.72), (0.338, 1.69), (0.0, 1.69)],
                L.MATS["black"], smooth=40),
        L.lathe(prefix + "_Seam", [(0.34, 1.715), (0.345, 1.7), (0.34, 1.685), (0.3, 1.685), (0.3, 1.715)], L.MATS["steel"], smooth=80),
        # red band = HL (shaped charge) marking
        L.lathe(prefix + "_Band", [(0.302, 1.56), (0.272, 1.5), (0.25, 1.5), (0.28, 1.56)], L.MATS["red"], smooth=80),
    ]
    # four ribs + cloth fins, spread like an umbrella around the handle
    rib = L.MATS["steel"]
    for i in range(4):
        a = math.radians(45 + 90 * i)
        parts.append(fin(f"{prefix}_Fin{i}", cloth, a, 0.12, 0.82, rh * 0.9, 0.34, 0.12))
        c, si = math.cos(a), math.sin(a)
        r0, z0, r1, z1 = 0.34, 0.16, 0.1, 0.86
        mid = ((r0 + r1) / 2 * c, (r0 + r1) / 2 * si, (z0 + z1) / 2)
        ln = math.hypot(r0 - r1, z1 - z0)
        b = L.lathe(f"{prefix}_Rib{i}", [(0.0, ln / 2), (0.012, ln / 2), (0.012, -ln / 2), (0.0, -ln / 2)], rib, segs=12)
        L.aim(b, mid, ((r1 - r0) * c, (r1 - r0) * si, z1 - z0))
        parts.append(b)
    for p in parts:
        p.parent = parent
    parent.scale = (s, s, s)
    return parent


def build():
    L.throw_scene(pwm, scale=1.15, at_t=0.26, gap_t=0.09, half_len=0.9, tilt_deg=30.0, spin_deg=20.0)
    return L.default_camera()


L.run("HEATGrenade", build)
