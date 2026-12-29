"""Puts modules together: gun places, banks, nets. Pure data (metres, Unreal frame, relative to the actor), used by the preview and by the export.

Mesh = dict(items=[(atlas, module, (x, y, z), yaw, tint)], banks=[...], nets=[...]); the sets of an actor: base, sound (0 and 1), idle (0), use (1), ruin (2).
"""
import math
import random

import guns_layout as L

W = "Works"


def polar(c, r, b):
    a = math.radians(b)
    return c[0] + r * math.cos(a), c[1] + r * math.sin(a)


WIDE = {"WarnStakes": 1.42}                                                                  # stretched in plan: the fence stands round the hole and its heaps (2.9 to 3.7 m)


class Set:
    def __init__(self):
        self.items, self.banks, self.nets, self.lamps, self.ruts, self.mounds, self.bowls, self.pits = [], [], [], [], [], [], [], []

    def put(self, name, at, yaw=0.0, tint=1.0, atlas=W, z=0.0):
        self.items.append((atlas, name, (at[0], at[1], at[2] if len(at) > 2 else z), yaw, tint))

    def bank(self, line, crest=0.8, run=1.8, taper=(1.2, 1.2), seed=1, side=1):
        """line: (x, y, height) of the inner edge; side 1: the bank lies to the right of the walk (to +yaw), -1: to the left."""
        self.banks.append(dict(line=[tuple(p) for p in line], crest=crest, run=run, taper=taper, seed=seed, side=side))

    def hit(self, x, y, turn, size=1.2, seed=1):
        """Shell crater: the rim stands up, so that the middle looks deep."""
        self.put("HitRim", (x, y), turn)
        self.banks.append(dict(line=[(*polar((x, y), size * (1 + 0.09 * math.sin(math.pi * a / 2 + seed)), a * 30 + turn), 0.42 + 0.12 * math.sin(math.pi * a / 3 + seed)) for a in range(13)], crest=0.35, run=1.1, taper=(0, 0), seed=seed, side=-1))
        self.bowls.append(dict(at=(x, y), turn=turn, size=size, seed=seed))
        self.put("CrestClods%d" % (seed % 2), (x + 0.1, y - 0.15, 0.02), turn + 40, 0.8)

    def net(self, corners, sag=0.35, seed=1, torn=0.0, drop=0.5, over=()):
        """corners: four (x, y, z). drop: length of the hem that hangs over the edges. over: mounds it lies on."""
        self.nets.append(dict(corners=corners, sag=sag, seed=seed, torn=torn, drop=drop, over=list(over)))

    def shelter(self, x, y, t, fallen=False, tint=1.0, seed=1):
        """Niche under a roof of logs and turf: sods with a broken edge, fascines that hold them, clods that slid off. Gives the mound back, for the net."""
        self.put("Shelter%d" % fallen, (x, y), t, tint)
        a = math.radians(t)
        to = lambda u, v, z=0.0: (x + u * math.cos(a) - v * math.sin(a), y + u * math.sin(a) + v * math.cos(a), z)
        c, half, z = ((-1.05, 1.45), (1.25, 1.2), 1.98) if fallen else ((0.05, 1.12), (2.12, 1.42), 2.12)
        m = dict(at=to(*c, z), yaw=t, half=half, seed=seed, top=0.40 if fallen else 0.62)
        self.mounds.append(m)
        for u, v, w in (((-1.1, 0.1, 6), (-2.0, 1.5, 84)) if fallen else ((-1.02, -0.33, 2), (1.12, -0.36, -3), (-2.02, 1.05, 88), (2.06, 1.15, 93))):
            self.put("Fascine", to(u, v, z + 0.02), t + w, 0.9)
        for k, (u, v, w) in enumerate(((-0.6, 0.35, 20), (0.9, 1.9, 200)) if not fallen else ((-0.7, 1.2, 70),)):
            self.put("CrestClods%d" % (k % 2), to(u, v, z + (0.34 if not fallen else 0.2)), t + w, 0.85)
        self.put("CrestClods1", to(0.5, -1.0, 0.0), t + 15, 0.8)
        return m


def graves():
    """The four duds that nobody has touched, and the opened one. Tails and cases that must read from 45 m are in the atlas Duds (vg_duds.py); their yaws are chosen for the moon (scene turns in vg_scenes.py). Every hole has its own form: a round pit with one side down, a furrow, a broken horseshoe, three small pits in one."""
    out = {}

    def grave(name, module, at, yaw, pits, spoil, seed, stakes, clods):
        s = Set()
        s.put(module, at, yaw, atlas=W if module.endswith("!") else "Duds")
        s.pits.append(dict(pits=pits, spoil=spoil, seed=seed))
        for k, (x, y, z, t) in enumerate(clods):
            s.put("CrestClods%d" % (k % 2), (x, y, z), t, 0.8)
        s.put("WarnStakes", stakes[:2], stakes[2])
        if name == "Dud1000":                                                                # half a turn: its heap lies towards the moon, its shadow on open ground
            s.items = [(a, n, (-p[0], -p[1], p[2]), y + 180, t) for a, n, p, y, t in s.items]
            for q in s.pits:
                q["pits"] = [dict(h, at=(-h["at"][0], -h["at"][1]), turn=h["turn"] + 180, slump=tuple((b + 180, w, k) for b, w, k in h["slump"])) for h in q["pits"]]
                q["spoil"] = [(-x, -y, r, h) for x, y, r, h in q["spoil"]]
        out["Grave_" + name] = s

    pit = lambda at, a, b, turn, h, floor, run, *slump: dict(at=at, a=a, b=b, turn=turn, h=h, floor=floor, run=run, slump=slump)
    grave("Dud500", "TailSmall", (0, 0, 0), 110, [pit((0, 0), 0.86, 0.68, 35, 0.40, 0.06, 0.42, (215, 48, 1.0))],
          [(0.95, 0.75, 0.42, 0.22), (1.45, 1.05, 0.34, 0.17), (1.35, 0.35, 0.30, 0.13), (2.0, 1.35, 0.26, 0.10), (0.6, 1.35, 0.28, 0.12)], 301, (0.35, 0.25, 0), [(1.5, 0.9, 0.12, 50)])
    grave("Dud1000", "TailStand", (-0.35, -0.12, 0), -20, [pit((-0.45, -0.2), 1.75, 0.78, 28, 0.42, 0.06, 0.50, (208, 62, 1.0), (300, 20, 0.55))],
          [(1.75, 0.95, 0.60, 0.40), (2.35, 0.75, 0.42, 0.24), (1.9, 1.7, 0.45, 0.22), (2.7, 1.5, 0.35, 0.15), (1.0, 1.35, 0.36, 0.18)], 317, (0.45, 0.3, 30), [(1.9, 1.2, 0.30, 110), (-0.2, 0.75, 0.2, 20)])
    grave("DudCookie", "CookieOpen", (0, 0, 0), 252, [pit((0, 0), 1.80, 1.15, 72, 0.44, 0.07, 0.62, (345, 58, 1.0), (165, 24, 0.7))],
          [(-1.55, 0.6, 0.55, 0.30), (-2.05, -0.1, 0.48, 0.22), (-1.7, -0.9, 0.42, 0.24), (-2.6, 0.5, 0.36, 0.13), (0.3, 2.35, 0.4, 0.14)], 333, (-0.4, 0.3, 60), [(-1.75, 0.2, 0.22, 95), (0.5, 1.9, 0.18, 10)])
    grave("DudSticks", "DudSticks!", (0, 0, 0), 200, [pit((-0.62, 0.22), 0.50, 0.40, 20, 0.22, 0.07, 0.34, (120, 50, 0.9)), pit((0.60, 0.50), 0.36, 0.42, 60, 0.26, 0.07, 0.30, (20, 45, 1.0)),
                             pit((0.12, -0.72), 0.60, 0.42, 150, 0.28, 0.07, 0.36, (250, 45, 1.0))],
          [(1.35, -0.55, 0.36, 0.14), (1.2, -1.35, 0.32, 0.12), (-1.3, 1.05, 0.34, 0.10), (1.95, -0.95, 0.26, 0.08)], 351, (0.2, -0.1, 90), [])
    s = Set()                                                                                # the one that was opened: dug free, the earth thrown behind it, a marker beside it
    s.put("DudOpened", (0, 0, 0), 0)
    s.put("DudMarker!", (-1.9, 1.3), 0)
    s.put("TailTorn", (-2.35, -0.55, 0), 95, atlas="Duds")
    s.put("WarnStakes", (-0.5, -0.4), 60)
    s.put("Lantern", (1.0, 1.9), 40, 0.8)
    s.pits.append(dict(pits=[pit((-1.85, 1.35), 0.52, 0.42, 130, 0.24, 0.06, 0.30, (300, 50, 1.0))], seed=367,
                       spoil=[(-0.75, -1.85, 0.42, 0.24), (0.15, -2.15, 0.62, 0.50), (0.95, -1.95, 0.50, 0.36), (1.75, -1.55, 0.40, 0.20), (0.5, -2.85, 0.45, 0.20), (2.15, -0.65, 0.34, 0.15), (-2.5, 1.95, 0.32, 0.12)]))
    s.put("CrestClods0", (0.5, -1.75, 0.14), 160, 0.8)
    s.put("CrestClods1", (1.7, -1.2, 0.03), 60, 0.8)
    out["Grave_Opened"] = s
    return out


def ring(base, sound, ruin, c, yaw, walls, broken, heights, R=5.75, seed=1, crest=0.8, run=1.7, extra=0.0):
    """Horseshoe of nine wall pieces round a pad, open behind the gun. walls: nine names; broken: {index: name in state 2}."""
    r = random.Random(seed)
    step = 24.3
    line = []
    for i in range(9):
        b = yaw + (i - 4) * step
        q = R + r.uniform(-0.06, 0.10)
        at, rot = polar(c, q, b), b - 90 + r.uniform(-1.5, 1.5)
        tint = r.uniform(0.82, 1.0)
        if i in broken:
            sound.put(walls[i], at, rot, tint)
            ruin.put(broken[i], at, rot, tint * 0.9)
        else:
            base.put(walls[i], at, rot, tint)
    n = 28
    for i in range(n + 1):
        b = yaw - 4.55 * step + 9.1 * step * i / n
        k = 8 * i / n
        h = heights[int(k)] * (1 - k % 1) + heights[min(8, int(k) + 1)] * (k % 1)
        line.append((*polar(c, R + 0.34, b), h))
    base.bank(line, crest, run, (1.5, 1.5), seed, -1)
    for i in range(9):
        b = yaw + (i - 4) * step + r.uniform(-6, 6)
        if r.random() < 0.85:
            base.put("CrestClods%d" % r.randrange(2), (*polar(c, R + 0.62, b), heights[i] * 0.99), b - 90, r.uniform(0.75, 1.0))
    # the way in: straight behind the gun, then a bend to the road
    base.ruts.append(dict(at=polar(c, 10.2, yaw + 180), yaw=yaw, length=13.6, bend=1.7 * (-1) ** seed, seed=seed))


def place1():
    """Prepared in peace: logs, shelters under earth, straight stacks."""
    s = {k: Set() for k in ("base", "sound", "idle", "use", "ruin")}
    b, so, idle, use, ru = s["base"], s["sound"], s["idle"], s["use"], s["ruin"]
    P, yaw = L.PLACES[1]["pads"], [L.pad_yaw(1, k) for k in range(3)]
    A, B = "LogWall0", "LogWall1"
    H = [1.0, 1.3, 1.35, 1.1, 0.72, 1.1, 1.35, 1.3, 1.0]
    ring(b, so, ru, P[0], yaw[0], [A, B, A, B, "Fascine", A, B, B, A], {5: "LogWall2", 6: "LogWall2"}, H, seed=11)
    ring(b, so, ru, P[1], yaw[1], [B, A, A, B, "Fascine", A, A, B, A], {2: "LogWall2"}, H, seed=12)
    ring(b, so, ru, P[2], yaw[2], [A, B, A, A, "Fascine", B, A, B, B], {3: "LogWall2", 7: "LogWall2"}, H, seed=13)
    for k in range(3):                                                                       # second fascine on the front, mats
        f = polar(P[k], 5.62, yaw[k])
        b.put("Fascine", (*f, 0.34), yaw[k] - 90 + 3)
        b.put("Fascine", (*polar(P[k], 6.0, yaw[k]), 0.02), yaw[k] - 92)
        b.put("GunMat", P[k], yaw[k], (0.9, 1.0, 0.82)[k])
        b.put("AimStakes", polar(P[k], 9.2, yaw[k] + 9), yaw[k] - 90)
    # shelters stand behind the traverses and open to the south
    roof = []
    for k, (x, y, t) in enumerate(((5.2, -7.2, -88), (5.6, 7.0, -93))):
        roof.append(so.shelter(x, y, t, tint=(1.0, 0.88)[k], seed=61 + k))
        ru.shelter(x, y, t, k == 0, (1.0, 0.8)[k], 61 + k)
        b.bank([(x - 0.4, y + 2.2, 0.9), (x + 1.2, y + 2.25, 1.5), (x + 2.45, y + 2.1, 1.7), (x + 2.75, y, 1.75), (x + 2.45, y - 2.1, 1.7), (x + 1.2, y - 2.25, 1.5), (x - 0.4, y - 2.2, 0.9)], 0.5, 1.3, (0.9, 0.9), 20 + k, 1)
    b.put("CrateStack", (3.4, -11.0), -78)
    so.put("ShellStack", (2.9, -4.2), 14)
    so.put("ShellStack", (3.6, 3.9), 176)
    b.put("CaseRack", (3.3, 9.6), -96)
    b.put("Barrels", (11.4, 10.4), 30)
    b.put("Tools", (8.9, -10.4), 84)
    b.put("TrackLinks", (4.4, 17.6), 40)
    for x, y, t in ((3.0, -7.3, 88), (3.1, 7.0, 93), (6.0, -0.3, 4), (8.5, 0.1, -3)):
        b.put("Duckboard", (x, y), t)
    for x, y, t in ((9.5, -3.6, 200), (9.8, 3.9, 160), (4.2, -11.3, 250), (4.0, 11.2, 100)):
        b.put("NetPole", (x, y), t)
    so.net([(3.4, -11.3, 2.4), (3.6, -3.0, 2.7), (9.7, -3.4, 2.9), (9.2, -11.0, 2.75)], 0.45, 31, over=roof)
    so.net([(3.7, 3.0, 2.7), (3.9, 11.0, 2.45), (9.4, 11.2, 2.7), (9.9, 3.7, 2.9)], 0.45, 32, over=roof)
    # 0: empty, under canvas
    idle.put("TarpStack0", (5.2, -17.8), 95)
    idle.put("TarpStack1", (6.9, 17.9), 82)
    idle.put("CrateStack", (12.6, 3.9), 40)
    # 1: in use
    for k, (d, t) in enumerate(((134, 40), (226, -35), (132, 38))):
        p = polar(P[k], 5.9, yaw[k] + d)
        use.put("ShellRow", p, yaw[k] + d - 90)
        q = polar(P[k], 6.6, yaw[k] - d)
        use.put("CaseHeap", q, 40 * k)
    use.put("FireTable", (12.2, -3.9), -88)
    use.put("CrateOpen", (5.8, -17.5), 60)
    use.put("CrateOpen", (8.9, 17.4), 130)
    use.put("CrateStack", (6.9, 17.9), 95)
    for x, y, t in ((11.2, -2.9, 120), (3.9, -9.6, 60), (3.9, 9.5, 95), (2.6, -9.3, 60), (3.0, 5.2, 60)):
        use.put("Lantern", (x, y), t)
        use.lamps.append((x, y, 1.3))
    # 2: destroyed
    for x, y, t in ((1.0, -8.6, 0), (-6.0, 2.8, 80), (3.6, 13.2, 200), (9.3, -1.0, 130)):
        ru.hit(x, y, t, 1.25, int(abs(x * 3)))
    ru.put("CaseHeap", (-0.4, -12.0), 20, 0.6)
    ru.put("CrateOpen", (7.6, 1.6), 200, 0.55)
    ru.net([(3.4, -12.0, 1.7), (3.2, -4.0, 0.35), (7.4, -3.0, 0.5), (8.6, -10.8, 2.6)], 0.5, 33, 0.55, 0.3)
    ru.net([(4.0, 3.2, 2.1), (4.2, 10.6, 0.5), (8.6, 10.9, 0.4), (9.4, 3.9, 2.6)], 0.6, 34, 0.4, 0.3)
    return s


def place2():
    """Dug in one night on the ravine: sandbags, gabions, fascines, spoil left where it fell."""
    s = {k: Set() for k in ("base", "sound", "idle", "use", "ruin")}
    b, so, idle, use, ru = s["base"], s["sound"], s["idle"], s["use"], s["ruin"]
    P, yaw = L.PLACES[2]["pads"], [L.pad_yaw(2, k) for k in range(3)]
    A, B, F = "BagWall0", "BagWall1", "Fascine"
    ring(b, so, ru, P[0], yaw[0], [B, A, A, B, B, B, A, A, B], {6: "BagWall2", 7: "BagWall2"}, [0.6, 0.9, 1.0, 0.7, 0.5, 0.7, 1.1, 1.0, 0.5], seed=21, crest=0.5, run=1.6)
    ring(b, so, ru, P[1], yaw[1], [A, A, B, F, F, B, A, A, A], {1: "BagWall2"}, [0.8, 1.0, 0.9, 0.5, 0.35, 0.6, 1.0, 1.2, 0.9], seed=22, crest=0.6, run=1.5)
    # the third is only half dug: gabions on the threatened side, the spade work stops there
    c = P[2]
    for i in range(12):
        bb = yaw[2] - 78 + i * 10.4
        (so if i in (4, 5) else b).put("Gabion", polar(c, 5.95 + 0.10 * (i % 2), bb), 37 * i, 0.82 + 0.06 * (i % 4))
    b.bank([(*polar(c, 6.45, yaw[2] - 86 + 9.5 * i), 0.35 + 0.65 * math.sin(math.pi * min(1, i / 11))) for i in range(15)], 0.5, 1.7, (1.4, 1.6), 23, -1)
    b.put("BagWall1", polar(c, 5.9, yaw[2] + 60), yaw[2] - 30)
    b.put("Tools", polar(c, 5.0, yaw[2] + 84), yaw[2] + 170)
    for i in range(3):
        b.put("Fascine", (3.0 + 0.45 * i, 20.6 + 0.1 * i, 0.0), 82 + 4 * i)
    b.put("Fascine", (3.25, 20.65, 0.36), 88)
    for k in range(3):
        b.put("GunMat", P[k], yaw[k] + (0, 2, -3)[k], (0.85, 1.0, 0.95)[k])
        b.put("AimStakes", polar(P[k], 9.0, yaw[k] - 12), yaw[k] - 95)
    # spoil heaps
    b.bank([(7.4, -5.9, 0.3), (8.6, -6.6, 1.0), (10.2, -6.4, 1.1), (11.6, -7.0, 0.4)], 1.0, 1.5, (1.0, 1.0), 24, 1)
    b.bank([(9.8, 17.8, 0.4), (10.6, 19.2, 0.9), (10.2, 20.8, 0.3)], 0.9, 1.4, (1.0, 1.0), 25, -1)
    # ammunition stands in the open between low bag walls
    for x, y, t in ((5.0, -8.2, 5), (5.9, -5.6, 96), (6.3, 8.4, -4), (7.4, 6.4, 88)):
        b.put("BagWall1", (x, y), t)
    so.put("ShellStack", (5.2, -7.3), 184)
    so.put("CrateStack", (6.5, 7.3), 0)
    b.put("CrateStack", (8.8, 9.3), 74)
    b.put("CaseRack", (4.4, 7.5), 92)
    b.put("Barrels", (11.5, 5.2), 200)
    b.put("TrackLinks", (4.6, -17.9), 100)
    for x, y, t in ((8.4, -9.8, 200), (8.2, -4.4, 130), (3.4, -9.6, 280)):
        b.put("NetPole", (x, y), t)
    so.net([(3.4, -9.7, 2.3), (3.8, -4.6, 1.5), (8.1, -4.3, 2.8), (8.4, -9.9, 2.9)], 0.55, 41, 0.12)
    idle.put("TarpStack1", (6.8, -17.0), 84)
    idle.put("TarpStack0", (5.6, 18.3), 84)
    use.put("ShellRow", polar(P[0], 5.9, yaw[0] + 135), yaw[0] + 45)
    use.put("ShellRow", polar(P[1], 5.9, yaw[1] - 131), yaw[1] + 135)
    use.put("CaseHeap", polar(P[0], 6.4, yaw[0] - 136), 10)
    use.put("CaseHeap", polar(P[1], 6.5, yaw[1] + 137), 80)
    use.put("CaseHeap", (3.4, 17.4), 150)
    use.put("CrateOpen", (3.6, 11.0), 30)
    use.put("CrateOpen", (7.4, -16.4), 100)
    use.put("FireTable", (10.8, -2.3), -80)
    for x, y, t in ((9.6, -1.2, 60), (4.6, -9.0, 100), (5.6, 9.9, 80), (4.6, 11.9, 90)):
        use.put("Lantern", (x, y), t)
        use.lamps.append((x, y, 1.3))
    for x, y, t in ((-5.4, -6.4, 0), (5.2, -4.6, 60), (4.6, 5.0, 150), (-8.6, 12.0, 250)):
        ru.hit(x, y, t, 1.25, int(abs(x * 3)))
    ru.put("BagWall2", (5.6, -7.2), 10)
    ru.put("CaseHeap", (4.8, -6.2), 0, 0.6)
    ru.put("CrateOpen", (5.8, 7.6), 170, 0.5)
    ru.net([(3.3, -9.8, 0.4), (4.2, -3.8, 0.3), (8.0, -4.2, 2.4), (8.6, -10.3, 1.2)], 0.4, 42, 0.5, 0.2)
    return s


def place3():
    """What the railway gave: corrugated iron, rails, sleepers. The road runs close by."""
    s = {k: Set() for k in ("base", "sound", "idle", "use", "ruin")}
    b, so, idle, use, ru = s["base"], s["sound"], s["idle"], s["use"], s["ruin"]
    P, yaw = L.PLACES[3]["pads"], [L.pad_yaw(3, k) for k in range(3)]
    S, T, G, F = "SheetWall0", "SleeperWall0", "BagWall1", "Fascine"
    H = [0.9, 1.25, 1.3, 1.0, 0.6, 1.0, 1.3, 1.25, 0.9]
    ring(b, so, ru, P[0], yaw[0], [S, S, T, T, G, T, S, S, S], {6: "SheetWall1", 5: "SleeperWall1"}, H, seed=31)
    ring(b, so, ru, P[1], yaw[1], [T, T, S, S, G, S, S, T, T], {3: "SheetWall1", 7: "SleeperWall1"}, H, seed=32)
    ring(b, so, ru, P[2], yaw[2], [S, T, T, S, G, S, S, S, T], {2: "SleeperWall1", 6: "SheetWall1"}, H, seed=33)
    for k in range(3):
        b.put("GunMat", P[k], yaw[k], (1.0, 0.8, 0.92)[k])
        b.put("AimStakes", polar(P[k], 9.1, yaw[k] + 11), yaw[k] - 88)
    # one long store of sleepers between the first two, a shelter between the others
    for i in range(3):
        b.put("SleeperWall0", (7.6, -8.6 + 2.45 * i), 90, 0.85 + 0.07 * i)
    b.bank([(7.95, -10.2, 0.8), (8.0, -8.0, 1.25), (8.0, -5.5, 1.3), (7.95, -2.4, 0.7)], 0.7, 1.5, (1.0, 1.0), 34, -1)
    so.put("ShellStack", (6.3, -8.3), 90)
    so.put("ShellStack", (6.2, -5.4), 92)
    b.put("CaseRack", (6.5, -3.2), 85)
    so.shelter(6.2, 7.2, -85, tint=0.9, seed=65)
    ru.shelter(6.2, 7.2, -85, True, seed=65)
    b.bank([(5.8, 9.4, 0.8), (7.6, 9.5, 1.5), (8.8, 9.2, 1.7), (9.1, 7.2, 1.7), (8.8, 5.1, 1.6), (7.4, 4.9, 1.3), (5.8, 5.0, 0.7)], 0.5, 1.3, (0.9, 0.9), 35, 1)
    b.put("CrateStack", (10.6, -16.7), 15)
    b.put("Barrels", (12.2, 10.0), 110)
    b.put("Tools", (11.2, -2.8), 100)
    b.put("TrackLinks", (4.4, 18.0), 60)
    for i in range(6):                                                                       # sleepers that were left over
        b.put("SleeperWall1" if i == 9 else "Duckboard", (11.8 + 0.12 * i, 1.0 + 0.9 * i), 84 + 3 * i) if i in (0, 2, 5) else None
    for x, y, t in ((3.6, -9.6, 250), (3.4, -3.6, 60), (9.4, -9.9, 170)):
        b.put("NetPole", (x, y), t)
    so.net([(3.5, -9.7, 2.7), (3.3, -3.4, 2.75), (8.6, -3.0, 1.75), (9.2, -9.7, 2.6)], 0.4, 51)
    idle.put("TarpStack1", (7.6, -16.9), 78)
    idle.put("TarpStack0", (8.8, 17.4), 100)
    for k, d in enumerate((135, -136, 134)):
        use.put("ShellRow", polar(P[k], 5.9, yaw[k] + d), yaw[k] + d - 90)
        use.put("CaseHeap", polar(P[k], 6.7, yaw[k] - d), 70 * k)
    use.put("FireTable", (11.4, -6.2), -95)
    use.put("CrateOpen", (8.0, -16.5), 70)
    use.put("CrateOpen", (8.8, 17.1), 20)
    for x, y, t in ((10.6, -4.6, 80), (4.6, -9.8, 90), (4.6, 5.0, 90), (4.6, 9.9, 90)):
        use.put("Lantern", (x, y), t)
        use.lamps.append((x, y, 1.3))
    for x, y, t in ((-4.4, -7.0, 0), (4.6, -6.2, 70), (-7.4, 15.4, 140), (10.8, 2.0, 220)):
        ru.hit(x, y, t, 1.25, int(abs(x * 3)))
    ru.put("CaseHeap", (5.6, -3.4), 60, 0.6)
    ru.put("CrateOpen", (3.4, 9.6), 80, 0.5)
    ru.net([(3.6, -10.6, 2.3), (3.0, -4.2, 0.4), (7.6, -3.4, 0.6), (9.0, -10.2, 2.3)], 0.5, 52, 0.5, 0.3)
    return s


PLACES = {1: place1, 2: place2, 3: place3}


def bunker_banks():
    """Earth against the bunker: low under the slit (corner -X, -Y), open at the entrance (+Y) and where the cables leave."""
    s = Set()
    s.bank([(1.6, 3.12, 0.5), (0.0, 3.14, 1.0), (-2.6, 3.12, 1.35), (-4.6, 3.14, 1.2), (-5.84, 3.05, 1.1), (-5.86, 1.0, 1.25), (-5.84, -1.4, 0.9), (-5.84, -3.4, 0.55), (-5.70, -4.22, 0.5), (-4.4, -4.24, 0.5), (-3.3, -4.22, 0.35)], 0.45, 1.9, (1.2, 0.8), 61, -1)
    s.bank([(-1.1, -4.22, 0.35), (0.6, -4.24, 0.8), (2.8, -4.22, 1.15), (4.7, -4.24, 1.0), (5.84, -4.1, 0.95), (5.86, -2.0, 1.1), (5.84, 0.2, 0.8), (5.86, 1.9, 0.4)], 0.45, 1.9, (0.8, 1.2), 62, -1)
    for x, y, t, k in ((-6.4, 1.6, 90, 0), (-3.0, 3.75, 0, 1), (3.4, -4.9, 180, 0), (6.4, -2.4, -90, 1)):
        s.put("CrestClods%d" % k, (x, y, 0.95), t, 0.9)
    return s


def post_banks():
    """Spoil of the four foundations and of the hut's floor."""
    s = Set()
    for k, (x, y) in enumerate(((-1.35, -4.15), (4.15, -4.15), (4.15, 1.35))):
        s.banks.append(dict(line=[(*polar((x, y), 0.62 + 0.05 * math.sin(2 * a), a * 45), 0.24 + 0.08 * math.sin(math.pi * a / 4 + k)) for a in range(9)], crest=0.3, run=0.9, taper=(0, 0), seed=70 + k, side=-1))
    s.bank([(-1.5, 4.5, 0.2), (-1.55, 2.2, 0.35), (-1.5, 0.6, 0.2)], 0.4, 1.0, (0.8, 0.8), 74, 1)
    return s
