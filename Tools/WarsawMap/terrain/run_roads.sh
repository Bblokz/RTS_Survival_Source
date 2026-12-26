#!/bin/bash
# run_roads.sh <gen folder>   road meshes after warsaw_dress_gen.py: npz -> FBX (Berlin's Blender script, read only) -> assets in Warsaw/Terrain/Roads
R=D:/UE5Projects/RTS_Survival; export WARSAW_ROADS=$1/roads
python $R/Source/Tools/WarsawMap/run_locked.py preview terrain -- D:/Blender/BlenderSoftware/5/Blender5.0.exe -b --factory-startup --python $R/Source/Tools/BerlinMap/roads/rd_fbx_blender.py -- $WARSAW_ROADS 2>&1 | grep "FBX_DONE\|Error"
bash $R/Source/Tools/WarsawMap/terrain/run_cmdlet.sh $R/Source/Tools/WarsawMap/terrain/warsaw_roads_import.py roads_import render
