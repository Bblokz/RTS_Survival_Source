"""Runs several NomadicDeploy editor steps (Source/Tools/NomadicDeploy/ue_*.py) in ONE headless pythonscript
commandlet, for the wall gun platforms. The pipeline normally runs them through the shared editor (UECP); the scripts
only read their globals. Env WP_ND_JOBS = path of a JSON list [[script, {globals}], ...].
   run_wp.sh wp_nd_batch.py WP_ND_JOBS=D:/.../jobs.json      -> WP_ND lines in the log"""
import json
import os
import traceback

import unreal

HERE = 'D:/UE5Projects/RTS_Survival/Source/Tools/NomadicDeploy/'
jobs = json.load(open(os.environ['WP_ND_JOBS']))
failed = 0
for script, variables in jobs:
    path = HERE + script
    scope = {'__name__': '__wp_nd__', '__file__': path, 'unreal': unreal}
    scope.update(variables)
    unreal.log('WP_ND start %s %s' % (script, json.dumps(variables)[:200]))
    try:
        exec(compile(open(path, encoding='utf-8').read(), path, 'exec'), scope)
        unreal.log('WP_ND done ' + script)
    except Exception:
        failed += 1
        unreal.log_error('WP_ND Traceback ' + script + ' ' + traceback.format_exc())
unreal.log('WP_ND finished jobs=%d failed=%d' % (len(jobs), failed))
