"""test.sh place   Opens my scratch copy of Ger_Velbert without graphics (the original is never saved), sets the other packages' placement lists on it (what loads), runs place.py twice
and measures. Runs before the first viewport tick (spawning later crashes without graphics). Result: V:/RR_Velbert/living/test/place.json, log tag VELLIV."""
import collections
import json
import os
import sys
import time
import traceback

import unreal as u

TOOL = "D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/"
sys.path[:0] = [TOOL + "living", TOOL + "terrain"]
import vel_common as pc             # noqa: E402

DROP = "V:/RR_Velbert/"
OUT = {}


def log(*a):
    u.log("VELLIV " + " ".join(str(v) for v in a))


def ground_by_trace(w, x, y):
    for hit in u.SystemLibrary.line_trace_multi(w, u.Vector(x, y, 4000), u.Vector(x, y, -3000), u.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [], u.DrawDebugTrace.NONE, True) or []:
        data = hit.to_tuple()
        if isinstance(data[9], u.LandscapeProxy):
            return data[5].z
    return None


def measure(w, placed):
    import vel_living_place as place
    plan = {i["label"]: i for i in json.load(open(DROP + ("living/r7/plan.json" if os.environ.get("VEL_LIV_TRIAL") else "living/plan.json")))["items"]}
    actors = {a.get_actor_label(): a for a in pc.all_actors()}
    OUT["missing_actors"] = [p["label"] for p in placed if p["label"] not in actors]
    off, no_land, stands_in, moved = [], [], [], []
    for p in placed:
        a, item = actors.get(p["label"]), plan[p["label"]]
        if a is None:
            continue
        at = a.get_actor_location()
        if abs(at.x - p["at"][0]) + abs(at.y - p["at"][1]) + abs(at.z - p["at"][2]) > 2:
            moved.append(p["label"])
        z = ground_by_trace(w, at.x, at.y)
        if z is None:
            no_land.append(p["label"])
        elif abs(z - pc.ground_z(at.x, at.y)) > 12:
            off.append((p["label"], round(z - pc.ground_z(at.x, at.y))))
        if item["kind"] not in place.FIXED:
            what = place.blocked(w, at.x, at.y, at.z, 60)
            if what:
                stands_in.append((p["label"], what))
    OUT.update(landscape_differs=off, no_landscape=no_land, stands_in=stands_in, moved_by_spawn=moved)


def first_look(when):
    """Everything that follows a mission actor must stand on the saved map as in that actor's first state: an unlit lie without a lamp or a flame."""
    import kinds as K
    import motion
    wrong, dark, lit = [], 0, 0
    plan = {i["label"]: i for i in json.load(open(DROP + ("living/r7/plan.json" if os.environ.get("VEL_LIV_TRIAL") else "living/plan.json")))["items"]}
    for a in pc.all_actors():
        item = plan.get(a.get_actor_label())
        if item is None or not (item["kind"] == "Train" or item.get("tag")):
            continue
        visible, _r, _s, effects, glow, _soot = (True, False, False, False, 0.0, 0.0) if item["kind"] == "Train" else K.looks(item["kind"], item["tag"])[0]
        lamps = [c.get_editor_property("visible") for c in a.get_components_by_class(u.LightComponent)]
        smoke = [c.get_editor_property("auto_activate") for c in a.get_components_by_class(u.NiagaraComponent)]
        meshes = [c for c in a.get_components_by_class(u.StaticMeshComponent)]
        glows = [round(c.get_editor_property("custom_primitive_data").get_editor_property("data")[motion.SLOTS["GlowTo"]], 2) for c in meshes]
        ok = all(v == (effects and visible) for v in lamps) and all(v == effects for v in smoke) and all(g == glow for g in glows) and all(c.get_editor_property("visible") == visible for c in meshes)
        ok = ok and (item["kind"] == "Train" or a.get_editor_property("default_look").get_editor_property("glow") == glow)
        dark, lit = dark + (glow == 0), lit + (glow > 0)
        if not ok:
            wrong.append((a.get_actor_label(), lamps, smoke, glows))
    OUT["first_look_" + when] = dict(dark=dark, lit=lit, wrong=wrong[:12], wrong_count=len(wrong))


def saved_and_loaded():
    """Saves my own scratch copy (never the original), loads it again and looks once more."""
    levels = u.get_editor_subsystem(u.LevelEditorSubsystem)
    if not pc.world().get_path_name().startswith(pc.MAP_PATH + "."):
        raise RuntimeError("this is not my copy: " + pc.world().get_path_name())
    OUT["copy_saved"] = levels.save_current_level()
    levels.load_level("/Engine/Maps/Templates/Template_Default")
    levels.load_level(pc.MAP_PATH)
    first_look("after_loading")


def main():
    start = time.time()
    pc.without_graphics()
    pc.MAP_PATH = "/Game/RTS_Survival/Maps/GerMissions/Ger_Velbert/Scratch/Living_Scratch"          # oncopy.sh made it
    pc.open_map()
    pc.load_layout()
    w = pc.world()
    log("map open after %.0f s, %d actors" % (time.time() - start, len(pc.all_actors())))
    tags = collections.Counter(str(t) for a in pc.all_actors() for t in a.tags if str(t).startswith("VEL_"))
    OUT["tags_in_map"] = dict(tags)
    import hosts
    hosts.others(OUT)
    import vel_living_place as place
    start = time.time()
    first = place.run(w)
    OUT["seconds"] = round(time.time() - start, 1)
    report = json.load(open(DROP + ("living/r7/placed.json" if os.environ.get("VEL_LIV_TRIAL") else "living/placed.json")))
    OUT.update(placed=len(first), aside=report["moved"], left_out=report["left_out"], kinds=dict(collections.Counter(p["label"].rsplit("_", 1)[0] for p in first)))
    measure(w, first)
    second = place.run(w)
    again = json.load(open(DROP + ("living/r7/placed.json" if os.environ.get("VEL_LIV_TRIAL") else "living/placed.json")))
    OUT["again"] = dict(placed=len(second), removed=again["removed"], same_places=[p["at"] for p in first] == [p["at"] for p in second])
    first_look("placed")
    OUT["hidden_parts_of_guns"] = sorted("%s.%s %s" % (a.get_actor_label(), c.get_name(), "hidden" if not c.get_editor_property("visible") else "STILL SEEN") for a in pc.all_actors()
                                         if a.get_actor_label().startswith(("VEL_GUN_Searchlight", "VEL_GUN_Locator")) for c in a.get_components_by_class(u.StaticMeshComponent))
    saved_and_loaded()


try:
    import winding_ue
    OUT["winding"] = winding_ue.check()
except Exception:  # noqa: BLE001
    OUT["winding"] = traceback.format_exc()
try:
    main()
except Exception:  # noqa: BLE001
    OUT["error"] = traceback.format_exc()
    log("ERROR", OUT["error"])
json.dump(OUT, open(DROP + ("living/r7/test/place.json" if os.environ.get("VEL_LIV_TRIAL") else "living/test/place.json"), "w"), indent=1, default=str)
for key, value in OUT.items():
    log(key, str(value)[:1400])
log("DONE place, not saved")
u.SystemLibrary.quit_editor()
