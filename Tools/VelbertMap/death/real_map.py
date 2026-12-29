"""Checks placement.json (or the file in DTH_PLACEMENT) on Ger_Velbert (opened read only) and saves a private copy to play on: Death/Tests/VEL_DTH_RealMap. Writes V:/RR_Velbert/death/real_map.json."""
import json, math, os, sys, time, traceback
import unreal
sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/terrain")
MAP = "/Game/RTS_Survival/Maps/GerMissions/Ger_Velbert"
COPY = "/Game/RTS_Survival/Blueprints/Environment/Velbert/Death/Tests/" + os.environ.get("DTH_COPY", "VEL_DTH_RealMap")
TUNING = os.environ.get("DTH_TUNING")                                  # another tuning for the sites of the copy (trial of round 7)
SKINS = os.environ.get("DTH_SKINS")                                    # folder whose MI_VEL_DTH_* the parts of the copy wear (trial of round 8)
say = lambda t: unreal.log("VELDTH " + t)
LEVEL = unreal.EditorLoadingAndSavingUtils


def ways(world, navs, filters, check, sites):
    paths = {p["id"]: p["raw"]["points"] for p in json.load(open("V:/RR_Velbert/terrain/gen/Ger_Velbert_layout.json"))["paths"]}
    asked = {"w1": paths["w1"], "w2": paths["w2"], "w3": paths["w3"], "home": paths["home"], "harvest3": [[-21000, -29600], [-7600, -7200], [7800, -10400], [17600, -10500]]}
    out = {}
    for agent, kind in (("Character", "infantry"), ("LightTank", "light"), ("MediumTank", "medium"), ("HeavyTank", "heavy")):
        for name, points in asked.items():
            metres, near, inside, missing = 0.0, [1e9] * 3, [0.0] * 3, 0
            for a, b in zip(points, points[1:]):
                route = unreal.NavigationSystemV1.find_path_to_location_synchronously(world, check._point(a), check._point(b), navs[agent], filters[agent])
                if route is None or not route.is_valid() or route.is_partial():
                    missing += 1
                    continue
                metres += route.get_path_length() / 100
                for p, q in zip(route.path_points, route.path_points[1:]):
                    n = max(1, int(math.hypot(q.x - p.x, q.y - p.y) / 25))
                    for i in range(n):
                        for k, s in enumerate(sites):
                            d = math.hypot(p.x + (q.x - p.x) * i / n - s[0], p.y + (q.y - p.y) * i / n - s[1])
                            near[k] = min(near[k], d)
                            inside[k] += (d < 1800) * math.hypot(q.x - p.x, q.y - p.y) / n / 100
            out["%s %s" % (name, kind)] = dict(metres=round(metres), missing=missing, nearest_m=[round(v / 100, 1) for v in near], inside_m=[round(v) for v in inside])
    return out


def run():
    import vel_common as pc
    import vel_nav_check as check
    pc.load_layout()
    LEVEL.load_map(MAP)
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    navs, filters = check.navs_and_filters()
    say("navigation %s" % sorted(navs))
    if os.environ.get("DTH_KEEP") == "1":                              # the saved map as it is: only look what stands there, and copy it
        data = json.load(open("V:/RR_Velbert/death/placement.json"))["actors"]
        here = {a.get_actor_label(): a for a in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors() if a.get_actor_label().startswith("VEL_DEATH_")}
        for e in data:
            a = here.pop(e["label"], None)
            p = a.get_actor_location() if a else None
            want = e["class"].rsplit("/", 1)[1].split(".")[0] + "_C"
            good = a and a.get_class().get_name() == want and math.hypot(p.x - e["at"][0], p.y - e["at"][1]) < 5 and abs(p.z - pc.ground_z(p.x, p.y)) < 15 and all(str(t) in [str(q) for q in a.tags] for t in e["tags"])
            say("%s %s %s" % ("ok" if good else "BAD", e["label"], (a.get_class().get_name(), round(p.x), round(p.y), round(p.z), round(pc.ground_z(p.x, p.y)), [str(q) for q in a.tags]) if a else "MISSING"))
        say("others with my prefix: %s" % list(here))
        if TUNING:
            for a in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors():
                if a.get_class().get_name().startswith("BP_VEL_DemeterSite"):
                    a.set_editor_property("tuning", unreal.load_asset(TUNING))
                    say("tuning of %s: %s" % (a.get_actor_label(), a.get_editor_property("tuning").get_path_name()))
        if SKINS:
            worn = 0
            for actor in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors():
                if not actor.get_actor_label().startswith("VEL_DEATH_"):
                    continue
                for part in actor.get_components_by_class(unreal.StaticMeshComponent):
                    for slot, skin in enumerate(part.get_materials()):
                        own = "%s/%s" % (SKINS, skin.get_name()) if skin else ""
                        if skin and skin.get_name() in ("MI_VEL_DTH_Hard", "MI_VEL_DTH_Story"):
                            part.set_material(slot, unreal.load_asset(own))
                            worn += part.get_material(slot).get_path_name().startswith(own)
            say("skins: %d slots wear %s" % (worn, SKINS))
        w = ways(world, navs, filters, check, [e["at"] for e in data[:3]])
        json.dump(w, open("V:/RR_Velbert/death/real_map_saved.json", "w"), indent=1)
        for k in w:
            say("%s: %s" % (k, w[k]))
        say("copy saved %s" % LEVEL.save_map(world, COPY))
        return
    data = json.load(open(os.environ.get("DTH_PLACEMENT", "V:/RR_Velbert/death/placement.json")))["actors"]
    sites = [a["at"] for a in data[:3]]
    result = {"before": ways(world, navs, filters, check, sites)}
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    old = [a for a in actors.get_all_level_actors() if a.get_actor_label().startswith("VEL_DEATH_")]      # the map holds the placed ones by now
    say("old ones taken out: %s" % [a.get_actor_label() for a in old])
    for a in old:
        actors.destroy_actor(a)
    for entry in data:
        x, y, z = entry["at"][0], entry["at"][1], pc.ground_z(*entry["at"][:2])
        a = actors.spawn_actor_from_class(unreal.EditorAssetLibrary.load_blueprint_class(entry["class"].rsplit(".", 1)[0]), unreal.Vector(x, y, z), unreal.Rotator(roll=0, pitch=0, yaw=entry["yaw"]))
        a.set_actor_scale3d(unreal.Vector(*[entry["scale"]] * 3))
        a.set_actor_label(entry["label"])
        a.set_editor_property("tags", [unreal.Name(t) for t in entry["tags"]])
        for k, v in entry["props"].items():
            a.set_editor_property(k, v)
        say("placed %s at %s" % (entry["label"], [round(v) for v in (x, y, z)]))
    begun = time.time()
    unreal.SystemLibrary.execute_console_command(world, "RebuildNavigation")
    say("navigation rebuilt in %d s" % (time.time() - begun))
    navs, filters = check.navs_and_filters()
    result["after"] = ways(world, navs, filters, check, sites)
    json.dump(result, open("V:/RR_Velbert/death/real_map.json", "w"), indent=1)
    for k in result["after"]:
        say("%s: before %s | after %s" % (k, result["before"][k], result["after"][k]))
    say("copy saved %s" % LEVEL.save_map(world, COPY))


try:
    run()
except Exception:
    unreal.log_warning("VELDTH FAIL " + traceback.format_exc())
