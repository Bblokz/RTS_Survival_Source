"""Ore Mountains start force (owner, 2026-12-02): the faction's tanks drive out from beside the main adit to a line
1200 cm in front (north, +X) of the HQ drop spot. Uses UMissionArrivalForceData with bSpawnHQ off (the HQ truck still
comes by cargo plane in Mission_Ore_Opening) and bDeployHQAtOnce off (the player deploys it).

    Strike Division: 2 Marder, 2 Pz III J, 1 Pz III J command tank
    Breakthrough (and every other faction): 2 StuG III, 2 Pz 38(t), 1 Pz IV F1 command tank

Run inside our own editor (code sent over the direct UECP port, see ue.py):
    python -c "import ue; ue.py(open('place_arrival_force.py').read() + '\\nbuild()')"
"""
import unreal

ASSET_DIR = '/Game/RTS_Survival/Maps/GerMissions/Ger_2ndOreMountains'
ASSET_NAME = 'DA_Ore_ArrivalForce'
HQ_DROP = (-17085.0, 8040.0)
GATHER_FORWARD = 1200.0  # in front of the HQ drop spot, along +X (the HQ faces yaw 0)
# Beside the main adit mouth (ORE_Adit_DropOff is at (-21938, 8196), the tube mouth a little further west).
SPAWN_XY = (-21600.0, 8000.0)  # 6.6 m clear of the jib crane, 7.5 m of the crates

STRIKE = [('TANK_MARDER', 2), ('TANK_PZ_III_J', 2), ('TANK_PZ_III_J_COMMANDER', 1)]
OTHER = [('TANK_STUG', 2), ('TANK_PZ38T', 2), ('TANK_PZ_IV_F1_COMMANDER', 1)]  # python names of ETankSubtype


def _units(lines):
    out = []
    for subtype, count in lines:
        placement = unreal.EnemyPlacementUnit()
        placement.set_editor_property('kind', unreal.EnemyPlacementUnitKind.VEHICLE)
        placement.set_editor_property('vehicle_subtype', getattr(unreal.TankSubtype, subtype))
        unit = unreal.MissionArrivalUnit()
        unit.set_editor_property('unit', placement)
        unit.set_editor_property('count', count)
        unit.set_editor_property('entry_point_index', 0)
        out.append(unit)
    return out


def build():
    path = ASSET_DIR + '/' + ASSET_NAME
    asset = unreal.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else None
    if asset is None:
        tools = unreal.AssetToolsHelpers.get_asset_tools()
        factory = unreal.DataAssetFactory()
        factory.set_editor_property('data_asset_class', unreal.MissionArrivalForceData)
        asset = tools.create_asset(ASSET_NAME, ASSET_DIR, unreal.MissionArrivalForceData, factory)
    entry = unreal.MissionArrivalEntryPoint()
    entry.set_editor_property('spawn_location', unreal.Vector(SPAWN_XY[0], SPAWN_XY[1], 0.0))
    entry.set_editor_property('gather_location', unreal.Vector(HQ_DROP[0] + GATHER_FORWARD, HQ_DROP[1], 0.0))
    entry.set_editor_property('start_delay_seconds', 0.0)
    asset.set_editor_property('spawn_hq', False)
    asset.set_editor_property('deploy_hq_at_once', False)
    asset.set_editor_property('hq_location', unreal.Vector(HQ_DROP[0], HQ_DROP[1], 0.0))
    asset.set_editor_property('entry_points', [entry])
    asset.set_editor_property('spawn_interval_seconds', 2.5)
    asset.set_editor_property('spawn_side_offset', 350.0)
    # One row of five, so nobody parks between the line and the HQ.
    asset.set_editor_property('slot_spacing', 900.0)
    asset.set_editor_property('slots_per_row', 5)
    asset.set_editor_property('strike_division_units', _units(STRIKE))
    asset.set_editor_property('other_faction_units', _units(OTHER))
    unreal.EditorAssetLibrary.save_loaded_asset(asset, False)
    print('saved', asset.get_path_name())
    for name in ('spawn_hq', 'deploy_hq_at_once', 'slots_per_row'):
        print(' ', name, asset.get_editor_property(name))
    for kind in ('strike_division_units', 'other_faction_units'):
        print(' ', kind, [(str(u.unit.vehicle_subtype), u.count) for u in asset.get_editor_property(kind)])
