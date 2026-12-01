"""Sends airfield_build.py (or airfield_shots.py) to the throwaway Berlin editor with a step call.
    python run_airfield.py <step> [arg ...]          e.g. record r1 / clear r1 / align / berms / dress / save
    python run_airfield.py shots <tag> [view,view,...]"""
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
CMD = os.path.join(HERE, '..', 'berlin_cmd.py')
step = sys.argv[1]
args = sys.argv[2:]
if step == 'shots':
    text = 'SHOT_TAG = %r\n' % (args[0] if args else 'r0')
    # The server namespace persists between requests: always set SHOT_ONLY (None = every view).
    text += 'SHOT_ONLY = %r\n' % (args[1].split(',') if len(args) > 1 else None)
    text += open(os.path.join(HERE, 'airfield_shots.py'), encoding='utf-8').read()
elif step == 'r7':
    text = open(os.path.join(HERE, 'airfield_build.py'), encoding='utf-8').read()
    text += '\n' + open(os.path.join(HERE, 'airfield_round3.py'), encoding='utf-8').read()
    text += '\n' + open(os.path.join(HERE, 'airfield_round7.py'), encoding='utf-8').read()
elif step == 'r3':
    # Round-3 steps (paint, fence, kits) on top of airfield_build.py's helpers.
    text = open(os.path.join(HERE, 'airfield_build.py'), encoding='utf-8').read()
    text += '\n' + open(os.path.join(HERE, 'airfield_round3.py'), encoding='utf-8').read()
    text += '\nrun_round3(%s)\n' % ', '.join(repr(a) for a in args)
else:
    text = open(os.path.join(HERE, 'airfield_build.py'), encoding='utf-8').read()
    text += '\nrun_step(%s)\n' % ', '.join(repr(a) for a in [step] + args)
tmp = os.path.join(HERE, '_req_airfield.py')
open(tmp, 'w', encoding='utf-8').write(text)
sys.exit(subprocess.call([sys.executable, CMD, tmp, '--timeout', '1800']))
