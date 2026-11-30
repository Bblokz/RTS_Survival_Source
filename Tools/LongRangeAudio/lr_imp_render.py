"""Long-range IMPACT rollout, step 3: render the distant ("far layer") version of every impact cue.

  python lr_imp_render.py <id> [<id> ...] | --all        render rollout_impacts/specs/<id>.json
  python lr_imp_render.py --peek <stem> [...]            lr_peek on impact source waves
  python lr_imp_render.py --classes                      write rollout_impacts/classes.json for the Unreal build

Same DSP and spec format as the launch rollout (docstring of lr_rollout_render.py); this wrapper only points it at
Saved/LongRangeAudio/rollout_impacts/ (catalog, specs, out, web), puts the exported impact waves first on the wave search
path and swaps in IMPACT presets. Impacts have one direction only ("A": the impact's own sound, simply far away).
Distance classes (near fade-out / far fade-in / long-range curve / LPF) are the launch classes, so a shell's impact is
heard as far as its gun.
Extra spec key (impacts): "same_as": "<other id>"  this cue plays the other cue's waves at the same volume, so it reuses
that far cue (no render).
"""
import json
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import lr_dsp as D  # noqa: E402
import lr_rollout_render as R  # noqa: E402

IMP = D.LR + 'rollout_impacts/'
D.SRC_DIRS.insert(0, IMP + 'src/')
R.ROOT = IMP

# Faithful far impacts. Explosions keep the blast body (longer keep than a muzzle report), their own low end as the
# boom bed (set per spec: boom.srcs = the cue's own waves, pitched down and low-passed) and a rolling outdoor tail.
R.CLASS_PRESETS = {
    'SmallCaliber': dict(keep=0.18, fade=0.12, hp=80, lp=1900, soften=5, wet=0.9, dry=0.7, total=1.15,
                         ir=dict(t60_low=0.9, t60_high=0.35, length=1.1, predelay=0.025),
                         echoes=[[0.3, -11, 1000]], boom=None),
    'Medium': dict(keep=0.6, fade=0.45, hp=35, lp=1500, soften=6, wet=1.0, dry=0.75, total=3.2,
                   ir=dict(t60_low=2.2, t60_high=0.65, length=2.8, predelay=0.035),
                   echoes=[[0.45, -9, 850], [1.1, -14, 600]], boom=None),
    'Heavy': dict(keep=0.8, fade=0.55, hp=28, lp=1300, soften=6, wet=1.0, dry=0.75, total=3.8,
                  ir=dict(t60_low=2.8, t60_high=0.75, length=3.4, predelay=0.04),
                  echoes=[[0.55, -8, 800], [1.3, -13, 550]], boom=None),
    'SuperHeavy': dict(keep=1.0, fade=0.7, hp=22, lp=1100, soften=6, wet=1.0, dry=0.8, total=4.8,
                       ir=dict(t60_low=3.4, t60_high=0.85, length=4.2, predelay=0.05),
                       echoes=[[0.7, -7, 700], [1.6, -12, 500], [2.6, -17, 400]], boom=None,
                       sub=dict(freq=36, decay=0.55, gain_db=-13)),
}


def write_classes():
    out = {k: dict(near_out=list(v['near_out']), far_in=list(v['far_in']), att=[list(a) for a in v['att']],
                   lpf=list(v['lpf'])) for k, v in R.CLASSES.items() if k != 'SmallArms'}
    json.dump(dict(range_scale=R.RANGE_SCALE, classes=out), open(IMP + 'classes.json', 'w'), indent=1)
    print('wrote', IMP + 'classes.json')


def main():
    args = sys.argv[1:]
    if args[:1] == ['--peek']:
        import lr_peek
        sys.argv = ['lr_peek'] + args[1:]
        lr_peek.main()
        return
    if args == ['--classes']:
        write_classes()
        return
    catalog = {e['id']: e for e in json.load(open(IMP + 'catalog.json'))}
    if args == ['--all']:
        args = sorted(f[:-5] for f in os.listdir(IMP + 'specs') if f.endswith('.json'))
    for cid in args:
        spec = json.load(open(IMP + 'specs/%s.json' % cid))
        if spec.get('same_as'):
            print('%s -> same far cue as %s' % (cid, spec['same_as']))
            continue
        m = R.render(cid, catalog)
        o = m['options']['A']
        print('%-30s [%-12s] near %6.1f dB | gain %.2f ring %.1fs len %.2fs cen %4d Hz sub %.2f spread %.2f' % (
            cid, m['cls'], m['near_kw_db'], o['far_gain'], o['ring_s'], o['len_s'], o['centroid_hz'],
            o['sub150_share'], o['variant_spread']))


if __name__ == '__main__':
    main()
