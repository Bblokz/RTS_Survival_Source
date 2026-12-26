"""Writes the death values of war_death.py into the 50 house Blueprints, then checks all house Blueprints (the colour children too) by data.
  python ../run_locked.py ue tenements --debuggame -- sh ten_cmd.sh war_death_build.py death -nullrhi        TEN_CHECK=1: check only, TEN_ONLY=T16B+T16C: write only these
A save fails while another editor holds the file (error 32): run it again for the houses it names.
Result: Saved/Warsaw/tenements/death_check.json
"""
import json
import os
import sys

import unreal

sys.path.insert(0, 'D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/tenements')
import war_death as WD  # noqa: E402

FOLDER = '/Game/RTS_Survival/Blueprints/Environment/Warsaw/Tenements/Blueprints/'
EAL = unreal.EditorAssetLibrary
bad, rows, H = [], {}, WD.houses()
if not os.environ.get('TEN_CHECK'):
    only = [k for k in os.environ.get('TEN_ONLY', '').split('+') if k]
    for key, info in H.items():
        if only and key not in only:
            continue
        bp = unreal.load_asset(FOLDER + 'BP_WAR_House_' + key)
        WD.assign(unreal.get_default_object(bp.generated_class()), WD.death(info))
        unreal.BlueprintEditorLibrary.compile_blueprint(bp)
        if not EAL.save_loaded_asset(bp, False):
            bad.append(key + ': not saved')
reg = unreal.AssetRegistryHelpers.get_asset_registry()
opts = unreal.AssetRegistryDependencyOptions(include_hard_package_references=True, include_soft_package_references=False)
used = {}                                                       # base Blueprint -> the classes its graph spawns
for path in EAL.list_assets(FOLDER, recursive=False):
    name = path.rsplit('.', 1)[1]
    if name.startswith('BP_WAR_House_Base_'):
        found = [str(d).rsplit('/', 1)[1] for d in (reg.get_dependencies(FOLDER + name, opts) or [])]
        used[name] = sorted(d for d in found if d.startswith(('BP_WAR_Remnant', 'BP_WAR_DustSpot', 'BP_WAR_Heap', 'BP_BerlinCoverHeap')))
        if used[name] != ['BP_WAR_DustSpot', 'BP_WAR_Remnant' + name[len('BP_WAR_House_Base'):]]:
            bad.append('%s spawns %s' % (name, used[name]))
for path in EAL.list_assets(FOLDER, recursive=False):
    name = path.rsplit('.', 1)[1]
    key = name[len('BP_WAR_House_'):].split('_')[0]
    if key not in H:
        continue
    cls = unreal.load_asset(path).generated_class()
    get, want = unreal.get_default_object(cls).get_editor_property, WD.death(H[key])
    base = unreal.load_asset(FOLDER + 'BP_WAR_House_Base' + H[key]['remnant'][len('Remnant'):])
    problems = []
    if not unreal.MathLibrary.class_is_child_of(cls, base.generated_class()):
        problems.append('wrong base')
    fx = get('DeathDustVfx')
    got = dict(sink=round(get('SinkDeltaZ')), time=round(get('SinkTime'), 1), points=len(get('DeathHeapsSmall')), remnants=len(get('DeathHeapsLarge')),
               keeps_mesh=get('LeaveRemnant'), fx=fx.get_path_name().split('.')[0] if fx else None)
    plan = dict(sink=want['sink'], time=want['time'], points=len(want['points']), remnants=1, keeps_mesh=False, fx=WD.DUSTY)
    problems += ['%s %s, not %s' % (k, got[k], plan[k]) for k in plan if got[k] != plan[k]]
    rows[name] = dict(got, highest_point_after_cm=round(want['after'] + want['sink'] - got['sink']), remnant=H[key]['remnant'], problems=problems)
    bad += ['%s: %s' % (name, ', '.join(problems))] if problems else []
json.dump(dict(checked=len(rows), problems=bad, rows=rows, bases=used), open('D:/UE5Projects/RTS_Survival/Saved/Warsaw/tenements/death_check.json', 'w'), indent=1)
unreal.log_warning('WAR_TEN DEATH checked %d Blueprints and %d bases, highest point after the sink at most %s cm, problems %s' % (
    len(rows), len(used), max(r['highest_point_after_cm'] for r in rows.values()), bad[:6]))
