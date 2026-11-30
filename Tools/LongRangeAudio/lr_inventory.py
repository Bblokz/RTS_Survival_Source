"""Long-range rollout, step 1 (read-only for Content): inventory every weapon launch sound + export its waves.

Headless:
  UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject -run=pythonscript
      -script=D:/UE5Projects/RTS_Survival/Source/Tools/LongRangeAudio/lr_inventory.py -unattended -nullrhi -DisablePlugins=Fab
Finds every Blueprint whose package mentions LaunchSound, reads each "Make Weapon VFX" node in every graph
(LaunchSound / LaunchAttenuation / LaunchConcurrency) and BehWeaponOverwriteVFX-style CDO overrides, then walks each
distinct launch cue's graph (crossfade bands, randoms, modulators, mixers, wave players) and exports every wave the cue
can play to Saved/LongRangeAudio/rollout/src/<WaveName>.wav.
Result: Saved/LongRangeAudio/rollout/inventory.json
"""
import json
import os
import time

import unreal

ROOT = 'D:/UE5Projects/RTS_Survival/Saved/LongRangeAudio/rollout/'
SRC = ROOT + 'src/'
CONTENT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir())
LR = '/Game/RTS_Survival/Sounds/WeaponSounds/LongRangeDemo/'
# demo cues -> the original cue they replaced (inventory is about the game's real launch sounds)
DEMO_ORIGINAL = {
    'S_LR_Tiger88': 'S_FireWeapon_Flak88', 'S_LR_T34_76': 'S_FireWeapon_MediumGeneral',
    'S_LR_TankMG': 'S_FireWeapon_PumaMG', 'S_LR_Kar98': 'S_FireWeapon_Kar',
    'S_LR_MP40': 'S_FireWeapon_MP40_Single', 'S_LR_PzII_20mm': 'S_FireWeapon_20MM_Auto',
}
R = {'errors': [], 'uses': [], 'cues': {}, 'waves': {}, 't0': time.time()}


def bridge(action, **p):
    d = json.loads(unreal.UECPScriptBridge.dispatch('blueprint', action, json.dumps(p)), strict=False)
    return d


def package_file(pkg):
    return os.path.join(CONTENT, pkg[len('/Game/'):] + '.uasset')


def candidate_blueprints():
    reg = unreal.AssetRegistryHelpers.get_asset_registry()
    flt = unreal.ARFilter(class_paths=[unreal.TopLevelAssetPath('/Script/Engine', 'Blueprint')],
                          package_paths=['/Game'], recursive_paths=True)
    out = []
    for a in reg.get_assets(flt):
        pkg = str(a.package_name)
        if pkg.startswith(LR):
            continue
        f = package_file(pkg)
        try:
            with open(f, 'rb') as fh:
                data = fh.read()
        except OSError:
            continue
        if b'LaunchSound' in data:
            out.append(pkg)
    return sorted(out)


def scan_blueprint(pkg):
    skel = bridge('get_blueprint_skeleton', blueprint_path=pkg)
    graphs = [g['name'] for g in skel.get('graphs', []) if g.get('type') in ('function', 'event_graph')]
    parent = skel.get('parent_class')
    found = 0
    for gname in graphs:
        g = bridge('get_blueprint_graph', blueprint_path=pkg, graph_name=gname, search='Make Weapon VFX',
                   detail='full', include_unconnected_pins=True)
        for n in g.get('nodes', []) or []:
            pins = {p['name']: p for p in n.get('pins', [])}
            if 'LaunchSound' not in pins:
                continue
            ls = pins['LaunchSound']
            R['uses'].append(dict(bp=pkg, parent=parent, graph=gname, node=n['id'], kind='make_weapon_vfx',
                                  sound=ls.get('default'), sound_wired=bool(ls.get('connected_to')),
                                  attenuation=pins.get('LaunchAttenuation', {}).get('default'),
                                  concurrency=pins.get('LaunchConcurrency', {}).get('default')))
            found += 1
    if found:
        return
    # no Make Weapon VFX node: CDO properties (behaviour overrides, rocket components, laser data ...)
    try:
        bp = unreal.load_asset(pkg)
        cdo = unreal.get_default_object(bp.generated_class())
    except Exception as e:  # noqa: BLE001
        R['errors'].append('cdo %s %s' % (pkg, e))
        return
    for prop in ('LaunchSound', 'launch_sound', 'RocketLaunchSound', 'rocket_launch_sound'):
        try:
            v = cdo.get_editor_property(prop)
        except Exception:  # noqa: BLE001
            continue
        if v:
            enabled = None
            try:
                enabled = cdo.get_editor_property('bOverrideLaunchSound')
            except Exception:  # noqa: BLE001
                pass
            R['uses'].append(dict(bp=pkg, parent=parent, kind='cdo:' + prop, sound=v.get_path_name(),
                                  override_enabled=enabled, cdo_class=cdo.get_class().get_name()))
            return
    R['uses'].append(dict(bp=pkg, parent=parent, kind='none_found'))


def prop(obj, name, default=None):
    try:
        return obj.get_editor_property(name)
    except Exception:  # noqa: BLE001
        return default


def wave_of(node):
    w = prop(node, 'sound_wave_asset_ptr')
    if w is None:
        w = prop(node, 'sound_wave')
    if w is not None and not isinstance(w, unreal.SoundWave):
        try:
            w = w.load_synchronous() if hasattr(w, 'load_synchronous') else unreal.load_asset(str(w))
        except Exception:  # noqa: BLE001
            w = None
    return w


def walk(node, band, gain, pitch, out, depth=0):
    """band = (fade_in_start, fade_in_end, fade_out_start, fade_out_end, volume) of the crossfade input we are under."""
    if node is None or depth > 30:
        return
    cls = node.get_class().get_name()
    kids = list(prop(node, 'child_nodes', []) or [])
    if cls == 'SoundNodeWavePlayer':
        w = wave_of(node)
        if w is not None:
            out.append(dict(wave=w.get_path_name().split('.')[0], name=w.get_name(), band=band, gain=round(gain, 4),
                            pitch=[round(pitch[0], 4), round(pitch[1], 4)], looping=bool(prop(node, 'looping', False))))
        return
    if cls == 'SoundNodeDistanceCrossFade':
        data = list(prop(node, 'cross_fade_input', []) or [])
        for i, k in enumerate(kids):
            d = data[i] if i < len(data) else None
            b = band
            if d is not None:
                b = (prop(d, 'fade_in_distance_start'), prop(d, 'fade_in_distance_end'),
                     prop(d, 'fade_out_distance_start'), prop(d, 'fade_out_distance_end'), prop(d, 'volume'))
            walk(k, b, gain * (b[4] if d is not None else 1.0), pitch, out, depth + 1)
        return
    if cls == 'SoundNodeMixer':
        vols = list(prop(node, 'input_volume', []) or [])
        for i, k in enumerate(kids):
            walk(k, band, gain * (vols[i] if i < len(vols) else 1.0), pitch, out, depth + 1)
        return
    if cls == 'SoundNodeRandom':
        ws = list(prop(node, 'weights', []) or [])
        for i, k in enumerate(kids):
            if i < len(ws) and ws[i] <= 0:
                continue
            walk(k, band, gain, pitch, out, depth + 1)
        return
    if cls == 'SoundNodeModulator':
        vmax = prop(node, 'volume_max', 1.0)
        p = (pitch[0] * prop(node, 'pitch_min', 1.0), pitch[1] * prop(node, 'pitch_max', 1.0))
        for k in kids:
            walk(k, band, gain * vmax, p, out, depth + 1)
        return
    for k in kids:
        walk(k, band, gain, pitch, out, depth + 1)


def describe_cue(path):
    cue = unreal.load_asset(path)
    if cue is None:
        return dict(error='missing')
    if not isinstance(cue, unreal.SoundCue):
        return dict(error='not a cue: ' + cue.get_class().get_name())
    players = []
    walk(prop(cue, 'first_node'), None, 1.0, (1.0, 1.0), players)
    classes = []
    root = prop(cue, 'first_node')
    if root is not None:
        classes.append(root.get_class().get_name())
    return dict(volume=prop(cue, 'volume_multiplier', 1.0), pitch=prop(cue, 'pitch_multiplier', 1.0),
                root=classes, duration=prop(cue, 'duration'), players=players,
                attenuation=(prop(cue, 'attenuation_settings').get_path_name()
                             if prop(cue, 'attenuation_settings') else None))


def export_wave(path, name):
    target = SRC + name + '.wav'
    if os.path.isfile(target) and os.path.getsize(target) > 1000:
        return target
    w = unreal.load_asset(path)
    task = unreal.AssetExportTask()
    task.set_editor_property('object', w)
    task.set_editor_property('filename', target)
    task.set_editor_property('automated', True)
    task.set_editor_property('prompt', False)
    task.set_editor_property('replace_identical', True)
    task.set_editor_property('exporter', unreal.SoundExporterWAV())
    return target if unreal.Exporter.run_asset_export_task(task) else None


def resolve_demo(path):
    name = path.split('.')[-1]
    if name not in DEMO_ORIGINAL:
        return path, None
    reg = unreal.AssetRegistryHelpers.get_asset_registry()
    want = DEMO_ORIGINAL[name]
    for a in reg.get_assets(unreal.ARFilter(class_paths=[unreal.TopLevelAssetPath('/Script/Engine', 'SoundCue')],
                                            package_paths=['/Game'], recursive_paths=True)):
        if str(a.asset_name) == want:
            return str(a.package_name) + '.' + want, name
    return path, name


def main():
  os.makedirs(SRC, exist_ok=True)
  cands = candidate_blueprints()
  R['candidates'] = len(cands)
  for i, pkg in enumerate(cands):
      try:
          scan_blueprint(pkg)
      except Exception as e:  # noqa: BLE001
          R['errors'].append('scan %s %s' % (pkg, e))
      if i % 25 == 0:
          unreal.log_warning('LR_INV scanned %d/%d' % (i, len(cands)))

  for u in R['uses']:
      s = u.get('sound')
      if not s or s == 'None':
          continue
      orig, demo = resolve_demo(s)
      u['sound_original'] = orig
      if demo:
          u['demo_cue'] = demo
      if orig in R['cues']:
          continue
      try:
          R['cues'][orig] = describe_cue(orig.split('.')[0])
      except Exception as e:  # noqa: BLE001
          R['cues'][orig] = dict(error=str(e))

  names = {}
  for cue, d in R['cues'].items():
      for p in d.get('players', []):
          wp = p['wave']
          if wp in R['waves']:
              continue
          nm = p['name']
          if nm in names and names[nm] != wp:
              nm = nm + '__' + str(abs(hash(wp)) % 10000)
          names[nm] = wp
          try:
              f = export_wave(wp, nm)
              w = unreal.load_asset(wp)
              R['waves'][wp] = dict(file=nm + '.wav' if f else None, duration=prop(w, 'duration'),
                                    channels=prop(w, 'num_channels'), rate=prop(w, 'sample_rate'))
          except Exception as e:  # noqa: BLE001
              R['waves'][wp] = dict(error=str(e))

  R['seconds'] = round(time.time() - R.pop('t0'))
  json.dump(R, open(ROOT + 'inventory.json', 'w'), indent=1, default=str)
  unreal.log_warning('LR_INV done uses=%d cues=%d waves=%d errors=%d' % (len(R['uses']), len(R['cues']),
                                                                         len(R['waves']), len(R['errors'])))


if not os.environ.get('LR_INV_NO_MAIN'):
    main()
