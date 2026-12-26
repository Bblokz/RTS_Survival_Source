# After nav_save.py (PARIS_NOSAVE=1): which 50 cm cells round the Tower and the wreck are open, per class, and where the loose pieces lie.  Writes <tag>/<PARIS_SCAN>_grid.bin/.json
import json, os, unreal, paris_nav_check as pn
def _grid(tag, out, x0=-14000, x1=10000, y0=-10000, y1=1000, step=50):
    w, ns = pc.world(), unreal.NavigationSystemV1
    navs = {a.get_actor_label().replace("RecastNavMesh-", ""): a for a in pc.all_actors() if isinstance(a, unreal.RecastNavMesh)}
    data, names = bytearray(), ("HeavyTank", "LightTank", "Character")
    for n in names:
        filt = unreal.EditorAssetLibrary.load_blueprint_class(pn.FILTERS + dict(pn.AGENTS)[n])
        for y in range(y0, y1, step):
            for x in range(x0, x1, step):
                data.append(ns.project_point_to_navigation(w, unreal.Vector(x, y, max(pc.ground_z(x, y), -60.0)), navs[n], filt, unreal.Vector(25, 25, 250)) is not None)
    pieces = []
    for a in pc.all_actors():
        l = a.get_actor_label()
        if not l.startswith(("PAR_TOWER_", "CITY_Wrecks", "PAR_CATACOMBS_Station")): continue
        for c in a.get_components_by_class(unreal.StaticMeshComponent):
            if c.static_mesh is None or c.get_collision_enabled() == unreal.CollisionEnabled.NO_COLLISION: continue
            b, t = c.static_mesh.get_bounding_box(), c.get_world_transform()
            pieces.append((l, [[round(v) for v in t.transform_location(unreal.Vector(x, y, b.min.z)).to_tuple()[:2]] for x, y in ((b.min.x, b.min.y), (b.max.x, b.min.y), (b.max.x, b.max.y), (b.min.x, b.max.y))]))
    open(pc.WORK + tag + "/" + out + "_grid.bin", "wb").write(bytes(data))
    json.dump({"x": [x0, x1], "y": [y0, y1], "step": step, "names": names, "pieces": pieces}, open(pc.WORK + tag + "/" + out + "_grid.json", "w"))
    print("grid written", out, len(data))
_grid(os.environ["PARIS_TAG"], os.environ.get("PARIS_SCAN", "turn_scan"))
