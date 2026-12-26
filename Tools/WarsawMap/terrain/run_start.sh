#!/bin/bash
# run_start.sh <gen folder>   the tram line of the start square after warsaw_dress_gen.py: npz -> FBX -> SM_WAR_StartRails
R=D:/UE5Projects/RTS_Survival; export WARSAW_START=$1/start
python $R/Source/Tools/WarsawMap/run_locked.py preview terrain -- D:/Blender/BlenderSoftware/5/Blender5.0.exe -b --factory-startup --python $R/Source/Tools/BerlinMap/roads/rd_fbx_blender.py -- $WARSAW_START 2>&1 | grep "FBX_DONE\|Error"
bash $R/Source/Tools/WarsawMap/terrain/run_cmdlet.sh $R/Source/Tools/WarsawMap/terrain/warsaw_start_import.py start_import render
