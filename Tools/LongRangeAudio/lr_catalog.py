"""Long-range rollout, step 2 (plain Python): inventory.json -> catalog.json, one entry per launch cue.

Per cue: short id, users, size class (from the launch attenuation most users set), main waves (what the cue plays at
~30 m, i.e. what the distant layer must be built from), existing far waves, cue level, burst-in-one-wave hint.
Run: python lr_catalog.py
"""
import collections
import json
import re

import numpy as np
import soundfile as sf

ROOT = 'D:/UE5Projects/RTS_Survival/Saved/LongRangeAudio/rollout/'
ATT_CLASS = {
    'Att_SmallArms_Launch': 'SmallArms', 'Att_LR_SmallArms_Launch': 'SmallArms',
    'Att_SmallCaliber_Launch': 'SmallCaliber', 'Att_LR_SmallCaliber_Launch': 'SmallCaliber',
    'Att_MediumCaliber_Launch': 'Medium', 'Att_LR_MediumCaliber_Launch': 'Medium',
    'Att_HeavyCaliber_Launch': 'Heavy', 'Att_LR_HeavyCaliber_Launch': 'Heavy',
    'Att_SuperHeavyCaliber_Launch': 'SuperHeavy', 'Att_OffMapArt': 'SuperHeavy',
}
# cues reached only via behaviour overrides / lasers: class by what they replace
EXTRA_CLASS = {
    'BrummbarBarrage': 'SuperHeavy', 'Cue_SmallBarrageImpact': 'Medium', '6belt_Twin30mm_AA_Cue': 'SmallCaliber',
    'Cue_SniperBehLaunch': 'SmallCaliber', 'Cue_MG_Overloaded': 'SmallArms', 'Cue_OverloadMG_Long': 'SmallArms',
    'GunShot_Laser': 'Medium', 'Cue_Fire50MMLaser': 'Heavy', 'Cue_HandHeltLaser_Fire': 'SmallArms',
    'Cue_Pz38_RailSniper_Launch': 'Medium', 'S_FireWeapon_Pak42_APCR_Ambush': 'Heavy',
}
NEAR_PROBE_CM = 3000


def short_id(name):
    s = re.sub(r'^(S_|Cue_)', '', name)
    s = re.sub(r'^(FireWeapon_|Fireweapon_|FIreWeapon_|Fire_|Fire)', '', s)
    s = re.sub(r'_Cue$', '', s)
    return re.sub(r'[^A-Za-z0-9_]', '_', s) or name


def covers(band, d):
    if band is None:
        return True
    fi0, fi1, fo0, fo1, vol = band
    return fi0 <= d <= fo1 and (vol or 0) > 0


def onset_len(path):
    x, sr = sf.read(path, always_2d=True)
    m = np.abs(x.mean(1))
    if m.max() <= 0:
        return 0, 0, 0
    thr = m.max() * 0.08
    i0 = int(np.argmax(m > thr))
    above = np.where(m > m.max() * 0.03)[0]
    # count separate transients (shots) in the wave: 5 ms envelope peaks >= 35 % of max, >= 50 ms apart
    from scipy.signal import find_peaks
    w = max(1, int(0.005 * sr))
    env = np.convolve(m, np.ones(w) / w, mode='same')
    pk, _ = find_peaks(env, height=env.max() * 0.35, distance=int(0.05 * sr), prominence=env.max() * 0.15)
    return round((above[-1] - i0) / sr, 3) if len(above) else 0, round(len(x) / sr, 3), len(pk)


def main():
    inv = json.load(open(ROOT + 'inventory.json'))
    users = collections.defaultdict(list)
    atts = collections.defaultdict(collections.Counter)
    for u in inv['uses']:
        s = u.get('sound_original')
        if not s:
            continue
        users[s].append(u['bp'].split('/')[-1])
        a = str(u.get('attenuation') or '').split('.')[-1]
        if a in ATT_CLASS:
            atts[s][ATT_CLASS[a]] += 1
    cat, ids = [], set()
    for cue, d in sorted(inv['cues'].items()):
        name = cue.split('.')[-1]
        if d.get('error'):
            print('skip', name, d['error'])
            continue
        cls = atts[cue].most_common(1)[0][0] if atts[cue] else EXTRA_CLASS.get(name, 'Medium')
        players = d.get('players', [])
        main = [p for p in players if covers(p['band'], NEAR_PROBE_CM) and p['gain'] > 0]
        far = [p for p in players if p['band'] and p['band'][0] >= 10000 and p['gain'] > 0]
        if not main:
            main = [p for p in players if p['gain'] > 0]
        waves, seen = [], set()
        for p in main:
            f = inv['waves'].get(p['wave'], {}).get('file')
            if f and f not in seen:
                seen.add(f)
                L, dur, shots = onset_len(ROOT + 'src/' + f)
                waves.append(dict(file=f[:-4], gain=p['gain'], pitch=p['pitch'], sounding_s=L, dur_s=dur, shots=shots))
        sid = short_id(name)
        while sid in ids:
            sid += '_b'
        ids.add(sid)
        cat.append(dict(id=sid, cue=cue, cue_name=name, cls=cls, cue_volume=d.get('volume'),
                        users=sorted(set(users[cue])), user_count=len(users[cue]),
                        main_waves=waves,
                        existing_far=sorted({inv['waves'].get(p['wave'], {}).get('file', '')[:-4] for p in far}),
                        burst_in_wave=any(w['shots'] >= 3 for w in waves)))
    json.dump(cat, open(ROOT + 'catalog.json', 'w'), indent=1)
    c = collections.Counter(e['cls'] for e in cat)
    print(len(cat), 'cues', dict(c), 'bursts', sum(e['burst_in_wave'] for e in cat))
    for e in cat:
        print('%-34s %-12s users=%2d waves=%d shots=%s len=%s' % (
            e['id'], e['cls'], e['user_count'], len(e['main_waves']), [w['shots'] for w in e['main_waves']][:4],
            [w['sounding_s'] for w in e['main_waves']][:3]))


if __name__ == '__main__':
    main()
