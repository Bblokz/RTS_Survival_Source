"""Defender points of the three yards: only their x and y, from pockets_layout.py. No mesh, no other component.

    bash Source/Tools/WarsawMap/pockets/ue.sh <log> POC_SCRIPT=pockets_points.py POC_POINTS=rehearse|import|read

rehearse  sets the points in memory, loads the map and compares its placed yards; saves nothing
import    sets the points and saves the three yard Blueprints
read      compares what is on disk with the layout (fresh process), with POC_MAP=/Game/... the placed yards of that map too; saves nothing
"""
import os
import sys

os.environ["POC_STEPS"] = ""
sys.path[:0] = ["D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/pockets"]
import unreal  # noqa: E402

import pockets_build as pb  # noqa: E402  (POC_STEPS is empty: it only brings its helpers)
import pockets_layout as L  # noqa: E402

MODE = os.environ.get("POC_POINTS", "read")
MAP = os.environ.get("POC_MAP") or L.HOME + "/TMP_WarsawPocketsDry"                       # rehearse on a private copy of the map


def points(cfg):
    return {"Defender_%02d" % i: unreal.Vector(x * 100, y * 100, z * 100) for i, (x, y, z, _yaw) in enumerate(cfg["points"]["Defender"])}


def same(a, b):
    return max(abs(a.x - b.x), abs(a.y - b.y), abs(a.z - b.z)) < 0.1


def compare(what, found, cfg):
    wrong = [n for n, at in points(cfg).items() if n not in found or not same(found[n], at)]
    if wrong:
        pb.fail("%s: %s" % (what, [(n, str(found.get(n))) for n in wrong]))
    else:
        pb.log("%s: 6 points right" % what)


def blueprints():
    for cfg in L.YARDS.values():
        bp = pb.need(L.HOME + "/" + cfg["bp"])
        named = pb.rb._named(bp)
        if MODE != "read":
            for name, at in points(cfg).items():
                named[name][1].set_editor_property("relative_location", at)
            unreal.BlueprintEditorLibrary.compile_blueprint(bp)
            named = pb.rb._named(bp)
        compare(cfg["bp"], {n: named[n][1].get_editor_property("relative_location") for n in points(cfg) if n in named}, cfg)
        if MODE == "import":
            pb.save(bp)


def placed():
    """The yards on the map: do they follow the Blueprint, or did the map keep points of its own?"""
    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).load_level(MAP)
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
    for cfg in L.YARDS.values():
        mine = [a for a in actors if a.get_class().get_name() == cfg["bp"] + "_C"]
        if len(mine) != 1:
            pb.fail("%s: %d on the map" % (cfg["bp"], len(mine)))
            continue
        comps = {c.get_name(): c.get_editor_property("relative_location") for c in mine[0].get_components_by_class(unreal.SceneComponent)}
        compare("map: " + mine[0].get_actor_label(), comps, cfg)


blueprints()
if MODE == "import":
    pb.save_the_rest()
elif MODE == "rehearse" or os.environ.get("POC_MAP"):
    placed()
pb.log("POINTS %s RESULT %s" % (MODE, "OK" if not pb.FAILS else "FAIL %d" % len(pb.FAILS)))
