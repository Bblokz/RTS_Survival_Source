"""Long-range weapon audio demo, step 3 (WRITES Content): far waves, long-range attenuation, demo cues, BP pins.

Headless (keep BpGeneratorUltimate/UECP enabled: unreal.UECPScriptBridge does cue topology + BP pins):
  UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject -run=pythonscript -script=<this> -nullrhi -DisablePlugins=Fab

Everything new lives in /Game/RTS_Survival/Sounds/WeaponSounds/LongRangeDemo. The shared original cues and
attenuation assets are NOT touched; only these Make Weapon VFX nodes are repointed (LaunchSound + LaunchAttenuation):
  Ger_Weapon_Kar98, Ger_Weapon_MP40, Ger_Turret_Tiger_E + Ger_Turret_Tiger_H1 (88 + coax MG),
  Ger_Turret_PZ_II_F (20 mm), Rus_Turret_T34_76 (76 mm).
Rollback: point those pins back (lr_build.py --revert is not implemented; use git on the 6 BPs) and delete the folder.

Cue layout (DistanceCrossFade, listener = RTS camera):
  near branch = the original weapon sound, fades OUT over design.classes[cls].near_out (cm)
  far branch  = Random of the lr_lab.py far waves, fades IN over far_in and stays on (attenuation ends it)
Result + verification: Saved/LongRangeAudio/build.json
"""
import json

import unreal

ROOT = 'D:/UE5Projects/RTS_Survival/Saved/LongRangeAudio/'
DESIGN = json.load(open(ROOT + 'design.json'))
FOLDER = '/Game/RTS_Survival/Sounds/WeaponSounds/LongRangeDemo'
WAVES_FOLDER = FOLDER + '/Waves'
S = '/Game/RTS_Survival/Sounds/'
WS = S + 'WeaponSounds/'
FAR_OFF = (10000000.0, 11000000.0)  # far branch never fades out by distance; the attenuation ends it

ATT = {  # class -> (source attenuation to duplicate, new name, keep non-spatialised close up)
    'SmallArms': (S + 'Settings/SmallArms/Att_SmallArms_Launch', 'Att_LR_SmallArms_Launch', True),
    'SmallCaliber': (S + 'Settings/SmallCaliber/Att_SmallCaliber_Launch', 'Att_LR_SmallCaliber_Launch', False),
    'Medium': (S + 'Settings/MediumCaliber/Att_MediumCaliber_Launch', 'Att_LR_MediumCaliber_Launch', False),
    'Heavy': (S + 'Settings/HeavyCaliber/Att_HeavyCaliber_Launch', 'Att_LR_HeavyCaliber_Launch', False),
}
PUMA_MG = '/Game/RTS_Survival/Blueprints/Turrets/German/Light/PumaTurrets/50mmPuma/VFX/S_FireWeapon_PumaMG'
# weapon -> template cue, new cue name, near waves (for templates whose near branch is re-filled), mode
CUES = {
    'Tiger_88': dict(template=WS + 'HeavyCaliber/Flak88/S_FireWeapon_Flak88', name='S_LR_Tiger88', mode='far3'),
    'T34_76': dict(template=WS + 'MediumCaliber/76MM_Medium_General/S_FireWeapon_MediumGeneral', name='S_LR_T34_76',
                   mode='far3'),
    'TankMG': dict(template=PUMA_MG, name='S_LR_TankMG', mode='append', near_mod=None),
    'Kar98': dict(template=PUMA_MG, name='S_LR_Kar98', mode='refill', cue_volume=0.40,
                  near=[WS + 'SmallArms/Rifles/German/Kar/Kar_%d' % i for i in (3, 1, 2, 4)]),
    'MP40': dict(template=PUMA_MG, name='S_LR_MP40', mode='refill', cue_volume=0.45,
                 near=[WS + 'SmallArms/Rifles/German/MP40/MP40_%d' % i for i in (3, 1, 2)]),
    'PzII_20mm': dict(template=PUMA_MG, name='S_LR_PzII_20mm', mode='refill', cue_volume=0.60,
                      near=[WS + 'SmallCaliber/20MMAuto/20mmAutocannon%d' % i for i in (5, 1, 2, 3, 4)]),
}
BP_TU = '/Game/RTS_Survival/Blueprints/Turrets/'
BPS = [  # (blueprint, old LaunchSound asset name, weapon key)
    ('/Game/RTS_Survival/Blueprints/Squads/InfantryWeapons/German/Kar98/Ger_Weapon_Kar98', 'S_FireWeapon_Kar', 'Kar98'),
    ('/Game/RTS_Survival/Blueprints/Squads/InfantryWeapons/German/MP40/Ger_Weapon_MP40', 'S_FireWeapon_MP40_Single',
     'MP40'),
    (BP_TU + 'German/Heavy/TigerI/Ger_Turret_Tiger_E', 'S_FireWeapon_Flak88', 'Tiger_88'),
    (BP_TU + 'German/Heavy/TigerI/Ger_Turret_Tiger_E', 'S_FireWeapon_PumaMG', 'TankMG'),
    (BP_TU + 'German/Heavy/TigerH1/Ger_Turret_Tiger_H1', 'S_FireWeapon_Flak88', 'Tiger_88'),
    (BP_TU + 'German/Heavy/TigerH1/Ger_Turret_Tiger_H1', 'S_FireWeapon_PumaMG', 'TankMG'),
    (BP_TU + 'German/Light/PZII_Turret/Ger_Turret_PZ_II_F', 'S_FireWeapon_20MM_Auto', 'PzII_20mm'),
    (BP_TU + 'Russian/Medium/T34Turrets/T34_76/Rus_Turret_T34_76', 'S_FireWeapon_MediumGeneral', 'T34_76'),
]
report = {'steps': [], 'errors': [], 'cues': {}, 'attenuation': {}, 'pins': []}


def log(message):
    report['steps'].append(message)
    unreal.log_warning('LR_BUILD ' + message)


def bridge(category, action, **params):
    raw = unreal.UECPScriptBridge.dispatch(category, action, json.dumps(params))
    try:
        data = json.loads(raw, strict=False)
    except Exception:  # noqa: BLE001
        data = {'raw': raw}
    if isinstance(data, dict) and (data.get('ok') is False or data.get('success') is False or data.get('error')):
        raise RuntimeError('%s %s -> %s' % (action, json.dumps(params)[:300], raw[:800]))
    return data


def children(node):
    return list(node.get_editor_property('child_nodes'))


def fresh_duplicate(src, dst):
    if unreal.EditorAssetLibrary.does_asset_exist(dst):
        unreal.EditorAssetLibrary.delete_asset(dst)  # idempotent rebuild
    asset = unreal.EditorAssetLibrary.duplicate_asset(src, dst)
    if asset is None:
        raise RuntimeError('duplicate failed %s -> %s' % (src, dst))
    return asset


# ------------------------------------------------------------------------------------------------------ waves
def import_waves():
    tasks, paths = [], {}
    for weapon, info in DESIGN['weapons'].items():
        paths[weapon] = []
        for fn in info['far_files']:
            task = unreal.AssetImportTask()
            task.set_editor_property('filename', ROOT + 'far/' + fn + '.wav')
            task.set_editor_property('destination_path', WAVES_FOLDER)
            task.set_editor_property('destination_name', 'SW_LR_' + fn)
            task.set_editor_property('automated', True)
            task.set_editor_property('replace_existing', True)
            task.set_editor_property('save', False)
            tasks.append(task)
            paths[weapon].append(WAVES_FOLDER + '/SW_LR_' + fn)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    waves = {}
    for weapon, plist in paths.items():
        waves[weapon] = [unreal.load_asset(p) for p in plist]
        if any(w is None for w in waves[weapon]):
            raise RuntimeError('wave import failed for %s' % weapon)
    log('imported %d far waves' % sum(len(v) for v in waves.values()))
    return waves, paths


# ------------------------------------------------------------------------------------------------ attenuation
def build_attenuation():
    out = {}
    for cls, (src, name, nonspatial_close) in ATT.items():
        c = DESIGN['classes'][cls]
        keys = c['att']
        inner_cm = keys[0][0] * 100.0
        falloff_cm = (keys[-1][0] - keys[0][0]) * 100.0
        curve_keys = []
        for dist_m, db in keys:
            t = (dist_m * 100.0 - inner_cm) / falloff_cm
            v = 0.0 if db <= -59 else 10 ** (db / 20.0)
            curve_keys.append('(Time=%.5f,Value=%.5f)' % (t, v))
        path = FOLDER + '/' + name
        asset = fresh_duplicate(src, path)
        st = asset.get_editor_property('attenuation')
        st.set_editor_property('attenuate', True)
        st.set_editor_property('distance_algorithm', unreal.AttenuationDistanceModel.CUSTOM)
        curve = unreal.RuntimeFloatCurve()
        curve.import_text('(EditorCurveData=(Keys=(%s)))' % ','.join(curve_keys))
        st.set_editor_property('custom_attenuation_curve', curve)
        st.set_editor_property('attenuation_shape', unreal.AttenuationShape.SPHERE)
        st.set_editor_property('attenuation_shape_extents', unreal.Vector(inner_cm, 0, 0))
        st.set_editor_property('falloff_distance', falloff_cm)
        lo, hi, f_max = c['lpf']
        st.set_editor_property('attenuate_with_lpf', True)
        st.set_editor_property('lpf_radius_min', float(lo))
        st.set_editor_property('lpf_radius_max', float(hi))
        st.set_editor_property('lpf_frequency_at_min', 20000.0)
        st.set_editor_property('lpf_frequency_at_max', float(f_max))
        st.set_editor_property('spatialize', True)
        if nonspatial_close:
            # small arms were non-spatialised; keep that up close, but let off-screen fights come from a direction
            st.set_editor_property('non_spatialized_radius_start', 3000.0)
            st.set_editor_property('non_spatialized_radius_end', 1500.0)
        asset.set_editor_property('attenuation', st)
        check = asset.get_editor_property('attenuation').export_text()
        report['attenuation'][name] = dict(inner_cm=inner_cm, falloff_cm=falloff_cm, keys=curve_keys,
                                           check=[p for p in check.split(',') if any(
                                               k in p for k in ('DistanceAlgorithm', 'FalloffDistance',
                                                                'AttenuationShapeExtents', 'bSpatialize',
                                                                'bAttenuateWithLPF', 'LPFFrequencyAtMax',
                                                                'NonSpatializedRadius', 'Time=1.0'))])
        out[cls] = path + '.' + name
        log('attenuation %s inner %.0f falloff %.0f' % (name, inner_cm, falloff_cm))
    return out


# ------------------------------------------------------------------------------------------------------- cues
def far_input_volume(weapon):
    """lr_lab.py levels the far wave against near_vol (cue volume x near-branch gain); the cue volume is shared."""
    gain = DESIGN['weapons'][weapon]['far_gain']
    return {'T34_76': gain * 1.5, 'TankMG': gain * 0.30}.get(weapon, gain)


def set_datum(datum, fade_in, fade_out, volume=None):
    datum.set_editor_property('fade_in_distance_start', float(fade_in[0]))
    datum.set_editor_property('fade_in_distance_end', float(fade_in[1]))
    datum.set_editor_property('fade_out_distance_start', float(fade_out[0]))
    datum.set_editor_property('fade_out_distance_end', float(fade_out[1]))
    if volume is not None:
        datum.set_editor_property('volume', float(volume))


def add_wave(cue_path, wave_path, parent_name, x, y):
    added = bridge('audio', 'add_sound_node', sound_cue_path=cue_path, node_type='Wave', position_x=x,
                   position_y=y, sound_wave_path=wave_path)
    bridge('audio', 'connect_sound_nodes', sound_cue_path=cue_path, child_node=added['node_name'],
           parent_node=parent_name)


def add_far_random(cue_path, crossfade_name, wave_paths):
    rand = bridge('audio', 'add_sound_node', sound_cue_path=cue_path, node_type='Random', position_x=-500,
                  position_y=700)
    for i, wp in enumerate(wave_paths):
        add_wave(cue_path, wp, rand['node_name'], -800, 600 + 160 * i)
    bridge('audio', 'connect_sound_nodes', sound_cue_path=cue_path, child_node=rand['node_name'],
           parent_node=crossfade_name)


def build_cue(weapon, spec, far_waves, far_paths):
    cls = DESIGN['weapons'][weapon]['cls']
    c = DESIGN['classes'][cls]
    near_out = tuple(c['near_out'])
    far_in = tuple(c['far_in'])
    path = FOLDER + '/' + spec['name']
    cue = fresh_duplicate(spec['template'], path)
    cf = cue.get_editor_property('first_node')
    if not isinstance(cf, unreal.SoundNodeDistanceCrossFade):
        raise RuntimeError('%s template has no DistanceCrossFade root' % weapon)
    cf_name = cf.get_name()
    mode = spec['mode']
    if mode == 'far3':
        # [0-3 m bed, near Random, far Random(2 waves)] -> far Random refilled with the new far waves
        bed, near_rand, far_rand = children(cf)
        players = children(far_rand)
        for i, p in enumerate(players):
            p.set_editor_property('sound_wave', far_waves[i % len(far_waves)])
        for wp in far_paths[len(players):]:
            add_wave(path, wp, far_rand.get_name(), -800, 900)
        cf = cue.get_editor_property('first_node')
        bed, near_rand, far_rand = children(cf)
        far_rand.set_editor_property('weights', [1.0] * len(children(far_rand)))
        far_rand.set_editor_property('randomize_without_replacement', True)
        data = list(cf.get_editor_property('cross_fade_input'))
        old_near = data[1]
        set_datum(data[1], (old_near.get_editor_property('fade_in_distance_start'),
                            old_near.get_editor_property('fade_in_distance_end')), near_out)
        set_datum(data[2], far_in, FAR_OFF, far_input_volume(weapon))
        cf.set_editor_property('cross_fade_input', data)
    else:
        # PumaMG template: [casings mixer 0-8 m, Modulator -> Random(4 MG waves)]
        casings, near_mod = children(cf)
        near_rand = children(near_mod)[0]
        if mode == 'refill':
            near = spec['near']
            players = children(near_rand)
            for i, p in enumerate(players):
                p.set_editor_property('sound_wave', unreal.load_asset(near[i % len(near)]))
            for wp in near[len(players):]:
                add_wave(path, wp, near_rand.get_name(), -800, 300)
            for key in ('pitch_min', 'pitch_max', 'volume_min', 'volume_max'):
                near_mod.set_editor_property(key, 1.0)
            cue.set_editor_property('volume_multiplier', spec['cue_volume'])
        add_far_random(path, cf_name, far_paths)
        cf = cue.get_editor_property('first_node')
        kids = children(cf)
        if len(kids) != 3:
            raise RuntimeError('%s crossfade has %d inputs after append' % (weapon, len(kids)))
        casings, near_mod, far_rand = kids
        near_rand = children(near_mod)[0]
        n_near = len(children(near_rand))
        if mode == 'refill':
            n_real = len(spec['near'])
            # templates with more players than real waves: extra players get weight 0 (never picked)
            near_rand.set_editor_property('weights', [1.0] * min(n_real, n_near) + [0.0] * max(0, n_near - n_real))
        far_rand.set_editor_property('weights', [1.0] * len(children(far_rand)))
        far_rand.set_editor_property('randomize_without_replacement', True)
        data = list(cf.get_editor_property('cross_fade_input'))
        if mode == 'refill':
            set_datum(data[0], (0, 0), (0, 0), 0.0)  # no MG casings on rifles / 20 mm
        set_datum(data[1], (0, 0), near_out, 1.0)
        set_datum(data[2], far_in, FAR_OFF, far_input_volume(weapon))
        cf.set_editor_property('cross_fade_input', data)
    report['cues'][weapon] = verify_cue(cue)
    log('cue %s built (%s)' % (spec['name'], mode))
    return path + '.' + spec['name']


def verify_cue(cue):
    def tree(node):
        out = {'c': node.get_class().get_name().replace('SoundNode', '')}
        if isinstance(node, unreal.SoundNodeWavePlayer):
            w = node.get_editor_property('sound_wave')
            out['wave'] = w.get_name() if w else None
        if isinstance(node, unreal.SoundNodeRandom):
            out['weights'] = [round(x, 2) for x in node.get_editor_property('weights')]
        if isinstance(node, unreal.SoundNodeModulator):
            out['mod'] = [round(node.get_editor_property(k), 3) for k in ('pitch_min', 'pitch_max', 'volume_min',
                                                                           'volume_max')]
        kids = [tree(ch) for ch in children(node) if ch is not None]
        if kids:
            out['k'] = kids
        return out
    first = cue.get_editor_property('first_node')
    return dict(volume=cue.get_editor_property('volume_multiplier'),
                sound_class=str(cue.get_editor_property('sound_class_object').get_name()),
                crossfade=[d.export_text() for d in first.get_editor_property('cross_fade_input')],
                tree=tree(first))


# ---------------------------------------------------------------------------------------------------- BP pins
def repoint_bps(cue_paths, att_paths):
    done = set()
    by_bp = {}
    for bp, old, weapon in BPS:
        by_bp.setdefault(bp, []).append((old, weapon))
    for bp, items in by_bp.items():
        graph = bridge('blueprint', 'get_blueprint_graph', blueprint_path=bp, graph_name='EventGraph',
                       search='Make Weapon VFX', detail='full', include_unconnected_pins=True)
        for old, weapon in items:
            hits = [n['id'] for n in graph.get('nodes', []) for p in n.get('pins', [])
                    if p.get('name') == 'LaunchSound' and str(p.get('default', '')).endswith('.' + old)]
            if len(hits) != 1:
                raise RuntimeError('%s: expected one Make Weapon VFX with %s, found %s' % (bp, old, hits))
            cls = DESIGN['weapons'][weapon]['cls']
            bridge('blueprint', 'set_pin_default', blueprint_path=bp, graph_name='EventGraph', node_id=hits[0],
                   pin_name='LaunchSound', value=cue_paths[weapon])
            bridge('blueprint', 'set_pin_default', blueprint_path=bp, graph_name='EventGraph', node_id=hits[0],
                   pin_name='LaunchAttenuation', value=att_paths[cls])
            report['pins'].append(dict(bp=bp.split('/')[-1], node=hits[0], old=old, cue=cue_paths[weapon],
                                       att=att_paths[cls]))
        compiled = bridge('blueprint', 'compile_blueprint', blueprint_path=bp)
        if compiled.get('error_count', 0):
            raise RuntimeError('compile errors %s: %s' % (bp, json.dumps(compiled)[:1200]))
        # read back
        graph = bridge('blueprint', 'get_blueprint_graph', blueprint_path=bp, graph_name='EventGraph',
                       search='Make Weapon VFX', detail='full', include_unconnected_pins=True)
        report['pins'].append(dict(bp=bp.split('/')[-1], readback=[
            {p['name']: str(p.get('default', '')).split('.')[-1] for p in n['pins']
             if p['name'] in ('LaunchSound', 'LaunchAttenuation')} for n in graph.get('nodes', [])]))
        done.add(bp)
        log('repointed + compiled %s' % bp.split('/')[-1])
    return sorted(done)


def run():
    to_save = []
    try:
        waves, wave_paths = import_waves()
        to_save += [p for v in wave_paths.values() for p in v]
        att_paths = build_attenuation()
        to_save += [p.split('.')[0] for p in att_paths.values()]
        cue_paths = {}
        for weapon, spec in CUES.items():
            cue_paths[weapon] = build_cue(weapon, spec, waves[weapon], wave_paths[weapon])
            to_save.append(cue_paths[weapon].split('.')[0])
        bps = repoint_bps(cue_paths, att_paths)
        to_save += bps
        for p in to_save:
            if not unreal.EditorAssetLibrary.save_asset(p, only_if_is_dirty=False):
                report['errors'].append('save failed ' + p)
        log('saved %d assets' % len(to_save))
    except Exception as error:  # noqa: BLE001
        report['errors'].append(str(error))
        unreal.log_error('LR_BUILD FAIL ' + str(error))
    with open(ROOT + 'build.json', 'w') as h:
        json.dump(report, h, indent=1, default=str)
    unreal.log_warning('LR_BUILD done errors=%d' % len(report['errors']))


run()
