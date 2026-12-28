"""Builds /Game/RTS_Survival/Maps/UnitTests/UT_RunningGear from the small template map and the files of make_test_ground.py."""
import json
import unreal

TEMPLATE = "/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall"
MAP = "/Game/RTS_Survival/Maps/UnitTests/UT_RunningGear"
FILES = "D:/UE5Projects/RTS_Survival/Saved/RunningGear/map/"
TIGER = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Heavy/Tiger/"
RVT = "/Game/RTS_Survival/Meshes/RVTs/"
COMPONENTS, QUADS, QUAD_CM = 12, 127, 50.0
START = (-33000.0, 33000.0)
SHOW_TAG = "RunningGearShow"                    # the test removes these tanks before it spawns its own
KEEP = ("NavMeshBoundsVolume", "PlayerStart", "SkyLight", "ExponentialHeightFog", "BP_FogOfWar_Manager_C",
        "BP_DeformationManager_C", "RTS_BP_EnemyController_C", "BP_MissionManager_C", "RTS_PLayerStart_C", "RecastNavMesh",
        "DirectionalLight", "BlockingVolume", "RuntimeVirtualTextureVolume", "BP_Outliner_World_Actor_C",
        "PostProcessVolume", "WorldSettings", "WorldDataLayers", "AbstractNavData", "Brush", "SkyAtmosphere", "Landscape")


def say(*parts):
    print("ZZ", *parts)


def actors():
    return unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()


def set_box(actor, x, y, z, ex, ey, ez):
    actor.set_actor_rotation(unreal.Rotator(0, 0, 0), False)
    _, extent = actor.get_actor_bounds(False)
    scale = actor.get_actor_scale3d()
    actor.set_actor_scale3d(unreal.Vector(scale.x * ex / extent.x, scale.y * ey / extent.y, scale.z * ez / extent.z))
    actor.set_actor_location(unreal.Vector(x, y, z), False, False)


def make_landscape(info):
    old = [a for a in actors().get_all_level_actors() if isinstance(a, unreal.Landscape)][0]
    body = old.get_editor_property("body_instance")
    ground = old.get_editor_property("default_phys_material")
    material = old.get_editor_property("landscape_material")
    targets = old.get_editor_property("target_layers")
    infos = {str(name): settings.get_editor_property("layer_info_obj") for name, settings in targets.items()}
    say("layers", {k: v.get_path_name() if v else None for k, v in infos.items()})
    actors().destroy_actor(old)
    landscape = unreal.RTSShortsLandscapeLibrary.create_painted_landscape(
        world(), unreal.Vector(-info["half"], -info["half"], 0), unreal.Vector(QUAD_CM, QUAD_CM, 100),
        COMPONENTS, COMPONENTS, QUADS, material, FILES + "height.r16",
        [infos["Sand"], infos["DesertGravel"]], [FILES + "sand.r8", FILES + "gravel.r8"], "RunningGear_Landscape")
    # Units only drive on ground that blocks the Landscape trace channel: keep the profile of the template.
    landscape.set_editor_property("body_instance", body)
    landscape.set_editor_property("default_phys_material", ground)
    landscape.set_editor_property("runtime_virtual_textures", [unreal.load_asset(RVT + "RVT_Environment"),
                                                               unreal.load_asset(RVT + "RVT_Height")])
    say("landscape", landscape.get_path_name())
    return landscape


def fit_actors(info, landscape):
    half, thick, blockers = info["half"], 600.0, []
    low, high = info["z_min"] - 300, info["z_max"] + 1200
    for actor in actors().get_all_level_actors():
        name = actor.get_class().get_name()
        if name == "BP_FogOfWar_Manager_C":
            actor.set_actor_location(unreal.Vector(0, 0, 100), False, False)
            actor.set_editor_property("map_extent", half)
        elif name == "NavMeshBoundsVolume":
            set_box(actor, 0, 0, (low + high) / 2, half, half, (high - low) / 2)
            unreal.NavigationSystemV1.get_navigation_system(world()).on_navigation_bounds_updated(actor)
        elif name == "BlockingVolume":
            blockers.append(actor)
        elif name == "RTS_PLayerStart_C":
            actor.set_actor_location(unreal.Vector(START[0], START[1], 44), False, False)
        elif name == "PlayerStart":
            actor.set_actor_location(unreal.Vector(START[0] + 1500, START[1], 100), False, False)
        elif name in ("RTS_BP_EnemyController_C", "BP_MissionManager_C"):
            actor.set_actor_location(unreal.Vector(START[0], START[1], 1500), False, False)
        elif name == "RuntimeVirtualTextureVolume":
            actor.set_actor_location(unreal.Vector(-half, -half, low), False, False)
            actor.set_actor_scale3d(unreal.Vector(2 * half, 2 * half, high - low))
            actor.get_component_by_class(unreal.RuntimeVirtualTextureComponent).set_editor_property("bounds_align_actor", landscape)
    spots = [(half + thick, 0, thick, half + 2 * thick), (-half - thick, 0, thick, half + 2 * thick),
             (0, half + thick, half + 2 * thick, thick), (0, -half - thick, half + 2 * thick, thick)]
    for actor, (x, y, ex, ey) in zip(blockers, spots):
        set_box(actor, x, y, 0, ex, ey, 4000)
    say("blockers", len(blockers))


def place_show_tanks():
    """Three of each to drive around by hand, at the edge of the hills near the start."""
    for column, name in enumerate(("Ger_Vehicle_TigerH1", "LiveTracks/Ger_Vehicle_TigerH1_LiveTracks")):
        tank_class = unreal.EditorAssetLibrary.load_blueprint_class(TIGER + name)
        for number in range(3):
            tank = actors().spawn_actor_from_class(tank_class, unreal.Vector(-29500 + 900 * number, 32000 - 1200 * column, 40))
            tank.set_editor_property("tags", [SHOW_TAG])
            tank.set_actor_label("%s_%d" % (name.split("/")[-1], number + 1))


def main():
    info = json.load(open(FILES + "info.json"))
    if unreal.EditorAssetLibrary.does_asset_exist(MAP):
        unreal.EditorAssetLibrary.delete_asset(MAP)
    # The template is changed in memory only and saved under the new name: a copy could not be saved without a graphics
    # card, because its landscape bakes material offsets into the collision.
    unreal.EditorLoadingAndSavingUtils.load_map(TEMPLATE)
    for actor in actors().get_all_level_actors():
        if actor.get_class().get_name() not in KEEP:
            actors().destroy_actor(actor)
    landscape = make_landscape(info)
    fit_actors(info, landscape)
    place_show_tanks()
    unreal.SystemLibrary.execute_console_command(world(), "RebuildNavigation")
    say("nav busy", unreal.NavigationSystemV1.get_navigation_system(world()).is_navigation_being_built(world()))
    say("bakes offsets", landscape.get_editor_property("bake_material_position_offset_into_collision"))
    say("saved", unreal.EditorLoadingAndSavingUtils.save_map(world(), MAP), world().get_path_name())
    for actor in actors().get_all_level_actors():
        if actor.get_class().get_name() == "RecastNavMesh":
            origin, extent = actor.get_actor_bounds(False)
            say(actor.get_actor_label(), origin, extent)
    say("done")


main()
