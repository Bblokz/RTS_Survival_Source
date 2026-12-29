"""sound_check.py <game.log>: did every fall play its sounds, and how did sounds end that had to make room? (run_show.sh with SOUND=1)
The probe hears from its own camera and falls are silent beyond 60 m: put -RTSRuinFallEye among the houses, a few metres up.
Not with -nullrhi: the engine places the ear while it draws, without graphics it stays at the zero point of the map."""
import collections, re, sys
L = open(sys.argv[1], encoding='utf-8', errors='replace').read().splitlines()
size = lambda area: 'S' if area < 10 else 'M' if area < 26 else 'L'
falls, want, new, evict, far, other = collections.Counter(), collections.Counter(), collections.Counter(), collections.Counter(), collections.Counter(), collections.Counter()
ours = re.compile(r'RuinFall_\w+|Cue_LargeBuilding_Collapse\b')
odd = []
for l in L:
    if m := re.search(r'FALL house=(\S+) section=\d+ cause=(\w+) area=(\d+)', l):
        falls[size(int(m[3])), m[2]] += 1
    elif m := re.search(r'LogRuinFall: Verbose: sound (\S+) for (\d+) m2', l):
        want[m[1]] += 1
    elif ours.search(l) and 'LogAudio' in l:
        name = re.search(r'(\w*RuinFall_\w+|Cue_LargeBuilding_Collapse)', l)[1]
        if 'New ActiveSound not created' in l or 'Sound not played for out of range' in l: far[name] += 1
        elif 'Virtualizing' in l: other[name] += 1
        elif 'New ActiveSound' in l: new[name] += 1
        elif 'Evicting' in l: evict[name] += 1
        elif len(odd) < 8: odd.append(l[:220])
print('falls by size and cause', dict(falls))
print('%-32s %6s %7s %6s %9s %7s' % ('sound', 'asked', 'started', 'far', 'displaced', 'refused'))
for n in sorted(want):
    print('%-32s %6d %7d %6d %9d %7d' % (n, want[n], new[n], far[n], evict[n], want[n] - new[n] - far[n]))
print('made virtual', dict(other)); print('other lines', *odd, sep='\n  ')
