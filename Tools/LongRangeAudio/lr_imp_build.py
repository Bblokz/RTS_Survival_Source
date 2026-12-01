"""Long-range IMPACT rollout, step 5: build the far impact layers into Content (headless, idempotent).

  $env:LR_STAGE='assets'   # or 'data' (needs the C++ impact properties compiled), 'settings' (attenuations,
                           # concurrency, far cue sound classes; no wave import), or 'all'
  UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject -run=pythonscript
      -script=D:/UE5Projects/RTS_Survival/Source/Tools/LongRangeAudio/lr_imp_build.py -unattended -nullrhi -DisablePlugins=Fab

Reads   Saved/LongRangeAudio/rollout_impacts/catalog.json, specs/<id>.json, out/<id>/metrics.json + A_v<k>.wav,
        classes.json (distance classes, written by lr_imp_render.py --classes from the launch classes)
Writes  /Game/RTS_Survival/Sounds/WeaponSounds/FarLayers/Impacts/
          Settings/Att_ImpactNear_<Class>, Att_ImpactFar_<Class>, SC_FarImpact_<Class>
          <id>/SW_FarImp_<id>_<k> + S_FarImp_<id>     far variations + far cue (volume = far_gain, weapons class)
        DA_FarLaunchAudio (stage data): ONLY FarLayersByImpactSound, ImpactSizeClasses and
          ImpactAttenuationsWithoutFarLayer; the launch entries are left as they are.
        Saved/LongRangeAudio/rollout_impacts/build_report.json
Distance model: near volume = long-range curve x near fade-out; far volume = long-range curve x far fade-in; LPF.
"""
import json
import os

import unreal

ROOT = 'D:/UE5Projects/RTS_Survival/Saved/LongRangeAudio/rollout_impacts/'
FAR_LAYERS = '/Game/RTS_Survival/Sounds/WeaponSounds/FarLayers'
FOLDER = FAR_LAYERS + '/Impacts'
SETTINGS = FOLDER + '/Settings'
STAGE = os.environ.get('LR_STAGE', 'all')
REPORT = {'stage': STAGE, 'errors': [], 'classes': {}, 'cues': {}, 'aliases': {}}
CLASSES = json.load(open(ROOT + 'classes.json'))['classes']
FAR_VOICES = {'SmallCaliber': 8, 'Medium': 8, 'Heavy': 8, 'SuperHeavy': 6}
CLASS_ENUM = {'SmallCaliber': 'SMALL_CALIBER', 'Medium': 'MEDIUM', 'Heavy': 'HEAVY', 'SuperHeavy': 'SUPER_HEAVY'}
WEAPON_CLASS = '/Game/RTS_Survival/Sounds/Settings/SoundClasses/RTS_SClass_Weapons'
# 2026-11-30 mix bus: Medium and bigger impacts go to the heavy weapons class (its submix ducks the other SFX)
HEAVY_CLASS = '/Game/RTS_Survival/Sounds/Settings/SoundClasses/RTS_SClass_Weapons_Heavy'
# mild listener focus, same as the launch and shared weapon attenuations (sounds behind the camera a little softer)
FOCUS = dict(focus_azimuth=60.0, non_focus_azimuth=120.0, non_focus_volume_attenuation=0.8)
# weapons with these impact attenuations are small arms: never an impact far layer (shared cues: rifles on stone)
SMALL_ARMS_ATT = ['/Game/RTS_Survival/Sounds/Settings/SmallArms/Att_SmallArms_WeaponImpact',
                  '/Game/RTS_Survival/Sounds/Settings/SmallArms/Att_SmallArms_WeaponImpactShock']


def log(msg):
    unreal.log_warning('LR_IMPBUILD ' + msg)


def bridge(category, action, **params):
    raw = unreal.UECPScriptBridge.dispatch(category, action, json.dumps(params))
    data = json.loads(raw, strict=False)
    if isinstance(data, dict) and (data.get('ok') is False or data.get('success') is False or data.get('error')):
        raise RuntimeError('%s -> %s' % (action, raw[:600]))
    return data


def ensure_dir(path):
    if not unreal.EditorAssetLibrary.does_directory_exist(path):
        unreal.EditorAssetLibrary.make_directory(path)


def load_or_create(name, folder, cls, factory=None):
    path = folder + '/' + name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        return unreal.load_asset(path)
    return unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, cls, factory)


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
    c = CLASSES[cls]
    end_cm = c['att'][-1][0] * 100.0
    pts = sorted({0.0, end_cm, *[k[0] * 100.0 for k in c['att']], *c['near_out'], *c['far_in'],
                  *[end_cm * i / 60.0 for i in range(61)]})
    out = []
    for d in pts:
        g = 10 ** (long_range_db(cls, d / 100.0) / 20.0) if d < end_cm else 0.0
        g *= fade(d, *c['near_out'], rising=False) if layer == 'near' else fade(d, *c['far_in'], rising=True)
        out.append((d, g))
    if layer == 'near':
        last = max(i for i, (_, g) in enumerate(out) if g > 1e-4)
        out = out[:min(len(out), last + 2)]
    return out


def build_attenuation(cls, layer):
    name = 'Att_Impact%s_%s' % ('Near' if layer == 'near' else 'Far', cls)
    asset = load_or_create(name, SETTINGS, unreal.SoundAttenuation)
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
    st.set_editor_property('enable_listener_focus', True)
    for k, v in FOCUS.items():
        st.set_editor_property(k, v)
    asset.set_editor_property('attenuation', st)
    unreal.EditorAssetLibrary.save_loaded_asset(asset, False)
    return asset


def build_concurrency(cls):
    asset = load_or_create('SC_FarImpact_' + cls, SETTINGS, unreal.SoundConcurrency)
    s = asset.get_editor_property('concurrency')
    s.set_editor_property('max_count', FAR_VOICES[cls])
    s.set_editor_property('resolution_rule', unreal.MaxConcurrentResolutionRule.STOP_FARTHEST_THEN_OLDEST)
    asset.set_editor_property('concurrency', s)
    unreal.EditorAssetLibrary.save_loaded_asset(asset, False)
    return asset


# --------------------------------------------------------------------------------------------- far cues
def import_variations(cid, n):
    folder = '%s/%s' % (FOLDER, cid)
    ensure_dir(folder)
    tasks, paths = [], []
    for k in range(1, n + 1):
        t = unreal.AssetImportTask()
        t.set_editor_property('filename', ROOT + 'out/%s/A_v%d.wav' % (cid, k))
        t.set_editor_property('destination_path', folder)
        t.set_editor_property('destination_name', 'SW_FarImp_%s_%d' % (cid, k))
        t.set_editor_property('automated', True)
        t.set_editor_property('replace_existing', True)
        t.set_editor_property('save', True)
        tasks.append(t)
        paths.append('%s/SW_FarImp_%s_%d' % (folder, cid, k))
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    return paths


def build_far_cue(entry, metrics):
    cid = entry['id']
    opt = metrics['options']['A']
    waves = import_variations(cid, opt['variants'])
    cue_path = '%s/%s/S_FarImp_%s' % (FOLDER, cid, cid)
    spec = dict(asset_path=cue_path, waves=waves,
                nodes=[{'id': 'random', 'type': 'Random', 'props': {'bRandomizeWithoutReplacement': True}}],
                connections=[{'from': 'wave_%d' % i, 'to': 'random'} for i in range(len(waves))],
                output='random')
    bridge('audio', 'build_sound_cue_from_spec', **spec)
    cue = unreal.load_asset(cue_path)
    cue.set_editor_property('volume_multiplier', float(opt['far_gain']))
    sc = set_far_cue_class(entry, cue)
    REPORT['cues'][cid] = dict(far_cue=cue_path, waves=len(waves), volume=round(opt['far_gain'], 3),
                               cls=entry['cls'], sound_class=sc.get_name() if sc else None)


def set_far_cue_class(entry, cue):
    """Medium and bigger: the heavy weapons class; small calibre: the close-up cue's class (weapons when it has none)."""
    sc = unreal.load_asset(HEAVY_CLASS) if entry['cls'] != 'SmallCaliber' else None
    if sc is None:
        near = unreal.load_asset(entry['cue'].split('.')[0])
        sc = (near.get_editor_property('sound_class_object') if near else None) or unreal.load_asset(WEAPON_CLASS)
    cue.set_editor_property('sound_class_object', sc)
    unreal.EditorAssetLibrary.save_loaded_asset(cue, False)
    return sc


# ------------------------------------------------------------------------------------------- data asset
def build_data_asset(far_of_cue):
    asset = unreal.load_asset(FAR_LAYERS + '/DA_FarLaunchAudio')
    if asset is None:
        raise RuntimeError('DA_FarLaunchAudio missing (launch rollout builds it)')
    launch_before = len(asset.get_editor_property('far_layers_by_launch_sound'))
    layers = unreal.Map(unreal.SoundBase, unreal.FarLaunchSound)
    for cue_path, (far, cls) in far_of_cue.items():
        near = unreal.load_asset(cue_path.split('.')[0])
        e = unreal.FarLaunchSound()
        e.set_editor_property('far_sound', far)
        e.set_editor_property('size_class', getattr(unreal.FarLaunchSizeClass, CLASS_ENUM[cls]))
        layers[near] = e
    asset.set_editor_property('far_layers_by_impact_sound', layers)
    sizes = unreal.Map(unreal.FarLaunchSizeClass, unreal.FarLaunchSizeClassAudio)
    for cls in CLASSES:
        a = unreal.FarLaunchSizeClassAudio()
        a.set_editor_property('near_attenuation', unreal.load_asset(SETTINGS + '/Att_ImpactNear_' + cls))
        a.set_editor_property('far_attenuation', unreal.load_asset(SETTINGS + '/Att_ImpactFar_' + cls))
        a.set_editor_property('far_concurrency', unreal.load_asset(SETTINGS + '/SC_FarImpact_' + cls))
        sizes[getattr(unreal.FarLaunchSizeClass, CLASS_ENUM[cls])] = a
    asset.set_editor_property('impact_size_classes', sizes)
    excl = unreal.Set(unreal.SoundAttenuation)
    for p in SMALL_ARMS_ATT:
        a = unreal.load_asset(p)
        if a is None:
            REPORT['errors'].append('small arms attenuation missing ' + p)
            continue
        excl.add(a)
    asset.set_editor_property('impact_attenuations_without_far_layer', excl)
    ok = unreal.EditorAssetLibrary.save_loaded_asset(asset, False)
    if not ok:
        REPORT['errors'].append('DA_FarLaunchAudio NOT saved (file held by another process / editor? error 32)')
    REPORT['data_asset'] = dict(saved=ok, impact_layers=len(layers), impact_classes=len(sizes), excluded=len(excl),
                                launch_layers_before=launch_before,
                                launch_layers_after=len(asset.get_editor_property('far_layers_by_launch_sound')))


def run():
    catalog = {e['id']: e for e in json.load(open(ROOT + 'catalog.json'))}
    ensure_dir(FOLDER)
    ensure_dir(SETTINGS)
    if STAGE in ('assets', 'all', 'settings'):
        for cls in CLASSES:
            build_attenuation(cls, 'near')
            build_attenuation(cls, 'far')
            build_concurrency(cls)
            REPORT['classes'][cls] = 'ok'
    far_of_cue = {}
    aliases = {}
    for cid, entry in catalog.items():
        spec = json.load(open(ROOT + 'specs/%s.json' % cid))
        if spec.get('same_as'):
            aliases[cid] = spec['same_as']
            continue
        try:
            if STAGE in ('assets', 'all'):
                build_far_cue(entry, json.load(open(ROOT + 'out/%s/metrics.json' % cid)))
            far = unreal.load_asset('%s/%s/S_FarImp_%s' % (FOLDER, cid, cid))
            if STAGE == 'settings' and far is not None:
                REPORT['cues'][cid] = dict(sound_class=set_far_cue_class(entry, far).get_name())
            if far is None:
                raise RuntimeError('far cue missing')
            far_of_cue[entry['cue']] = (far, entry['cls'])
        except Exception as e:  # noqa: BLE001
            REPORT['errors'].append('%s: %s' % (cid, e))
        log(cid)
    for cid, target in aliases.items():
        src = catalog[target]['cue']
        if src in far_of_cue:
            far_of_cue[catalog[cid]['cue']] = (far_of_cue[src][0], catalog[cid]['cls'])
            REPORT['aliases'][cid] = target
    if STAGE in ('data', 'all'):
        build_data_asset(far_of_cue)


try:
    run()
except Exception as e:  # noqa: BLE001
    REPORT['errors'].append('fatal: %s' % e)
json.dump(REPORT, open(os.environ.get('LR_REPORT', ROOT + 'build_report.json'), 'w'), indent=1, default=str)
log('done cues=%d aliases=%d errors=%d' % (len(REPORT['cues']), len(REPORT['aliases']), len(REPORT['errors'])))
