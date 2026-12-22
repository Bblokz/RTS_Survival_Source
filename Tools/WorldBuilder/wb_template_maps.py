"""Builds the world builder's template maps: one flat, fully paintable landscape per landscape shader.

Runs inside the throwaway editor of wb_editor.sh (-nullrhi is enough):

    python wb_cmd.py -c "import sys, importlib; sys.path.insert(0, 'D:/UE5Projects/RTS_WorldBuilder/Source/Tools/WorldBuilder'); import wb_template_maps as T; importlib.reload(T); T.build('Desert')"

A template is a copy of RTS_ToCopyMap (light, fog of war, mission manager, start, boundaries) with
- one landscape of 16 x 16 components of 63 quads at 1 m; every component holds every layer, because a packaged game
  can change paint weights but cannot add a layer to a component;
- navmeshes that rebuild from geometry at runtime (RuntimeGeneration Dynamic), the project default only takes modifiers.
Building again replaces the map. Units are cm, the map centre is the origin.
"""
import array
import os

import unreal

TEMPLATE_MAP = "/Game/RTS_Survival/Maps/ToCopy/RTS_ToCopyMap"
MAP_ROOT = "/Game/RTS_Survival/WorldBuilder/Maps/"
LS = "/Game/RTS_Survival/Materials/ground/Landscape/"
T35 = "/Game/RTS_Survival/Maps/GerMissions/Ger_DestroyT35_sharedassets/"
RVT_ROOT = "/Game/RTS_Survival/Meshes/RVTs/"
WORK = "D:/UE5Projects/RTS_WorldBuilder/Saved/WorldBuilder/templates/"

COMPONENTS, QUADS, QUAD_CM = 16, 63, 100.0
HALF = COMPONENTS * QUADS * QUAD_CM / 2.0
# The heights that the builder allows are -30 m to +60 m (FWorldBuilderTerrainData); volumes reach a little further.
Z_LOW, Z_HIGH = -3500.0, 6500.0
BOUNDARY_HALF_THICKNESS = 600.0
SKY_CUBEMAP = "/Engine/MapTemplates/Sky/DaylightAmbientCubemap"


def _infos(root, names):
    return [root + "%s_LayerInfo" % name for name in names]


# The first layer covers the whole map at the start. Light values come from the shipped map with the same ground.
THEMES = {
    "Desert": {
        "material": LS + "DesertPaintable/MI_RTS_Landscape_DesertPaintable",
        "layers": _infos(LS + "DesertPaintable/", ("Sand", "DesertGravel", "DesertRockDark", "ScorchSandyStone", "Weedy",
                                                   "ScorchConcrete")),
        "sun": (4.2, (1.0, 0.93, 0.82), (0.0, -48.0, -140.0)), "sky": (1.0, (1.0, 0.96, 0.90)),
        "fog": (0.005, 0.08, (0.62, 0.55, 0.44)), "saturation": 0.92, "white_temp": 6500.0},
    "Highlands": {
        "material": LS + "CastleGrassDesertDry/MI_RTS_Landscape_DryCastle_OreMountains",
        "layers": _infos(LS + "CastleGrassDesertDry/DATA/", ("GrassCastle", "Desert", "RockDesert", "GraySand"))
        + [T35 + "RTSSand_LayerInfo", T35 + "MountainTop_LayerInfo",
           "/Game/MilitaryAirport/Landscape/LandscapeMaterial/Asphalt_LayerInfo"]
        + _infos(LS + "CastleGrassDesertDry/DATA/", ("DarkEarth", "IronOxide", "Ochre", "SlateScree")),
        "sun": (4.2, (1.0, 0.95, 0.86), (0.0, -46.0, -152.0)), "sky": (1.0, (1.0, 0.97, 0.92)),
        "fog": (0.006, 0.08, (0.62, 0.56, 0.46)), "saturation": 0.90, "white_temp": 6500.0},
    "RuinedCity": {
        "material": LS + "Berlin/MI_RTS_Landscape_Berlin",
        "layers": _infos(LS + "Berlin/DATA/", ("BerlinRubble", "BerlinAsh", "BerlinCobble", "BerlinGlass", "BerlinScrub",
                                               "BerlinMud")),
        "sun": (3.4, (0.97, 0.976, 1.0), (0.0, -48.0, -120.0)), "sky": (1.15, (0.88, 0.92, 1.0)),
        "fog": None, "saturation": 0.86, "white_temp": 6900.0},
    "Winter": {
        "material": LS + "FrozenLake/MI_RTS_Landscape_FrozenLake",
        "layers": _infos(LS + "FrozenLake/DATA/", ("FLSnow", "FLFrost", "FLMoss", "FLLichen", "FLHeath", "FLPeat",
                                                   "FLGranite", "FLGravel", "FLBurnt")),
        "sun": (4.0, (0.96, 0.97, 1.0), (0.0, -40.0, 45.0)), "sky": (1.3, (0.90, 0.95, 1.0)),
        "fog": (0.008, 0.12, (0.62, 0.68, 0.76)), "saturation": 0.88, "white_temp": 6900.0},
    "Marshland": {
        "material": LS + "Pripyat/MI_RTS_Landscape_Pripyat",
        "layers": _infos(LS + "Pripyat/DATA/", ("PripGrass", "PripPeat", "PripMoss", "PripMud", "PripSand", "PripGravel",
                                                "PripEarth", "PripAsh", "PripAlgae")),
        "sun": (3.8, (0.93, 0.95, 1.0), (0.0, -42.0, -128.0)), "sky": (1.25, (0.92, 0.96, 1.0)),
        "fog": (0.010, 0.10, (0.50, 0.53, 0.52)), "saturation": 0.86, "white_temp": 6500.0},
}
KEEP = ("RTS_BP_EnemyController_C", "BP_FogOfWar_Manager_C", "RTS_PLayerStart_C", "PlayerStart", "NavMeshBoundsVolume",
        "RecastNavMesh", "BP_MissionManager_C", "WorldSettings", "BlockingVolume", "AbstractNavData", "WorldDataLayers",
        "DirectionalLight", "SkyLight", "ExponentialHeightFog", "PostProcessVolume", "SkyAtmosphere", "VolumetricCloud",
        "Landscape", "LandscapeGizmoActiveActor", "DefaultPhysicsVolume", "GameplayDebuggerPlayerManager", "Brush")


def log(text):
    unreal.log_warning("WB_TEMPLATE " + str(text))
    print(text)


def actors_sub():
    return unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()


def all_actors():
    return actors_sub().get_all_level_actors()


def load(path):
    asset = unreal.load_asset(path)
    if asset is None:
        raise RuntimeError("missing " + path)
    return asset


def map_path(theme):
    return MAP_ROOT + "WB_Template_" + theme


def no_baked_collision():
    """Baking material offsets into collision renders grass maps on save, which a -nullrhi editor cannot do."""
    for actor in all_actors():
        if isinstance(actor, unreal.LandscapeProxy):
            actor.set_editor_property("bake_material_position_offset_into_collision", False)


def step_new_map(theme):
    unreal.EditorLoadingAndSavingUtils.load_map(TEMPLATE_MAP)
    no_baked_collision()
    path = map_path(theme)
    unreal.EditorAssetLibrary.make_directory(MAP_ROOT.rstrip("/"))
    if not unreal.EditorLoadingAndSavingUtils.save_map(world(), path):
        raise RuntimeError("could not save " + path)
    unreal.EditorLoadingAndSavingUtils.load_map(path)
    if world().get_path_name().split(".")[0] != path:
        raise RuntimeError("open level is " + world().get_path_name())
    removed = 0
    for actor in all_actors():
        if actor.get_class().get_name() not in KEEP:
            actors_sub().destroy_actor(actor)
            removed += 1
    log("%s: removed %d template actors" % (theme, removed))


def _write_terrain_files(layer_count):
    os.makedirs(WORK, exist_ok=True)
    count = (COMPONENTS * QUADS + 1) ** 2
    height_file = WORK + "flat.r16"
    with open(height_file, "wb") as handle:
        (array.array("H", [32768]) * count).tofile(handle)
    weight_files = []
    for index in range(layer_count):
        weight = 255 - (layer_count - 1) if index == 0 else 1       # a weight of 0 would drop the layer
        weight_files.append(WORK + "weight_%d_%d.r8" % (layer_count, index))
        with open(weight_files[-1], "wb") as handle:
            handle.write(bytes([weight]) * count)
    return height_file, weight_files


def step_landscape(theme):
    spec = THEMES[theme]
    body_instance, phys_material = None, None
    for actor in all_actors():
        if isinstance(actor, unreal.Landscape):
            # Units only drive on ground that blocks the Landscape trace channel: keep the template's profile.
            body_instance = body_instance or actor.get_editor_property("body_instance")
            phys_material = phys_material or actor.get_editor_property("default_phys_material")
            actors_sub().destroy_actor(actor)
    infos = [load(path) for path in spec["layers"]]
    height_file, weight_files = _write_terrain_files(len(infos))
    landscape = unreal.RTSShortsLandscapeLibrary.create_painted_landscape(
        world(), unreal.Vector(-HALF, -HALF, 0.0), unreal.Vector(QUAD_CM, QUAD_CM, 100.0), COMPONENTS, COMPONENTS, QUADS,
        load(spec["material"]), height_file, infos, weight_files, "WB_Landscape")
    if landscape is None:
        raise RuntimeError("create_painted_landscape failed (see LogRTSShortsLandscape)")
    if body_instance is not None:
        landscape.set_editor_property("body_instance", body_instance)
    landscape.set_editor_property("default_phys_material",
                                  phys_material or load("/Game/RTS_Survival/PhysicalMaterials/PM_Sand"))
    landscape.set_editor_property("runtime_virtual_textures", [load(RVT_ROOT + "RVT_Environment"), load(RVT_ROOT + "RVT_Height")])
    landscape.set_editor_property("virtual_texture_render_pass_type", unreal.RuntimeVirtualTextureMainPassType.ALWAYS)
    # Nanite landscapes draw a mesh that is baked in the editor: runtime heights would never show.
    landscape.set_editor_property("enable_nanite", False)
    no_baked_collision()
    return landscape


def _set_box(actor, x, y, z, half_x, half_y, half_z):
    actor.set_actor_rotation(unreal.Rotator(0.0, 0.0, 0.0), False)
    _, extent = actor.get_actor_bounds(False)
    scale = actor.get_actor_scale3d()
    actor.set_actor_scale3d(unreal.Vector(scale.x * half_x / max(extent.x, 1.0), scale.y * half_y / max(extent.y, 1.0),
                                          scale.z * half_z / max(extent.z, 1.0)))
    actor.set_actor_location(unreal.Vector(x, y, z), False, False)


def step_level_actors(landscape):
    blockers = []
    for actor in all_actors():
        name = actor.get_class().get_name()
        if name == "BP_FogOfWar_Manager_C":
            actor.set_actor_location(unreal.Vector(0.0, 0.0, 100.0), False, False)
            actor.set_editor_property("map_extent", HALF)
        elif name == "NavMeshBoundsVolume":
            _set_box(actor, 0.0, 0.0, (Z_HIGH + Z_LOW) / 2.0, HALF, HALF, (Z_HIGH - Z_LOW) / 2.0)
        elif name == "RecastNavMesh":
            actor.set_editor_property("runtime_generation", unreal.RuntimeGenerationType.DYNAMIC)
        elif name == "BlockingVolume":
            blockers.append(actor)
        elif name in ("RTS_PLayerStart_C", "PlayerStart"):
            actor.set_actor_location(unreal.Vector(-HALF * 0.75, 0.0, 100.0), False, False)
            actor.set_actor_rotation(unreal.Rotator(0.0, 0.0, 0.0), False)
        elif name in ("RTS_BP_EnemyController_C", "BP_MissionManager_C"):
            actor.set_actor_location(unreal.Vector(0.0, 300.0 if name == "BP_MissionManager_C" else -300.0, 1500.0), False, False)
    reach = HALF + BOUNDARY_HALF_THICKNESS
    spots = [(reach, 0.0, BOUNDARY_HALF_THICKNESS, reach), (-reach, 0.0, BOUNDARY_HALF_THICKNESS, reach),
             (0.0, reach, reach, BOUNDARY_HALF_THICKNESS), (0.0, -reach, reach, BOUNDARY_HALF_THICKNESS)]
    for actor, (x, y, half_x, half_y) in zip(sorted(blockers, key=lambda a: a.get_actor_label()), spots):
        _set_box(actor, x, y, 4000.0, half_x, half_y, 9000.0)
    for texture in ("RVT_Environment", "RVT_Height"):
        volume = actors_sub().spawn_actor_from_class(unreal.RuntimeVirtualTextureVolume, unreal.Vector(-HALF, -HALF, Z_LOW))
        volume.set_actor_scale3d(unreal.Vector(2.0 * HALF, 2.0 * HALF, Z_HIGH - Z_LOW))
        volume.set_actor_label("WB_" + texture)
        component = volume.get_component_by_class(unreal.RuntimeVirtualTextureComponent)
        component.set_editor_property("virtual_texture", load(RVT_ROOT + texture))
        component.set_editor_property("bounds_align_actor", landscape)
    navmeshes = [a.get_name() for a in all_actors() if a.get_class().get_name() == "RecastNavMesh"]
    log("level actors fitted: %d boundaries, navmeshes %s" % (len(blockers), navmeshes))


def step_light(theme):
    spec = THEMES[theme]
    for actor in all_actors():
        name = actor.get_class().get_name()
        if name == "DirectionalLight":
            intensity, color, rotation = spec["sun"]
            actor.light_component.set_intensity(intensity)
            actor.light_component.set_light_color(unreal.LinearColor(*color, 1.0))
            actor.light_component.set_editor_property("atmosphere_sun_light", True)
            actor.set_actor_rotation(unreal.Rotator(*rotation), False)
        elif name == "SkyLight":
            intensity, color = spec["sky"]
            actor.light_component.set_editor_property("cubemap", load(SKY_CUBEMAP))
            actor.light_component.set_intensity(intensity)
            actor.light_component.set_light_color(unreal.LinearColor(*color, 1.0))
        elif name == "ExponentialHeightFog" and spec["fog"] is None:
            actors_sub().destroy_actor(actor)
        elif name == "ExponentialHeightFog":
            density, falloff, color = spec["fog"]
            actor.component.set_fog_density(density)
            actor.component.set_fog_height_falloff(falloff)
            actor.component.set_fog_inscattering_color(unreal.LinearColor(*color, 1.0))
            actor.component.set_fog_max_opacity(0.55)
            actor.component.set_start_distance(6000.0)
            actor.component.set_directional_inscattering_color(unreal.LinearColor(0.0, 0.0, 0.0, 1.0))
        elif name == "PostProcessVolume":
            settings = actor.settings
            saturation = spec["saturation"]
            settings.set_editor_property("override_color_saturation", True)
            settings.set_editor_property("color_saturation", unreal.Vector4(saturation, saturation, saturation, 1.0))
            settings.set_editor_property("override_white_temp", True)
            settings.set_editor_property("white_temp", spec["white_temp"])
            actor.set_editor_property("settings", settings)
            actor.set_editor_property("unbound", True)
    if spec["fog"] and not [a for a in all_actors() if a.get_class().get_name() == "SkyAtmosphere"]:
        actors_sub().spawn_actor_from_class(unreal.SkyAtmosphere, unreal.Vector(0.0, 0.0, 0.0))


def build(theme):
    step_new_map(theme)
    landscape = step_landscape(theme)
    step_level_actors(landscape)
    step_light(theme)
    saved = unreal.EditorLoadingAndSavingUtils.save_packages([world().get_outermost()], False)
    log("%s saved %s" % (map_path(theme), saved))
    return saved
