#!/bin/bash
# ue.sh <log> <script.py> [NAME=value ...]   a script of this folder in a DebugGame commandlet under the shared queue. EXE=UnrealEditor-Cmd.exe: Development. KIND=gpu: with the graphics card
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival; LOG=V:/RR_Velbert/workshop/logs/$1.log; SCRIPT=$2; shift 2
for kv in "$@"; do export "$kv"; done
S=$(powershell -NoProfile -File $R/Source/Tools/AgentEditor/status.ps1 | head -1 | tr -d '\r'); echo "status $S"
[ "$S" = HANDS_OFF ] && exit 1
python $R/Source/Tools/VelbertMap/run_locked.py ${KIND:-ue} vel-workshop --wait 110 -- "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/${EXE:-UnrealEditor-Win64-DebugGame-Cmd.exe}" $R/RTS_Survival.uproject \
 -run=pythonscript -script="$R/Source/Tools/VelbertMap/workshop/$SCRIPT" -unattended -nosplash -NoLiveCoding ${WS_NULLRHI:--AllowCommandletRendering} -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$LOG > /dev/null 2>&1
echo "exit $?"
grep -E "WSP |Error saving|LogPython: Error|Fatal" $LOG | sed 's/.*WSP //' | cut -c1-260 | tail -${LINES_OUT:-100}
