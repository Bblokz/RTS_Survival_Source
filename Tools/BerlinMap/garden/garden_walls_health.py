"""Garden walls: per-piece health (2026-12-08). Run in a commandlet with no map loaded:
    UnrealEditor-Cmd.exe RTS_Survival.uproject -run=pythonscript -script="import sys; sys.path.insert(0,
        'D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/garden'); import garden_walls_health"

The PostApo fence graph the garden Blueprints were copied from sets Health on BeginPlay from
DT_RTS_DestructableEnvActorData with a literal row (Dest_Crate03 = 150), so the class-default Health is overwritten
and every garden piece had 150 in play. This makes the walls' own table DT_BerlinGardenWalls (one row per
piece, Dest_BerlinGarden_*) and points each Blueprint's GetDataTableRow DataTable and RowName pins at it (RTS.Blueprint.SetPinDefaults, which Python cannot do itself).
The graph and node names are not known up front, so every candidate goes in as its own entry: only the one that
matches applies and saves (an entry whose pin is missing is not saved).
"""
import json

import unreal
import garden_walls_build as G

SHARED_DT = '/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/DestructableData/DT_RTS_DestructableEnvActorData'
# Own table (same row struct FRTS_DestData) next to the walls: the shared table stays untouched (an open editor holds it).
DT_PATH = G.HOME + '/DT_BerlinGardenWalls'
EDITS = 'D:/UE5Projects/RTS_Survival/Saved/Berlin/garden_walls/health_pin_edits.json'
GRAPHS = ('EventGraph', 'UserConstructionScript')
NODES = ['K2Node_GetDataTableRow_%d' % i for i in range(6)]


def log(message):
    unreal.log_warning('GARDEN_HEALTH ' + message)


def row_name(blueprint):
    return 'Dest_' + blueprint[3:]          # BP_BerlinGarden_Low_A -> Dest_BerlinGarden_Low_A


def add_rows():
    EAL = unreal.EditorAssetLibrary
    table = unreal.load_asset(DT_PATH) if EAL.does_asset_exist(DT_PATH) else EAL.duplicate_asset(SHARED_DT, DT_PATH)
    wanted = {row_name(bp): health for bp, (_, health) in G.PIECES.items()}
    rows = [{'Name': name, 'Health': health} for name, health in wanted.items()]
    if not unreal.DataTableFunctionLibrary.fill_data_table_from_json_string(table, json.dumps(rows)):
        raise RuntimeError('could not fill ' + DT_PATH)
    after = {row['Name']: row['Health'] for row in json.loads(table.export_to_json_string())}
    if after != wanted:
        raise RuntimeError('table holds %s, wanted %s' % (after, wanted))
    if not EAL.save_loaded_asset(table, False):
        raise RuntimeError('could not save ' + DT_PATH)
    log('own table %s rows %s' % (DT_PATH, after))


def point_blueprints():
    entries = []
    for blueprint in G.PIECES:
        for graph in GRAPHS:
            for node in NODES:
                entries.append({'blueprint': G.HOME + '/' + blueprint,
                                'edits': [{'graph': graph, 'node': node, 'pin': 'DataTable',
                                           'value': DT_PATH + '.' + DT_PATH.split('/')[-1]},
                                          {'graph': graph, 'node': node, 'pin': 'RowName',
                                           'value': row_name(blueprint)}]})
    json.dump(entries, open(EDITS, 'w'), indent=1)
    unreal.SystemLibrary.execute_console_command(None, 'RTS.Blueprint.SetPinDefaults ' + EDITS)


add_rows()
point_blueprints()
