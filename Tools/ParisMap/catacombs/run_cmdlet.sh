#!/bin/bash
# run_cmdlet.sh <script.py> <log name> [render]   asset commandlet under a ue slot; "render" = shaders may compile
# EXE=UnrealEditor-Win64-DebugGame-Cmd.exe uses the DebugGame slots: only for scripts that touch no Blueprint of our C++ classes
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival
MODE=-nullrhi; [ "$3" = render ] && MODE=-AllowCommandletRendering
mkdir -p $R/Saved/Paris/catacombs/logs
python $R/Source/Tools/ParisMap/run_locked.py ue paris-catacombs --wait 60 -- \
 "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/${EXE:-UnrealEditor-Cmd.exe}" $R/RTS_Survival.uproject \
 -run=pythonscript -script="$R/Source/Tools/ParisMap/catacombs/$1" -unattended -nosplash $MODE -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate \
 -abslog=$R/Saved/Paris/catacombs/logs/$2.log > /dev/null 2>&1
echo "exit $?"
grep -E "PARIS_CATA|Error: |Traceback|Fatal" $R/Saved/Paris/catacombs/logs/$2.log | tail -${LINES_OUT:-50}
