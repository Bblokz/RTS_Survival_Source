"""The worms of wave 3: Burrower, Reclaimer, Lasher, Root Runner. Used by build_units.py. Blender metres, tail at -X, jaws at +X, straight in the rest pose; the game bends them along a path.

A worm is one turned surface from the tail to the throat. All detail levels are regular loops of the same surface, because a reducer would take the loops of a straight tube away
and the bends need them. The glass lines are laid by lines() on the finished file: python/Blender not needed for the body again, --lines=A|B builds only them anew."""
import json
import math

import numpy as np

import rig_lib as R

V = lambda *a: np.array(a, float)
smooth = lambda a, b, x: (lambda t: t * t * (3 - 2 * t))(np.clip((x - a) / (b - a), 0, 1))
DRAFT = False


def take(env):
    global DRAFT
    DRAFT = env["DRAFT"]


class Worm:
    """s: metres from the end of the tail along the body; a: angle round it from the back towards +Y."""

    groove = 1.0                                                                  # depth of the grooves in which rings lie
    ridges = None                                                                 # function (s, r, a) -> m: folds of the skin that a cord does not follow, it runs over them
    cords, cord_ends, cord_steps, ring_step, cord_lift = 5, (.35, .02), None, 1, 0.0      # letter A: how many, how far from tail and neck, metres between places per level; letter B: every how many-th groove

    def __init__(self, name, bones, bone, front, radius, head, line, seams, seed, bumps=None, lumps=.03):
        self.name, self.count, self.bone, self.long, self.line, self.seams, self.seed = name, bones, bone, bones * bone, line, np.asarray(seams, float), seed
        self.radius_at, self.bumps, self.lumps = radius, bumps, lumps
        self.high = max(q[1] for q in radius) + .06                               # height of the middle line, so that the belly lies on the street
        self.shift = front - self.long                                            # x of s = 0; front: how far the neck is ahead of the root
        # outline from the tail through the head into the throat: (s, r)
        s = np.linspace(radius[0][0], self.long, 900)
        way = [(a, b) for a, b in zip(s, self.radius(s))]
        path, _r, _l = R.G["spread"]([V(self.long, self.radius(self.long), 0)] + [V(self.long + a, b, 0) for a, b in head], [1] * (len(head) + 1), 260) if head else ([], 0, 0)
        way += [(q[0], q[1]) for q in path[1:]]
        self.way = np.array(way)
        self.along = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(self.way, axis=0), axis=1))])
        self.noise = [R.G["Noise"](seed + k, f, 1) for k, f in ((0, .9), (1, 2.1))]

    def radius(self, s):
        """Body without grooves (a soft curve through the numbers)."""
        x, y = np.array(self.radius_at, float).T
        total = 0
        for d, w in ((-.30, .15), (-.15, .22), (0, .26), (.15, .22), (.30, .15)):
            total = total + w * np.interp(np.asarray(s, float) + d, x, y)
        return np.where(np.asarray(s) < x[0] + .6, np.minimum(np.interp(s, x, y), total + .02), total)

    def line_radius(self, s):
        return self.line * np.minimum(1, .45 + .8 * self.radius(s) / .6)

    def skin(self, s, r, a):
        """Points of the surface at the outline (s, r) and the angle a, with grooves, lips and lumps."""
        s, r, a = np.broadcast_arrays(np.asarray(s, float), np.asarray(r, float), np.asarray(a, float))
        if len(self.seams):
            wave = s + .03 * np.sin(3 * a + 1)                                    # the rings wander a little, as those of the lines
            size = self.line_radius(s)
            x = np.abs(wave[..., None] - self.seams).min(-1) / size
            groove = size * (.55 * np.exp(-((x - 1.45) / .50) ** 2) - .8 * np.sqrt(np.clip(1 - (x / 1.05) ** 2, 0, None)))
            r = r + self.groove * groove * smooth(0, .12, r)
        p = np.stack([s + self.shift, r * np.sin(a), self.high + r * np.cos(a)], -1)
        flat = p.reshape(-1, 3)
        lump = (self.lumps * self.noise[0](flat) + self.lumps * .5 * self.noise[1](flat)).reshape(r.shape) * smooth(0, .5, r)
        if self.bumps is not None:
            lump = lump + self.bumps(s - self.long, r, a)
        if self.ridges is not None:
            lump = lump + self.ridges(s, r, a)
        return p + np.stack([0 * a, np.sin(a), np.cos(a)], -1) * lump[..., None]

    def weights(self, s):
        """Quadratic spline over three neighbours: no kink anywhere, and it keeps the thickness in a bend. Columns: spine_01.., head."""
        u = np.asarray(s, float) / self.bone
        d = np.abs(u[:, None] - (np.arange(-1, self.count + 3) + .5))
        w = np.where(d < .5, .75 - d * d, np.where(d < 1.5, .5 * (1.5 - d) ** 2, 0))
        w[:, 1] += w[:, 0]
        out = np.concatenate([w[:, 1:self.count + 1], w[:, self.count + 1:].sum(1)[:, None]], 1)
        out[u < 0] = 0
        out[u < 0, 0] = 1
        out[u > self.count + 1] = 0
        out[u > self.count + 1, -1] = 1
        return out

    def names(self):
        return ["spine_%02d" % (k + 1) for k in range(self.count)] + ["head"]

    def rig(self):
        rig = R.Rig()
        for k, n in enumerate(self.names()):
            rig.add(n, "root" if k == 0 else self.names()[k - 1], V(self.shift + k * self.bone, 0, self.high))
        return rig

    def full(self, rig):
        """Function for finish(): weights of points by their place along the body, for all bones of the rig."""
        order, own = [b[0] for b in rig.bones], self.names()

        def weights(p, still=None):
            s = p[:, 0] - self.shift if still is None else np.full(len(p), still)
            out = np.zeros((len(p), len(order)))
            out[:, [order.index(n) for n in own]] = self.weights(s)
            return out
        return weights


STRIPS = 5


def grid(w, ks, sides, name="low"):
    """Loops at the places ks of the outline (metres along it). The texture is cut in STRIPS pieces along the worm and once along the belly."""
    ks = np.asarray(ks, float)
    s, r = np.interp(ks, w.along, w.way[:, 0]), np.interp(ks, w.along, w.way[:, 1])
    a = math.pi + np.arange(sides) / sides * math.tau
    p = w.skin(s[:, None], r[:, None], a[None]).reshape(-1, 3)
    i, j = (q.ravel() for q in np.meshgrid(np.arange(len(ks) - 1), np.arange(sides), indexing="ij"))
    n = (j + 1) % sides
    faces = np.stack([i * sides + j, i * sides + n, (i + 1) * sides + n, (i + 1) * sides + j], -1)
    borders = strip_borders(w)
    strip = np.clip(np.searchsorted(borders, (ks[i] + ks[i + 1]) / 2) - 1, 0, STRIPS - 1)
    wide = np.array([np.interp(np.linspace(borders[k], borders[k + 1], 9), w.along, w.way[:, 1]).mean() for k in range(STRIPS)])[strip] * math.tau
    x = np.stack([j, j + 1, j + 1, j], -1) / sides
    uv = np.stack([ks[np.stack([i, i, i + 1, i + 1], -1)], (x - .5) * wide[:, None] + strip[:, None] * 12.0], -1)
    o = R.lib.new_object(name, p, faces)
    q = R.lib.coords(o)
    out = sum((np.array(f.normal) * (np.array(f.center) - [f.center[0], 0, w.high])).sum() * f.area for f in o.data.polygons)
    if out < 0:
        faces, uv = faces[:, ::-1], uv[:, ::-1]
        R.bpy.data.objects.remove(o)
        o = R.lib.new_object(name, p, faces)
    o.data.uv_layers.new(name="UVMap").data.foreach_set("uv", uv.astype(np.float32).ravel())
    return o, np.repeat(s, sides), np.repeat(r, sides), np.tile(a, len(ks)), strip, uv


def strip_borders(w):
    """Cuts at even spaces, moved to the nearest loop place that all levels have."""
    want = np.linspace(0, w.along[-1], STRIPS + 1)
    if len(w.fixed):
        want[1:-1] = [w.fixed[np.argmin(np.abs(w.fixed - q))] for q in want[1:-1]]
    return want


def coarse(w, ks, sides, strips):
    """Maker of a flesh level for finish(): the same surface with fewer loops; its texture place is that of the packed first level."""
    def make(base):
        mesh = base.data
        strip = np.zeros(len(mesh.polygons), np.int32)
        mesh.attributes["strip"].data.foreach_get("value", strip)
        old = np.zeros(len(mesh.loops) * 2, np.float32)
        mesh.attributes["flat"].data.foreach_get("vector", old)
        old = old.reshape(-1, 3, 2)
        new = np.zeros(len(mesh.loops) * 2, np.float32)
        mesh.uv_layers[0].data.foreach_get("uv", new)
        new = new.reshape(-1, 3, 2)
        o, _s, _r, _a, own, uv = grid(w, ks, sides, "coarse")
        for k in range(STRIPS):                                                   # packing moved, turned and scaled every strip as a whole
            use = strip == k + 1
            x = np.concatenate([old[use].reshape(-1, 2), np.ones((use.sum() * 3, 1))], 1)
            fit, *_ = np.linalg.lstsq(x, new[use].reshape(-1, 2), rcond=None)
            assert np.abs(x @ fit - new[use].reshape(-1, 2)).max() < 2e-3, "strip %d is not where it was" % k
            q = uv[own == k].reshape(-1, 2)
            uv[own == k] = (np.concatenate([q, np.ones((len(q), 1))], 1) @ fit).reshape(-1, 4, 2)
        o.data.uv_layers[0].data.foreach_set("uv", uv.astype(np.float32).ravel())
        o.data.uv_layers[0].name = mesh.uv_layers[0].name
        R.lib.apply_modifier(o, "TRIANGULATE")
        R.tag(o, "slot", R.G["SLOTS"].index("Flesh"))
        return o
    return make


def flesh(w, ks, sides, scale, rope, order=lambda s: s):
    """The skin as a piece for finish(): the first level and a fine copy with folds and vessels to bake from."""
    lib, G = R.lib, R.G
    low, s, _r, _a, strip, _uv = grid(w, ks, sides)
    lib.apply_modifier(low, "TRIANGULATE")
    flat = np.zeros(len(low.data.loops) * 2, np.float32)
    low.data.uv_layers[0].data.foreach_get("uv", flat)
    centre = flat.reshape(-1, 3, 2).mean(1)
    borders = strip_borders(w)
    low.data.attributes.new("strip", "INT", "FACE").data.foreach_set("value", (np.clip(np.round(centre[:, 1] / 12.0), 0, STRIPS - 1) + 1).astype(np.int32))
    low.data.attributes.new("flat", "FLOAT2", "CORNER").data.foreach_set("vector", flat)
    fine = np.linspace(0, w.along[-1], int(w.along[-1] / (.05 if DRAFT else .021)))
    high, hs, hr, ha, _, _ = grid(w, fine, 80 if DRAFT else 224, "high")
    p, n = lib.coords(high), lib.normals(high)
    height, vessel = G["skin_detail"](p, scale, w.seed + 20)
    cords = G["ropes"](p, rope[0], w.seed + 70)
    folds = np.sin(hs * 46 + 1.5 * G["Noise"](w.seed + 30, 1.6, 2)(p) + .6 * np.sin(ha * 3)) * .5 + .5      # fine rings, as on an earthworm
    near = np.abs(hs[:, None] - w.seams).min(1) / w.line_radius(hs) if len(w.seams) else np.full(len(hs), 9.0)
    free = smooth(.8, 1.9, near) * smooth(.02, .2, hr)
    height = (height + rope[1] * cords) * (.25 + .75 * free) - .012 * folds ** 3 * free * smooth(.1, .5, hr)
    lib.set_coords(high, p + n * np.asarray(height, np.float32)[:, None])
    hollow = (.55 + .45 * smooth(0, .6, cords)) * (.45 + .55 * smooth(.3, 1.5, near)) * (1 - .3 * folds ** 3 * free)
    throat = smooth(w.throat - .25, w.throat + .05, np.interp(np.arange(len(hs)) // (80 if DRAFT else 224), np.arange(len(fine)), fine))
    piece = G["Piece"]("Flesh", low, high, hollow * (1 - .85 * throat), np.maximum(vessel * .75, .7 * smooth(.55, .95, cords)), 0.0, 0.0, np.clip(s / w.long, 0, 1), 0.0, unwrap=False)
    piece.part = "flesh"
    names, share = w.names(), w.weights(s)
    # the low mesh was cut into triangles after it was made: its points kept their order
    return R.weigh(piece, {n: share[:, k] for k, n in enumerate(names)})


def bony(w, points, radii, rings, sides, relief, bone=None, s=None, order=(.3, .6), slot="Bone", part="horns"):
    """A horn. bone: all of it on one bone; s: it goes with the skin at this place along the body."""
    piece = R.G["tube"](slot, points, radii, rings, sides, relief, order=order)
    piece.part = part
    if bone:
        return R.weigh(piece, bone)
    row = w.weights(np.array([s]))[0]
    return R.weigh(piece, {n: row[k] for k, n in enumerate(w.names()) if row[k] > .01})


def dull(relief):
    """The same horn, stained: spines and ruff are dark, so that the hooks that grab stand out."""
    def darker(p, s, a, r):
        height, hollow, vessel = relief(p, s, a, r)
        return height, hollow * (.62 + .14 * s), vessel
    return darker


def loops(w, offsets, rest=()):
    """Places along the outline: at each seam the offsets (in line radii when a string), and the ones of the head."""
    out = []
    ends = np.concatenate([[w.seams[0] - (w.seams[1] - w.seams[0])], w.seams, [w.seams[-1] + (w.seams[-1] - w.seams[-2])]])
    for a, b in zip(ends[:-1], ends[1:]):
        r = float(w.line_radius((a + b) / 2))
        for q in offsets:
            out.append(a + float(q[1:]) * r if isinstance(q, str) and q[0] == "+" else b - float(q[1:]) * r if isinstance(q, str) else a + (b - a) * q)
    out = [q for q in out if .12 < q < w.long - .05]
    base = w.radius_at[0][0]
    return np.array(sorted({round(q, 4) for q in [0.0] + [q - base for q in out] + list(rest)}))


# ------------------------------------------------------------------------------------------------ the glass lines, a step of their own
SIDES = ((8, 24, .16), (6, 16, .30), (5, 11, .55), (4, 8, 1.0))                  # sides of the glass tube, places round a ring, metres between places of a cord


def line_tracks(w, letter):
    """[(s, a) along the line, line radius, closed]"""
    ends = (max(w.cord_ends[0], w.radius_at[0][0] + w.cord_ends[0]), w.long - w.cord_ends[1])
    out = []
    if letter == "B":
        for j, s in enumerate(w.seams[::w.ring_step]):
            out.append(dict(s=lambda x, s=s: s + 0 * x, a=lambda x: x * math.tau, size=lambda x, s=s: .92 * float(w.line_radius(s)) + 0 * x, closed=True, long=float(w.radius(s)) * math.tau))
    elif letter == "A":
        for j in range(w.cords):
            out.append(dict(s=lambda x: ends[0] + (ends[1] - ends[0]) * x, a=lambda x, j=j: (j + .5) / w.cords * math.tau + .15 * np.sin(x * w.long * 1.3 + j * 2.1),
                            size=lambda x: w.line_radius(ends[0] + (ends[1] - ends[0]) * x) * (.72 + .42 * x), closed=False, long=ends[1] - ends[0]))
    else:
        raise ValueError("lines %s are not built: A or B" % letter)
    return out


def lines(w, record, letter):
    """Takes the slot Vein out of the levels of a record and lays the lines of a letter anew. Body, plates, horns, bones and weights stay as they are."""
    slots = record["slots"]
    vein, names = slots.index("Vein"), [b["name"] for b in record["bones"]]
    where = [names.index(n) for n in w.names()]
    counts, sizes = [], []
    for level, lod in enumerate(record["lods"]):
        keep = [k for k, s in enumerate(lod["s"]) if s != vein]
        used = sorted({v for k in keep for v in lod["t"][k]})
        new = {v: n for n, v in enumerate(used)}
        lod["t"], lod["s"] = [[new[v] for v in lod["t"][k]] for k in keep], [lod["s"][k] for k in keep]
        for key in ("p", "n", "uv", "c", "w"):
            lod[key] = [lod[key][v] for v in used]
        sides, round_, step = SIDES[level]
        step = w.cord_steps[level] if w.cord_steps else step
        for j, t in enumerate(line_tracks(w, letter)):
            n = round_ if t["closed"] else max(8, int(t["long"] / step))
            x = np.arange(n + 1) / n
            s, a, size = t["s"](x), t["a"](x), np.broadcast_to(t["size"](x), len(x)).copy()
            sink = 0
            if not t["closed"]:                                                   # the ends dive into the flesh
                near = np.clip(np.minimum(x, 1 - x) * t["long"] / max(.35, 1.2 * step), 0, 1)
                sink = (w.cord_lift + .55 * size + .05) * (1 - near) ** 2
                size *= .45 + .55 * near
            else:
                s = s - .03 * np.sin(3 * a + 1)                                   # the middle of the groove
            r = w.radius(s) - .12 * size + (0 if t["closed"] else w.cord_lift) - sink
            c = w.skin_plain(s, r, a)
            out = np.stack([0 * a, np.sin(a), np.cos(a)], -1)
            way = np.gradient(c, axis=0)
            if t["closed"]:
                way[0] = way[-1] = c[1] - c[-2]
            way /= np.linalg.norm(way, axis=1)[:, None]
            out -= way * (out * way).sum(1)[:, None]
            out /= np.linalg.norm(out, axis=1)[:, None]
            side = np.cross(way, out)
            run = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(c, axis=0), axis=1))])
            # only the part that is not in the flesh; its lower edges lie well inside
            u = np.linspace(.17, .83, sides - 1 if sides > 4 else 4)
            rows = len(u)
            around = u * math.tau
            normal = -out[:, None] * np.cos(around)[None, :, None] + side[:, None] * np.sin(around)[None, :, None]
            p = c[:, None] + normal * size[:, None, None]
            base = len(lod["p"])
            q = p.reshape(-1, 3) * [100, -100, 100]
            lod["p"] += np.round(q, 4).tolist()
            lod["n"] += np.round(normal.reshape(-1, 3) * [1, -1, 1], 5).tolist()
            lod["uv"] += np.round(np.stack([np.tile(u, len(x)), np.repeat(run + j * .37, rows)], -1), 6).tolist()
            lod["c"] += [[0, 0, 1, round(float(k), 4)] for k in np.repeat(np.clip(s / w.long, 0, 1), rows)]
            share = w.weights(np.repeat(s, rows))
            lod["w"] += [[[where[b], round(float(v[b]), 4)] for b in np.nonzero(v > 1e-4)[0]] for v in share]
            i, k = (z.ravel() for z in np.meshgrid(np.arange(len(x) - 1), np.arange(rows - 1), indexing="ij"))
            one, two = np.stack([i * rows + k, (i + 1) * rows + k, (i + 1) * rows + k + 1], -1), np.stack([i * rows + k, (i + 1) * rows + k + 1, i * rows + k + 1], -1)
            faces = np.concatenate([one, two])
            flat, m = p.reshape(-1, 3), normal.reshape(-1, 3)
            cross = np.cross(flat[faces[:, 1]] - flat[faces[:, 0]], flat[faces[:, 2]] - flat[faces[:, 0]])
            if (cross * m[faces[:, 0]]).sum() < 0:
                faces = faces[:, ::-1]
            lod["t"] += (faces + base).tolist()
            lod["s"] += [vein] * len(faces)
            if level == 0:
                sizes += [float(size.mean())] * len(faces)
        order = np.argsort(lod["s"], kind="stable")
        lod["t"], lod["s"] = [lod["t"][k] for k in order], [lod["s"][k] for k in order]
        counts.append(sum(1 for s in lod["s"] if s == vein))
    record["lines"], record["line_radius_cm"] = letter, round(float(np.mean(sizes)) * 100, 2)
    json.dump(record, open(R.MESHES + record["name"] + ".json", "w"))
    print("LINES %s %s: triangles %s, line radius %.1f cm; all triangles %s" % (record["name"], letter, counts, record["line_radius_cm"], [len(q["t"]) for q in record["lods"]]), flush=True)
    return record


def skin_plain(self, s, r, a):
    """As skin(), without the grooves: where a line lies."""
    kept, self.seams, self.ridges = (self.seams, self.ridges), self.seams[:0], None
    p = self.skin(s, r, a)
    self.seams, self.ridges = kept
    return p


Worm.skin_plain = skin_plain


# ------------------------------------------------------------------------------------------------ burrower
def burrower_shape():
    """The hookworm of sketch A: smooth ringed body, 14 m, two pairs of hooked cutting teeth."""
    r = [(0, .015), (.10, .07), (.35, .13), (1.0, .21), (3.0, .33), (6.0, .50), (8.5, .66), (10.2, .72), (12.0, .66), (13.4, .56), (14.0, .55), (14.6, .60)]
    seams, s = [], .62
    while s < 13.75:
        seams.append(s)
        s += .46 + .22 * float(np.interp(s, *np.array(r).T)) / .72
    head = [(.12, .62), (.30, .675), (.50, .64), (.63, .55), (.66, .47), (.58, .40), (.36, .36), (.08, .28), (-.10, .10)]
    jaws = [math.radians(90 - q) for q in (62, 118, 232, 308)]                    # as angles from the back

    def folds(x, r, a):
        """Lip folds, and a gum round the root of every tusk."""
        gum = sum(np.exp(-((np.angle(np.exp(1j * (a - q))) / .30) ** 2)) for q in jaws)
        return .018 * np.sin(12 * a) * smooth(.35, .6, x) * smooth(.3, .45, r) + .11 * gum * np.exp(-((x - .34) / .20) ** 2) * smooth(.45, .55, r)
    w = Worm("Burrower", 28, .5, 3.9, r, head, .095, seams, 5, folds)
    w.throat = float(w.along[-1] - .55)
    return w


def closing(w, extra):
    """Places on the outline of the head, counted from the neck."""
    neck = float(np.interp(w.long, w.way[:900, 0], w.along[:900]))
    return [neck + q for q in extra], neck


def burrower():
    G = R.start("Burrower", ["Flesh", "Bone", "Vein"])
    w = burrower_shape()
    rig, horn = w.rig(), G["horn_relief"]
    end = float(w.along[-1])
    neck = float(w.along[899])
    left = end - neck
    heads = [[neck + left * q for q in row] for row in ((.0, .10, .20, .30, .39, .46, .53, .62, .76, .90, 1), (.0, .16, .30, .42, .53, .70, 1), (.0, .28, .48, .75, 1), (.0, .35, .55, 1))]
    w.fixed = loops(w, [.5])
    plan = ((["+0", "+1.45", .36, .5, .66, "-1.45"], 22), (["+0", "+1.6", .5, "-1.6"], 12), (["+0", .5], 9), ([.5], 6))
    ks = [loops(w, offsets, list(h) + [.08, .3]) for (offsets, _n), h in zip(plan, heads)]
    pieces = [flesh(w, ks[0], plan[0][1], .52, (.085, .034))]
    front = V(w.shift + w.long, 0, w.high)
    ahead, jaws = V(1, 0, 0), []
    for k, (angle, size) in enumerate(((62, 1.0), (118, 1.0), (232, .75), (308, .75))):
        d = V(0, math.cos(math.radians(angle)), math.sin(math.radians(angle)))
        name, root = "jaw_%02d" % (k + 1), front + d * .50 + ahead * .34
        rig.add(name, "head", root)
        jaws.append(dict(bone=name, out=[0, round(-float(d[1]), 4), round(float(d[2]), 4)]))
        path = [root - d * .20 - ahead * .34, root + d * .10 + ahead * .02, root + d * .48 * size + ahead * .50, root + d * .16 + ahead * 1.15 * size, root - d * .45 * size + ahead * .95 * size]
        pieces.append(bony(w, path, [.15 * size, .20 * size + .02, .19 * size + .02, .12 * size, .010], 14, 8, horn(.22, 11 + k, 7), bone=name, order=(.8, 1), part="jaws"))
    for k in range(12):                                                           # the ring of small teeth on the rim
        a = (k + .5) / 12 * math.tau
        d = V(0, math.cos(a), math.sin(a))
        p = front + ahead * .56 + d * .44
        pieces.append(bony(w, [p - ahead * .06, p + ahead * .20, p + ahead * .30 - d * .19], [.062, .045, .006], 5, 5, horn(.12, 30 + k), bone="head", order=(.8, 1), part="teeth"))
    rig.socket("Mouth", "head", front + ahead * .66)
    extras = [[]] + [[(coarse(w, ks[k], plan[k][1], STRIPS), w.full(rig))] for k in (1, 2, 3)]
    record = R.finish("Burrower", pieces, rig, 2048, .11, .34, .5, dict(flesh=(0, 0, 0), jaws=(.5, .25, .12), teeth=(.5, .3, 0)), DRAFT, extras=extras,
                      after=dict(textures_metres=1.6, worm=worm_record(w, jaws)))
    return lines(w, dict(record), "B")


def worm_record(w, jaws):
    return dict(bones=w.count, bone_cm=w.bone * 100, long_cm=w.long * 100, high_cm=round(w.high * 100, 2), neck_x_cm=round((w.shift + w.long) * 100, 2),
                radius_cm=[round(float(w.radius((k + .5) * w.bone)) * 100, 1) for k in range(w.count)], jaws=jaws)


# ------------------------------------------------------------------------------------------------ test poses along a path
def along(d, path, up=(0, 0, 1), jaw=0.0, axis=None):
    """Every spine bone set on the path at its own length from the tail, X along it: what the game's code does. Returns the pose for show()."""
    w = d["worm"]
    path = np.asarray(path, float)
    run = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(path, axis=0), axis=1))])
    at = lambda s: np.array([np.interp(s, run, path[:, k]) for k in range(3)])
    bone, turns, side, sharp = w["bone_cm"] / 100, {}, None, 0
    start = max(0.0, run[-1] - w["long_cm"] / 100 - 1.0)                         # what is too long of the path is left behind the tail
    p, last = at(start), None
    for k in range(w["bones"] + 1):
        # the end of the bone is where the path is one bone length away
        lo, hi = start, min(run[-1], start + 2 * bone)
        for _ in range(40):
            mid = (lo + hi) / 2
            lo, hi = (mid, hi) if np.linalg.norm(at(mid) - p) < bone else (lo, mid)
        q = at(hi) if hi < run[-1] - 1e-6 else p + (last if last is not None else V(1, 0, 0)) * bone
        x = (q - p) / np.linalg.norm(q - p)
        if side is None:
            side = np.cross(V(*up), x)
            side = side if np.linalg.norm(side) > .1 else V(0, 1, 0)
        side = side - x * (side @ x)
        side /= np.linalg.norm(side)
        name = "spine_%02d" % (k + 1) if k < w["bones"] else "head"
        turns[name] = (np.stack([x, side, np.cross(x, side)], -1), p)
        if last is not None:
            sharp = max(sharp, math.degrees(math.acos(np.clip(x @ last, -1, 1))))
        last, p, start = x, p + x * bone, hi
    if axis:                                                                      # corkscrew round the line y, z = axis: roll the whole body until its outer side is outside
        k = w["bones"] * 2 // 3
        turn, at_ = turns["spine_%02d" % (k + 1)]
        out = (at_ - V(0, *axis)) * V(0, 1, 1)
        roll = math.atan2(out @ turn[:, 1], out @ turn[:, 2]) - math.radians(w["outer_side_deg_per_m"]) * (k * bone - w["long_cm"] / 100)
        c, s = math.cos(roll), math.sin(roll)
        turns = {n: (np.stack([t[:, 0], c * t[:, 1] - s * t[:, 2], s * t[:, 1] + c * t[:, 2]], -1), q) for n, (t, q) in turns.items()}
    pose = dict(world=turns)
    for j in w["jaws"]:
        out = V(j["out"][0], -j["out"][1], j["out"][2])
        pose[j["bone"]] = (np.cross(V(1, 0, 0), out), jaw)                        # positive: opens
    print("POSE %s: sharpest joint %.1f degrees" % (d["name"], sharp))
    return pose


def arc(points, count=400):
    return R.G["spread"](points, [1] * len(points), count)[0]


def coil(radius, rise, turns, high):
    t = np.linspace(0, 1, 900)
    a = t * turns * math.tau
    return np.stack([np.cos(a) * radius, np.sin(a) * radius, high + rise * t * turns], -1)


def worm_shots(d):
    name, w = d["name"], d["worm"]
    fat = max(w["radius_cm"]) / 100
    long_ = w["long_cm"] / 100
    size = fat / .72
    # as in the sketch: out of the street, a loop, and up
    k = size
    path = arc([V(-7.2, 2.4, .1), V(-6.0, .2, .3), V(-4.6, .5, .5 * k), V(-3.2, .2, 2.0 * k), V(-1.7, -.5, 1.9 * k), V(-.9, -.5, -.5), V(-.3, -.3, 1.2 * k), V(.4, 0, 3.0 * k), V(1.9 * k, 0, 3.9 * k), V(3.4 * k, 0, 3.0 * k), V(3.9 * k, 0, 1.6 * k)])
    close, middle, turn = (18.5 if name == "Burrower" else 13.5) * k, (.6 if name == "Burrower" else -1.2, 0, 1.6 * k), -62
    wide = max(1.0, long_ / 14.5) if long_ > 20 else k                            # cameras: the Lasher is long for its girth
    if name == "Lasher":                                                          # the curve of its sketch, a little smaller: round a vehicle and up
        path = arc([V(*q) * .88 for q in LASHER_SKETCH])
        close, middle, turn = 15.0, (-.6, 0, 1.7), -72
    if name == "RootRunner":                                                      # as in its sketch: a corkscrew that drills, the tail trailing over the street
        screw = helix_points()
        path = arc([V(-5.6, .3, .20), V(-4.4, -.35, .22), V(-3.3, -.3, .25), *[q for q in screw[::25]]], 900)
        close, middle = 10.5, (-.6, 0, .9)
    if name == "Reclaimer":                                                       # as in its sketch: the tail heaves through the street behind the hole
        path = arc([V(-9.6, 1.7, -.9), V(-8.2, 1.6, .5), V(-6.8, 1.4, .9), V(-5.6, 1.0, -.3), V(-4.8, .5, -1.9), V(-3.9, .1, -1.9), V(-3.4, 0, .2), V(-2.8, 0, 2.6), V(-1.3, 0, 4.1), V(.6, 0, 4.0), V(2.0, 0, 2.7), V(2.6, 0, 1.2)])
    pose = along(d, path, jaw=6, axis=(0, 1.05)) if name == "RootRunner" else along(d, path, jaw=25)
    R.show(d, [(0, pose, (0, 0, 0), None)], name + "_attack.png", middle, close, 24, turn, wide=1500, high=1000)
    # as the player sees it: 30 m away, 56 degrees down, 90 degrees wide at 1080p; one pixel is one pixel
    R.show(d, [(0, pose, (0, 0, 0), None)], name + "_game.png", (0, 0, 1), 30, 56, turn, lens=54, wide=640, high=420, samples=64)
    front = arc([V(-long_ * .62, 0, -2.2), V(-long_ * .38, 0, fat), V(-long_ * .18, 0, 2.6 * k + fat), V(long_ * .06, 0, 2.6 * k + fat), V(long_ * .26, 0, fat), V(long_ * .5, 0, -2.0)])
    R.show(d, [(0, along(d, front), (0, 0, 0), None)], name + "_arch.png", (-.1 * long_, 0, 1.2 * k), 19 * wide, 20, -70, wide=1600, high=800)
    tight = w["bone_cm"] / 100 / 2 / math.sin(math.radians(14.2))                 # 25 degrees at every joint
    R.show(d, [(0, along(d, coil(tight, 2.3 * fat, long_ / (tight * math.tau) * 1.2, fat)), (0, 0, 0), None)], name + "_coil.png", (0, 0, 2.3 * k), 11.5 * (k if long_ < 20 else 1.35), 22, -50, wide=1200, high=1100)
    R.show(d, [(0, {}, (0, 0, 0), None)], name + "_rest.png", (w["neck_x_cm"] / 100 - long_ / 2, 0, fat), 22 * wide, 18, -72, wide=1900, high=620)
    head = V(w["neck_x_cm"] / 100, 0, w["high_cm"] / 100)
    R.show(d, [(0, along(d, V(w["neck_x_cm"] / 100 - long_, 0, w["high_cm"] / 100) + np.linspace(0, 1, 300)[:, None] * V(long_ + 1, 0, 0), jaw=a), (0, y, 0), None) for y, a in ((-1.7 * k, 0), (1.7 * k, 30))],
           name + "_head.png", (head[0] - .4, 0, head[2]), 8.5 * k, 16, -28, wide=1500, high=850)
    R.show(d, [(n, pose, (0, (n - 1.5) * 4.4 * (k if long_ < 20 else 1.5), 0), None) for n in range(4)], name + "_levels.png", (-1.5, 0, 1.2), 27 * (k if long_ < 20 else 1.25), 28, -38, wide=1900, high=1050)


# ------------------------------------------------------------------------------------------------ reclaimer
PITCH, RINGS, AROUND, SEAM, SLIT = 1.04, 14, 4, .40, .07                          # plates: length with one seam, rings of them, plates round, wide seam round the body, narrow seam along it


def reclaimer_shape():
    """The mud dragon of sketch D: 14 rings of black plates, a ruff of hooks and nine grabbing hooks round a cone of needles."""
    r = [(-.42, .02), (-.36, .16), (-.22, .29), (0, .38), (.5, .47), (1.6, .66), (3.2, .90), (5.4, 1.10), (8.0, 1.14), (11.0, 1.10), (13.4, .98), (14.56, .88), (15.2, .84)]
    head = [(.25, .86), (.55, .88), (.85, .76), (1.15, .55), (1.50, .40), (1.74, .31), (1.80, .22), (1.66, .16), (1.40, .06)]
    knobs = lambda x, r, a: .10 * np.maximum(0, np.cos(12 * a)) ** 2 * np.exp(-((x - .45) / .22) ** 2) + .05 * np.maximum(0, np.cos(9 * (a - math.radians(80)))) ** 2 * np.exp(-((x - .82) / .18) ** 2)
    w = Worm("Reclaimer", 28, PITCH / 2, 4.6, [(a, b * .955) for a, b in r], head, .118, [PITCH * k for k in range(1, RINGS + 1)], 9, knobs, .02)
    w.throat = float(w.along[-1] - .30)
    return w


def shell(w, level):
    """All plates of a level: separate, each overlapping its flesh, the end towards the tail standing up as on a roof. They have no texture place: the glass shader works from the place in the mesh."""
    lib = R.lib
    nv = (7, 4, 3, 2)[level]
    u = np.array(([0, .09, .5, .92, 1], [0, .10, .92, 1], [0, .5, 1], [0, 1])[level])
    v = np.linspace(0, 1, nv + 1)
    if level < 2:
        v[1], v[-2] = .045, .955
    points, faces, still = [], [], []
    ring_faces = lambda first, m, second: [(first[k], first[(k + 1) % m], second[(k + 1) % m], second[k]) for k in range(m)]
    for q in range(RINGS):
        s0, s1 = q * PITCH + (SEAM / 2 if q else -.12), (q + 1) * PITCH - SEAM / 2
        for k in range(AROUND):
            def place(uu, vv, sink):
                s = s0 + (s1 - s0) * uu
                r = float(w.radius(s)) / .955
                half = SLIT / r / 2
                a = (k - .5) / AROUND * math.tau + half + (math.tau / AROUND - 2 * half) * vv
                ex, ey = min(uu, 1 - uu) * (s1 - s0), min(vv, 1 - vv) * (math.tau / AROUND - 2 * half) * r
                edge = min(1, max(0, 1 - ex / .07) ** 2 + max(0, 1 - ey / .07) ** 2)
                lift = r * (.995 + .075 * (1 - uu) + .035 * math.sin(vv * math.pi)) - .05 * edge - sink
                return V(s + w.shift, lift * math.sin(a), w.high + lift * math.cos(a))
            n, m = len(u), len(v)
            first = len(points)
            points += [place(a, b, 0) for a in u for b in v]
            faces += [(first + i * m + j, first + (i + 1) * m + j, first + (i + 1) * m + j + 1, first + i * m + j + 1) for i in range(n - 1) for j in range(m - 1)]
            edge = [(0, j) for j in range(m - 1)] + [(i, m - 1) for i in range(n - 1)] + [(n - 1, j) for j in range(m - 1, 0, -1)] + [(i, 0) for i in range(n - 1, 0, -1)]
            last = [first + i * m + j for i, j in edge]
            if level < 3:                                                         # the thickness: down into the flesh
                new = list(range(len(points), len(points) + len(edge)))
                points += [place(u[i], v[j], .17) for i, j in edge]
                faces += ring_faces(last, len(edge), new)
            still += [(s0 + s1) / 2] * (len(points) - first)
    o = lib.new_object("shell", np.array(points), np.array(faces))
    out = sum((np.array(f.normal) * (np.array(f.center) - [f.center[0], 0, w.high])).sum() * f.area for f in o.data.polygons)
    if out < 0:
        o.data.flip_normals()
    lib.apply_modifier(o, "TRIANGULATE")
    layer = o.data.uv_layers.new(name="UVMap")
    index = np.array([l.vertex_index for l in o.data.loops])
    p = lib.coords(o)[index]
    layer.data.foreach_set("uv", np.stack([p[:, 0] * .1 % 1, np.arctan2(p[:, 1], p[:, 2] - w.high) / math.tau + .5], -1).astype(np.float32).ravel())
    R.tag(o, "slot", R.G["SLOTS"].index("Plate"))
    return o, np.array(still)


def shell_maker(w, level, rig):
    """make and weights for finish(). A plate bends only a little: its places are drawn towards its middle before the bones are looked up."""
    middles = {}

    def make(_base=None):
        o, still = shell(w, level)
        middles["s"] = still
        return o

    def weights(p):
        s = p[:, 0] - w.shift
        q = middles["s"] + STIFF * (s - middles["s"])
        return w.full(rig)(np.stack([q + w.shift, 0 * q, 0 * q], -1))
    return make, weights


STIFF = .55                                                                       # 1: a plate bends like the flesh; 0: a plate is rigid


def reclaimer():
    G = R.start("Reclaimer", ["Flesh", "Bone", "Plate", "Vein"])
    w = reclaimer_shape()
    rig, horn = w.rig(), G["horn_relief"]
    neck, end = float(w.along[899]), float(w.along[-1])
    left = end - neck
    base = w.radius_at[0][0]
    rows = ((0, .08, .16, .23, .30, .37, .44, .54, .66, .74, .80, .90, 1), (0, .12, .22, .32, .45, .66, .78, 1), (0, .2, .34, .66, 1), (0, .3, .72, 1))
    heads = [[neck + left * q for q in row] for row in rows]
    w.fixed = loops(w, [.5])
    plan = ((["+0", "+1.45", .30, .5, .70, "-1.45"], 20), (["+0", "+1.6", .5, "-1.6"], 14), (["+0", .5], 10), ([.5], 7))
    tail = ([.05, .13, .24, .42, .7], [.10, .24, .5], [.12, .42], [.2])
    ks = [loops(w, offsets, list(h) + t) for (offsets, _n), h, t in zip(plan, heads, tail)]
    pieces = [flesh(w, ks[0], plan[0][1], .55, (.085, .030))]
    X = V(1, 0, 0)
    way = lambda degrees: V(0, math.sin(math.radians(degrees)), math.cos(math.radians(degrees)))      # 0 = up
    for q in range(RINGS):                                                        # three spines on every ring, swept back
        s = q * PITCH + PITCH * .70
        r = float(w.radius(s)) / .955
        size = .55 + .45 * r / 1.14
        at = V(w.shift + s, 0, w.high)
        for k, angle in enumerate((0, 102, -102)):
            d, ln = way(angle), (.75, .85, .85)[k] * size
            p = at + d * r * .93
            pieces.append(bony(w, [p, p + d * ln * .50 - X * ln * .30, p + d * ln * .66 - X * ln * .98], [.155 * size, .10 * size, .008], 6, 6, dull(horn(.42, 100 + q * 3 + k)), s=(q + .5) * PITCH, order=(q / RINGS, q / RINGS + .1), part="spines"))
    for side in (-1, 1):                                                          # two tail horns
        p = V(w.shift + .05, side * .20, w.high)
        pieces.append(bony(w, [p, p + V(-.9, side * .42, .15), p + V(-1.9, side * .55, -.08)], [.18, .12, .010], 8, 7, horn(.25, 160 + side), s=0.0, order=(0, .1), part="tail"))
    front, jaws = V(w.shift + w.long, 0, w.high), []
    for k in range(12):                                                           # the ruff: twelve hooks that curl back
        d = way((k + .5) * 30)
        p = front + X * .30 + d * .72
        pieces.append(bony(w, [p, p + d * .85 + X * .25, p + d * 1.42 - X * .15, p + d * 1.62 - X * .85], [.19, .165, .105, .010], 8, 6, dull(horn(.5, 170 + k)), bone="head", order=(.8, 1), part="ruff"))
    for k in range(9):                                                            # the grab: each hook has its own bone
        d = way(80 - k * 40)
        root = front + X * .80 + d * .60
        name = "jaw_%02d" % (k + 1)
        rig.add(name, "head", root)
        jaws.append(dict(bone=name, out=[0, round(-float(d[1]), 4), round(float(d[2]), 4)]))
        pieces.append(bony(w, [root - d * .18 - X * .08, root + d * 1.0 + X * .35, root + d * 1.40 + X * 1.30, root + d * .72 + X * 2.32], [.235, .21, .14, .010], 11, 7, horn(.2, 190 + k, 7), bone=name, order=(.9, 1), part="jaws"))
    for k in range(8):                                                            # the closed cone of needles
        d = way(k * 45)
        p = front + X * 1.60
        pieces.append(bony(w, [p + d * .25, p + X * .42 + d * .22, p + X * .88 + d * .04], [.085, .068, .008], 6, 5, horn(.12, 210 + k), bone="head", order=(.9, 1), part="needles"))
    rig.socket("Mouth", "head", front + X * 2.3)
    extras = [[shell_maker(w, 0, rig)]] + [[(coarse(w, ks[k], plan[k][1], STRIPS), w.full(rig)), shell_maker(w, k, rig)] for k in (1, 2, 3)]
    record = R.finish("Reclaimer", pieces, rig, 2048, .06, .25, .6, dict(flesh=(0, 0, 0), spines=(.5, .2, .08), tail=(.5, .25, .1), ruff=(.5, .24, .16), jaws=(.5, .26, .17), needles=(.5, .28, .22)), DRAFT, extras=extras,
                      after=dict(textures_metres=1.8, worm=worm_record(w, jaws)), blockers=[lambda: shell(w, 0)[0]])
    return lines(w, dict(record), "B")


# ------------------------------------------------------------------------------------------------ lasher
LASHER_SKETCH = [(-6.9, -2.4, .1), (-5.6, -.9, .2), (-4.2, -2.2, .45), (-2.0, -2.5, .65), (.8, -2.1, .75), (2.5, -1.2, 1.6), (2.2, .5, 2.35), (1.5, 1.9, 1.3), (-.3, 2.3, .8), (-1.9, 1.7, 1.2),
                 (-1.7, .1, 2.75), (-.9, -1.6, 2.2), (.4, -2.0, 1.9), (1.0, -1.1, 3.2), (.2, 0, 4.1), (-1.4, .1, 4.5), (-2.4, 0, 4.2)]


def lasher_shape():
    """The roundworm of sketch C: long and slim, a thick fold round every segment, three lips round a stabbing needle."""
    r = [(0, .012), (.4, .05), (1.6, .16), (3.4, .33), (5.4, .49), (7.4, .585), (10, .61), (19, .60), (22, .575), (24.4, .585), (25.6, .55), (26.2, .54)]
    seams = np.arange(1.0, 25.3, .52)
    head = [(.14, .545), (.30, .49), (.42, .38), (.42, .27), (.24, .19), (-.10, .08)]
    w = Worm("Lasher", 32, .80, 3.0, r, head, .098, seams, 13, None, .022)
    w.groove, w.ring_step, w.cord_ends, w.cord_steps, w.cord_lift = .30, 2, (2.0, .10), (.28, .50, .90, 1.6), .045

    def ridges(s, r, a):
        d = np.abs(s[..., None] + .02 * np.sin(2 * a + 2)[..., None] - (seams + .26)).min(-1)
        return .072 * np.exp(-((d / .125) ** 2)) * smooth(.05, .5, r) * (s < 25.3)
    w.ridges = ridges
    w.throat = float(w.along[-1] - .45)
    return w


def meat(scale, seed, rope=.02):
    """Skin of a lip, as that of the body."""
    def relief(p, s, a, r):
        height, vessel = R.G["skin_detail"](p, scale, seed)
        cords = R.G["ropes"](p, .085, seed + 50)
        return height + rope * cords, .6 + .4 * smooth(0, .6, cords), np.maximum(vessel * .75, .7 * smooth(.55, .95, cords))
    return relief


def lasher():
    import wave2
    G = R.start("Lasher", ["Flesh", "Bone", "Wound", "Vein"])
    w = lasher_shape()
    rig, horn = w.rig(), G["horn_relief"]
    neck, end = float(w.along[899]), float(w.along[-1])
    heads = [[neck + (end - neck) * q for q in row] for row in ((0, .14, .28, .42, .56, .70, .85, 1), (0, .2, .42, .6, 1), (0, .4, .65, 1), (0, .45, 1))]
    w.fixed = loops(w, [.5])
    plan = (([0, .26, .5, .74], 18), ([0, .5], 13), ([.5], 9), ([.5], 6))
    ks = [loops(w, offsets, list(h) + [.3, .7]) for (offsets, _n), h in zip(plan, heads)]
    ks[3] = np.array(sorted(set(ks[3][::2]) | set(strip_borders(w).round(4))))    # the farthest: every second fold
    pieces = [flesh(w, ks[0], plan[0][1], .50, (.085, .030))]
    front, X, jaws = V(w.shift + w.long, 0, w.high), V(1, 0, 0), []
    for k, angle in enumerate((0, 120, -120)):                                    # lips, each with two hooked teeth
        d, side = V(0, math.sin(math.radians(angle)), math.cos(math.radians(angle))), V(0, math.cos(math.radians(angle)), -math.sin(math.radians(angle)))
        name, root = "jaw_%02d" % (k + 1), front + X * .10 + d * .26
        rig.add(name, "head", root)
        jaws.append(dict(bone=name, out=[0, round(-float(d[1]), 4), round(float(d[2]), 4)]))
        lip = [front - X * .22 + d * .20, front + X * .15 + d * .33, front + X * .52 + d * .50, front + X * .84 + d * .53, front + X * .98 + d * .51, front + X * 1.03 + d * .50]
        piece = G["tube"]("Flesh", lip, [.40, .43, .37, .25, .13, .002], 13, 12, meat(.40, 40 + k), order=(.95, 1))
        piece.part = "lips"
        go = smooth(-.10, .30, R.lib.coords(piece.low)[:, 0] - front[0])          # the root stays with the head: no crack when it opens
        pieces.append(R.weigh(piece, {name: go, "head": 1 - go}))
        for n in (-1, 1):
            p = front + X * .80 + d * .50 + side * n * .125
            pieces.append(bony(w, [p, p + X * .33 + d * .07, p + X * .52 - d * .22], [.085, .058, .002], 6, 6, horn(.12, 50 + 2 * k + n), bone=name, order=(.9, 1), part="teeth"))
    rig.add("stylet", "head", front + X * .10)                                    # stabs along X
    pieces.append(bony(w, [front - X * .15, front + X * .80, front + X * 1.72], [.15, .105, .002], 9, 8, horn(.25, 60, 7), bone="stylet", order=(.9, 1), part="needle"))
    s, a = w.long - .80, math.radians(-72)                                         # the wound of the sketch, between two cords
    out = V(0, math.sin(a), math.cos(a))
    torn = wave2.star(V(w.shift + s, 0, w.high) + out * (float(w.radius(s)) + .05), out, .40, 7)
    torn.part = "wound"
    row = w.weights(np.array([s]))[0]
    pieces.append(R.weigh(torn, {n: row[k] for k, n in enumerate(w.names()) if row[k] > .01}))
    rig.socket("Mouth", "stylet", front + X * 1.72)
    extras = [[]] + [[(coarse(w, ks[k], plan[k][1], STRIPS), w.full(rig))] for k in (1, 2, 3)]
    record = R.finish("Lasher", pieces, rig, 2048, .11, .34, .5, dict(flesh=(0, 0, 0), lips=(.5, .24, .12), teeth=(.5, .3, 0), needle=(.5, .28, .14), wound=(.5, .2, 0)), DRAFT, extras=extras,
                      after=dict(textures_metres=1.5, worm=dict(worm_record(w, jaws), stylet="stylet")))
    return lines(w, dict(record), "A")


# ------------------------------------------------------------------------------------------------ root runner
HELIX = dict(radius=.72, rise=4.2 / 2.6, turns=2.6)                               # the corkscrew of the sketch, metres; rise = forward per turn


def helix_points(count=901):
    t = np.linspace(0, 1, count)
    a, r = t * HELIX["turns"] * math.tau, HELIX["radius"] * np.minimum(1, np.minimum(.35 + t * 3, .35 + (1 - t) * 3))
    return np.stack([-2.1 + 4.2 * t, np.sin(a) * r, 1.05 - np.cos(a) * r * .9], -1)


def outward():
    """How fast the outer side of the corkscrew runs round a body that is bent without being twisted (radians for a metre, as the angle from the back towards +Y)."""
    r, c = HELIX["radius"], HELIX["rise"] / math.tau
    t = np.linspace(0, 3 * math.tau, 6000)
    p = np.stack([c * t, np.sin(t) * r, -np.cos(t) * r], -1)
    x = np.gradient(p, axis=0)
    step = np.linalg.norm(x, axis=1)
    x /= step[:, None]
    side, angles = np.cross([0, 0, 1.0], x[0]), []
    for q, o in zip(x, p * [0, 1, 1]):
        side = side - q * (side @ q)
        side /= np.linalg.norm(side)
        angles.append(math.atan2(o @ side, o @ np.cross(q, side)))
    angles = np.unwrap(angles)
    return (angles[-10] - angles[10]) / step[10:-10].sum()


def root_runner_shape():
    """The spirochete of sketch A: a lumpy cord that lies in a corkscrew, two fibres under the skin on its outer side, three blades as a drill."""
    r = [(0, .015), (.25, .085), (.8, .16), (1.7, .25), (2.8, .36), (4.0, .415), (8.6, .415), (10.2, .355), (11.1, .285), (11.52, .26), (12.0, .25)]
    seams, rate = np.arange(.62, 11.3, .54), outward()
    head = [(.10, .262), (.22, .25), (.31, .20), (.36, .12), (.37, .003)]
    w = Worm("RootRunner", 32, .36, 2.1, r, head, .1008, seams, 19, None, .035)    # lines 1.4 times as thick as on the sheet (.072)
    w.groove, w.ring_step, w.cord_ends, w.cord_steps, w.rate = .22, 1, (.9, .04), (.18, .26, .42, .72), rate

    def ridges(s, r, a):
        d = np.abs(s[..., None] - (seams + .27)).min(-1)
        fibre = sum(np.exp(-((np.angle(np.exp(1j * (a - rate * (s - 11.52) - q))) / .20) ** 2)) for q in (.5, -.5))
        return (.036 * np.exp(-((d / .15) ** 2)) + .040 * fibre * (s < 11.4)) * smooth(.05, .35, r)
    w.ridges = ridges
    w.throat = 99.0                                                               # it has no mouth
    return w


def root_runner():
    G = R.start("RootRunner", ["Flesh", "Bone", "Vein"])
    w = root_runner_shape()
    rig, horn = w.rig(), G["horn_relief"]
    neck, end = float(w.along[899]), float(w.along[-1])
    heads = [[neck + (end - neck) * q for q in row] for row in ((0, .25, .5, .7, .85, 1), (0, .35, .7, 1), (0, .5, 1), (0, .6, 1))]
    w.fixed = loops(w, [.5])
    plan = (([0, .27, .5, .73], 18), ([0, .5], 12), ([0, .5], 8), ([.5], 6))
    ks = [loops(w, offsets, list(h) + [.2, .4]) for (offsets, _n), h in zip(plan, heads)]
    pieces = [flesh(w, ks[0], plan[0][1], .40, (.070, .026))]
    front, X, jaws = V(w.shift + w.long, 0, w.high), V(1, 0, 0), []
    for k in range(3):                                                            # the drill
        a = math.radians(120 * k)
        d, across = V(0, math.sin(a), math.cos(a)), V(0, math.cos(a), -math.sin(a))
        name, root = "jaw_%02d" % (k + 1), front + X * .22 + d * .12
        rig.add(name, "head", root)
        jaws.append(dict(bone=name, out=[0, round(-float(d[1]), 4), round(float(d[2]), 4)]))
        path = [root - X * .16 - d * .02, root + X * .18 + d * .26, root + X * .55 + d * .42 + across * .06, root + X * .95 + d * .26 + across * .12, root + X * 1.22 + d * .03 + across * .10]
        pieces.append(bony(w, path, [.13, .165, .140, .085, .002], 12, 8, horn(.2, 70 + k, 7), bone=name, order=(.9, 1), part="jaws"))
    for k, s in enumerate(np.arange(1.75, 10.9, .66)):                            # thorns on the outer side of the corkscrew, swept back
        r, a = float(w.radius(s)), w.rate * (s - w.long)                             # at the neck the outer side is the back; the code rolls the body to suit
        d, size = V(0, math.sin(a), math.cos(a)), .6 + .4 * r / .415
        p = V(w.shift + s, 0, w.high) + d * r * .90
        pieces.append(bony(w, [p, p + d * .25 * size, p + d * .36 * size - X * .30 * size], [.085 * size, .058 * size, .002], 6, 6, horn(.2, 80 + k), s=s, order=(s / w.long, min(1, s / w.long + .05)), part="thorns"))
    rig.socket("Mouth", "head", front + X * 1.40)
    extras = [[]] + [[(coarse(w, ks[k], plan[k][1], STRIPS), w.full(rig))] for k in (1, 2, 3)]
    record = R.finish("RootRunner", pieces, rig, 2048, .09, .28, .4, dict(flesh=(0, 0, 0), jaws=(.5, .25, .12), thorns=(.5, .3, 0)), DRAFT, extras=extras,
                      after=dict(textures_metres=1.0, worm=dict(worm_record(w, jaws), helix_cm=dict(radius=HELIX["radius"] * 100, forward_per_turn=round(HELIX["rise"] * 100, 1)), outer_side_deg_per_m=round(math.degrees(w.rate), 2))))
    return lines(w, dict(record), "A")


BUILDS = dict(Burrower=burrower, Reclaimer=reclaimer, Lasher=lasher, RootRunner=root_runner)
SHOTS = {n: worm_shots for n in BUILDS}
SHAPES = dict(Burrower=burrower_shape, Reclaimer=reclaimer_shape, Lasher=lasher_shape, RootRunner=root_runner_shape)
