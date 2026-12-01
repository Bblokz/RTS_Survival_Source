"""Shell-hole materials + debris for the air control tower (run in the editor after ue_act_import.py):
exec(open('D:/UE5Projects/RTS_Survival/Source/Tools/SovietAirControlTower/ue_act_holes.py', encoding='utf-8').read())

Docs/Environment/WallChunkDamage.md (A + B procedural holes; towers use NoGrid, two-sided). Holes go on:
  slot 0 MI_SovietConcrete       camo drum, porch, hut, cab sill wall  -> MI_SM_Rus_AirControlTower_MI_SovietConcrete_WallHoles
  slot 1 M_ZoneIndustry_Atlas2   pale core, slabs, hazard bands         -> MI_SM_Rus_AirControlTower_M_ZoneIndustry_Atlas2_WallHoles
  slot 2 M_Nuclear_Tower_Soviet  18 cm lattice bars: no holes (None)
  slot 3 MI_Glass_1              translucent glass: no holes (None)
Debris: 8 concrete chunk pieces in the camo look (SM_Rus_AirControlTower_Debris_0..7).
"""
import unreal

exec(open('D:/UE5Projects/RTS_Survival/Source/Tools/WallChunks/make_wall_holes_material.py', encoding='utf-8').read())

HOME = '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/AirControlTower'
HOLES_DIR = HOME + '/Holes'   # not HOLES: the library uses HOLES = 6
MESH = unreal.load_asset(HOME + '/SM_Rus_AirControlTower')
SLOTS = [
    ('/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBunkers/Materials/MI_SovietConcrete',
     'MI_SM_Rus_AirControlTower_MI_SovietConcrete_WallHoles'),
    ('/Game/RTS_Survival/Meshes/Industrial/Zone/Textures/Atlas/M_ZoneIndustry_Atlas2',
     'MI_SM_Rus_AirControlTower_M_ZoneIndustry_Atlas2_WallHoles'),
]
ACT_HOLES = {'instances': [], 'ps': [], 'debris': []}
for source, name in SLOTS:
    try:
        mi = make_holes_instance(source, HOLES_DIR, MESH, grid_axis=None, cell_size=150.0, two_sided=True, name=name)
    except Exception as error:  # material attributes / Substrate masters are refused by the library: report, no hack
        ACT_HOLES['instances'].append(f'FAILED {name}: {error}')
        continue
    ACT_HOLES['instances'].append(mi.get_path_name())
    ACT_HOLES['ps'].append(check_mask_live(mi.get_base_material()))
concrete = unreal.load_asset(HOLES_DIR + '/' + SLOTS[0][1])
if concrete:
    ACT_HOLES['debris'] = [p.get_path_name() for p in make_debris_pieces(HOLES_DIR, 'SM_Rus_AirControlTower', concrete)]
print('ACT_HOLES', ACT_HOLES)
