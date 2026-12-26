"""Entry of the texture commandlet: imports the two pictures of lmk_textures_gen.py again and saves nothing else."""
import subprocess

import unreal

STATUS = subprocess.run(['powershell', '-NoProfile', '-File', 'D:/UE5Projects/RTS_Survival/Source/Tools/AgentEditor/status.ps1'],
                        capture_output=True, text=True).stdout.split()
unreal.log('WLMB status %s' % STATUS[:1])
if STATUS[:1] not in (['AWAY'], ['WORKING']):
    raise SystemExit('the owner is playing or keeps agents out')
PATH = 'D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/landmarks/landmarks_build.py'
SPACE = {'__name__': 'landmarks_build'}
exec(compile(open(PATH).read(), PATH, 'exec'), SPACE)
SPACE['textures']()
unreal.log('WLMB TEXTURES DONE')
