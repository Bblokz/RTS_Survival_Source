"""Step 2: take the single-player mission out of Coop_Berlin (the open map). Safe to run again.
Deletes the solo manager, AI controller, supply point response and division entries; gives Soviet actors to player 3;
switches every placed spawner's own start off; replaces the two ground decals that live in the solo map's folder."""
import unreal

LEVEL = "/Game/RTS_Survival/Maps/COOP/Coop_Berlin"
DATA = "/Game/RTS_Survival/Blueprints/Missions/COOP/Coop_Berlin"
DELETE = ("BP_MissionManager_C", "RTS_BP_EnemyController_C", "EnemySupplyPointResponse", "MissionDivisionEntryPoint")
FOOT = "/Game/RTS_Survival/Maps/GerMissions/Ger_Berlin/Footprint/"
A = unreal.CoopBerlinAuthoring
SUBSYSTEM = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def materials(actors):
    swap = {}
    for name in ("MI_BER_Foot_A0_FoundationSlab", "MI_BER_Foot_B0_WallBaseSoot"):
        target = DATA + "/Materials/" + name
        if not unreal.EditorAssetLibrary.does_asset_exist(target):
            unreal.EditorAssetLibrary.duplicate_asset(FOOT + name, target)
            unreal.EditorAssetLibrary.save_asset(target, False)
        swap[FOOT + name + "." + name] = unreal.load_asset(target)
    count = 0
    for actor in actors:
        for part in actor.get_components_by_class(unreal.DecalComponent):
            old = part.get_decal_material()
            if old and old.get_path_name() in swap:
                actor.modify()
                part.set_decal_material(swap[old.get_path_name()])
                count += 1
        for part in actor.get_components_by_class(unreal.MeshComponent):
            for index, old in enumerate(part.get_materials()):
                if old and old.get_path_name() in swap:
                    actor.modify()
                    part.set_material(index, swap[old.get_path_name()])
                    count += 1
    print("materials swapped", count)


def owners(actors):
    changed = 0
    for actor in actors:
        for part in actor.get_components_by_class(unreal.RTSComponent):
            if int(part.get_editor_property("owning_player")) == 2:
                problem = A.set_text(part, "OwningPlayer", "3")
                changed += 1
                if problem:
                    print("owner", actor.get_actor_label(), problem)
        if isinstance(actor, unreal.EnemyPlacementActor):
            problem = A.set_text(actor, "EnemyPlayer", "3")
            for path in ("bStartOnBeginPlay", "Timing.bStartOnBeginPlay"):
                if A.get_text(actor, path):
                    problem = problem or A.set_text(actor, path, "False")
            print("placement", actor.get_actor_label(), "player", A.get_text(actor, "EnemyPlayer"), "start",
                  A.get_text(actor, "bStartOnBeginPlay") or A.get_text(actor, "Timing.bStartOnBeginPlay"), problem)
    print("owners changed", changed)


def run():
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    if world.get_path_name().split(".")[0] != LEVEL:
        print("REFUSED: open map is", world.get_path_name())
        return
    for actor in SUBSYSTEM.get_all_level_actors():
        if actor.get_class().get_name() in DELETE:
            print("delete", actor.get_actor_label(), SUBSYSTEM.destroy_actor(actor))
    actors = SUBSYSTEM.get_all_level_actors()
    materials(actors)
    owners(actors)


run()


def settings():
    """The supply points start neutral or Soviet (player 3 here) and no source keeps a solo data asset."""
    for actor in SUBSYSTEM.get_all_level_actors():
        label = actor.get_actor_label()
        if label in ("SupplyPoint_Crane", "LTR_RelayFlag"):
            owner = "0" if label == "SupplyPoint_Crane" else "3"
            print(label, A.set_text(actor, "SupplyPointSettings.InitialOwningPlayer", owner),
                  A.get_text(actor, "SupplyPointSettings.InitialOwningPlayer"))
        for name in ("PatrolData", "MusterData", "SortieData", "Data"):
            if "GerCampaign" in A.get_text(actor, name):
                print(label, name, "cleared", A.set_text(actor, name, "None"))


settings()
