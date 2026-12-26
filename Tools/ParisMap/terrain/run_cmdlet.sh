#!/bin/bash
# run_cmdlet.sh <script.py> <log name>   read-only or asset commandlet without the graphics card
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival
python $R/Source/Tools/ParisMap/run_locked.py ue paris-terrain -- \
 "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" $R/RTS_Survival.uproject \
 -run=pythonscript -script="$1" -unattended -nosplash -nullrhi -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate \
 -abslog=$R/Saved/Paris/terrain/logs/$2.log > /dev/null 2>&1
echo exit $?
grep -E "PARIS_|Error: |Traceback|Fatal" $R/Saved/Paris/terrain/logs/$2.log | tail -40
