"""Read only: the old Bofors pit Blueprint, its turret graph, the loader clip's prop and candidate materials.
Writes Saved/RusBoforsPit/dump.json. Headless: -run=pythonscript."""
import json
import unreal
B = '/Game/RTS_Survival/Blueprints/'
BXP = B + 'Buildings/BuildingExpansions/RusBunkers/Rus_BXP_Bofors'
TUR = B + 'Turrets/EmbeddedTurrets/Bofors/RTS_BP_EmbTurret_Bofors'
CLIP = B + 'Squads/SquadUnits/Anims/TeamWeaponAnims/Crew/Bofors/AN_TW_Bofors_Loader'
out = {}


def call(domain, action, **p):
    try:
        return json.loads(unreal.UECPScriptBridge.dispatch(domain, action, json.dumps(p)), strict=False)
    except Exception as e:
        return str(e)


for key, path in (('bxp', BXP), ('turret', TUR)):
    bp = unreal.load_asset(path)
    cdo = unreal.get_default_object(unreal.EditorAssetLibrary.load_blueprint_class(path))
    out[key + '_text'] = {}
    for name in dir(cdo):
        if name.startswith('_') or callable(getattr(type(cdo), name, None)):
            continue
        try:
            out[key + '_text'][name] = str(cdo.get_editor_property(name))[:600]
        except Exception:
            pass
    graphs = call('blueprint', 'list_graphs', blueprint_path=path)
    out[key + '_graphs'] = graphs
    out[key + '_snapshot'] = call('blueprint', 'get_graph_snapshot', blueprint_path=path, graph_name='EventGraph', view='compact')
    out[key + '_construction'] = call('blueprint', 'get_graph_snapshot', blueprint_path=path, graph_name='UserConstructionScript', view='compact')
seq = unreal.load_asset(CLIP)
rows = []
for e in unreal.AnimationLibrary.get_animation_notify_events(seq):
    n = e.get_editor_property('notify_state_class')
    if n:
        rows.append([str(n.get_editor_property('prop_mesh')), str(n.get_editor_property('attach_bone')), str(n.get_editor_property('relative_transform'))])
        m = n.get_editor_property('prop_mesh'); b = m.get_bounding_box(); rows.append([str(b.min), str(b.max)])
out['clip'] = rows
gun = unreal.load_asset(B + 'Turrets/EmbeddedTurrets/Bofors/Meshes/SK_Bofors_WeaponSystem')
out['gun'] = str(gun.get_bounds())
for m in ('RusBunkers/WeaponPosition/WeaponPosition', 'RusBunkers/WeaponPosition/WeaponPositionAt33', 'RusBunkers/WeaponPosition/WeaponPositionAt66'):
    a = unreal.load_asset(B + 'Buildings/BuildingExpansions/' + m)
    out[m] = [str(a.get_bounding_box().min), str(a.get_bounding_box().max), [s.material_interface.get_path_name() for s in a.get_editor_property('static_materials')],
              str(a.get_editor_property('body_setup').get_editor_property('collision_trace_flag')), str(a.get_editor_property('nanite_settings').enabled)]
json.dump(out, open(unreal.Paths.project_saved_dir() + 'RusBoforsPit/dump.json', 'w'), indent=1)
unreal.log_warning('BP_DUMP done')
