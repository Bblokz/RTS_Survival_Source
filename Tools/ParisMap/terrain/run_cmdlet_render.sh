#!/bin/bash
# run_cmdlet_render.sh <script.py> <log name>   asset commandlet that may compile materials (no map open)
export MSYS_NO_PATHCONV=1
. D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/terrain/own_settings.sh cmdlet
R=D:/UE5Projects/RTS_Survival
python $R/Source/Tools/ParisMap/run_locked.py ue paris-terrain -- \
 "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" $R/RTS_Survival.uproject \
 -run=pythonscript -script="$1" "$GUS" -unattended -nosplash -AllowCommandletRendering -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate \
 -abslog=$R/Saved/Paris/terrain/logs/$2.log > /dev/null 2>&1
echo exit $?
grep -E "PARIS_|Error: |Traceback|Fatal" $R/Saved/Paris/terrain/logs/$2.log | tail -40
grep -A3 "Failed to compile Material" $R/Saved/Paris/terrain/logs/$2.log | head -8 | cut -c1-300
