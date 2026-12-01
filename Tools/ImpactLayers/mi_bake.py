"""Medium impact rollout, step 1 (offline): bake the approved direction takes into stereo WAVs + write the build plan.

  python mi_bake.py   -> Saved/ImpactLayers/medium/bake/<Surface>/*.wav + plan.json

Same seed and draw order as mi_render.py (the listening page), so every debris / ring / slap roll is the one the owner
heard; only the body pitch roll is forced to 1.0 (the cue's modulator rolls 0.85-1.05 in game). Stereo: each original
channel goes through the same body processing; the added layers are identical in both channels; the limiter curve of
the mono mix is applied to both. Wave data is normalised to -0.5 dBFS and the rest of the gain is carried as the
SoundWave Volume, so in game (wave x Volume x modulator x cue 0.65) it plays at the level-matched page level.

Cues (owner 2026-12-01: every direction is a good extra candidate, Aftermath not on metal; spread over the cannons):
sets per surface = Original + directions (sand/stone 6, metal 5); one cue per PAIR of sets (15/15/10 cues, 6 waves each,
every set used equally). Each gun group gets one cue per surface; surfaces are assigned independently. Infantry weapons
keep the original cues.
"""
import json
import os
import sys

import numpy as np
import soundfile as sf

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import mi_render as M  # noqa: E402

I, D, R = M.I, M.D, M.R
OUT = M.OUT
BAKE = OUT + 'bake/'
GAME = '/Game/RTS_Survival/ImpactSfxVfx/2MediumCalibre/'
CUE_GAIN = 0.65 * 1.05  # body_take's in-game factor (cue volume x modulator max), divided out of the wave data
PEAK = 10 ** (-0.5 / 20)
SET_NAME = {'O': 'Original', 'A': 'Punch', 'B': 'Bite', 'C': 'Aftermath', 'D': 'Shockwave', 'E': 'Concussion'}
SURF_NAME = {'sand': 'Sand', 'stone': 'Stone', 'metal': 'Metal'}
SETS = {'sand': 'OABCDE', 'stone': 'OABCDE', 'metal': 'OABDE'}
INFANTRY_PARENT = 'BP_InfantryWeapon_C'
# guns with their own impact cues (not part of the medium spread): BS-3 -> Source/Tools/ImpactLayers/bs3_*.py
OWN_CUES = ['Rus_TW_BS3_100mm', 'RTS_BP_EmbTurret_RusBS3Pit']

# gun group -> (calibre mm for spreading, blueprints). Same gun = same cues (towed / pit / rail, twins, hull + turret).
GROUPS = {
    'Flak37': (37, ['Ger_EmbTurret_Sdkfz7Flak36', 'Ger_EmbTurret_Sdkfz9_37Flak', 'Ger_TW_Flak37MM',
                    'RTS_BP_EmbTurret_37mmFlak', 'RTS_BP_EmbTurret_GerPit_Flak37', 'RTS_BP_EmbTurret_SD_FlakStand37']),
    'Bofors': (40, ['RTS_BP_EmbTurret_Bofors']),
    'KV2_37': (37, ['Rus_Turret_KV-2_37MM']),
    'MS1': (37, ['Rus_Turret_MS1']),
    'Pz38t': (37, ['Ger_Turret_PZ38T', 'Ger_Turret_PZ38T_ATAmmoStock', 'Ger_Vehicle_Panzer38T',
                   'Ger_Vehicle_Panzer38_RAIL']),
    '53K': (45, ['Rus_TW_53K_45mm', 'RTS_BP_EmbTurret_Rus53KPit', 'RTS_BP_EmbTurret_Rus53KSectorPit']),
    'T26': (45, ['RTS_BP_EmbeddedT_T26']),
    'BT7': (45, ['Rus_Turret_BT-7', 'Rus_Turret_BT-7-4']),
    'T70': (45, ['Rus_Turret_T70']),
    'T50': (45, ['Rus_Turret_T50']),
    'BA11': (45, ['Rus_Turret_BA11']),
    'SMK45': (45, ['Rus_Turret_SMK_45MM']),
    'PanzerJager': (47, ['EmbTurret_PanzerJager']),
    'Pak38': (50, ['Ger_TW_Pak38', 'RTS_BP_EmbTurret_Pak38']),
    'PzIII_J': (50, ['Ger_Turret_PZIII_J', 'Ger_Turret_PZIII_J_Commander']),
    'PzIII_M': (50, ['Ger_Turret_PZIII_M', 'Ger_Vehicle_PanzerIII_M']),
    'Puma': (50, ['Ger_Turret_PumaNew_5cm']),
    'RusBall50': (50, ['BP_StandaloneTurret_RusBall_50MM']),
    'TripleCrown': (50, ['BP_FL_TripleCrown_Turret']),
    'FW189': (50, ['Ger_Aircraft_FW189_Recon']),
    'ME4': (50, ['Ger_Aircraft_ME4']),
    'ME5': (50, ['Ger_Aircraft_ME5_Airbrone', 'Ger_Aircraft_ME5_Airbrone_Transport']),
    'PzIV_F1': (75, ['Ger_Turret_PanzerIV_F1']),
    'PzIV_F2': (75, ['Ger_Turret_PanzerIV_F2', 'Ger_Turret_PanzerIV_F2NoMSmoke']),
    'StuG': (75, ['EmbTurret_StugIII']),
    'Pak40': (75, ['Ger_TW_Pak40', 'RTS_BP_EmbTurret_GerPit_Pak40', 'RTS_BP_EmbTurret_GerRailPak']),
    'Marder': (75, ['Ger_EmbTurret_Marder', 'Ger_EmbTurret_Marder_DualBarrel']),
    'Hetzer': (75, ['EmbTurret_Hetzer']),
    'E25': (75, ['EmbTurret_E25']),
    'Sdkfz234_3': (75, ['EmbTurret_Sdkfz_234_3']),
    'Sdkfz250_Howitzer': (75, ['Ger_Turret_Sdkfz250_37_Howitzer250']),
    'SIG_Direct': (75, ['Ger_EmbTurret_SIG_DirectFire']),
    'E100_75': (75, ['Ger_Turret_E100']),
    'Maus_75': (75, ['Ger_Turret_Maus']),
    'ZiS3': (76, ['Rus_TW_Zis3_76']),
    'SU76': (76, ['EmbTurret_SU76']),
    'T34_76': (76, ['Rus_Turret_T34_76', 'Rus_Turret_T34E_76']),
    'KV1': (76, ['Rus_EmbTurret_KV-1_76MM', 'Rus_Turret_KV-1E']),
    'SMK76': (76, ['Rus_EmbTurret_SMK_76MM']),
    'T28': (76, ['Rus_Turret_T28', 'Rus_Turret_T28Flame']),
    'T35': (76, ['Rus_Turret_T35', 'Rus_Vehicle_T-35']),
    'SU85': (85, ['EmbTurret_SU85']),
}


def stereo_source(name):
    for d in D.SRC_DIRS:
        p = d + name + '.wav'
        if os.path.isfile(p):
            x, sr = sf.read(p, always_2d=True)
            if sr != R or x.shape[1] != 2:
                raise RuntimeError('%s: %d Hz %d ch' % (name, sr, x.shape[1]))
            return x.T.astype(np.float64)
    raise FileNotFoundError(name)


def bake_take(surf, idx, rng):
    """Mirrors mi_render.render_take's rng use exactly; returns mono stems + per-channel stems."""
    w = surf['waves'][idx % len(surf['waves'])]
    mono_raw = D.load(w)
    start = max(0, I.onset(mono_raw) - int(0.005 * R))
    rng.uniform(*surf['pitch'])  # the page's pitch roll: drawn to keep the sequence, not applied
    gain = 1.05 * surf['vol']
    body = mono_raw[start:] * gain
    chans = [c[start:] * gain for c in stereo_source(w)]
    stems = {'body': body, 'meta': {'whomp_t': M.SZ['whomp']}}
    ch_stems = [{'body': c, 'meta': stems['meta']} for c in chans]
    for vk, v in M.VARIANTS.items():
        for lname, spec in v['layers'].items():
            key = vk + '_' + lname
            if lname == 'bite':
                stems[key] = I.scale_layer(M.layer_bite(body), spec, body, lname)
                for cs in ch_stems:
                    cs[key] = I.scale_layer(M.layer_bite(cs['body']), spec, body, lname)
            elif lname == 'slap':
                state = rng.bit_generator.state
                stems[key] = I.scale_layer(M.layer_slap(body, rng), spec, body, lname)
                for cs in ch_stems:
                    r2 = np.random.default_rng()
                    r2.bit_generator.state = state
                    cs[key] = I.scale_layer(M.layer_slap(cs['body'], r2), spec, body, lname)
            else:
                stems[key] = I.scale_layer(M.build_layer(spec, surf, M.SZ, rng), spec, body, lname)
                for cs in ch_stems:
                    cs[key] = stems[key]
    return w, stems, ch_stems


def bake_variant(stems, ch_stems, vk, master):
    mix = I.summed(M.variant_parts(stems, vk)) * master
    g = I.limiter_gain(mix, I.CEILING)
    end = len(I.crop_tail(mix * g))
    out = []
    for cs in ch_stems:
        y = I.summed(M.variant_parts(cs, vk)) * master
        n = min(len(y), len(g))
        out.append(y[:n] * g[:n])
    n = min(end, min(len(c) for c in out))
    st = np.stack([c[:n] for c in out], 1)
    f = min(n, int(0.03 * R))
    st[-f:] *= np.linspace(1, 0, f)[:, None]
    return st


def write_wave(st, path):
    data = st / CUE_GAIN
    pk = np.abs(data).max()
    vol = pk / PEAK
    sf.write(path, (data / vol).astype(np.float32), R, subtype='PCM_16')
    return round(float(vol), 4)


def bake():
    rng = np.random.default_rng(5075)  # == mi_render.main
    waves = {}
    for s in M.SURFACES:
        sid = s['id']
        os.makedirs(BAKE + SURF_NAME[sid], exist_ok=True)
        rolls = [M.render_take(s, i, rng)[2] for i in range(M.ROLLS)]
        cur_kw = np.mean([D.kweight_st(r['body']) for r in rolls])
        masters = {vk: float(I.match_variant(rolls, vk, cur_kw, I.CEILING)) for vk in M.VARIANTS}
        for i in range(6):
            M.ref_take(s, i, rng)
        for t in range(M.TAKES):
            w, stems, ch_stems = bake_take(s, t, rng)
            M.ref_take(s, t, rng)
            for vk in M.VARIANTS:
                if vk not in SETS[sid]:
                    continue
                name = 'MediumCaliber_%sImpact_%s_%d' % (SURF_NAME[sid], SET_NAME[vk], t + 1)
                path = BAKE + SURF_NAME[sid] + '/' + name + '.wav'
                vol = write_wave(bake_variant(stems, ch_stems, vk, masters[vk]), path)
                waves[name] = dict(surface=sid, set=vk, base=w, file=path, volume=vol,
                                   asset=GAME + SURF_NAME[sid] + '/Variations/' + name)
                print(name, 'vol', vol, flush=True)
    return waves


def plan(waves):
    insp = json.load(open(OUT + 'inspect.json'))
    base_cue = {s['id']: GAME + SURF_NAME[s['id']] + '/' + s['cue'] + '.' + s['cue'] for s in M.SURFACES}
    cues = {}
    for sid, sets in SETS.items():
        cues[sid] = []
        for i in range(len(sets)):
            for j in range(i + 1, len(sets)):
                a, b = sets[i], sets[j]
                name = 'Cue_MediumCaliber_%sImpact_%s_%s' % (SURF_NAME[sid], SET_NAME[a], SET_NAME[b])
                members = []
                for k in (a, b):
                    for t in range(3):
                        if k == 'O':
                            members.append(GAME + '%s/MediumCaliber_%sImpact_%d' % (SURF_NAME[sid], SURF_NAME[sid],
                                                                                    t + 1))
                        else:
                            members.append(waves['MediumCaliber_%sImpact_%s_%d' % (SURF_NAME[sid], SET_NAME[k],
                                                                                   t + 1)]['asset'])
                cues[sid].append(dict(name=name, asset=GAME + SURF_NAME[sid] + '/Variations/' + name,
                                      sets=[SET_NAME[a], SET_NAME[b]], waves=members, source=base_cue[sid]))
    order = sorted(GROUPS, key=lambda g: (GROUPS[g][0], g))
    assign = {}
    for i, g in enumerate(order):
        assign[g] = dict(calibre=GROUPS[g][0], bps=GROUPS[g][1],
                         sand=cues['sand'][i % 15]['asset'], stone=cues['stone'][(4 * i + 3) % 15]['asset'],
                         metal=cues['metal'][(3 * i + 1) % 10]['asset'])
    bp_group = {bp: g for g, (_, bps) in GROUPS.items() for bp in bps}
    surf_of_old = {base_cue[sid]: sid for sid in base_cue}
    swaps, skipped = {}, []
    for bp, v in insp['bps'].items():
        short = bp.split('/')[-1]
        if v['parent'] == INFANTRY_PARENT:
            skipped.append(short)
            continue
        if short in OWN_CUES:
            continue
        if short not in bp_group:
            raise RuntimeError('no gun group for ' + short)
        a = assign[bp_group[short]]
        for h in v['hits']:
            if h['pin'] != 'ImpactSound' or h['default'] not in surf_of_old:
                continue
            new = a[surf_of_old[h['default']]]
            swaps.setdefault(bp, []).append(dict(graph=h['graph'], node=h['node'], pin='ImpactSound',
                                                 old=h['default'], new=new + '.' + new.split('/')[-1]))
    missing = sorted(set(bp_group) - {b.split('/')[-1] for b in swaps})
    if missing:
        raise RuntimeError('groups name BPs without medium pins: %s' % missing)
    use = {}
    for a in assign.values():
        for sid in SETS:
            use[a[sid]] = use.get(a[sid], 0) + len(a['bps'])
    p = dict(waves=waves, cues=cues, assign=assign, swaps=swaps, skipped_infantry=skipped, own_cues=OWN_CUES,
             cue_use_bp_count=use, far_source={sid: base_cue[sid] for sid in base_cue})
    with open(OUT + 'plan.json', 'w') as f:
        json.dump(p, f, indent=1)
    print('plan: %d waves, cues %s, %d BPs / %d pins, skipped %s, unused cues %s' % (
        len(waves), {k: len(v) for k, v in cues.items()}, len(swaps), sum(len(x) for x in swaps.values()), skipped,
        [c['name'] for v in cues.values() for c in v if c['asset'] not in use]))


if __name__ == '__main__':
    plan(bake())
