"""Small arms vs autocannon launch loudness, as heard now (offline).  python lr_loudness_compare.py

Reads loudness/cues_all.json (lr_loudness_dump.py with LR_LOUD_ALL=1) and the exported waves in rollout/src. Per cue:
MeasuredShotLevelDb-style level (K-weighted 50 ms peak, layers of one outcome mixed, power mean over outcomes, cue
volume included). Autocannons then get the runtime Calibre Loudness target (-5 dB ref + calibre boost + autocannon
offset); small arms keep their own level (they are outside Calibre Loudness).
"""
import json
import math

import numpy as np
import soundfile as sf
from scipy import signal

R = 'D:/UE5Projects/RTS_Survival/Saved/LongRangeAudio/'
REF_DB, MIN_CAL, MAX_CAL, TOP_DB, EXPONENT, AUTOCANNON_DB = -5.0, 20.0, 152.0, 13.5, 1.4, 2.0
LARGE_CAL_MM, LARGE_CAL_DB = 50.0, 3.0  # DefaultGame.ini + C++
RATE = 48000


def kweight(x, sr):
    f0, g, q = 1681.974450955533, 3.999843853973347, 0.7071752369554196
    k = math.tan(math.pi * f0 / sr)
    vh, vb = 10 ** (g / 20), (10 ** (g / 20)) ** 0.4996667741545416
    a0 = 1 + k / q + k * k
    b1 = [(vh + vb * k / q + k * k) / a0, 2 * (k * k - vh) / a0, (vh - vb * k / q + k * k) / a0]
    a1 = [1, 2 * (k * k - 1) / a0, (1 - k / q + k * k) / a0]
    f0, q = 38.13547087602444, 0.5003270373238773
    k = math.tan(math.pi * f0 / sr)
    a0 = 1 + k / q + k * k
    a2 = [1, 2 * (k * k - 1) / a0, (1 - k / q + k * k) / a0]
    return signal.lfilter([1, -2, 1], a2, signal.lfilter(b1, a1, x, axis=0), axis=0)


def shot_db(x):
    p = (kweight(x, RATE) ** 2).sum(axis=1)
    w = int(0.05 * RATE)
    if len(p) < w:
        p = np.pad(p, (0, w - len(p)))
    s = np.concatenate([[0.0], np.cumsum(p)])
    return float(-0.691 + 10 * np.log10(((s[w:] - s[:-w]) / w).max() + 1e-12))


_waves = {}


def load(path):
    if path not in _waves:
        x, sr = sf.read(path, always_2d=True)
        if x.shape[1] == 1:
            x = np.repeat(x, 2, axis=1)
        if sr != RATE:
            x = signal.resample_poly(x, RATE, sr, axis=0)
        _waves[path] = x[:, :2]
    return _waves[path]


def calibre_boost(cal):
    a = min(max((cal - MIN_CAL) / (MAX_CAL - MIN_CAL), 0.0), 1.0)
    return TOP_DB * a ** EXPONENT


def main():
    cues = json.load(open(R + 'loudness/cues_all.json'))
    inv = json.load(open(R + 'rollout/inventory.json'))
    wfile = {k: v['file'] for k, v in inv['waves'].items()}
    report = {e['id']: e for e in json.load(open(R + 'loudness/data_report.json'))['report']}
    labels = {c['id']: c.get('cue_name', '') for c in json.load(open(R + 'rollout/catalog.json'))}
    rows = []
    for cid, c in cues.items():
        if 'error' in c:
            continue
        rep = report.get(cid, {})
        group = 'smallarms' if c['cls'] == 'SmallArms' else rep.get('group')
        if group not in ('smallarms', 'autocannon'):
            continue
        power, missing = 0.0, 0
        for weight, layers in c['outcomes']:
            mix = None
            for wp, gain in layers:
                f = wfile.get(wp)
                if f is None or gain <= 0:
                    missing += gain > 0
                    continue
                x = load(R + 'rollout/src/' + f) * gain
                if mix is None:
                    mix = x.copy()
                else:
                    n = max(len(mix), len(x))
                    mix = np.pad(mix, ((0, n - len(mix)), (0, 0))) + np.pad(x, ((0, n - len(x)), (0, 0)))
            if mix is not None:
                power += weight * 10 ** (shot_db(mix) / 10)
        own = 10 * math.log10(power + 1e-12) + 20 * math.log10(max(c['volume'], 1e-6))
        heard = own
        if group == 'autocannon':
            cal = rep.get('calibre') or 20.0
            heard = REF_DB + calibre_boost(cal) + AUTOCANNON_DB + (LARGE_CAL_DB if cal >= LARGE_CAL_MM else 0.0)
        rows.append(dict(id=cid, cue=labels.get(cid), group=group, cue_volume=round(c['volume'], 2),
                         own_db=round(own, 1), stored_db=rep.get('measured'), heard_db=round(heard, 1),
                         calibre=rep.get('calibre'), sound_class=c['sound_class'], missing=missing))
    json.dump(rows, open(R + 'loudness/compare_smallarms_autocannon.json', 'w'), indent=1)
    for g in ('smallarms', 'autocannon'):
        rs = sorted((r for r in rows if r['group'] == g), key=lambda r: r['heard_db'])
        print('\n== %s (%d cues)' % (g, len(rs)))
        for r in rs:
            print('  %-30s vol %.2f  own %6.1f  stored %6s  heard %6.1f  %s%s' % (
                r['id'], r['cue_volume'], r['own_db'], r['stored_db'], r['heard_db'], r['sound_class'],
                '  MISSING %d' % r['missing'] if r['missing'] else ''))
        lv = [r['heard_db'] for r in rs]
        print('  power mean %.1f dB, median %.1f, range %.1f..%.1f' % (
            10 * math.log10(np.mean([10 ** (v / 10) for v in lv])), float(np.median(lv)), min(lv), max(lv)))


if __name__ == '__main__':
    main()
