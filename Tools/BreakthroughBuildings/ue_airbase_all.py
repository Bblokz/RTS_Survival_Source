"""Materials, import, AnimBP and read-back of the Breakthrough Airbase in one commandlet (ue_locked.sh)."""
import traceback

import unreal

HERE = 'D:/UE5Projects/RTS_Survival/Source/Tools/BreakthroughBuildings/'
for step in ('ue_airbase_materials.py', 'ue_airbase_import.py', 'ue_airbase_animbp.py', 'ue_airbase_readback.py'):
    try:
        exec(compile(open(HERE + step, encoding='utf-8').read(), step, 'exec'), {'__name__': step})
    except Exception:
        unreal.log('RESULT STEP_FAILED %s %s' % (step, traceback.format_exc()[-700:].replace('\n', ' | ')))
        if step in ('ue_airbase_materials.py', 'ue_airbase_import.py'):
            break
unreal.log('RESULT ALL_DONE')
