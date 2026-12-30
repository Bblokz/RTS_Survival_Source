#!/bin/bash
# Movement of the sketch, meshes, skin and movement textures, no Unreal: bash meshes.sh [nobake]     Log: Saved/PurpleFaction/base/knot/build.log
cd D:/UE5Projects/RTS_Survival; T=Source/Tools/PurpleDeathBase/knot; O=Saved/PurpleFaction/base/knot; mkdir -p $O/tex $O/fbx
(cd $T/sketch && python bake.py C) > $O/sketch.log 2>&1 || { tail -5 $O/sketch.log; exit 1; }
grep -n FAIL $O/sketch.log
python $T/movement.py &
D:/Blender/BlenderSoftware/4.0/blender.exe --background -t 5 --python $T/build_knot.py -- "$@" > $O/build.log 2>&1
grep -E "Error|Traceback|UV used|LEVEL|BAKED|KNOT_DONE" $O/build.log; grep -q KNOT_DONE $O/build.log || { tail -15 $O/build.log; exit 1; }
[ "$1" = nobake ] || python $T/fill_skin.py
wait
