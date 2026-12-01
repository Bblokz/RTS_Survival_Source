"""Long-range IMPACT rollout, step 3b: keep the 4 variations of every far impact close (variant_spread <= 1.6).

  python lr_imp_tune.py [<id> ...]      (default: every spec)

Renders each cue; while its spread is above the limit, drops the source wave whose variation sits furthest from the
others (recorded impacts of one cue can differ a lot: a quiet debris layer next to a big blast) and renders again.
Kept sources go to rollout_impacts/sources.json, which lr_imp_specs.py reads.
"""
import json
import os
import subprocess
import sys

import numpy as np
import soundfile as sf

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import lr_dsp as D  # noqa: E402

IMP = D.LR + 'rollout_impacts/'
HERE = os.path.dirname(os.path.abspath(__file__))
LIMIT = 1.6


def run(*args):
    return subprocess.run([sys.executable, *args], cwd=HERE, capture_output=True, text=True, check=True).stdout


def spread_and_outlier(cid, sources):
    out = IMP + 'out/%s/' % cid
    m = json.load(open(out + 'metrics.json'))['options']['A']
    waves = [sf.read(out + 'A_v%d.wav' % k)[0] for k in range(1, m['variants'] + 1)]
    n = len(waves)
    dist = np.zeros((n, n))
    for i in range(n):
        for j in range(i + 1, n):
            dist[i, j] = dist[j, i] = D.distance(waves[i], waves[j])
    per_src = {}
    for k in range(n):
        per_src.setdefault(sources[k % len(sources)], []).append(dist[k].sum() / (n - 1))
    worst = max(per_src, key=lambda s: np.mean(per_src[s]))
    return m['variant_spread'], worst


def main():
    ids = sys.argv[1:] or sorted(f[:-5] for f in os.listdir(IMP + 'specs') if f.endswith('.json'))
    kept = json.load(open(IMP + 'sources.json')) if os.path.isfile(IMP + 'sources.json') else {}
    for cid in ids:
        spec = json.load(open(IMP + 'specs/%s.json' % cid))
        if spec.get('same_as'):
            continue
        for _ in range(4):
            run('lr_imp_render.py', cid)
            srcs = json.load(open(IMP + 'specs/%s.json' % cid))['sources']
            spread, worst = spread_and_outlier(cid, srcs)
            if spread <= LIMIT or len(srcs) <= 1:
                break
            kept[cid] = [s for s in srcs if s != worst]
            json.dump(kept, open(IMP + 'sources.json', 'w'), indent=1)
            run('lr_imp_specs.py')
            print('  %s: spread %.2f -> drop %s' % (cid, spread, worst))
        print('%-30s spread %.2f sources %d' % (cid, spread, len(srcs)))


if __name__ == '__main__':
    main()
