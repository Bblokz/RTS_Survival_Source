"""What a player at the widest zoom (arm 52 m, 58 degrees down, looking west) has in the picture, from placed.json:  python coverage.py [file]
-> terrain's named pictures, the share of each zone with smoke or fire in view and with anything living in view, and a map of both (. = nothing)."""
import json, sys
import sites
def rows(path): return json.load(open(path))["actors"]
def inside(actors, view):
    smoke, alive = [], []
    for o in actors:
        kind = o["bp"].replace("ATM:", ""); hit = next((h for h in (sites.on_screen(view, q) for q in sites.leaning(kind, *o["at"])) if h), None)
        if hit and o["bp"].startswith("ATM:") and kind != "Flames": smoke.append((o["label"], hit))
        elif hit and not o["bp"].startswith("ATM:") and not any(k in kind for k in ("Coo", "GullCall", "StackWind", "Heap_")): alive.append((o["label"], hit))
    return smoke, alive
if __name__ == "__main__":
    A = rows(sys.argv[1] if len(sys.argv) > 1 else "D:/UE5Projects/RTS_Survival/Saved/Warsaw/livingcity/placed.json"); zones, at = {}, {}
    for n, x, y, p, w in sites.NAMED: s, a = inside(A, sites.camera(x, y, p, w)); print("%-15s smoke, fire: %s | living: %s" % (n, " ".join("%s%s" % (q[0].replace("Smoke_", ""), q[1]) for q in s), " ".join(q[0] for q in a)))
    for x in range(-28000, 28001, 2000):
        for y in range(-32000, 32001, 2000): s, a = inside(A, sites.camera(x, y)); zones.setdefault(sites.zone(y), []).append((len(s), len(a))); at[x, y] = "." if not s and not a else str(min(9, len(s)))
    for z, r in zones.items(): print("%-11s %3d places: smoke or fire in view %3d %%, anything of this set %3d %%, most smokes in one view %d" % (z, len(r), 100 * sum(q[0] > 0 for q in r) / len(r), 100 * sum(q[0] + q[1] > 0 for q in r) / len(r), max(q[0] for q in r)))
    for y in range(-32000, 32001, 4000): print("%7d  " % y + "".join(at[x, y] for x in range(-28000, 28001, 2000)))
