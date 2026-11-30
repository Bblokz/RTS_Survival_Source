"""Long-range IMPACT rollout, step 2 (plain Python): rollout_impacts/inventory.json -> catalog.json, one entry per
non-small-arms impact cue.

Size class = the impact attenuation most "Make Weapon VFX" users set (small arms attenuations ignored: those weapons
never get impact far layers, see UFarLaunchAudioDataAsset::ImpactAttenuationsWithoutFarLayer). Cues reached only
through behaviour/bomb/laser dependencies get their class from DEP_CLASS. Small arms cues (EXCLUDE) are left out.
Run: python lr_imp_catalog.py
"""
import collections
import json
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import lr_catalog as LC  # noqa: E402

ROOT = 'D:/UE5Projects/RTS_Survival/Saved/LongRangeAudio/rollout_impacts/'
ATT_CLASS = {
    'Att_SmallCaliber_WeaponImpact': 'SmallCaliber', 'Att_MediumCaliber_WeaponImpact': 'Medium',
    'Att_HeavyCaliber_WeaponImpact': 'Heavy', 'Att_SuperHeavyCaliber_WeaponImpact': 'SuperHeavy',
    'Att_SpecialWeapon': 'SuperHeavy',
}
SMALL_ARMS_ATT = ('Att_SmallArms_WeaponImpact', 'Att_SmallArms_WeaponImpactShock')
EXCLUDE = re.compile(r'^(Cue_SmallArms_|Cue_SpecialBullet_)')
# cues found only as Blueprint dependencies (behaviours, bombers, lasers, aircraft gun audio): class by owner
DEP_CLASS = {
    'Cue_Aircraft20mm_Impact': 'SmallCaliber', 'Cue_Artillery_Impact': 'Heavy', 'Cue_LaserImpact_Short_1': 'Medium',
    'Cue_SmallBarrageImpact': 'Medium', 'Cue_ViolentExplosion': 'SuperHeavy',
    # bomb component impacts (Stuka, ME4, ME5) and the shrapnel-round behaviour (100 mm), see lr_imp_inventory3.py
    'MediumBomb_MetalImpact': 'SuperHeavy', 'Cue_MediumBomb_SandImpact': 'SuperHeavy',
    'Cue_MediumBomb_StoneImpact': 'SuperHeavy', 'S_ShrapnelExplDefault': 'Heavy', 'S_ShrapnelExplStone': 'Heavy',
    'S_ShrapnellExpl_Metal': 'Heavy',
}
NEAR_PROBE_CM = 1500


def short_id(name):
    s = re.sub(r'^(S_|Cue_)', '', name)
    s = re.sub(r'_Cue$', '', s)
    return re.sub(r'[^A-Za-z0-9_]', '_', s) or name


def main():
    inv = json.load(open(ROOT + 'inventory.json'))
    users = collections.defaultdict(set)
    roles = collections.defaultdict(collections.Counter)
    atts = collections.defaultdict(collections.Counter)
    small_arms_users = collections.defaultdict(set)
    for u in inv['uses']:
        s = u['sound']
        bp = u['bp'].split('/')[-1]
        users[s].add(bp)
        roles[s][u['role']] += 1
        if u['kind'] != 'make_weapon_vfx':
            continue
        a = str(u.get('attenuation') or '').split('.')[-1]
        if a in SMALL_ARMS_ATT:
            small_arms_users[s].add(bp)
        elif a in ATT_CLASS:
            atts[s][ATT_CLASS[a]] += 1
    cat, ids = [], set()
    for cue, d in sorted(inv['cues'].items(), key=lambda kv: kv[0].split('.')[-1]):
        name = cue.split('.')[-1]
        if d.get('error') or EXCLUDE.match(name):
            continue
        if atts[cue]:
            cls = atts[cue].most_common(1)[0][0]
        elif name in DEP_CLASS:
            cls = DEP_CLASS[name]
        else:
            print('no class', name)
            continue
        players = d.get('players', [])
        main = [p for p in players if LC.covers(p['band'], NEAR_PROBE_CM) and p['gain'] > 0] or \
            [p for p in players if p['gain'] > 0]
        waves, seen = [], set()
        for p in main:
            f = inv['waves'].get(p['wave'], {}).get('file')
            if f and f not in seen and os.path.isfile(ROOT + 'src/' + f):
                seen.add(f)
                length, dur, shots = LC.onset_len(ROOT + 'src/' + f)
                waves.append(dict(file=f[:-4], gain=p['gain'], pitch=p['pitch'], sounding_s=length, dur_s=dur,
                                  shots=shots))
        sid = short_id(name)
        while sid in ids:
            sid += '_b'
        ids.add(sid)
        cat.append(dict(id=sid, cue=cue, cue_name=name, cls=cls, cue_volume=d.get('volume'),
                        class_votes=dict(atts[cue]), roles=dict(roles[cue]),
                        small_arms_users=sorted(small_arms_users[cue]),
                        users=sorted(users[cue]), user_count=len(users[cue]), main_waves=waves,
                        bands=sorted({str(p['band']) for p in players})))
    json.dump(cat, open(ROOT + 'catalog.json', 'w'), indent=1)
    c = collections.Counter(e['cls'] for e in cat)
    print(len(cat), 'cues', dict(c))
    for e in cat:
        print('%-30s %-12s votes=%-40s waves=%d len=%s dur=%s' % (
            e['id'], e['cls'], e['class_votes'], len(e['main_waves']),
            [w['sounding_s'] for w in e['main_waves']][:6], [w['dur_s'] for w in e['main_waves']][:6]))


if __name__ == '__main__':
    main()
