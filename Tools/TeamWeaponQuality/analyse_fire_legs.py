"""Summarises RTS_TWQC fire_legs lines (TeamWeaponRecoilProbe) from -TWQualityCrewAnims runs.

Usage: python analyse_fire_legs.py <log> [<log> ...]   (Saved/Logs/TWCrewAnims_<label>.log)
Per gun over all shots: the worst movement of any leg / trail / wheel bone while the fire montage played (component
space, vs the settled pose before the shot; should be ~0), and the barrel recoil seen by the game: peak travel back
along the barrel (world cm, mesh frame), time to peak, time back to within 5 % of rest.
LEG_FAIL_CM: a leg moving more than this (cm + 2 cm per degree) during a shot fails.
"""
import re
import sys
from collections import defaultdict

LEG_FAIL_CM = 2.0


def parse_curve(text):
    out = []
    for item in text.strip(';').split(';'):
        if ':' in item:
            t, v = item.split(':')
            out.append((float(t), float(v)))
    return out


def main(paths):
    shots = defaultdict(list)
    for path in paths:
        for line in open(path, encoding='utf-8', errors='replace'):
            if 'RTS_TWQC fire_legs' not in line:
                continue
            subject = re.search(r'subject=(\S+)', line).group(1)
            vals = dict(re.findall(r'(\w+)=([^\s]+)', line))
            shots[subject].append(dict(montage=vals.get('montage'), bone=vals.get('bone'),
                                       leg=float(vals['peak_cm']) + 2.0 * float(vals['peak_deg']),
                                       leg_cm=float(vals['peak_cm']), leg_deg=float(vals['peak_deg']),
                                       back=float(vals['barrel_back_cm']), curve=parse_curve(vals.get('curve', ''))))
    fails = 0
    print(f"{'gun':26} {'shots':>5} {'montage':28} {'worst leg (bone cm deg)':>30} {'barrel cm':>9} {'t_peak':>6} {'t_back':>6}")
    for subject, rows in sorted(shots.items()):
        worst = max(rows, key=lambda r: r['leg'])
        best_curve = max(rows, key=lambda r: len(r['curve']))
        curve = best_curve['curve']
        t_peak = t_back = float('nan')
        if curve:
            pk = max(range(len(curve)), key=lambda i: abs(curve[i][1]))
            t_peak = curve[pk][0]
            peak = abs(curve[pk][1])
            back = next((curve[i][0] for i in range(pk, len(curve)) if abs(curve[i][1]) <= 0.05 * peak), float('nan'))
            t_back = back
        status = 'FAIL' if worst['leg'] > LEG_FAIL_CM else 'ok'
        fails += status == 'FAIL'
        print(f"{subject.replace('Squad_', ''):26} {len(rows):5d} {str(worst['montage'])[:28]:28} "
              f"{worst['bone'] + ' %.2f %.2f' % (worst['leg_cm'], worst['leg_deg']):>30} "
              f"{max(abs(r['back']) for r in rows):9.1f} {t_peak:6.2f} {t_back:6.2f}  {status}")
    print(f"\nRESULT legs {'PASS' if not fails else 'FAIL'}: {len(shots)} guns, {fails} with legs moving > {LEG_FAIL_CM} "
          f"during a shot")


if __name__ == '__main__':
    main(sys.argv[1:])
