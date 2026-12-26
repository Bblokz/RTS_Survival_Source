"""Where can a squad stand IN the smoke, in the sun and not behind a wall?  Two parts:
    python atmo_unit_spots.py                                     -> Saved/Paris/atmo/puff/hide.json: how much the smoke hides on average, per 50 cm of the picture (from atmo_smoke_sim.py)
    bash run_cmdlet.sh <this file> unit_spots                     -> Saved/Paris/atmo/unit_spots.json: the best places at every Heavy and Wisp of TMP_ParisAtmoOpen.  Saves no map."""
import json
import math

SAVED = "D:/UE5Projects/RTS_Survival/Saved/Paris/atmo/"
CELL, HALF = 50, 26
KINDS = {"Heavy": "Heavy D", "Wisp": "Wisp B"}


def hide_maps():
    import numpy as np
    import atmo_smoke_sim as sim
    out, step = {}, sim.SPAN / sim.N
    for kind, name in KINDS.items():
        lost = np.mean([sim.draw(np.zeros((sim.N, sim.N, 3), np.float32), sim.R[name], 1.0, seed, 5 * seed)[1] for seed in range(12)], 0)
        rows = []
        for j in range(-HALF, HALF):
            row = []
            for i in range(-HALF, HALF):
                cx, cy = int(sim.N / 2 + i * CELL / step), int(sim.N * .55 - j * CELL / step)
                part = lost[max(0, cy - 4):max(0, cy + 5), max(0, cx - 4):max(0, cx + 5)]
                row.append(round(float(part.mean()), 3) if part.size else 0.0)
            rows.append(row)
        out[kind] = rows
        print(kind, "hides on average at most", max(map(max, rows)))
    json.dump(out, open(SAVED + "puff/hide.json", "w"))


def in_editor():
    import unreal
    world = unreal.EditorLoadingAndSavingUtils.load_map("/Game/RTS_Survival/Maps/COOP/TMP_ParisAtmoOpen")
    sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    suns = [a for a in sub.get_all_level_actors() if isinstance(a, unreal.DirectionalLight)]
    sun = max(suns, key=lambda a: a.light_component.get_editor_property("intensity")).get_actor_forward_vector()
    unreal.log_warning("PARATMO suns %d, the light goes %.2f %.2f %.2f" % (len(suns), sun.x, sun.y, sun.z))
    hide, placed, out = json.load(open(SAVED + "puff/hide.json")), json.load(open(SAVED + "placed.json"))["smoke"], []
    s58, c58 = math.sin(math.radians(58)), math.cos(math.radians(58))

    def trace(a, b, full):
        return unreal.SystemLibrary.line_trace_single(world, unreal.Vector(*a), unreal.Vector(*b), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, full, [], unreal.DrawDebugTrace.NONE, True)

    def height(x, y):
        hit = trace((x, y, 3000), (x, y, -900), False)
        return hit.to_tuple()[4].z if hit else None

    for s in placed:
        if s["kind"] not in KINDS:
            continue
        k, found = s["scale"], []
        for ix in range(-6, 15):
            for iy in range(-12, 9):
                x, y = s["x"] + ix * 100, s["y"] + iy * 100
                z = height(x, y)
                if z is None:
                    continue
                dx, dy, dz = ix * 100 / k, iy * 100 / k, (z + 90 - s["z"]) / k
                i, j = int(round(dx / CELL)) + HALF, int(round((-dy * s58 + dz * c58) / CELL)) + HALF
                h = hide[s["kind"]][j][i] if 0 <= i < 2 * HALF and 0 <= j < 2 * HALF else 0.0
                if h < 0.3:
                    continue
                around = [height(x + a * 170, y + b * 170) for a, b in ((1, 0), (-1, 0), (0, 1), (0, -1), (.7, .7), (-.7, .7), (.7, -.7), (-.7, -.7))]
                if None in around or max(around + [z]) - min(around + [z]) > 110:
                    continue
                points = [(x + a, y + b, z + 90) for a, b in ((0, 0), (110, 0), (-110, 0), (0, 110), (0, -110))]
                clear = sum(trace(p, (p[0], p[1] + 2650, p[2] + 4240), True) is None for p in points)
                light = sum(trace(p, (p[0] - sun.x * 9000, p[1] - sun.y * 9000, p[2] - sun.z * 9000), True) is None for p in points)
                if clear >= 4 and light >= 4:
                    found.append(dict(x=round(x), y=round(y), z=round(z), hide=h, clear=clear, light=light, away=round(math.hypot(ix, iy), 1)))
        found.sort(key=lambda q: -q["hide"])
        out.append(dict(name=s["name"], at=[round(s["x"]), round(s["y"]), round(s["z"])], scale=k, spots=found))
        unreal.log_warning("PARATMO %s %d places, best %s" % (s["name"], len(found), [(q["x"], q["y"], q["z"], q["hide"], q["away"]) for q in found[:3]]))
    json.dump(out, open(SAVED + "unit_spots.json", "w"), indent=1)
    unreal.log_warning("PARATMO DONE")


if __name__ == "__main__":
    try:
        import unreal  # noqa: F401
    except ImportError:
        hide_maps()
    else:
        in_editor()
