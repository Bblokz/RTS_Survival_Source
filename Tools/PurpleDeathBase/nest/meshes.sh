#!/bin/bash
# Meshes, skin and movement textures of the Nest, no Unreal ("nobake" keeps the skin). Log: Saved/PurpleFaction/base/nest/build.log
cd D:/UE5Projects/RTS_Survival; T=Source/Tools/PurpleDeathBase/nest; O=Saved/PurpleFaction/base/nest; mkdir -p $O/{fbx,tex,sounds}
D:/Blender/BlenderSoftware/4.0/blender.exe --background -t 6 --python $T/build_nest.py -- "$@" > $O/build.log 2>&1
grep -E "Error|Traceback|UV used|LEVEL|BAKED|NEST_DONE|JOIN|CLIP|EGG" $O/build.log; grep -q NEST_DONE $O/build.log || { tail -15 $O/build.log; exit 1; }
E:/Python11/python.exe $T/nest_textures.py
