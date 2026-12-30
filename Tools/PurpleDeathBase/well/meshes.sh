#!/bin/bash
# Meshes, skin and movement textures of the Worm Well, no Unreal ("nobake" keeps the skin). Log: Saved/PurpleFaction/base/well/build.log
cd D:/UE5Projects/RTS_Survival; T=Source/Tools/PurpleDeathBase/well; O=Saved/PurpleFaction/base/well; mkdir -p $O/{fbx,tex,sounds}
D:/Blender/BlenderSoftware/4.0/blender.exe --background -t 6 --python $T/build_well.py -- "$@" > $O/build.log 2>&1
grep -E "Error|Traceback|UV used|LEVEL|BAKED|WELL_DONE" $O/build.log; grep -q WELL_DONE $O/build.log || { tail -15 $O/build.log; exit 1; }
E:/Python11/python.exe $T/well_textures.py
