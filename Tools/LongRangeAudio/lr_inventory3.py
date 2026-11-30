"""Long-range rollout, step 1c (read-only): add the launch cues found only through behaviour overrides, wired pins,
lasers and rail snipers (see inventory2.json) to inventory.json, with their waves exported."""
import json
import os
import sys

os.environ['LR_INV_NO_MAIN'] = '1'
sys.path.insert(0, 'D:/UE5Projects/RTS_Survival/Source/Tools/LongRangeAudio')
import lr_inventory as L  # noqa: E402
import unreal  # noqa: E402

EXTRA = {
    'BrummbarBarrage': ['Beh_Aim_BisonBarrage', 'Beh_Aim_BollwerkBarrage', 'Beh_Aim_BrumbarBarrage', 'Beh_Aim_WespeBarrage'],
    'Cue_SmallBarrageImpact': ['Beh_Aim_PZIVBarrage'],
    '6belt_Twin30mm_AA_Cue': ['BP_Beh_AALongerBeltFed'],
    'Cue_SniperBehLaunch': ['BP_Beh_VultureSniperDamage'],
    'Cue_MG_Overloaded': ['Beh_CommanderMgs', 'Beh_SuppressiveShocklineVFX', 'Rus_BXP_MGBunkerOneCamoed'],
    'Cue_OverloadMG_Long': ['Beh_MGOverload_Ger', 'Beh_MGOverload_Soviet'],
    'GunShot_Laser': ['EmbTurret_PanzerJager_Laser', 'EmbTurret_Sdkfz-251_75mm_RadixiteCharged',
                      'Ger_Turret_Puma_OverchargedBeam', 'Ger_Turret_Puma_RadixiteSniper', 'Ger_Turret_PZIII_M_Overcharged'],
    'Cue_Fire50MMLaser': ['Ger_EmbTurret_JagdTiger'],
    'Cue_HandHeltLaser_Fire': ['Ger_Weapon_LaserB14', 'Ger_Weapon_SPEKTR-V'],
    'Cue_Pz38_RailSniper_Launch': ['Ger_Turret_PZ38T_Rail_Sniper', 'Ger_Turret_PZ38T_Rail'],
    'S_FireWeapon_Pak42_APCR_Ambush': ['Ger_EmbTurret_JagdPanzerIV70_Ambush'],
}

inv = json.load(open(L.ROOT + 'inventory.json'))
reg = unreal.AssetRegistryHelpers.get_asset_registry()
# also the cue wired into Ger_EmbTurret_JagdPanzerIV70 (non-ambush): its sound cue dependencies
opt = unreal.AssetRegistryDependencyOptions(include_soft_package_references=True, include_hard_package_references=True,
                                            include_searchable_names=False, include_soft_management_references=False,
                                            include_hard_management_references=False)
for bp in ('/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/JagdPanzerIV70/Ger_EmbTurret_JagdPanzerIV70',
           '/Game/RTS_Survival/Blueprints/Turrets/German/Light/PZ38T_Rail/Ger_Turret_PZ38T_Rail'):
    deps = [str(d) for d in (reg.get_dependencies(bp, opt) or [])]
    inv.setdefault('wired_deps', {})[bp] = [d for d in deps if 'Fire' in d or 'Launch' in d]
    for d in deps:
        nm = d.split('/')[-1]
        if ('Pak42' in nm or 'RailSniper' in nm or 'Fire' in nm) and nm not in EXTRA:
            ads = reg.get_assets_by_package_name(d)
            if ads and str(ads[0].asset_class_path.asset_name) == 'SoundCue':
                EXTRA[nm] = [bp.split('/')[-1]]

cue_filter = unreal.ARFilter(class_paths=[unreal.TopLevelAssetPath('/Script/Engine', 'SoundCue')],
                             package_paths=['/Game'], recursive_paths=True)
by_name = {}
for a in reg.get_assets(cue_filter):
    by_name.setdefault(str(a.asset_name), str(a.package_name))
known = {k.split('.')[-1] for k in inv['cues']}
for nm, users in EXTRA.items():
    if nm in known:
        inv.setdefault('extra_users', {})[nm] = users
        continue
    pkg = by_name.get(nm)
    if not pkg:
        inv.setdefault('errors', []).append('extra cue not found ' + nm)
        continue
    full = pkg + '.' + nm
    d = L.describe_cue(pkg)
    d['extra_users'] = users
    inv['cues'][full] = d
    for u in users:
        inv['uses'].append(dict(bp=u, kind='extra', sound=full, sound_original=full))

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
json.dump(inv, open(L.ROOT + 'inventory.json', 'w'), indent=1, default=str)
unreal.log_warning('LR_INV3 done cues=%d waves=%d' % (len(inv['cues']), len(inv['waves'])))
