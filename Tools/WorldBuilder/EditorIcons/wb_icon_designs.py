"""What each button icon shows. See README.md for the rules; the names are the file names after T_WB_."""
import math

import bpy
from wb_icon_lib import *  # noqa: F401,F403
from wb_icon_lib import base

ICONS = {}


def icon(function):
    ICONS[function.__name__] = function
    return function


# ------------------------------------------------------------------------------------------------------------- tools
@icon
def Terrain():
    def height(x, y):
        ridges = 0.10 * math.sin(6 * x + 2) * math.cos(5 * y) + 0.04 * math.sin(17 * x) * math.cos(15 * y + 1)
        return (bump(x, y, (0.15, 0.1), 1.0, 1.55, 2.4) + bump(x, y, (-0.6, 0.35), 0.6, 0.7) + ridges * bump(x, y, (0, 0), 1, 1))

    def color(x, y, z, steep):
        return SNOW if z > 1.12 else ROCK if z > 0.38 else GRASS
    ground(height, color)


@icon
def Objects():
    ground(lambda x, y: 0.0, bottom=-0.22)
    walls = [(-0.55, 0), (0.55, 0), (0.55, 0.62), (0, 1.08), (-0.55, 0.62)]
    group([plate(walls, 1.0, (0, 0, 0), "white", (90, 0, 90), 0.01),
           box((1.16, 0.86, 0.10), (0, -0.33, 0.87), "roof", (40, 0, 0), 0.015),
           box((1.16, 0.86, 0.10), (0, 0.33, 0.87), "roof", (-40, 0, 0), 0.015),
           box((0.26, 0.06, 0.46), (-0.18, -0.56, 0.23), "darkwood", bevel=0.01),
           box((0.24, 0.06, 0.24), (0.25, -0.56, 0.36), "glass", bevel=0.01),
           box((0.16, 0.16, 0.42), (0.25, 0.18, 1.18), "roof", bevel=0.01)], (0.30, -0.18, 0), (0, 0, 0), 1.0)
    fir(1.75, (-0.60, 0.42, 0), 0.46)


def star_badge(at, size=0.62):
    """The enemy's mark: red enamel on a brass rim."""
    card([plate(star(size * 1.22, 0.50), 0.10, (0, 0, 0), "brass", bevel=0.025),
          plate(star(size * 0.92, 0.46), 0.12, (0, 0, 0.09), "red", bevel=0.03)], 14, -6, at=at)


def sheet(width, height, fold=0.0, mat="paper", at=(0, 0, 0)):
    """Paper, middle at the origin, with its upper right corner folded over."""
    w, h = width / 2, height / 2
    shape = [(-w, -h), (w, -h), (w, h - fold), (w - fold, h), (-w, h)] if fold else [(-w, -h), (w, -h), (w, h), (-w, h)]
    parts = [plate(shape, 0.07, at, mat, bevel=0.012)]
    if fold:
        corner = [(w - fold, h), (w, h - fold), (w - fold, h - fold)]
        parts.append(plate(corner[::-1], 0.05, (at[0], at[1], at[2] + 0.07), "folder", bevel=0.01))
    return parts


def lines(width, rows, at, gap=0.24, thick=0.075):
    return [box((width * (0.62 if row == rows - 1 else 1.0), thick, 0.04),
                (at[0] - width * (0.19 if row == rows - 1 else 0.0), at[1] - gap * row, at[2]), "ink", bevel=0.005) for row in range(rows)]


def sign_arrow(way, at, size=1.0, mat="yellow"):
    """way in degrees: 0 points up, 90 to the left."""
    card([plate(arrow(1.0 * size, 0.34 * size, 0.52 * size, 0.92 * size), 0.20, (0, 0, 0), mat, (0, 0, way), 0.035)], 14, -6, at=at)


def brush(yaw, pitch, roll, at, scale=1.0):
    """A flat brush with yellow paint on it; its origin is where the bristles touch."""
    parts = [plate([(-0.40, 0.0), (0.40, 0.0), (0.33, 0.62), (-0.33, 0.62)], 0.30, (0, -0.35, 0), "canvas", bevel=0.05),
             plate([(-0.42, -0.02), (0.42, -0.02), (0.38, 0.30), (-0.38, 0.30)], 0.33, (0, -0.42, 0), "yellow", bevel=0.07),
             box((0.84, 0.36, 0.38), (0, 0.42, 0), "steel", bevel=0.03),
             plate([(-0.38, 0.0), (0.38, 0.0), (0.20, 0.42), (0.15, 1.0), (0.19, 1.45), (0.0, 1.62), (-0.19, 1.45), (-0.15, 1.0),
                    (-0.20, 0.42)], 0.24, (0, 0.58, 0), "wood", bevel=0.07)]
    card(parts, yaw, pitch, roll, at, scale)


# -------------------------------------------------------------------------------------------------------------- file
@icon
def New():
    parts = sheet(1.45, 1.95, 0.46) + lines(0.8, 3, (-0.18, 0.42, 0.05))
    parts += [box((0.95, 0.32, 0.22), (0.52, -0.62, 0.24), "green", bevel=0.04), box((0.32, 0.95, 0.22), (0.52, -0.62, 0.24), "green", bevel=0.04)]
    card(parts, 16)


@icon
def Open():
    back = [(-1.1, -0.75), (1.1, -0.75), (1.1, 0.62), (0.05, 0.62), (-0.12, 0.84), (-0.95, 0.84), (-1.1, 0.68)]
    front = [(-1.1, -0.75), (1.05, -0.75), (1.42, 0.34), (-0.72, 0.34)]
    paper = [plate([(-0.85, -0.6), (0.85, -0.6), (0.85, 0.98), (-0.85, 0.98)], 0.05, (0.08, 0, 0.12), "paper", (0, 0, -5), 0.01)]
    card([plate(back, 0.10, (0, 0, 0), "folder", bevel=0.03)] + paper + lines(1.0, 2, (0.12, 0.72, 0.17), 0.22)
         + [plate(front, 0.10, (0, 0, 0.32), "folder", bevel=0.03)], 12)


@icon
def Save():
    body = [(-1, -1), (1, -1), (1, 0.72), (0.72, 1), (-1, 1)]
    card([plate(body, 0.24, (0, 0, 0), "blue", bevel=0.05),
          box((1.45, 0.98, 0.10), (0, -0.46, 0.12), "paper", bevel=0.015)] + lines(1.05, 3, (0, -0.2, 0.19), 0.26)
         + [box((1.12, 0.66, 0.12), (-0.10, 0.64, 0.12), "steel", bevel=0.02),
            box((0.26, 0.42, 0.06), (0.18, 0.64, 0.18), "ink", bevel=0.01)], 16)


# -------------------------------------------------------------------------------------------------------------- edit
@icon
def Undo():
    card([plate(arc_arrow(0.72, 0.36, -38, 168, 0.72, 1.12), 0.26, (0, 0, 0), "yellow", bevel=0.05)], 12)


@icon
def Redo():
    card([plate(arc_arrow(0.72, 0.36, 218, 12, 0.72, 1.12)[::-1], 0.26, (0, 0, 0), "yellow", bevel=0.05)], 12)


@icon
def Copy():
    card(sheet(1.25, 1.6, 0, "folder", (-0.34, 0.26, 0)) + sheet(1.25, 1.6, 0.4, "paper", (0.30, -0.26, 0.30))
         + lines(0.75, 4, (0.24, 0.08, 0.36), 0.25), 16)


@icon
def Delete():
    can = [(0.60, 0.0), (0.78, 1.45), (0.83, 1.47), (0.83, 1.55), (0.74, 1.55), (0.56, 0.05), (0.0, 0.05), (0.0, 0.0), (0.60, 0.0)]
    lathe(can[::-1], mat="steel")
    for step in range(20):
        angle = 2 * math.pi * step / 20
        box((0.05, 0.10, 1.15), (0.70 * math.cos(angle), 0.70 * math.sin(angle), 0.72), "dark", (0, 7, math.degrees(angle)), 0.015)
    group([lathe([(0.0, 0.24), (0.45, 0.20), (0.86, 0.06), (0.88, 0.0), (0.0, 0.0)], mat="red"),
           ring(0.17, 0.05, (0, 0, 0.27), "steel", (90, 0, 28))], (0.12, 0.16, 1.84), (-16, 14, 0))


@icon
def Enemy():
    tank(turn=24.0, hull="olive", mark=None)
    star_badge((1.05, -0.45, 3.0), 0.60)


@icon
def EnemyAI():
    card([plate([cog(1.15, 8, 0.24), circle(0.72)], 0.30, (0, 0, 0), "steel", bevel=0.05),
          plate(circle(0.80), 0.14, (0, 0, -0.04), "ink", bevel=0.02),
          plate(star(0.74, 0.45), 0.16, (0, 0, 0.12), "red", bevel=0.04)], 16)


@icon
def Objectives():
    face = [plate(circle(r), 0.10, (0, 0, 0.05 * i), m, bevel=0.012)
            for i, (r, m) in enumerate(((1.0, "red"), (0.76, "white"), (0.52, "red"), (0.27, "white")))]
    legs = [box((0.16, 1.5, 0.12), (way * 0.52, -0.72, -0.16), "wood", (0, 0, way * 14)) for way in (-1, 1)]
    card(face + legs, 20)


@icon
def Triggers():
    """Lightning strikes a speech bubble: something happens, and something follows."""
    bubble = [(-1.15, -0.45), (-0.62, -0.45), (-0.78, -1.05), (-0.10, -0.45), (1.15, -0.45), (1.15, 0.95), (-1.15, 0.95)]
    bolt = [(0.30, 1.35), (-0.48, 0.12), (-0.04, 0.12), (-0.26, -0.98), (0.56, 0.42), (0.10, 0.42), (0.62, 1.35)]
    card([plate(bubble, 0.16, (0, 0, 0), "steel", bevel=0.05),
          plate([(x * 0.86, (y - 0.25) * 0.80 + 0.25) for x, y in bubble], 0.10, (0, 0, 0.08), "paper", bevel=0.02),
          plate(bolt, 0.20, (0.05, 0.05, 0.26), "yellow", bevel=0.04)], 16)


@icon
def Intro():
    """A clapperboard with its arm open: the film before the mission."""
    def striped(width, height, at, turn):
        bars = [plate([(x, -height / 2), (x + 0.24, -height / 2), (x + 0.42, height / 2), (x + 0.18, height / 2)], 0.06,
                      (0, 0, 0.13), "paper", bevel=0.01) for x in (-0.98, -0.44, 0.10, 0.56)]
        board = plate([(-width / 2, -height / 2), (width / 2, -height / 2), (width / 2, height / 2), (-width / 2, height / 2)],
                      0.14, (0, 0, 0), "ink", bevel=0.03)
        return group([board] + bars, at, turn)
    slate = plate([(-1.10, -0.95), (1.10, -0.95), (1.10, 0.42), (-1.10, 0.42)], 0.16, (0, 0, 0), "steel", bevel=0.05)
    play = plate([(-0.34, -0.72), (0.52, -0.26), (-0.34, 0.20)], 0.14, (0, 0, 0.14), "yellow", bevel=0.03)
    card([slate, play, striped(2.2, 0.32, (0, 0.60, 0.02), (0, 0, 0)), striped(2.2, 0.32, (-0.06, 1.12, 0.02), (0, 0, 16))], 16)


@icon
def Paint():
    blot = [(1.05 * (1 + 0.13 * math.sin(3 * a) + 0.08 * math.sin(7 * a)) * math.cos(a),
             0.46 * (1 + 0.13 * math.cos(4 * a)) * math.sin(a)) for a in [2 * math.pi * i / 60 for i in range(60)]]
    card([plate(blot, 0.10, (-0.35, -0.95, 0), "yellow", bevel=0.03)], 0)
    brush(12, -4, -42, (-0.22, -0.52, 0.8))


@icon
def Starts():
    lathe([(0.0, 0.16), (0.50, 0.15), (0.62, 0.05), (0.62, 0.0), (0.0, 0.0)], mat="steel")
    rod(0.075, 2.4, (0, 0, 1.2), "steel")
    ball(0.14, (0, 0, 2.45), "brass")
    count = 24
    top = [(1.6 * i / count, 0.11 * math.sin(5.2 * i / count)) for i in range(count + 1)]
    flag = [(x, y - 1.05) for x, y in top] + [(1.22, -0.55)] + [(x, y) for x, y in top[::-1]]
    card([plate(flag, 0.10, (0.04, 0, 0), "blue", bevel=0.025)], 14, -4, at=(0, 1.90, 0.05))


@icon
def Light():
    parts = [ball(0.58, (0, 0, 0), "sun", (1, 1, 0.5))]
    for ray in range(8):
        angle = 45.0 * ray
        long = 0.44 if ray % 2 == 0 else 0.34
        turn = math.radians(angle)
        parts.append(plate([(-0.19, 0.0), (0.19, 0.0), (0, long)], 0.20, (-0.74 * math.sin(turn), 0.74 * math.cos(turn), 0), "yellow",
                           (0, 0, angle), 0.03))
    parts.append(ring(0.60, 0.055, (0, 0, 0), "brass"))
    card(parts, 16)


@icon
def LocalFog():
    """Fir tops that stand out of flat banks of fog over a square of ground."""
    ground(lambda x, y: 0.0)
    for x, y, height in ((-0.45, 0.45, 1.75), (0.42, 0.30, 1.45)):
        fir(height, (x, y, 0), 0.42)
    for x, y, z, long in ((0.10, 0.05, 0.62, 0.80), (-0.25, -0.35, 0.40, 0.72), (0.35, -0.55, 0.20, 0.66), (-0.50, -0.70, 0.12, 0.45)):
        ball(long, (x, y, z), "white", (1.25, 0.62, 0.20))


@icon
def Map():
    parts = []
    for panel in range(3):
        lean = 24 if panel % 2 == 0 else -24
        wide = 0.72
        parts.append(box((wide, 1.55, 0.05), ((panel - 1) * wide * 0.92, 0, 0), "paper", (0, lean, 0), 0.008))
        land = [(-0.30, -0.65), (0.30, -0.65 + 0.3 * (panel % 2)), (0.30, 0.1 + 0.2 * panel), (-0.30, 0.45 - 0.25 * (panel % 2))]
        parts.append(group([plate(land, 0.03, (0, 0, 0.045), "fir", bevel=0.004)], ((panel - 1) * wide * 0.92, 0, 0), (0, lean, 0)))
    parts.append(plate([cog(0.60, 8, 0.26), circle(0.22, 32)], 0.24, (0.72, -0.62, 0.55), "steel", bevel=0.04))
    card(parts, 10)


# -------------------------------------------------------------------------------------------------------------- game
@icon
def Check():
    tick = [(-0.72, 0.02), (-0.42, 0.32), (-0.10, 0.0), (0.72, 0.92), (1.02, 0.62), (-0.10, -0.62)]
    card([box((1.55, 2.0, 0.12), (0, 0, 0), "wood", bevel=0.04), box((1.30, 1.66, 0.06), (0, -0.08, 0.08), "paper", bevel=0.01),
          box((0.72, 0.30, 0.18), (0, 0.95, 0.10), "steel", bevel=0.04)]
         + [plate(tick[::-1], 0.22, (0.12, -0.32, 0.30), "green", bevel=0.045)], 16)


@icon
def Play():
    outer, inner = [(-0.80, -1.0), (1.02, 0.0), (-0.80, 1.0)], [(-0.60, -0.68), (0.62, 0.0), (-0.60, 0.68)]
    card([plate([outer], 0.24, (0, 0, 0), "steel", bevel=0.07), plate([inner], 0.20, (0, 0, 0.14), "green", bevel=0.06)], 16)


@icon
def Exit():
    card([plate([[(-0.85, -1.1), (0.85, -1.1), (0.85, 1.1), (-0.85, 1.1)], [(-0.62, -0.98), (0.62, -0.98), (0.62, 0.88), (-0.62, 0.88)]],
                0.20, (0, 0, 0), "steel", bevel=0.03),
          box((1.25, 1.9, 0.02), (0, -0.05, -0.08), "ink", bevel=0.0),
          group([box((0.95, 1.84, 0.09), (0.475, 0, 0), "wood", bevel=0.02), box((0.60, 0.62, 0.05), (0.48, 0.42, 0.05), "darkwood", bevel=0.02),
                 box((0.60, 0.62, 0.05), (0.48, -0.40, 0.05), "darkwood", bevel=0.02)], (-0.62, -0.05, 0.10), (0, -58, 0)),
          plate(arrow(1.25, 0.34, 0.56, 0.98), 0.22, (0.62, -0.18, 0.55), "red", (0, 0, -90), 0.04)], 8)


# ----------------------------------------------------------------------------------------------------------- terrain
@icon
def Raise():
    ground(lambda x, y: bump(x, y, (0, 0), 0.95, 0.75, 2.2), bottom=-0.3)
    sign_arrow(0, (0.0, 1.18, 3.0), 1.15)


@icon
def Lower():
    ground(lambda x, y: -bump(x, y, (0, 0), 0.92, 0.72, 1.6), lambda x, y, z, steep: SOIL if z < -0.25 else GRASS, bottom=-0.85)
    sign_arrow(180, (0.0, 0.62, 3.0), 1.15)


@icon
def Smooth():
    ground(lambda x, y: 0.42 * math.cos(1.5 * x) * math.cos(1.5 * y), bottom=-0.3)
    group([box((1.5, 0.72, 0.06), (0, 0, 0), "steel", bevel=0.02), rod(0.05, 0.30, (-0.35, 0, 0.18), "dark"), rod(0.05, 0.30, (0.35, 0, 0.18), "dark"),
           rod(0.12, 1.15, (0, 0, 0.36), "wood", (0, 90, 0), 0.05)], (0.05, -0.12, 0.74), (24, 0, -18), 1.2)


@icon
def Flatten():
    ground(lambda x, y: 0.0, bottom=-0.35)
    box((1.05, 1.05, 0.20), (0, 0, 0.12), "steel", bevel=0.04)
    rod(0.17, 0.25, (0, 0, 0.32), "dark", bevel=0.03)
    rod(0.09, 1.6, (0, 0, 1.0), "wood")
    group([rod(0.10, 0.95, (0, 0, 0), "wood", (0, 90, 0), 0.03)], (0, 0, 1.80), (0, 0, -20))


@icon
def Roughen():
    peaks = [(-0.55, -0.45, 0.42, 0.75), (0.45, -0.55, 0.42, 0.62), (0.05, 0.10, 0.46, 1.15), (-0.60, 0.50, 0.42, 0.95), (0.62, 0.45, 0.42, 0.85)]

    def height(x, y):
        return max(0.0, max(h * (1 - math.hypot(x - a, y - b) / r) for a, b, r, h in peaks))
    ground(height, lambda x, y, z, steep: ROCK if z > 0.10 else GRASS, bottom=-0.35)


@icon
def Ramp():
    ground(lambda x, y: 0.55 + 0.55 * max(-1.0, min(1.0, x * 1.35)), lambda x, y, z, steep: (0.42, 0.29, 0.14) if steep > 0.2 else GRASS, bottom=-0.25)
    slope = math.degrees(math.atan(0.55 * 1.35))
    group([plate(arrow(1.45, 0.36, 0.60, 1.05), 0.10, (0, 0, 0), "yellow", (0, 0, -90), 0.03)], (-0.02, 0, 0.66), (0, -slope, 0))


def step(x, low, high):
    return low + (high - low) * max(0.0, min(1.0, (x + 0.12) / 0.14))


@icon
def CliffUp():
    ground(lambda x, y: step(x, 0.0, 0.85), lambda x, y, z, steep: ROCK if steep > 0.6 else GRASS, bottom=-0.3)
    sign_arrow(0, (0.52, 0.78, 3.0), 0.95)


@icon
def CliffDown():
    ground(lambda x, y: step(-x - 0.1, -0.75, 0.10), lambda x, y, z, steep: ROCK if steep > 0.6 else GRASS, bottom=-1.0)
    sign_arrow(180, (0.52, 0.30, 3.0), 0.95)


@icon
def RoundBrush():
    ground(lambda x, y: 0.0, bottom=-0.22)
    ring(0.68, 0.10, (0, 0, 0.08), "glow")


@icon
def SquareBrush():
    ground(lambda x, y: 0.0, bottom=-0.22)
    outer = [(-0.76, -0.76), (0.76, -0.76), (0.76, 0.76), (-0.76, 0.76)]
    plate([outer, [(x * 0.72, y * 0.72) for x, y in outer]], 0.16, (0, 0, 0.08), "glow", bevel=0.03)


@icon
def FlattenAll():
    ground(lambda x, y: 0.0, bottom=-0.22)
    rod(0.62, 1.35, (0, 0.05, 0.64), "steel", (0, 90, 0), 0.04)
    for way in (-1, 1):
        rod(0.40, 0.05, (way * 0.70, 0.05, 0.64), "dark", (0, 90, 0), 0.01)
        box((0.10, 1.25, 0.14), (way * 0.80, -0.50, 0.70), "red", (-14, 0, 0))
    box((1.75, 0.14, 0.14), (0, -1.10, 0.86), "red")


@icon
def Mirror():
    half = [(-0.95, 0.22), (0.95, 0.22), (-0.95, 1.10)]
    turned = [(-x, -y) for x, y in half]
    card([plate(half, 0.20, (0, 0, 0), "steel", bevel=0.04), plate(turned, 0.20, (0, 0, 0), "yellow", bevel=0.04)]
         + [box((0.34, 0.10, 0.14), (-0.94 + 0.47 * i, 0, 0), "red", bevel=0.02) for i in range(5)], 14)


@icon
def MirrorOptions():
    half = [(-0.95, 0.22), (0.95, 0.22), (-0.95, 1.10)]
    turned = [(-x, -y) for x, y in half]
    card([plate(half, 0.20, (0, 0, 0), "steel", bevel=0.04), plate(turned, 0.20, (0, 0, 0), "yellow", bevel=0.04),
          plate([cog(0.66, 8, 0.26), circle(0.25, 32)], 0.26, (0.58, -0.62, 0.35), "steel", bevel=0.04)]
         + [box((0.34, 0.10, 0.14), (-0.94 + 0.47 * i, 0, 0), "red", bevel=0.02) for i in range(5)], 14)


@icon
def View():
    """An eye."""
    steps = [-1.0 + 0.1 * i for i in range(21)]
    lid = [(1.10 * x, 0.72 * (1.0 - x * x)) for x in steps] + [(1.10 * x, -0.72 * (1.0 - x * x)) for x in steps[-2:0:-1]]
    inner = [(0.84 * x, 0.72 * y) for x, y in lid]
    card([plate(lid, 0.22, (0, 0, 0), "yellow", bevel=0.04), plate(inner, 0.10, (0, 0, 0.12), "white", bevel=0.02),
          plate(circle(0.42), 0.12, (0, 0, 0.18), "blue", bevel=0.03), plate(circle(0.20), 0.10, (0, 0, 0.27), "ink", bevel=0.02),
          ball(0.08, (-0.13, 0.14, 0.33), "white")], 10)


@icon
def Points():
    ground(lambda x, y: 0.0, bottom=-0.2)
    ring(0.52, 0.09, (0, 0, 0.05), "white")
    lathe([(0.0, 0.0), (0.10, 0.12), (0.46, 0.95), (0.50, 1.18), (0.40, 1.44), (0.20, 1.60), (0.0, 1.64)][::-1], (0, 0, 0.06), "yellow")
    card([plate(circle(0.21), 0.10, (0, 0, 0), "ink", bevel=0.02)], 0, 0, at=(0, 0.92, 0.62))


def road_line(y):
    return 0.42 * math.sin(2.1 * y)


def road_color(x, y, z, steep):
    off = abs(x - road_line(y))
    if off > 0.40:
        return GRASS
    return (0.16, 0.10, 0.055) if 0.13 < off < 0.27 else (0.50, 0.37, 0.21)


@icon
def Roads():
    ground(lambda x, y: -0.05 if abs(x - road_line(y)) < 0.40 else 0.0, road_color, bottom=-0.3, count=120)
    for y in (-0.62, 0.62):
        rod(0.13, 0.16, (road_line(y), y, 0.10), "yellow", bevel=0.03)


@icon
def LevelRoad():
    ground(lambda x, y: 0.0 if abs(x) < 0.46 else 0.55 * min(1.0, (abs(x) - 0.46) / 0.25),
           lambda x, y, z, steep: road_color(x + road_line(y), y, z, steep) if abs(x) < 0.40 else (SOIL if steep > 0.6 else GRASS),
           bottom=-0.3, count=120)
    sign_arrow(180, (0.0, 0.30, 3.0), 0.95)


@icon
def Fill():
    bucket = [(0.52, 0.0), (0.74, 1.25), (0.79, 1.27), (0.79, 1.34), (0.70, 1.34), (0.0, 1.22), (0.0, 0.0), (0.52, 0.0)]
    pail = group([lathe(bucket[::-1], mat="steel"), rod(0.70, 0.05, (0, 0, 1.31), "yellow"), ring(0.76, 0.05, (0, 0, 1.33), "steel")])
    pail.rotation_euler = (math.radians(-90), 0, 0)
    pour = [(-0.30, 0.45), (0.02, 0.62), (0.18, 0.30), (0.20, -0.75), (0.42, -1.05), (0.30, -1.25), (-0.62, -1.25), (-0.70, -1.05),
            (-0.36, -0.75), (-0.34, 0.0)]
    card([pail], 0, 34, 52, (0.75, -0.55, 0))
    card([plate(pour[::-1], 0.26, (0, 0, 0), "yellow", bevel=0.10)], 10, -4, at=(-0.66, -0.05, 0.9))


@icon
def Slopes():
    def height(x, y):
        return 0.95 * max(0.0, min(1.0, (0.92 - max(abs(x), abs(y))) / 0.46))
    ground(height, lambda x, y, z, steep: (0.85, 0.40, 0.02) if steep > 0.6 else GRASS, bottom=-0.25)
    brush(12, -4, -42, (-0.12, -0.10, 3.0), 0.80)


# -------------------------------------------------------------------------------------------------- selected objects
def turned_crate(arrow):
    """A crate with the arrow over it, as seen from above: left turns against the clock."""
    crate(1.25)
    card([plate(arrow, 0.22, (0, 0, 0), "yellow", bevel=0.05)], 8, -4, at=(0, 0.72, 2.2))


@icon
def TurnLeft():
    turned_crate(arc_arrow(1.0, 0.30, 2, 150, 0.62, 0.95))


@icon
def TurnRight():
    turned_crate(arc_arrow(1.0, 0.30, 178, 30, 0.62, 0.95)[::-1])


@icon
def Bigger():
    crate(1.75)
    sign_arrow(-45, (1.30, 2.02, 3.0), 1.0)
    sign_arrow(135, (-1.30, -0.62, 3.0), 1.0)


@icon
def Smaller():
    crate(0.85)
    sign_arrow(135, (0.98, 1.38, 3.0), 1.25)
    sign_arrow(-45, (-0.98, -0.56, 3.0), 1.25)


@icon
def Lift():
    ground(lambda x, y: 0.0, bottom=-0.18, half=0.9)
    crate(0.85, (-0.12, 0, 0.75))
    sign_arrow(0, (1.05, 0.72, 3.0), 1.15)


@icon
def Sink():
    ground(lambda x, y: 0.0, bottom=-0.18, half=0.9)
    crate(0.95, (-0.12, 0, -0.52))
    sign_arrow(180, (0.95, 0.62, 3.0), 1.15)


@icon
def Deselect():
    parts = []
    for a in (-1, 1):
        for b in (-1, 1):
            corner = [(0, 0), (0.62, 0), (0.62, 0.20), (0.20, 0.20), (0.20, 0.62), (0, 0.62)]
            shape = [(a * (x - 1), b * (y - 1)) for x, y in corner]
            parts.append(plate(shape if a * b > 0 else shape[::-1], 0.18, (0, 0, 0), "steel", bevel=0.03))
    parts += [box((1.15, 0.28, 0.22), (0, 0, 0.05), "red", (0, 0, way), 0.04) for way in (45, -45)]
    card(parts, 14)


# ------------------------------------------------------------------------------------------------------ enemy forces
@icon
def Guard():
    for row, (count, z) in enumerate(((3, 0.16), (2, 0.46))):
        for bag in range(count):
            ball(0.40, ((bag - (count - 1) / 2) * 0.70, 0, z), "sack", (1.0, 0.72, 0.46))
    helmet = [(0.0, 0.72), (0.22, 0.69), (0.42, 0.58), (0.56, 0.38), (0.63, 0.14), (0.72, 0.0), (0.66, -0.02), (0.0, 0.02)]
    group([lathe(helmet, mat="olive")], (0, -0.04, 0.72), (-6, 0, 0), 1.15)
    card([plate(star(0.30, 0.45), 0.08, (0, 0, 0), "red", bevel=0.02)], 6, -20, at=(-0.05, 0.88, 1.2))


@icon
def Patrol():
    ground(lambda x, y: 0.0, bottom=-0.2)
    for x, y in ((-0.62, 0.45), (0.62, -0.45)):
        rod(0.05, 0.85, (x, y, 0.42), "steel")
        ball(0.27, (x, y, 0.98), "red")
    angle = math.degrees(math.atan2(-0.9, 1.24))
    half = arrow(0.80, 0.22, 0.40, 0.62)
    for way in (-90, 90):
        group([plate(half, 0.09, (0.36 if way < 0 else -0.36, 0, 0), "yellow", (0, 0, way), 0.02)], (0, 0, 0.06), (0, 0, angle))


@icon
def AttackWave():
    shape = [(-1.15, -0.62), (0.10, -0.34), (0.10, -0.78), (1.15, 0.0), (0.10, 0.78), (0.10, 0.34), (-1.15, 0.62), (-0.72, 0.0)]
    card([plate([(x * 1.0, y * 1.0) for x, y in shape], 0.20, (0, 0, 0), "white", bevel=0.04),
          plate([(x * 0.82 + 0.02, y * 0.72) for x, y in shape], 0.16, (0, 0, 0.13), "red", bevel=0.04)], 14, -8, 24)


@icon
def AirDrop():
    dome = [(0.0, 1.0), (0.35, 0.95), (0.72, 0.76), (0.98, 0.46), (1.12, 0.08), (1.06, 0.06), (0.90, 0.40), (0.0, 0.85)]
    lathe(dome, (0, 0, 1.15), "canvas")
    for gore in range(6):
        angle = 60 * gore + 12
        strip = lathe([(0.0, 1.02), (0.36, 0.97), (0.74, 0.77), (1.0, 0.47), (1.14, 0.07), (1.10, 0.07)], (0, 0, 1.15), "red")
        cut = strip.data
        keep = [p.index for p in cut.polygons if abs(((math.degrees(math.atan2(p.center.y, p.center.x)) - angle + 540) % 360) - 180) < 15]
        faces = [tuple(cut.polygons[i].vertices) for i in keep]
        mesh = bpy.data.meshes.new("Strip")
        mesh.from_pydata([tuple(v.co) for v in cut.vertices], [], faces)
        strip.data = mesh
        finish(strip, "red", 60)
        x, y = 1.08 * math.cos(math.radians(angle)), 1.08 * math.sin(math.radians(angle))
        base.aim(rod(0.028, 1.02, (0, 0, 0), "canvas"), (x * 0.66, y * 0.66, 0.86), (x * 0.66, y * 0.66, 0.78))
    crate(0.66, (0, 0, -0.15))


@icon
def PlayerUnits():
    tank(turn=24.0, hull="steel", mark=None)
    card([box((0.95, 0.32, 0.24), mat="green", bevel=0.04), box((0.32, 0.95, 0.24), mat="green", bevel=0.04)], 6, -20,
         at=(1.05, -0.45, 3.0))


# ------------------------------------------------------------------------------------------------------ kinds of map
@icon
def KindSkirmish():
    token("blue", (-0.62, 0.32, 0))
    token("red", (0.62, -0.32, 0))


@icon
def KindCoop():
    token("red", (0.36, 0.95, 0.0), 1.12)
    token("blue", (-0.62, 0.0, 0), 0.95)
    token("blue", (0.52, -0.55, 0), 0.95)


@icon
def KindMission():
    face = [plate(circle(r), 0.10, (0, 0, 0.05 * i), m, bevel=0.012)
            for i, (r, m) in enumerate(((0.80, "red"), (0.58, "white"), (0.34, "red")))]
    card(face, 18, at=(0.62, 1.05, -1.5))
    token("blue", (-0.42, -0.1, 0), 1.0)


# --------------------------------------------------------------------------------------- units with an owner, doodads
@icon
def Units():
    tank((-0.10, 0.12, 0), 24.0, "olive", None, 1.0)
    rod(0.05, 1.75, (0.72, 0.55, 0.90), "steel")
    flag = [(0.0, 0.0), (0.95, 0.10), (0.95, 0.72), (0.0, 0.62)]
    card([plate(flag, 0.07, (0, 0, 0), "blue", bevel=0.02)], 6, -4, at=(0.40, 0.55, 1.22), scale=1.15)


@icon
def Doodads():
    ground(lambda x, y: 0.0, bottom=-0.2)
    # A painted cross on the ground, with a barrel that only stands there.
    for way in (45, -45):
        box((1.45, 0.30, 0.03), (-0.18, -0.16, 0.02), "white", (0, 0, way), 0.005)
    barrel = [(0.0, 0.92), (0.30, 0.92), (0.34, 0.88), (0.34, 0.62), (0.37, 0.59), (0.34, 0.56), (0.34, 0.32), (0.37, 0.29),
              (0.34, 0.26), (0.34, 0.02), (0.0, 0.0)]
    lathe(barrel, (0.50, 0.48, 0.02), "red")


# --------------------------------------------------------------------------------------------------- trigger editor
BUBBLE = [(-1.15, -0.45), (-0.62, -0.45), (-0.78, -1.05), (-0.10, -0.45), (1.15, -0.45), (1.15, 0.95), (-1.15, 0.95)]
BOLT = [(0.30, 1.35), (-0.48, 0.12), (-0.04, 0.12), (-0.26, -0.98), (0.56, 0.42), (0.10, 0.42), (0.62, 1.35)]


def bubble(face):
    """A speech bubble with a steel rim."""
    return [plate(BUBBLE, 0.16, (0, 0, 0), "steel", bevel=0.05),
            plate([(x * 0.86, (y - 0.25) * 0.80 + 0.25) for x, y in BUBBLE], 0.10, (0, 0, 0.08), face, bevel=0.02)]


def plus(at, size=0.95, mat="green"):
    return [box((size, size * 0.34, 0.24), at, mat, bevel=0.04), box((size * 0.34, size, 0.24), at, mat, bevel=0.04)]


@icon
def TriggerTime():
    card([plate(circle(1.0), 0.20, (0, 0, 0), "steel", bevel=0.06), plate(circle(0.80), 0.10, (0, 0, 0.10), "paper", bevel=0.01)]
         + [box((0.09, 0.20, 0.05), (0.63 * math.sin(math.pi * i / 2), 0.63 * math.cos(math.pi * i / 2), 0.17), "ink",
                (0, 0, -90 * i), 0.005) for i in range(4)]
         + [box((0.15, 0.62, 0.08), (0, 0.24, 0.22), "ink", bevel=0.02), box((0.50, 0.15, 0.08), (0.18, 0, 0.26), "red", bevel=0.02),
            plate(circle(0.13), 0.12, (0, 0, 0.28), "brass", bevel=0.02)], 14)


@icon
def TriggerUnits():
    """A steel helmet with a star: soldiers of any side."""
    helmet = [(0.0, 0.72), (0.22, 0.69), (0.42, 0.58), (0.56, 0.38), (0.63, 0.14), (0.72, 0.0), (0.66, -0.02), (0.0, 0.02)]
    group([lathe(helmet, mat="olive")], (0, 0, 0), (-8, 0, 0), 1.5)
    card([plate(star(0.36, 0.45), 0.10, (0, 0, 0), "white", bevel=0.02)], 4, -24, at=(0.0, 0.42, 1.6))


@icon
def TriggerResources():
    for x, y, tall, wide, lean in ((-0.05, 0.15, 1.75, 0.34, 0), (-0.50, -0.05, 1.10, 0.26, -16), (0.32, -0.05, 1.05, 0.24, 18)):
        group([rod(wide, tall * 0.72, (0, 0, tall * 0.36), "green", sides=6),
               rod(wide, tall * 0.28, (0, 0, tall * 0.86), "green", top=0.03, sides=6)], (x, y, 0), (0, lean, 0))
    for x, y, z in ((0.62, -0.62, 0.0), (0.10, -0.78, 0.0), (0.36, -0.70, 0.30)):
        box((0.46, 0.86, 0.26), (x, y, z + 0.13), "steel", (0, 0, 12), 0.05)


@icon
def TriggerMessage():
    card(bubble("paper") + lines(1.35, 3, (0, 0.62, 0.17), 0.36, 0.14), 16)


@icon
def TriggerNew():
    card([plate(BOLT, 0.22, (-0.30, 0.10, 0), "yellow", bevel=0.05)] + plus((0.62, -0.55, 0.22), 1.05), 14)


@icon
def TriggerFolder():
    back = [(-1.1, -0.75), (1.1, -0.75), (1.1, 0.62), (0.05, 0.62), (-0.12, 0.84), (-0.95, 0.84), (-1.1, 0.68)]
    card([plate(back, 0.12, (0, 0, 0), "folder", bevel=0.03),
          plate([(-1.1, -0.75), (1.1, -0.75), (1.1, 0.40), (-1.1, 0.40)], 0.14, (0, 0, 0.16), "yellow", bevel=0.04)], 14)


@icon
def TriggerComment():
    card(bubble("green") + [box((0.17, 1.0, 0.10), (x, 0.24, 0.18), "white", (0, 0, -20), 0.02) for x in (-0.24, 0.24)], 16)


@icon
def TriggerEvent():
    card([plate(circle(1.0), 0.18, (0, 0, 0), "steel", bevel=0.05), plate(circle(0.82), 0.10, (0, 0, 0.09), "ink", bevel=0.01),
          plate([(x * 0.86 - 0.05, y * 0.86 - 0.16) for x, y in BOLT], 0.18, (0, 0, 0.24), "yellow", bevel=0.04)], 14)


@icon
def TriggerCondition():
    hook = arc_arrow(0.34, 0.24, 175, -62, 0.01, 0.24)
    card([plate(circle(1.0), 0.18, (0, 0, 0), "steel", bevel=0.05), plate(circle(0.82), 0.10, (0, 0, 0.09), "blue", bevel=0.01),
          plate(hook[::-1], 0.14, (0, 0.24, 0.20), "white", bevel=0.02),
          box((0.24, 0.34, 0.14), (0.04, -0.22, 0.20), "white", bevel=0.02), box((0.25, 0.25, 0.14), (0.04, -0.58, 0.20), "white", bevel=0.03)], 14)


@icon
def TriggerAction():
    card([plate([cog(1.05, 8, 0.24), circle(0.50)], 0.26, (0, 0, 0), "steel", bevel=0.05),
          plate([(-0.42, -0.72), (0.95, 0.0), (-0.42, 0.72)], 0.24, (0.05, 0, 0.26), "green", bevel=0.06)], 14)


@icon
def TriggerVariable():
    """A counting frame: a number that goes up and down."""
    frame = [plate([(-1.05, -0.95), (1.05, -0.95), (1.05, 0.95), (-1.05, 0.95)], 0.20, (0, 0, 0), "wood", bevel=0.05),
             plate([(-0.84, -0.74), (0.84, -0.74), (0.84, 0.74), (-0.84, 0.74)], 0.10, (0, 0, 0.09), "ink", bevel=0.01)]
    beads = []
    for y, left, mat in ((0.46, 3, "yellow"), (0.0, 1, "green"), (-0.46, 2, "red")):
        beads.append(box((1.70, 0.07, 0.07), (0, y, 0.24), "steel", bevel=0.01))
        for bead in range(4):
            x = -0.62 + 0.31 * bead if bead < left else 0.62 - 0.31 * (3 - bead)
            beads.append(plate(circle(0.20), 0.24, (x * 1.02, y, 0.26), mat, bevel=0.06))
    card(frame + beads, 14)


@icon
def TriggerBranch():
    """One way that becomes two: Then and Else."""
    trunk = plate([(-0.20, -1.10), (0.20, -1.10), (0.20, -0.12), (0.0, 0.10), (-0.20, -0.12)], 0.24, (0, 0, 0), "steel", bevel=0.05)
    ways = [plate(arrow(1.35, 0.38, 0.62, 1.05), 0.26, (way * 0.52, 0.42, 0.06), mat, (0, 0, -way * 45), 0.05)
            for way, mat in ((-1, "green"), (1, "red"))]
    card([trunk] + ways + [plate(circle(0.27), 0.30, (0, -0.10, 0.10), "brass", bevel=0.05)], 12)


@icon
def TriggerTemplates():
    card(sheet(1.25, 1.6, 0, "folder", (-0.34, 0.26, 0)) + sheet(1.25, 1.6, 0.0, "paper", (0.30, -0.26, 0.30))
         + [plate([(x * 0.66 + 0.26, y * 0.60 - 0.36) for x, y in BOLT], 0.14, (0, 0, 0.46), "yellow", bevel=0.03)], 16)


@icon
def TriggerCut():
    parts = []
    for way in (-1, 1):
        blade = [(-0.13, -0.30), (0.13, -0.30), (0.15, 0.60), (0.0 - way * 0.10, 1.45), (-0.15, 0.60)]
        parts.append(group([plate(blade, 0.09, (0, 0, 0), "steel", bevel=0.015),
                            ring(0.33, 0.11, (way * 0.10, -0.62, 0), "red")], (0, 0, 0.06 * way), (0, 0, way * 24)))
    card(parts + [rod(0.10, 0.30, (0, 0, 0.04), "brass", bevel=0.02)], 14)


@icon
def TriggerPaste():
    card([box((1.50, 1.95, 0.12), (-0.18, 0.12, 0), "wood", bevel=0.04), box((0.72, 0.30, 0.18), (-0.18, 1.06, 0.10), "steel", bevel=0.04)]
         + sheet(1.20, 1.45, 0.36, "paper", (0.26, -0.30, 0.20)) + lines(0.75, 4, (0.20, 0.02, 0.26), 0.24, 0.09), 16)


@icon
def TriggerEnable():
    ringed = arc_arrow(0.80, 0.30, 120, 420, 0.01, 0.30, 60)
    card([plate(ringed, 0.24, (0, 0, 0), "green", bevel=0.05), box((0.30, 0.95, 0.26), (0, 0.62, 0.02), "green", bevel=0.05)], 12)


def moved_line(way):
    """A line of a list with an arrow above or below it."""
    card([box((1.7, 0.34, 0.20), (0, -way * 0.95, 0), "steel", bevel=0.05),
          plate(arrow(1.45, 0.52, 0.78, 1.35), 0.24, (0, way * 0.12, 0.06), "yellow", (0, 0, 0 if way > 0 else 180), 0.05)], 12)


@icon
def TriggerUp():
    moved_line(1)


@icon
def TriggerDown():
    moved_line(-1)


# --------------------------------------------------------------------------------- badges on the pictures of the objects
# Drawn at 14 px at 1280x720: flat, seen from the front, one bright colour each and no wear. The game puts them on a dark
# plate. The three tanks differ in size, colour and number of bars.
def fact_paint(name, color):
    return paint("Fact" + name, color, 0.4, 0.55, wear=0.0, dirt=0.12)


def fact_card(parts):
    """An unseen frame keeps all badges at one scale, so that the small tank stays small."""
    frame = box((2.0, 2.0, 0.02), (0, 0, -0.3), "ink", bevel=0.0)
    frame.hide_render = True
    card(parts + [frame], 0, 0)


def crushing_tank(bars, half, hull, turret, gun, mat):
    """Steps of 0.14, one pixel. half: half the length; hull: its height; turret: (width, height); gun: (thickness, reach)."""
    ground_line, (wide, tall), (thick, reach) = -0.42, turret, gun
    deck, rear = ground_line + hull, -half * 0.62
    side = [(-half + 0.16, ground_line), (half - 0.16, ground_line), (half, ground_line + hull * 0.55), (half - 0.08, deck),
            (-half + 0.04, deck), (-half, ground_line + hull * 0.55)]
    top = [(rear, deck - 0.02), (rear + wide, deck - 0.02), (rear + wide - 0.05, deck + tall), (rear + 0.05, deck + tall)]
    start = rear + wide - 0.1
    parts = [plate(side, 0.16, (0, 0, 0), mat, bevel=0.01), plate(top, 0.16, (0, 0, 0), mat, bevel=0.01),
             box((reach - start, thick, 0.14), ((reach + start) / 2, deck + tall - thick / 2 - 0.04, 0), mat, bevel=0.01)]
    parts += [box((0.46, 0.26, 0.16), ((bar - (bars - 1) / 2) * 0.70, -0.87, 0), mat, bevel=0.01) for bar in range(bars)]
    fact_card(parts)


@icon
def FactCrushLight():
    crushing_tank(1, 0.72, 0.44, (0.58, 0.44), (0.15, 0.86), fact_paint("Light", (0.30, 0.78, 0.10)))


@icon
def FactCrushMedium():
    crushing_tank(2, 0.88, 0.56, (0.72, 0.50), (0.16, 1.0), fact_paint("Medium", (0.95, 0.62, 0.02)))


@icon
def FactCrushHeavy():
    crushing_tank(3, 1.0, 0.70, (0.92, 0.60), (0.24, 1.0), fact_paint("Heavy", (0.90, 0.07, 0.03)))


@icon
def FactDestructible():
    """An explosion: uneven, or it reads as the sun."""
    reach = (1.10, 0.74, 1.02, 0.80, 1.12, 0.66, 1.0, 0.86)
    burst = []
    for spike, length in enumerate(reach):
        for turn, radius in ((0.0, length), (0.5, 0.46)):
            angle = 2 * math.pi * (spike + turn + 0.42) / len(reach)
            burst.append((radius * math.sin(angle), radius * math.cos(angle)))
    fact_card([plate(burst, 0.14, (0, 0, 0), fact_paint("Blast", (0.95, 0.24, 0.01)), bevel=0.01),
               plate([(x * 0.52, y * 0.52) for x, y in burst], 0.10, (0, 0, 0.12), fact_paint("Core", (1.0, 0.80, 0.12)), bevel=0.01)])


@icon
def FactCover():
    """A shield."""
    shape = [(0.0, 1.0), (0.42, 0.80), (0.86, 0.72), (0.84, 0.05), (0.62, -0.46), (0.30, -0.80), (0.0, -1.0)]
    outline = [(x, y) for x, y in shape] + [(-x, y) for x, y in shape[-2:0:-1]]
    fact_card([plate(outline[::-1], 0.14, (0, 0, 0), fact_paint("Rim", (0.72, 0.86, 0.95)), bevel=0.02),
               plate([(x * 0.70, y * 0.72) for x, y in outline][::-1], 0.10, (0, 0, 0.12), fact_paint("Shield", (0.03, 0.26, 0.85)), bevel=0.01)])


SPEAKER = [(-1.05, -0.36), (-0.66, -0.36), (-0.12, -0.88), (-0.12, 0.88), (-0.66, 0.36), (-1.05, 0.36)]


def sound_wave(radius, mat):
    """A bow to the right of the speaker, two pixels thick."""
    center, half, reach = -0.20, 0.13, math.radians(48)
    turns = [reach * (step / 8.0 - 1.0) for step in range(17)]
    bow = [((radius + half) * math.cos(turn) + center, (radius + half) * math.sin(turn)) for turn in turns] \
        + [((radius - half) * math.cos(turn) + center, (radius - half) * math.sin(turn)) for turn in reversed(turns)]
    return plate(bow, 0.12, (0, 0, 0), mat, bevel=0.01)


@icon
def FactSoundLoop():
    """A green speaker with waves: a sound that goes on."""
    green = fact_paint("SoundLoop", (0.04, 0.85, 0.22))
    fact_card([plate(SPEAKER, 0.14, (0, 0, 0), green, bevel=0.01), sound_wave(0.62, green), sound_wave(1.12, green)])


@icon
def FactSoundDeath():
    """A yellow speaker with a red burst: one bang when the object goes down."""
    burst = []
    for spike in range(7):
        for turn, radius in ((0.0, 0.62), (0.5, 0.26)):
            angle = 2 * math.pi * (spike + turn + 0.25) / 7
            burst.append((0.52 + radius * math.sin(angle), radius * math.cos(angle)))
    fact_card([plate(SPEAKER, 0.14, (0, 0, 0), fact_paint("SoundDeath", (1.0, 0.72, 0.03)), bevel=0.01),
               plate(burst, 0.12, (0, 0, 0.12), fact_paint("SoundBurst", (0.95, 0.04, 0.02)), bevel=0.01)])


# ------------------------------------------------------------------------------------- badges of the map check, tutorial
def exclamation(top, low, mat):
    """A bar that gets thinner to its dot. top and low: where it begins and where the dot stands."""
    bar = [(-0.17, top), (-0.10, low + 0.36), (0.10, low + 0.36), (0.17, top)]
    return [plate(bar, 0.12, (0, 0, 0.12), mat, bevel=0.01), plate(circle(0.15, 32, (0, low)), 0.12, (0, 0, 0.12), mat, bevel=0.01)]


@icon
def BadgeCritical():
    """A red stop sign: a match cannot begin."""
    def octagon(size):
        return [(size * math.sin(math.pi * (i + 0.5) / 4), size * math.cos(math.pi * (i + 0.5) / 4)) for i in range(8)][::-1]
    fact_card([plate(octagon(1.08), 0.14, (0, 0, 0), fact_paint("BadgeRim", (0.95, 0.95, 0.95)), bevel=0.01),
               plate(octagon(0.90), 0.10, (0, 0, 0.08), fact_paint("BadgeRed", (0.85, 0.02, 0.01)), bevel=0.01)]
              + exclamation(0.62, -0.50, fact_paint("BadgeWhite", (0.95, 0.95, 0.95))))


@icon
def BadgeError():
    """A yellow warning triangle: the map can be played, but something on it is wrong."""
    def triangle(size, down):
        return [(-1.08 * size, -0.92 * size - down), (1.08 * size, -0.92 * size - down), (0.0, 1.0 * size - down)]
    fact_card([plate(triangle(1.0, 0.0), 0.14, (0, 0, 0), fact_paint("BadgeDark", (0.02, 0.02, 0.02)), bevel=0.05),
               plate(triangle(0.80, 0.055), 0.10, (0, 0, 0.08), fact_paint("BadgeYellow", (1.0, 0.62, 0.01)), bevel=0.04)]
              + exclamation(0.36, -0.60, fact_paint("BadgeInk", (0.02, 0.02, 0.02))))


@icon
def Tutorial():
    """An open manual with a question mark standing on it."""
    def page(way):
        edge = [(0.0, 0.0), (0.35, 0.10), (0.80, 0.08), (1.22, 0.0)]
        return [box((1.22, 1.62, 0.12), (0.62 * way, -0.22, 0.0), "blue", (0, -7 * way, 0), 0.02),
                box((1.12, 1.50, 0.12), (0.58 * way, -0.22, 0.10), "paper", (0, -7 * way, 0), 0.02)]
    text = [box((0.72, 0.07, 0.04), (side * 0.60, 0.22 - 0.24 * row, 0.20), "ink", (0, -7 * side, 0), 0.005)
            for side in (-1, 1) for row in range(4)]
    radius, thick = 0.50, 0.20
    turns = [math.radians(195 - 285 * step / 32) for step in range(33)]
    hook = ([((radius + thick) * math.cos(a), (radius + thick) * math.sin(a)) for a in turns]
            + [((radius - thick) * math.cos(a), (radius - thick) * math.sin(a)) for a in turns[::-1]])
    mark = [plate(hook, 0.26, (0, 0.56, 0.62), "yellow", bevel=0.03),
            box((thick * 2, 0.34, 0.26), (0, -0.25, 0.625), "yellow", bevel=0.03),
            plate(circle(0.25, 32), 0.26, (0, -0.72, 0.62), "yellow", bevel=0.03)]
    card(page(-1) + page(1) + text + mark, 14)
