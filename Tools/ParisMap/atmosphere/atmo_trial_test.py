"""My places against a stored trial map of the terrain team.  Saves no map, changes nothing.
    cp Saved/Paris/terrain/r8/trial.umap Content/RTS_Survival/Maps/COOP/TMP_ParisAtmoR8.umap
    bash run_cmdlet.sh <this file> trial_test     places my 139 in memory, looks what each source stands on, writes Saved/Paris/atmo/trial_things.json:
                                                  the triangles (world) of everything without collision near a source, from the map itself, tilt and all
    python atmo_trial_test.py                     the exact test: does one of these things stand in a source, or between it and the game camera?"""
import json
import math
import sys

HERE, SAVED = "D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/", "D:/UE5Projects/RTS_Survival/Saved/Paris/atmo/"
SPOTS = json.load(open(HERE + "atmosphere/atmo_spots.json"))
WIDE = {"Heavy": 350, "Shell": 150, "Wisp": 100}
PLACES = [(s["name"], *s["at"], WIDE[s["kind"]]) for s in SPOTS["smoke"]] + [("%s flame %d" % (f["key"], k), *q[:3], 90) for f in SPOTS["fires"] for k, q in enumerate(f["flames"])]


def near(p, x, y):
    return abs(x - p[1]) < 1500 and -1500 < y - p[2] < 2500


def in_editor():
    sys.path[:0] = [HERE + "terrain", HERE + "atmosphere"]
    import os
    os.environ["PARIS_GEN"] = "gen_r8"
    import unreal
    import paris_common as pc
    import atmo_place
    pc.MAP_PATH, pc.save_map, pc.rebuild_navigation = "/Game/RTS_Survival/Maps/COOP/TMP_ParisAtmoR8", None, None
    atmo_place.SAVED += "round_test/"
    say = lambda *a: unreal.log_warning("PARATMO TRIAL " + " ".join(str(x) for x in a))      # noqa: E731
    pc.without_graphics()
    pc.open_map()
    r = atmo_place.run()
    say("placed", r["count"], "fires", len(r["fires"]), "smoke", len(r["smoke"]), "notes", r["report"] or "none")
    shapes, out, kinds = {}, [], {}
    for a in pc.all_actors():
        label = a.get_actor_label()
        if label.startswith("PAR_ATMO_"):
            continue
        for c in a.get_components_by_class(unreal.StaticMeshComponent):
            mesh = c.get_editor_property("static_mesh")
            if not mesh or c.get_collision_enabled() != unreal.CollisionEnabled.NO_COLLISION or not c.get_editor_property("visible"):
                continue
            if isinstance(c, unreal.InstancedStaticMeshComponent):
                poses = [c.get_instance_transform(i, True) for i in range(c.get_instance_count())]
                poses = [t[-1] if isinstance(t, tuple) else t for t in poses]
            else:
                poses = [c.get_world_transform()]
            for t in poses:
                if not any(near(p, t.translation.x, t.translation.y) for p in PLACES):
                    continue
                name = mesh.get_name()
                if name not in shapes:
                    shapes[name] = []
                    for s in range(mesh.get_num_sections(0)):
                        verts, index = unreal.ProceduralMeshLibrary.get_section_from_static_mesh(mesh, 0, s)[:2]
                        shapes[name] += [[[verts[q].x, verts[q].y, verts[q].z] for q in index[k:k + 3]] for k in range(0, len(index), 3)]
                at = unreal.MathLibrary.transform_location
                o, x, y, z = (at(t, unreal.Vector(*v)) for v in ((0, 0, 0), (1000, 0, 0), (0, 1000, 0), (0, 0, 1000)))
                out.append(dict(label=label, mesh=name, o=[o.x, o.y, o.z], m=[[(v.x - o.x) / 1000, (v.y - o.y) / 1000, (v.z - o.z) / 1000] for v in (x, y, z)]))
                kinds[name] = kinds.get(name, 0) + 1
    json.dump(dict(shapes=shapes, things=out), open(SAVED + "trial_things.json", "w"))
    say("things without collision near my places", len(out), kinds)
    for name, x, y, z, _w in PLACES:
        start = unreal.Vector(x, y, z + 120.0)
        hit = unreal.SystemLibrary.line_trace_single(pc.world(), start, start - unreal.Vector(0, 0, 1500), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, True, [], unreal.DrawDebugTrace.NONE, True)
        gap = z - hit.to_tuple()[4].z if hit else 9999
        if not -100 < gap < 60:
            say("GAP", name, "%.0f cm over the next solid thing" % gap, hit.to_tuple()[9].get_actor_label() if hit and hit.to_tuple()[9] else "")
    say("DONE, nothing saved")


def test():
    import numpy as np
    import atmo_replan as r
    d = json.load(open(SAVED + "trial_things.json"))
    shapes = {k: np.array(v, float).reshape(-1, 3, 3) for k, v in d["shapes"].items()}
    bodies = [dict(name=t["mesh"], label=t["label"], at=t["o"], tris=shapes[t["mesh"]] @ np.array(t["m"]) + np.array(t["o"])) for t in d["things"] if len(shapes[t["mesh"]])]
    roofs = [b for b in bodies if "RoofFall" in b["name"]]
    found = sum(r.hits([b], (*b["tris"][len(b["tris"]) // 2].mean(0)[:2], 3000.0), (0, 0, -4000.0)) is not None for b in roofs)
    print("control: rays from above find %d of %d fallen roofs near my places; %d things in all" % (found, len(roofs), len(bodies)))
    bad = 0
    for p in PLACES:
        name, x, y, z, wide = p
        for b in (b for b in bodies if near(p, *b["at"][:2])):
            over = [r.hits([b], (x + q * wide * math.cos(k * math.pi / 4), y + q * wide * math.sin(k * math.pi / 4), z + 1500.0), (0, 0, -1500.0)) for q in (0.0, 0.5, 1.0) for k in range(8 if q else 1)]
            over = [1500.0 * (1 - w) for w in over if w is not None]
            before = [up for up in (30.0, 150.0, 300.0) if r.hits([b], (x, y, z + up), (0.0, 2650.0, 4240.0)) is not None]
            if over or before:
                bad += 1
                print("%s: %s %s %s%s" % (name, b["label"], b["name"], "up to %.0f cm over the source " % max(over) if over else "", "before it from the camera at +%s" % before if before else ""))
    near_roof = sorted((round(math.dist(p[1:3], b["at"][:2]) / 100, 1), p[0], b["name"][-10:], round(b["at"][2] - p[3])) for p in PLACES for b in roofs if math.dist(p[1:3], b["at"][:2]) < 900)
    print("fallen roofs within 9 m of a source (m, source, roof, height against the source cm):", near_roof)
    print("%d places, %d with something in or before them" % (len(PLACES), bad))


if __name__ == "__main__":
    try:
        import unreal  # noqa: F401
    except ImportError:
        test()
    else:
        in_editor()
