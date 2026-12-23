import json, unreal
B='/Game/RTS_Survival/Blueprints/'; X=B+'Buildings/BuildingExpansions/'
def L(*a): unreal.log_warning('BP_DUMP2 '+' '.join(map(str,a)))
S=unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem); lib=unreal.SubobjectDataBlueprintFunctionLibrary
def comps(p):
    bp=unreal.load_asset(p); L('==',p, bp and unreal.EditorAssetLibrary.load_blueprint_class(p).get_super_class().get_name() if hasattr(unreal.Class,'get_super_class') else '')
    for h in S.k2_gather_subobject_data_for_blueprint(bp):
        o=lib.get_object_for_blueprint(lib.get_data(h),bp)
        if not o: continue
        t=o.get_name()+' '+o.get_class().get_name()
        for q in ('relative_location','relative_rotation','relative_scale3d','static_mesh','skeletal_mesh_asset','anim_class','child_actor_class','component_tags','box_extent','failsafe_extent'):
            try:
                v=o.get_editor_property(q)
                t+=' | %s=%s'%(q, v.get_path_name() if hasattr(v,'get_path_name') else (str(v.to_tuple()) if hasattr(v,'to_tuple') else v))
            except Exception: pass
        L(t)
for p in (X+'RusBunkers/RusMgBunkerMeshes/BP_Obstacle_RusMGBunker_Destroyed', X+'RusDShKPit/Rus_BXP_DShKPit', X+'RusDShKPit/Turrets/RTS_BP_EmbTurret_RusDShKPit', X+'RusBunkers/Rus_BXP_Bofors'): comps(p)
g=json.loads(unreal.UECPScriptBridge.dispatch('blueprint','get_graph_snapshot',json.dumps(dict(blueprint_path=X+'RusDShKPit/Rus_BXP_DShKPit',graph_name='EventGraph',view='compact'))),strict=False)
for n in g['nodes']:
    if n.get('detail',{}).get('function') in ('BP_InitBuildingExp','SetStaticMesh') or n.get('detail',{}).get('struct')=='DestroySpawnActor':
        L('DSHK',n['detail'],[(p['name'],str(p.get('default'))[-110:]) for p in n['pins'] if p.get('default')])
sk=unreal.load_asset(B+'Turrets/EmbeddedTurrets/Bofors/Meshes/SK_Bofors_WeaponSystem')
c=unreal.new_object(unreal.SkeletalMeshComponent); c.set_skeletal_mesh_asset(sk)
for i in range(c.get_num_bones()):
    n=c.get_bone_name(i); t=c.get_socket_transform(n,unreal.RelativeTransformSpace.RTS_COMPONENT); L('BONE',n,c.get_parent_bone(n),t.translation.to_tuple(),t.rotation.rotator().to_tuple(),t.scale3d.to_tuple())
p=unreal.AnimPoseExtensions.get_reference_pose(sk.get_editor_property('skeleton'))
for n in unreal.AnimPoseExtensions.get_bone_names(p):
    t=unreal.AnimPoseExtensions.get_bone_pose(p,n,unreal.AnimPoseSpaces.WORLD); L('REF',n,t.translation.to_tuple(),t.rotation.rotator().to_tuple(),t.scale3d.to_tuple())
