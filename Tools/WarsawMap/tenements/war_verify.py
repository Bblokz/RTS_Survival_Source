"""Fresh-load check of the whole package: every asset from disk, compile state, parents, materials, holes twin per colour, nav box, what the files refer to.
  python ../run_locked.py ue tenements --debuggame -- sh ten_cmd.sh war_verify.py verify -nullrhi      Report: Saved/Warsaw/tenements/verify.json"""
import json

import unreal

SAVED = 'D:/UE5Projects/RTS_Survival/Saved/Warsaw/tenements/'
ROOT = '/Game/RTS_Survival/Blueprints/Environment/Warsaw/Tenements'
reg = unreal.AssetRegistryHelpers.get_asset_registry()
reg.scan_paths_synchronous([ROOT], True)
bad, info = [], {'other_kits': {}, 'blueprints': 0, 'meshes': 0, 'nanite': 0}
opts = unreal.AssetRegistryDependencyOptions(include_soft_package_references=True, include_hard_package_references=True)
SDS, SDL = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem), unreal.SubobjectDataBlueprintFunctionLibrary


def parts(bp):
    out = {}
    for handle in SDS.k2_gather_subobject_data_for_blueprint(bp):
        data = SDL.get_data(handle)
        out[str(SDL.get_variable_name(data))] = SDL.get_object_for_blueprint(data, bp)
    return out


for a in reg.get_assets_by_path(ROOT, recursive=True):
    name, asset = str(a.asset_name), a.get_asset()
    if asset is None:
        bad.append(name + ': does not load')
        continue
    for d in (str(d) for d in (reg.get_dependencies(a.package_name, opts) or [])):
        if d.startswith('/Game/') and not d.startswith(ROOT) and ('Berlin' in d or 'Paris' in d or 'Kursk' in d):
            info['other_kits'].setdefault(d.rsplit('/', 1)[1], 0)
            info['other_kits'][d.rsplit('/', 1)[1]] += 1
    if isinstance(asset, unreal.StaticMesh):
        info['meshes'] += 1
        mats = [m.get_editor_property('material_interface') for m in asset.get_editor_property('static_materials')]
        if any(m is None or not m.get_name().startswith('MI_WAR_') for m in mats):
            bad.append('%s: materials %s' % (name, [m and m.get_name() for m in mats]))
        info['nanite'] += bool(asset.get_editor_property('nanite_settings').enabled)
    if isinstance(asset, unreal.Blueprint):
        info['blueprints'] += 1
        unreal.BlueprintEditorLibrary.compile_blueprint(asset)
        if asset.generated_class() is None or 'ERROR' in str(asset.get_editor_property('status') if hasattr(asset, 'status') else '').upper():
            bad.append(name + ': does not compile')
            continue
        if name.startswith('BP_WAR_House_') and not name.startswith('BP_WAR_House_Base'):
            p = parts(asset)
            wall = p['StaticMesh'].get_material(0).get_name()
            hole = [m.get_name() for m in p['WallHoleDamage'].get_editor_property('DamagedMaterials')]
            if hole != [wall + '_Holes']:
                bad.append('%s: wall %s, holes %s' % (name, wall, hole))
            tail = name.split('_')[-1]
            if tail in ('Ochre', 'PinkGrey', 'GreenGrey', 'Grey', 'Cream') and not wall.endswith('_' + tail):
                bad.append('%s shows %s' % (name, wall))
            if not any(k.startswith('NavBlock_') for k in p):
                bad.append(name + ': no nav box')
            if unreal.get_default_object(asset.generated_class()).get_editor_property('health') < 500:
                bad.append(name + ': health lost')
for table in ('kit_table.json', 'street_table.json'):
    data = json.load(open(SAVED + table))
    rows = [r for group in (data.values() if table == 'street_table.json' else [q for k in ('houses', 'heaps', 'remnants', 'fields') for q in data[k].values()]) for r in [group]]
    for r in rows:
        paths = [r[k] for k in ('blueprint', 'mesh', 'foot') if r.get(k)] + ['%s_%s' % (r['blueprint'], c) for c in r.get('colours', [])[1:]]
        bad += [table + ': missing ' + p for p in paths if not unreal.EditorAssetLibrary.does_asset_exist(p)]
if info['nanite']:
    bad.append('Nanite is on')
info['failed'] = bad
json.dump(info, open(SAVED + 'verify.json', 'w'), indent=1)
unreal.log_warning('WAR_TEN VERIFY %s' % json.dumps(info))
