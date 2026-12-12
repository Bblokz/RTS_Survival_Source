"""Places the "Dome settles + breathes" ambience (gh_amb_build.py BPs) in SK_Greenhouse. Run in the map's editor:
    python gh_cmd.py gh_amb_place.py
Re-running replaces every GH_Amb_* actor. Only audio components: no collision, no navigation effect. Does not save.
Dome centre (-2100, 0), specimen root (-3000, 0) from GH_layout.json; +X north, +Y east.
"""
import sys

sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/SkirmishMaps")
import unreal  # noqa: E402
import gh_map_build as G  # noqa: E402

HOME = "/Game/RTS_Survival/Blueprints/Environment/Greenhouse/Ambient/"
FOLDER = "Greenhouse/Ambient"
# label, BP, x, y, extra volume per component
SPOTS = [
    ("GH_Amb_DomeSettle_N", "BP_GH_DomeSettle", 4300, 0, {}),
    ("GH_Amb_DomeSettle_S", "BP_GH_DomeSettle", -8500, 0, {}),
    ("GH_Amb_DomeSettle_W", "BP_GH_DomeSettle", -2100, -6400, {"GroanSoundVolume": 0.0}),   # one groan per half
    ("GH_Amb_DomeSettle_E", "BP_GH_DomeSettle", -2100, 6400, {"GroanSoundVolume": 0.0}),
    ("GH_Amb_RootBreath", "BP_GH_RootBreath", -3000, 0, {}),
]

sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
removed = 0
for a in sub.get_all_level_actors():
    if a.get_actor_label().startswith("GH_Amb_"):
        sub.destroy_actor(a)
        removed += 1
placed = []
for label, bp, x, y, vols in SPOTS:
    cls = unreal.EditorAssetLibrary.load_blueprint_class(HOME + bp)
    z = G.gz(x, y)
    a = sub.spawn_actor_from_class(cls, unreal.Vector(x, y, z), unreal.Rotator(0, 0, 0))
    a.set_actor_label(label)
    a.set_folder_path(FOLDER)
    for k, v in vols.items():
        a.set_editor_property(k, v)
    placed.append("%s (%d, %d, %d)" % (label, x, y, z))
print("removed %d, placed %d: %s" % (removed, len(placed), "; ".join(placed)))
print("OK")
