"""The living things of Ger_Velbert: meshes with their motion baked into UV channels.
    D:/Blender/BlenderSoftware/4.0/blender.exe -b --factory-startup --python generate.py [-- Name,Name]
Out: V:/RR_Velbert/living/fbx/SM_VEL_LIV_*.FBX (+ _LOD1/_LOD2), test/<name>.npz for preview.py and pose.py, blender/living/VelbertLiving.blend, fbx/info.json.
Pivot: foot of standing things, attachment of hanging ones, rail top for the train. Show side -X (south), +Y is west."""
import json
import math
import os
import random
import sys

import bpy
import numpy as np
from mathutils import Matrix, Vector

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import motion as M                                                                             # noqa: E402
from meshlib import CLOTH, LAYERS, LIGHT, OWN, SOLID, Mesh, at, atlas, rot                                  # noqa: E402

HOME = os.environ.get("VEL_LIV_OUT", "V:/RR_Velbert/living/")      # a trial goes to living/r7/
PRE = "SM_VEL_LIV_"
ALL = []


def kind(lods=(0.5, 0.22)):
    def note(f):
        ALL.append((f, lods))
        return f
    return note


def new(name, seed):
    return Mesh(PRE + name, seed)


def flame(b, foot, height, width, seed, cycles=22):
    """A tongue of fire: crossed light cards that lick upwards; for small fires seen from 30 m."""
    rng, state = random.Random(seed), b.keep()
    b.slot = LIGHT
    b.light(M.FIRE, rng.uniform(0, 6))
    for k in range(3):
        a = math.pi * k / 3 + rng.uniform(-.2, .2)
        d, h, ph = Vector((math.cos(a), math.sin(a), 0)), height * rng.uniform(0.7, 1.1), rng.uniform(0, 6.2)
        b.move(M.FLAG, foot, (-d.y + 0.2, d.x, 0.25), width * 0.55, cycles + 2 * k, ph)
        b.sheet(6, 2, lambda r, c: Vector(foot) + d * (c - .5) * width * 1.5 + Vector((0, 0, h * 1.25 * (1 - r) - h * .08)), lambda r, c: (1 - r) ** 1.4, "flame", slot=LIGHT)
    b.back(state)


# ---- the lie: the train -------------------------------------------------------------------------------------------------------------
def wheels(b, xs, radius=24, gauge=100, wreck=False, spokes=True):
    for n, x in enumerate(xs):
        if wreck and n == 0:
            continue
        b.move(M.WHEEL, (x, 0, radius), (0, -1, 0), radius, 1)
        b.tube([(x, -gauge * .62, radius), (x, gauge * .62, radius)], 4, 6, "steel")
        for side in (-1, 1):
            y = side * gauge * .5
            f = rot(90, "X")
            b.drum((x, y - side * 5, radius), (x, y + side * 5, radius), [(radius * 1.12, 0), (radius * 1.12, 2), (radius, 3), (radius * .97, 10), (radius * .78, 10.2)], 14, "steel", None, "iron")
            if spokes:
                b.spokes((x, y + side * 5, radius), radius * .8, 6, 5, 4, "steel", f)
            b.drum((x, y + side * 4, radius), (x, y + side * 12, radius), [(8, 0), (7, 8)], 8, "steel", cap="steel")
        b.still()


def frame(b, length, wreck=False):
    for y in (-64, 64):
        b.box((0, y, 46), (length, 9, 16), "iron", rot(4 if wreck and y > 0 else 0, "Z"))
    for x in (-length / 2, length / 2):
        b.box((x, 0, 46), (10, 152, 20), "timber")
        for y in (-40, 40):
            b.drum((x, y, 46), (x + math.copysign(16, x), y, 46), [(4, 0), (4, 11), (12, 11.5), (12, 15)], 10, "steel", cap="steel")
        b.box((x + math.copysign(12, x), 0, 40), (20, 8, 6), "steel")
    for x in (-length * .3, length * .3):
        for y in (-64, 64):
            b.box((x, y, 30), (22, 12, 20), "steel")
            b.box((x, y * 1.05, 42), (44, 6, 7), "iron", rot(5, "Y"))


def engine(wreck=False):
    """A field-railway diesel dressed up as a big shunter: plywood boiler, stovepipe stack, one real lamp. +X is forward."""
    b = new("TrainEngine" + ("Wreck" if wreck else ""), 11)
    frame(b, 320, wreck)
    wheels(b, (-92, 0, 92), 27, wreck=wreck)
    for side in (-1, 1):                                                                         # coupling rods: they go round without turning; as an eccentric orbit of one pin
        b.move(M.WHEEL, (0, 0, 27), (0, -1, 0), 27, 1)
        b.box((0, side * 66, 39), (10, 5, 10), "steel")
        b.still()
    b.box((0, 0, 58), (316, 150, 7), "newboards")
    b.push(at(38, 0, 112) @ rot(-7 if wreck else 0, "X"))
    b.drum((-70, 0, 0), (118, 0, 0), [(47, 0), (48, 4), (48, 60), (50, 61), (50, 66), (48, 67), (48, 126), (50, 127), (50, 132), (48, 133), (48, 182), (40, 188)], 18, "iron", cap="iron", floor="boards")
    b.box((117, 0, 0), (5, 34, 34), "steel")
    b.torus((121, 0, 0), 15, 2.2, "steel", rot(90, "Y"), 12, 5)
    for k in range(3):                                                                           # the dummy: laths show where a panel is gone
        b.box((-30 + 44 * k, -48.5, 6), (5, 3, 60), "newboards", bevel=0)
    if not wreck:
        b.tube([(82, 0, 44), (82, 0, 74), (82, 0, 78), (82, 0, 104)], [14, 13, 18, 19], 12, "iron", caps=False)
        b.lathe([(19, 104), (21, 106), (21, 111), (15, 111)], 12, "steel", (82, 0, 0), cap="felt")
    b.lathe([(16, 42), (16, 58), (12, 66), (3, 70)], 12, "steel", (22, 0, 0))
    b.pop()
    lean = rot(9 if wreck else 0, "X")
    b.push(at(-95, 0, 62) @ lean)                                                                # cab: boards and tin
    for x, y, sx, sy in ((-54, 0, 6, 144), (54, 0, 6, 144)):
        b.box((x, y, 40), (sx, sy, 80), "boards")
        for yy in (-66, 0, 66):
            b.box((x, yy, 110), (7, 9, 62), "timber")
    for side in (-1, 1):
        b.box((0, side * 70, 40), (106, 5, 80), "iron")
        b.box((-49, side * 70, 110), (8, 7, 62), "timber")
        b.box((49, side * 70, 110), (8, 7, 62), "timber")
    for k in range(6):
        a, c = math.radians(-62 + 25 * k), math.radians(-62 + 25 * (k + 1))
        if wreck and k == 1:
            continue
        b.beam((0, 86 * math.sin(a), 90 + 86 * math.cos(a) * .62), (0, 86 * math.sin(c), 90 + 86 * math.cos(c) * .62), 128, 4, "felt" if k % 2 else "iron", 0)
    b.box((20, 30, 34), (44, 40, 60), "steel")                                                   # the small motor inside
    b.pop()
    b.push(at(150, 0, 152))                                                                      # headlamp
    b.box((0, 0, -9), (16, 22, 8), "steel")
    b.drum((-10, 0, 6), (12, 0, 6), [(8, 0), (15, 6), (16, 22)], 12, "enamel", floor="steel")
    b.light(M.BULB, 1.0)
    b.drum((9, 0, 6), (11, 0, 6), [(14.5, 0), (13, 2)], 12, "lens", cap="lens")
    b.light()
    b.pop()
    b.turn(M.SWING, (-155, -50, 118), (0, 1, 0), 13, 17, 0.7)                                     # tail lantern
    b.rope((-155, -50, 118), (-155, -50, 104), 0, 1.0, "wire", None, 2, 4)
    b.lathe([(6, 84), (7, 87), (5, 99), (2, 104)], 8, "steel", (-155, -50, 0), floor="steel")
    b.light(M.BULB, 2.0)
    b.lathe([(6.2, 88), (5.6, 96)], 8, "bulb", (-155, -50, 0))
    b.light()
    b.still()
    if not wreck:
        b.move(M.FLAG, (-95, 74, 145), (0.2, 1, 0.1), 16, 19, 0.4)                                # the cab's canvas side, loose
        b.sheet(6, 5, lambda r, c: (-145 + 96 * c, 76 + 3 * math.sin(c * 8), 172 - 88 * r), lambda r, c: r ** 1.2 * (.6 + .4 * c), "tarp", (.1, .9), (.0, 1.0))
        b.still()
    else:
        flameless_scrap(b, 5)
    return b


def flameless_scrap(b, seed):
    """Bent tin and splintered laths thrown over a wreck."""
    rng = random.Random(seed)
    for k in range(11):
        b.box((rng.uniform(-150, 150), rng.uniform(-80, 80), rng.uniform(56, 82)), (rng.uniform(40, 110), rng.uniform(4, 22), rng.uniform(2, 5)), rng.choice(("iron", "newboards", "boards", "steel")),
              rot(rng.uniform(0, 180), "Z") @ rot(rng.uniform(-28, 28), "Y"))


def ladle(wreck=False):
    """'Slag ladle': a tin funnel with a sheet of painted glass on top and lamps under it, so that aircraft see liquid iron go round."""
    b = new("TrainLadle" + ("Wreck" if wreck else ""), 12)
    frame(b, 280, wreck)
    wheels(b, (-82, 82), 24, wreck=wreck)
    for side in (-1, 1):
        b.beam((-52, side * 58, 54), (0, side * 66, 142), 11, 11, "iron")
        b.beam((52, side * 58, 54), (0, side * 66, 142), 11, 11, "iron")
        b.drum((0, side * 56, 142), (0, side * 78, 142), [(13, 0), (13, 22)], 10, "steel", cap="steel")
    b.push(at(0, 0, 142) @ rot(58 if wreck else 0, "X"))
    b.lathe([(26, -78), (44, -70), (60, -10), (63, -8), (63, 2), (61, 4), (70, 52), (76, 54), (76, 62), (68, 62), (66, 50)], 18, "iron", floor="steel")
    for k in range(5):
        a = 2 * math.pi * k / 5
        b.box((66 * math.cos(a), 66 * math.sin(a), 26), (7, 9, 44), "steel", rot(math.degrees(a), "Z"))
    b.light(M.FURNACE, 0.6)
    b.push(at(0, 0, 47))
    b.lathe([(66, 0), (44, 3), (22, 2), (1, 5)], 16, "coal" if wreck else "hot")
    b.pop()
    b.light()
    if not wreck:                                                                                # frame of the glass and a forgotten broom
        b.box((0, 0, 53), (134, 5, 4), "steel"); b.box((0, 0, 54), (5, 134, 4), "steel")
    b.pop()
    b.box((-112, 0, 66), (40, 70, 26), "newboards")                                               # battery box, its lid and cable
    b.box((-112, 0, 81), (44, 74, 4), "tarp")
    b.rope((-96, 20, 78), (-40, 30, 112), 12, 1.6, "wire")
    b.turn(M.SWING, (128, 46, 70), (0, 1, 0), 16, 21, 1.1)
    b.chain((128, 46, 70), (128, 46, 34), 0, 9, 2.0)
    b.still()
    if wreck:
        flameless_scrap(b, 6)
    return b


def ingots(wreck=False):
    """Flat wagon with three 'white-hot ingots': tin boxes with slits, a lamp in each; one lid is open and shows the bulb."""
    b = new("TrainIngots" + ("Wreck" if wreck else ""), 13)
    frame(b, 290, wreck)
    wheels(b, (-86, 86), 24, wreck=wreck)
    b.box((0, 0, 59), (292, 146, 8), "timber")
    for side in (-1, 1):
        for x in (-120, -40, 40, 120):
            b.box((x, side * 72, 74), (8, 6, 34), "steel")
    for n, x in enumerate((-90, 0, 90)):
        b.push(at(x + (30 if wreck and n == 2 else 0), 38 if wreck and n == 1 else 0, 64) @ rot((8, -3, 5)[n] * (4 if wreck else .5), "Z") @ rot(24 if wreck and n == 1 else 0, "Y"))
        b.lathe([(38, 0), (33, 88)], 4, "iron", smooth=False, floor="iron")
        b.light(M.FURNACE, 1.3 * n)
        for k in range(4):                                                                        # glowing slits
            b.push(rot(90 * k + 45, "Z"))
            for y in (-13, 0, 13):
                b.box((25.6 - .02 * 44, y, 44), (2.4, 7, 66), "hot", rot(-2.2, "Y"), 0)
            b.pop()
        b.box((0, 0, 88), (40, 40, 3), "hot", rot(45, "Z") @ rot(0, "Y"), 0)
        b.light()
        b.box((0, 0, 92), (50, 50, 4), "steel", rot(4 * n, "Z") @ rot(-38 if n == 2 else 0, "Y"))
        b.pop()
    b.rope((-90, 60, 66), (120, 66, 66), 2, 1.8, "wire", None, 10)
    b.turn(M.SWING, (0, -78, 60), (1, 0, 0), 15, 19, 0.3)
    b.rope((0, -78, 60), (6, -80, 24), 0, 1.8, "rope", None, 3)
    b.still()
    if wreck:
        flameless_scrap(b, 7)
    return b


def covered(wreck=False):
    """Covered wagon: hoops and a torn tarpaulin that flaps in the wind of the ride."""
    b = new("TrainCovered" + ("Wreck" if wreck else ""), 14)
    frame(b, 290, wreck)
    wheels(b, (-86, 86), 24, wreck=wreck)
    b.box((0, 0, 59), (292, 146, 8), "boards")
    for side in (-1, 1):
        b.box((0, side * 72, 84), (290, 5, 40), "boards", rot(20 if wreck and side > 0 else 0, "X"))
        for x in (-140, -48, 48, 140):
            b.box((x, side * 77, 82), (9, 6, 48), "timber")
    for x in (-140, 140):
        b.box((x, 0, 84), (5, 140, 40), "boards")
    hoop = [(74 * math.cos(math.pi * k / 8), 104 + 78 * math.sin(math.pi * k / 8)) for k in range(9)]
    for n, x in enumerate((-138, -46, 46, 138)):
        if wreck and n == 1:
            continue
        b.tube([(x + (n - 1.5) * (14 if wreck else 0), y, z * (.86 if wreck else 1)) for y, z in hoop], 3, 5, "steel")
    low = .84 if wreck else 1.02
    b.move(M.FLAG, (0, 0, 180), (0.25, 0.5, 0.8), 5 if wreck else 15, 23, 0.9)
    b.sheet(14, 12, lambda r, c: ((c - .5) * 286 + 4 * math.sin(r * 9), 78 * math.cos(math.pi * r), (104 + 80 * math.sin(math.pi * r)) * low - 5 * math.sin(c * 3 * math.pi) ** 2 + 2 * math.sin(c * 17 + r * 6)),
            lambda r, c: 0.10 + 0.9 * abs(r - .5) ** 1.5 * 2 * math.sin(math.pi * ((c * 3) % 1.0)) ** 2 + .5 * (c < .1), "tarp", (.05, .95), (.05, .80))
    b.move(M.FLAG, (-143, 0, 160), (1, 0.2, 0.2), 24, 21, 2.0)                                     # the torn end
    b.sheet(6, 6, lambda r, c: (-144 - 5 * math.sin(c * 7), (c - .5) * 128, 168 * low - 82 * r), lambda r, c: r ** 1.3, "canvas")
    b.still()
    for k in range(4):
        b.box((-90 + 58 * k, 20 * (-1) ** k, 78), (46, 60, 30), "newboards", rot(9 * k, "Z"))
    if wreck:
        flameless_scrap(b, 8)
    return b


for _maker in (engine, ladle, ingots, covered):
    ALL.append((_maker, (0.5, 0.22)))
    ALL.append((lambda f=_maker: f(True), (0.45, 0.2)))


# ---- the lie: machines that play works ----------------------------------------------------------------------------------------------
@kind()
def furnace_drum():
    """A slotted drum turns round a lamp: from above the opening of a blast furnace seems to breathe. Clockwork with a weight, tar-paper hood."""
    b = new("FurnaceDrum", 21)
    b.box((0, 0, 6), (210, 170, 12), "timber")
    for x in (-88, 88):
        for y in (-66, 66):
            b.beam((x, y, 10), (x * .86, y * .8, 168), 10, 10, "timber")
    b.beam((-80, -56, 164), (80, -56, 164), 9, 9, "timber"); b.beam((-80, 56, 164), (80, 56, 164), 9, 9, "timber")
    for k in range(5):                                                                             # sloping hood on the north side, open to the south and the sky
        b.box((66 - 9 * k, 0, 172 + 9 * k), (24, 150, 4), "felt", rot(44, "Y"))
    b.lathe([(56, 12), (58, 16), (58, 30), (52, 34)], 16, "iron", cap="coal")
    b.light(M.FURNACE, 0.0)
    b.lathe([(30, 40), (34, 60), (30, 96), (12, 104)], 12, "hot", cap="hot")
    b.turn(M.SPIN, (0, 0, 80), (0, 0, 1), 1, 3, 0.0)
    for k in range(9):
        a = 2 * math.pi * k / 9
        b.light(M.DARK)
        b.box((47 * math.cos(a), 47 * math.sin(a), 80), (3, 19, 92), "iron", rot(math.degrees(a), "Z"), 0)
    b.light()
    b.torus((0, 0, 36), 47, 3, "steel", None, 18, 5); b.torus((0, 0, 126), 47, 3, "steel", None, 18, 5)
    b.spokes((0, 0, 127), 47, 5, 6, 4, "steel")
    b.lathe([(5, 126), (5, 150)], 8, "steel", cap="steel")
    b.torus((0, 0, 144), 15, 2.2, "steel", None, 12, 5)
    b.still()
    b.box((0, 0, 156), (30, 128, 8), "timber")                                                     # bearing, clockwork, weight on a rope
    b.box((-6, 62, 118), (34, 26, 44), "newboards")
    b.move(M.SPIN, (-6, 78, 126), (0, 1, 0), 0, 9, 0)
    b.drum((-6, 75, 126), (-6, 80, 126), [(13, 0), (13, 5)], 12, "steel", cap="steel")
    b.box((-6, 81, 126), (30, 3, 4), "steel", None, 0)
    b.turn(M.SWING, (-6, 84, 104), (0, 1, 0), 9, 13, 0.5)
    b.rope((-6, 84, 104), (-6, 84, 46), 0, 1.4, "rope", None, 3)
    b.lathe([(8, 24), (11, 28), (11, 44), (4, 48)], 8, "iron", (-6, 84, 0), floor="iron")
    b.move(M.FLAG, (-90, 0, 150), (1, 0, 0.2), 17, 13, 1.2)                                         # canvas curtain, half torn off
    b.sheet(6, 5, lambda r, c: (-84 - 3 * math.sin(c * 6), 58 - 56 * c, 160 - 92 * r), lambda r, c: r ** 1.2, "canvas", (0, .8), (.1, 1))
    b.still()
    b.hull((0, 0, 85), (180, 140, 170))
    return b


@kind()
def weld_arc():
    """Two carbon rods on a clockwork arm: a bright blue flicker behind a tin screen, as if somebody welds all night."""
    b = new("WeldArc", 22)
    for a in (90, 210, 330):
        x, y = math.cos(math.radians(a)), math.sin(math.radians(a))
        b.beam((x * 46, y * 46, 0), (x * 7, y * 7, 104), 7, 7, "timber")
    b.box((0, 0, 107), (40, 40, 6), "newboards")
    b.box((10, 0, 120), (24, 30, 20), "iron")
    b.push(at(30, 0, 128) @ rot(12, "Y"))                                                          # reflector screen
    b.box((0, 0, 22), (3, 92, 84), "steel", None, 0)
    b.box((-2, 46, 22), (24, 3, 84), "steel", rot(-24, "Z"), 0); b.box((-2, -46, 22), (24, 3, 84), "steel", rot(24, "Z"), 0)
    for y in (-28, 28):
        b.box((4, y, 20), (5, 6, 88), "iron")
    b.pop()
    b.turn(M.TRIP, (4, 0, 132), (0, 1, 0), 10, M.WELD_CYCLES, 0.70)
    b.beam((4, 0, 132), (-14, 0, 156), 4, 4, "steel")
    b.tube([(-14, 0, 156), (-20, 0, 148)], 1.6, 6, "coal")
    b.still()
    b.beam((-8, 0, 124), (-22, 0, 134), 4, 4, "steel"); b.tube([(-22, 0, 134), (-21, 0, 143)], 1.6, 6, "coal")
    b.light(M.WELD, 0.0)
    b.lathe([(0.5, 141), (5, 144), (6.5, 146), (5, 149), (.5, 152)], 10, "lens", (-20, 0, 0))
    b.slot = LIGHT
    o, e = Vector((-30, 0, 150)), Vector((math.sin(math.radians(58)), 0, math.cos(math.radians(58))))      # a soft star that faces the player's camera
    b.face([b.v(o + Vector((0, 1, 0)) * 85 * x + e * 85 * y, atlas("star", .5 - x / 2, .5 - y / 2)) for x, y in ((-1, -1), (1, -1), (1, 1), (-1, 1))])
    b.slot = SOLID
    b.sparks((-20, 0, 146), 26, M.WELD_CYCLES, 230, .55, (-.5, 0, .5), 1.6, 3, 0.02)
    b.light()
    b.rope((10, 14, 114), (30, 60, 2), 12, 1.6, "wire")
    b.box((34, 66, 14), (46, 34, 28), "newboards")
    b.hull((0, 0, 85), (90, 90, 170))
    return b


@kind((0.5,))
def felt_flap():
    """Torn roofing felt on a wall or a roof edge: 2.6 m wide, pivot at the upper nail row, hangs down; the wall is on +X."""
    b = new("FeltFlap", 23)
    b.box((-2, 0, 2), (4, 268, 9), "newboards")
    for k in range(4):
        y0, wide, long_ = -130 + 66 * k, (70, 58, 74, 62)[k], (120, 84, 146, 64)[k]
        b.move(M.FLAG, (-4, y0, 0), (-1, .15, .35), (30, 22, 38, 18)[k], (9, 11, 8, 13)[k], 1.7 * k)
        b.sheet(12, 8, lambda r, c: (-5 - 9 * r * r - 2 * math.sin(c * 5 + k), y0 + wide * (c + .06 * math.sin(r * 7 + k)), -long_ * r * (.86 + .14 * math.cos(c * 6 + k))), lambda r, c: r ** 1.35 * (.75 + .25 * math.sin(c * 3 + k)),
                "felt", (.02 + .24 * k, .24 + .24 * k), (.06, .06 + long_ / 230), CLOTH)
    b.still()
    b.move(M.CLOTH, (0, 0, 0), (-1, 0, 0), 7, 7, 0.4)                                              # a lath that hangs by one nail
    b.box((-9, 40, -34), (3, 8, 92), "newboards", rot(16, "X"), 0)
    b.still()
    return b


@kind((0.5,))
def canvas_wall():
    """A bay of the painted canvas wall that came loose: 3.4 x 2.8 m, frame of laths behind it, pivot at the foot, show side south."""
    b = new("CanvasWall", 24)
    for y in (-170, -56, 56, 170):
        b.box((3, y, 140), (6, 8, 280), "newboards")
    for z in (4, 142, 278):
        b.box((8, 0, z), (5, 350, 8), "newboards")
    b.beam((8, -56, 200), (120, -56, 2), 8, 8, "timber"); b.beam((8, 120, 200), (120, 120, 2), 8, 8, "timber")
    b.move(M.CLOTH, (0, 0, 0), (-1, 0, .1), 15, 6, 0.0)
    b.sheet(12, 12, lambda r, c: (-3 - 3 * math.sin(c * 11) * r, 172 - 228 * c, 280 - 276 * r), lambda r, c: math.sin(math.pi * r) * math.sin(math.pi * c), "canvas", (0, .98), (0, .80))
    b.move(M.FLAG, (0, 0, 280), (-1, .2, .3), 46, 8, 1.1)                                           # the bay whose nails are gone
    b.sheet(14, 10, lambda r, c: (-4 - 22 * r * r, -56 - 114 * c - 10 * r, 280 - 268 * r + 24 * r * c), lambda r, c: r ** 1.25 * (.55 + .45 * c), "canvas", (.02, .98), (0, 1))
    b.still()
    b.hull((0, 0, 140), (24, 350, 280))
    return b


def lamp_post(b, height, reach, phase, cycles, lit=True, moth=9, amount=15):
    """A pole with an arm to the south and an enamel lamp on a chain."""
    b.lathe([(11, -30), (10, 20), (8, height)], 8, "timber", cap="timber")
    b.beam((2, 0, height - 16), (-reach, 0, height + 4), 7, 7, "timber")
    b.beam((-4, 0, height - 70), (-reach * .62, 0, height - 4), 4, 4, "steel")
    for z in (60, 92):
        b.torus((0, 0, z), 10.5, 1.5, "steel", None, 10, 4)
    b.box((-10, 0, 128), (12, 20, 28), "iron")
    b.rope((-10, 0, 142), (-reach + 4, 0, height + 8), -10, 1.2, "wire")
    b.turn(M.SWING, (-reach, 0, height), (.35, 1, 0), amount, cycles, phase)
    b.chain((-reach, 0, height), (-reach, 0, height - 34), 0, 8, 1.6)
    b.lamp_shade((-reach, 0, height - 38), 27, None, lit, phase)
    if lit:
        b.moths((-reach, 0, height - 62), moth, 74, int(phase * 10) + 3)
    b.still()


@kind()
def swing_lamp():
    """Site lamp of the lies: amber pool, swings on its chain, moths round it."""
    b = new("SwingLamp", 25)
    lamp_post(b, 330, 92, 0.4, 7)
    b.push(at(0, 0, 0))
    b.box((26, 34, 22), (52, 40, 44), "newboards", rot(14, "Z"))
    b.pop()
    b.hull((0, 0, 170), (26, 26, 340))
    return b


@kind()
def dead_lamp():
    """Village and workshop lamp of the blackout years: glass painted blue, no light, creaks."""
    b = new("DeadLamp", 26)
    lamp_post(b, 300, 78, 2.1, 9, False, 0, 22)
    b.move(M.FLAG, (0, 0, 190), (.3, 1, .2), 12, 14, .7)                                            # strip of an old notice
    b.sheet(5, 2, lambda r, c: (-9 - 2 * r, 11 - 24 * c, 196 - 52 * r), lambda r, c: r ** 1.4, "canvas", (.05, .35), (.5, 1))
    b.still()
    b.hull((0, 0, 150), (26, 26, 300))
    return b


@kind()
def tar_fire():
    """Pan of tar and oily rags burning at the foot of a dummy wall; the boards behind it are scorched and glow at the edges."""
    b = new("TarFire", 27)
    b.lathe([(40, 0), (48, 3), (54, 18), (57, 19), (57, 22), (50, 20), (44, 12)], 16, "iron", floor="iron")
    b.light(M.EMBER, .4)
    b.lathe([(45, 13), (26, 19), (9, 17), (.5, 20)], 14, "coal")
    b.light()
    rng = random.Random(4)
    for k in range(9):
        a = rng.uniform(0, 6.28)
        b.beam((30 * math.cos(a), 30 * math.sin(a), 16), (rng.uniform(-10, 10), rng.uniform(-10, 10), rng.uniform(34, 52)), rng.uniform(4, 8), rng.uniform(3, 6), rng.choice(("timber", "newboards")))
    for k in range(7):                                                                             # the wall it licks: burnt down to different heights
        h = (150, 118, 92, 74, 96, 134, 160)[k]
        b.box((66, -99 + 33 * k, h / 2), (5, 31, h), "timber", rot((k % 3 - 1) * 1.5, "X"))
        b.light(M.EMBER, k * 1.3)
        b.box((65.6, -99 + 33 * k, h - 1), (4.4, 27, 7), "coal", rot((k * 37 % 13) - 6, "X"), 0)
        b.light()
    b.box((71, 0, 40), (6, 236, 10), "timber")
    for k, (x, y, z, h, w) in enumerate(((0, 0, 16, 112, 62), (-16, 18, 16, 78, 40), (14, -20, 16, 92, 46), (54, -20, 64, 84, 40), (54, 16, 78, 66, 32), (54, 52, 88, 48, 26))):
        flame(b, (x, y, z), h, w, 20 + k, 19 + k)
    b.sparks((0, 0, 60), 22, 7, 150, .30, (.1, 0, 1), 1.7, 8)
    b.hull((68, 0, 70), (12, 230, 140))
    return b


@kind()
def spark_stack():
    """A stovepipe from which a hidden fire basket throws sparks, bent and held by wires: it is one of the lie's 'chimney fires'."""
    b = new("SparkStack", 28)
    b.lathe([(52, 0), (52, 8), (44, 14), (42, 70), (30, 84)], 14, "iron", floor="iron")
    b.light(M.EMBER, 0.2)
    for k in range(5):
        a = math.radians(-150 + 30 * k + 90 - 30)
        b.box((-42.5 * abs(math.cos(a)) - .5, 43 * math.sin(a), 36), (3, 8, 34), "hot", rot(-math.degrees(math.asin(max(-1, min(1, math.sin(a))))), "Z"), 0)
    b.light()
    b.tube([(0, 0, 80), (0, 2, 190), (3, 6, 300), (9, 8, 380)], [17, 16, 16, 16], 12, "iron", caps=False)
    for z in (150, 226, 302):
        b.torus((z * .012, z * .02, z), 17.5, 2, "steel", None, 12, 5)
    b.push(at(9, 8, 384) @ rot(8, "X"))
    b.lathe([(26, 0), (22, 10), (4, 22)], 12, "steel")
    b.light(M.EMBER, 1.4)
    b.lathe([(14, -5), (14, 2)], 10, "hot", cap="hot")
    b.light()
    b.pop()
    for a in (30, 150, 270):
        x, y = math.cos(math.radians(a)), math.sin(math.radians(a))
        b.rope((x * 16, y * 16, 300), (x * 120, y * 120, 4), 7, 1.1, "wire")
        b.beam((x * 116, y * 116, -10), (x * 124, y * 124, 24), 6, 6, "timber")
    b.sparks((9, 8, 392), 40, 10, 240, .24, (.15, .1, 1), 4.8, 12)
    b.hull((0, 0, 190), (60, 60, 380))
    return b


# ---- the workshop --------------------------------------------------------------------------------------------------------------------
SHAFT = 4                                   # turns of the cam shaft per loop: four cams, sixteen blows


@kind()
def trip_hammer():
    """The tail hammer in mill 3. Pivot = its bearing (150 cm over the floor); helve along east (-Y), head 310 cm out, anvil top at -65. The cams press the tail down."""
    b = new("TripHammer", 31)
    b.slot = SOLID
    shaft_y, shaft_z = 180, 85                                                                  # the shaft of the mill wheel, 9 m to the south
    b.turn(M.TRIP, (0, 0, 0), (1, 0, 0), -11, M.HAMMER, 0.0)
    b.push(rot(5.9, "X"))
    b.beam((0, 126, 0), (0, -326, 0), 26, 32, "timber")
    for y in (112, 40, -40, -150, -250):
        b.box((0, y, 0), (30, 9, 36), "steel")
    b.box((0, 122, 17), (28, 20, 4), "steel")
    b.pop()
    b.box((0, -310, -26), (44, 52, 62), "steel", None, 4)
    b.box((0, -310, -58), (34, 40, 12), "steel", None, 2)
    b.drum((-34, 0, 0), (34, 0, 0), [(11, 0), (11, 68)], 10, "steel", cap="steel", floor="steel")
    b.turn(M.SPIN, (0, shaft_y, shaft_z), (1, 0, 0), 1, SHAFT, 0.0)                                 # east side of the shaft goes down
    b.drum((-792, shaft_y, shaft_z), (150, shaft_y, shaft_z), [(24, 0), (24, 942)], 12, "timber", cap="steel", floor="steel")
    for x in (-700, -420, -220, -58, 40, 118):
        b.torus((x, shaft_y, shaft_z), 25, 2.5, "steel", rot(90, "Y"), 14, 5)
    for k in range(4):
        b.push(at(0, shaft_y, shaft_z) @ rot(90 * k + 32, "X"))
        b.box((0, 0, 48), (26, 15, 64), "timber")
        b.box((0, 0, 84), (28, 17, 12), "steel")
        b.pop()
    b.still()
    b.light(M.IRON, 0.0)                                                                           # the work piece: it flashes at every blow
    b.box((-30, -310, -61), (92, 13, 8), "hot", rot(3, "Z"), 1.2)
    b.light()
    b.beam((-72, -308, -61), (-150, -296, -52), 5, 4, "steel"); b.beam((-72, -313, -61), (-150, -312, -50), 5, 4, "steel")      # tongs on a chain
    b.turn(M.SWING, (-128, -304, 60), (0, 1, 0), 3, 8, .3)
    b.chain((-128, -304, 60), (-128, -304, -48), 0, 11, 1.7)
    b.still()
    b.sparks((-6, -310, -58), 40, M.HAMMER, 330, .75, (-.35, 0, .32), 1.7, 21, M.TRIP_AT + M.TRIP_FALL)
    return b


@kind()
def mill_wheel():
    """Overshot wheel, dry, driven by a belt with the cam shaft. Origin on the axle, axle = X; radius 220, 120 wide."""
    b = new("MillWheel", 32)
    b.turn(M.SPIN, (0, 0, 0), (1, 0, 0), 1, SHAFT, 0.0)
    b.drum((-90, 0, 0), (110, 0, 0), [(24, 0), (24, 200)], 12, "timber", cap="steel", floor="steel")
    n = 20
    for x in (-54, 54):
        for k in range(n):
            a, c = 2 * math.pi * k / n, 2 * math.pi * (k + 1) / n
            b.beam((x, 200 * math.cos(a), 200 * math.sin(a)), (x, 200 * math.cos(c), 200 * math.sin(c)), 9, 34, "timber" if k % 7 else "newboards")
        for k in range(8):
            a = 2 * math.pi * k / 8
            b.beam((x, 20 * math.cos(a), 20 * math.sin(a)), (x, 186 * math.cos(a), 186 * math.sin(a)), 12, 9, "timber")
        b.torus((x, 0, 0), 27, 3, "steel", rot(90, "Y"), 14, 5)
    for k in range(n):
        if k in (6, 13):                                                                           # two buckets are gone
            continue
        a = 2 * math.pi * k / n
        b.push(rot(math.degrees(a), "X"))
        b.box((0, 201, 4), (104, 34, 3.6), "boards" if k % 3 else "newboards", rot(38, "X"))
        b.box((0, 184, 16), (104, 3.6, 30), "boards")
        b.pop()
    b.still()
    return b


@kind()
def chain_hoist():
    """Tripod in the yard with a chain hoist; a crated machine hangs in it and turns a little."""
    b = new("ChainHoist", 33)
    top = (0, 0, 420)
    for a in (80, 200, 320):
        x, y = math.cos(math.radians(a)), math.sin(math.radians(a))
        b.beam((x * 175, y * 175, 0), (x * 6, y * 6, 432), 15, 15, "timber")
        b.box((x * 172, y * 172, 5), (34, 34, 10), "newboards")
        for z in (110, 330):
            t = 1 - z / 432
            b.torus((x * 175 * t, y * 175 * t, z), 11, 1.8, "steel", None, 8, 4)
    b.lathe([(16, 418), (18, 422), (18, 440), (8, 446)], 10, "steel", cap="steel")
    b.drum((-12, 0, 392), (12, 0, 392), [(7, 0), (21, 3), (21, 21), (7, 24)], 14, "iron", cap="steel", floor="steel")
    b.turn(M.SPIN, (0, 0, 392), (1, 0, 0), 1, 5, 0)
    b.torus((-17, 0, 392), 24, 2.2, "steel", rot(90, "Y"), 14, 5)
    b.spokes((-17, 0, 392), 24, 4, 4, 3, "steel", rot(90, "Y"))
    b.turn(M.SWING, (0, 0, 380), (.4, 1, 0), 3.2, 5, 0.0)
    for y in (-7, 7):
        b.chain((0, y, 382), (0, y * .5, 214), 0, 13, 2.2)
    b.drum((-6, 0, 208), (6, 0, 208), [(12, 0), (12, 12)], 10, "iron", cap="steel", floor="steel")
    b.torus((0, 0, 190), 8, 2.6, "steel", rot(90, "Y"), 10, 5)
    for x in (-42, 42):
        for y in (-30, 30):
            b.rope((0, 0, 188), (x, y, 142), 0, 1.8, "rope", None, 3)
    b.box((0, 0, 104), (96, 70, 74), "newboards")
    for x in (-46, 46):
        for z in (72, 136):
            b.box((x, 0, z), (9, 78, 9), "timber")
    for y in (-36, 36):
        b.box((0, y, 104), (118, 4, 9), "timber", rot(37, "Y"))
    b.move(M.FLAG, (0, 0, 142), (-1, .4, .2), 14, 12, .6)
    b.sheet(5, 5, lambda r, c: (-52 - 3 * r, 36 - 50 * c, 143 - 58 * r), lambda r, c: r ** 1.3, "tarp", (.1, .6), (.3, 1))
    b.turn(M.SWING, (0, 24, 384), (.8, 1, 0), 7, 8, 1.4)                                            # hand chain
    b.chain((0, 24, 384), (0, 25, 96), 0, 12, 1.4)
    b.still()
    b.hull((0, 0, 220), (70, 70, 440))
    return b


@kind()
def forge():
    """Hearth with the big bellows behind it. Pivot at the hearth; the coal breathes with the bellows. Bellows 1 m south and 3.5 m west of it are one mesh with it."""
    b = new("Forge", 34)
    b.box((0, 0, 34), (150, 120, 68), "stone", None, 5)
    b.box((0, 0, 72), (158, 128, 9), "steel", None, 2)
    b.light(M.FORGE, 0.0)
    b.lathe([(44, 76), (30, 83), (12, 86), (.5, 84)], 14, "coal")
    b.box((-14, 8, 87), (74, 9, 6), "hot", rot(20, "Z"), 1)
    b.light()
    b.lathe([(72, 186), (30, 262), (22, 330)], 4, "iron", (24, 0, 0), False)                         # smoke hood on posts
    for x, y in ((-26, -50), (-26, 50), (74, -50), (74, 50)):
        b.box((x, y, 130), (6, 6, 114), "steel")
    flame(b, (0, 0, 82), 46, 44, 31, 21)
    b.sparks((0, 0, 88), 16, M.BELLOWS, 190, .35, (0, 0, 1), 1.6, 9, 0.3)
    b.push(at(-20, 190, 0))                                                                        # bellows, nozzle to the hearth (east)
    for x in (-52, 52):
        for y in (-40, 92):
            b.beam((x, y, 0), (x, y, 118), 10, 10, "timber")
    b.box((0, 26, 58), (96, 170, 9), "boards")
    b.drum((0, -60, 66), (0, -136, 74), [(12, 0), (6, 78)], 10, "steel")
    b.turn(M.PUMP, (0, -58, 62), (1, 0, 0), 25, M.BELLOWS, 0.0)
    b.box((0, 26, 68), (96, 170, 8), "boards")
    b.box((0, 26, 74), (12, 172, 6), "timber")
    b.beam((0, 104, 72), (0, 150, 88), 6, 6, "timber")
    b.still()
    for k in range(1, 6):                                                                          # leather folds: each follows the lid by its share
        share = k / 6
        b.turn(M.PUMP, (0, -58, 62), (1, 0, 0), 25 * share, M.BELLOWS, 0.0)
        for side in (-1, 1):
            out = 50 + 5 * (k % 2)
            b.sheet(1, 6, lambda r, c: (side * (out - 5 * r * (1 if k % 2 else -1)), -56 + 166 * c, 62.5 + .8 * k + 4 * r * c), lambda r, c: 1.0, "leather", (0, 1), (.2 * (k - 1), .2 * k))
        b.sheet(1, 6, lambda r, c: ((c - .5) * 100, 112 + 5 * (k % 2) - 3 * r, 62.5 + .8 * k + 4 * r), lambda r, c: 1.0, "leather", (0, 1), (.2 * (k - 1), .2 * k))
    b.still()
    b.turn(M.PUMP, (0, 60, 176), (1, 0, 0), -10, M.BELLOWS, 0.0)                                      # rocking pole overhead
    b.beam((0, 176, 190), (0, -40, 166), 8, 8, "timber")
    b.rope((0, 150, 187), (0, 148, 92), 0, 1.6, "rope", None, 3)
    b.still()
    b.beam((-52, 60, 0), (-52, 60, 184), 9, 9, "timber"); b.beam((52, 60, 0), (52, 60, 184), 9, 9, "timber"); b.beam((-56, 60, 178), (56, 60, 178), 8, 8, "timber")
    b.pop()
    b.hull((0, 0, 60), (150, 120, 120))
    return b


@kind()
def test_engine():
    """A tank engine on a timber stand, running for a test: it shakes, the fan and the belt run, the open exhausts puff."""
    b = new("TestEngine", 35)
    for y in (-52, 52):
        b.box((0, y, 12), (230, 18, 24), "timber")
        for x in (-80, 80):
            b.box((x, y, 44), (16, 16, 44), "timber")
        b.box((0, y, 70), (200, 14, 12), "timber")
    b.box((-88, 0, 34), (14, 130, 14), "timber"); b.box((88, 0, 34), (14, 130, 14), "timber")
    b.move(M.SHAKE, (0, 0, 80), (.4, .8, .45), 0.9, 288, 0)
    b.box((6, 0, 92), (150, 52, 46), "iron", None, 4)
    b.box((6, 0, 66), (128, 40, 18), "steel", None, 3)
    for side in (-1, 1):                                                                           # V12: two banks
        b.push(at(6, side * 24, 118) @ rot(-side * 32, "X"))
        b.box((0, 0, 14), (146, 30, 34), "iron", None, 3)
        b.box((0, 0, 35), (140, 24, 9), "steel", None, 2)
        for k in range(6):
            b.drum((-60 + 24 * k, side * 14, 14), (-60 + 24 * k, side * 30, 20), [(5, 0), (5, 17)], 8, "steel")
            b.tube([(-60 + 24 * k, 0, 40), (-60 + 24 * k, -side * 12, 46), (-60 + 24 * k + 8, -side * 24, 40)], 1.3, 4, "wire", caps=False)
        b.drum((-72, side * 33, 21), (92, side * 33, 21), [(8, 0), (8, 164)], 10, "iron", floor="steel")
        b.pop()
    b.drum((82, 0, 96), (98, 0, 96), [(34, 0), (36, 3), (36, 13), (30, 16)], 18, "steel", cap="steel")
    b.lathe([(20, 140), (24, 146), (24, 162), (12, 168)], 12, "iron", (-20, 0, 0), cap="steel")
    b.turn(M.SPIN, (-78, 0, 100), (1, 0, 0), 1, 100, 0)                                             # fan: fast enough to blur, slow enough not to stand still
    for k in range(5):
        b.push(at(-80, 0, 100) @ rot(72 * k, "X"))
        b.box((0, 0, 24), (3, 13, 36), "steel", rot(24, "Z"), 0)
        b.pop()
    b.drum((-86, 0, 100), (-72, 0, 100), [(9, 0), (9, 14)], 10, "steel", cap="steel", floor="steel")
    b.still()
    b.box((-40, 122, 42), (56, 50, 6), "newboards")                                                 # gauge table and fuel can
    for x in (-60, -20):
        for y in (104, 140):
            b.box((x, y, 20), (6, 6, 40), "timber")
    b.box((-40, 128, 60), (12, 40, 30), "steel")
    b.light(M.BULB, 0.8)
    for y in (118, 136):
        b.drum((-46, y, 62), (-48, y, 62), [(6, 0), (6, 1)], 10, "lens", cap="lens")
    b.light()
    b.lathe([(16, 0), (17, 3), (17, 44), (6, 50)], 12, "iron", (62, 124, 0), cap="steel")
    b.rope((62, 124, 50), (40, 30, 90), -16, 1.8, "wire")
    b.hull((0, 0, 75), (220, 120, 150))
    return b


@kind((0.45,))
def grindstone():
    """Big wet grindstone that still turns with the shaft; a blade was left leaning on it and throws a thin tail of sparks."""
    b = new("Grindstone", 36)
    for x in (-24, 24):
        b.beam((x, -62, 0), (x * .7, 0, 78), 11, 11, "timber"); b.beam((x, 62, 0), (x * .7, 0, 78), 11, 11, "timber")
        b.box((x, 0, 18), (9, 118, 9), "timber")
    b.box((0, 0, 24), (30, 92, 20), "boards")
    b.turn(M.SPIN, (0, 0, 80), (1, 0, 0), 1, 40, 0)
    b.drum((-9, 0, 80), (9, 0, 80), [(20, -.1), (47, 0), (50, 2), (50, 16), (47, 18), (20, 18.1)], 24, "stone", cap="steel", floor="steel")
    b.tube([(-44, 0, 80), (40, 0, 80)], 3.5, 8, "steel")
    b.drum((34, 0, 80), (44, 0, 80), [(16, 0), (16, 10)], 14, "timber", cap="timber", floor="timber")
    b.still()
    b.beam((0, -112, 60), (0, -46, 96), 5, 1.4, "steel", 0); b.beam((0, -112, 60), (0, -140, 45), 7, 6, "newboards")
    b.beam((0, -104, 0), (0, -96, 66), 7, 7, "timber")
    b.sparks((0, -44, 97), 44, 24, 300, .13, (0, -.75, -.55), 1.4, 17)
    b.hull((0, 0, 60), (60, 130, 120))
    return b


# ---- the night ------------------------------------------------------------------------------------------------------------------------
def beam_cards(b, start, length, r0, r1, sides=14):
    """A cone of light as one additive skin; the material lets it fade along V and towards its rim."""
    state = b.keep()
    b.slot = LIGHT
    b.light(M.BEAM, 0.0)
    rings = []
    for i in range(9):
        s = (i / 8) ** 1.5
        rings.append([b.v((start + length * s, (r0 + (r1 - r0) * s) * math.cos(2 * math.pi * k / sides), (r0 + (r1 - r0) * s) * math.sin(2 * math.pi * k / sides)), atlas("beam", k / sides, i / 8)) for k in range(sides + 1)])
    for p, q in zip(rings[:-1], rings[1:]):
        for k in range(sides):
            b.face((p[k], p[k + 1], q[k + 1], q[k]), True)
    b.back(state)


def adopt(b, name, move):
    """Geometry of `guns` with its own UVs (slot Own), lifted and turned by `move`, under the motion that is set now."""
    before = set(bpy.data.objects)
    bpy.ops.import_scene.fbx(filepath="V:/RR_Velbert/guns/fbx/SM_VEL_GUN_%s.fbx" % name)
    b.slot = OWN
    for o in [o for o in bpy.data.objects if o not in before]:
        if o.type == "MESH" and not o.name.startswith("UCX") and "_LOD" not in o.name:
            me, m = o.data, move @ o.matrix_world
            uv = me.uv_layers[0].data
            for p in me.polygons:
                b.face([b.v(m @ me.vertices[me.loops[i].vertex_index].co, tuple(uv[i].uv)) for i in p.loop_indices], p.use_smooth)
        bpy.data.objects.remove(o, do_unlink=True)
    b.slot = SOLID


@kind((0.5, 0.2))
def locator_horns():
    """The big ears of `guns`: they turn a little, stop and listen, and turn on. Origin = their turning axis."""
    b = new("LocatorHorns", 53)
    b.turn(M.HEAD, (0, 0, 0), (0, 0, 1), 55, 1, 0)
    adopt(b, "LocatorHorns", Matrix.Identity(4))
    b.still()
    return b


@kind((0.6, 0.35))
def search_beam():
    """The searchlight of `guns` with its beam and the glowing glass. Origin = the turning axis of its head; points to +X at rest, 34 degrees up. The yoke turns with it but does not nod (weight 0)."""
    b = new("SearchBeam", 41)
    b.turn(M.SWEEP, (0, 0, 0), (0, 1, 0), 24, 2, 0.0)
    b.w = 0.0
    adopt(b, "SearchlightYoke", at(0, 0, -112))
    b.w = 1.0
    adopt(b, "SearchlightHead", rot(-34, "Y"))
    b.x = rot(-34, "Y")
    b.turn(M.SWEEP, (0, 0, 0), (0, 1, 0), 24, 2, 0.0)
    beam_cards(b, 40, 9000, 50, 420)
    b.light(M.BEAM, 0.0)
    b.drum((38, 0, 0), (40, 0, 0), [(52, 0), (50, 2)], 18, "lens", cap="lens")
    b.light()
    b.x = Matrix.Identity(4)
    return b


@kind(())
def bats():
    """Seven bats that hunt over the bridge, 12 m across. Pivot at the middle of their flight."""
    b = new("Bats", 42)
    rng = random.Random(9)
    b.slot = CLOTH
    for k in range(7):
        p, size = Vector((rng.uniform(-260, 260), rng.uniform(-260, 260), rng.uniform(-110, 110))), rng.uniform(17, 24)
        b.orbit(p, rng.uniform(260, 460), rng.choice((2, 3, 4)), rng.uniform(0, 6.2), size * .75)
        for side in (-1, 1):
            tips = [(0, .16, 0, 0), (.30, .55, .45, .06), (.12, 1.35, 1, 0), (-.20, .95, .75, 0), (-.05, .72, .5, 0), (-.34, .5, .35, 0), (-.16, .16, 0, 0)]        # x, y, beat, z: scalloped wing
            idx = [b.v(p + Vector((x * size, side * y * size, z * size)), atlas_bat(y, x), w) for x, y, w, z in tips]
            root = b.v(p + Vector((-.05 * size, 0, .02 * size)), atlas_bat(0.05, 0), 0)
            for i in range(len(idx) - 1):
                b.face((root, idx[i], idx[i + 1])[::side])
        b.w = 0.0
        b.tube([p + Vector((x * size, 0, z * size)) for x, z in ((-.42, 0), (-.2, .05), (.12, .06), (.34, .08), (.46, .05))], [size * s for s in (.02, .10, .13, .10, .02)], 6, "bat", lambda s: 0.0)
        for side in (-1, 1):
            b.face([b.v(p + Vector(q) * size, atlas_bat(.05, .1), 0.0) for q in ((.30, side * .04, .12), (.36, side * .12, .13), (.30, side * .11, .30))])
    b.slot = SOLID
    return b


def atlas_bat(y, x):
    return atlas("bat", .5 + .33 * y, .5 - .7 * x)


@kind()
def owl():
    """A tawny owl on a broken post: it turns its head, amber eyes, ruffles a wing."""
    b = new("Owl", 43)
    b.tube([(0, 0, -30), (2, 0, 60), (0, 3, 128), (3, 4, 150)], [15, 13, 11, 9], 8, "timber")
    b.box((4, 0, 90), (5, 96, 11), "boards", rot(-13, "X"))
    b.beam((0, 4, 146), (9, 9, 166), 7, 5, "timber")
    b.push(at(0, 3, 148))
    b.turn(M.SWING, (0, 0, 0), (0, 1, 0), 2.5, 4, 0)
    b.lathe([(5, 2), (10, 6), (13.5, 16), (13, 27), (9, 34), (6, 37)], 12, "owl")
    for side in (-1, 1):
        b.turn(M.SHAKE, (0, 0, 0), (0, side, .3), 1.0, 5, 1.2 * side)
        b.tube([(1, side * 11.5, 31), (3, side * 14, 20), (6, side * 11, 7), (10, side * 6, -7)], [3, 5.5, 5, 1.2], 6, "owl")
    b.still()
    for side in (-1, 1):
        for k in (-1, 0, 1):
            b.tube([(-3, side * 5, 2), (-8, side * 5 + 2 * k, 1), (-9, side * 5 + 2.4 * k, -2)], [1.3, 1.0, .4], 4, "leather")
    b.turn(M.HEAD, (0, 0, 36), (0, 0, 1), 95, 1, 0)
    b.lathe([(8.5, 34), (12.5, 39), (13.5, 46), (11, 53), (5, 57), (.5, 58)], 12, "owl")
    for side in (-1, 1):
        b.drum((-9.5, side * 5.2, 46.5), (-13.6, side * 5.6, 46.5), [(6.6, 0), (5.6, 2.2), (2.6, 3.4)], 10, "straw", cap="leather")
        b.drum((-12.6, side * 5.5, 47), (-14.2, side * 5.7, 47), [(2.7, 0), (2.3, 1.4)], 8, "bulb", cap="bulb")
        b.box((-14.3, side * 5.7, 47), (.8, 1.9, 1.9), "leather", None, 0)
    b.tube([(-12.5, 0, 45), (-16, 0, 43), (-15.6, 0, 40)], [1.7, 1.2, .3], 5, "steel")
    b.still()
    b.pop()
    b.hull((0, 0, 75), (26, 26, 150))
    return b


@kind()
def telegraph():
    """A leaning telegraph pole whose wires tore: two hang to the ground and swing, one still holds a glass insulator that spins."""
    b = new("TelegraphPole", 44)
    b.push(rot(-6, "X"))
    b.tube([(0, 0, -60), (0, 0, 200), (0, 0, 470), (0, 0, 680)], [15, 13, 11, 9], 10, "timber")
    for z, half in ((640, 78), (588, 62)):
        b.box((0, 0, z), (9, half * 2, 11), "timber")
        b.beam((5, half * .55, z - 3), (5, 0, z - 46), 3, 3, "steel"); b.beam((5, -half * .55, z - 3), (5, 0, z - 46), 3, 3, "steel")
        for y in (-half + 8, -half * .45, half * .45, half - 8):
            b.lathe([(1.6, z + 5), (1.6, z + 12)], 6, "steel", (0, y, 0))
            b.lathe([(5, z + 11), (5.5, z + 14), (4.4, z + 19), (4.6, z + 23), (2, z + 26)], 8, "lens", (0, y, 0))
    for k in range(9):
        b.box((0, 11.5 * (-1) ** k, 150 + 44 * k), (3, 14, 2.4), "steel", None, 0)
    for y, z, bottom, amount, cycles in ((70, 654, 16, 5.0, 5), (-28, 602, 170, 8.0, 7), (-70, 654, 330, 12.0, 8)):
        b.turn(M.SWING, (0, y, z), (.5, 1, 0), amount, cycles, y * .05)
        pts = [(0, y, z), (-6, y * 1.03, z * .75 + bottom * .25), (-10, y * 1.1, z * .4 + bottom * .6), (-22, y * 1.2, bottom + 14), (-38, y * 1.24, bottom), (-46, y * 1.18, bottom + 16)]
        b.tube(pts, 1.8, 5, "wire", lambda s: s ** .5)
    b.still()
    b.pop()
    b.hull((0, 30, 330), (30, 30, 660))
    return b


@kind()
def wood_shed():
    """Wood store with a slate roof of its own: a dozen slates are loose and clap in the wind. 2.6 x 1.7 m, open to the south."""
    b = new("WoodShed", 45)
    for x, z in ((-70, 168), (70, 128)):
        for y in (-120, 0, 120):
            b.box((x, y, z / 2), (11, 11, z), "timber")
        b.box((x, 0, z), (11, 268, 10), "timber")
    for k in range(9):
        b.box((78, -120 + 30 * k, 62), (3.6, 28, 122), "boards", rot((k * 7 % 5) - 2, "X"))
    rng = random.Random(6)
    for row in range(5):                                                                            # logs with pale ends
        for k in range(11 - row % 2):
            y, z, r = -112 + 22 * k + 11 * (row % 2), 13 + 19 * row, rng.uniform(8, 11)
            b.drum((-52 + rng.uniform(-9, 9), y, z), (56, y, z), [(r, 0), (r, 108)], 7, "timber", None, "newboards")
    b.box((0, 0, 150), (178, 280, 3.6), "newboards", rot(15.9, "Y"))
    pitch = rot(15.9, "Y")
    for row in range(7):
        for k in range(10):
            p = Vector((-84 + 26 * row, -128 + 28.5 * k + 7 * (row % 2), 0))
            loose, gone = rng.random() < .24, rng.random() < .06
            if gone:
                continue
            b.push(at(0, 0, 153) @ pitch @ at(*p))
            if loose:
                b.turn(M.SLAM, (14, 0, 1), (0, 1, 0), rng.uniform(18, 38), rng.choice((3, 4, 5, 6)), rng.random())
            b.box((0, 0, 1 + 1.4 * (row % 2)), (33, 27, 1.5), "slate", rot(-3, "Y"), 0)
            b.still()
            b.pop()
    b.hull((0, 0, 85), (160, 270, 165))
    return b


@kind((0.5,))
def shutter():
    """One window shutter that beats against the house: 1.3 x .62 m; pivot at the lower hinge, wall on +X."""
    b = new("Shutter", 46)
    for z in (24, 106):
        b.box((-2, 0, z), (5, 6, 12), "steel")
    b.turn(M.SLAM, (-4, 0, 0), (0, 0, 1), 104, 4, 0.0)
    b.box((-6, -32, 65), (4.6, 62, 130), "shutter", None, .8, True)
    b.box((-9, -26, 24), (1.6, 50, 5), "steel", None, 0); b.box((-9, -26, 106), (1.6, 50, 5), "steel", None, 0)
    b.torus((-10, -56, 66), 3.4, .8, "steel", rot(90, "Y"), 8, 4)
    b.still()
    return b


@kind()
def tarp_corner():
    """A torn piece of roofing felt, blown off a hall and held down by stones on one side; the free side lifts in the gusts. Lies beside rocks and logs."""
    b = new("TarpCorner", 59)
    rng = random.Random(59)
    b.move(M.CLOTH, (0, 0, 0), (.35, -.15, 1), 52, 8, .4)

    def lay(r, c):
        x, y = -88 + 176 * r + 9 * math.sin(c * 9), 74 - 148 * c - 16 * r * math.sin(c * 5 + 1)
        return x, y, 3 + 5.5 * abs(math.sin(r * 8 + c * 5)) * (.3 + r) + 7 * r * r * math.sin(math.pi * c)
    b.sheet(12, 10, lay, lambda r, c: max(r - .28, 0) ** 1.4 * (.45 + .55 * abs(math.sin(c * 7 + .6))), "felt", (.02, .50), (.04, .40))      # the camouflage sheet was too bright in the moonlight (peak 179)
    b.still()
    for x, y, s in ((-74, -52, 15), (-80, 0, 19), (-70, 50, 14), (-34, -66, 11), (-30, 62, 12)):
        b.push(at(x, y, s * .30) @ rot(rng.uniform(0, 360), "Z") @ rot(rng.uniform(-22, 22), "X") @ Matrix.Diagonal((1.0, .72, .62, 1.0)))
        b.lathe([(s * k, s * z) for k, z in ((.42, -.78), (.86, -.46), (1.0, -.05), (.84, .38), (.50, .70), (.0, .80))], 7, "stone", smooth=False)
        b.pop()
    b.hull((0, 0, 12), (150, 130, 24))
    return b


@kind()
def post_rag():
    """A lone stake with a torn piece of dark cloth and a loose end of wire: both blow to the lee side. Stands beside fences, walls and burnt trees."""
    b = new("PostRag", 60)
    b.tube([(-6, 4, -35), (0, 0, 60), (9, -5, 158)], [7, 6.2, 5.2], 8, "timber")
    b.torus((6, -3, 118), 7, 1.2, "steel", None, 9, 4); b.torus((8, -4, 141), 6.8, 1.2, "steel", None, 9, 4)
    lx, ly = math.cos(LEE), math.sin(LEE)
    for z, long_, wide, cells, amount, cycles, phase in ((146, 118, 44, (.26, .52), 34, 8, .3), (124, 84, 28, (.62, .80), 26, 10, 2.1)):
        b.move(M.FLAG, (8, -4, z), (-ly * .8, lx * .8, .5), amount, cycles, phase)

        def cloth(r, c, z=z, long_=long_, wide=wide):
            d = 6 + long_ * r * (1 - .18 * math.sin(c * 11))
            side = 6 * math.sin(r * 6 + c * 2)
            return 8 + lx * d * .82 - ly * side, -4 + ly * d * .82 + lx * side, z - wide * (c - .5) * (1 - .35 * r) - long_ * .50 * r ** 1.5
        b.sheet(10, 5, cloth, lambda r, c: r ** 1.15, "tarp", cells, (.05, .95))
    b.move(M.CLOTH, (8, -4, 118), (.7, .5, 0), 12, 6, 1.0)
    b.rope((4, -3, 118), (74, -46, 6), 16, .9, "steel", lambda q: math.sin(math.pi * q), 8, 4)
    b.still()
    b.hull((0, 0, 75), (26, 26, 150))
    return b


@kind()
def reeds():
    """Dry reeds at the edge of standing water: they bow with every gust."""
    b = new("Reeds", 61)
    rng = random.Random(61)
    b.slot = CLOTH
    for g in range(6):
        gx, gy = rng.uniform(-42, 42), rng.uniform(-78, 78)
        b.move(M.CLOTH, (gx, gy, 0), (.8, -.45, -.12), rng.uniform(15, 21), rng.choice((7, 8, 9)), rng.uniform(0, 1.2))
        for k in range(15):
            x, y = gx + rng.gauss(0, 13), gy + rng.gauss(0, 15)
            high, a, lean = rng.uniform(70, 165), rng.uniform(0, 3.14), rng.uniform(8, 42)
            w, s = rng.uniform(2.8, 4.8), rng.uniform(0, .9)
            broken = rng.random() < .22

            def blade(r, c, x=x, y=y, high=high, a=a, lean=lean, w=w, broken=broken):
                bow = lean * r ** 1.8
                z = high * r if not broken or r < .6 else high * (1.2 - r) * 1.0
                side = w * (c - .5) * (1 - .75 * r)
                return x + bow * .85 + (24 * (r - .6) if broken and r > .6 else 0) + side * math.cos(a), y - bow * .48 + side * math.sin(a), z - 4 * (1 - r)
            b.sheet(4, 1, blade, lambda r, c, h=high: (r * h / 165) ** 1.5, "straw", (s, s + .08), (.02, .98))
            if high > 128 and not broken:                                                              # the plume of last summer
                b.sheet(2, 1, lambda r, c, x=x, y=y, high=high, lean=lean, a=a: (x + lean * .85 + 20 * r + 5 * (c - .5) * math.sin(math.pi * (.2 + .7 * r)) * math.cos(a), y - lean * .48 - 11 * r + 5 * (c - .5) * math.sin(math.pi * (.2 + .7 * r)) * math.sin(a), high - 5 + 15 * r - 10 * r * r),
                        lambda r, c, h=high: (h / 165) ** 1.5, "straw", (.5, .62), (.1, .3))
    b.slot = SOLID
    b.still()
    b.hull((0, 0, 40), (90, 160, 80))
    return b


@kind()
def chimney_cowl():
    """Tin cowl on a chimney pot of a house in the village: it turns away from the gusts, the smoke comes out of it. Origin: the top of the pot (radius 10 cm)."""
    b = new("ChimneyCowl", 57)
    b.lathe([(11.4, -9), (11.6, -7), (9.6, -5), (9.2, 14)], 12, "steel")
    b.torus((0, 0, -6), 11.6, .8, "iron", None, 12, 4)
    b.turn(M.SWING, (0, 0, 14), (0, 0, 1), 34, 5, 0.6)
    b.lathe([(9.0, 13), (10.6, 16), (11.4, 26), (10.4, 36), (7.5, 43), (2.0, 46)], 12, "steel")
    b.box((-13, 0, 28), (9, 15, 15), "iron", rot(8, "Y"), .8)                                         # the hood over the mouth, away from the wind
    b.box((-16, 0, 38), (17, 19, 1.4), "steel", rot(-14, "Y"), 0)
    b.box((20, 0, 40), (24, 1.2, 17), "steel", rot(7, "Y"), 0)                                        # the vane
    b.box((9, 0, 45), (24, 2, 2), "iron", None, 0)
    b.still()
    return b


@kind()
def window_lamp():
    """An oil lamp behind two shutters that somebody did not close properly: light falls through the gap, one leaf stirs. Opening 90 x 125 cm, origin in its middle on the face of the wall, outside = -X."""
    b = new("WindowLamp", 58)
    for side, angle, gust in ((-1, 38, 7.0), (1, 12, 2.5)):
        for z in (-42, 42):
            b.box((-2.5, side * 47, z), (5, 6, 11), "steel")
        b.turn(M.SWING, (-3, side * 46, 0), (0, 0, 1), gust, 5 if side < 0 else 7, 1.1 * side)
        b.push(at(-3, side * 46, 0) @ rot(-side * angle, "Z"))
        b.box((-2.6, -side * 22.5, 0), (4.4, 44, 124), "shutter", None, .8, True)
        for z in (-42, 42):
            b.box((-5.6, -side * 18, z), (1.5, 36, 4.6), "steel", None, 0)
        b.pop()
    b.still()
    b.box((22, 0, -65), (40, 92, 4), "timber")                                                        # board inside, with the lamp on it
    b.lathe([(9, -63), (9.5, -60), (8, -52), (3.4, -48), (3.4, -45)], 12, "steel", (24, 8, 0), floor="steel")
    b.light(M.BULB, .3)
    b.lathe([(3.0, -45), (4.6, -39), (3.6, -31), (2.6, -24)], 10, "bulb", (24, 8, 0))
    b.light()
    b.move(M.CLOTH, (58, 0, 60), (1, 0, 0), 4, 5, .5)                                                 # an old curtain behind it takes the light
    b.sheet(8, 8, lambda r, c: (58 + 5 * math.sin(c * 19) * (.4 + .6 * r), 50 - 100 * c, 64 - 124 * r), lambda r, c: r ** 1.5, "silk", (.05, .95), (.05, .95))
    b.still()
    return b


@kind()
def field_gate():
    """A field gate that nobody latched: it swings to and fro in the wind and squeaks. 3.2 m, pivot at its post, opens to the south."""
    b = new("FieldGate", 47)
    b.tube([(0, 0, -40), (0, 0, 80), (2, 1, 152)], [13, 12, 11], 8, "timber")
    b.tube([(0, -338, -40), (2, -340, 130)], [12, 10], 8, "timber")
    for z in (44, 108):
        b.box((-3, -13, z), (8, 14, 6), "steel")
    b.turn(M.GUST, (-2, -16, 0), (0, 0, 1), -58, 3, 0.6)
    for z in (30, 56, 84, 118):
        b.box((-2, -172, z), (5, 304, 11), "boards" if z != 56 else "newboards")
    for y in (-24, -172, -318):
        b.box((-6, y, 74), (5, 12, 108), "timber")
    b.beam((-9, -26, 30), (-9, -316, 116), 9, 4, "boards")
    b.chain((-6, -320, 86), (-14, -322, 30), 0, 9, 1.6)
    b.still()
    b.hull((0, 0, 75), (28, 28, 150)); b.hull((0, -338, 65), (28, 28, 130))
    return b


@kind()
def bird_scarer():
    """Wooden bird scarer on the fields: four vanes turn a ratchet, tin lids clatter on strings, an old coat on a cross. Its cause is the wind."""
    b = new("BirdScarer", 48)
    b.tube([(0, 0, -40), (1, 0, 120), (0, 2, 236)], [8, 7, 6], 7, "timber")
    b.box((0, 0, 148), (7, 156, 7), "timber", rot(4, "X"))
    b.box((0, 0, 240), (54, 9, 8), "newboards")
    b.move(M.SPIN, (-28, 0, 244), (1, 0, 0), 0, 26, 0)
    for k in range(4):
        b.push(at(-32, 0, 244) @ rot(90 * k, "X"))
        b.beam((0, 0, 4), (0, 0, 66), 4, 4, "newboards")
        b.box((0, 5, 48), (2, 24, 40), "boards" if k % 2 else "enamel", rot(24, "Z"), 0)
        b.pop()
    b.drum((-40, 0, 244), (-24, 0, 244), [(7, 0), (7, 16)], 8, "steel", cap="steel", floor="steel")
    b.still()
    b.box((30, 0, 252), (30, 22, 2), "steel", rot(6, "Y"), 0)
    b.box((44, 0, 236), (3, 40, 40), "iron", rot(20, "X"), 0)                                         # tail vane
    for k, y in enumerate((-66, -40, 48, 70)):
        b.turn(M.SWING, (0, y, 146), (1, .4, 0), 26, 9 + 2 * k, 1.3 * k)
        b.rope((0, y, 146), (0, y, 108 - 6 * k), 0, .7, "rope", None, 2, 4)
        b.lathe([(9, 0), (9.5, 2), (9, 3)], 10, "steel", (0, y, 98 - 6 * k), cap="steel", floor="enamel")
    b.move(M.FLAG, (0, 0, 150), (-1, .3, .2), 15, 10, .4)
    b.sheet(8, 6, lambda r, c: (-9 - 7 * math.sin(c * math.pi) - 4 * r, 44 - 88 * c * (1 - .1 * r), 153 - 92 * r), lambda r, c: .1 + r ** 1.3, "tarp", (.1, .8), (.1, 1))
    b.sheet(8, 6, lambda r, c: (9 + 7 * math.sin(c * math.pi) + 4 * r, 44 - 88 * c * (1 - .1 * r), 153 - 92 * r), lambda r, c: .1 + r ** 1.3, "tarp", (.2, .9), (.1, 1))
    b.still()
    b.hull((0, 0, 120), (24, 60, 240))
    return b


@kind()
def tarp_pile():
    """Goods under a camouflage sheet that the wind lifts: used at the workshop yard and beside the lies. 3 x 2 m."""
    b = new("TarpPile", 49)
    rng = random.Random(3)
    goods = ((-34, -82, 30, 70, 96, 60), (38, -76, 26, 62, 84, 52), (-30, 30, 38, 78, 100, 76), (44, 40, 30, 58, 90, 60), (-28, -78, 80, 60, 70, 40), (0, 112, 18, 100, 40, 36))
    for k, (x, y, z, sx, sy, sz) in enumerate(goods):
        b.box((x, y, z), (sx, sy, sz), "newboards" if k % 2 else "boards", rot(rng.uniform(-7, 7), "Z"))
        b.box((x, y, z + sz * .28), (sx + 3, sy + 3, 6), "timber", rot(rng.uniform(-2, 2), "Z"))

    def top(x, y):
        """Height of the goods under the sheet: every box with a soft slope of 30 cm round it."""
        best = 6.0
        for bx, by, bz, sx, sy, sz in goods:
            away = math.hypot(max(0, abs(x - bx) - sx / 2 - 7), max(0, abs(y - by) - sy / 2 - 7))
            best = max(best, (bz + sz / 2 + 7) * max(0, 1 - (away / 34) ** 1.3))
        return best
    b.move(M.CLOTH, (0, 0, 0), (-.3, 0, 1), 17, 7, .9)

    def lay(r, c):
        x, y = (r - .5) * 210, 158 - 316 * c
        return x + 3 * math.sin(c * 19), y, top(x, y) + 1.5 * math.sin(c * 23 + r * 5)
    b.sheet(20, 24, lay, lambda r, c: .10 + .85 * math.sin(math.pi * ((c * 3 + .2) % 1)) ** 2 * abs(r - .5) * 2, "tarp", (.04, .96), (.03, .82))
    b.still()
    for y in (-96, 6, 98):
        b.tube([(x, y, top(x, y) + 4) for x in range(-104, 105, 16)], 1.8, 5, "rope", caps=False)
    b.hull((0, 0, 48), (170, 270, 96))
    return b


@kind((0.45,))
def ember_stump():
    """Stump hill: a burnt beech stump that still glows in its cracks; ash and sparks rise from it now and then."""
    b = new("EmberStump", 50)
    rng = random.Random(12)
    ring = [(1 + .16 * math.sin(3 * a + 1) + .10 * math.sin(7 * a), a) for a in [2 * math.pi * k / 14 for k in range(15)]]
    levels = ((74, -14), (52, 6), (41, 26), (38, 44), (35, 58))
    rows = [[b.v((radius * f * math.cos(a), radius * f * math.sin(a), z + (12 * math.sin(2 * a + .6) + 7 * math.sin(5 * a) if n == 4 else 0)), atlas("timber", k / 14, 1 - n / 4)) for k, (f, a) in enumerate(ring)] for n, (radius, z) in enumerate(levels)]
    for p, q in zip(rows[:-1], rows[1:]):
        for k in range(14):
            b.face((p[k], p[k + 1], q[k + 1], q[k]), True)
    b.light(M.EMBER, 0.0)
    b.lathe([(33, 50), (24, 44), (12, 47), (.5, 40)], 12, "coal")
    for k in range(6):                                                                             # glowing cracks in the bark
        a = rng.uniform(0, 6.28)
        r = 45
        b.box((r * math.cos(a), r * math.sin(a), 24), (4, 3, rng.uniform(16, 34)), "coal", rot(math.degrees(a), "Z") @ rot(rng.uniform(-14, -4), "Y"), 0)
    b.light()
    for k in range(6):
        a = 2 * math.pi * k / 6 + rng.uniform(-.3, .3)
        b.tube([(46 * math.cos(a), 46 * math.sin(a), 10), (80 * math.cos(a + .1), 80 * math.sin(a + .1), 5), (rng.uniform(100, 130) * math.cos(a + .25), rng.uniform(100, 130) * math.sin(a + .25), -8)], [14, 9, 3], 6, "timber", caps=False)
    b.sparks((0, 0, 58), 22, 8, 150, .30, (.2, 0, 1), 4.2, 33)
    b.slot = CLOTH
    for k in range(9):
        b.move(M.DRIFT, (rng.uniform(-16, 16), rng.uniform(-16, 16), 56), (.7, .7, 0), 260, rng.choice((2, 3)), rng.random())
        b.w = -.9
        b.card(b.part[1], rng.uniform(1.6, 3.2), (rng.randrange(4), rng.randrange(4)), "ash", rot(rng.uniform(0, 90), "X"))
    b.slot = SOLID
    b.still()
    b.hull((0, 0, 28), (70, 70, 60))
    return b


@kind()
def flare_chute():
    """Parachute of a target flare that the bombers dropped on the lies: it hangs on a splintered post and fills with every gust. The wind blows to +X +Y (north-east)."""
    b = new("FlareChute", 51)
    b.tube([(0, 0, -30), (3, 2, 90), (-2, 5, 190), (4, 4, 262)], [13, 11.5, 10, 8], 8, "timber")
    b.beam((4, 4, 256), (10, 12, 296), 6, 4, "newboards"); b.beam((2, 0, 254), (-4, -6, 282), 5, 4, "newboards")
    b.push(rot(-28, "Z"))                                                                             # Blender Y is mirrored: leeward = +X -Y here
    crown = Vector((6, 0, 250))

    def canopy(y0, y1, reach, drop, lift, phase, cycles, amount, s0, s1):
        b.move(M.FLAG, tuple(crown), (.8, .1, .6), amount, cycles, phase)
        b.sheet(12, 9, lambda r, c: (crown.x + reach * (r ** .9) * (1 - .10 * math.sin(c * 9 + phase)), (y0 + (y1 - y0) * c) * r ** .72 + 4 * math.sin(c * 5), crown.z - drop * r ** 1.55 + lift * math.sin(math.pi * r) * math.sin(math.pi * (.15 + .7 * c)) - 9 * r * math.cos(c * 15 + phase)),
                lambda r, c: r ** 1.2 * (.55 + .45 * math.sin(math.pi * c)), "silk", (s0, s1), (.02, .98))
    canopy(-150, 40, 235, 176, 62, .4, 7, 48, .02, .60)
    canopy(26, 168, 190, 215, 40, 2.3, 9, 40, .60, .98)
    b.move(M.CLOTH, tuple(crown), (.6, .8, 0), 9, 6, 1.2)                                             # shroud lines down to the burnt-out flare
    for k in range(5):
        b.rope((8, 0, 246 - 6 * k), (74 + 9 * k, -30 + 19 * k, 10), 14 + 4 * k, .9, "rope", lambda q: math.sin(math.pi * q), 7, 4)
    b.still()
    b.pop()
    b.drum((74, -44, 9), (118, -58, 11), [(9, 0), (9, 40), (6.5, 46)], 10, "steel", cap="iron", floor="iron")
    b.hull((0, 0, 130), (30, 30, 260))
    return b


def foil_strip(b, rng, at_, heading, long_, wide, fall, flutter=False, turn=.45, lie=False):
    """A crumpled ribbon of dull foil: every node changes its heading and its twist, the width narrows and swells, the torn ends are thin. No light of its own: only the moon on a few creases."""
    rows, (px, py, pz), way, twist, nodes = 8, at_, heading, rng.uniform(0, 6.28) if not lie else rng.uniform(-.35, .35), []
    for r in range(rows + 1):
        t = r / rows
        nodes.append((px, py, max(pz, rng.uniform(7, 15) if lie else 3), way, twist, wide * (0.18 + 0.82 * math.sin(math.pi * min(max(t * .92 + .05, 0), 1)) ** .6) * rng.uniform(.6, 1.15)))
        way += rng.uniform(-turn, turn)
        twist += rng.uniform(-.35, .95) if not lie else rng.uniform(-.55, .55)
        step = long_ / rows * rng.uniform(.7, 1.1)
        level = math.sqrt(max(1 - fall * fall, .02))
        px, py, pz = px + step * level * math.cos(way), py + step * level * math.sin(way), pz - step * fall + (0 if lie else rng.uniform(-2, 2))

    def point(r, c):
        x, y, z, way_, twist_, w = nodes[int(round(r * rows))]
        side = w * (c - .5)
        return x - math.sin(way_) * side * math.cos(twist_), y + math.cos(way_) * side * math.cos(twist_), max(z + side * math.sin(twist_), 2.5)
    s = rng.uniform(0, .84)
    b.light()
    b.sheet(rows, 1, point, (lambda r, c: r ** 1.1) if flutter else (lambda r, c: 0.0), "foil", (s, s + .12), (.02, .98))


LEE = -.45                                                                                           # the wind blows to +X -Y in Blender (Unreal +X +Y)


@kind()
def foil_snag():
    """Radar foil from the bombers, hanging limp in a low thorn that leans with the wind: the free ends stir."""
    b = new("FoilSnag", 52)
    rng, hooks = random.Random(52), []
    for k, (a, reach, high) in enumerate(((LEE, 128, 108), (LEE + .7, 92, 78), (LEE - .8, 84, 122), (LEE + 2.2, 40, 66), (LEE - 2.0, 52, 90))):
        mid = (reach * .5 * math.cos(a + .25), reach * .5 * math.sin(a + .25), high * .72)
        tip = (reach * math.cos(a), reach * math.sin(a), high)
        b.tube([(5 * math.cos(a), 5 * math.sin(a), -14), mid, tip], [4.4, 2.8, .9], 5, "timber")
        hooks += [tip, mid]
        for j in range(3):
            t, r = rng.uniform(-1.2, 1.2), rng.uniform(22, 46)
            end = (mid[0] + r * math.cos(a + t), mid[1] + r * math.sin(a + t), mid[2] + rng.uniform(-6, 24))
            b.tube([mid, end], [1.5, .5], 4, "timber")
            hooks.append(end)
    for k in range(19):
        x, y, z = hooks[k % len(hooks)]
        turn, long_ = LEE + rng.uniform(-.5, .5), rng.uniform(.55, .95) * z
        b.move(M.FLAG, (x, y, z), (.6 * math.cos(turn), .6 * math.sin(turn), .5), rng.uniform(16, 30), rng.choice((9, 10, 11, 12, 13)), rng.uniform(0, 6.28))
        foil_strip(b, rng, (x, y, z), turn, long_, rng.uniform(8, 13), rng.uniform(.80, .97), True)
    b.still()
    for k in range(7):
        foil_strip(b, rng, (rng.uniform(-60, 90), rng.uniform(-80, 60), 2), LEE + rng.uniform(-.9, .9), rng.uniform(40, 80), rng.uniform(6, 10), 0, lie=True)
    b.light()
    b.hull((10, 0, 55), (120, 110, 110))
    return b


@kind()
def foil_flat():
    """A bundle of radar foil that burst on the ground: the strips lie flat, spread down the flight line, the paper band still holds a few of them. Loose ends lift in the wind."""
    b = new("FoilFlat", 55)
    rng = random.Random(55)
    b.box((-104, 6, 9), (34, 18, 11), "felt", rot(24, "Z") @ rot(5, "X"), 1)
    for k in range(9):                                                                               # still in the band
        foil_strip(b, rng, (-100 + rng.uniform(-6, 6), 6 + rng.uniform(-6, 6), rng.uniform(8, 14)), .42 + rng.uniform(-.25, .25), rng.uniform(38, 64), rng.uniform(5, 8), .06, turn=.2, lie=True)
    for k in range(34):                                                                              # thrown forward: denser near the bundle, wider apart further on
        d = 230 * rng.random() ** 1.35
        side = rng.gauss(0, 16 + d * .24)
        x, y, lifts = -78 + d, -6 + side - d * .18, k % 3 == 0
        if lifts:
            b.move(M.FLAG, (x, y, 2), (.25 * math.cos(LEE), .25 * math.sin(LEE), 1.0), rng.uniform(12, 24), rng.choice((9, 10, 11, 12, 13)), rng.uniform(0, 6.28))
        else:
            b.still()
        foil_strip(b, rng, (x, y, 2.4), LEE * .5 + rng.uniform(-.8, .8), rng.uniform(48, 104), rng.uniform(8, 14), 0, lifts, turn=.35, lie=True)
    b.still()
    b.light()
    b.hull((0, 0, 8), (200, 120, 16))
    return b


@kind()
def foil_wire():
    """Radar foil caught in what is left of a fence: two leaning stakes, a slack wire between them, the strips hang over it and stir."""
    b = new("FoilWire", 56)
    rng = random.Random(56)
    b.tube([(6, -112, -30), (-4, -108, 60), (-16, -102, 128)], [7, 6.4, 5.6], 7, "timber")
    b.tube([(-4, 104, -30), (8, 110, 50), (34, 122, 96)], [6.6, 6, 5], 7, "timber")

    def wire(t, a, c, slack):
        v = Vector(a).lerp(Vector(c), t)
        v.z -= slack * 4 * t * (1 - t)
        return tuple(v)
    spans = (((-14, -102, 118), (30, 120, 88), 26), ((-8, -106, 74), (16, 113, 58), 14))
    for a, c, slack in spans:
        b.tube([wire(t / 8, a, c, slack) for t in range(9)], [.9] * 9, 4, "steel")
    b.tube([(30, 120, 88), (52, 138, 40), (84, 150, 3), (128, 158, 2)], [.9] * 4, 4, "steel")          # the torn end
    for k in range(20):
        a, c, slack = spans[0 if k % 5 else 1]
        t = min(max(rng.choice((.24, .33, .62, .74)) + rng.gauss(0, .06), .06), .94)                   # they slid together in the low parts
        p = wire(t, a, c, slack)
        for way in ((LEE,) if k % 3 else (LEE, LEE + math.pi)):                                       # some hang over the wire with both ends
            b.move(M.FLAG, p, (.7 * math.cos(LEE), .7 * math.sin(LEE), .35), rng.uniform(14, 28), rng.choice((9, 10, 11, 12, 13)), rng.uniform(0, 6.28))
            foil_strip(b, rng, p, way + rng.uniform(-.4, .4), rng.uniform(.5, .92) * p[2], rng.uniform(8, 13), rng.uniform(.86, .98), True, turn=.3)
    b.still()
    for k in range(8):
        foil_strip(b, rng, (rng.uniform(-40, 90), rng.uniform(-90, 110), 2), LEE + rng.uniform(-.9, .9), rng.uniform(38, 76), rng.uniform(6, 10), 0, lie=True)
    b.light()
    b.hull((8, 0, 60), (50, 250, 120))
    return b


def drift(name, seed, cell, size, count, lift):
    """Leaves, cotton-grass or ash that the wind carries along the ground over 16 m, towards the north-east (Unreal +X +Y)."""
    b = new(name, seed)
    rng = random.Random(seed)
    b.slot = CLOTH
    for k in range(count):
        p = (rng.uniform(-900, -100), rng.uniform(-420, 420), rng.uniform(4, 60))
        b.move(M.DRIFT, p, (math.cos(.4), -math.sin(.4) + rng.uniform(-.1, .1), 0), rng.uniform(700, 1300), rng.choice((2, 3, 4)), rng.random())
        b.w = lift * rng.uniform(.6, 1.2)
        b.card(p, size * rng.uniform(.7, 1.3), (rng.randrange(4), rng.randrange(4)), cell, rot(rng.uniform(0, 180), "X") @ rot(rng.uniform(0, 180), "Y"))
    b.slot = SOLID
    return b


ALL += [(lambda: drift("DriftLeaves", 61, "leaf", 9.0, 30, .06), ()), (lambda: drift("DriftFluff", 62, "fluff", 9.0, 30, -.08), ()), (lambda: drift("DriftAsh", 63, "ash", 7.0, 32, -.12), ())]


# ---- out ------------------------------------------------------------------------------------------------------------------------------
def dump(obj):
    me = obj.data
    me.calc_loop_triangles()
    n = len(me.loops)

    def layer(name):
        a = np.empty(n * 2)
        me.uv_layers[name].data.foreach_get("uv", a)
        return a.reshape(n, 2)
    np.savez(HOME + "test/" + obj.name.replace(PRE, "") + ".npz", co=np.array([tuple(me.vertices[l.vertex_index].co) for l in me.loops]), uv=layer("Atlas"), glow=layer("Glow"),
             data=np.hstack([layer(k) for k in LAYERS[2:]]), tris=np.array([tuple(t.loops) for t in me.loop_triangles]),
             slot=np.array([["Solid", "Cloth", "Light", "Own"].index(me.materials[t.material_index].name.rsplit("_", 1)[1]) for t in me.loop_triangles]))


def export(obj, hulls):
    boxes = []
    for n, (m, s) in enumerate(hulls):
        mesh = bpy.data.meshes.new("box")
        h = s / 2
        mesh.from_pydata([m @ Vector((x * h.x, y * h.y, z * h.z)) for x, y, z in ((-1, -1, -1), (1, -1, -1), (1, 1, -1), (-1, 1, -1), (-1, -1, 1), (1, -1, 1), (1, 1, 1), (-1, 1, 1))], [],
                         [(3, 2, 1, 0), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)])
        o = bpy.data.objects.new("UCX_%s_%02d" % (obj.name, n), mesh)
        bpy.context.scene.collection.objects.link(o)
        boxes.append(o)
    bpy.ops.object.select_all(action="DESELECT")
    for o in [obj] + boxes:
        o.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.export_scene.fbx(filepath=HOME + "fbx/" + obj.name + ".FBX", use_selection=True, object_types={"MESH"}, global_scale=1.0, apply_unit_scale=True, apply_scale_options="FBX_SCALE_NONE",
                             axis_forward="X", axis_up="Z", mesh_smooth_type="FACE", use_tspace=False, bake_anim=False, add_leaf_bones=False, use_custom_props=False)
    for o in boxes:
        bpy.data.objects.remove(o, do_unlink=True)


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    units = bpy.context.scene.unit_settings
    units.system, units.scale_length, units.length_unit = "METRIC", 0.01, "CENTIMETERS"
    only = sys.argv[-1].split(",") if "--" in sys.argv and sys.argv[-1] != "--" else None
    path = HOME + "fbx/info.json"
    report = json.load(open(path)) if only and os.path.exists(path) else {}
    for maker, lods in ALL:
        b = maker()
        name = b.name.replace(PRE, "")
        if only and name not in only:
            continue
        obj = b.build()
        dump(obj)
        export(obj, b.hulls)
        tris = [len(obj.data.polygons)]
        for k, share in enumerate(lods):
            low = b.lod(share, "_LOD%d" % (k + 1)).build()
            export(low, ())
            tris.append(len(low.data.polygons))
        lo, hi = np.array(obj.bound_box).min(0), np.array(obj.bound_box).max(0)
        report[name] = dict(tris=tris, size=[round(float(v)) for v in hi - lo], low=[round(float(v)) for v in lo], high=[round(float(v)) for v in hi], slots=[m.name for m in obj.data.materials],
                            motions=sorted({M.NAMES[v[2][0]] for v in b.verts}), boxes=[[[round(c, 1) for c in m.translation], [round(c, 1) for c in s]] for m, s in b.hulls])
        print("LIV %-18s %s tris, %s cm, %s" % (name, tris, report[name]["size"], " ".join(report[name]["motions"])), flush=True)
    json.dump(report, open(path, "w"), indent=1)
    if not only:
        bpy.ops.wm.save_as_mainfile(filepath="V:/RR_Velbert/blender/living/VelbertLiving.blend")


main()
