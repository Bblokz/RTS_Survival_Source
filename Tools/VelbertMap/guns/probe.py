import unreal, json
MEL=unreal.MaterialEditingLibrary; EAL=unreal.EditorAssetLibrary
B='/Game/RTS_Survival/Blueprints/'
out={'mat':{},'mesh':{}}
for p in ['Environment/Paris/Streets/Materials/M_ParisStreets','Environment/Paris/ArcInvalides/Materials/M_ParisStone','Environment/Paris/Haussmann/Materials/M_ParisRuinRelief','Environment/Berlin/BreweryEnclave/Materials/M_BerlinBrewery_Glaze','Environment/DestructableEnvActor/Farm/Materials/M_FarmBuildings','Environment/Greenhouse/Kit/Materials/M_GH_Root','Environment/Props/OldCars/Materials/M_OldCar','GroundVehicles/BaseAndNomadic/ChildBlueprints/BreakthroughAirbase/Dome/M_BF_Airbase_Steel','Buildings/BuildingExpansions/GerBxps/MechDepot/RadioVan/Materials/M_SD_PBR_BcNormalOrm','Environment/Berlin/RubbleDecals/M_BerlinRubbleDecal','Environment/Warsaw/Terrain/M_WAR_CraterEarth','Environment/Trenches/FieldTrench/Materials/M_FieldTrench_BankCut','Buildings/ShieldRail/Magazine/M_RailMag_Paint']:
    m=unreal.load_asset(B+p)
    if not m: out['mat'][p]=None; continue
    s=MEL.get_statistics(m)
    out['mat'][p]=dict(tex=[str(n) for n in MEL.get_texture_parameter_names(m)],sc=[[str(n),MEL.get_material_default_scalar_parameter_value(m,n)] for n in MEL.get_scalar_parameter_names(m)][:60],vec=[str(n) for n in MEL.get_vector_parameter_names(m)],sw=[str(n) for n in MEL.get_static_switch_parameter_names(m)],ps=s.num_pixel_shader_instructions,smp=s.num_samplers,blend=str(m.get_editor_property('blend_mode')),two=m.get_editor_property('two_sided'))
def b(p):
    a=unreal.load_asset(p)
    if not a: return None
    try:
        q=a.get_bounding_box() if isinstance(a,unreal.StaticMesh) else None
        if q: return [round(v) for v in (q.min.x,q.min.y,q.min.z,q.max.x,q.max.y,q.max.z)]
        q=a.get_bounds(); return [round(v) for v in (q.origin.x,q.origin.y,q.origin.z,q.box_extent.x,q.box_extent.y,q.box_extent.z)]
    except Exception as e: return str(e)
ar=unreal.AssetRegistryHelpers.get_asset_registry()
for folder,flt in [(B+'Squads/TeamWeapons/Soviet',('SK_','SM_')),(B+'Environment/Berlin/FieldCraters',('BP_','SM_')),(B+'Environment/Paris/Living2/Meshes',('SM_PAR_LIV2_Searchlight',)),(B+'Environment/Wrack/Kit',('SM_WRK_Searchlight',)),(B+'Environment/Berlin/DemeterPod',('SM_',))]:
    for d in ar.get_assets_by_path(folder,True):
        n=str(d.asset_name)
        if n.startswith(flt) and str(d.asset_class_path.asset_name) in('StaticMesh','SkeletalMesh'):
            out['mesh'][str(d.package_name)]=b(str(d.package_name))
for d in ar.get_assets_by_path(B+'Buildings/BuildingExpansions/RusBuildings/SovietFlags/Mat/Emblems',True):
    out['mesh'][str(d.package_name)]=str(d.asset_class_path.asset_name)
json.dump(out,open('V:/RR_Velbert/guns/probe.json','w'),indent=1)
unreal.log_warning('PROBE DONE')
