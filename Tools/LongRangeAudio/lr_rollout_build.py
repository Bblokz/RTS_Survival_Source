"""Long-range rollout, step 5: build the picked far layers into Content (headless, idempotent).

  $env:LR_STAGE='assets'   # or 'data' (needs the C++ UFarLaunchAudioDataAsset compiled), or 'all'
  UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject -run=pythonscript
      -script=D:/UE5Projects/RTS_Survival/Source/Tools/LongRangeAudio/lr_rollout_build.py -unattended -nullrhi -DisablePlugins=Fab

Reads   Saved/LongRangeAudio/rollout/picks.json   {"picks": {"<id>": {"pick": "A|B|C", "note": ""}}}
        rollout/catalog.json, rollout/out/<id>/metrics.json + <KEY>_v<k>.wav, rollout/class_overrides.json (optional
        {"<id>": "<Class>"}: size class changes the owner asked for)
Writes  /Game/RTS_Survival/Sounds/WeaponSounds/FarLayers/
          Settings/Att_Near_<Class>, Att_Far_<Class>, SC_Far_<Class>    distance model per size class
          <id>/SW_Far_<id>_<k> + S_Far_<id>                              picked variations + far cue (volume = far_gain)
          DA_FarLaunchAudio                                              launch cue -> far cue + class (stage data)
        Saved/LongRangeAudio/rollout/build_report.json
Distance model (same numbers as lr_rollout_render.CLASSES, the previews the owner judged):
  near volume = long-range curve x near fade-out;  far volume = long-range curve x far fade-in;  both LPF by distance.
"""
import json
import os
import sys

import unreal

sys.path.insert(0, 'D:/UE5Projects/RTS_Survival/Source/Tools/LongRangeAudio')
ROOT = 'D:/UE5Projects/RTS_Survival/Saved/LongRangeAudio/rollout/'
FOLDER = os.environ.get('LR_FOLDER', '/Game/RTS_Survival/Sounds/WeaponSounds/FarLayers')
SETTINGS = FOLDER + '/Settings'
STAGE = os.environ.get('LR_STAGE', 'all')
REPORT = {'stage': STAGE, 'errors': [], 'classes': {}, 'cues': {}, 'skipped': []}

# keep in sync with lr_rollout_render.CLASSES (not imported: that module pulls scipy, not in UE python)
# 2026-11-30 owner: every weapon heard 50 % further -> long-range curve distances and LPF radii x RANGE_SCALE;
# the close/far handover (near_out / far_in) stays where it is.
RANGE_SCALE = 1.5


def _scaled(classes):
    for c in classes.values():
        c['att'] = [(round(d * RANGE_SCALE, 1), db) for d, db in c['att']]
        lo, hi, f = c['lpf']
        c['lpf'] = (lo * RANGE_SCALE, hi * RANGE_SCALE, f)
    return classes


CLASSES = {
    'SmallArms': dict(near_out=(2500, 6000), far_in=(2000, 5000),
                      att=[(15, 0), (30, -1.5), (50, -3.5), (80, -7), (120, -11), (170, -16), (220, -24), (260, -60)],
                      lpf=(3000, 25000, 4000), nonspatial=True, far_voices=12),
    'SmallCaliber': dict(near_out=(3000, 7000), far_in=(2500, 6000),
                         att=[(20, 0), (40, -1.5), (70, -4), (120, -8), (200, -14), (280, -22), (330, -60)],
                         lpf=(4000, 32000, 3000), nonspatial=False, far_voices=8),
    'Medium': dict(near_out=(4000, 9000), far_in=(3000, 7000),
                   att=[(40, 0), (80, -2.5), (150, -6), (250, -11), (380, -18), (480, -60)],
                   lpf=(6000, 45000, 2200), nonspatial=False, far_voices=8),
    'Heavy': dict(near_out=(4000, 9000), far_in=(3000, 7000),
                  att=[(60, 0), (120, -2.5), (200, -5.5), (320, -10), (480, -17), (620, -60)],
                  lpf=(8000, 60000, 2000), nonspatial=False, far_voices=8),
    'SuperHeavy': dict(near_out=(5000, 11000), far_in=(4000, 9000),
                       att=[(80, 0), (150, -2), (250, -5), (400, -9), (600, -16), (800, -60)],
                       lpf=(10000, 80000, 1800), nonspatial=False, far_voices=6),
}
CLASSES = _scaled(CLASSES)
CLASS_ENUM = {'SmallArms': 'SMALL_ARMS', 'SmallCaliber': 'SMALL_CALIBER', 'Medium': 'MEDIUM', 'Heavy': 'HEAVY',
              'SuperHeavy': 'SUPER_HEAVY'}


def log(msg):
    unreal.log_warning('LR_ROLLOUT ' + msg)


def bridge(category, action, **params):
    raw = unreal.UECPScriptBridge.dispatch(category, action, json.dumps(params))
    data = json.loads(raw, strict=False)
    if isinstance(data, dict) and (data.get('ok') is False or data.get('success') is False or data.get('error')):
        raise RuntimeError('%s -> %s' % (action, raw[:600]))
    return data


def ensure_dir(path):
    if not unreal.EditorAssetLibrary.does_directory_exist(path):
        unreal.EditorAssetLibrary.make_directory(path)


# ----------------------------------------------------------------------------------------- distance model
def long_range_db(cls, d_m):
    keys = CLASSES[cls]['att']
    if d_m <= keys[0][0]:
        return 0.0
    if d_m >= keys[-1][0]:
        return -96.0
    for (x0, y0), (x1, y1) in zip(keys[:-1], keys[1:]):
        if x0 <= d_m <= x1:
            return y0 + (y1 - y0) * (d_m - x0) / (x1 - x0)
    return -96.0


def fade(d_cm, a, b, rising):
    t = min(1.0, max(0.0, (d_cm - a) / max(1.0, b - a)))
    return t if rising else 1.0 - t


def curve_keys(cls, layer):
    """(distance_cm, linear volume) samples of the layer's volume; sampled densely enough that UE's linear
    interpolation between keys follows the dB curve."""
    c = CLASSES[cls]
    end_cm = c['att'][-1][0] * 100.0
    pts = sorted({0.0, end_cm, *[k[0] * 100.0 for k in c['att']], *c['near_out'], *c['far_in'],
                  *[end_cm * i / 60.0 for i in range(61)]})
    out = []
    for d in pts:
        g = 10 ** (long_range_db(cls, d / 100.0) / 20.0) if d < end_cm else 0.0
        g *= fade(d, *c['near_out'], rising=False) if layer == 'near' else fade(d, *c['far_in'], rising=True)
        out.append((d, g))
    if layer == 'near':  # nothing after the near layer has faded out: shorten the falloff to it
        last = max(i for i, (_, g) in enumerate(out) if g > 1e-4)
        out = out[:min(len(out), last + 2)]
    return out


def build_attenuation(cls, layer):
    name = 'Att_%s_%s' % ('Near' if layer == 'near' else 'Far', cls)
    path = SETTINGS + '/' + name
    asset = unreal.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else \
        unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, SETTINGS, unreal.SoundAttenuation, None)
    keys = curve_keys(cls, layer)
    falloff = keys[-1][0]
    st = asset.get_editor_property('attenuation')
    st.set_editor_property('attenuate', True)
    st.set_editor_property('distance_algorithm', unreal.AttenuationDistanceModel.CUSTOM)
    st.set_editor_property('attenuation_shape', unreal.AttenuationShape.SPHERE)
    st.set_editor_property('attenuation_shape_extents', unreal.Vector(0.0, 0, 0))
    st.set_editor_property('falloff_distance', falloff)
    curve = unreal.RuntimeFloatCurve()
    curve.import_text('(EditorCurveData=(Keys=(%s)))' % ','.join(
        '(Time=%.5f,Value=%.5f)' % (d / falloff, g) for d, g in keys))
    st.set_editor_property('custom_attenuation_curve', curve)
    lo, hi, f_max = CLASSES[cls]['lpf']
    st.set_editor_property('attenuate_with_lpf', True)
    st.set_editor_property('lpf_radius_min', float(lo))
    st.set_editor_property('lpf_radius_max', float(hi))
    st.set_editor_property('lpf_frequency_at_min', 20000.0)
    st.set_editor_property('lpf_frequency_at_max', float(f_max))
    st.set_editor_property('spatialize', True)
    if CLASSES[cls]['nonspatial']:
        # small arms were non-spatialised; keep that up close, let off-screen fights come from a direction
        st.set_editor_property('non_spatialized_radius_start', 3000.0)
        st.set_editor_property('non_spatialized_radius_end', 1500.0)
    asset.set_editor_property('attenuation', st)
    unreal.EditorAssetLibrary.save_loaded_asset(asset, False)
    return asset


def build_concurrency(cls):
    name = 'SC_Far_' + cls
    path = SETTINGS + '/' + name
    asset = unreal.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else \
        unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, SETTINGS, unreal.SoundConcurrency, None)
    s = asset.get_editor_property('concurrency')
    s.set_editor_property('max_count', CLASSES[cls]['far_voices'])
    s.set_editor_property('resolution_rule', unreal.MaxConcurrentResolutionRule.STOP_FARTHEST_THEN_OLDEST)
    asset.set_editor_property('concurrency', s)
    unreal.EditorAssetLibrary.save_loaded_asset(asset, False)
    return asset


# --------------------------------------------------------------------------------------------- far cues
def import_variations(cid, key, n):
    folder = '%s/%s' % (FOLDER, cid)
    ensure_dir(folder)
    tasks, paths = [], []
    for k in range(1, n + 1):
        t = unreal.AssetImportTask()
        t.set_editor_property('filename', ROOT + 'out/%s/%s_v%d.wav' % (cid, key, k))
        t.set_editor_property('destination_path', folder)
        t.set_editor_property('destination_name', 'SW_Far_%s_%d' % (cid, k))
        t.set_editor_property('automated', True)
        t.set_editor_property('replace_existing', True)
        t.set_editor_property('save', True)
        tasks.append(t)
        paths.append('%s/SW_Far_%s_%d' % (folder, cid, k))
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    # stale variations from an earlier pick with more variations
    k = n + 1
    while unreal.EditorAssetLibrary.does_asset_exist('%s/SW_Far_%s_%d' % (folder, cid, k)):
        unreal.EditorAssetLibrary.delete_asset('%s/SW_Far_%s_%d' % (folder, cid, k))
        k += 1
    return paths


WEAPON_CLASS = '/Game/RTS_Survival/Sounds/Settings/SoundClasses/RTS_SClass_Weapons'


def near_sound_class(cue):
    """The close-up cue's class; 31 launch cues have none, their far layer still belongs on the weapons slider."""
    sc = cue.get_editor_property('sound_class_object') if cue else None
    return sc or unreal.load_asset(WEAPON_CLASS)


def build_far_cue(entry, key, metrics):
    cid = entry['id']
    opt = metrics['options'][key]
    waves = import_variations(cid, key, opt['variants'])
    cue_path = '%s/%s/S_Far_%s' % (FOLDER, cid, cid)
    spec = dict(asset_path=cue_path, waves=waves,
                nodes=[{'id': 'random', 'type': 'Random', 'props': {'bRandomizeWithoutReplacement': True}}],
                connections=[{'from': 'wave_%d' % i, 'to': 'random'} for i in range(len(waves))],
                output='random')
    bridge('audio', 'build_sound_cue_from_spec', **spec)
    cue = unreal.load_asset(cue_path)
    cue.set_editor_property('volume_multiplier', float(opt['far_gain']))
    near = unreal.load_asset(entry['cue'].split('.')[0])
    sc = near_sound_class(near)
    if sc:
        cue.set_editor_property('sound_class_object', sc)
    unreal.EditorAssetLibrary.save_loaded_asset(cue, False)
    REPORT['cues'][cid] = dict(pick=key, name=opt.get('name'), far_cue=cue_path, waves=len(waves),
                               volume=round(opt['far_gain'], 3), sound_class=sc.get_name() if sc else None)
    return cue


# ------------------------------------------------------------------------------------------- data asset
def build_data_asset(far_cues, classes_of):
    path = FOLDER + '/DA_FarLaunchAudio'
    cls_obj = unreal.FarLaunchAudioDataAsset
    asset = unreal.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else \
        unreal.AssetToolsHelpers.get_asset_tools().create_asset('DA_FarLaunchAudio', FOLDER, cls_obj,
                                                                unreal.DataAssetFactory())
    layers = unreal.Map(unreal.SoundBase, unreal.FarLaunchSound)
    for cue_path, far in far_cues.items():
        near = unreal.load_asset(cue_path.split('.')[0])
        entry = unreal.FarLaunchSound()
        entry.set_editor_property('far_sound', far)
        entry.set_editor_property('size_class', getattr(unreal.FarLaunchSizeClass, CLASS_ENUM[classes_of[cue_path]]))
        layers[near] = entry
    asset.set_editor_property('far_layers_by_launch_sound', layers)
    sizes = unreal.Map(unreal.FarLaunchSizeClass, unreal.FarLaunchSizeClassAudio)
    for cls in CLASSES:
        a = unreal.FarLaunchSizeClassAudio()
        a.set_editor_property('near_attenuation', unreal.load_asset(SETTINGS + '/Att_Near_' + cls))
        a.set_editor_property('far_attenuation', unreal.load_asset(SETTINGS + '/Att_Far_' + cls))
        a.set_editor_property('far_concurrency', unreal.load_asset(SETTINGS + '/SC_Far_' + cls))
        sizes[getattr(unreal.FarLaunchSizeClass, CLASS_ENUM[cls])] = a
    asset.set_editor_property('size_classes', sizes)
    unreal.EditorAssetLibrary.save_loaded_asset(asset, False)
    REPORT['data_asset'] = dict(path=path, layers=len(layers), classes=len(sizes))


def run():
    picks = json.load(open(os.environ.get('LR_PICKS', ROOT + 'picks.json')))['picks']
    catalog = {e['id']: e for e in json.load(open(ROOT + 'catalog.json'))}
    overrides = json.load(open(ROOT + 'class_overrides.json')) if os.path.isfile(ROOT + 'class_overrides.json') else {}
    ensure_dir(SETTINGS)
    if STAGE in ('assets', 'all'):
        for cls in CLASSES:
            build_attenuation(cls, 'near')
            build_attenuation(cls, 'far')
            build_concurrency(cls)
            REPORT['classes'][cls] = 'ok'
    far_cues, classes_of = {}, {}
    for cid, entry in catalog.items():
        p = (picks.get(cid) or {}).get('pick')
        if not p:
            REPORT['skipped'].append(cid)
            continue
        try:
            metrics = json.load(open(ROOT + 'out/%s/metrics.json' % cid))
            cls = overrides.get(cid, metrics['cls'])
            if STAGE in ('assets', 'all'):
                build_far_cue(entry, p, metrics)
            far_cues[entry['cue']] = unreal.load_asset('%s/%s/S_Far_%s' % (FOLDER, cid, cid))
            classes_of[entry['cue']] = cls
        except Exception as e:  # noqa: BLE001
            REPORT['errors'].append('%s: %s' % (cid, e))
        log('%s -> %s' % (cid, p))
    if STAGE in ('data', 'all'):
        build_data_asset({k: v for k, v in far_cues.items() if v is not None}, classes_of)


try:
    run()
except Exception as e:  # noqa: BLE001
    REPORT['errors'].append('fatal: %s' % e)
json.dump(REPORT, open(os.environ.get('LR_REPORT', ROOT + 'build_report.json'), 'w'), indent=1, default=str)
log('done cues=%d skipped=%d errors=%d' % (len(REPORT['cues']), len(REPORT['skipped']), len(REPORT['errors'])))
