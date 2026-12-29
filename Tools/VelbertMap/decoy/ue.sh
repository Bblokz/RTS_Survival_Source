#!/bin/bash
# ue.sh <script.py> <log> [NAME=value ...]   one script in a commandlet behind the queue; EXE=UnrealEditor-Cmd.exe for the Development editor; RHI=-AllowCommandletRendering compiles shaders (materials). Log: V:/RR_Velbert/decoy/logs
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival; SCRIPT=$1; LOG=V:/RR_Velbert/decoy/logs/$2.log; shift 2
for kv in "$@"; do export "$kv"; done
S=$(powershell -NoProfile -File $R/Source/Tools/AgentEditor/status.ps1 | head -1 | tr -d '\r\357\273\277'); echo "status $S"
[ "$S" = HANDS_OFF ] && exit 1
python $R/Source/Tools/VelbertMap/run_locked.py ue vel-decoy --wait 90 $([ -z "$EXE" ] && echo --debuggame) -- "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/${EXE:-UnrealEditor-Win64-DebugGame-Cmd.exe}" $R/RTS_Survival.uproject \
 -run=pythonscript -script="$R/Source/Tools/VelbertMap/decoy/$SCRIPT" -unattended -nosplash -nosound -NoLiveCoding ${RHI:--nullrhi} -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$LOG > /dev/null 2>&1
echo "exit $?"
grep -aE "${PAT:-DECOY|SRC} |LogPython: Error|Fatal|Error saving|Failed to compile|/Engine/Generated.*error" $LOG | sed 's/^\[[^]]*\]\[[^]]*\]//' | cut -c1-240 | tail -${LINES_OUT:-150}
