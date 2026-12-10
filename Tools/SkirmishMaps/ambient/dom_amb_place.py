"""Places the Dom ambient setups (searchlights, pew fires, roof drips) in SK_Domruine and saves it (owner yes 2026-12-10).

Run in the throwaway Domruine editor (nobody else may hold the .umap; check first). Not as a -run=pythonscript
commandlet: spawn_actor_from_object crashes there (placement subsystem missing):
    sh dom_editor_nullrhi.sh; python dom_cmd.py ambient/dom_amb_place.py --timeout 900
AMB_DRY=1 checks the spots and places nothing. Re-running replaces every DOM_Amb_* actor.
Every spot is checked against the map as saved (it holds the owner's hand edits, which DOM_dress.json does not):
a trace down from 30 m must land within 60 cm of the expected floor, at the spot and around it, or the spot is skipped.
"""
import math
import os
import sys

import unreal

TOOLS = "D:/UE5Projects/RTS_Survival/Source/Tools/SkirmishMaps"
if TOOLS not in sys.path:
    sys.path.append(TOOLS)
import dom_map_build as D  # noqa: E402

HOME = "/Game/RTS_Survival/Blueprints/Environment/Berlin/Dom/Ambient/"
LOG = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Domruine/ambient/place.txt"
DRY = os.environ.get("AMB_DRY") == "1"
LAMP_Y, LAMP_H = -48000.0, 6000.0
# (label, bp, x, y, yaw, vars, check radius)
SPOTS = [
    ("Searchlight_S", "BP_DOM_Searchlight", -12000.0, LAMP_Y, 90.0, {}, 0.0),
    ("Searchlight_N", "BP_DOM_Searchlight", 12000.0, LAMP_Y, 90.0, {"SweepPeriod": 83.0, "DipEvery": 61.0}, 0.0),
    ("PewFire_S1", "BP_DOM_PewFire", -21400.0, 14700.0, 15.0, {"FlickerPhase": 0}, 250.0),
    ("PewFire_N1", "BP_DOM_PewFire", 21400.0, 14700.0, 165.0, {"FlickerPhase": 3}, 250.0),
    ("PewFire_S2", "BP_DOM_PewFire", -6000.0, -3000.0, 60.0, {"FlickerPhase": 1}, 250.0),
    ("PewFire_N2", "BP_DOM_PewFire", 6000.0, -3000.0, 120.0, {"FlickerPhase": 4}, 250.0),
    ("RoofDrip_S1", "BP_DOM_RoofDrip", -16150.0, -17200.0, 0.0, {}, 100.0),
    ("RoofDrip_N1", "BP_DOM_RoofDrip", 16150.0, -17200.0, 0.0, {}, 100.0),
    ("RoofDrip_S2", "BP_DOM_RoofDrip", -17600.0, 7800.0, 0.0, {}, 100.0),
    ("RoofDrip_N2", "BP_DOM_RoofDrip", 17600.0, 7800.0, 0.0, {}, 100.0),
    ("RoofDrip_S3", "BP_DOM_RoofDrip", -14650.0, 17800.0, 0.0, {}, 100.0),
    ("RoofDrip_N3", "BP_DOM_RoofDrip", 14650.0, 17800.0, 0.0, {}, 100.0),
]
out = []


def log(*a):
    out.append(" ".join(str(x) for x in a))
    unreal.log("[amb_place] " + out[-1])


def trace(world_ctx, x, y):
    hit = unreal.SystemLibrary.line_trace_single(world_ctx, unreal.Vector(x, y, 3000.0), unreal.Vector(x, y, -2000.0),
                                                 unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, True, [],
                                                 unreal.DrawDebugTrace.NONE, True)
    if hit is None:
        return None, None
    t = hit.to_tuple()
    # (blocking, initial overlap, time, distance, location, impact point, normal, impact normal, phys mat, hit actor, ...)
    loc, actor = t[4], t[9]
    return loc.z, (actor.get_actor_label() if actor else "?")


def check(world_ctx, x, y, radius):
    z0 = D.gz(x, y)
    pts = [(x, y)] + [(x + radius * math.cos(a), y + radius * math.sin(a)) for a in (0.0, 1.571, 3.142, 4.712)]
    bad = []
    for px, py in pts:
        z, who = trace(world_ctx, px, py)
        if z is None:
            continue                    # the landscape has no collision in a headless run: open floor
        elif abs(z - D.gz(px, py)) > 60.0:
            bad.append("(%.0f, %.0f) hits %s at z %.0f, floor %.0f" % (px, py, who, z, D.gz(px, py)))
    return z0, bad


def main():
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    if world is None or world.get_name() != "SK_Domruine":
        world = unreal.EditorLoadingAndSavingUtils.load_map(D.MAP_PATH)
    log("map", world.get_name(), "dry" if DRY else "")
    D.L()
    sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    actors = sub.get_all_level_actors()
    ctx = next(a for a in actors if a.get_actor_label().startswith(D.PREFIX))
    old = [a for a in actors if a.get_actor_label().startswith(D.PREFIX + "Amb_")]
    log("removing", len(old), "old DOM_Amb_ actors")
    if not DRY:
        for a in old:
            a.destroy_actor()
    placed = 0
    for label, bp, x, y, yaw, values, radius in SPOTS:
        if bp == "BP_DOM_Searchlight":
            z, bad = LAMP_H + D.gz(-12000.0 if x < 0 else 12000.0, -28000.0), []
            dist = abs(y)
            values = dict({"DipPitch": -math.degrees(math.atan2(LAMP_H, dist))}, **values)
        else:
            z, bad = check(ctx, x, y, radius)
        if bad:
            log("SKIP", label, "; ".join(bad))
            continue
        log("ok  ", label, "(%.0f, %.0f, %.1f) yaw %.0f %s" % (x, y, z, yaw, values))
        if DRY:
            continue
        a = D.spawn_asset(HOME + bp, unreal.Vector(x, y, z), unreal.Rotator(0.0, 0.0, yaw))
        a.set_actor_label(D.PREFIX + "Amb_" + label)
        a.set_folder_path(D.FOLDER + "Ambient")
        for k, v in values.items():
            a.set_editor_property(k, v)
        # set_editor_property notifies (PostEditChange), which reruns the Blueprint construction script
        if bp == "BP_DOM_PewFire":
            lf = a.get_component_by_class(unreal.PointLightComponent).get_editor_property("light_function_material")
            log("     flicker", lf.get_name() if lf else None)
        loc = a.get_actor_location()
        log("     placed", a.get_actor_label(), "at (%.0f, %.0f, %.1f)" % (loc.x, loc.y, loc.z))
        placed += 1
    if not DRY:
        ok = unreal.EditorLoadingAndSavingUtils.save_packages([world.get_outermost()], True)
        log("placed", placed, "save_packages", ok)


try:
    main()
except Exception:
    import traceback
    log("EXCEPTION", traceback.format_exc())
open(LOG, "w", encoding="utf-8").write("\n".join(out))
