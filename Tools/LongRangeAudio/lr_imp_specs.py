"""Long-range IMPACT rollout, step 2b (plain Python): write rollout_impacts/specs/<id>.json for every catalog cue.

One faithful direction "A" per cue: the impact's own sound, simply far away. Recipes start from the impact class
presets in lr_imp_render.py and are tailored per family:
  explosion  HE / sand / stone / artillery / mortar / bomb blasts: whole blast body kept, the cue's OWN waves pitched
             down and low-passed as the boom bed (not the shared 75mm_Far library), rolling outdoor tail
  metal      kinetic hits on armour: shorter keep, a little more top end so the clang survives, light own-boom
  bounce     ricochets off armour: short, metallic, no boom, short tail (they come in numbers)
  he_bounce  HE shells that bounce still detonate: an explosion with a shorter tail
  auto       autocannon-rate small calibre hits: <= 1.15 s, no boom (voice budget, like launch autocannons)
  scifi      laser / railgun: keeps the tonal/electric character (higher lp, less soften)
Run: python lr_imp_specs.py   (then python lr_imp_render.py --all)
"""
import json
import os
import re

ROOT = 'D:/UE5Projects/RTS_Survival/Saved/LongRangeAudio/rollout_impacts/'

FAMILY = {
    'SmallCaliber_ImpactFlesh': 'auto', 'SmallCaliber_MetalImpact': 'auto', 'SmallCaliber_SandImpact': 'auto',
    'SmallCaliber_StoneImpact': 'auto', 'Aircraft20mm_Impact': 'auto', 'SmallCalibre_Bounce': 'bounce',
    'Fire_Panzerwerfer_Small': 'rocket_small',
    'MediumCaliber_SandImpact': 'explosion', 'MediumCaliber_StoneImpact': 'explosion',
    'Explosion_GeneralMedium': 'explosion', 'SmallBarrageImpact': 'explosion',
    'MediumCaliber_MetalImapact': 'metal', 'MediumCalibreBounce': 'bounce', 'MolotovImpact': 'molotov',
    'LaserImpact_Short_1': 'laser',
    'Artillery_Impact': 'explosion', 'Artillery_SandImpact': 'explosion', 'Artillery_StoneImpact': 'explosion',
    'HeavyCaliber_DefaultImpact': 'explosion', 'HeavyCaliber_SandImpact': 'explosion',
    'HeavyCaliber_StoneImpact': 'explosion', 'Artillery_MetalImpact': 'metal', 'HeavyCaliber_MetalImpact': 'metal',
    'HeavyCalibreBounce': 'bounce', 'SuperHeavyCalibre_Bounce': 'bounce', 'LightRailGun_Bounce': 'rail_bounce',
    'RailunImpact': 'railgun',
    '120MM_MortarImpact': 'explosion', 'Railway_Impact': 'explosion', 'SmallRocket_Imapct': 'explosion',
    'SuperHeavyCaliber_StoneImpact': 'explosion', 'SuperHeavy_SandImpact': 'explosion',
    'ViolentExplosion': 'explosion', 'BrummbarImpact': 'explosion', 'SturmTiger_Impact': 'explosion',
    'SuperHeavy_MetalImpact': 'metal', 'MediumBomb_MetalImpact': 'explosion', 'MediumBomb_SandImpact': 'explosion',
    'MediumBomb_StoneImpact': 'explosion', 'ShrapnelExplDefault': 'explosion', 'ShrapnelExplStone': 'explosion',
    'ShrapnellExpl_Metal': 'metal', 'BrummbarBounce': 'he_bounce', 'HeavyCalibre_Bounce_HE': 'he_bounce',
    'MediumCalibre_HEBounce': 'he_bounce', 'SuperHeavyCalibre_HEBounce': 'he_bounce',
}
SAME_AS = {'Sdkfz250_37_MetalImpact': 'MediumCaliber_MetalImapact', 'Sdkfz250_37_SandImpact': 'MediumCaliber_SandImpact',
           'Sdkfz250_37_StoneImpact': 'MediumCaliber_StoneImpact', 'Bounce_Sdkfz250_37': 'MediumCalibreBounce'}
# boom bed gain (dB) from the cue's own waves, per class, for explosions
BOOM_DB = {'SmallCaliber': -12, 'Medium': -9, 'Heavy': -7, 'SuperHeavy': -6}
BOOM_LP = {'SmallCaliber': 600, 'Medium': 500, 'Heavy': 450, 'SuperHeavy': 400}
# per-cue tweaks on top of the family recipe
TWEAK = {
    'ViolentExplosion': dict(keep=1.6, fade=0.9, total=5.6),     # bomb: debris onsets for 1.3 s in the wave
    'SturmTiger_Impact': dict(keep=1.8, fade=1.0, total=5.8),    # 38 cm rocket mortar: long rumbling blast
    'Railway_Impact': dict(keep=1.4, fade=0.9, total=5.4),       # railway howitzer
    'SmallRocket_Imapct': dict(keep=0.7, total=4.0),
    'BrummbarImpact': dict(keep=1.0, total=4.8),
    'Explosion_GeneralMedium': dict(keep=0.7),
}
# source waves the far layer is built from when not all of the cue's waves (lr_imp_tune.py drops outliers so the 4
# variations stay close; the Molotov cue MIXES a glass smash over a fireball: far away only the fireball carries)
SOURCES = json.load(open(ROOT + 'sources.json')) if os.path.isfile(ROOT + 'sources.json') else {}
SOURCES.setdefault('MolotovImpact', ['rocket_tank_fireball_blast_projectile1', 'rocket_tank_fireball_blast_projectile3',
                                     'rocket_tank_fireball_blast_projectile5'])
NICE = {
    'SmallCaliber': 'small calibre (20-37 mm)', 'Medium': 'medium calibre (37-76 mm)',
    'Heavy': 'heavy calibre (75-90 mm)', 'SuperHeavy': 'super heavy (100 mm+, howitzers, mortars, bombs)',
}
BLURB = {
    'explosion': 'Deep far-off blast whose low rumble rolls on across the field',
    'metal': 'Dull far clang of a shell striking armour, with a short rumble after it',
    'bounce': 'Short, muffled metallic ricochet from far away',
    'he_bounce': 'A far blast from a shell that glanced off and still went off',
    'auto': 'Short dull thuds of small cannon rounds landing far away',
    'rocket_small': 'Quick far-off rocket blasts with a short rumble',
    'molotov': 'Far glass smash and a soft burst of flame',
    'laser': 'Far electric zap that keeps its ring',
    'railgun': 'Far sharp crack of a rail slug hitting, with a short rumble',
    'rail_bounce': 'Thin far whine of a rail slug glancing off armour',
}


def label_of(cid):
    s = cid.replace('Imapct', 'Impact').replace('Calibre', 'Caliber').replace('_', ' ')
    s = re.sub(r'([a-z])([A-Z])', r'\1 \2', s)
    return s.strip()


def recipe(fam, cls, srcs):
    if fam == 'explosion':
        return dict(boom=dict(srcs=srcs, gain_db=BOOM_DB[cls], lp=BOOM_LP[cls], pitch=0.82, delay=0.018))
    if fam == 'he_bounce':
        r = dict(keep=0.6, fade=0.4, boom=dict(srcs=srcs, gain_db=BOOM_DB[cls] - 2, lp=BOOM_LP[cls], pitch=0.85,
                                                delay=0.015))
        r['total'] = {'Medium': 2.6, 'Heavy': 3.0, 'SuperHeavy': 3.4}[cls]
        return r
    if fam == 'metal':
        return dict(keep=0.45, fade=0.35, lp={'Medium': 1900, 'Heavy': 1700, 'SuperHeavy': 1500}[cls], soften=5,
                    boom=dict(srcs=srcs, gain_db=BOOM_DB[cls] - 4, lp=BOOM_LP[cls], pitch=0.85, delay=0.015),
                    total={'Medium': 2.6, 'Heavy': 3.0, 'SuperHeavy': 3.6}[cls])
    if fam == 'bounce':
        t = {'SmallCaliber': 0.9, 'Medium': 1.4, 'Heavy': 1.8, 'SuperHeavy': 2.0}[cls]
        return dict(keep=0.2 if cls == 'SmallCaliber' else 0.32, fade=0.15 if cls == 'SmallCaliber' else 0.25,
                    lp={'SmallCaliber': 2600, 'Medium': 2300, 'Heavy': 2100, 'SuperHeavy': 2000}[cls], soften=4,
                    hp=60, boom=None, sub=None, total=t,
                    ir=dict(t60_low=min(1.6, t * 0.8), t60_high=0.35, length=t * 0.85, predelay=0.025),
                    echoes=[[0.32, -12, 1000]])
    if fam == 'auto':
        return dict(keep=0.2, fade=0.12, total=1.15, boom=None)
    if fam == 'rocket_small':
        # Panzerwerfer salvo rockets: impacts land in a quick salvo -> short, like an autocannon round, a bit fuller
        return dict(keep=0.35, fade=0.25, lp=1700, total=1.5, boom=dict(srcs=srcs, gain_db=-12, lp=550, pitch=0.85),
                    ir=dict(t60_low=1.2, t60_high=0.4, length=1.4, predelay=0.03), echoes=[[0.35, -11, 900]])
    if fam == 'molotov':
        return dict(keep=0.5, fade=0.35, lp=2400, soften=3, total=1.8, boom=None,
                    ir=dict(t60_low=1.2, t60_high=0.45, length=1.6, predelay=0.03), echoes=[[0.4, -12, 1100]])
    if fam == 'laser':
        return dict(keep=0.6, fade=0.4, lp=3500, hp=60, soften=2, total=1.9, boom=None,
                    ir=dict(t60_low=1.3, t60_high=0.6, length=1.7, predelay=0.03), echoes=[[0.4, -11, 1600]])
    if fam == 'railgun':
        return dict(keep=0.7, fade=0.5, lp=2600, soften=4, total=3.2,
                    boom=dict(srcs=srcs, gain_db=-10, lp=500, pitch=0.85, delay=0.015))
    if fam == 'rail_bounce':
        return dict(keep=0.35, fade=0.25, lp=3200, hp=80, soften=3, total=1.6, boom=None,
                    ir=dict(t60_low=1.2, t60_high=0.5, length=1.4, predelay=0.025), echoes=[[0.35, -12, 1400]])
    raise ValueError(fam)


def main():
    cat = json.load(open(ROOT + 'catalog.json'))
    os.makedirs(ROOT + 'specs', exist_ok=True)
    for e in cat:
        cid, cls = e['id'], e['cls']
        path = ROOT + 'specs/%s.json' % cid
        users = ', '.join(e['users'][:6]) + (' ...' if len(e['users']) > 6 else '')
        if cid in SAME_AS:
            json.dump(dict(id=cid, same_as=SAME_AS[cid], label=label_of(cid),
                           about='Plays the same waves as %s; reuses its far layer. Users: %s' % (SAME_AS[cid], users)),
                      open(path, 'w'), indent=1)
            continue
        fam = FAMILY[cid]
        srcs = SOURCES.get(cid) or [w['file'] for w in e['main_waves']]
        r = recipe(fam, cls, srcs[:1] if fam in ('explosion', 'he_bounce', 'metal') else srcs)
        r.update(TWEAK.get(cid, {}))
        pattern = {'shots': 4, 'interval': 0.22} if fam in ('auto', 'rocket_small') else {'shots': 1, 'interval': 0.0}
        spec = dict(id=cid, family=fam, label=label_of(cid),
                    about='%s impact (%s). %d users: %s' % (NICE[cls], fam.replace('_', ' '), e['user_count'], users),
                    preview_pattern=pattern, sources=srcs,
                    options=[dict(key='A', name='Faithful far', blurb=BLURB[fam], recipe=r)])
        json.dump(spec, open(path, 'w'), indent=1)
    print('specs written:', len(cat))


if __name__ == '__main__':
    main()
