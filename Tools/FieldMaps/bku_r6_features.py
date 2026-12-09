"""Field_BerlinKanal round-6+ terrain features, applied by bku_r6_gen.py before the ruin mounds:

    python bku_r6_gen.py <scene> --features r9

r9 "Bahndamm-Trümmerberg": a rubble hill piled against the freight-line embankment between the rail and the main
road (the convoy route), the map's third high area beside the Berg (NE) and the round-5 rubble hill. Its crest is
~8 m over the road, so a squad on top overlooks the road bend; the slopes fade to the untouched ground 15-30 m
before every road, lane, rail and the canal (bku_r6_gen.protected), so no route changes height.

apply(name, Z0, report) -> (Z0 with the feature, extra_paint(layers) -> layers)
"""
import json
import math

import numpy as np
from scipy import ndimage

import bku_r6_gen as G

V = G.V
FEATURES_FILE = G.R6 + "features_%s.json"

HILL = dict(
    # soft blobs (centre x, y, radius along / across the embankment, height cm); the embankment runs ~7.8 deg off +X
    blobs=[(18800.0, -24300.0, 4300.0, 2500.0, 820.0),
           (16200.0, -24600.0, 2100.0, 1700.0, 600.0),
           (21900.0, -23700.0, 1900.0, 1700.0, 480.0)],
    axis_deg=-7.8,
    fade_cm=2600.0,          # distance from a protected vertex over which the hill rises to full height
    seed=909,
)


def grid_xy():
    gx = -44100.0 + np.arange(V) * 100.0
    X, Y = np.meshgrid(gx, gx)                     # X[j, i] = x of vertex i, Y[j, i] = y of vertex j
    return X, Y


def smooth01(t):
    t = np.clip(t, 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def hill_profile(spec):
    X, Y = grid_xy()
    a = math.radians(spec["axis_deg"])
    ca, sa = math.cos(a), math.sin(a)
    H = np.zeros((V, V))
    for cx, cy, ru, rv, h in spec["blobs"]:
        u = ((X - cx) * ca + (Y - cy) * sa) / ru
        v = (-(X - cx) * sa + (Y - cy) * ca) / rv
        r = np.sqrt(u * u + v * v)
        # rounded plateau: flat-ish to r 0.35, then an S-curve down to 0 at r 1.25
        H = np.maximum(H, h * (1.0 - smooth01((r - 0.35) / 0.9)))
    # rubble-pile roughness: lumps of 6-12 m and some 2-3 m ones, stronger on the slopes than on the crest
    lumps = G.fbm(spec["seed"], 1200.0, 3) * 70.0 + G.fbm(spec["seed"] + 1, 400.0, 2) * 25.0
    crest = np.clip(H / max(b[4] for b in spec["blobs"]), 0.0, 1.0)
    H = H + lumps * np.clip(crest * 1.6, 0.0, 1.0) * (1.0 - 0.4 * crest)
    return np.clip(H, 0.0, None)


def apply(name, Z0, report):
    if name not in ("r9", "r10", "r11", "r12", "r13", "r14"):
        raise ValueError("unknown feature set " + name)
    keep = G.protected()
    dist = ndimage.distance_transform_edt(~keep) * 100.0          # cm to the nearest protected vertex
    fade = smooth01(dist / HILL["fade_cm"])
    H = hill_profile(HILL) * fade
    pads = []
    if int(name[1:]) >= 10:
        import glob
        for f in sorted(glob.glob(G.R6 + "poi_r*.json")):
            for poi in json.load(open(f))["pois"]:
                pads += poi["pads"]
    # pile against the embankment: the hill's surface is measured from the open ground (~0 here), and the existing
    # embankment wins where it is higher
    base = ndimage.median_filter(Z0, size=9)
    ground = np.where(H > 1.0, np.minimum(base, 30.0), base)
    Zh = np.where(H > 1.0, np.maximum(Z0, ground + H), Z0)
    # POI pads: the baseline median inside the rectangle, blended out over `blend`; heights written back for placing
    X, Y = grid_xy()
    pad_z = []
    for pd in pads:
        c, s_ = math.cos(math.radians(pd["yaw"])), math.sin(math.radians(pd["yaw"]))
        u = (X - pd["x"]) * c + (Y - pd["y"]) * s_
        v = -(X - pd["x"]) * s_ + (Y - pd["y"]) * c
        du = np.maximum(np.abs(u) - pd["hx"], 0.0)
        dv = np.maximum(np.abs(v) - pd["hy"], 0.0)
        d = np.hypot(du, dv)
        inside = d <= 0.0
        if pd.get("same_as") is not None:
            # same POI, earlier pad: one level for the whole compound (index within this POI's own pads)
            mine = [k for k, q in enumerate(pads) if q["poi"] == pd["poi"]]
            target = pad_z[mine[pd["same_as"]]]
        else:
            target = float(np.median(Zh[inside])) if inside.any() else float(Zh[int((pd["y"] + 44100) / 100), int((pd["x"] + 44100) / 100)])
        w = 1.0 - smooth01(d / pd["blend"])
        w[keep] = 0.0
        Zh = Zh * (1.0 - w) + target * w
        pad_z.append(round(target, 1))
    report["pad_z"] = pad_z
    if pads:
        json.dump([dict(pd, z=z) for pd, z in zip(pads, pad_z)], open(G.R6 + "pads_applied.json", "w"), indent=1)
    added = Zh - Z0
    report.update(feature=name, hill_cells=int((added > 20.0).sum()), hill_max=round(float(added.max()), 1),
                  hill_on_protected=int((added > 2.0)[keep].sum()))
    slope = np.degrees(np.arctan(np.hypot(*np.gradient(Zh, 100.0))))
    on = added > 20.0
    report["hill_slope_p50_p90_max"] = [round(float(np.percentile(slope[on], q)), 1) for q in (50, 90, 100)] if on.any() else []
    json.dump({"hill": HILL, "report": {k: v for k, v in report.items()}}, open(FEATURES_FILE % name, "w"), indent=1)
    np.save(G.R6 + "features_%s_added.npy" % name, added.astype(np.float32))

    def extra_paint(layers):
        """rubble and brick ash on the hill, scrub in its lee hollows, mud where it meets the ground."""
        W = {n: layers[n].astype(np.float64) for n in G.LAYERS}
        a = smooth01(added / 120.0)
        lee = smooth01((added - 150.0) / 300.0) * np.clip(G.fbm(HILL["seed"] + 7, 900.0, 2) * 1.5, 0.0, 1.0)
        toe = smooth01(added / 40.0) * (1.0 - smooth01((added - 60.0) / 80.0))
        mix = {"BerlinRubble": 0.62 * a, "BerlinAsh": 0.22 * a, "BerlinScrub": 0.35 * lee, "BerlinMud": 0.4 * toe}
        tot_a = np.clip(sum(mix.values()), 0.0, 0.95)
        for n in G.LAYERS:
            W[n] = W[n] * (1.0 - tot_a) + 255.0 * mix.get(n, 0.0)
        tot = sum(W.values())
        out = {n: W[n] * 255.0 / np.maximum(tot, 1e-6) for n in G.LAYERS}
        ints = {n: np.floor(out[n]).astype(np.int32) for n in G.LAYERS}
        rest = 255 - sum(ints.values())
        big = np.argmax(np.stack([out[n] for n in G.LAYERS]), axis=0)
        for k, n in enumerate(G.LAYERS):
            ints[n] = ints[n] + np.where(big == k, rest, 0)
        return {n: np.clip(ints[n], 0, 255).astype(np.uint8) for n in G.LAYERS}

    return Zh, extra_paint
