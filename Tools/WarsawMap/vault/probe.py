"""Read-only probe: truck parts, candidate props, effects, materials. Writes Saved/Warsaw/vault/probe.json, saves no asset."""
import json
import unreal
OUT = 'D:/UE5Projects/RTS_Survival/Saved/Warsaw/vault/'
R = {}
EAL, MEL = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary
SDS, SDL = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem), unreal.SubobjectDataBlueprintFunctionLibrary
ORE = '/Game/RTS_Survival/Blueprints/Missions/GerCampaign/OreMountains/Convoys/'
BPS = [ORE + 'BP_Ore_CargoTruck', ORE + 'BP_Ore_CaseTruck', ORE + 'BP_Ore_FuelTruck']


def v(x):
    return [round(x.x, 1), round(x.y, 1), round(x.z, 1)]


def rot(r):
    return [round(r.pitch, 1), round(r.yaw, 1), round(r.roll, 1)]


meshes = set()
for p in BPS:
    bp = unreal.load_asset(p)
    rows = []
    for h in SDS.k2_gather_subobject_data_for_blueprint(bp):
        d = SDL.get_data(h)
        o = SDL.get_object_for_blueprint(d, bp)
        if not isinstance(o, unreal.SceneComponent):
            continue
        row = dict(name=str(SDL.get_variable_name(d)), cls=o.get_class().get_name(), loc=v(o.get_editor_property('relative_location')),
                   rot=rot(o.get_editor_property('relative_rotation')), scale=v(o.get_editor_property('relative_scale3d')),
                   parent=str(SDL.get_variable_name(SDL.get_data(SDL.get_parent_handle(d)))) if hasattr(SDL, 'get_parent_handle') else '')
        for k in ('static_mesh', 'skeletal_mesh_asset'):
            try:
                m = o.get_editor_property(k)
            except Exception:
                continue
            if m:
                row['mesh'] = m.get_path_name().split('.')[0]
                meshes.add(row['mesh'])
        rows.append(row)
    R[p.rsplit('/', 1)[1]] = rows
PROPS = ['/Game/MillitaryBase/Meshes/SM_TankAmmoCrates_A', '/Game/MillitaryBase/Meshes/SM_TankAmmo_A', '/Game/MillitaryBase/Meshes/SM_ammoBox1',
         '/Game/MillitaryBase/Meshes/SM_ammoBox3', '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/AmmoStorageMeshes/SM_Rus_AmmoStorage',
         '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerPits/Meshes/SM_GerPit_Shell_150',
         '/Game/Modular_MedievalTown_WI/Meshes/Props/SM_GrainBag_1', '/Game/Modular_MedievalTown_WI/Meshes/Props/SM_GrainBag_2',
         '/Game/MilitaryAirport/Meshes/Props/SM_Crate_1', '/Game/MilitaryAirport/Meshes/Props/SM_Crate_Stack_04',
         '/Game/RTS_Survival/Blueprints/Environment/Berlin/FieldCraters/SM_BerlinFieldCrater_E1_Rim_1']
SM = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
R['meshes'] = {}
for p in sorted(meshes) + PROPS:
    m = unreal.load_asset(p)
    if isinstance(m, unreal.StaticMesh):
        b = m.get_bounding_box()
        R['meshes'][p] = dict(lo=v(b.min), hi=v(b.max), tris=[m.get_num_triangles(i) for i in range(m.get_num_lods())],
                              mats=[str(s.get_editor_property('material_interface').get_path_name()) if s.get_editor_property('material_interface') else None
                                    for s in m.get_editor_property('static_materials')])
    elif isinstance(m, unreal.SkeletalMesh):
        b = m.get_bounds()
        R['meshes'][p] = dict(origin=v(b.origin), extent=v(b.box_extent), skeletal=True)
        task = None
    else:
        R['meshes'][p] = 'none'
MATS = ['/Game/RTS_Survival/Blueprints/Environment/Berlin/BreweryEnclave/Materials/MI_BerlinBrewery_Copper',
        '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/Bunkers/BreakthroughShared/M_BF_Crane_WornSteel',
        '/Game/RTS_Survival/Blueprints/Buildings/ShieldRail/Materials/MI_ShieldRail_Lamp_Green',
        '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/Forge/RadixReactor/MI_SD_RadixiteGlow',
        '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/SovietFlags/Mat/Emblems/MI_Emblem_DirectorOfHarvest',
        '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/SovietFlags/Mat/M_SovietBanner',
        '/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Rus_Heavy/KV1/Harvest/MI_KV1_DirectorEmblem',
        '/Game/RTS_Survival/Blueprints/Environment/Berlin/RubbleDecals/M_BerlinRubbleDecal',
        '/Game/Modular_MedievalTown_WI/Materials/Materialnstances/MI_GrainBag_1_Cloth',
        '/Game/Modular_MedievalTown_WI/Materials/Materialnstances/MI_GrainBag_1_Grain']
R['materials'] = {}
for p in MATS:
    m = unreal.load_asset(p)
    if not m:
        R['materials'][p] = None
        continue
    par = m.get_editor_property('parent') if isinstance(m, unreal.MaterialInstanceConstant) else None
    R['materials'][p] = dict(parent=par.get_path_name() if par else None, scalar=[str(n) for n in MEL.get_scalar_parameter_names(m)],
                             vector=[str(n) for n in MEL.get_vector_parameter_names(m)], tex=[str(n) for n in MEL.get_texture_parameter_names(m)])
AR = unreal.AssetRegistryHelpers.get_asset_registry()
R['sounds'] = []
for folder in ('CookOff', 'DestructionAndCollapse', 'Explosions', 'Environment', 'Ambience', 'Ambient', 'Settings'):
    for a in AR.get_assets_by_path('/Game/RTS_Survival/Sounds/' + folder, True):
        c = str(a.asset_class_path.asset_name)
        if c in ('SoundCue', 'SoundAttenuation', 'SoundConcurrency', 'MetaSoundSource') or 'ire' in str(a.asset_name):
            R['sounds'].append(c + ' ' + str(a.package_name))
R['fires'] = [str(a.package_name) for a in AR.get_assets_by_path('/Game/RTS_Survival', True) if 'BusFire' in str(a.asset_name) or 'AmmoStorage' in str(a.asset_name)]
tex = unreal.load_asset('/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/SovietFlags/Mat/Textures/Emblems/T_Propaganda_DirectorOfHarvest')
t = unreal.AssetExportTask()
t.object, t.filename, t.automated, t.prompt, t.replace_identical = tex, OUT + 'ref/harvest_emblem.png', True, False, True
t.exporter = unreal.TextureExporterPNG()
unreal.Exporter.run_asset_export_task(t)
json.dump(R, open(OUT + 'probe.json', 'w'), indent=1)
# truck body for the fit in Blender
for p in sorted(meshes):
    m = unreal.load_asset(p)
    t = unreal.AssetExportTask()
    t.object, t.filename, t.automated, t.prompt, t.replace_identical = m, OUT + 'ref/' + p.rsplit('/', 1)[1] + '.fbx', True, False, True
    t.options = unreal.FbxExportOption()
    unreal.Exporter.run_asset_export_task(t)
unreal.log_warning('VAULT_PROBE DONE')
