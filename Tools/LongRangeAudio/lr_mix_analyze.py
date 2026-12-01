"""Measure lr_verify_mix.py recordings: duck depth, glue effect, ground-ear level.  python lr_mix_analyze.py"""
import json

import numpy as np
import soundfile as sf
from scipy import signal

D = 'D:/UE5Projects/RTS_Survival/Saved/LongRangeAudio/mixcheck/'
import glob
EV = {}
for _f in glob.glob(D + 'events_*.json'):
    EV.update(json.load(open(_f))['events'])


PHASE_ORDER = ['duck_near', 'noduck_near', 'duck_far', 'noglue_near', 'ear_on_zoomout', 'ear_off_zoomout']
_SEG = {}


def split_phases():
    """all_Master.wav holds every phase back to back with ~4 s of silence between them (tails fade in ~3 s)."""
    x, sr = sf.read(D + 'all_Master.wav', always_2d=True)
    m = x.mean(1)
    hop = int(0.05 * sr)
    n = len(m) // hop
    e = 20 * np.log10(np.sqrt(np.mean(m[:n * hop].reshape(n, hop) ** 2, axis=1)) + 1e-12)
    active = e > e.max() - 60
    segs, start, quiet = [], None, 0
    for i, a in enumerate(active):
        if a:
            if start is None:
                start = i
            quiet = 0
        elif start is not None:
            quiet += 1
            if quiet * 0.05 > 0.8:
                segs.append((start, i - quiet + 1))
                start, quiet = None, 0
    if start is not None:
        segs.append((start, n))
    segs = [s for s in segs if (s[1] - s[0]) * 0.05 > 4.0]
    for name, (a, b) in zip(PHASE_ORDER, segs):
        _SEG[name] = (m[max(0, a * hop - int(0.2 * sr)):b * hop], sr)
    print('phase segments found:', len(segs), [round((b - a) * 0.05, 1) for a, b in segs])


def load(name):
    x, sr = sf.read(D + name + '.wav', always_2d=True)
    return x.mean(1), sr


def onsets(x, sr):
    env = np.abs(signal.sosfilt(signal.butter(2, 1500, 'highpass', fs=sr, output='sos'), x))
    w = int(0.003 * sr)
    env = np.convolve(env, np.ones(w) / w, 'same')
    pk, _ = signal.find_peaks(env, height=env.max() * 0.08, distance=int(0.4 * sr))
    return pk / sr


def peak_db(x, sr, t, win=0.15):
    a, b = int(t * sr), int((t + win) * sr)
    seg = x[max(0, a):max(a + 1, b)]
    return 20 * np.log10(np.abs(seg).max() + 1e-9)


def hp(x, sr):
    return signal.sosfilt(signal.butter(4, 2500, 'highpass', fs=sr, output='sos'), x)


def kar_levels(phase):
    """Peak (> 2.5 kHz, where the Kar crack lives) of every Kar shot in the master recording, tagged with seconds
    since the last Tiger shot."""
    x, sr = load(phase + '_Master')
    x = hp(x, sr)
    ev = EV[phase]
    det = onsets(x, sr)
    kar_ev = np.array(ev['kar'])
    n = min(len(det), len(kar_ev))
    # recording started at the phase start; detected onsets map to event times by a fitted offset
    offs = det[:n] - kar_ev[:n]
    off = float(np.median(offs))
    out = []
    for t in kar_ev:
        since = [t - s for s in ev['tiger'] if s <= t]
        out.append((min(since) if since else 99.0, peak_db(x, sr, t + off - 0.02)))
    return out, off


def duck(phase):
    lv, off = kar_levels(phase)
    ducked = [l for s, l in lv if 0.05 <= s <= 0.7]
    free = [l for s, l in lv if s >= 1.6]
    return dict(free_db=round(float(np.mean(free)), 1) if free else None,
                ducked_db=round(float(np.mean(ducked)), 1) if ducked else None,
                depth_db=round(float(np.mean(free) - np.mean(ducked)), 1) if free and ducked else None,
                n_free=len(free), n_ducked=len(ducked), align_offset_s=round(off, 3))


def loud(name):
    x, sr = load(name)
    x = x[int(0.3 * sr):]
    rms = np.sqrt(np.mean(x ** 2) + 1e-12)
    return dict(rms_db=round(float(20 * np.log10(rms)), 1), peak_db=round(float(20 * np.log10(np.abs(x).max() + 1e-9)), 1),
                crest_db=round(float(20 * np.log10((np.abs(x).max() + 1e-9) / rms)), 1))


def main():
    d_on, d_off, d_far = duck('duck_near'), duck('noduck_near'), duck('duck_far')
    res = {
        'ducking ON, Tiger 15 m': d_on,
        'ducking OFF, Tiger 15 m': d_off,
        'ducking ON, Tiger 180 m': d_far,
        'duck depth vs OFF (Kar right after a Tiger shot)': round(d_off['ducked_db'] - d_on['ducked_db'], 1),
        'duck depth vs OFF, Tiger 180 m': round(d_off['ducked_db'] - d_far['ducked_db'], 1),
        'glue+limiter ON': loud('noduck_near_Master'),
        'glue+limiter OFF': loud('noglue_near_Master'),
        'ground ear ON, zoomed out, Kar 30 m': loud('ear_on_zoomout_Master'),
        'ground ear OFF, zoomed out, Kar 30 m': loud('ear_off_zoomout_Master'),
    }
    for k, v in res.items():
        print('%-40s %s' % (k, v))
    json.dump(res, open(D + 'analysis.json', 'w'), indent=1)


if __name__ == '__main__':
    main()
