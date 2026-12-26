"""Fresh-load check of the kit: every asset from disk, compile state, materials, collision, and what the saved files refer to.
  python ../run_locked.py ue paris-haussmann --debuggame -- sh haussmann_cmd.sh haussmann_verify.py verify -nullrhi
Writes first_set_ready.txt only when nothing failed. Report: Saved/Paris/haussmann/verify.json."""
import json
import unreal

SAVED = 'D:/UE5Projects/RTS_Survival/Saved/Paris/haussmann/'
ROOT = '/Game/RTS_Survival/Blueprints/Environment/Paris/Haussmann'
reg = unreal.AssetRegistryHelpers.get_asset_registry()
reg.scan_paths_synchronous([ROOT], True)
bad, info = [], {'berlin_refs': {}, 'blueprints': {}}
opts = unreal.AssetRegistryDependencyOptions(include_soft_package_references=True, include_hard_package_references=True)
for a in reg.get_assets_by_path(ROOT, recursive=True):
    name, asset = str(a.asset_name), a.get_asset()
    if asset is None:
        bad.append(name + ': does not load')
        continue
    deps = [str(d) for d in (reg.get_dependencies(a.package_name, opts) or [])]
    berlin = [d.rsplit('/', 1)[1] for d in deps if 'Berlin' in d]
    if berlin:
        info['berlin_refs'][name] = berlin
    if name == 'BP_ParisHaus_Base':
        info['base_heaps'] = [d.rsplit('/', 1)[1] for d in deps if 'Heap' in d]
        if sorted(info['base_heaps']) != ['BP_ParisHeap_L', 'BP_ParisHeap_S']:
            bad.append('death base spawns %s' % info['base_heaps'])
    if isinstance(asset, unreal.StaticMesh):
        mats = [m.get_editor_property('material_interface') for m in asset.get_editor_property('static_materials')]
        if any(m is None or not m.get_name().startswith('MI_ParisRuin') for m in mats):
            bad.append('%s: materials %s' % (name, mats))
        if asset.get_editor_property('nanite_settings').enabled:
            bad.append(name + ': Nanite is on')
    if isinstance(asset, unreal.Blueprint):
        unreal.BlueprintEditorLibrary.compile_blueprint(asset)
        cls = asset.generated_class()
        cdo = unreal.get_default_object(cls) if cls else None
        status = str(asset.get_editor_property('status')) if hasattr(asset, 'status') else 'n/a'
        if cdo is None or 'ERROR' in status.upper():
            bad.append('%s: compile %s' % (name, status))
        elif name != 'BP_ParisHaus_Base':
            info['blueprints'][name] = dict(status=status, health=cdo.get_editor_property('health'), aims=len(cdo.get_editor_property('aim_offset_points')),
                                            meshes=[d.rsplit('/', 1)[1] for d in deps if '/SM_ParisHaus_' in d and 'Debris' not in d])
info['failed'] = bad
json.dump(info, open(SAVED + 'verify.json', 'w'), indent=1)
unreal.log_warning('PARIS_HAUS VERIFY %d blueprints, base heaps %s, Berlin refs %s, failed %s' % (len(info['blueprints']), info.get('base_heaps'), info['berlin_refs'], bad))
if not bad:
    lines = open(SAVED + 'kit_lines.txt').read()
    open(SAVED + 'first_set_ready.txt', 'w').write(
        'Paris Haussmann ruin kit: all %d ruins, their skirts and 3 cover heaps are saved and load from disk. Names, pivots and footprints are fixed.\n'
        'Assets: %s/{Blueprints/BP_ParisHaus_<name>, Footprints/SM_ParisFoot_<name>, Cover/BP_ParisHeap_{S,L,Zinc}}\n'
        'Exact numbers: kit_table.json. Pivot = centre of the ground footprint; the street front is local +X; the length runs along Y.\n'
        'Corner houses have a second street front on local -Y. Fronts that start with the same F1/F2/F3 fit the same plot (swap_with in kit_table.json).\n'
        'Put the skirt as a StaticMeshActor at the same transform.\n\n%s' % (lines.count('grade'), ROOT, lines))
