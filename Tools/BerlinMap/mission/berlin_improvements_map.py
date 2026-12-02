"""Ger_Berlin map edits for the owner's 2026-12-02 Berlin improvements (run in the throwaway editor's command loop with
Ger_Berlin open: python ../berlin_cmd.py mission/berlin_improvements_map.py). Re-runnable; prints what it did. The map
is NOT saved here: the coordinator saves it after reading the output.

1. Scavenging (item 1): the decorative tank wrecks + the Alexanderplatz bus and the 40 old cover cars are swapped in
   place for Berlin-only scavengeable classes (ScavengeWrecks/, ScavengeCars/). Label, folder, transform and the
   cars' Paint/RandomPaint are kept; per-actor bounds before/after are printed.
2. Supply point (item 6): SupplyPoint_Crane gets bEnemyCanCapture, and an AEnemySupplyPointResponse (SPR_Crane) next
   to it sends the nearest Berlin patrol to retake and hold the point on the first player capture, with the Mosin
   line "150th Rifle Division, move in and check it out".
"""
import unreal

EAS = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
WORLD = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()

WRECKS = '/Game/RTS_Survival/Blueprints/Environment/Berlin/ScavengeWrecks/'
CARS = '/Game/RTS_Survival/Blueprints/Environment/Berlin/ScavengeCars/'
# Old generated class name -> new Blueprint asset path (filled from the scavenge agent's report).
SWAPS = {
    'BP_Env_DestroyedT34_C': WRECKS + 'ScavObj_Berlin_T34_Wreck',
    'BP_Env_DestroyedPzII_C': WRECKS + 'ScavObj_Berlin_PzII_Wreck',
    'BP_Env_DestroyedPzIII_C': WRECKS + 'ScavObj_Berlin_PzIII_Wreck',
    'BP_Env_DestroyedPz38T_C': WRECKS + 'ScavObj_Berlin_Pz38T_Wreck',
    'BP_Env_Destroyed_KV1E_C': WRECKS + 'ScavObj_Berlin_KV1E_Wreck',
    'BP_Env_Destroyed_IS_3_C': WRECKS + 'ScavObj_Berlin_IS3_Wreck',
    'BP_Civilian_Dest_Bus_C': WRECKS + 'ScavObj_Berlin_Bus_Wreck',
}
for car in ('Cabriolet', 'Compact', 'Coupe', 'Fastback', 'Limousine', 'PanelVan', 'Pickup', 'Sedan'):
    SWAPS['BP_Cover_OldCar_%s_C' % car] = CARS + 'BP_Berlin_ScavCar_' + car
CAR_PROPS = ('Paint', 'RandomPaint', 'Wear', 'Palette')

CRANE_LABEL = 'SupplyPoint_Crane'
RESPONSE_LABEL = 'SPR_Crane'
RESPONSE_OFFSET = unreal.Vector(0.0, -1800.0, 0.0)
PATROL_IDS = ['BerlinPatrol_South', 'BerlinPatrol_Central', 'BerlinPatrol_North']
CHECK_OUT_LINE = ('/Game/RTS_Survival/Sounds/VoiceLines/GerFaction/Anouncer/AAAGerMissions/Berlin/'
                  'Berlin_SupplyPoint_CheckOut.Berlin_SupplyPoint_CheckOut')


def spawn(actor_class, location, rotation):
    """EditorActorSubsystem spawns crash a -nullrhi editor (viewport placement divides by zero)."""
    return unreal.MissionMapTestLibrary.map_test_spawn_actor(WORLD, actor_class, location, rotation)


def extent_of(actor):
    """Union of the static mesh components' bounds (actor bounds of the new wrecks are inflated by an inherited
    component, per the asset check)."""
    box = None
    for comp in actor.get_components_by_class(unreal.StaticMeshComponent):
        if comp.get_editor_property('static_mesh') is None:
            continue
        origin, extent, _radius = unreal.SystemLibrary.get_component_bounds(comp)
        low, high = origin - extent, origin + extent
        if box is None:
            box = [low, high]
        else:
            box = [unreal.Vector(min(box[0].x, low.x), min(box[0].y, low.y), min(box[0].z, low.z)),
                   unreal.Vector(max(box[1].x, high.x), max(box[1].y, high.y), max(box[1].z, high.z))]
    if box is None:
        return actor.get_actor_bounds(False)
    return (box[0] + box[1]) * 0.5, (box[1] - box[0]) * 0.5


def swap_actors():
    classes = {}
    for old_name, path in SWAPS.items():
        cls = unreal.EditorAssetLibrary.load_blueprint_class(path)
        if cls is None:
            print('MISSING class', path)
            continue
        classes[old_name] = cls
    swapped, worst = 0, 0.0
    for actor in list(EAS.get_all_level_actors()):
        old_name = actor.get_class().get_name()
        if old_name not in classes:
            continue
        label, folder = actor.get_actor_label(), actor.get_folder_path()
        transform = actor.get_actor_transform()
        old_origin, old_extent = extent_of(actor)
        props = {}
        for prop in CAR_PROPS if old_name.startswith('BP_Cover_OldCar') else ():
            props[prop] = actor.get_editor_property(prop)
        EAS.destroy_actor(actor)
        new = spawn(classes[old_name], transform.translation, transform.rotation.rotator())
        if new is None:
            print('SPAWN FAILED', label, 'at', transform.translation)
            continue
        new.set_actor_transform(transform, False, True)
        for prop, value in props.items():
            new.set_editor_property(prop, value)
        new.set_actor_label(label)
        new.set_folder_path(folder)
        new_origin, new_extent = extent_of(new)
        drift = (new_origin - old_origin).length()
        size = max(abs(new_extent.x - old_extent.x), abs(new_extent.y - old_extent.y), abs(new_extent.z - old_extent.z))
        worst = max(worst, drift, size)
        if drift > 30.0 or size > 30.0:
            print('BOUNDS %s %s: centre moved %.0f, extent change %.0f (old %s new %s)' % (
                label, old_name, drift, size, old_extent, new_extent))
        swapped += 1
    print('swapped %d actors, worst bounds change %.0f cm' % (swapped, worst))


def find_label(label):
    for actor in EAS.get_all_level_actors():
        if actor.get_actor_label() == label:
            return actor
    return None


def supply_point():
    crane = find_label(CRANE_LABEL)
    if crane is None:
        print('MISSING', CRANE_LABEL)
        return
    settings = crane.get_editor_property('supply_point_settings')
    settings.set_editor_property('enemy_can_capture', True)
    crane.modify()
    crane.set_editor_property('supply_point_settings', settings)
    print(CRANE_LABEL, 'bEnemyCanCapture', crane.get_editor_property('supply_point_settings').get_editor_property(
        'enemy_can_capture'))

    response = find_label(RESPONSE_LABEL)
    if response is None:
        response = spawn(unreal.EnemySupplyPointResponse, crane.get_actor_location() + RESPONSE_OFFSET,
                         unreal.Rotator(0, 0, 0))
        response.set_actor_label(RESPONSE_LABEL)
        response.set_folder_path('Berlin/Mission/SupplyPoint')
    response.set_editor_property('supply_point', crane)
    response.set_editor_property('patrol_spawner_ids', [unreal.Name(i) for i in PATROL_IDS])
    response.set_editor_property('check_out_line', unreal.load_asset(CHECK_OUT_LINE))
    response.set_editor_property('portrait', unreal.RTSPortraitTypes.SOVIET_MOSIN)
    response.set_editor_property('only_first_capture', True)
    response.set_editor_property('response_id', 'SupplyPointCrane')
    for prop in ('supply_point', 'patrol_spawner_ids', 'check_out_line', 'portrait', 'only_first_capture',
                 'line_delay_seconds', 'hold_radius_fraction', 'enemy_player'):
        try:
            print('  ', prop, response.get_editor_property(prop))
        except Exception as error:
            print('  ', prop, 'ERR', error)
    print('   configuration problem:', repr(response.get_configuration_problem())
          if hasattr(response, 'get_configuration_problem') else 'n/a')


swap_actors()
supply_point()
