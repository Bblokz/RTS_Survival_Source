#!/bin/bash
# run_roads_add.sh <roads folder> <name part>   only the road meshes whose name holds <name part>: npz -> FBX -> assets
R=D:/UE5Projects/RTS_Survival; W=$R/Saved/Paris/terrain/roads_add; A=/Game/RTS_Survival/Blueprints/Environment/Paris/Terrain/Roads/Meshes
mkdir -p "$W/meshes" "$W/fbx"; rm -f "$W"/meshes/*.npz "$W"/fbx/*.fbx
cp "$1"/meshes/*"$2"*.npz "$W/meshes/"; cp "$1/roads.json" "$W/"
D:/Blender/BlenderSoftware/5/Blender5.0.exe -b --factory-startup --python $R/Source/Tools/BerlinMap/roads/rd_fbx_blender.py -- $W 2>&1 | grep "FBX_DONE\|Error"
bash $R/Source/Tools/ParisMap/terrain/run_cmdlet_render.sh $R/Source/Tools/ParisMap/terrain/paris_roads_add.py roads_add | grep "exit\|PARIS_\|Traceback\|Error: P" | cut -c1-250
