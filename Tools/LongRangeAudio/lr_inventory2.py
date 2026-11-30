"""Long-range rollout, step 1b (read-only): sound cues referenced by the Blueprints lr_inventory.py could not read
(no Make Weapon VFX node: behaviour overrides, attached rockets, lasers, bombers, hull weapons), plus every launch-sound
cue's referencers. Result: Saved/LongRangeAudio/rollout/inventory2.json
"""
import json

import unreal

ROOT = 'D:/UE5Projects/RTS_Survival/Saved/LongRangeAudio/rollout/'
inv = json.load(open(ROOT + 'inventory.json'))
reg = unreal.AssetRegistryHelpers.get_asset_registry()
opt = unreal.AssetRegistryDependencyOptions(include_soft_package_references=True, include_hard_package_references=True,
                                            include_searchable_names=False, include_soft_management_references=False,
                                            include_hard_management_references=False)
known = {c.split('.')[0] for c in inv['cues']}
R = {'none_found': {}, 'cue_classes': {}}


def cls_of(pkg):
    ad = reg.get_assets_by_package_name(pkg)
    return str(ad[0].asset_class_path.asset_name) if ad else None


for u in inv['uses']:
    if u['kind'] != 'none_found':
        continue
    deps = reg.get_dependencies(u['bp'], opt) or []
    cues = []
    for d in deps:
        d = str(d)
        if not d.startswith('/Game'):
            continue
        c = cls_of(d)
        if c in ('SoundCue', 'SoundWave', 'MetaSoundSource'):
            cues.append(dict(pkg=d, cls=c, known=d in known))
    R['none_found'][u['bp']] = cues
json.dump(R, open(ROOT + 'inventory2.json', 'w'), indent=1)
unreal.log_warning('LR_INV2 done %d' % len(R['none_found']))
