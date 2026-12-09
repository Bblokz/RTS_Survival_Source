"""Heights + Ore landscape layer weights for Field_OreViadukt (convoy field map, Ore Mountains, owner pick B).

Design source: MapDesigner/ConvoyMaps/Ore/convoy_ore_B.layout.json (owner pick 2026-11-25, 640 x 640 m).
Writes Saved/FieldMaps/OreViadukt/terrain/{OVK_height.raw, OVK_layer_<name>.raw, OVK_layout.json, preview*.png,
check.txt}. ovk_map_build.py (in a throwaway editor) builds the map from these files.

    python Source/Tools/FieldMaps/ovk_terrain_gen.py

The viaduct and the trestle are meshes (Blender, GorgeViaduct): the drawing's flat "ramps" for them are left out of
the height field, so the gorge stays open under them. The gorge walls are sharpened past the 44 deg nav slope, the
river runs in a 3 m channel that only the ford crosses.
"""
import json
import math
import os
import sys

import numpy as np
from PIL import Image
from scipy import ndimage

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "MapDesigner"))
sys.path.insert(0, os.path.join(ROOT, "MapDesigner", "ConvoyMaps", "Ore"))
from mapdesigner.grid import Raster, Terrain  # noqa: E402
from mapdesigner.spec import Spec, dist_to_polyline  # noqa: E402
import gen_convoy_ore as G  # noqa: E402  (gorge axis + catmull, the spec's own generator)
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ovk_r4_terrain as R4T  # noqa: E402  (round 4: expansion sites, oxide/ochre fields, POI paths)

SPEC_FILE = os.path.join(ROOT, "MapDesigner", "ConvoyMaps", "Ore", "convoy_ore_B.layout.json")
OUT = os.path.join(ROOT, "Saved", "FieldMaps", "OreViadukt", "terrain")
MAP_PATH = "/Game/RTS_Survival/Maps/Campaign/EnemyMapObjects/Field_OreViadukt"
DECK_IDS = ("viaduct", "trestle")       # meshes, not earth

COMPONENTS = 13                         # 819 m: the 640 m play area plus 89 m of camera margin a side
QUADS = 63
QUAD_CM = 100.0
V = COMPONENTS * QUADS + 1              # 820 vertices a side
SIZE = COMPONENTS * QUADS * QUAD_CM     # 81 900 cm
SHAPE = (V, V)                          # work arrays: row = north..south, col = west..east

LAYERS = ["Desert", "GrassCastle", "RockDesert", "GraySand", "RTSSand", "MountainTop", "Asphalt", "DarkEarth",
          "IronOxide", "Ochre", "SlateScree"]
NAV_MAX_SLOPE_DEG = 44.0
R4 = True                               # round 4 (2026-12-08): ovk_r4_data / ovk_r4_terrain; False = the round-3 terrain

RIM, FLOOR_EDGE = 5000.0, 4100.0        # cm from the gorge axis (crossings.json)
FLOOR_Z = -1400.0
RIVER_HALF, BANK = 400.0, 120.0         # channel half width, bank run (3 m over 1.2 m)
RIVER_BED_Z, FORD_BED_Z = -1700.0, -1440.0
FORD_HALF_ALONG = 1000.0
RELIEF_CM = 55.0
BOG_DEPTH = 90.0
MARGIN_RISE = 1500.0


def box_blur(a, r):
    r = int(round(r))
    if r <= 0:
        return a.astype(np.float64)
    out = a.astype(np.float64)
    for axis in (0, 1):
        pad = [(0, 0), (0, 0)]
        pad[axis] = (r + 1, r)
        p = np.pad(out, pad, mode="edge")
        c = np.cumsum(p, axis=axis)
        n = out.shape[axis]
        hi = np.take(c, np.arange(2 * r + 1, 2 * r + 1 + n), axis=axis)
        lo = np.take(c, np.arange(0, n), axis=axis)
        out = (hi - lo) / (2 * r + 1)
    return out


def soft(mask, r):
    return box_blur(box_blur(mask.astype(np.float64), r), r)


def smoothstep(a, b, x):
    t = np.clip((x - a) / (b - a), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def noise(seed, wavelength_cells, shape=SHAPE):
    rng = np.random.default_rng(seed)
    n = max(2, int(math.ceil(max(shape) / wavelength_cells)) + 3)
    small = rng.random((n, n)).astype(np.float32)
    img = Image.fromarray(small, mode="F").resize((int(n * wavelength_cells), int(n * wavelength_cells)), Image.BICUBIC)
    big = np.asarray(img, dtype=np.float64)[: shape[0], : shape[1]]
    big = (big - big.mean()) / (big.std() + 1e-9)
    return np.clip(big / 2.2, -1.0, 1.0)


def fbm(seed, wavelength_cells, octaves=3):
    total, amp, norm = 0.0, 1.0, 0.0
    for k in range(octaves):
        total = total + amp * noise(seed + 17 * k, max(2.0, wavelength_cells / (2 ** k)))
        norm += amp
        amp *= 0.5
    return total / norm


def crisp(v, t, w=0.06):
    return smoothstep(t - w, t + w, v)


def band(x, a, b, w):
    """1 between a and b with soft edges of width w."""
    return crisp(x, a, w) * (1.0 - crisp(x, b, w))


def streak_noise(seed, along_cells, across_cells, bearing_deg, shape=SHAPE):
    """Value noise stretched along a compass bearing (wind streaks), as Ger_2ndOreMountains' painter."""
    rng = np.random.default_rng(seed)
    size = int(max(shape) * 1.5)
    small = rng.random((max(2, int(size / across_cells) + 2), max(2, int(size / along_cells) + 2))).astype(np.float32)
    img = Image.fromarray(small, mode="F").resize((size, size), Image.BICUBIC)
    img = img.rotate(90.0 - bearing_deg, resample=Image.BICUBIC)
    off = (size - shape[0]) // 2
    big = np.asarray(img, dtype=np.float64)[off:off + shape[0], off:off + shape[1]]
    big = (big - big.mean()) / (big.std() + 1e-9)
    return np.clip(big / 2.2, -1.0, 1.0)


def gaussian(a, sigma):
    r = int(3 * sigma + 1)
    k = np.exp(-0.5 * (np.arange(-r, r + 1) / sigma) ** 2)
    k /= k.sum()
    return ndimage.convolve1d(ndimage.convolve1d(a, k, axis=0, mode="nearest"), k, axis=1, mode="nearest")


def slope_deg(Z):
    gx = np.gradient(Z, axis=1) / QUAD_CM
    gy = np.gradient(Z, axis=0) / QUAD_CM
    return np.degrees(np.arctan(np.hypot(gx, gy)))


def extended_axis():
    """The spec's gorge axis (Catmull-Rom), run straight on past both ends to the landscape edge."""
    line = np.asarray(G.catmull(G.G_AXIS, 200.0), float)
    a0 = line[0] + (line[0] - line[3]) / np.linalg.norm(line[0] - line[3]) * 12000.0
    a1 = line[-1] + (line[-1] - line[-4]) / np.linalg.norm(line[-1] - line[-4]) * 12000.0
    return np.vstack([a0, line, a1])


def trestle_ne_track():
    """Foot/light-vehicle track from the trestle's NE end to the nearest point of the main road (polish r2)."""
    c = json.load(open(os.path.join(ROOT, "Saved", "FieldMaps", "OreViadukt", "crossings.json")))["trestle"]
    a = math.radians(c["yaw_deg"])
    end = (c["centre_cm"][0] + math.cos(a) * (c["length_cm"] / 2.0 + 300.0),
           c["centre_cm"][1] + math.sin(a) * (c["length_cm"] / 2.0 + 300.0))
    spec = json.load(open(SPEC_FILE, encoding="utf-8"))
    road = next(p for p in spec["paths"] if p["id"] == "main_road")["points"]
    best = min(road, key=lambda q: math.hypot(q[0] - end[0], q[1] - end[1]))
    mid = (end[0] + (best[0] - end[0]) * 0.5 + 400.0, end[1] + (best[1] - end[1]) * 0.5)
    return [list(end), list(mid), list(best)]


class Gen:
    def __init__(self):
        raw = json.load(open(SPEC_FILE, encoding="utf-8"))
        raw["features"] = [f for f in raw["features"] if f["id"] not in DECK_IDS]
        os.makedirs(OUT, exist_ok=True)
        self.nodeck_file = os.path.join(OUT, "_spec_nodecks.layout.json")
        with open(self.nodeck_file, "w", encoding="utf-8") as handle:
            json.dump(raw, handle)
        self.full = Spec(SPEC_FILE)
        self.spec = Spec(self.nodeck_file)
        if self.spec.errors():
            raise RuntimeError("spec errors: %s" % [str(i.msg) for i in self.spec.errors()])
        raster = Raster(self.spec, QUAD_CM)
        raster.xmax = SIZE / 2.0 + QUAD_CM / 2.0
        raster.ymin = -SIZE / 2.0 - QUAD_CM / 2.0
        raster.rows, raster.cols = V, V
        self.raster = raster
        self.terrain = Terrain(self.spec, raster)
        self.masks = self.terrain.region_masks
        self.X = (SIZE / 2.0 - np.arange(V) * QUAD_CM)[:, None] * np.ones((1, V))
        self.Y = np.ones((V, 1)) * (-SIZE / 2.0 + np.arange(V) * QUAD_CM)[None, :]
        self.inside = (np.abs(self.X) <= self.spec.xmax) & (np.abs(self.Y) <= self.spec.ymax)
        self.E = self.spec.elevation.raster(raster) * 100.0
        self.axis = extended_axis()

    def region(self, *ids):
        m = np.zeros(SHAPE, dtype=bool)
        for rid in ids:
            m |= self.masks[rid]
        return m

    def openings(self, *ids):
        m = np.zeros(SHAPE, dtype=bool)
        for fid in ids:
            m |= self.terrain.opening_masks[fid]
        return m

    def feature(self, fid):
        return next(f for f in self.full.features if f.id == fid)

    def path(self, pid):
        return next(p for p in self.full.paths if p.id == pid)

    def dist_line(self, pts, reach=8000.0):
        pts = np.asarray(pts, float)
        flat = np.c_[self.X.ravel(), self.Y.ravel()]
        lo = pts.min(axis=0) - reach
        hi = pts.max(axis=0) + reach
        near = (flat[:, 0] >= lo[0]) & (flat[:, 0] <= hi[0]) & (flat[:, 1] >= lo[1]) & (flat[:, 1] <= hi[1])
        d = np.full(flat.shape[0], 1e9)
        d[near] = dist_to_polyline(flat[near], pts)
        return d.reshape(SHAPE)

    def at(self, p):
        r, c = self.raster.to_rc(p)
        return self.Z[r, c]

    # ---- heights ------------------------------------------------------------------------------------------------
    def build_heights(self):
        # distance to the gorge axis: exact near the gorge (cells pre-selected by a coarse EDT)
        axis_mask = np.zeros(SHAPE, dtype=bool)
        for x, y in self.axis:
            r, c = self.raster.to_rc((x, y))
            axis_mask[r, c] = True
        coarse = ndimage.distance_transform_edt(~axis_mask) * QUAD_CM
        near = coarse < RIM + 3000.0
        flat = np.c_[self.X[near], self.Y[near]]
        d = np.full(SHAPE, 1e9)
        d[near] = dist_to_polyline(flat, self.axis)
        self.d_axis = d
        # along-axis coordinate around the ford (for the shallow crossing)
        fp, fd, _ = G.axis_frame((-21000, 17700))
        self.ford_c, self.ford_dir = np.asarray(fp), np.asarray(fd)
        along = (self.X - fp[0]) * fd[0] + (self.Y - fp[1]) * fd[1]

        ramp_ids = [f.id for f in self.spec.features if f.kind == "ramp"]
        ramps = self.openings(*ramp_ids)
        self.ramps = ramps
        ramp_keep = soft(ndimage.binary_dilation(ramps, iterations=2).astype(np.float64), 2)

        self.road_dist = self.dist_line(self.path("main_road").pts)
        track = np.full(SHAPE, 1e9)
        for pid in ("ne_track", "sw_track", "trestle_track", "branch_track"):
            track = np.minimum(track, self.dist_line(self.path(pid).pts))
        track = np.minimum(track, self.dist_line(np.asarray(trestle_ne_track(), float)))
        if R4:
            track = np.minimum(track, R4T.path_dist(self))
        self.track_dist = track

        # 1. upland (polish r1): rolling ground about +-2.5 m on 100-200 m plus finer swells, flat along the main road
        #    corridor, tracks, yards, ramps, the start shelf and the gorge rim; the drawing's heaps and knoll on top
        keep_flat = np.clip(soft(self.region("shelf_start", "depot_yard", "shaft_yard") | ramps |
                                 (self.track_dist < 350.0), 4), 0.0, 1.0)
        road_flat = 1.0 - smoothstep(1000.0, 3200.0, self.road_dist)
        rim_flat = 1.0 - smoothstep(RIM + 200.0, RIM + 2200.0, d)
        self.relief_att = (1.0 - keep_flat) * (1.0 - road_flat) * (1.0 - rim_flat)
        relief = fbm(11, 150, 3) * 260.0 + fbm(23, 45, 2) * 60.0 + fbm(29, 12, 2) * 12.0
        up = np.where(d > RIM + 500.0, self.E, np.maximum(self.E, 0.0) * (d > RIM))   # heaps only, no contour blend
        Z = up + relief * self.relief_att
        # road bed: shallow verge ditches 9-12 m off the centre line, in dashes, never across yards or ramps
        dash = crisp(noise(33, 14) + 0.3 * noise(34, 4), -0.15, 0.2)
        self.ditch = band(self.road_dist, 920.0, 1250.0, 60.0) * dash * (1.0 - keep_flat)
        Z -= 28.0 * self.ditch
        # gorge rim: a low broken lip where the upland breaks over
        self.lip = band(d, RIM + 50.0, RIM + 700.0, 120.0) * crisp(noise(35, 7) + 0.3 * noise(36, 2.5), -0.2, 0.25)
        Z += self.lip * 45.0
        Z -= BOG_DEPTH * soft(self.masks["bog_ne"], 4)
        # shaft 7 tailings mound (polish r2): a low lobed heap SE of the headframe, away from the tracks
        sh = self.feature("branch_dest").points[0]
        self.tail_c = (sh[0] - 1700.0, sh[1] + 1400.0)
        dt = np.hypot((self.X - self.tail_c[0]) / 1.0, (self.Y - self.tail_c[1]) / 1.35) + 220.0 * noise(37, 4)
        self.tail = 1.0 - smoothstep(300.0, 1500.0, dt)
        Z += 160.0 * self.tail * (1.0 - smoothstep(0.0, 1.0, keep_flat * 0.0))
        self.flat_zone = keep_flat

        # deck-end pads: the upland under both ends of each crossing (wing walls included) sits 5 cm under the deck
        crossings = json.load(open(os.path.join(ROOT, "Saved", "FieldMaps", "OreViadukt", "crossings.json")))
        pads = np.zeros(SHAPE, dtype=bool)
        for key, half_w in (("viaduct", 1700.0), ("trestle", 600.0)):
            c = crossings[key]
            yaw_c = math.radians(c["yaw_deg"])
            cdx, cdy = self.X - c["centre_cm"][0], self.Y - c["centre_cm"][1]
            c_along = cdx * math.cos(yaw_c) + cdy * math.sin(yaw_c)
            c_across = -cdx * math.sin(yaw_c) + cdy * math.cos(yaw_c)
            pads |= (np.abs(c_along) >= RIM - 300.0) & (np.abs(c_along) <= c["length_cm"] / 2.0 + 400.0) &                 (np.abs(c_across) <= half_w)
        self.deck_pads = pads
        pad_w = np.clip(soft(ndimage.binary_dilation(pads, iterations=3), 2), 0.0, 1.0)
        Z = Z * (1.0 - pad_w) + (-5.0) * pad_w

        # 2. gorge: sharp rock walls, level floor with talus, a 3 m river channel crossed only at the ford
        wall_t = np.clip((RIM - d) / (RIM - FLOOR_EDGE), 0.0, 1.0)
        wall = FLOOR_Z * (0.12 * wall_t + 0.88 * smoothstep(0.0, 1.0, wall_t))
        wall += noise(31, 6) * 45.0 * (wall_t > 0.05) * (wall_t < 0.95)
        talus = 70.0 * (1.0 - smoothstep(FLOOR_EDGE - 500.0, FLOOR_EDGE, d)) * smoothstep(FLOOR_EDGE - 900.0, FLOOR_EDGE - 400.0, d)
        floor = FLOOR_Z + fbm(41, 25) * 22.0 + talus * 0 + 60.0 * smoothstep(FLOOR_EDGE - 400.0, FLOOR_EDGE, d)
        bed = np.where(np.abs(along) < FORD_HALF_ALONG, FORD_BED_Z, RIVER_BED_Z)
        chan_t = smoothstep(RIVER_HALF, RIVER_HALF + BANK, d)
        floor = np.where(d < RIVER_HALF + BANK, bed * (1.0 - chan_t) + floor * chan_t, floor)
        gz = np.where(d >= RIM, Z, np.where(d >= FLOOR_EDGE, wall, floor))
        Zg = gz

        # 3. ford ramps follow the drawing (their own linear grade, 0 -> -14 m)
        Zg = Zg * (1.0 - ramp_keep) + self.E * ramp_keep
        if R4:
            Zg = R4T.sculpt(self, Zg)

        # 4. camera margin: hills past the play edge, but the gorge and the two road ends run on out
        dx = np.maximum(np.abs(self.X) - self.spec.xmax, 0.0)
        dy = np.maximum(np.abs(self.Y) - self.spec.ymax, 0.0)
        d_edge = np.hypot(dx, dy) / 100.0
        keep_open = np.maximum(1.0 - smoothstep(RIM + 1000.0, RIM + 6000.0, d),
                               1.0 - smoothstep(1500.0, 5000.0, self.road_dist))
        margin = MARGIN_RISE * smoothstep(6.0, 70.0, d_edge) * (0.7 + 0.3 * fbm(61, 60)) * (1.0 - keep_open)
        self.Z = Zg + margin
        self.slope = slope_deg(self.Z)
        self.gorge = d < RIM

    # ---- paint --------------------------------------------------------------------------------------------------
    def build_layers(self):
        """Paint weights (polish r1), after Ger_2ndOreMountains' tuned painter: a base mix per zone, transitions
        thresholded and broken by noise instead of feathered, lit slopes scoured pale and lee hollows dark, three
        mineral layers in named places, a pale compacted road shoulder with sooty ditch dashes, a worn start apron, oil
        at the yards. RTSSand stays at a trace (it reads salmon red in sunlight). Hard edges are softened at the end
        (Ore life pass recipe) except along the road and the yards."""
        n_big, n_mid, n_fine = fbm(81, 70.0, 3), fbm(82, 18.0, 2), noise(83, 5.0)
        n_micro, n_tiny = noise(85, 2.2), noise(86, 1.2)
        n_patch, n_gravel, n_piece = fbm(87, 30.0, 2), fbm(88, 8.0, 2), noise(90, 4.5)
        # two wind directions mixed by a large field, so drift streaks do not all point one way (critique r1 #6)
        mix = smoothstep(-0.3, 0.3, fbm(93, 160.0, 2))
        streak = streak_noise(89, 26.0, 5.0, 20.0) * mix + streak_noise(94, 18.0, 4.0, 65.0) * (1.0 - mix)
        macro = fbm(95, 300.0, 2)                     # macro zones: damp belts and scoured crests (critique r1 #6)
        grit = 0.45 * n_fine + 0.35 * n_micro + 0.2 * n_tiny
        wander = 170.0 * n_fine + 70.0 * n_micro

        def broken(v, t, amp=0.34, w=0.05):
            return crisp(v + amp * grit, t, w)

        d = self.d_axis
        slope = self.slope
        height = self.Z
        upland = (d >= RIM).astype(np.float64)
        floor_m = soft(d < FLOOR_EDGE, 2)
        wall_core = smoothstep(0.35, 0.8, band(d, FLOOR_EDGE + 80.0, RIM - 60.0, 60.0))
        woods = soft(self.region("woods_rim", "woods_n", "woods_sw", "woods_nw", "woods_e"), 8)
        heaps = soft(self.region("heap_n", "knoll_radio"), 4)
        yards_r = self.region("depot_yard", "shaft_yard")
        rd = self.road_dist + 0.6 * wander

        # -- base mix: pale patches over the warm upland, gravel sheets ----------------------------------------------
        patches = broken(0.5 + 0.5 * n_patch + 0.15 * n_mid, 0.5, 0.25)
        patch_hi = broken(0.5 + 0.5 * n_patch, 0.66, 0.25)
        damp_belt = crisp(-macro, 0.35, 0.15) * upland
        scoured = crisp(macro, 0.4, 0.15) * upland
        quiet = 1.0 - 0.6 * np.maximum(damp_belt, scoured)          # mid-scale patches calmer inside the macro zones
        pale = upland * (0.3 + quiet * (0.42 * patch_hi + 0.12 * patches)) + 0.35 * scoured
        gravel = broken(0.5 + 0.5 * n_gravel, 0.5, 0.3)
        rock = 0.22 * gravel * upland * crisp(0.5 + 0.5 * n_big + 0.3 * n_mid, 0.6, 0.1)
        dark = np.zeros(SHAPE)
        earth = 0.28 * damp_belt * crisp(0.5 + 0.5 * n_patch, 0.35, 0.2)
        dust = np.zeros(SHAPE)
        scrub = np.zeros(SHAPE)
        soot = np.zeros(SHAPE)

        # -- relief: lit slopes scoured pale, lee hollows sooty, a broken outcrop line on the sharp crests ------------
        curve = height - box_blur(height, 10)
        sun = (0.613, 0.326, 0.719)
        dzdx = -np.gradient(height, axis=0) / QUAD_CM
        dzdy = np.gradient(height, axis=1) / QUAD_CM
        lambert = (-dzdx * sun[0] - dzdy * sun[1] + sun[2]) / np.sqrt(dzdx ** 2 + dzdy ** 2 + 1.0)
        lit = box_blur(lambert - sun[2], 1)
        zone = upland * self.relief_att
        pale = np.maximum(pale, 0.85 * zone * broken(smoothstep(0.01, 0.08, lit), 0.5, 0.3))
        pale = np.maximum(pale, 0.8 * zone * broken(smoothstep(20.0, 90.0, curve), 0.55, 0.3))
        lee = broken(smoothstep(0.01, 0.08, -lit), 0.55, 0.3) * zone
        earth = np.maximum(earth, 0.14 * lee)
        hollow = smoothstep(25.0, 100.0, -curve) * zone
        hol = broken(hollow * (0.6 + 0.4 * (0.5 + 0.5 * n_fine)), 0.5, 0.35)
        earth = np.maximum(earth, 0.22 * hol)
        scrub = np.maximum(scrub, 0.45 * broken(hollow * (0.5 + 0.5 * n_mid), 0.5, 0.3))
        scrub = np.maximum(scrub, 0.35 * damp_belt * crisp(0.5 + 0.5 * n_mid + 0.2 * n_fine, 0.55, 0.15))
        outcrop = crisp(smoothstep(40.0, 110.0, curve) + 0.4 * n_piece + 0.15 * n_micro, 0.6, 0.07) * zone
        rock = np.maximum(rock, outcrop * (0.5 + 0.3 * (0.5 + 0.5 * n_micro)))
        # thin orange drift streaks in the lee, along the project wind (bearing 35)
        lee_streak = crisp(0.5 + 0.5 * streak + 0.5 * smoothstep(0.0, 0.08, -lit), 1.0, 0.07)
        dust = np.maximum(dust, 0.18 * upland * lee_streak * (1.0 - woods) * crisp(0.5 + 0.5 * n_big, 0.55, 0.25)
                          * (1.0 - damp_belt))

        # -- gorge: rock walls, a broken scree apron along the lip and the wall foot, damp floor, the river bed --------
        rock = np.maximum(rock, wall_core)
        steep = smoothstep(30.0, 42.0, slope + 6.0 * n_fine)
        rock = np.maximum(rock, steep * 0.9)
        apron_top = band(d + wander, RIM - 100.0, RIM + 900.0, 60.0)
        apron_foot = band(d + wander, FLOOR_EDGE - 1100.0, FLOOR_EDGE + 60.0, 60.0)
        rock = np.maximum(rock, 0.75 * broken((apron_top + apron_foot) * (0.6 + 0.4 * (0.5 + 0.5 * n_fine)), 0.42, 0.35))
        rock = np.maximum(rock, 0.9 * crisp(self.lip, 0.5, 0.2))
        # polish r3: the rock grows out of the ground for 3-5 m behind the lip, with rust streaks down to the edge
        behind = band(d + 0.5 * wander, RIM - 100.0, RIM + 450.0, 50.0) * upland
        rock = np.maximum(rock, 0.88 * behind * crisp(0.5 + 0.5 * n_piece + 0.2 * n_micro, 0.3, 0.1))
        lip_rust = behind * crisp(0.5 + 0.5 * streak_noise(209, 6.0, 1.5, 49.0) + 0.1 * n_micro, 0.82, 0.05)
        floor_var = 0.5 + 0.5 * fbm(96, 22.0, 3)
        earth = np.maximum(earth, floor_m * (0.25 + 0.6 * broken(floor_var, 0.5, 0.25)))
        bars = floor_m * broken(0.5 + 0.5 * fbm(97, 12.0, 2) + 0.25 * smoothstep(1600.0, 700.0, d), 0.68, 0.25)
        damp_band = floor_m * band(d + wander, 450.0, 1300.0, 120.0)
        earth = np.maximum(earth * (1.0 - bars), 0.85 * damp_band * (1.0 - bars))
        scrub = np.maximum(scrub, 0.6 * soft(d < 1400.0, 3) * broken(0.5 + 0.5 * n_mid, 0.45, 0.3) * floor_m)
        bed_r = soft(d < RIVER_HALF + BANK, 1)
        floor_bars = bars
        pale = pale * (1.0 - bed_r)
        earth = earth * (1.0 - bed_r)

        # -- dead woods floor: sooty litter broken at 1-3 m with stones showing ---------------------------------------
        litter = np.clip(woods, 0.0, 1.0)
        pale = pale * (1.0 - 0.85 * crisp(litter, 0.3, 0.2))
        lit_b = broken(litter * (0.55 + 0.45 * (0.5 + 0.5 * n_fine)), 0.42, 0.35)
        earth = np.maximum(earth, 0.65 * lit_b)
        rock = np.maximum(rock, 0.25 * lit_b * crisp(0.5 + 0.5 * n_micro + 0.2 * n_tiny, 0.5, 0.06))
        # peat bog: dark body, a pale cracked rim in pieces
        body = broken(soft(self.masks["bog_ne"], 7), 0.4, 0.3)
        earth = np.maximum(earth, 0.7 * body * (0.75 + 0.25 * (0.5 + 0.5 * n_fine)))
        rim_b = band(soft(self.masks["bog_ne"], 6), 0.04, 0.5, 0.03) * (1.0 - body)
        pale = np.maximum(pale * (1.0 - body), 0.85 * rim_b * crisp(0.5 + 0.5 * n_piece, 0.6, 0.05))

        # -- spoil heap + radio knoll: bare broken rock with a pale fines skirt streaked downwind; the crag -----------
        rock = np.maximum(rock, 0.9 * broken(heaps, 0.45, 0.3))
        crown = crisp(height - box_blur(height, 6), 40.0, 25.0) * crisp(heaps, 0.5, 0.2)
        pale = np.maximum(pale, 0.9 * crown)
        rock = rock * (1.0 - 0.7 * crown)
        pale = np.maximum(pale, 0.8 * band(soft(self.region("heap_n", "knoll_radio"), 8), 0.06, 0.5, 0.05)
                          * crisp(0.5 + 0.5 * streak + 0.3 * grit, 0.45, 0.1))
        rock = np.maximum(rock, 0.95 * soft(self.region("crag_exit"), 2))

        # -- main road: compacted pale shoulder 3-4 m wide with a ragged edge, sooty ditch dashes -------------------
        shoulder = crisp(self.road_dist, 780.0, 25.0) * (1.0 - crisp(rd, 1000.0, 40.0))
        bedding = 1.0 - crisp(self.road_dist, 760.0, 30.0)
        pale = np.maximum(pale, 0.5 * shoulder * (0.7 + 0.3 * (0.5 + 0.5 * n_fine)))
        rock = np.maximum(rock, 0.3 * band(rd, 900.0, 1250.0, 60.0) * crisp(0.5 + 0.5 * n_gravel, 0.45, 0.1))
        rock = rock * (1.0 - 0.8 * np.clip(shoulder + bedding, 0.0, 1.0))
        earth = np.maximum(earth * (1.0 - bedding), 0.5 * crisp(self.ditch, 0.5, 0.25))
        pale = pale * (1.0 - 0.55 * band(rd, 1200.0, 1900.0, 80.0))
        paving = 0.3 * bedding
        trk = broken(smoothstep(330.0, 180.0, self.track_dist), 0.5, 0.35)
        pale = np.maximum(pale, 0.7 * trk)
        earth = np.maximum(earth, 0.35 * broken(band(self.track_dist, 120.0, 260.0, 30.0), 0.5, 0.3))

        # -- yards: oil patches at the parking spots, pale fines spilled between the props ---------------------------
        work = soft(yards_r, 3)
        oil = crisp(noise(191, 3.0) + 0.3 * n_tiny, 0.72, 0.04) * work
        soot = np.maximum(soot, 0.88 * oil)
        pale = np.maximum(pale, 0.85 * crisp(noise(192, 7.0), 0.5, 0.06) * work * (1.0 - oil))
        rock = rock * (1.0 - 0.7 * work)
        # polish r3: the depot stands on a dark compacted pad 40 x 30 m (oil-soaked, rutted)
        dep = self.region("depot_yard")
        pad = crisp(soft(ndimage.binary_dilation(dep, iterations=6), 4) + 0.2 * grit, 0.45, 0.1)
        earth = np.maximum(earth, 0.75 * pad * crisp(0.5 + 0.5 * n_fine, 0.25, 0.2))
        soot = np.maximum(soot, 0.35 * pad * crisp(0.5 + 0.5 * n_gravel, 0.55, 0.1))
        pale = pale * (1.0 - 0.8 * pad)
        paving = np.maximum(paving, 0.35 * work * crisp(0.5 + 0.5 * fbm(84, 9.0, 2), 0.5, 0.05))
        # the worn apron round the player's start
        hq = self.feature("hq").points[0]
        dq = np.hypot(self.X - hq[0], self.Y - hq[1])
        apron_hq = crisp(smoothstep(4200.0, 1200.0, dq + 500.0 * n_mid) + 0.3 * n_fine, 0.5, 0.08)
        pale = pale * (1.0 - 0.5 * apron_hq)
        # polish r3: a worn foot/vehicle path from the start to the nearest road point, two ruts
        road_pts = np.asarray(self.path("main_road").pts, float)
        near = road_pts[int(np.argmin(np.hypot(road_pts[:, 0] - hq[0], road_pts[:, 1] - hq[1])))]
        wear_d = self.dist_line(np.asarray([hq, near], float))
        wear = band(wear_d + 0.4 * wander, 60.0, 260.0, 40.0) * (1.0 - crisp(self.road_dist, 900.0, 60.0) * 0.0)
        earth = np.maximum(earth, 0.45 * wear * crisp(0.5 + 0.5 * n_fine, 0.3, 0.15))
        pale = np.maximum(pale, 0.4 * crisp(-wear_d, -60.0, 30.0))
        rock = np.maximum(rock, 0.2 * apron_hq)
        scrub = scrub * (1.0 - apron_hq)
        dust = dust * (1.0 - apron_hq)

        # -- minerals: slate sheets on the pale upland, ochre stains + metal halos, iron only in named places ---------
        open_ = crisp(self.road_dist, 1250.0, 80.0) * (1.0 - work) * (1.0 - apron_hq) * crisp(self.track_dist, 420.0, 60.0) \
            * (1.0 - body) * upland * (1.0 - wall_core)
        sheet = 0.5 + 0.5 * fbm(201, 48.0, 3) + 0.1 * n_mid
        slate = 0.8 * broken(sheet, 0.66, 0.45, 0.14) * open_ * (1.0 - 0.7 * litter)
        slate = np.maximum(slate, 0.8 * floor_bars)
        slate = np.maximum(slate, 0.7 * broken(apron_top * (0.5 + 0.5 * fbm(205, 22.0, 2)), 0.42, 0.3) * upland)
        slate = np.maximum(slate, 0.75 * broken(apron_foot * (0.5 + 0.5 * fbm(205, 22.0, 2)), 0.45, 0.3))
        slate = np.maximum(slate, 0.9 * bed_r * crisp(0.5 + 0.5 * n_gravel, 0.35, 0.1))
        # polish r3: the ford is a wet stony riffle 8 m wide joining the two water ends (critique r2 #1)
        f_along = (self.X - self.ford_c[0]) * self.ford_dir[0] + (self.Y - self.ford_c[1]) * self.ford_dir[1]
        riffle = band(np.abs(f_along) + 0.4 * wander, -1.0, FORD_HALF_ALONG + 250.0, 80.0) * crisp(-d, -850.0, 80.0)
        slate = np.maximum(slate, 0.85 * riffle * crisp(0.5 + 0.5 * n_gravel + 0.2 * n_micro, 0.4, 0.1))
        earth = np.maximum(earth * (1.0 - riffle), 0.6 * riffle * (1.0 - crisp(0.5 + 0.5 * n_gravel, 0.55, 0.1)))
        iron = np.zeros(SHAPE)
        # rust seeps at the wall feet, tailings round shaft 7, a few thin veins, a ring at every metal node
        seep = apron_foot * crisp(0.5 + 0.5 * fbm(207, 18.0, 2) + 0.15 * n_micro, 0.8, 0.03)
        iron = np.maximum(iron, 0.85 * seep)
        sh = self.feature("branch_dest").points[0]
        dsh = np.hypot(self.X - sh[0], self.Y - sh[1]) + 2.2 * wander
        lobes = crisp(0.5 + 0.5 * streak_noise(208, 30.0, 6.0, 135.0) + 0.2 * n_piece, 0.5, 0.08)
        iron = np.maximum(iron, 0.9 * crisp(self.tail + 0.25 * grit, 0.45, 0.1) * crisp(0.5 + 0.5 * n_piece, 0.35, 0.08))
        iron = np.maximum(iron, 0.85 * crisp(-dsh, -1100.0, 200.0) * lobes)
        vein = crisp(0.5 + 0.5 * streak_noise(204, 110.0, 3.6, 118.0) + 0.05 * n_fine, 0.94, 0.015)
        vein = vein * crisp(0.5 + 0.5 * fbm(206, 90.0, 2), 0.7, 0.05) * open_
        iron = np.maximum(iron, 0.9 * vein)
        for fid in ("metal_ne", "metal_gorge"):
            for p in self.feature(fid).points:
                dm = np.hypot(self.X - p[0], self.Y - p[1]) + 1.5 * wander
                iron = np.maximum(iron, 0.7 * crisp(-dm, -380.0, 60.0) * crisp(0.5 + 0.5 * n_piece, 0.4, 0.08))
        iron = np.maximum(iron, 0.75 * lip_rust)
        iron = iron * (1.0 - bedding)
        stain = 0.5 + 0.5 * fbm(202, 36.0, 3) + 0.1 * n_mid
        ochre = 0.7 * broken(stain, 0.74, 0.35) * open_
        halo = soft(ndimage.grey_dilation((iron > 0.4).astype(np.float64), size=(9, 9)), 3)
        ochre = np.maximum(ochre, 0.85 * crisp(halo + 0.3 * grit, 0.4, 0.1))
        ochre = ochre * (1.0 - 0.9 * crisp(slate, 0.4, 0.2)) * (1.0 - bedding)

        if R4:
            work_l = {"pale": pale, "rock": rock, "earth": earth, "slate": slate, "ochre": ochre, "iron": iron}
            R4T.paint(self, work_l, broken, n_fine, n_micro, n_piece, grit, wander, streak_noise, crisp, soft)
            pale, rock, earth, slate, ochre, iron = (work_l[k] for k in ("pale", "rock", "earth", "slate", "ochre", "iron"))
        asphalt = np.maximum(paving, soot)
        w = {"Desert": np.ones(SHAPE)}
        for name, layer in (("MountainTop", pale), ("GraySand", dust), ("RTSSand", dark), ("GrassCastle", scrub),
                            ("SlateScree", slate), ("Ochre", ochre), ("RockDesert", rock), ("IronOxide", iron),
                            ("DarkEarth", earth), ("Asphalt", asphalt)):
            layer = np.clip(0.5 * layer + 0.5 * box_blur(layer, 1), 0.0, 1.0)
            for other in w:
                w[other] = w[other] * (1.0 - layer)
            w[name] = layer
        total = sum(w.values())
        w = {k: v / total for k, v in w.items()}
        # soften the hardest edges (Ore life pass: > 0.3 per metre) except along the road bed and the yards
        hard = np.zeros(SHAPE)
        for name in w:
            if name == "Asphalt":
                continue
            gy, gx = np.gradient(w[name])
            hard = np.maximum(hard, np.hypot(gx, gy))
        feather = np.clip(gaussian((hard > 0.3).astype(np.float64), 2.0) * 3.0, 0.0, 1.0)
        keep = np.clip(gaussian(((self.road_dist < 1000.0) | yards_r).astype(np.float64), 1.0) * 2.0, 0.0, 1.0)
        blend = feather * (1.0 - keep)
        for name in list(w):
            w[name] = w[name] * (1.0 - blend) + gaussian(w[name], 1.8) * blend
        total = sum(w.values())
        trace = 2
        budget = 255 - trace * len(LAYERS)
        ints = {name: np.floor(w.get(name, np.zeros(SHAPE)) / total * budget).astype(np.int32) + trace for name in LAYERS}
        ints["Desert"] += 255 - sum(ints.values())
        self.W = {name: ints[name].astype(np.uint8) for name in LAYERS}
        assert int(sum(v.astype(np.int32) for v in self.W.values()).min()) == 255

    # ---- checks -------------------------------------------------------------------------------------------------
    def reach(self, start, blocked):
        lab, _ = ndimage.label(~blocked)
        r, c = self.raster.to_rc(start)
        return lab == lab[r, c]

    def check(self):
        steep = self.slope > NAV_MAX_SLOPE_DEG
        blocked = steep | ~self.inside
        hq = self.feature("hq").points[0]
        lines = []
        z = self.Z[self.inside]
        lines.append("heights inside: %.0f..%.0f cm; landscape %.0f..%.0f cm" % (z.min(), z.max(), self.Z.min(), self.Z.max()))
        for fid in ("hq", "director", "convoy_entry", "convoy_exit", "convoy_stop", "branch_dest", "radio_post"):
            lines.append("z %-13s %6.0f cm" % (fid, self.at(self.feature(fid).points[0])))
        for f in self.spec.features:
            if f.kind == "ramp":
                m = self.terrain.opening_masks[f.id]
                lines.append("ramp %-13s slope deg p50 %.1f p95 %.1f max %.1f" % (
                    f.id, np.percentile(self.slope[m], 50), np.percentile(self.slope[m], 95), self.slope[m].max()))
        pad_z = self.Z[self.deck_pads & (self.d_axis > RIM + 100.0)]
        lines.append("deck-end pads: landscape %.0f..%.0f cm under the deck ends (deck top +3 cm, must stay below)" % (
            pad_z.min(), pad_z.max()))
        wall = (self.d_axis > FLOOR_EDGE + 150.0) & (self.d_axis < RIM - 150.0) & self.inside & ~ndimage.binary_dilation(self.ramps, iterations=3)
        lines.append("gorge wall slope deg p5 %.1f p50 %.1f (must stay > %.0f)" % (
            np.percentile(self.slope[wall], 5), np.percentile(self.slope[wall], 50), NAV_MAX_SLOPE_DEG))
        full = self.reach(hq, blocked)
        ne_side = ["hq", "b1_abutment", "b2_rimwoods", "b3_heap", "b4_nroad", "b5_crag", "b7_shaft", "convoy_exit",
                   "branch_dest"]
        sw_side = ["director", "convoy_entry", "convoy_stop", "b6_depot", "radio_post"]
        for fid in ne_side + sw_side:
            lines.append("reach from hq %-13s %s" % (fid, bool(full[self.raster.to_rc(self.feature(fid).points[0])])))
        ford_ways = ("ramp_ford_ne", "ramp_ford_sw")
        shut = blocked | ndimage.binary_dilation(self.openings(*ford_ways), iterations=4)
        lines.append("ford tracks shut: director reachable from hq %s (must be False: the decks are meshes)" %
                     self.reach(hq, shut)[self.raster.to_rc(self.feature("director").points[0])])
        fr = self.raster.to_rc(self.ford_c)
        lines.append("gorge floor at the ford reachable from hq %s" % bool(full[fr]))
        river_deep = (self.d_axis < RIVER_HALF) & (np.abs((self.X - self.ford_c[0]) * self.ford_dir[0] +
                                                         (self.Y - self.ford_c[1]) * self.ford_dir[1]) > FORD_HALF_ALONG + 300)
        lines.append("deep river cells reachable from hq: %d (must be 0)" % int((full & river_deep).sum()))
        if R4:
            import ovk_r4_data as R4D
            for kind, site, p, _ in R4D.resource_points():
                lines.append("r4 reach from hq %-4s %-20s %s z %.0f" % (site, kind, bool(full[self.raster.to_rc(p)]), self.at(p)))
            for s_id in R4D.SITES:
                c = R4D.SITES[s_id]["c"]
                m = (np.hypot(self.X - c[0], self.Y - c[1]) < 2000.0)
                lines.append("r4 site %s %-15s floor slope p50 %.1f p95 %.1f, reach %s" % (
                    s_id, R4D.SITES[s_id]["name"], np.percentile(self.slope[m], 50), np.percentile(self.slope[m], 95),
                    bool(full[self.raster.to_rc(c)])))
            lines.append("r4 info %s" % {k: {kk: round(vv) for kk, vv in v.items()} for k, v in self.r4_info.items()})
        lines.append("walkable share of play area: %.1f %%" % (100.0 * (full & self.inside).sum() / self.inside.sum()))
        self.reach_full = full
        text = "\n".join(lines)
        with open(os.path.join(OUT, "check.txt"), "w") as handle:
            handle.write(text)
        print(text)

    # ---- output -------------------------------------------------------------------------------------------------
    @staticmethod
    def to_grid(a):
        return np.ascontiguousarray(a[::-1, :].T)

    def write(self):
        files = {"height": os.path.join(OUT, "OVK_height.raw").replace("\\", "/"), "layers": {}}
        heights = np.clip(np.round(32768.0 + self.to_grid(self.Z) * 128.0 / 100.0), 0, 65535).astype("<u2")
        heights.tofile(files["height"])
        for name in LAYERS:
            path = os.path.join(OUT, "OVK_layer_%s.raw" % name).replace("\\", "/")
            self.to_grid(self.W[name]).tofile(path)
            files["layers"][name] = path
        spec = self.full
        regions = [{"id": r.id, "kind": r.kind, "label": r.label, "centre": [float(v) for v in r.geom.centre],
                    "points": [[float(a), float(b)] for a, b in r.geom.pts], "raw": r.raw} for r in spec.regions]
        features = []
        for f in spec.features:
            entry = {"id": f.id, "kind": f.kind, "label": f.label, "radius": f.radius, "width": f.width,
                     "points": [[float(a), float(b)] for a, b in f.points], "raw": f.raw}
            if f.kind == "ramp" and getattr(f, "centreline", None) is not None:
                entry["centreline"] = [[float(a), float(b)] for a, b in f.centreline]
            features.append(entry)
        paths = [{"id": p.id, "kind": p.kind, "label": p.label, "width": p.width,
                  "points": [[float(a), float(b)] for a, b in p.pts]} for p in spec.paths]
        layout = {
            "map": MAP_PATH, "spec": SPEC_FILE.replace("\\", "/"),
            "landscape": {"components_x": COMPONENTS, "components_y": COMPONENTS, "quads_per_component": QUADS,
                          "quad_cm": QUAD_CM, "verts_x": V, "verts_y": V, "size_x": SIZE, "size_y": SIZE,
                          "corner": [-SIZE / 2.0, -SIZE / 2.0]},
            "bounds": {"xmin": spec.xmin, "xmax": spec.xmax, "ymin": spec.ymin, "ymax": spec.ymax},
            "z_range": [float(self.Z.min()), float(self.Z.max())],
            "gorge": {"axis": [[float(a), float(b)] for a, b in self.axis], "rim_cm": RIM, "floor_edge_cm": FLOOR_EDGE,
                      "floor_z": FLOOR_Z, "river_half_cm": RIVER_HALF, "river_bed_z": RIVER_BED_Z,
                      "ford_centre": [float(v) for v in self.ford_c], "ford_dir": [float(v) for v in self.ford_dir],
                      "ford_half_along_cm": FORD_HALF_ALONG, "water_z": -1520.0},
            "layers": LAYERS, "files": files, "regions": regions, "features": features, "paths": paths,
        }
        with open(os.path.join(OUT, "OVK_layout.json"), "w") as handle:
            json.dump(layout, handle, indent=1)
        self.preview()
        for name in LAYERS:
            print("layer %-12s mean %.3f (inside)" % (name, self.W[name][self.inside].mean() / 255.0))
        print("wrote %s" % OUT)

    def preview(self):
        colours = {"Desert": (186, 160, 118), "GrassCastle": (120, 120, 70), "RockDesert": (84, 76, 70),
                   "GraySand": (200, 130, 70), "RTSSand": (150, 96, 80), "MountainTop": (190, 180, 160),
                   "Asphalt": (110, 110, 112), "DarkEarth": (70, 58, 48), "IronOxide": (190, 50, 25),
                   "Ochre": (196, 140, 60), "SlateScree": (120, 118, 116)}
        rgb = np.zeros((V, V, 3))
        for name, col in colours.items():
            rgb += (self.W[name].astype(np.float64) / 255.0)[:, :, None] * np.array(col)[None, None, :]
        gx = np.gradient(self.Z, axis=1) / QUAD_CM
        gy = np.gradient(self.Z, axis=0) / QUAD_CM
        shade = np.clip(0.85 + 1.0 * (gy - gx) / 1.2, 0.35, 1.4)
        rgb = np.clip(rgb * shade[:, :, None], 0, 255)
        r0, c0 = self.raster.to_rc([self.spec.xmax, self.spec.ymin])
        r1, c1 = self.raster.to_rc([self.spec.xmin, self.spec.ymax])
        for r in (r0, r1):
            rgb[r, c0:c1] = (255, 220, 0)
        for c in (c0, c1):
            rgb[r0:r1, c] = (255, 220, 0)
        Image.fromarray(rgb.astype(np.uint8)).save(os.path.join(OUT, "preview.png"))
        img = np.zeros((V, V, 3), dtype=np.uint8)
        img[..., 1] = np.clip((self.Z + 1700.0) / 3500.0 * 255, 0, 255)
        img[..., 2] = np.where(self.reach_full, 90, 0)
        img[..., 0] = np.clip(self.slope * 4, 0, 255)
        img[self.slope > NAV_MAX_SLOPE_DEG] = (255, 0, 255)
        Image.fromarray(img).save(os.path.join(OUT, "preview_slope.png"))


def main():
    gen = Gen()
    gen.build_heights()
    gen.build_layers()
    gen.check()
    gen.write()


if __name__ == "__main__":
    main()
