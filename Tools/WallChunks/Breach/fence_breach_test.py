"""Throwaway-editor test of the fence breaches (never the shared editor or a mission map).
Launch: BREACH_SCRIPT=fence_breach_test.py sh run_breach_test.sh <run> [timeout_s]
FENCE_FROM_DISK=1 tests the Blueprints as saved; otherwise fence_breach_setup.configure_fence() runs first in this
editor (its saves may fail while another editor holds the files; the compiled classes in memory are what PIE uses).
Each lane is a row of chained copies of one fence (rotated so its wall line runs along world X at y ~ 0, at least
~10 m long); the vehicle starts 24 m in front (+Y) of the middle piece and is ordered 24 m behind (-Y).
  wire fences (any vehicle, any side): Luchs, enemy Pz IV -> breach, cross, fence damaged
  concrete fences (any side, medium/heavy): Pz IV / Tiger (one enemy-owned) -> breach; Luchs -> no breach, goes round
Paths before (per agent, own unit as querier) and after; shell test hits on a wire and a concrete fence.
Results: Saved/WallChunks/Breach/<run>/result.json + PNGs.
"""
import json
import math
import os
import unreal

RUN = os.environ.get('BREACH_RUN', 'fence')
ROOT = f'D:/UE5Projects/RTS_Survival/Saved/WallChunks/Breach/{RUN}/'
FROM_DISK = os.environ.get('FENCE_FROM_DISK') == '1'
ENV = '/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/'
CW = ENV + 'Military/ConcreteWall/'
V = '/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/'
VEHICLES = {
    'PzIV_G': V + 'Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_G.Ger_Vehicle_PanzerIV_G_C',
    'TigerH1': V + 'Ger_Heavy/Tiger/Ger_Vehicle_TigerH1.Ger_Vehicle_TigerH1_C',
    'Luchs': V + 'Ger_Light/PanzerII_Luchs/Ger_Vehicle_PanzerII_Luchs.Ger_Vehicle_PanzerII_Luchs_C',
}
# fence: (Blueprint path, line axis in actor space, line offset across it, span min, span max, kind)
FENCES = {
    'industrial': (ENV + 'Industrial/BP_Industrial_Dest_FenceWire', 'Y', -8.0, -174.6, 190.5, 'wire'),
    'airport': (ENV + 'Airport/BP_Airport_Dest_FenceWire', 'X', 0.0, -182.3, 193.7, 'wire'),
    'military1': (CW + 'BP_Dest_Military_ConcreteFence_1', 'X', -4.0, -326.0, 326.0, 'concrete'),
    'military2': (CW + 'BP_Dest_Military_ConcreteFence_2', 'X', -4.0, -978.0, 978.0, 'concrete'),
    'postapo': (CW + 'BP_Dest_PostApo_ConcreteFence', 'Y', 0.0, -170.0, 170.0, 'concrete'),
    'postapo_long': (CW + 'BP_Dest_PostApo_ConcreteFenceLong', 'Y', 0.0, -510.0, 510.0, 'concrete'),
    'gate': (CW + 'BP_Dest_PostApo_ConcreteFenceGate', 'Y', -5.0, -3.0, 338.0, 'concrete'),
    'corner': (CW + 'BP_Dest_PostApo_ConcreteFenceCorner', 'Y', 0.0, -170.0, 0.0, 'concrete'),
}
# key: (lane x, fence, vehicle, owner, expected). Enemy lanes far from the player lanes (they shoot each other).
LANES = {
    'industrial_luchs': (0, 'industrial', 'Luchs', 1, 'breach'),
    'airport_luchs': (2600, 'airport', 'Luchs', 1, 'breach'),
    'military1_pziv': (5200, 'military1', 'PzIV_G', 1, 'breach'),
    'military2_tiger': (7800, 'military2', 'TigerH1', 1, 'breach'),
    'military1_luchs': (10400, 'military1', 'Luchs', 1, 'blocked'),
    'postapo_pziv': (13000, 'postapo', 'PzIV_G', 1, 'breach'),
    'postapo_luchs': (15600, 'postapo', 'Luchs', 1, 'blocked'),
    'gate_pziv': (18200, 'gate', 'PzIV_G', 1, 'breach'),
    'corner_tiger': (20800, 'corner', 'TigerH1', 1, 'breach'),
    'airport_enemy_pziv': (-16000, 'airport', 'PzIV_G', 2, 'breach'),
    'postapo_long_enemy_tiger': (-19000, 'postapo_long', 'TigerH1', 2, 'breach'),
    # 2026-12-01: the Long panel is the baked 10.2 m mesh at scale 1; a Pz IV leaves a gap, the rest stands.
    'postapo_long_pziv': (23400, 'postapo_long', 'PzIV_G', 1, 'breach'),
}
# Killed by shells (no tank): the PostApo fences crumble in place (UWallTankBreachComponent bCrumbleInPlaceOnDeath).
KILLS = {'postapo_long': 26000, 'corner': 28600, 'military1': 31200, 'military2': 34800}
CRUMBLE_FENCES = ('postapo', 'postapo_long', 'corner', 'gate', 'military1', 'military2')
SHOTS = {'industrial': -8000, 'postapo': -10600}
MIN_ROW = 1000.0
# 2026-12-08: GARDEN_WALLS=1 tests the Berlin garden walls (Tools/BerlinMap/garden/garden_walls_build.py, saved
# Blueprints, so FENCE_FROM_DISK is implied): AnySide medium + heavy break them, a Luchs goes round, shells kill them
# into a crumble. Rows 20 m (a 12 m row is rightly driven round: entering cost 300).
if os.environ.get('GARDEN_WALLS') == '1':
    GW = '/Game/RTS_Survival/Blueprints/Environment/Berlin/GardenWalls/BP_BerlinGarden_'
    FROM_DISK = True
    FENCES = {
        'garden_low': (GW + 'Low_A', 'X', 0.0, -200.0, 200.0, 'concrete'),
        'garden_med': (GW + 'Med_A', 'X', 0.0, -200.0, 200.0, 'concrete'),
        'garden_low_long': (GW + 'LowLong_A', 'X', 0.0, -400.0, 400.0, 'concrete'),
        'garden_med_long': (GW + 'MedLong_A', 'X', 0.0, -400.0, 400.0, 'concrete'),
        'garden_med_b': (GW + 'Med_B', 'X', 0.0, -200.0, 200.0, 'concrete'),
        'garden_low_b': (GW + 'Low_B', 'X', 0.0, -200.0, 200.0, 'concrete'),
        'garden_pier_med': (GW + 'Pier_Med', 'X', 0.0, -36.0, 36.0, 'concrete'),
    }
    LANES = {
        'garden_low_pziv': (0, 'garden_low', 'PzIV_G', 1, 'breach'),
        'garden_med_long_pziv': (2800, 'garden_med_long', 'PzIV_G', 1, 'breach'),
        'garden_med_tiger': (5600, 'garden_med', 'TigerH1', 1, 'breach'),
        'garden_low_long_luchs': (8400, 'garden_low_long', 'Luchs', 1, 'blocked'),
        'garden_med_luchs': (11200, 'garden_med', 'Luchs', 1, 'blocked'),
        'garden_med_b_pziv': (14000, 'garden_med_b', 'PzIV_G', 1, 'breach'),
        'garden_low_enemy_pziv': (-16000, 'garden_low', 'PzIV_G', 2, 'breach'),
        # Far from the enemy lane at -16000 (a player tank 27 m away drew it into a gunfight; garden4) and on the
        # test map's navmesh (none at x 27200; garden5).
        'garden_low_b_pziv': (17200, 'garden_low_b', 'PzIV_G', 1, 'breach'),
    }
    KILLS = {'garden_low_long': 20400, 'garden_med': 22800, 'garden_pier_med': 25200}
    # Cover scan on the walls no tank breaks (the Luchs lanes): Low = crouch points, Med = points on both faces.
    COVER_LANES = {'garden_low_long_luchs': 'low', 'garden_med_luchs': 'med'}
    CRUMBLE_FENCES = tuple(FENCES)
    SHOTS = {'garden_med_long': -8000, 'garden_low': -10600}
    FLANKS = {}
    MIN_ROW = 2000.0
# 2026-12-09: DOM_STATUES=1 tests the cathedral statues (Tools/SkirmishMaps/dom_r5_build.py, saved Blueprints):
# AnyVehicle, so a Luchs breaks them too; shells kill them into a crumble. A statue is a 1.2 to 1.4 m block, so the
# shell test hits its front face (y = half the plinth), not the fence line; the 20 mm hit goes into the plinth,
# because at mid height the figure is 35 cm thin and a 17 cm hole in front of it touches only air.
SHOT_POINTS = ((-90.0, 5.0), (70.0, 40.0))
SHOT_Z_20 = None            # height of the 20 mm hit over the actor's origin; None = mid height
if os.environ.get('DOM_STATUES') == '1':
    DS = '/Game/RTS_Survival/Blueprints/Environment/Berlin/Dom/R5/BP_DomStatue_'
    FROM_DISK = True
    FENCES = {'statue_' + letter.lower(): (DS + letter, 'Y', 0.0, -side / 2.0, side / 2.0, 'wire')
              for letter, side in (('A', 130.0), ('B', 130.0), ('C', 140.0), ('D', 130.0), ('E', 120.0), ('F', 120.0))}
    LANES = {
        'statue_a_luchs': (0, 'statue_a', 'Luchs', 1, 'breach'),
        'statue_c_pziv': (2800, 'statue_c', 'PzIV_G', 1, 'breach'),
        'statue_b_tiger': (5600, 'statue_b', 'TigerH1', 1, 'breach'),
        'statue_f_luchs': (8400, 'statue_f', 'Luchs', 1, 'breach'),
        'statue_e_pziv': (11200, 'statue_e', 'PzIV_G', 1, 'breach'),
        'statue_d_enemy_pziv': (-16000, 'statue_d', 'PzIV_G', 2, 'breach'),
    }
    KILLS = {'statue_a': 20400, 'statue_c': 22800, 'statue_f': 25200}
    CRUMBLE_FENCES = tuple(FENCES)
    SHOTS = {'statue_b': -8000, 'statue_e': -10600}
    SHOT_POINTS = ((-25.0, 62.0), (25.0, 70.0))
    SHOT_Z_20 = 50.0
    MIN_ROW = 2000.0
# 2026-12-09: DOM_COVER=M / H tests the cathedral cover pieces (Tools/SkirmishMaps/dom_r6_build.py, saved Blueprints).
#   M: BP_DomCover_* (AnySide): medium and heavy break them, a Luchs goes round, cover on both faces.
#   H: BP_DomBlock_* (AnySideHeavy, kind 'heavy'): heavy tanks of both sides break them, a Pz IV and a Luchs go round,
#      planners treat them as closed.
if os.environ.get('DOM_COVER') in ('M', 'H'):
    DC = '/Game/RTS_Survival/Blueprints/Environment/Berlin/Dom/R6/BP_Dom'
    KIT6 = json.load(open('D:/UE5Projects/RTS_Survival/Source/Tools/SkirmishMaps/dom_r6_kit.json'))['meshes']
    FROM_DISK = True
    FLANKS = {}
    MIN_ROW = 2000.0

    def _dom_piece(name, kind):
        # The wall line runs along the piece's Y at x of its first point (L pieces: only their first leg; kills only).
        spec = KIT6['SM_Dom' + name]
        (x0, y0), (_, y1) = spec['path_cm'][0], spec['path_cm'][1]
        return (DC + name, 'Y', float(x0), float(y0), float(y1), kind)

    if os.environ.get('DOM_COVER') == 'M':
        FENCES = {key: _dom_piece('Cover_' + name, 'concrete') for key, name in (
            ('stub_a', 'Stub_A'), ('stub_b', 'Stub_B'), ('stub_c', 'Stub_C'), ('window_a', 'Window_A'),
            ('tracery_a', 'Tracery_A'), ('drums_a', 'Drums_A'), ('blocks_a', 'Blocks_A'), ('bank_a', 'Bank_A'),
            ('pinnacle_a', 'Pinnacle_A'), ('arch_a', 'Arch_A'), ('slab_a', 'Slab_A'), ('drums_b', 'Drums_B'),
            ('corner_a', 'Corner_A'), ('corner_b', 'Corner_B'), ('blocks_b', 'Blocks_B'), ('pier_a', 'Pier_A'))}
        LANES = {
            'stub_a_pziv': (0, 'stub_a', 'PzIV_G', 1, 'breach'),
            'window_a_tiger': (2800, 'window_a', 'TigerH1', 1, 'breach'),
            'stub_c_luchs': (5600, 'stub_c', 'Luchs', 1, 'blocked'),
            'tracery_a_luchs': (8400, 'tracery_a', 'Luchs', 1, 'blocked'),
            'drums_a_pziv': (11200, 'drums_a', 'PzIV_G', 1, 'breach'),
            'blocks_a_pziv': (14000, 'blocks_a', 'PzIV_G', 1, 'breach'),
            'bank_a_pziv': (17200, 'bank_a', 'PzIV_G', 1, 'breach'),
            'pinnacle_a_enemy_pziv': (-16000, 'pinnacle_a', 'PzIV_G', 2, 'breach'),
        }
        KILLS = {'arch_a': 20200, 'slab_a': 21200, 'drums_b': 22200, 'corner_a': 23200, 'corner_b': 24200,
                 'blocks_b': 25200, 'pier_a': 19200}
        COVER_LANES = {'stub_c_luchs': 'low', 'tracery_a_luchs': 'med'}
        SHOTS = {'stub_b': -8000, 'window_a': -10600}
        SHOT_POINTS = ((-90.0, 33.0), (70.0, 45.0))
        DOM_QUERIERS = {'PlayerHeavy': 'window_a_tiger', 'PlayerMedium': 'stub_a_pziv', 'PlayerLight': 'stub_c_luchs',
                        'EnemyMedium': 'pinnacle_a_enemy_pziv'}
    else:
        FENCES = {key: _dom_piece('Block_' + name, 'heavy') for key, name in (
            ('gable', 'Gable_A'), ('pierfall', 'PierFall_A'), ('vault', 'Vault_A'), ('tower', 'Tower_A'))}
        LANES = {
            'gable_tiger': (0, 'gable', 'TigerH1', 1, 'breach'),
            'gable_pziv': (4000, 'gable', 'PzIV_G', 1, 'blocked'),
            'pierfall_luchs': (8000, 'pierfall', 'Luchs', 1, 'blocked'),
            'vault_tiger': (12000, 'vault', 'TigerH1', 1, 'breach'),
            'pierfall_enemy_tiger': (-16000, 'pierfall', 'TigerH1', 2, 'breach'),
            'vault_enemy_pziv': (-20000, 'vault', 'PzIV_G', 2, 'blocked'),
        }
        KILLS = {'tower': 20400, 'gable': 23000}
        COVER_LANES = {'pierfall_luchs': 'med'}
        SHOTS = {'gable': -8000}
        SHOT_POINTS = ((-90.0, 60.0), (70.0, 75.0))
        DOM_QUERIERS = {'PlayerHeavy': 'gable_tiger', 'PlayerMedium': 'gable_pziv', 'PlayerLight': 'pierfall_luchs',
                        'EnemyMedium': 'vault_enemy_pziv', 'EnemyHeavy': 'pierfall_enemy_tiger'}
    CRUMBLE_FENCES = tuple(FENCES)
# 2026-12-10: GH_COVER=W / G tests the SK_Greenhouse round 2 pieces (Tools/SkirmishMaps/gh_r2_build.py, saved Blueprints).
#   W: BP_GH_Cover_* (AnySide): medium and heavy break them, a Luchs goes round, low / medium cover.
#   G: BP_GH_RoofFall_* (AnyVehicle): fallen roof glazing, every vehicle crushes it.
# 2026-12-11: GH_COVER=H / T tests the round 2d pieces the same way.
#   H: BP_GH_Cover_Hex_* (a 4 m side of the hexagon wall plan) and BP_GH_Cover_HexCorner_* (two 2 m legs at 120
#      degrees). A corner stands with its first leg across the lane between two straight pieces; its second leg
#      runs off at 60 degrees behind the row.
#   T: BP_GH_RoofFall_Hex_* (whole cells of the honeycomb roof, AnyVehicle).
if os.environ.get('GH_COVER') in ('W', 'G', 'H', 'T'):
    GC = '/Game/RTS_Survival/Blueprints/Environment/Greenhouse/Cover/BP_GH_'
    KIT_GH = json.load(open('D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/Greenhouse/Model/gh_r2_kit.json'))['meshes']
    FROM_DISK = True
    FLANKS = {}
    MIN_ROW = 2000.0

    def _gh_piece(name, kind):
        spec = KIT_GH['SM_GH_' + name]
        (x0, y0), (_, y1) = spec['path_cm'][0], spec['path_cm'][1]
        return (GC + name, 'Y', float(x0), float(y0), float(y1), kind)

    if os.environ.get('GH_COVER') == 'H':
        FENCES = {key: _gh_piece('Cover_' + name, 'concrete') for key, name in (
            ('hex_a', 'Hex_A'), ('hex_b', 'Hex_B'), ('hexcorner_a', 'HexCorner_A'), ('hexcorner_b', 'HexCorner_B'),
            ('low_a', 'Low_A'))}
        FLANKS = {'hexcorner_a': 'hex_b', 'hexcorner_b': 'low_a'}
        FLANK_COUNT = 2
        LANES = {
            'hex_a_pziv': (0, 'hex_a', 'PzIV_G', 1, 'breach'),
            'hex_b_tiger': (2800, 'hex_b', 'TigerH1', 1, 'breach'),
            'hexcorner_a_pziv': (5600, 'hexcorner_a', 'PzIV_G', 1, 'breach'),
            'hexcorner_b_tiger': (8400, 'hexcorner_b', 'TigerH1', 1, 'breach'),
            'hex_a_luchs': (11200, 'hex_a', 'Luchs', 1, 'blocked'),
            'hexcorner_b_luchs': (14000, 'hexcorner_b', 'Luchs', 1, 'blocked'),
            'hexcorner_a_enemy_pziv': (-16000, 'hexcorner_a', 'PzIV_G', 2, 'breach'),
            'hexcorner_a_luchs': (16800, 'hexcorner_a', 'Luchs', 1, 'blocked'),
            'hex_b_luchs': (-2800, 'hex_b', 'Luchs', 1, 'blocked'),
        }
        KILLS = {'hexcorner_a': 20200, 'hexcorner_b': 21600, 'hex_a': 23000, 'hex_b': 24400}
        COVER_LANES = {'hex_a_luchs': 'med', 'hex_b_luchs': 'med', 'hexcorner_a_luchs': 'med', 'hexcorner_b_luchs': 'low'}
        SHOTS = {'hex_a': -8000, 'hexcorner_a': -10600}
        SHOT_POINTS = ((-90.0, 33.0), (70.0, 45.0))
        DOM_QUERIERS = {'PlayerHeavy': 'hex_b_tiger', 'PlayerMedium': 'hex_a_pziv', 'PlayerLight': 'hex_a_luchs',
                        'EnemyMedium': 'hexcorner_a_enemy_pziv'}
    elif os.environ.get('GH_COVER') == 'T':
        FENCES = {key: _gh_piece('RoofFall_' + name, 'wire') for key, name in (
            ('roofhex_a', 'Hex_A'), ('roofhex_b', 'Hex_B'), ('roofhex_c', 'Hex_C'))}
        LANES = {
            'roofhex_a_luchs': (0, 'roofhex_a', 'Luchs', 1, 'breach'),
            'roofhex_b_pziv': (2800, 'roofhex_b', 'PzIV_G', 1, 'breach'),
            'roofhex_c_tiger': (5600, 'roofhex_c', 'TigerH1', 1, 'breach'),
            'roofhex_c_luchs': (8400, 'roofhex_c', 'Luchs', 1, 'breach'),
            'roofhex_b_enemy_pziv': (-16000, 'roofhex_b', 'PzIV_G', 2, 'breach'),
        }
        KILLS = {'roofhex_a': 20400, 'roofhex_b': 22800, 'roofhex_c': 25200}
        SHOTS = {'roofhex_b': -8000, 'roofhex_c': -10600}
        SHOT_POINTS = ((-60.0, 25.0), (60.0, 30.0))
        SHOT_Z_20 = 25.0
        DOM_QUERIERS = {'PlayerHeavy': 'roofhex_c_tiger', 'PlayerMedium': 'roofhex_b_pziv', 'PlayerLight': 'roofhex_a_luchs',
                        'EnemyMedium': 'roofhex_b_enemy_pziv'}
    elif os.environ.get('GH_COVER') == 'W':
        FENCES = {key: _gh_piece('Cover_' + name, 'concrete') for key, name in (
            ('low_a', 'Low_A'), ('low_b', 'Low_B'), ('low_c', 'Low_C'), ('corner_a', 'Corner_A'),
            ('bench_a', 'Bench_A'), ('bench_b', 'Bench_B'), ('med_a', 'Med_A'), ('med_b', 'Med_B'))}
        LANES = {
            'low_a_pziv': (0, 'low_a', 'PzIV_G', 1, 'breach'),
            'med_a_tiger': (2800, 'med_a', 'TigerH1', 1, 'breach'),
            'low_c_luchs': (5600, 'low_c', 'Luchs', 1, 'blocked'),
            'med_b_luchs': (8400, 'med_b', 'Luchs', 1, 'blocked'),
            'bench_a_pziv': (11200, 'bench_a', 'PzIV_G', 1, 'breach'),
            'bench_b_pziv': (14000, 'bench_b', 'PzIV_G', 1, 'breach'),
            'low_b_enemy_pziv': (-16000, 'low_b', 'PzIV_G', 2, 'breach'),
            'bench_a_luchs': (16800, 'bench_a', 'Luchs', 1, 'blocked'),
            'med_a_luchs': (-2800, 'med_a', 'Luchs', 1, 'blocked'),
        }
        KILLS = {'corner_a': 20200, 'low_b': 21400, 'med_b': 22600, 'bench_a': 23800}
        # the cover finder traces the drawn mesh (not the hulls) at 30, 90 and 144 cm: benches and both glazed
        # walls are in, after the first models gave a soldier nothing to hide behind (2026-12-10)
        COVER_LANES = {'low_c_luchs': 'low', 'med_b_luchs': 'med', 'bench_a_luchs': 'low', 'med_a_luchs': 'med'}
        # both Med rows stand on the grid line y 0 again: the cover finder's far look along the grid axes finds them
        # there (2026-12-10). GH_ROW_SHIFT='8400:40,-2800:185' moves them to try other spots of the old blind band.
        ROW_SHIFT_Y = {8400: 0.0, -2800: 0.0}
        for _pair in filter(None, os.environ.get('GH_ROW_SHIFT', '').split(',')):
            ROW_SHIFT_Y[int(_pair.split(':')[0])] = float(_pair.split(':')[1])
        SHOTS = {'low_a': -8000, 'med_a': -10600}
        SHOT_POINTS = ((-90.0, 33.0), (70.0, 45.0))
        DOM_QUERIERS = {'PlayerHeavy': 'med_a_tiger', 'PlayerMedium': 'low_a_pziv', 'PlayerLight': 'low_c_luchs',
                        'EnemyMedium': 'low_b_enemy_pziv'}
    else:
        FENCES = {key: _gh_piece('RoofFall_' + name, 'wire') for key, name in (
            ('roof_a', 'A'), ('roof_b', 'B'), ('roof_c', 'C'), ('roof_d', 'D'), ('roof_e', 'E'))}
        LANES = {
            'roof_a_luchs': (0, 'roof_a', 'Luchs', 1, 'breach'),
            'roof_b_pziv': (2800, 'roof_b', 'PzIV_G', 1, 'breach'),
            'roof_c_tiger': (5600, 'roof_c', 'TigerH1', 1, 'breach'),
            'roof_e_luchs': (8400, 'roof_e', 'Luchs', 1, 'breach'),
            'roof_d_enemy_pziv': (-16000, 'roof_d', 'PzIV_G', 2, 'breach'),
        }
        KILLS = {'roof_a': 20400, 'roof_c': 22800, 'roof_e': 25200}
        SHOTS = {'roof_b': -8000, 'roof_d': -10600}
        SHOT_POINTS = ((-60.0, 25.0), (60.0, 30.0))
        SHOT_Z_20 = 25.0
        DOM_QUERIERS = {'PlayerHeavy': 'roof_c_tiger', 'PlayerMedium': 'roof_b_pziv', 'PlayerLight': 'roof_a_luchs',
                        'EnemyMedium': 'roof_d_enemy_pziv'}
    CRUMBLE_FENCES = tuple(FENCES)
# 2026-12-11: GH_COVER=P tests the SK_Greenhouse room props (Tools/SkirmishMaps/gh_props_build.py, saved Blueprints).
#   coverM props (BP_GHP_HeatingPipes / PalletRack / SaplingCrates / PotPallets, AnySide): medium + heavy break them,
#   a Luchs goes round, crouch cover. glass props (BP_GHP_Trolleys / WardianCases / GardenClutter, AnyVehicle): every
#   vehicle crushes them. Rows of chained copies along the long axis (props_ue.json path); lanes 32 m apart because
#   a row of the 8.8 m pipes is ~25 m long. The curved peat sack wall chains end to end (both ends at x ~ -60).
if os.environ.get('GH_COVER') == 'P':
    GPP = '/Game/RTS_Survival/Blueprints/Environment/Greenhouse/Props/BP_GHP_'
    KIT_P = json.load(open('D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/Greenhouse/Props/props_ue.json'))
    FROM_DISK = True
    FLANKS = {}
    MIN_ROW = 2000.0

    def _gh_prop(name, kind):
        ys = [p[1] for p in KIT_P['SM_GHP_' + name]['path_cm']]
        return (GPP + name, 'Y', float(KIT_P['SM_GHP_' + name]['path_cm'][0][0]), float(min(ys)), float(max(ys)), kind)

    FENCES = {'pipes': _gh_prop('HeatingPipes', 'concrete'), 'rack': _gh_prop('PalletRack', 'concrete'),
              'crates': _gh_prop('SaplingCrates', 'concrete'), 'pots': _gh_prop('PotPallets', 'concrete'),
              'trolleys': _gh_prop('Trolleys', 'wire'), 'cases': _gh_prop('WardianCases', 'wire'),
              'clutter': _gh_prop('GardenClutter', 'wire'), 'sacks': _gh_prop('PeatSacks', 'concrete')}
    LANES = {
        'pipes_pziv': (0, 'pipes', 'PzIV_G', 1, 'breach'),
        'rack_tiger': (3200, 'rack', 'TigerH1', 1, 'breach'),
        'crates_pziv': (6400, 'crates', 'PzIV_G', 1, 'breach'),
        'pots_luchs': (9600, 'pots', 'Luchs', 1, 'blocked'),
        'pipes_luchs': (12800, 'pipes', 'Luchs', 1, 'blocked'),
        'trolleys_luchs': (16000, 'trolleys', 'Luchs', 1, 'breach'),
        'cases_pziv': (19200, 'cases', 'PzIV_G', 1, 'breach'),
        'clutter_tiger': (22400, 'clutter', 'TigerH1', 1, 'breach'),
        'pots_enemy_pziv': (-16000, 'pots', 'PzIV_G', 2, 'breach'),
        'sacks_pziv': (-3400, 'sacks', 'PzIV_G', 1, 'breach'),
        'sacks_luchs': (-5900, 'sacks', 'Luchs', 1, 'blocked'),
        'crates_luchs': (35200, 'crates', 'Luchs', 1, 'blocked'),
    }
    KILLS = {'pipes': 26000, 'crates': 27400, 'cases': 28800, 'sacks': 30200}
    # crates_luchs is a drive lane only: single crates are 0.7 m, under the 90 cm crouch trace (run gh_props_p3 found
    # no cover points beside a row of them), so the crates are not counted as cover.
    COVER_LANES = {'pots_luchs': 'low', 'pipes_luchs': 'low', 'sacks_luchs': 'low'}
    SHOTS = {'pipes': -8000, 'trolleys': -10600}
    SHOT_POINTS = ((-60.0, 40.0), (60.0, 60.0))
    SHOT_Z_20 = 60.0
    DOM_QUERIERS = {'PlayerHeavy': 'rack_tiger', 'PlayerMedium': 'pipes_pziv', 'PlayerLight': 'pipes_luchs',
                    'EnemyMedium': 'pots_enemy_pziv'}
    CRUMBLE_FENCES = tuple(FENCES)
COVER_LANES = globals().get('COVER_LANES', {})
# lane x -> the row stands this far off y 0. The cover scan samples a world grid of 200 cm and probes 175 cm: a wall
# 45 cm thick exactly on the grid line y 0 has its faces 177.5 cm from the nearest samples and is never seen
# (2026-12-10, the greenhouse walls; their explain probes found standing cover, the scan published none).
# Fixed the same day in the cover finder (bM_LookFurtherAlongGridAxes); the shift stays as a way to test other offsets.
ROW_SHIFT_Y = globals().get('ROW_SHIFT_Y', {})
START_Y = 2400.0
MOVE_SECONDS = 80.0
FILTERS = {a: f'/Game/RTS_Survival/Blueprints/Nav/Filters/RTS_NavFilter_{n}.RTS_NavFilter_{n}_C'
           for a, n in (('Character', 'Characters'), ('LightTank', 'LightTanks'), ('MediumTank', 'MediumTanks'),
                        ('HeavyTank', 'HeavyTanks'))}
S = {'phase': 'wait_load', 't': 0.0, 'mark': 0.0, 'log': [], 'walls': {}, 'rows': {}, 'tanks': {}, 'result': {},
     'track': {}, 'pics': [], 'shot_fences': {}}


def log(message):
    S['log'].append(f'{S["t"]:.1f} {message}')
    unreal.log('BREACHTEST ' + message)


def finish():
    try:
        os.makedirs(ROOT, exist_ok=True)
        json.dump(dict(log=S['log'], result=S['result']), open(ROOT + 'result.json', 'w'), indent=1, default=str)
    finally:
        unreal.SystemLibrary.quit_editor()
        S['phase'] = 'done'


def game_world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()


def alive(actor):
    try:
        return actor is not None and unreal.SystemLibrary.is_valid(actor)
    except Exception:  # noqa: BLE001
        return False


def nav_building(world):
    fn = getattr(unreal.NavigationSystemV1, 'is_navigation_being_built', None)
    try:
        return bool(fn(world)) if fn else False
    except Exception:  # noqa: BLE001
        return False


def ground_z(world, x, y):
    hit = unreal.SystemLibrary.line_trace_single(world, unreal.Vector(x, y, 20000), unreal.Vector(x, y, -20000),
                                                 unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [],
                                                 unreal.DrawDebugTrace.NONE, True)
    return hit.to_tuple()[4].z if hit and hit.to_tuple()[0] else 0.0


def set_owner(actor, player):
    comp = actor.get_component_by_class(unreal.RTSComponent) if actor else None
    if comp is not None:
        comp.set_editor_property('owning_player', player)
    return comp is not None


def fence_class(fence):
    path = FENCES[fence][0]
    return unreal.load_class(None, f'{path}.{path.rsplit("/", 1)[1]}_C')


def placement(fence):
    """(yaw, world x of the span centre relative to the actor, world y of the line, span width)."""
    _, axis, offset, lo, hi, _ = FENCES[fence]
    if axis == 'Y':
        # Yaw 90: actor (x, y) -> world (-y, x).
        return 90.0, -(lo + hi) / 2.0, offset, hi - lo
    return 0.0, (lo + hi) / 2.0, offset, hi - lo


# A corner piece alone is a 1.7 m leg: tanks rightly drive round it. Flanked by straight fences it closes the row.
FLANK_COUNT = globals().get('FLANK_COUNT', 1)
FLANKS = globals().get('FLANKS') or ({'corner': 'postapo_long'} if 'corner' in FENCES else {})
QUERIERS = globals().get('DOM_QUERIERS') or ({'PlayerHeavy': 'garden_med_tiger', 'PlayerMedium': 'garden_low_pziv', 'PlayerLight': 'garden_med_luchs',
             'EnemyMedium': 'garden_low_enemy_pziv'} if os.environ.get('GARDEN_WALLS') == '1' else
            {'PlayerHeavy': 'statue_b_tiger', 'PlayerMedium': 'statue_c_pziv', 'PlayerLight': 'statue_a_luchs',
             'EnemyMedium': 'statue_d_enemy_pziv'} if os.environ.get('DOM_STATUES') == '1' else
            {'PlayerHeavy': 'military2_tiger', 'PlayerMedium': 'military1_pziv', 'PlayerLight': 'industrial_luchs',
             'EnemyMedium': 'airport_enemy_pziv'})


def row_count(fence):
    width = placement(fence)[3]
    count = max(1, math.ceil(MIN_ROW / width))
    return count if count % 2 == 1 else count + 1


def row_pieces(lane_x, fence):
    """[(fence, actor x, actor y, yaw)] with the middle piece's span centred on lane_x."""
    flank = FLANKS.get(fence)
    if flank:
        width = placement(fence)[3]
        flank_width = placement(flank)[3]
        # FLANK_COUNT flank pieces a side (2026-12-11: one 4 m flank beside a 2 m corner leg made a 10 m row, and
        # the tanks drove round its end instead of through it)
        offsets = [width / 2.0 + flank_width * (k + 0.5) for k in range(FLANK_COUNT)]
        centres = ([(flank, lane_x - o) for o in reversed(offsets)] + [(fence, lane_x)]
                   + [(flank, lane_x + o) for o in offsets])
    else:
        width = placement(fence)[3]
        count = row_count(fence)
        centres = [(fence, lane_x + (i - count // 2) * width) for i in range(count)]
    out = []
    shift = ROW_SHIFT_Y.get(lane_x, 0.0)
    for piece, centre in centres:
        yaw, centre_dx, line_y, _ = placement(piece)
        out.append((piece, centre - centre_dx, shift - line_y, yaw))
    return out


def row_positions(lane_x, fence):
    pieces = row_pieces(lane_x, fence)
    return [(px, py) for _, px, py, _ in pieces], pieces[0][3]


def configure():
    namespace = {'__name__': 'fence_breach_library'}
    exec(open('D:/UE5Projects/RTS_Survival/Source/Tools/WallChunks/Breach/fence_breach_setup.py').read(), namespace)
    namespace['configure_fence'](save=False)
    log('configured in memory')


def place_all():
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    log(f'editor map {world.get_path_name()}')
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    for key, (x, fence, vehicle, owner, _) in LANES.items():
        positions = row_pieces(x, fence)
        for piece, px, py, yaw in positions:
            actors.spawn_actor_from_class(fence_class(piece), unreal.Vector(px, py, ground_z(world, px, py)),
                                          unreal.Rotator(0, 0, yaw))
        tank = actors.spawn_actor_from_class(unreal.load_class(None, VEHICLES[vehicle]),
                                             unreal.Vector(x, START_Y, ground_z(world, x, START_Y) + 50),
                                             unreal.Rotator(0, 0, -90))
        log(f'{key}: placed {len(positions)} x {fence} and {vehicle} owner {owner} set {set_owner(tank, owner)}')
    for fence, x in list(SHOTS.items()) + list(KILLS.items()):
        pieces = row_pieces(x, fence)
        _, px, py, _ = pieces[len(pieces) // 2]
        actors.spawn_actor_from_class(fence_class(fence), unreal.Vector(px, py, ground_z(world, px, py)),
                                      unreal.Rotator(0, 0, placement(fence)[0]))
    actors.spawn_actor_from_class(unreal.CameraActor, unreal.Vector(0, 12000, 2000))
    actors.spawn_actor_from_class(unreal.SceneCapture2D, unreal.Vector(0, 12100, 2000))


def find_runtime(world):
    expected = {}
    for key, (x, fence, _, _, _) in LANES.items():
        positions, _ = row_positions(x, fence)
        for i, (px, py) in enumerate(positions):
            expected[(round(px), round(py))] = (key, i, len(positions))
    shot_at = {}
    for f, x in SHOTS.items():
        pieces = row_pieces(x, f)
        shot_at[(round(pieces[len(pieces) // 2][1]), round(pieces[len(pieces) // 2][2]))] = f
    kill_at = {}
    for f, x in KILLS.items():
        pieces = row_pieces(x, f)
        kill_at[(round(pieces[len(pieces) // 2][1]), round(pieces[len(pieces) // 2][2]))] = f
    for actor in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.DestructableEnvActor):
        loc = actor.get_actor_location()
        for (px, py), (key, i, count) in expected.items():
            if abs(loc.x - px) < 30 and abs(loc.y - py) < 30:
                S['rows'].setdefault(key, {})[i] = actor
                if i == count // 2:
                    S['walls'][key] = actor
        for (px, py), fence in shot_at.items():
            if abs(loc.x - px) < 30 and abs(loc.y - py) < 30:
                S['shot_fences'][fence] = actor
        for (px, py), fence in kill_at.items():
            if abs(loc.x - px) < 30 and abs(loc.y - py) < 30:
                S.setdefault('kill_fences', {})[fence] = actor
    for actor in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor):
        if actor.get_class().get_name().startswith('BP_FogOfWar_Manager'):
            for comp in actor.get_components_by_class(unreal.PostProcessComponent):
                comp.set_editor_property('enabled', False)
    for tank in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.TankMaster):
        loc = tank.get_actor_location()
        for key, (x, _, _, _, _) in LANES.items():
            if abs(loc.x - x) < 300 and abs(loc.y - START_Y) < 500:
                S['tanks'][key] = tank
    capture = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.SceneCapture2D)[0]
    comp = capture.capture_component2d
    S['rt'] = unreal.RenderingLibrary.create_render_target2d(world, 1600, 900,
                                                             unreal.TextureRenderTargetFormat.RTF_RGBA8_SRGB)
    comp.set_editor_property('texture_target', S['rt'])
    comp.set_editor_property('capture_source', unreal.SceneCaptureSource.SCS_FINAL_COLOR_LDR)
    comp.set_editor_property('capture_every_frame', False)
    comp.set_editor_property('capture_on_movement', False)
    comp.set_editor_property('fov_angle', 70.0)
    capture.root_component.set_mobility(unreal.ComponentMobility.MOVABLE)
    S['capture'] = capture
    log(f'runtime walls {len(S["walls"])}/{len(LANES)} tanks {len(S["tanks"])}/{len(LANES)} '
        f'shot fences {sorted(S["shot_fences"])}')


def wall_mesh(wall):
    return [c for c in wall.get_components_by_class(unreal.StaticMeshComponent) if c.get_name() == 'StaticMesh'][0]


def actor_state(wall):
    if not alive(wall):
        return dict(gone=True)
    holes = wall.get_component_by_class(unreal.WallHoleDamageComponent)
    mesh = wall_mesh(wall)
    health = wall.get_editor_property('health')
    breach = wall.get_component_by_class(unreal.WallTankBreachComponent)
    settings = breach.get_editor_property('settings') if breach else None
    return dict(holes=holes.get_hole_count() if holes else None, breaches=holes.get_breach_count() if holes else None,
                removed=round(holes.get_removed_face_share(), 3) if holes else None, health=round(health),
                alive=bool(health > 0.0), mesh=mesh.static_mesh.get_name() if mesh.static_mesh else None,
                material=mesh.get_material(0).get_name() if mesh.get_material(0) else None,
                breach_comp=breach is not None,
                any_vehicle=bool(settings.get_editor_property('any_vehicle_breaks')) if settings else None,
                any_side=bool(settings.get_editor_property('any_side_breaks')) if settings else None)


def crumble_state(actor, z0):
    """A dead PostApo fence must stay where it stood as a stub: no sink, no vanishing, nothing left to collide."""
    if not alive(actor):
        return dict(passed=False, gone=True)
    mesh = wall_mesh(actor)
    holes = actor.get_component_by_class(unreal.WallHoleDamageComponent)
    rubble = sum(c.get_instance_count() for c in actor.get_components_by_class(unreal.InstancedStaticMeshComponent))
    z = actor.get_actor_location().z
    mesh_z = mesh.get_world_location().z
    collision = str(mesh.get_collision_enabled())
    removed = holes.get_removed_face_share() if holes else 0.0
    debris = [m.get_name() for m in holes.get_editor_property('debris_meshes')] if holes else []
    ok = bool(abs(z - z0) < 1.0 and abs(mesh_z - z0) < 1.0 and mesh.is_visible() and 'NO_COLLISION' in collision
              and rubble > 0 and removed > 0.85)
    return dict(passed=ok, dz=round(z - z0, 2), mesh_dz=round(mesh_z - z0, 2), visible=bool(mesh.is_visible()),
                collision=collision, rubble=rubble, removed=round(removed, 3), debris=debris[:3])


def cover_probe():
    """Cover points the automatic scan found beside the intact walls of COVER_LANES, by face (y sign) and type."""
    out = {}
    world_path = game_world().get_path_name()
    finders = [f for f in unreal.ObjectIterator(unreal.RTSCoverFinderWorldSubsystem)
               if f.get_world() is not None and f.get_world().get_path_name() == world_path]
    if not finders:
        return {'error': 'no cover finder in the PIE world'}
    for key, kind in COVER_LANES.items():
        x = LANES[key][0]
        z = S['ground'][key]
        faces = {'front': {}, 'back': {}}
        # a solid row of standing-height pieces has its only cover points at the two row ends (2026-12-10: five
        # 4 m greenhouse walls end at +-1000, outside the old fixed 900)
        rows = [a.get_actor_location().x for a in S['rows'].get(key, {}).values() if a]
        reach = max(900.0, max((abs(v - x) for v in rows), default=0.0) + 450.0)
        line_y = ROW_SHIFT_Y.get(x, 0.0)
        for point in finders[0].find_cover_points_in_radius(unreal.Vector(x, line_y, z), reach + 100.0):
            loc = point.location
            if abs(loc.x - x) > reach or abs(loc.y - line_y) > 250:
                continue
            face = 'front' if loc.y > line_y else 'back'
            name = str(point.cover_type).split('.')[-1].split(':')[0]
            faces[face][name] = faces[face].get(name, 0) + 1
        both = all(faces[f] for f in faces)
        crouch = all(faces[f].get('CROUCH', 0) > 0 for f in faces)
        out[key] = dict(kind=kind, faces=faces, passed=bool(both and (crouch if kind == 'low' else True)))
        if not out[key]['passed']:
            # why: the finder's own account (RTS_COVER_EXPLAIN lines in the log) at the row's middle and ends
            for ex in sorted({x, min(rows, default=x) - 150.0, max(rows, default=x) + 150.0}):
                for ey in (line_y - 120.0, line_y + 120.0):
                    unreal.SystemLibrary.execute_console_command(
                        game_world(), f'RTS.CoverFinder.ExplainAtCursor {ex:.0f} {ey:.0f} {z:.0f}')
        log(f'cover {key} {json.dumps(out[key])}')
    if os.environ.get('GH_COVER_DUMP'):
        # every published point, to compare two runs point by point (cover finder settings on / off)
        points = [dict(x=round(p.location.x, 1), y=round(p.location.y, 1), z=round(p.location.z, 1),
                       nx=round(p.cover_normal.x, 2), ny=round(p.cover_normal.y, 2),
                       type=str(p.cover_type).split('.')[-1].split(':')[0])
                  for p in finders[0].find_cover_points_in_radius(unreal.Vector(0.0, 0.0, 0.0), 200000.0)]
        json.dump(points, open(ROOT + 'cover_points.json', 'w'))
        log(f'cover dump {len(points)} points')
    return out


def kill_test():
    out = {}
    for fence, actor in S.get('kill_fences', {}).items():
        holes = actor.get_component_by_class(unreal.WallHoleDamageComponent)
        origin, _ = actor.get_actor_bounds(True)
        S.setdefault('kill_z', {})[fence] = actor.get_actor_location().z
        x = KILLS[fence]
        holes.debug_fire_test_hit(unreal.Vector(x, 10, origin.z), unreal.Vector(0, -1, 0), 75)
        holes.debug_fire_test_hit(unreal.Vector(x + 200, 10, origin.z + 40), unreal.Vector(0, -1, 0), 75)
        unreal.GameplayStatics.apply_damage(actor, 5000.0, None, None, unreal.DamageType)
        out[fence] = dict(killed_at=round(S['t'], 1))
        eye, look = lane_view(x, ground_z(game_world(), x, 1500))
        queue_picture(f'kill_{fence}', S['t'] + 0.15, eye, look)
        queue_picture(f'kill_{fence}_after', S['t'] + 6.0, eye, look)
        log(f'kill test {fence} applied')
    S['result']['kills'] = out


def wall_state(key):
    return actor_state(S['walls'].get(key))


def neighbours_state(key):
    row = S['rows'].get(key, {})
    mid = len(row) // 2
    return {i: actor_state(a).get('breaches', 'gone') for i, a in sorted(row.items()) if i != mid}


def navmeshes(world):
    out = {}
    navs = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.RecastNavMesh)
    for nav in navs:
        for agent in ('LightTank', 'MediumTank', 'HeavyTank'):
            if agent in nav.get_name():
                out[agent] = nav
    rest = [n for n in navs if n not in out.values()]
    if rest:
        out['Character'] = rest[0]
    return out


def path(world, a, b, nav_data, filter_class):
    try:
        p = unreal.NavigationSystemV1.find_path_to_location_synchronously(world, a, b, nav_data, filter_class)
        pts = list(p.get_editor_property('path_points')) if p else []
    except Exception as error:  # noqa: BLE001
        return dict(error=repr(error)[:100])
    if not pts:
        return dict(length=None)
    side = max(abs(pt.x - a.x) for pt in pts)
    return dict(length=round(sum((pts[i + 1] - pts[i]).length() for i in range(len(pts) - 1))),
                partial=bool(p.is_partial()), side_cm=round(side), through=bool(side < 260 and not p.is_partial()))


def across_paths(world, key):
    x = LANES[key][0]
    z = S['ground'][key] + 20
    a, b = unreal.Vector(x, 900, z), unreal.Vector(x, -900, z)
    # The querier tanks give the filter its side and class (no querier = unknown side: every breachable wall shut).
    queriers = {'PlayerHeavy': ('HeavyTank', S['tanks'].get(QUERIERS['PlayerHeavy'])),
                'PlayerMedium': ('MediumTank', S['tanks'].get(QUERIERS['PlayerMedium'])),
                'PlayerLight': ('LightTank', S['tanks'].get(QUERIERS['PlayerLight'])),
                'EnemyMedium': ('MediumTank', S['tanks'].get(QUERIERS['EnemyMedium'])),
                'Character': ('Character', None)}
    if 'EnemyHeavy' in QUERIERS:
        queriers['EnemyHeavy'] = ('HeavyTank', S['tanks'].get(QUERIERS['EnemyHeavy']))
    out = {'Planner': path(world, a, b, S['nav']['LightTank'], unreal.RTSClosedBreachableWallsQueryFilter)}
    for label, (agent, unit) in queriers.items():
        context = unit.get_controller() if unit is not None and alive(unit) else None
        out[label] = path(world, a, b, context if context is not None else S['nav'][agent],
                          unreal.load_class(None, FILTERS[agent]))
    return out


def aim_and_shoot(name, eye, look):
    if os.environ.get('BREACH_NO_PICTURES') == '1':          # -nullrhi runs: nothing to capture
        return
    capture = S['capture']
    capture.set_actor_location(eye, False, True)
    capture.set_actor_rotation(unreal.MathLibrary.find_look_at_rotation(eye, look), True)
    capture.capture_component2d.capture_scene()
    unreal.RenderingLibrary.export_render_target(game_world(), S['rt'], ROOT.rstrip('/'), name + '.png')
    log(f'picture {name}')


def lane_view(x, z, side=1.0):
    return unreal.Vector(x + 1000, side * 1400, z + 750), unreal.Vector(x, 0, z + 200)


def queue_picture(name, at, eye, look):
    S['pics'].append((at, name, eye, look))
    S['pics'].sort(key=lambda row: row[0])


def take_due_pictures():
    while S['pics'] and S['t'] >= S['pics'][0][0]:
        _, name, eye, look = S['pics'].pop(0)
        aim_and_shoot(name, eye, look)


def sample():
    for key, tank in S['tanks'].items():
        x = LANES[key][0]
        track = S['track'].setdefault(key, dict(max_side_near=0.0, cross_side=None, last=None, breach_at=None,
                                                states=[], min_speed_near=None))
        if alive(tank):
            loc = tank.get_actor_location()
            track['last'] = (round(loc.x - x), round(loc.y))
            if abs(loc.y) < 500:
                track['max_side_near'] = max(track['max_side_near'], abs(loc.x - x))
                speed = tank.get_velocity().length()
                track['min_speed_near'] = round(speed if track['min_speed_near'] is None
                                                else min(track['min_speed_near'], speed))
            if track['cross_side'] is None and loc.y < -500:
                track['cross_side'] = round(loc.x - x)
                track['cross_time'] = round(S['t'] - S['order_time'], 1)
        state = wall_state(key)
        if (state.get('breaches') or 0) > 0 and track['breach_at'] is None:
            track['breach_at'] = round(S['t'] - S['order_time'], 2)
            log(f'{key}: first breach {json.dumps(state)} tank at {track["last"]}')
            eye, look = lane_view(LANES[key][0], S['ground'][key])
            queue_picture(f'{key}_push', S['t'] + 0.2, eye, look)
            queue_picture(f'{key}_after', S['t'] + 6.0, eye, look)
            queue_picture(f'{key}_after_back', S['t'] + 6.2, lane_view(LANES[key][0], S['ground'][key], -1.0)[0],
                          look)
        if len(track['states']) < 30 and S['t'] - track.get('sample_t', 0.0) >= 0.5:
            track['sample_t'] = S['t']
            track['states'].append((round(S['t'] - S['order_time'], 1), state.get('breaches'), state.get('removed'),
                                    state.get('health'), track['last']))


def shot_test():
    out = {}
    for fence, x in SHOTS.items():
        actor = S['shot_fences'].get(fence)
        if actor is None:
            out[fence] = dict(passed=False, error='missing')
            continue
        holes = actor.get_component_by_class(unreal.WallHoleDamageComponent)
        loc = actor.get_actor_location()
        z = ground_z(game_world(), x, 1500)
        origin, extent = actor.get_actor_bounds(True)
        mid_z = origin.z
        before = actor_state(actor)
        # Wall line on world y = 0, hits at mid height. A debug hit is a splash point: the 20 mm one (17 cm hole) must
        # sit on the face (5 cm), the 75 mm one reaches 40 cm.
        (dx_20, y_20), (dx_75, y_75) = SHOT_POINTS
        z_20 = mid_z if SHOT_Z_20 is None else loc.z + SHOT_Z_20
        removed_20 = holes.debug_fire_test_hit(unreal.Vector(x + dx_20, y_20, z_20), unreal.Vector(0, -1, 0), 20)
        removed = holes.debug_fire_test_hit(unreal.Vector(x + dx_75, y_75, mid_z), unreal.Vector(0, -1, 0), 75)
        unreal.GameplayStatics.apply_damage(actor, 60.0, None, None, unreal.DamageType)
        state = actor_state(actor)
        ok = bool(removed_20 > 0 and removed > 0 and state.get('holes', 0) >= 2 and state.get('alive')
                  and state.get('health') < before.get('health'))
        out[fence] = dict(removed_20=removed_20, removed_75=removed, before=before, state=state, passed=ok,
                          actor_z=round(loc.z), mid_z=round(mid_z), extent=str(extent))
        log(f'shot test {fence} {json.dumps(out[fence], default=str)}')
        eye, look = lane_view(x, z)
        queue_picture(f'shot_{fence}', S['t'] + 0.6, eye, look)
    S['result']['shots'] = out


def verdict(key, world):
    x, fence, vehicle, owner, expected = LANES[key]
    kind = FENCES[fence][5]
    track = S['track'].get(key, {})
    state = wall_state(key)
    crossed = track.get('cross_side') is not None
    before = S['result']['paths_before'][key]
    after = across_paths(world, key)
    S['result'].setdefault('paths_after', {})[key] = after
    health0 = S['result']['setup'][key].get('health') or 0
    breached = (state.get('breaches') or 0) > 0 or track.get('breach_at') is not None
    damaged = bool(state.get('gone') or not state.get('alive') or (state.get('health') or 0) < health0)
    if kind == 'wire':
        nav_ok = all(before[q].get('through') for q in ('PlayerHeavy', 'PlayerMedium', 'PlayerLight', 'EnemyMedium'))
    elif kind == 'heavy':
        # Heavy vehicles of both sides only; closed for planners, as a wall is.
        nav_ok = bool(before['PlayerHeavy'].get('through') and before.get('EnemyHeavy', {}).get('through')
                      and not before['PlayerMedium'].get('through') and not before['EnemyMedium'].get('through')
                      and not before['PlayerLight'].get('through'))
    else:
        nav_ok = bool(before['PlayerHeavy'].get('through') and before['PlayerMedium'].get('through')
                      and before['EnemyMedium'].get('through') and not before['PlayerLight'].get('through'))
    planner_through = bool(before['Planner'].get('through'))
    nav_ok = nav_ok and not before['Character'].get('through') and (planner_through != (kind == 'heavy'))
    # A dead fence that keeps its own death shows the intact material again; a PostApo fence that crumbles in place
    # keeps its broken field (the stub) on purpose.
    material_ok = (state.get('alive') or state.get('gone') or fence in CRUMBLE_FENCES
                   or not str(state.get('material')).startswith('MID_'))
    # PostApo fences that died crumble in place (no sink); the Long panel survives a Pz IV with a partial gap.
    crumble = None
    if fence in CRUMBLE_FENCES and alive(S['walls'].get(key)) and not state.get('alive'):
        crumble = crumble_state(S['walls'][key], S['setup_z'].get(key, 0.0))
    crumble_ok = crumble is None or crumble['passed']
    if fence in CRUMBLE_FENCES and state.get('gone'):
        crumble_ok = False
    if key == 'postapo_long_pziv':
        crumble_ok = crumble_ok and bool(state.get('alive')) and 0.15 < (state.get('removed') or 0) < 0.8
    if expected == 'breach':
        ok = bool(breached and damaged and crossed and abs(track['cross_side']) < 300 and nav_ok
                  and after['Character'].get('through') and material_ok and crumble_ok)
    elif expected == 'breach_only':
        ok = bool(breached and damaged and material_ok)
    else:
        ok = bool(not breached and not damaged and (not crossed or abs(track['cross_side']) > 300))
    out = dict(fence=fence, vehicle=vehicle, owner=owner, expected=expected, passed=ok, breached=breached,
               damaged=damaged, crossed=crossed, cross_dx=track.get('cross_side'), cross_time=track.get('cross_time'),
               breach_at=track.get('breach_at'), min_speed_near=track.get('min_speed_near'), nav_ok=nav_ok,
               material_ok=material_ok, crumble=crumble, crumble_ok=crumble_ok, health0=health0, end_state=state, neighbours=neighbours_state(key),
               states=track.get('states'))
    log(f'{key} verdict {json.dumps({k: v for k, v in out.items() if k != "states"})}')
    log(f'{key} paths before {json.dumps(before)}')
    log(f'{key} paths after {json.dumps(after)}')
    return out


def tick(delta):
    S['t'] += delta
    if S['phase'] == 'done' or S.get('busy'):
        return
    S['busy'] = True
    try:
        step()
    finally:
        S['busy'] = False


def step():
    phase = S['phase']
    try:
        if phase == 'wait_load' and S['t'] > 15.0:
            S['phase'] = 'placing'
            if FROM_DISK:
                log('testing the Blueprints as saved on disk')
            else:
                configure()
            place_all()
            editor_world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
            unreal.SystemLibrary.execute_console_command(editor_world, 'RebuildNavigation')
            S['phase'], S['mark'] = 'editor_nav', S['t']
        elif phase == 'editor_nav' and S['t'] - S['mark'] > 3.0:
            editor_world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
            if nav_building(editor_world) and S['t'] - S['mark'] < 120.0:
                return
            unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()
            S['phase'], S['mark'] = 'wait_pie', S['t']
        elif phase == 'wait_pie':
            world = game_world()
            if world is not None and S['t'] - S['mark'] > 12.0:
                unreal.GameplayStatics.set_game_paused(world, False)
                unreal.SystemLibrary.execute_console_command(world, 'r.TextureStreaming 0')
                find_runtime(world)
                S['ground'] = {k: ground_z(world, LANES[k][0], 1500) for k in LANES}
                S['phase'], S['mark'] = 'registered', S['t']
            elif S['t'] - S['mark'] > 150.0:
                log('pie never started')
                finish()
        elif phase == 'registered':
            world = game_world()
            if (nav_building(world) and S['t'] - S['mark'] < 40.0) or S['t'] - S['mark'] < 7.0:
                return
            S['nav'] = navmeshes(world)
            S['result']['setup'] = {k: wall_state(k) for k in LANES}
            S['result']['paths_before'] = {k: across_paths(world, k) for k in LANES}
            for key in LANES:
                log(f'{key} setup {json.dumps(S["result"]["setup"][key])}')
            shot_test()
            kill_test()
            S['setup_z'] = {k: S['walls'][k].get_actor_location().z for k in LANES if alive(S['walls'].get(k))}
            S['order_time'] = S['t']
            for key, tank in S['tanks'].items():
                target = unreal.Vector(LANES[key][0], -START_Y, S['ground'][key] + 20)
                try:
                    result = tank.move_to_location(target, True, unreal.Rotator(0, 0, -90), False)
                except Exception as error:  # noqa: BLE001
                    result = f'failed {error!r}'[:140]
                log(f'{key}: MoveToLocation -> {result}')
            S['phase'], S['mark'] = 'moving', S['t']
        elif phase == 'moving':
            sample()
            take_due_pictures()
            elapsed = S['t'] - S['mark']
            arrived = all(isinstance(t.get('last'), tuple) and t['last'][1] < -START_Y + 500
                          for t in S['track'].values()) and len(S['track']) == len(S['tanks'])
            if elapsed > MOVE_SECONDS or (arrived and elapsed > 15.0 and not S['pics']):
                log(f'movement over after {elapsed:.0f} s, all arrived {arrived}')
                S['phase'], S['mark'] = 'settle', S['t']
        elif phase == 'settle':
            take_due_pictures()
            world = game_world()
            if S['t'] - S['mark'] < 4.0 or S['pics'] or (nav_building(world) and S['t'] - S['mark'] < 30.0):
                return
            out = {key: verdict(key, world) for key in LANES}
            S['result']['lanes'] = out
            if COVER_LANES:
                try:
                    S['cover'] = cover_probe()
                except Exception as error:  # noqa: BLE001
                    S['cover'] = {'error': {'passed': False, 'why': repr(error)[:200]}}
                    log(f'cover probe failed {error!r}')
            shots = S['result'].get('shots', {})
            for fence, row in shots.items():
                row['end_state'] = actor_state(S['shot_fences'].get(fence))
            lanes_ok = all(r['passed'] for r in out.values())
            shots_ok = all(r.get('passed') for r in shots.values())
            kills = S['result'].get('kills', {})
            for fence in kills:
                kills[fence]['crumble'] = crumble_state(S['kill_fences'][fence], S['kill_z'][fence])
                log(f'kill verdict {fence} {json.dumps(kills[fence], default=str)}')
            kills_ok = bool(kills) and all(r['crumble']['passed'] for r in kills.values())
            cover = S['result']['cover'] = S.get('cover') or {}
            cover_ok = all(r.get('passed') for r in cover.values()) if COVER_LANES else True
            log(f'cover_ok {cover_ok}')
            S['result']['all_passed'] = bool(lanes_ok and shots_ok and kills_ok and cover_ok)
            log(f'kills_ok {kills_ok}')
            log(f'failed lanes {[k for k, r in out.items() if not r["passed"]]}')
            log(f'lanes_ok {lanes_ok} shots_ok {shots_ok}')
            log(f'ALL PASSED {S["result"]["all_passed"]}')
            finish()
    except Exception as error:  # noqa: BLE001
        log(f'ERROR {phase}: {error!r}')
        finish()
    if S['t'] > 480.0 and S['phase'] != 'done':
        log('timeout')
        finish()


unreal.register_slate_post_tick_callback(tick)
log('script loaded')
