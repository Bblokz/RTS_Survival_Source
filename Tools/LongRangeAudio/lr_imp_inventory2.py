"""Long-range IMPACT rollout, step 1b (read-only): cross-check of lr_imp_inventory.py.

1. Every non-Blueprint asset under /Game whose package holds impact data (bytes 'ImpactSound' / 'M_ImpactVfx'):
   data assets, data tables ... with their SoundCue dependencies.
2. For every candidate Blueprint: SoundCue dependencies that are neither a known launch cue nor a known impact cue
   (triage by hand: voice lines, engine sounds, missed impacts).
3. CDO check of dep-only owners: which property holds the cue.
Result: Saved/LongRangeAudio/rollout_impacts/inventory2.json
"""
import json
import os
import sys

os.environ['LR_INV_NO_MAIN'] = '1'
sys.path.insert(0, 'D:/UE5Projects/RTS_Survival/Source/Tools/LongRangeAudio')
import lr_inventory as L  # noqa: E402
import unreal  # noqa: E402

ROOT = 'D:/UE5Projects/RTS_Survival/Saved/LongRangeAudio/rollout_impacts/'
inv = json.load(open(ROOT + 'inventory.json'))
launch = json.load(open('D:/UE5Projects/RTS_Survival/Saved/LongRangeAudio/rollout/inventory.json'))
known_imp = {c.split('.')[0] for c in inv['cues']}
known_launch = {c.split('.')[0] for c in launch['cues']}
reg = unreal.AssetRegistryHelpers.get_asset_registry()
opt = unreal.AssetRegistryDependencyOptions(include_soft_package_references=True, include_hard_package_references=True,
                                            include_searchable_names=False, include_soft_management_references=False,
                                            include_hard_management_references=False)
R = {'data_assets': {}, 'leftover_cues': {}, 'cdo': {}, 'errors': []}


def cls_of(pkg):
    ad = reg.get_assets_by_package_name(pkg)
    return (str(ad[0].asset_class_path.asset_name), str(ad[0].asset_name)) if ad else (None, None)


def cue_deps(pkg):
    out = []
    for d in reg.get_dependencies(pkg, opt) or []:
        d = str(d)
        if not d.startswith('/Game'):
            continue
        c, n = cls_of(d)
        if c in ('SoundCue', 'SoundWave', 'MetaSoundSource'):
            out.append(d)
    return out


# 1. non-Blueprint assets holding impact data
all_assets = reg.get_assets(unreal.ARFilter(package_paths=['/Game'], recursive_paths=True))
for a in all_assets:
    c = str(a.asset_class_path.asset_name)
    if c in ('Blueprint', 'SoundCue', 'SoundWave', 'StaticMesh', 'SkeletalMesh', 'Texture2D', 'Material',
             'MaterialInstanceConstant', 'NiagaraSystem', 'World', 'AnimSequence'):
        continue
    pkg = str(a.package_name)
    try:
        with open(L.package_file(pkg), 'rb') as fh:
            data = fh.read()
    except OSError:
        continue
    if b'ImpactSound' in data or b'M_ImpactVfx' in data or b'ImpactSettings' in data:
        R['data_assets'][pkg] = dict(cls=c, cues=cue_deps(pkg))

# 2. leftover cue deps of candidate Blueprints (+ the data assets above)
owners = sorted({u['bp'] for u in inv['uses']} | set(R['data_assets']))
for pkg in owners:
    for d in cue_deps(pkg):
        if d in known_imp or d in known_launch:
            continue
        R['leftover_cues'].setdefault(d, []).append(pkg.split('/')[-1])

# 3. CDO of dep-only owners
for u in inv['uses']:
    if u['kind'] == 'make_weapon_vfx' or u['bp'] in R['cdo']:
        continue
    try:
        bp = unreal.load_asset(u['bp'])
        gen = bp.generated_class() if hasattr(bp, 'generated_class') else None
        obj = unreal.get_default_object(gen) if gen else bp
        txt = []
        for name in ('m_vfx_overrides', 'vfx_overrides', 'm_bomb_settings', 'bomb_settings', 'm_laser_weapon_settings',
                     'laser_weapon_settings', 'impact_sound', 'm_launch_settings'):
            try:
                v = obj.get_editor_property(name)
                txt.append('%s=%s' % (name, str(v)[:1500]))
            except Exception:  # noqa: BLE001
                pass
        R['cdo'][u['bp']] = dict(cls=obj.get_class().get_name(), props=txt)
    except Exception as e:  # noqa: BLE001
        R['cdo'][u['bp']] = dict(error=str(e))

json.dump(R, open(ROOT + 'inventory2.json', 'w'), indent=1, default=str)
unreal.log_warning('LR_IMPINV2 done data_assets=%d leftovers=%d' % (len(R['data_assets']), len(R['leftover_cues'])))
