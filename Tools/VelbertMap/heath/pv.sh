#!/bin/sh
# pv.sh <prefix> <views> <night|day|both>: preview through the queue
python D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/run_locked.py preview vel-heath -- D:/Blender/BlenderSoftware/4.0/blender.exe -b --python-exit-code 3 ${4:-V:/RR_Velbert/blender/heath/walls.blend} -P D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/heath/${5:-preview_walls.py} -- $1 $2 $3 2>&1 | grep -E "PREVIEW|Error|Traceback|line [0-9]|run_locked"
