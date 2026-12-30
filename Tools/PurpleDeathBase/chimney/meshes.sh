#!/bin/bash
# Movement of the sketch, meshes, skin and movement textures, no Unreal. Log: Saved/PurpleFaction/base/chimney/build.log
cd D:/UE5Projects/RTS_Survival; T=Source/Tools/PurpleDeathBase/chimney; O=Saved/PurpleFaction/base/chimney; mkdir -p $O/tex
python $T/sketch/bake.py C > $O/sketch.log 2>&1 || { tail -5 $O/sketch.log; exit 1; }
grep -n "false" $O/sketch.log
D:/Blender/BlenderSoftware/4.0/blender.exe --background -t 5 --python $T/build_chimney.py -- "$@" > $O/build.log 2>&1
grep -E "Error|Traceback|UV used|LEVEL|BAKED|EMPTY|CHIMNEY_DONE" $O/build.log; grep -q CHIMNEY_DONE $O/build.log || { tail -15 $O/build.log; exit 1; }
[ "$1" = nobake ] || python $T/fill_skin.py
python $T/movement.py
