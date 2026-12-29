#!/bin/sh
# pv.sh "<out,lie,n,state,mode,view,glow;...>"   small previews through the queue
python D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/run_locked.py preview vel-decoy -- D:/Blender/BlenderSoftware/5/Blender5.0.exe -b --factory-startup --python D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/decoy/preview.py -- "$1" 2>&1 | grep -E 'BUILT|RENDERED|Error|line |busy|wait|Trace'
