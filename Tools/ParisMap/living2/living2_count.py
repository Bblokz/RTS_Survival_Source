"""How much movement is in the game camera at 12 places.   python living2_count.py [placed2.json]   (offline, from survey.json)

A thing counts when its moving part is inside the picture (1920 x 1080, field of view 90, the cameras of terrain/paris_shots.py), at least
14 pixels large, and no house or wall of the height grid (2 m cells) stands between it and the camera."""
import json, math, sys
import numpy as np
KINDS_OLD = ("Awning", "ShutterPair", "QuarantineFlag", "PennantLine", "LampCluster", "Carousel", "StopBell")
S = "D:/UE5Projects/RTS_Survival/Saved/Paris/living2/"
VIEWS = [("01 base 1 (HQ1)", -12800, 27500, 4200, 58), ("02 base 2 (HQ2)", 13000, 22800, 4200, 58), ("03 Tower", -7000, -4600, 6500, 50), ("04 wreck bridge", 700, -4400, 5200, 55), ("05 Arc", 13800, 3200, 4600, 55),
         ("06 Invalides", -14000, 8000, 4600, 55), ("07 Bir-Hakeim", -3850, -20000, 5000, 55), ("08 river, Metro", -800, 12600, 4800, 55), ("09 St-Germain south", -13800, 19000, 4200, 58), ("10 Kleber", 11000, -10500, 4200, 58),
         ("11 Champ de Mars", -15500, -4800, 4600, 55), ("12 Soviet side", 8500, -28500, 4600, 55)]
# metres of the moving part, metres above the actor
SIZE = {"Awning": (3.7, 0), "QuarantineFlag": (1.6, 4), "LampCluster": (0.9, 4), "ShutterPair": (1.5, .6), "Litter": (6, .3), "PennantLine": (4, 2), "VentFan": (1.5, 1.6), "SedativePump": (1.5, 1.2), "SludgeBubbles": (3, .2), "Carousel": (7, 2), "TowerGirder": (8, -3.5),
        "TowerCables": (5, -3), "StopBell": (.5, 2.6), "PigeonRow": (4, .3), "TerraceCanopy": (4, 2.7), "FireBarrel": (1, 1.2), "Doves": (3, 33), "MetroSign": (1.2, 2.5),
        "WallBanner": (7, -3.5), "Curtain": (5, -3), "ZincSheet": (4, .5), "Parachute": (7, 1), "FieldPost": (3, 2), "QuarantineScreen": (8, 1.3), "LiveCable": (4, 2), "MetroBreath": (4, 1), "PigeonsGround": (6, .3), "StorkNest": (1.6, 1), "Searchlight": (10, 3), "AdColumn": (3, 2),
        "RedMill": (9, 6), "BigTarp": (9, 0), "LiftCage": (4, -9), "StationClock": (3, 1.3), "FlockPigeons": (8, 0), "FlockRiver": (8, 0), "FlockStork": (4, 0)}
d = json.load(open(S + "survey.json")); H = np.fromfile(S + "heights.f32", "f4").reshape(d["ny"], d["nx"])


def height(x, y):
    i, j = int(round((x - d["x0"]) / d["step"])), int(round((y - d["y0"]) / d["step"]))
    return float(H[min(max(j, 0), d["ny"] - 1), min(max(i, 0), d["nx"] - 1)])


def in_view(view, p, size):
    _n, tx, ty, h, pitch = view; gz = max(-300.0, min(height(tx, ty), 400.0)); back = h / math.tan(math.radians(pitch)); c = np.array([tx, ty + back, gz + h])
    q = math.radians(pitch); f = np.array([0, -math.cos(q), -math.sin(q)]); r = np.array([1.0, 0, 0]); u = np.cross(f, r); u = u if u[2] > 0 else -u
    v = np.array(p, float) - c; z = v @ f
    if z < 200: return None
    sx, sy = 960 * (v @ r) / z, 960 * (v @ u) / z; px = 960 * size * 100 / z
    if abs(sx) > 960 or abs(sy) > 540 or px < 14: return None
    L = np.linalg.norm(v)
    for k in range(1, 60):
        t = 1 - k * 150.0 / L; w = c + v * t
        if t <= 0 or w[2] > 3600: break
        if k > 2 and height(w[0], w[1]) > w[2]: return None
    return round(px)


def items(placed=None):
    out = []
    for a in d["actors"]:
        if a[0].startswith("PAR_LIVING_"):
            k = a[0][11:].rsplit("_", 1)[0]; out.append(("old", k, a[2], None))
    for a in (json.load(open(placed))["placed"] if placed else []): out.append(("new", a["kind"], a["at"], a.get("ellipse")))
    return out


def count(placed=None):
    rows, things = [], items(placed)
    for v in VIEWS:
        seen = {"old": {}, "new": {}}
        for who, kind, at, ell in things:
            size, up = SIZE.get(kind, (1, 1)); pts = [(at[0], at[1], at[2] + up * 100)]
            if ell:
                a, b, yaw = ell[0], ell[1], math.radians(ell[2]); pts = [(at[0] + a * math.cos(t) * math.cos(yaw) - b * math.sin(t) * math.sin(yaw), at[1] + a * math.cos(t) * math.sin(yaw) + b * math.sin(t) * math.cos(yaw), at[2]) for t in np.linspace(0, 6.28, 24)[:-1]]
            if any(in_view(v, p, size) for p in pts): seen[who][kind] = seen[who].get(kind, 0) + 1
        rows.append((v[0], seen))
    return rows


if __name__ == "__main__":
    for name, s in count(sys.argv[1] if len(sys.argv) > 1 else None):
        print("%-20s first set %2d (%2d kinds)  mine %2d (%2d kinds)  %s | %s" % (name, sum(s["old"].values()), len(s["old"]), sum(s["new"].values()), len(s["new"]), s["old"], s["new"]))
