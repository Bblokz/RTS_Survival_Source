#!/bin/bash
# go.sh <atlas script name|-> <Atlas|-> <scene> <light> [views]: model, paint, preview
cd D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/guns
BL="D:/Blender/BlenderSoftware/5/Blender5.0.exe"
[ "$1" != - ] && "$BL" -b --factory-startup -P atlas_$1.py 2>&1 | grep -E "^ATLAS|px/m|Error|FAILED|File|hidden" | grep -v "^  .*: 0 hidden"
[ "$2" != - ] && python vg_shade.py $2 | grep -E "PAINTED|Error|rror:"
[ -n "$3" ] && python ../run_locked.py preview vel-guns -- "$BL" -b --factory-startup -P vg_preview.py -- "${@:3}" 2>&1 | grep -E "PIC|Error|Trace|File"
