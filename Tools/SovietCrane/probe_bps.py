import unreal
OUT = open('D:/UE5Projects/RTS_Survival/Saved/SovietCrane/probe_bps.txt', 'w', encoding='utf-8')
def log(s):
    OUT.write(s + '\n'); OUT.flush()
SDS = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
SLIB = unreal.SubobjectDataBlueprintFunctionLibrary
B = '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/'
for p in [B + 'RusBuildings/Rus_Bxp_ContainerHut', B + 'RusBuildings/Rus_Building_ResearchCenter',
          B + 'RusBuildings/Rus_Bxp_Megaphone', B + 'RusBuildings/AirControlTower/Rus_Building_AirControlTower',
          '/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/Soviet/BP_Dest_SovietCrane_1']:
    if not unreal.EditorAssetLibrary.does_asset_exist(p):
        log('MISSING ' + p); continue
    bp = unreal.load_asset(p)
    log('== %s' % p)
    for h in SDS.k2_gather_subobject_data_for_blueprint(bp):
        o = SLIB.get_object_for_blueprint(SDS.k2_find_subobject_data_from_handle(h), bp)
        if o is None: continue
        extra = ''
        if isinstance(o, unreal.StaticMeshComponent):
            m = o.get_editor_property('static_mesh'); extra = 'mesh=%s' % (m.get_path_name() if m else None)
        if isinstance(o, unreal.SkeletalMeshComponent):
            m = o.get_editor_property('skeletal_mesh_asset'); extra = 'sk=%s anim=%s mode=%s' % (m.get_name() if m else None, o.get_editor_property('anim_class'), o.get_editor_property('animation_mode'))
        if isinstance(o, unreal.SceneComponent):
            extra += ' loc=%s scale=%s tags=%s' % (o.get_editor_property('relative_location'), o.get_editor_property('relative_scale3d'), list(o.get_editor_property('component_tags')))
        log('  %s [%s] %s' % (o.get_name(), o.get_class().get_name(), extra))
log('DONE')
