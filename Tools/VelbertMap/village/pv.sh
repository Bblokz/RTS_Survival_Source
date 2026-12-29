#!/bin/sh
# pv.sh "<preview.py arguments>": small Blender preview through the shared queue
cd /d/UE5Projects/RTS_Survival
python Source/Tools/VelbertMap/run_locked.py preview vel-village -- /d/Blender/BlenderSoftware/5/Blender5.0.exe -b --factory-startup --python Source/Tools/VelbertMap/village/preview.py -- $1 2>&1 | grep -E "PIECE|SAVED|Error|line [0-9]|run_locked|gave" | cut -c1-300
