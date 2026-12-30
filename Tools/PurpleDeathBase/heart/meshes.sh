#!/bin/bash
# Sculpt, bake, store the beat, fill the textures, add the collision hulls. Log: Saved/PurpleFaction/base/heart/build.log
cd D:/UE5Projects/RTS_Survival; T=Source/Tools/PurpleDeathBase/heart; O=Saved/PurpleFaction/base/heart; B=D:/Blender/BlenderSoftware/4.0/blender.exe
$B --background -t 8 --python $T/build_heart.py > $O/build.log 2>&1; grep -E "Error|Traceback|STORED|ERROR" $O/build.log; grep -q HEART_DONE $O/build.log || exit 1
python $T/fill_textures.py && $B --background $O/living_heart.blend --python $T/add_hulls.py 2>&1 | grep -E "Error|Trace|HULLS_DONE"
