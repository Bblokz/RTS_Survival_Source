"""Entry of the build commandlet: asks the owner's status first, then runs landmarks_build.run().
LMK_BUILD=sky in the environment: only the skyline."""
import os
import subprocess

import unreal

STATUS = subprocess.run(['powershell', '-NoProfile', '-File', 'D:/UE5Projects/RTS_Survival/Source/Tools/AgentEditor/status.ps1'],
                        capture_output=True, text=True).stdout.split()
unreal.log('LMKB status %s' % STATUS[:1])
if STATUS[:1] == ['HANDS_OFF']:
    raise SystemExit('the owner keeps agents out')
SPACE = {'__name__': 'landmarks_build'}
PATH = 'D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/landmarks/landmarks_build.py'
exec(compile(open(PATH).read(), PATH, 'exec'), SPACE)
REPORT, KIT = SPACE['REPORT'], SPACE['KIT'] + 'landmarks_kit.json'
if os.environ.get('LMK_BUILD') == 'sky':
    SPACE['run'](sky_only=True)
elif os.path.exists(REPORT) and os.path.getmtime(REPORT) > max(os.path.getmtime(p) for p in (KIT, PATH, PATH.replace('landmarks_build.py', 'materials.json'))):
    unreal.log('LMKB up to date, nothing to build')
else:
    SPACE['run']()
