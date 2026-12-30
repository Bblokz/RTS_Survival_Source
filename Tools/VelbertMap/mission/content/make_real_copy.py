"""Makes Ger_Velbert_Mission: a throwaway copy of the saved real map with the mission in it, for headless runs before the map agent has taken
the delivery. The file of the real map is copied and never opened. Delete the copy when Ger_Velbert itself carries the mission.

Packages that stand on the real map as grey boxes only are set down from their placement.json; those of the bridges from the draft while
there is no more. With VELBERT_BOXES=1 the copy keeps the boxes, as the real map is now.
"""
import os
import shutil
import sys
import traceback

import unreal

CODE = "D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/"
sys.path[:0] = [CODE + "mission/content", CODE + "terrain"]
import plan                     # noqa: E402
import ue                       # noqa: E402
import wire_map                 # noqa: E402
import vel_common as terrain    # noqa: E402

REAL = "/Game/RTS_Survival/Maps/GerMissions/Ger_Velbert"
COPY = REAL + "_Test/Ger_Velbert_Mission"  # outside the folder that is always packaged
CONTENT = "D:/UE5Projects/RTS_Survival/Content/"
DROP = "V:/RR_Velbert/"
# Those without any tag or class of ours stay with the map agent.
PACKAGES = ("bridges", "death", "decoy", "guns", "workshop")


def disk(package):
    return CONTENT + package[len("/Game/"):] + ".umap"


def open_copy():
    shutil.copyfile(disk(REAL), disk(COPY))
    unreal.AssetRegistryHelpers.get_asset_registry().scan_paths_synchronous([COPY.rsplit("/", 1)[0]], True)
    unreal.EditorLoadingAndSavingUtils.load_map(COPY)
    if terrain.world().get_path_name().split(".")[0] != COPY:
        raise RuntimeError("the copy did not open")


def spawn(row):
    kind = ue.EAL.load_blueprint_class(row["class"].rsplit(".", 1)[0]) if row["class"].startswith("/Game/") else unreal.load_class(None, row["class"])
    x, y, z = (list(row["at"]) + [0.0])[:3]
    if row.get("ground"):
        z = terrain.ground_z(x, y) + float(row.get("dz", 0.0))
    actor = terrain.spawn(kind, x, y, z, row.get("yaw", 0.0), row["label"], None, row.get("scale", 1.0))
    if row.get("pitch") or row.get("roll"):
        actor.set_actor_rotation(terrain.rot(row.get("yaw", 0.0), row.get("pitch", 0.0), row.get("roll", 0.0)), False)
    actor.set_editor_property("tags", [unreal.Name(tag) for tag in row.get("tags", [])])
    for name, value in (row.get("props") or {}).items():
        is_asset = isinstance(value, str) and value.startswith("/Game/")
        actor.set_editor_property(name, unreal.load_asset(value.rsplit(".", 1)[0]) if is_asset else value)


def set_down(package):
    path = next((p for p in (DROP + package + "/placement.json", DROP + package + "/placement_draft.json") if os.path.exists(p)), None)
    if path is None:
        ue.log("package %s: nothing delivered" % package)
        return
    data = plan.read(path)
    if any(a.get_actor_label().startswith(data["prefix"]) for a in terrain.all_actors()):
        ue.log("package %s: on the map already" % package)
        return
    for box in [a for a in terrain.all_actors() if a.get_actor_label().startswith("STAND_%s_" % package)]:
        terrain.actors_sub().destroy_actor(box)
    for row in data["actors"]:
        spawn(row)
    ue.log("package %s: %d actors from %s" % (package, len(data["actors"]), os.path.basename(path)))


def limit_camera():
    """The play area for the camera, as the map agent places it from round 5 on. VELBERT_NO_CAMERA_BOX=1 tests a map without it."""
    if os.environ.get("VELBERT_NO_CAMERA_BOX") or any("VEL_CameraBounds" in [str(t) for t in a.tags] for a in terrain.all_actors()):
        return
    box = terrain.spawn(unreal.TriggerBox, 0.0, 0.0, 0.0, 0.0, "VEL_CameraBounds", None, 1.0)
    shape = box.get_component_by_class(unreal.BoxComponent)
    shape.set_box_extent(unreal.Vector(30000.0, 34600.0, 20000.0))
    shape.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    box.set_editor_property("tags", [unreal.Name("VEL_CameraBounds")])
    ue.log("camera box placed by this script")


def main():
    terrain.load_layout()
    open_copy()
    limit_camera()
    if not os.environ.get("VELBERT_BOXES"):
        for package in PACKAGES:
            set_down(package)
    row = plan.read("placement.json")["actors"][0]
    there = [a for a in terrain.all_actors() if row["tags"][0] in [str(t) for t in a.tags]]
    if not there:
        spawn(dict(row, ground=False, at=[row["at"][0], row["at"][1], row["dz"]]))
    for line in wire_map.wire(terrain.world()):
        ue.log("mission " + line)
    tags = {str(t) for a in terrain.all_actors() for t in a.tags if str(t).startswith("VEL_")}
    ue.log("tags on the map: %d %s" % (len(tags), ",".join(sorted(tags))))
    if not unreal.EditorLoadingAndSavingUtils.save_packages([terrain.world().get_outermost()], False):
        ue.problem("the copy was not saved")
    ue.log("size of the copy: %.1f MB" % (os.path.getsize(disk(COPY)) / 1.0e6))


try:
    main()
except Exception:
    ue.problem(traceback.format_exc())
ue.finish("real copy")
