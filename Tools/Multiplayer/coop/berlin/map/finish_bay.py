"""Step 5: truck bay of the neutral crane, and solo references inside the copied train assets (reported, then remapped)."""
import json

import unreal

ROOT = "/Game/RTS_Survival/Blueprints/Missions/COOP/Coop_Berlin"
TRAIN = ROOT + "/DataAssets/Train/"
S = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
A = unreal.CoopBerlinAuthoring
W = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
L = json.load(open("D:/UE5Projects/RTS_Survival/Source/Tools/Multiplayer/coop/berlin/layout/layout.json"))
R = unreal.AssetRegistryHelpers.get_asset_registry()


def ground(x, y):
    height = A.ground_height(W, unreal.Vector2D(x, y))
    return height[0] if isinstance(height, tuple) else height


def bay():
    data = L["truck_bay"]
    for actor in S.get_all_level_actors():
        if "SupplyPoint_TowerCrane" not in actor.get_class().get_name():
            continue
        for part in actor.get_components_by_class(unreal.SceneComponent):
            for name, key in (("TruckApproachPoint", "approach"), ("TruckParkPoint", "park"), ("TruckExitPoint", "exit")):
                if part.get_name() == name:
                    x, y = data[key]
                    part.modify()
                    part.set_world_location_and_rotation(unreal.Vector(x, y, ground(x, y) + 5),
                                                         unreal.Rotator(0, 0, data["yaw"]), False, True)
                    print(name, part.get_world_location())


def solo_links():
    options = unreal.AssetRegistryDependencyOptions(True, True, True, True, True)
    for path in unreal.EditorAssetLibrary.list_assets(ROOT, True, False):
        package = path.split(".")[0]
        bad = [str(d) for d in (R.get_dependencies(package, options) or [])
               if "/GerCampaign/" in str(d) or "/GerMissions/" in str(d)]
        if bad:
            print(package.rsplit("/", 1)[1], bad)


bay()
solo_links()


def exits():
    """Sorties leave over the western (Soviet) map edge, away from both human bases."""
    for actor in S.get_all_level_actors():
        if actor.get_class().get_name() == "EnemyRunwaySortieBase":
            base = actor.get_actor_location()
            text = ",".join("(X=%.1f,Y=%.1f,Z=%.1f)" % (x - base.x, -52500 - base.y, 2750 - base.z) for x in (-18000, 0, 18000))
            print("exits", A.set_text(actor, "ExitPoints", "(" + text + ")") or "ok")


exits()
print("gate", A.gate_problem(W))
