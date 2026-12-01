"""Writes Calibre Loudness data (group, measured shot level, default calibre) into DA_FarLaunchAudio launch entries.

Needs the C++ fields of FFarLaunchSound (LoudnessGroup, MeasuredShotLevelDb, DefaultCalibreMm, LevelOffsetDb).
Run with NO editor holding the asset open:
  UnrealEditor-Cmd.exe RTS_Survival.uproject -run=pythonscript -script=<this> -unattended -nullrhi -DisablePlugins=Fab
Inputs: Saved/LongRangeAudio/loudness/analysis.json (lr_loudness_analyze.py) + cues.json (lr_loudness_dump.py).
After replacing a launch sound: rerun lr_loudness_dump.py, lr_loudness_analyze.py, then this. LevelOffsetDb (hand tweak)
is kept. Env LR_LOUD_DRY=1 only reports.
"""
import json
import os

import unreal

R = 'D:/UE5Projects/RTS_Survival/Saved/LongRangeAudio/loudness/'
DA = '/Game/RTS_Survival/Sounds/WeaponSounds/FarLayers/DA_FarLaunchAudio'

# Under 20 mm or infantry: keep their own level.
EXCLUDED = {'12_7BAMG', 'SniperBehLaunch', 'RifleGrenade'}
# Not really cannons: evened out, no calibre curve (owner 2026-12-01).
NON_CANNON = {'PanzerFaust', 'PanzeSchrek', 'SmallBarrageImpact', 'GunShot_Laser', 'PzIII_J_RadixiteCannon',
              'Pz38_RailSniper_Launch', 'HeavyRailgun_Fire', 'SmallMissile_Launch', 'PzIII_J_RocketRack_Launch',
              'SmallRocketLaunch', 'PzII_F_RadixiteAutocannon', '50MMLaser', '50MMRail_2', '50MMRail_Launch'}
# Cannons that fire bursts: -1 dB (owner 2026-12-01).
AUTOCANNON = {'20MM_Auto', 'PzIII_AA_Drilling', 'PzII_Luchs_Flak', 'Flakvierling_Volley_Recorded', 'PZII_FireCannon',
              'KwK38_Luchs', 'Sdkfz140_AA_Triple', 'WeaponFire_Flak20mm', '6belt_Twin30mm_AA', 'Twin30mm_3xBurst',
              '37MMAuto', '35mmAutoCannon', 'NS_37', 'Flak37_Recorded', 'PzIII_AA_Twin_Recorded37', 'Bk50mm3xBurst',
              'PzIII_Flak41_Recorded', 'SovietAA_6Shots'}
# Fallback calibres where the label gave none or a wrong one (the firing weapon's calibre wins in game).
CALIBRE_FIX = {'E75_Donnerschlag': 105.0, 'RailWayArtillery': 280.0, 'SovietAA_6Shots': 37.0, 'MortarLaunch': 50.0,
               '37MMAuto': 37.0}


def log(msg):
    unreal.log_warning('LR_LOUD_DATA ' + msg)


def group_of(cid, cls):
    E = unreal.LaunchLoudnessGroup
    if cls == 'SmallArms' or cid in EXCLUDED:
        return E.NONE, 'none'
    if cid in NON_CANNON:
        return E.NON_CANNON, 'noncannon'
    if cid in AUTOCANNON:
        return E.AUTOCANNON, 'autocannon'
    return E.CANNON, 'cannon'


def main():
    dry = os.environ.get('LR_LOUD_DRY') == '1'
    an = json.load(open(R + 'analysis.json'))
    cues = json.load(open(R + 'cues.json'))
    da = unreal.load_asset(DA)
    layers = da.get_editor_property('far_layers_by_launch_sound')
    by_path = {}
    for k in layers.keys():
        if k is not None:
            by_path[k.get_path_name()] = k
    report, new_map = [], unreal.Map(unreal.SoundBase, unreal.FarLaunchSound)
    done = set()
    for cid, a in an.items():
        path = cues[cid]['cue']
        key = by_path.get(path)
        if key is None:
            report.append(dict(id=cid, error='no DA entry for ' + path))
            continue
        grp, gname = group_of(cid, a['cls'])
        cal = CALIBRE_FIX.get(cid, a['calibre'] or 0.0)
        entry = layers[key]
        entry.set_editor_property('loudness_group', grp)
        entry.set_editor_property('measured_shot_level_db', float(a['shot_db']))
        entry.set_editor_property('default_calibre_mm', float(cal))
        layers[key] = entry
        done.add(path)
        report.append(dict(id=cid, group=gname, measured=a['shot_db'], calibre=cal))
    for k in list(layers.keys()):
        new_map[k] = layers[k]
    if not dry:
        da.set_editor_property('far_layers_by_launch_sound', new_map)
        ok = unreal.EditorAssetLibrary.save_loaded_asset(da, only_if_is_dirty=False)
        log('saved=%s entries=%d' % (ok, len(done)))
    # read back
    back = unreal.load_asset(DA).get_editor_property('far_layers_by_launch_sound')
    n_set = sum(1 for k in back.keys() if back[k].get_editor_property('loudness_group') != unreal.LaunchLoudnessGroup.NONE)
    log('launch entries %d, with a loudness group %d' % (len(back), n_set))
    json.dump(dict(report=report, launch_entries=len(back), grouped=n_set, dry=dry),
              open(R + 'data_report.json', 'w'), indent=1)


main()
