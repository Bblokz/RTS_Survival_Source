"""Read only, in a fresh process: is everything of the crewed Bofors pit saved the way ue_build.py wrote it? BPCHECK lines."""
import json, unreal
X = '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/'
H = X + 'RusBoforsPit/'
S = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem); L = unreal.SubobjectDataBlueprintFunctionLibrary
bad = []
def want(name, ok, detail=''):
    unreal.log_warning('BPCHECK %s %s %s' % ('PASS' if ok else 'FAIL', name, detail))
    if not ok: bad.append(name)
def comps(p):
    bp = unreal.load_asset(p); out = {}
    for h in S.k2_gather_subobject_data_for_blueprint(bp):
        o = L.get_object_for_blueprint(L.get_data(h), bp)
        if o: out[o.get_name().replace('_GEN_VARIABLE', '')] = o
    return out
c = comps(X + 'RusBunkers/Rus_BXP_Bofors')
want('bxp mesh', c['BuildingMeshComponent'].static_mesh.get_name() == 'SM_RusBoforsPit')
want('bxp turret', 'RusBoforsPit' in c['Bofors'].get_editor_property('child_actor_class').get_name() and c['Bofors'].relative_location.z == 70, str(c['Bofors'].relative_location.to_tuple()))
want('old base gone', 'Base' not in c)
want('selection box', c['bpSelectionArea'].get_editor_property('box_extent').x == 500)
g = json.loads(unreal.UECPScriptBridge.dispatch('blueprint', 'get_graph_snapshot', json.dumps(dict(blueprint_path=X + 'RusBunkers/Rus_BXP_Bofors', graph_name='EventGraph', view='compact'))), strict=False)
text = json.dumps(g)
want('no old meshes in graph', not any(k in text for k in ('WeaponPositionAt', 'SM_RusBunker_MG', 'RusMGBunker_Destroyed', 'SM_BXP_37mm')))
t = comps(H + 'Turrets/RTS_BP_EmbTurret_RusBoforsPit')
want('crew', all(t[n].skeletal_mesh_asset and t[n].component_tags == ['PitCrew'] for n in ('Crew1', 'Crew2', 'Crew3')), str([(n, t[n].relative_location.to_tuple(), t[n].relative_rotation.yaw) for n in ('Crew1', 'Crew2', 'Crew3')]))
want('gun mesh', t['Turret'].skeletal_mesh_asset.get_name() == 'SK_RusBoforsPit_Gun' and t['Turret'].does_socket_exist('PitOrigin'), str(t['Turret'].get_editor_property('anim_class')))
rs = t['PitCrew'].get_editor_property('ReloadSettings').export_text()
want('crew animations', all(k in rs for k in ('Montage_RusBoforsPit_Loader_Reload', 'Anim_RusBoforsPit_Runner_Loop', 'Spotter_CrouchedFlak_RU')), rs[:900])
w = comps(H + 'BP_RusBoforsPit_Destroyed')
want('wreck', w['StaticMesh'].static_mesh.get_name() == 'SM_RusBoforsPit_Wreck' and w['GunWreck'].static_mesh is not None)
mats = [m.material_interface.get_name() for m in unreal.load_asset(H + 'Meshes/SM_RusBoforsPit').get_editor_property('static_materials')]
want('materials', len(mats) == 5 and 'WorldGridMaterial' not in mats, str(mats))
unreal.log_warning('BPCHECK RESULT ' + ('PASS' if not bad else 'FAIL ' + str(bad)))
