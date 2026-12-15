"""Six Soviet recon plane concepts (round v01). Each build() returns (centre_parts, mirrored_right_parts)."""
from mathutils import Vector

import recon_kit as R
from recon_kit import Part

W, RED, STEEL, DARK, GLASS = 'rus_white', 'rus_red', 'rus_steel', 'dark', 'glass'


def _stars_wing(m, x, y, z, r):
    R.star(m, (x, y, z), (0, 0, 1), r, up=(1, 0, 0))


# ---------------------------------------------------------------------------------------------- A Pe-2R
def a_pe2r():
    c, m = Part(), Part()
    R.body(c, W, [(6.2, 0), (6.0, 0.42), (5.2, 0.68), (3.5, 0.74), (0, 0.7), (-3, 0.5), (-6, 0.2), (-6.4, 0)],
           sz=1.12)
    R.body(c, GLASS, [(6.25, 0), (6.04, 0.45), (5.25, 0.7)], sz=1.12)                  # glazed nose
    R.body(c, GLASS, [(3.4, 0), (3.1, 0.38), (1.6, 0.42), (0.6, 0.3), (0.3, 0)], centre=(0, 0, 0.62), sz=0.75)
    R.body(c, STEEL, [(0.2, 0), (0.0, 0.32), (-1.9, 0.32), (-2.1, 0)], centre=(0, 0, -0.7), sz=0.6)  # camera bay
    for x in (-0.4, -1.3):
        R.body(c, 'lens', [(x + 0.18, 0), (x + 0.12, 0.16), (x - 0.12, 0.16), (x - 0.18, 0)], centre=(0, 0, -0.86),
               sz=0.5)
    R.wing(m, W, [(1.6, 0.5, -0.15, 3.2, 2), (1.2, 3.0, 0.0, 2.6, 1), (0.3, 8.6, 0.3, 1.2, -1)])
    R.body(m, W, [(3.2, 0), (3.0, 0.48), (2.5, 0.6), (0, 0.55), (-1.8, 0.2), (-2.2, 0)], centre=(0, 2.9, -0.1))
    R.body(m, RED, [(3.25, 0.0), (3.05, 0.5), (2.75, 0.6)], centre=(0, 2.9, -0.1))
    R.prop(m, (3.3, 2.9, -0.1), 1.45, blades=3)
    R.body(m, STEEL, [(1.6, 0), (1.3, 0.22), (-0.8, 0.22), (-1.2, 0)], centre=(0, 1.55, -0.55))     # drop tank
    R.wing(m, W, [(-4.9, 0.3, 0.4, 1.6, 0), (-5.25, 3.1, 0.5, 1.0, 0)], thick=0.09)
    R.fin(m, RED, [(-4.75, -0.35, 1.5), (-5.35, 1.45, 0.8)], y=3.1)
    R.star(m, (-5.0, 3.19, 0.45), (0, 1, 0), 0.42)
    _stars_wing(m, -0.1, 6.6, 0.42, 0.55)
    return c, m


# ---------------------------------------------------------------------------------------------- B Kukuruznik
def b_po2(prop_part=None):
    c, m = Part(), Part()
    R.body(c, RED, [(2.4, 0), (2.3, 0.44), (1.8, 0.52), (-1.0, 0.46), (-5.5, 0.12), (-5.8, 0)], seg=8, sz=1.25)
    R.body(c, STEEL, [(2.55, 0), (2.5, 0.5), (2.15, 0.56), (1.9, 0.52)], seg=18)
    for k in range(5):                                                       # radial cylinders
        import math
        a = 2 * math.pi * k / 5
        c.box(Vector((2.3, 0.58 * math.cos(a), 0.58 * math.sin(a))), (0.22, 0.16, 0.16), STEEL)
    if prop_part is None:
        R.prop(c, (2.65, 0, 0), 1.4, blades=2, hub=0.12)
    else:
        R.prop(prop_part, (2.65, 0, 0), 1.25, blades=2, hub=0.12, spin=False)
    for x in (0.25, -1.05):                                                 # two open cockpits
        c.box(Vector((x, 0, 0.6)), (0.75, 0.62, 0.12), DARK)
        c.box(Vector((x + 0.45, 0, 0.76)), (0.05, 0.5, 0.22), GLASS)
    c.box(Vector((-1.1, 0.0, 0.92)), (0.18, 0.12, 0.28), STEEL)                 # observer's camera / binocular post
    R.wing(m, W, [(1.0, 0.0, 1.4, 1.65, 0), (0.85, 5.7, 1.5, 1.6, 0)], thick=0.1)
    R.wing(m, W, [(0.85, 0.45, -0.38, 1.5, 0), (0.7, 5.3, -0.18, 1.45, 0)], thick=0.1)
    for x in (0.6, -0.5):
        m.box(Vector((x, 3.6, 0.6)), (0.07, 0.07, 1.85), STEEL)
        m.box(Vector((x + 0.1, 0.55, 0.95)), (0.06, 0.06, 0.9), STEEL)
    for y in (2.2, 4.0):                                                    # flare tubes under the lower wing
        R.body(m, STEEL, [(0.3, 0), (0.25, 0.09), (-0.6, 0.09), (-0.6, 0)], centre=(0, y, -0.55), seg=10)
    R.wing(m, W, [(-4.85, 0.1, 0.25, 1.1, 0), (-5.1, 1.9, 0.25, 0.8, 0)], thick=0.08)
    R.gear(m, 1.25, 0.9, -0.35, -1.45, r=0.32)
    R.star(m, (-1.6, 0.52, 0.3), (0, 1, 0), 0.38)
    _stars_wing(m, 0.15, 4.4, 1.55, 0.5)
    R.fin(c, W, [(-4.8, 0.2, 1.2), (-5.35, 1.35, 0.6)], thick=0.08)
    return c, m


# ---------------------------------------------------------------------------------------------- C Vertushka
def c_autogyro():
    c, m = Part(), Part()
    R.body(c, W, [(2.6, 0), (2.4, 0.56), (1.6, 0.66), (-1.0, 0.56), (-5.0, 0.16), (-5.3, 0)], sz=1.15)
    R.body(c, RED, [(2.7, 0), (2.62, 0.5), (2.3, 0.6)], seg=20)
    R.prop(c, (2.8, 0, 0), 1.35, blades=3, hub=0.14)
    for x in (0.9, -0.6):
        R.body(c, GLASS, [(x + 0.55, 0), (x + 0.4, 0.3), (x - 0.4, 0.3), (x - 0.5, 0)], centre=(0, 0, 0.66), sz=0.7)
    hub = Vector((0.25, 0, 2.35))
    for (x, y) in ((1.0, 0.35), (1.0, -0.35), (-0.5, 0.0)):                  # rotor pylon tripod
        a, b = Vector((x, y, 0.55)), hub
        d = b - a
        c.box((a + b) / 2, (0.08, 0.08, d.length), STEEL, rot=d.to_track_quat('Z', 'Y').to_matrix().to_4x4())
    R.prop(c, hub, 7.4, blades=3, hub=0.22, axis='Z')
    R.fin(c, RED, [(-4.6, 0.2, 1.3), (-5.2, 1.6, 0.8)], thick=0.08)
    c.box(Vector((-2.2, 0, -0.62)), (0.9, 0.42, 0.25), STEEL)                  # under-belly camera box
    R.wing(m, W, [(0.7, 0.5, -0.25, 1.7, 2), (0.4, 3.0, 0.1, 1.2, 0), (0.25, 3.9, 0.6, 0.9, 0)], thick=0.1)
    R.wing(m, W, [(-4.6, 0.1, 0.2, 1.0, 0), (-4.85, 1.7, 0.2, 0.7, 0)], thick=0.08)
    R.fin(m, RED, [(-4.6, 0.0, 0.7), (-4.8, 0.65, 0.5)], thick=0.08, y=1.7)
    R.gear(m, 0.9, 1.3, -0.3, -1.6, r=0.34)
    R.star(m, (-3.0, 0.4, 0.1), (0, 1, 0), 0.3)
    _stars_wing(m, -0.25, 2.3, 0.15, 0.42)
    return c, m


# ---------------------------------------------------------------------------------------------- D Rama
def d_rama():
    c, m = Part(), Part()
    R.body(c, W, [(3.6, 0), (3.4, 0.55), (2.6, 0.85), (0, 0.8), (-2.4, 0.45), (-2.8, 0)], sz=1.05)
    R.body(c, GLASS, [(3.66, 0), (3.46, 0.58), (2.6, 0.87), (1.4, 0.86)], sz=1.07)      # glasshouse nose
    for x in (3.05, 2.4, 1.8):                                                       # frames
        R.body(c, DARK, [(x + 0.03, 0.88), (x - 0.03, 0.88)], sz=1.08)
    R.body(c, GLASS, [(-2.2, 0.44), (-2.7, 0.2), (-2.95, 0)], sz=1.0)                 # tail gun cone
    c.box(Vector((-0.8, 0, -0.82)), (1.0, 0.5, 0.2), STEEL)
    R.wing(m, W, [(1.5, 0.5, 0.0, 2.6, 2), (1.35, 2.6, 0.05, 2.5, 1), (0.25, 9.0, 0.5, 1.1, -1)])
    R.body(m, W, [(2.8, 0), (2.6, 0.45), (1.8, 0.56), (0, 0.46), (-3, 0.26), (-6.9, 0.18), (-7.2, 0)],
           centre=(0, 2.6, 0.0))
    R.body(m, RED, [(2.85, 0), (2.65, 0.47), (2.35, 0.56)], centre=(0, 2.6, 0.0))
    R.prop(m, (2.9, 2.6, 0.0), 1.35, blades=3)
    R.wing(m, W, [(-6.0, 0.0, 0.55, 1.25, 0), (-6.0, 2.75, 0.55, 1.25, 0)], thick=0.09)
    R.fin(m, RED, [(-5.9, 0.05, 1.6), (-6.5, 1.55, 0.9)], y=2.6)
    R.star(m, (-6.1, 2.69, 0.75), (0, 1, 0), 0.38)
    _stars_wing(m, 0.0, 6.6, 0.55, 0.55)
    return c, m


# ---------------------------------------------------------------------------------------------- E Zhar-Ptitsa
def e_wing():
    c, m = Part(), Part()
    R.body(c, W, [(3.4, 0), (3.1, 0.48), (2.0, 0.68), (0, 0.64), (-2.2, 0.3), (-2.6, 0)], centre=(0, 0, 0.3))
    R.body(c, GLASS, [(2.4, 0), (2.15, 0.34), (0.9, 0.38), (0.2, 0)], centre=(0, 0, 0.82), sz=0.8)
    R.body(c, GLASS, [(-2.1, 0.32), (-2.55, 0.15), (-2.75, 0)], centre=(0, 0, 0.3))
    R.body(c, 'lens', [(1.2, 0), (1.05, 0.22), (0.45, 0.22), (0.3, 0)], centre=(0, 0, -0.3), sz=0.6)
    R.wing(m, W, [(2.7, 0.0, 0.0, 5.4, 0), (2.3, 1.5, 0.0, 4.7, 0), (-1.2, 10.2, 0.95, 1.5, -3)], thick=0.16)
    R.body(m, W, [(3.6, 0), (3.4, 0.48), (2.6, 0.58), (0, 0.44), (-1.2, 0)], centre=(0, 2.7, 0.1))
    R.body(m, RED, [(3.65, 0), (3.45, 0.5), (3.1, 0.58)], centre=(0, 2.7, 0.1))
    R.prop(m, (3.7, 2.7, 0.1), 1.4, blades=3)
    R.fin(m, RED, [(-0.7, 0.4, 1.8), (-1.35, 2.0, 1.0)], thick=0.09, y=10.0)
    R.fin(m, RED, [(-0.75, 0.95, 1.6), (-1.0, 0.25, 1.3)], thick=0.09, y=10.0)
    R.star(m, (-1.3, 10.06, 1.35), (0, 1, 0), 0.36)
    _stars_wing(m, 0.6, 6.4, 0.95, 0.65)
    return c, m


# ---------------------------------------------------------------------------------------------- F Glaz
def f_glaz():
    c, m = Part(), Part()
    R.body(c, W, [(5.0, 0), (4.7, 0.34), (3.5, 0.54), (0, 0.5), (-3, 0.32), (-6.5, 0.12), (-6.8, 0)], sz=1.05)
    R.body(c, RED, [(5.05, 0), (4.8, 0.32), (4.3, 0.44)])
    R.body(c, GLASS, [(3.9, 0), (3.6, 0.3), (2.7, 0.32), (2.2, 0)], centre=(0, 0, 0.42), sz=0.65)
    R.body(c, STEEL, [(0.8, 0), (0.5, 0.36), (-1.2, 0.44), (-2.4, 0.4), (-2.7, 0.34)], centre=(0, 0, 1.05))
    R.body(c, 'glow', [(-2.7, 0.34), (-2.78, 0.2), (-2.8, 0)], centre=(0, 0, 1.05))
    for k, (x, y) in enumerate(((-0.4, 0.0), (-0.8, 0.18), (-1.0, -0.16))):           # caged crystals on top
        c.crystal(Vector((x, y, 1.38)), (0.2 * (k - 1), 0.1 * (1 - k), 1), 0.85 - 0.15 * k, 0.17)
    for x in (-0.1, -0.7, -1.3):
        R.body(c, DARK, [(x + 0.03, 0.47), (x - 0.03, 0.47)], centre=(0, 0, 1.05))
    c.box(Vector((-0.8, 0, 0.62)), (1.4, 0.12, 0.3), STEEL)                          # pylon
    R.body(c, STEEL, [(2.9, 0.48), (2.9, 0.56), (2.2, 0.56), (2.2, 0.48)], centre=(0, 0, 0), sz=1.05)
    q =Part().lathe([(0.0, 0.42), (-0.2, 0.36), (-0.36, 0.2), (-0.42, 0.0)], 'lens', seg=24, axis='Z',
                     centre=(2.55, 0, -0.3))
    c.merge(q)
    R.fin(c, RED, [(-5.4, 0.3, 1.5), (-6.2, 2.0, 0.9)], thick=0.08)
    R.wing(m, W, [(1.0, 0.4, 0.3, 2.0, 1), (0.6, 4.0, 0.45, 1.6, 0), (-0.1, 12.0, 1.1, 0.65, -1)], thick=0.11)
    R.wing(m, W, [(-5.95, 0.0, 2.0, 1.0, 0), (-6.3, 2.7, 2.05, 0.6, 0)], thick=0.08)
    R.body(m, STEEL, [(0.0, 0), (-0.1, 0.12), (-0.7, 0.12), (-0.8, 0)], centre=(0, 12.0, 1.1))
    R.body(m, 'glow_soft', [(-0.78, 0.1), (-0.82, 0.0)], centre=(0, 12.0, 1.1))
    R.star(m, (-1.0, 0.5, 0.0), (0, 1, 0), 0.32)
    _stars_wing(m, 0.0, 8.8, 0.95, 0.5)
    return c, m


DESIGNS = {
    'A': dict(fn=a_pe2r, name='Razvedchik', sub='Pe-2R fast camera plane', span=17.2,
              text=['A Pe-2 dive bomber turned into a photo plane: glazed nose, belly camera bay with two lenses.',
                    'Drop tanks under the wing roots for range; twin red fins, three-blade props.',
                    'Role idea: fast pass over a target, reveals a long strip of fog, too fast for most flak.']),
    'B': dict(fn=b_po2, name='Kukuruznik', sub='Po-2 night spotter biplane', span=11.4,
              text=['A slow canvas biplane: two open cockpits, an observer with a camera post, fixed wheels.',
                    'Flare tubes under the lower wing light up the ground it flies over.',
                    'Role idea: cheap, loiters in a slow circle, quiet; easy to shoot down.']),
    'C': dict(fn=c_autogyro, name='Vertushka', sub='A-7 style autogyro', span=14.8,
              text=['Kamov-style autogyro: free-spinning 3-blade rotor on a tripod, nose prop, stub wings.',
                    'Tandem glazed cockpits; a camera box under the belly.',
                    'Role idea: hovers almost in place over one spot, small vision circle that stays.']),
    'D': dict(fn=d_rama, name='Rama', sub='twin-boom glass gondola', span=18.0,
              text=['A twin-boom spotter: fully glazed gondola between two engine booms ("the frame").',
                    'Tail gun cone at the back of the gondola; red fins on the booms.',
                    'Role idea: medium speed, wide view to every side, guides artillery onto what it sees.']),
    'E': dict(fn=e_wing, name='Zhar-Ptitsa', sub='K-12 style tailless flying wing', span=20.4,
              text=['A Kalinin-style flying wing with fins at the wingtips and a raised glass cockpit.',
                    'Two tractor engines in the wing, tail gun cone, camera blister in the belly.',
                    'Role idea: odd silhouette that reads at once; long range, long straight passes.']),
    'F': dict(fn=f_glaz, name='Glaz', sub='Radixite high-altitude eye', span=24.0,
              text=['Long glider wings and a slim body; a radixite pusher jet rides on a dorsal pylon.',
                    'Caged radixite crystals on the jet, a green crystal lens "eye" under the nose.',
                    'Role idea: flies very high, hard to hit, sees a huge circle for a short time.']),
}
