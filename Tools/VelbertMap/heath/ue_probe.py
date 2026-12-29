import unreal
EAL = unreal.EditorAssetLibrary
L = lambda *a: unreal.log_warning('HEATH ' + ' '.join(str(x) for x in a))
B = '/Game/RTS_Survival/Blueprints/Environment/'
for p in ['OreMountains/DeadForest/BP_OreDeadSpruce_Black_8m', 'OreMountains/DeadForest/BP_OreDeadSpruce_Survivor_9m', 'Prypyat/DeadSpruces/BP_PolesieDeadSpruce_03_SnappedCrown', 'BP_Tree_Stump_Group', 'Kursk/Vegetation/BP_KU_Veg_Blackthorn']:
    c = EAL.load_blueprint_class(B + p)
    cdo = unreal.get_default_object(c)
    L(p, c.get_super_class().get_name() if hasattr(c, 'get_super_class') else '', type(cdo).__mro__[:4])
    for h in unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem).k2_gather_subobject_data_for_blueprint(unreal.load_asset(B + p)):
        o = unreal.SubobjectDataBlueprintFunctionLibrary.get_object(unreal.SubobjectDataBlueprintFunctionLibrary.get_data(h))
        x = ''
        if isinstance(o, unreal.StaticMeshComponent):
            m = o.static_mesh
            x = (m.get_path_name() if m else None, [q.get_path_name() if q else None for q in o.get_materials()], o.get_collision_profile_name(), m.get_num_triangles(0) if m else 0, str(m.get_bounding_box()) if m else '')
        L('   ', o.get_name() if o else None, type(o).__name__, x)
    for k in dir(cdo):
        if any(s in k for s in ('crush', 'collapse', 'fall', 'destruct')) and not k.startswith('_'):
            try:
                L('   .', k, str(cdo.get_editor_property(k))[:260])
            except Exception:
                pass
for d in ('WpoTreeFoliage/Spruces', 'RadixitePools', 'OreMountains/CrushableRocks', 'GroundFoliage'):
    L(d, [a.split('.')[-1] for a in EAL.list_assets(B + d, recursive=True)][:60])
