"""Builds DA_Berlin_ArrivalForce (UMissionArrivalForceData) and switches Ger_Berlin to it (owner request 2026-11-26):
not the profile's start units, but the HQ deploying during the opening and columns driving in from several directions.
Run in my own UECP editor with Ger_Berlin open: python ep.py <port> build_arrival_force.py
(the event-graph call is added by layout_eventgraphs.py arrival()). Re-runnable: it overwrites the asset's values.

Owner's units:
  Strike Division: 2 harvesters, 2 scavenger squads, 2 Pz III J, Pz III J Commander, 2 PaK 38 (50 mm),
                   3 Sd.Kfz. 251 mortars, 1 Wespe.
  Breakthrough and others: 2 harvesters, 2 scavenger squads, 2 Pz IV F1, Pz IV F1 Commander, 2 PaK 38,
                   2 Jagdpanzer IV/70 Siege.
"""
import unreal

DATA_DIR = '/Game/RTS_Survival/Maps/GerMissions/Berlin/DataAssets'
NAME = 'DA_Berlin_ArrivalForce'
SIEGE = ('/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/JagdPanzerIV70/'
         'Ger_Vehicle_JagdPanzerIV70_Siege.Ger_Vehicle_JagdPanzerIV70_Siege_C')

# The old RTS_PLayerStart spot and yaw (the profile HQ stood there).
HQ_LOCATION = (13542.0, 44444.0)
HQ_YAW = -90.0
# 0 north-east, 1 east, 2 south-east; all paths checked on the tank and infantry navmeshes (91-111 m to the HQ).
ENTRY_POINTS = [((24800.0, 45000.0), (19800.0, 42200.0), 1.0),
                ((13000.0, 49200.0), (13300.0, 47900.0), 3.0),
                ((7000.0, 49200.0), (8600.0, 44200.0), 2.0)]
NORTH_EAST, EAST, SOUTH_EAST = 0, 1, 2

STRIKE = [('veh', 'Tank_PzIII_J', 2, NORTH_EAST), ('veh', 'Tank_PzIII_J_Commander', 1, NORTH_EAST),
          ('veh', 'Tank_Wespe', 1, NORTH_EAST),
          ('veh', 'Tank_PzI_Harvester', 2, EAST), ('squad', 'Squad_Ger_Scavengers', 2, EAST),
          ('squad', 'Squad_Ger_PaK38', 2, SOUTH_EAST), ('veh', 'Tank_Sdkfz251_Mortar', 3, SOUTH_EAST)]
OTHER = [('veh', 'Tank_PzIV_F1', 2, NORTH_EAST), ('veh', 'Tank_PzIV_F1_Commander', 1, NORTH_EAST),
         ('veh', 'Tank_PzI_Harvester', 2, EAST), ('squad', 'Squad_Ger_Scavengers', 2, EAST),
         ('squad', 'Squad_Ger_PaK38', 2, SOUTH_EAST), ('siege', 'Tank_PzIV_70', 2, SOUTH_EAST)]


def log(text):
    print('ARRIVAL_BUILD ' + text)


def enum_value(enum_cls, cpp_name):
    """The Python member of a C++ enum value (Tank_PzIII_J -> TANK_PZ_III_J etc.), matched on the C++ name."""
    want = cpp_name.replace('_', '').lower()
    for member in dir(enum_cls):
        if member.startswith('_'):
            continue
        if member.replace('_', '').lower() == want:
            return getattr(enum_cls, member)
    raise RuntimeError(f'{enum_cls.__name__} has no {cpp_name}')


def make_unit(kind, subtype, count, entry):
    pick = unreal.EnemyPlacementUnit()
    if kind == 'squad':
        pick.set_editor_property('kind', unreal.EnemyPlacementUnitKind.SQUAD)
        pick.set_editor_property('squad_subtype', enum_value(unreal.SquadSubtype, subtype))
    else:
        pick.set_editor_property('kind', unreal.EnemyPlacementUnitKind.VEHICLE)
        pick.set_editor_property('vehicle_subtype', enum_value(unreal.TankSubtype, subtype))
    unit = unreal.MissionArrivalUnit()
    unit.set_editor_property('unit', pick)
    unit.set_editor_property('count', count)
    unit.set_editor_property('entry_point_index', entry)
    if kind == 'siege':
        siege = unreal.load_class(None, SIEGE)
        if siege is None:
            raise RuntimeError('missing ' + SIEGE)
        unit.set_editor_property('exact_class', siege)
    return unit


def main():
    path = f'{DATA_DIR}/{NAME}'
    data = unreal.load_asset(path)
    if data is None:
        data = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            NAME, DATA_DIR, unreal.MissionArrivalForceData, unreal.DataAssetFactory())
    data.set_editor_property('b_spawn_hq' if hasattr(data, 'b_spawn_hq') else 'spawn_hq', True)
    data.set_editor_property('hq_location', unreal.Vector(HQ_LOCATION[0], HQ_LOCATION[1], 0.0))
    data.set_editor_property('hq_yaw', HQ_YAW)
    data.set_editor_property('deploy_hq_at_once', True)
    entries = []
    for (sx, sy), (gx, gy), delay in ENTRY_POINTS:
        entry = unreal.MissionArrivalEntryPoint()
        entry.set_editor_property('spawn_location', unreal.Vector(sx, sy, 0.0))
        entry.set_editor_property('gather_location', unreal.Vector(gx, gy, 0.0))
        entry.set_editor_property('start_delay_seconds', delay)
        entries.append(entry)
    data.set_editor_property('entry_points', entries)
    data.set_editor_property('strike_division_units', [make_unit(*u) for u in STRIKE])
    data.set_editor_property('other_faction_units', [make_unit(*u) for u in OTHER])
    log(f'units strike {len(data.get_editor_property("strike_division_units"))} lines, '
        f'other {len(data.get_editor_property("other_faction_units"))} lines')
    log(f'saved asset {unreal.EditorAssetLibrary.save_loaded_asset(data, False)}')

    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    for actor in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor):
        if actor.get_class().get_name() == 'RTS_PLayerStart_C':
            actor.modify()
            actor.set_editor_property('DoNotLoadProfileUnits', True)
            log(f'{actor.get_actor_label()} DoNotLoadProfileUnits={actor.get_editor_property("DoNotLoadProfileUnits")}')

    arrival = unreal.load_asset('/Game/RTS_Survival/Blueprints/Missions/GerCampaign/Berlin/Mission_Berlin_Arrival')
    log(f'arrival {arrival is not None}')


main()
