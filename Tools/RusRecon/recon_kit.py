"""Soviet recon plane concepts: procedural airframes in Blender, reusing the RadixiteVTOL kit (scene, sun, sand,
materials, lathe Part, cameras). Plane space: x forward, y span (+y = right wing), z up, metres.
Only runs inside Blender."""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', '..', 'RadixiteVTOL', 'Tools'))

import bmesh  # noqa: E402
import bpy  # noqa: E402
from mathutils import Matrix, Vector  # noqa: E402

import vtol_kit as K  # noqa: E402
from vtol_kit import Part  # noqa: E402,F401


def _extra_mats():
    def flat(name, col, rough, metal=0.0):
        m = bpy.data.materials.new('RC_' + name)
        m.use_nodes = True
        p = m.node_tree.nodes['Principled BSDF']
        p.inputs['Base Color'].default_value = (*col, 1)
        p.inputs['Roughness'].default_value = rough
        p.inputs['Metallic'].default_value = metal
        K._MC[name] = m
        return p
    p = flat('glass', (0.05, 0.07, 0.08), 0.05, 0.3)
    p.inputs['Coat Weight'].default_value = 1.0
    flat('star', (0.55, 0.02, 0.015), 0.5)
    flat('star_rim', (0.75, 0.72, 0.66), 0.5)
    flat('tyre', (0.02, 0.02, 0.02), 0.8)
    flat('canvas', (0.42, 0.40, 0.33), 0.9)
    lens = flat('lens', (0.02, 0.06, 0.02), 0.02, 0.0)
    lens.inputs['Emission Color'].default_value = (*K.GLOW, 1)
    lens.inputs['Emission Strength'].default_value = 3.0
    lens.inputs['Coat Weight'].default_value = 1.0
    m = bpy.data.materials.new('RC_blur')     # spinning prop / rotor disc
    m.use_nodes = True
    nt = m.node_tree
    nt.nodes.clear()
    out = nt.nodes.new('ShaderNodeOutputMaterial')
    mix = nt.nodes.new('ShaderNodeMixShader')
    mix.inputs[0].default_value = 0.07
    tr = nt.nodes.new('ShaderNodeBsdfTransparent')
    d = nt.nodes.new('ShaderNodeBsdfDiffuse')
    d.inputs['Color'].default_value = (0.03, 0.03, 0.03, 1)
    nt.links.new(tr.outputs[0], mix.inputs[1])
    nt.links.new(d.outputs[0], mix.inputs[2])
    nt.links.new(mix.outputs[0], out.inputs[0])
    m.blend_method = 'BLEND'
    K._MC['blur'] = m


def _panel(name, base):
    """Wrap a kit noise material with dark panel lines + rivet-ish seams (brick texture in object space)."""
    m = K.mat(base)
    nt = m.node_tree
    p = nt.nodes['Principled BSDF']
    src = p.inputs['Base Color'].links[0].from_socket
    tc = nt.nodes.new('ShaderNodeTexCoord')
    br = nt.nodes.new('ShaderNodeTexBrick')
    br.inputs['Scale'].default_value = 0.32
    br.inputs['Mortar Size'].default_value = 0.006
    br.inputs['Color1'].default_value = (1, 1, 1, 1)
    br.inputs['Color2'].default_value = (0.93, 0.93, 0.92, 1)
    br.inputs['Mortar'].default_value = (0.62, 0.60, 0.56, 1)
    nt.links.new(tc.outputs['Object'], br.inputs['Vector'])
    mx = nt.nodes.new('ShaderNodeMixRGB')
    mx.blend_type = 'MULTIPLY'
    mx.inputs[0].default_value = 1.0
    nt.links.new(src, mx.inputs[1])
    nt.links.new(br.outputs['Color'], mx.inputs[2])
    nt.links.new(mx.outputs[0], p.inputs['Base Color'])
    K._MC[name] = m


def reset():
    K._MC.clear()
    K.reset()
    _extra_mats()
    for n in ('rus_white', 'rus_red'):
        _panel(n, n)


# ------------------------------------------------------------------------------------------------ shapes
def foil(n=10, thick=0.12):
    """Closed airfoil loop [(u, v)], u = 0 at the leading edge .. 1 at the trailing edge, v = thickness / chord."""
    up, lo = [], []
    for i in range(n + 1):
        t = (i / n) ** 1.6
        h = thick * 5 * (0.2969 * math.sqrt(t) - 0.126 * t - 0.3516 * t * t + 0.2843 * t ** 3 - 0.1036 * t ** 4)
        up.append((t, h))
        lo.append((t, -h * 0.75))
    return up + list(reversed(lo))[1:-1]


def loft(p, sections, matname, cap=True):
    """sections: list of equal-length closed loops of 3D points."""
    bm = p.bm
    mi = p._mi(matname)
    rings = [[bm.verts.new(v) for v in s] for s in sections]
    n = len(sections[0])
    for r0, r1 in zip(rings[:-1], rings[1:]):
        for k in range(n):
            f = bm.faces.new((r0[k], r0[(k + 1) % n], r1[(k + 1) % n], r1[k]))
            f.material_index = mi
            f.smooth = True
    if cap:
        for r, rev in ((rings[0], True), (rings[-1], False)):
            try:
                f = bm.faces.new(list(reversed(r)) if rev else r)
                f.material_index = mi
            except ValueError:
                pass
    return p


def wing(p, matname, stations, thick=0.12):
    """Horizontal surface. stations: [(x_le, y, z, chord, twist_deg)], leading edge at x_le, trailing edge aft."""
    lp = foil(thick=thick)
    secs = []
    for (x, y, z, c, tw) in stations:
        a = math.radians(tw)
        secs.append([(x - u * c * math.cos(a), y, z + v * c + u * c * math.sin(a)) for (u, v) in lp])
    return loft(p, secs, matname)


def fin(p, matname, stations, thick=0.10, y=0.0):
    """Vertical surface. stations: [(x_le, z, chord)]."""
    lp = foil(thick=thick)
    secs = [[(x - u * c, y + v * c, z) for (u, v) in lp] for (x, z, c) in stations]
    return loft(p, secs, matname)


def body(p, matname, prof, seg=24, centre=(0, 0, 0), sz=1.0):
    """Fuselage [(x, r)] about x; sz squashes/stretches the section in z."""
    q = Part().lathe(prof, matname, seg=seg, axis='X')
    q.bm.transform(Matrix.Diagonal((1, 1, sz, 1)))
    q.bm.transform(Matrix.Translation(centre))
    return p.merge(q)


def prop(p, centre, radius, blades=3, hub=0.18, spin=True, axis='X'):
    """Spinner + blades + a faint blur disc. axis 'X' = tractor/pusher, 'Z' = rotor."""
    c = Vector(centre)
    q = Part()
    if axis == 'X':
        q.lathe([(0.0, hub), (0.25, hub * 0.8), (0.42, 0.0)], 'rus_red', seg=16, axis='X')
        for k in range(blades):
            a = 2 * math.pi * k / blades + 0.3
            r = Matrix.Rotation(a, 4, 'X') @ Matrix.Rotation(math.radians(18), 4, 'Z')
            q.box(Vector((0.02, 0, 0)) + (r @ Vector((0, 0, radius * 0.5))), (0.05, 0.16, radius),
                  'dark', rot=Matrix.Rotation(a, 4, 'X') @ Matrix.Rotation(math.radians(25), 4, 'Z'))
        if spin:
            q.lathe([(0.0, 0.0), (0.0, radius)], 'blur', seg=40, axis='X', cap0=False, cap1=False)
    else:
        q.lathe([(-0.15, hub), (0.15, hub), (0.3, 0.0)], 'rus_steel', seg=16, axis='Z')
        for k in range(blades):
            a = 2 * math.pi * k / blades
            q.box(Matrix.Rotation(a, 4, 'Z') @ Vector((radius * 0.5, 0, 0.05)), (radius, 0.24, 0.035), 'dark',
                  rot=Matrix.Rotation(a, 4, 'Z'))
        if spin:
            q.lathe([(0.06, 0.0), (0.06, radius)], 'blur', seg=48, axis='Z', cap0=False, cap1=False)
    q.bm.transform(Matrix.Translation(c))
    return p.merge(q)


def star(p, centre, normal, radius, up=(0, 0, 1)):
    """Red star with a pale rim, flat, facing `normal`."""
    n = Vector(normal).normalized()
    u = Vector(up)
    u = (u - n * u.dot(n)).normalized()
    w = n.cross(u)
    for rad, mname, off in ((radius * 1.18, 'star_rim', 0.012), (radius, 'star', 0.022)):
        q = Part()
        mi = q._mi(mname)
        pts = []
        for k in range(10):
            a = math.pi / 2 + k * math.pi / 5
            r = rad if k % 2 == 0 else rad * 0.4
            pts.append(Vector(centre) + n * off + u * (r * math.sin(a)) + w * (r * math.cos(a)))
        cv = q.bm.verts.new(Vector(centre) + n * off)
        vs = [q.bm.verts.new(v) for v in pts]
        for k in range(10):
            f = q.bm.faces.new((cv, vs[k], vs[(k + 1) % 10]))
            f.material_index = mi
        p.merge(q)
    return p


def gear(p, x, y, z_top, z_ground, r=0.32):
    p.box(Vector((x, y, (z_top + z_ground + r) / 2)), (0.09, 0.09, z_top - z_ground - r), 'rus_steel')
    q = Part().lathe([(-0.09, r), (0.09, r)], 'tyre', seg=20, axis='Y', centre=(x, y, z_ground + r))
    return p.merge(q)


def build(name, parts, mirror):
    return K.build_object(name, parts, mirror=mirror)


# ------------------------------------------------------------------------------------------------ render
def scene(ground_z):
    K.world_and_sun()
    return K.sand_ground(ground_z, size=900)


def render(path, cam, res, samples):
    K.render(path, cam, res=res, samples=samples)
