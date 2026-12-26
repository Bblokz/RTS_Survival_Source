#!/bin/bash
# run_roads.sh   road meshes after paris_dress_gen.py: npz -> FBX (Berlin's Blender script, read only) -> assets in Paris/Terrain/Roads
R=D:/UE5Projects/RTS_Survival; W=$R/Saved/Paris/terrain/roads
rm -rf "$W/fbx"
D:/Blender/BlenderSoftware/5/Blender5.0.exe -b --factory-startup --python $R/Source/Tools/BerlinMap/roads/rd_fbx_blender.py -- $W 2>&1 | grep "FBX_DONE\|Error"
bash $R/Source/Tools/ParisMap/terrain/run_cmdlet_render.sh $R/Source/Tools/ParisMap/terrain/paris_roads_import.py roads_import | grep "exit\|PARIS_\|Traceback\|Error: P" | cut -c1-250
