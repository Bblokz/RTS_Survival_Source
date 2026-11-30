"""Long-range IMPACT rollout, step 1c (read-only): add impact cues the cross-check (inventory2.json) found outside
"Make Weapon VFX" nodes - bomb component impacts and behaviour impact overrides - with their waves exported."""
import json
import os
import sys

os.environ['LR_INV_NO_MAIN'] = '1'
sys.path.insert(0, 'D:/UE5Projects/RTS_Survival/Source/Tools/LongRangeAudio')
import lr_inventory as L  # noqa: E402
import unreal  # noqa: E402

ROOT = 'D:/UE5Projects/RTS_Survival/Saved/LongRangeAudio/rollout_impacts/'
L.SRC = ROOT + 'src/'
EXTRA = {
    'MediumBomb_MetalImpact': ['Ger_Aircraft_StukaJu87', 'Ger_Aircraft_ME4', 'Ger_Aircraft_ME5_Airbrone'],
    'Cue_MediumBomb_SandImpact': ['Ger_Aircraft_StukaJu87', 'Ger_Aircraft_ME4', 'Ger_Aircraft_ME5_Airbrone'],
    'Cue_MediumBomb_StoneImpact': ['Ger_Aircraft_StukaJu87', 'Ger_Aircraft_ME4', 'Ger_Aircraft_ME5_Airbrone'],
    'S_ShrapnelExplDefault': ['Beh_WeaponVFX_ShrapnellRounds'],
    'S_ShrapnelExplStone': ['Beh_WeaponVFX_ShrapnellRounds'],
    'S_ShrapnellExpl_Metal': ['Beh_WeaponVFX_ShrapnellRounds'],
}
inv = json.load(open(ROOT + 'inventory.json'))
reg = unreal.AssetRegistryHelpers.get_asset_registry()
by_name = {}
for a in reg.get_assets(unreal.ARFilter(class_paths=[unreal.TopLevelAssetPath('/Script/Engine', 'SoundCue')],
                                        package_paths=['/Game'], recursive_paths=True)):
    by_name.setdefault(str(a.asset_name), str(a.package_name))
known = {k.split('.')[-1] for k in inv['cues']}
for nm, users in EXTRA.items():
    pkg = by_name.get(nm)
    if not pkg:
        inv['errors'].append('extra cue not found ' + nm)
        continue
    full = pkg + '.' + nm
    if nm not in known:
        inv['cues'][full] = L.describe_cue(pkg)
    for u in users:
        inv['uses'].append(dict(bp=u, kind='extra', role='extra', surface=None, sound=full, attenuation=None))
names = {v.get('file', '')[:-4]: k for k, v in inv['waves'].items() if v.get('file')}
for cue, d in inv['cues'].items():
    for p in d.get('players', []):
        wp = p['wave']
        if wp in inv['waves']:
            continue
        nm = p['name']
        if nm in names and names[nm] != wp:
            nm = nm + '__' + str(abs(hash(wp)) % 10000)
        names[nm] = wp
        try:
            f = L.export_wave(wp, nm)
            w = unreal.load_asset(wp)
            inv['waves'][wp] = dict(file=nm + '.wav' if f else None, duration=L.prop(w, 'duration'),
                                    channels=L.prop(w, 'num_channels'), rate=L.prop(w, 'sample_rate'))
        except Exception as e:  # noqa: BLE001
            inv['waves'][wp] = dict(error=str(e))
json.dump(inv, open(ROOT + 'inventory.json', 'w'), indent=1, default=str)
unreal.log_warning('LR_IMPINV3 done cues=%d waves=%d' % (len(inv['cues']), len(inv['waves'])))
