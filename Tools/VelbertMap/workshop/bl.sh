#!/bin/bash
# bash bl.sh <script.py> [args]: Blender 5 through the preview slot, short log
D=D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap
B="$(ls /d/Blender/BlenderSoftware/5/blender.exe /d/Blender/BlenderSoftware/5/Blender5.0.exe 2>/dev/null | head -1)"
S=$1; shift
python $D/run_locked.py preview vel-workshop -- "$(cygpath -m "$B")" -b --factory-startup --python-exit-code 3 --python $D/workshop/$S -- "$@" 2>&1 | grep -v "^Fra:\|^Saved\|^ Time\|^$\|Blender quit\|FBX export\|Read prefs" | tail -40
