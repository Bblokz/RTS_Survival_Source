"""Panther fire sound, round 2 (owner 2026-12-02): "stay closer to the original Panther weapon sound, but add
different waves in the spectrum so we do not just have bass and that sound".

The original 75mm_Shot wave plays untouched: no low shelf, no forced short lows, no pitch. Each option only adds
band-limited layers on top. A layer's level `rel` is the dB of its RMS against the core's RMS. Every option uses the
same core take, 75mm_Shot4 (the loudest in game), so they compare cleanly. A built version would put each of the four
original shots under its own added layers. Previews are matched on the in-game shot level, as in pa_lab.py.
  python pa_round2.py   -> Saved/PantherSound/out/PA_R2_<key>_<name>.wav x5, current core, A/B file, report_round2.json
  python pa_round2.py J -> 4 J variations (one per original shot) + Saved/PantherSound/import/S_PA_Nachhall_1-4.wav
"""
import json
import os
import sys

import numpy as np

sys.path.insert(0, 'D:/UE5Projects/RTS_Survival/Source/Tools/PantherSound')
import pa_lab as P  # noqa: E402

B, J, R = P.B, P.J, P.R
OUT = P.OUT
SEED = P.SEED
CORE = '75mm_Shot4'
CRACK = R('S_FireM920_Sniper_', 4)
L48 = R('S_PzIV_G_KwK40_L48_', 8)
BODY85 = ['85_1', '85_2', '85_3']

ROUND2 = {
    'F': dict(
        name='Biss', blurb='Original shot plus a hard mid-range bite (400-1800 Hz) from a German 75 mm L/48 report: '
        'the same Panther, with a punch you also hear on small speakers.',
        layers=[
            dict(name='bite', waves=L48, rel=-7, drive=2.0, hp=400, lp=1800, env=[(0, 1), (0.35, 0.8), (1.2, 0)]),
        ]),
    'G': dict(
        name='Knall', blurb='Original shot plus only a supersonic crack (1.5-7 kHz) in the first 0.2 s: the '
        'high-velocity snap on top of the familiar boom, nothing else changed.',
        layers=[
            dict(name='crack', waves=CRACK, rel=-13, drive=1.5, pitch=(0.66, 0.70), hp=1500, lp=7000,
                 env=[(0, 1), (0.05, 1), (0.2, 0)]),
            dict(name='snap', waves=R('gun_rifle_shot_0', 4), rel=-19, pitch=(0.70, 0.74), hp=2500, lp=9000,
                 env=[(0, 1), (0.03, 1), (0.1, 0)]),
        ]),
    'H': dict(
        name='Koerper', blurb='Original shot plus chest and body (150-600 Hz) from an 85 mm report and a little mid '
        'bite: thicker and more solid instead of a hollow sub boom, still dark.',
        layers=[
            dict(name='body', waves=BODY85, rel=-4, drive=2.0, hp=150, lp=600, env=[(0, 1), (0.5, 0.8), (1.6, 0)]),
            dict(name='bite', waves=R('S_StuG_Hetzer_L48_', 8), rel=-12, hp=500, lp=2000,
                 env=[(0, 1), (0.25, 0.7), (0.9, 0)]),
        ]),
    'I': dict(
        name='Vollband', blurb='Original shot with every band filled a bit: body, mid bite, crack and a touch of air. '
        'The most even spectrum, a full and loud cannon that is still the Panther underneath.',
        layers=[
            dict(name='body', waves=BODY85, rel=-7, drive=2.0, hp=150, lp=600, env=[(0, 1), (0.5, 0.8), (1.6, 0)]),
            dict(name='bite', waves=L48, rel=-10, drive=2.0, hp=400, lp=1800, env=[(0, 1), (0.35, 0.8), (1.2, 0)]),
            dict(name='crack', waves=CRACK, rel=-14, drive=1.5, pitch=(0.66, 0.70), hp=1500, lp=7000,
                 env=[(0, 1), (0.05, 1), (0.2, 0)]),
            dict(name='air', waves=R('S_FireFlak88_TeamWeapon_', 8), rel=-22, hp=6000,
                 env=[(0, 1), (0.08, 0.6), (0.5, 0)]),
        ]),
    'J': dict(
        name='Nachhall', blurb='Original shot plus a crack up front and the report echoing back in the mids (400 Hz-'
        '4 kHz) for about a second, so the tail is not only bass rumble. Bigger and further-reaching.',
        layers=[
            dict(name='crack', waves=CRACK, rel=-15, drive=1.5, pitch=(0.66, 0.70), hp=1500, lp=7000,
                 env=[(0, 1), (0.05, 1), (0.2, 0)]),
            dict(name='echo', waves=R('Explosion_City_Fast_Medium_Pure-0', 3), rel=-9, hp=400, lp=4000,
                 delay=(0.03, 0.045), env=[(0, 0.4), (0.15, 1), (0.9, 0.5), (1.8, 0)]),
            dict(name='slap', waves=L48, rel=-16, drive=2.0, hp=500, lp=3000, delay=(0.16, 0.19), env=[(0, 1), (0.4, 0)]),
        ]),
}


def rms(data):
    return float(np.sqrt(np.mean(data ** 2)) + 1e-12)


def render(recipe, rng, core=CORE, plan=None):
    """Untouched core wave + band-limited layers set by RMS relative to the core."""
    core_wave = B.load(core)
    length = max(len(core_wave), int(3.4 * B.RATE))
    bus = np.zeros((length, 2))
    bus[:len(core_wave)] += core_wave
    core_rms = rms(core_wave)
    picks = [dict(layer='core', wave=core)]
    for layer in recipe['layers']:
        fixed = (plan or {}).get(layer['name'], {})
        data, delay, pick = B.render_layer(dict(layer, gain=0), length, rng, None, fixed)
        data = data * (core_rms * 10 ** ((layer['rel'] + fixed.get('rel', 0.0)) / 20) / rms(data))
        start = int(delay * B.RATE)
        seg = data[: max(0, length - start)]
        bus[start:start + len(seg)] += seg
        picks.append(dict(pick, rel_db=layer['rel'] + fixed.get('rel', 0.0)))
    return bus, picks


def bands(data):
    return [round(100 * b, 1) for b in B.band_shares(data)]


TARGET_SHOT_DB = -5.0  # about where the untouched core sits with its peak at -1 dBFS (-4.7)
MAX_TAME_DB = 3.0  # more than this squashes the very crack/bite the layers add


def tame_to(data, target):
    """The added layers' attack peaks stack on the core's, so a take can't reach the shot level within -1 dBFS.
    Take the smallest transient limit (fast limiter, 100 ms release, at most MAX_TAME_DB) that lets it; returns
    (data, dB taken). Takes that still can't reach it set the common preview level instead."""
    for tame_db in np.arange(0.0, MAX_TAME_DB + 0.01, 0.5):
        tamed = data if tame_db == 0 else P.E.limiter(data, ceiling=np.abs(data).max() * 10 ** (-tame_db / 20),
                                                      release=0.1)
        if J.headroom_shot(tamed) >= target:
            return tamed, float(tame_db)
    return tamed, float(tame_db)


def build():
    raw = {key: render(recipe, np.random.default_rng(SEED)) for key, recipe in ROUND2.items()}
    raw = {key: (tame_to(data, TARGET_SHOT_DB), picks) for key, (data, picks) in raw.items()}
    tames = {key: tamed[1] for key, (tamed, _) in raw.items()}
    raw = {key: (tamed[0], picks) for key, (tamed, picks) in raw.items()}
    core = B.load(CORE)
    takes = dict(raw, core=(core, []))
    target = min(TARGET_SHOT_DB, min(J.shot_db(J.match_shot(data, TARGET_SHOT_DB)) for data, _ in takes.values()))
    report = dict(target_shot_db=round(target, 2), core=CORE, candidates={}, tame_db=tames)
    ref = J.match_shot(core, target)
    ref_name = 'PA_R2_Current_%s.wav' % CORE
    P.write(ref_name, ref)
    report['reference'] = P.entry(ref, dict(file=ref_name, name='Current ' + CORE, bands=bands(ref)))
    for key, (data, picks) in raw.items():
        data = J.match_shot(data, target)
        name = 'PA_R2_%s_%s.wav' % (key, ROUND2[key]['name'])
        P.write(name, data)
        report['candidates'][key] = P.entry(data, dict(file=name, name=ROUND2[key]['name'], picks=picks,
                                                       blurb=ROUND2[key]['blurb'], bands=bands(data)))
    gap = np.zeros((int(0.8 * B.RATE), 2))
    sequence = [ref, gap]
    for key in ROUND2:
        sequence += [B.sf.read(OUT + report['candidates'][key]['file'], always_2d=True)[0], gap]
    P.write('PA_R2_AB_current_then_F_to_J.wav', np.concatenate(sequence))
    with open(OUT + 'report_round2.json', 'w') as handle:
        json.dump(report, handle, indent=1)
    return report


# Owner picked J Nachhall (2026-12-02) for the Panther's random picker. One variation per original shot, so the
# Panther keeps all four of its own reports; each gets other crack / echo / slap takes and slightly moved echoes.
# var1 = the auditioned take exactly. Every variation is levelled to the same shot level (the old cue's mixer gains
# had the four shots ~8 dB apart).
VARIATION_PLANS = {
    'J': [
        dict(core='75mm_Shot4', crack=dict(wave='S_FireM920_Sniper_3', pitch=0.666),
             echo=dict(wave='Explosion_City_Fast_Medium_Pure-01', delay=0.0413),
             slap=dict(wave='S_PzIV_G_KwK40_L48_7', delay=0.1604)),
        dict(core='75mm_Shot1', crack=dict(wave='S_FireM920_Sniper_1', pitch=0.68),
             echo=dict(wave='Explosion_City_Fast_Medium_Pure-02', delay=0.036),
             slap=dict(wave='S_PzIV_G_KwK40_L48_2', delay=0.175)),
        dict(core='75mm_Shot2', crack=dict(wave='S_FireM920_Sniper_4', pitch=0.675),
             echo=dict(wave='Explosion_City_Fast_Medium_Pure-03', delay=0.044),
             slap=dict(wave='S_PzIV_G_KwK40_L48_5', delay=0.168)),
        dict(core='75mm_Shot3', crack=dict(wave='S_FireM920_Sniper_2', pitch=0.69),
             echo=dict(wave='Explosion_City_Fast_Medium_Pure-01', pitch=0.96, delay=0.033),
             slap=dict(wave='S_PzIV_G_KwK40_L48_3', delay=0.182)),
    ],
}
IMPORT = B.ROOT + 'Saved/PantherSound/import/'
WAVE_PREFIX = 'S_PA_Nachhall_'
# The near cue is a copy of S_FireWeapon_Jagdpanther_Raubtier (itself a copy of S_FireWeapon_Flak88): Random of 4 x
# node volume 1.025, cue volume 0.8. MeasuredShotLevelDb = power mean of the waves' shot levels at that gain.
NODE_GAIN, CUE_VOLUME = 1.025, 0.8


def build_variations(key):
    takes, picks_all = [], []
    for n, plan in enumerate(VARIATION_PLANS[key], 1):
        data, picks = render(ROUND2[key], np.random.default_rng(SEED + 100 * n), core=plan['core'], plan=plan)
        data, tame_db = tame_to(data, TARGET_SHOT_DB)
        takes.append(data)
        picks_all.append(dict(picks=picks, tame_db=tame_db))
    target = min(TARGET_SHOT_DB, min(J.shot_db(J.match_shot(data, TARGET_SHOT_DB)) for data in takes))
    out = {}
    for n, (data, info) in enumerate(zip(takes, picks_all), 1):
        data = J.match_shot(data, target)
        takes[n - 1] = data
        name = 'PA_R2_%s_var%d.wav' % (key, n)
        P.write(name, data)
        out[name] = P.entry(data, dict(info, bands=bands(data)))
    gap = np.zeros((int(0.8 * B.RATE), 2))
    P.write('PA_R2_%s_variations_in_a_row.wav' % key, np.concatenate([x for t in takes for x in (t, gap)]))
    with open(OUT + 'variations_R2_%s.json' % key, 'w') as handle:
        json.dump(dict(target_shot_db=round(target, 2), takes=out), handle, indent=1)
    return takes, out, target


def master(takes):
    """One shared gain puts the loudest peak at -0.3 dBFS, so the four stay equally loud."""
    os.makedirs(IMPORT, exist_ok=True)
    gain = 10 ** (-0.3 / 20) / max(np.abs(t).max() for t in takes)
    names = []
    for n, take in enumerate(takes, 1):
        names.append(WAVE_PREFIX + str(n))
        B.sf.write(IMPORT + names[-1] + '.wav', take * gain, B.RATE, subtype='PCM_16')
    shots = [J.shot_db(take * gain * NODE_GAIN * CUE_VOLUME) for take in takes]
    measured = 10 * np.log10(np.mean([10 ** (s / 10) for s in shots]))
    info = dict(waves=names, gain_db=round(20 * np.log10(gain), 2), shot_levels=[round(s, 2) for s in shots],
                measured_shot_level_db=round(float(measured), 2), node_gain=NODE_GAIN, cue_volume=CUE_VOLUME)
    with open(IMPORT + 'import.json', 'w') as handle:
        json.dump(info, handle, indent=1)
    return info


def print_report(report):
    print('target shot %.2f dB (core %s); bands = <150 / 150-400 / 400-1.5k / 1.5-6k / >6k %%' % (
        report['target_shot_db'], report['core']))
    rows = [('current', report['reference'])] + [('%s %s' % (k, c['name']), c) for k, c in report['candidates'].items()]
    for label, m in rows:
        print('%-14s shot %6.2f L %6.2f t20 %4.2fs crack50 %4.1f%% bands %s' % (
            label, m['shot_db'], m['lufs'], m['t20_s'], m['attack_presence_pct'], m['bands']))


if __name__ == '__main__':
    if sys.argv[1:2] == ['J']:  # python pa_round2.py J -> variations + mastered import waves
        _, takes_info, level = build_variations('J')
        for name, m in takes_info.items():
            print('%-18s core %-10s shot %6.2f L %6.2f t20 %4.2fs crack50 %4.1f%% tame %.1f bands %s' % (
                name, m['picks'][0]['wave'], m['shot_db'], m['lufs'], m['t20_s'], m['attack_presence_pct'],
                m['tame_db'], m['bands']))
        print(json.dumps(master([B.sf.read(OUT + n, always_2d=True)[0] for n in takes_info]), indent=1))
    else:
        print_report(build())
