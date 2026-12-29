#!/bin/sh
# round.sh <prefix> <views> <lights>: rebuild the kit in Blender, choose the pieces, preview
D:/Blender/BlenderSoftware/4.0/blender.exe -b --factory-startup -P gen_walls.py 2>&1 | grep -E "Error|line [0-9]"
python -B pick.py | cut -c1-70
[ -n "$2" ] && sh pv.sh $1 $2 $3
echo ROUND DONE
