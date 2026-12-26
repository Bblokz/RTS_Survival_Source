# After nav_save.py (PARIS_NOSAVE=1): 50 cm cells of the whole play area, open or closed for heavy tanks and for infantry.  Writes <tag>/gaps_grid.bin/.json for gap_scan.py
import json, os, unreal, paris_nav_check as pn
def _whole(tag, step=50):
    w, ns, x0, x1, y0, y1 = pc.world(), unreal.NavigationSystemV1, -22500, 22500, -35000, 35000
    navs = {a.get_actor_label().replace("RecastNavMesh-", ""): a for a in pc.all_actors() if isinstance(a, unreal.RecastNavMesh)}
    names, data, ground, reach = ("HeavyTank", "Character"), bytearray(), {}, unreal.Vector(25, 25, 150)
    for n in names:
        filt, nav, ask = unreal.EditorAssetLibrary.load_blueprint_class(pn.FILTERS + dict(pn.AGENTS)[n]), navs[n], ns.project_point_to_navigation
        for y in range(y0, y1, step):
            for x in range(x0, x1, step):
                key = (x // 200, y // 200)
                if key not in ground: ground[key] = pc.ground_z(key[0] * 200 + 100, key[1] * 200 + 100)
                data.append(ask(w, unreal.Vector(x, y, ground[key]), nav, filt, reach) is not None)
    open(pc.WORK + tag + "/gaps_grid.bin", "wb").write(bytes(data))
    json.dump({"x": [x0, x1], "y": [y0, y1], "step": step, "names": names}, open(pc.WORK + tag + "/gaps_grid.json", "w"))
    print("whole grid written", len(data))
_whole(os.environ["PARIS_TAG"])
