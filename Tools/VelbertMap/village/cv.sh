#!/bin/sh
# cv.sh "<draft|live> <view,view|all>": camp_view.py through the preview lane
cd /d/UE5Projects/RTS_Survival
python Source/Tools/VelbertMap/run_locked.py preview vel-village -- /d/Blender/BlenderSoftware/5/Blender5.0.exe -b --factory-startup --python Source/Tools/VelbertMap/village/camp_view.py -- $1 2>&1 | grep -E "SAVED|Error|line [0-9]|gave" | cut -c1-300
