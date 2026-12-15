"""Runs one NomadicDeploy editor step (Source/Tools/NomadicDeploy/ue_*.py) in a headless pythonscript commandlet.
The pipeline normally runs them through the shared editor (UECP); these scripts only read their globals, so they
run the same here. Env: MGTOWER_ND_SCRIPT (file name), MGTOWER_ND_VARS (JSON object of globals)."""
import json
import os

import unreal

script = os.environ['MGTOWER_ND_SCRIPT']
variables = json.loads(os.environ.get('MGTOWER_ND_VARS', '{}'))
path = 'D:/UE5Projects/RTS_Survival/Source/Tools/NomadicDeploy/' + script
scope = dict(globals())
scope.update(variables)
scope['__file__'] = path
unreal.log('MGTOWER_ND start ' + script)
try:
    exec(compile(open(path, encoding='utf-8').read(), path, 'exec'), scope)
    unreal.log('MGTOWER_ND done ' + script)
except Exception:
    import traceback
    unreal.log_error('MGTOWER_ND Traceback ' + traceback.format_exc())
