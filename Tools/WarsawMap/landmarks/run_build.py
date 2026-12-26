"""Entry of the build commandlet: asks the owner's status first, then runs landmarks_build.run()."""
import subprocess

import unreal

STATUS = subprocess.run(['powershell', '-NoProfile', '-File', 'D:/UE5Projects/RTS_Survival/Source/Tools/AgentEditor/status.ps1'],
                        capture_output=True, text=True).stdout.split()
unreal.log('WLMB status %s' % STATUS[:1])
if STATUS[:1] == ['HANDS_OFF']:
    raise SystemExit('the owner keeps agents out')
PATH = 'D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/landmarks/landmarks_build.py'
SPACE = {'__name__': 'landmarks_build'}
exec(compile(open(PATH).read(), PATH, 'exec'), SPACE)
SPACE['run']()
