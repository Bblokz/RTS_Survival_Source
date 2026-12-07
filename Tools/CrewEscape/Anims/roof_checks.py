"""System python: numeric checks on Saved/CrewEscape/Anims/author_roof.json (roof emerge agent).
  python roof_checks.py [step=3]
Prints per clip: length, seam, last root, a compact component-space table, roof-plate crossings far from the hatch
(TurretTop/HullTop: a key bone between 25 cm under and 5 cm over the rim more than 32 cm from the socket), and
planted-contact drift (a hand or foot that stays within 1.5 cm/frame of speed for 4+ frames: how far it creeps).
"""
import json
import math
import sys

STEP = int(sys.argv[1]) if len(sys.argv) > 1 else 3
data = json.load(open('D:/UE5Projects/RTS_Survival/Saved/CrewEscape/Anims/author_roof.json'))
PLATE_BONES = ['head', 'hand_l', 'hand_r', 'pelvis', 'spine_03', 'foot_l', 'foot_r', 'calf_l', 'calf_r']


def fmt(v):
    return '(%6.1f %6.1f %6.1f)' % tuple(v)


for kind, info in data['clips'].items():
    rows = info['table']
    print('=' * 20, kind, 'frames', info['frames'], 'len', info['length'], 'saved', info['saved'], 'ik', info.get('ik_ok'))
    print('  seams', info['seams'], 'to JumpOff(start)', info['seam_to_jumpoff'])
    print('  root_track first/last', info['root_track'][0], info['root_track'][-1])
    for row in rows[::STEP] + ([rows[-1]] if (len(rows) - 1) % STEP else []):
        print('  f%3d root%s pel%s head%s hl%s hr%s fl%s fr%s' % (
            row['f'], fmt(row['root']), fmt(row['pelvis']), fmt(row['head']), fmt(row['hand_l']),
            fmt(row['hand_r']), fmt(row['foot_l']), fmt(row['foot_r'])))
    if kind in ('TurretTop', 'HullTop'):
        bad = []
        for row in rows:
            for b in PLATE_BONES:
                x, y, z = row[b]
                if -25 < z < 5 and math.hypot(x, y) > 32:
                    bad.append((row['f'], b, round(math.hypot(x, y)), round(z)))
        print('  plate crossings >32cm from socket:', len(bad), bad[:12])
    for b in ['hand_l', 'hand_r', 'foot_l', 'foot_r']:
        run = []
        runs = []
        for i in range(1, len(rows)):
            a, c = rows[i - 1][b], rows[i][b]
            speed = math.dist(a, c)
            if speed < 1.5:
                run.append(i)
            else:
                if len(run) >= 4:
                    runs.append(run)
                run = []
        if len(run) >= 4:
            runs.append(run)
        out = []
        for r in runs:
            s, e = rows[r[0] - 1][b], rows[r[-1]][b]
            out.append('f%d-%d drift %.1f at z %.0f' % (r[0] - 1, r[-1], math.dist(s, e), s[2]))
        print('  contacts', b, out)
