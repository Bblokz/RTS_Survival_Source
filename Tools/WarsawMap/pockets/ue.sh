#!/bin/bash
# ue.sh <log> [NAME=value ...]   pockets_build.py in a commandlet (DebugGame editor; EXE=UnrealEditor-Cmd.exe for Development), under the shared lock; log in Saved/Warsaw/pockets/logs
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival; LOG=$R/Saved/Warsaw/pockets/logs/$1.log; shift
for kv in "$@"; do export "$kv"; done
S=$(powershell -NoProfile -File $R/Source/Tools/AgentEditor/status.ps1 | head -1 | tr -d '\r'); echo "status $S"
[ "$S" = HANDS_OFF ] && exit 1
[ -n "$POC_WAIT_FREE" ] && { python $R/Source/Tools/WarsawMap/pockets/free.py || exit 1; }
python $R/Source/Tools/WarsawMap/run_locked.py ue pockets --wait 60 -- "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/${EXE:-UnrealEditor-Win64-DebugGame-Cmd.exe}" $R/RTS_Survival.uproject \
 -run=pythonscript -script="$R/Source/Tools/WarsawMap/pockets/${POC_SCRIPT:-pockets_build.py}" -unattended -nosplash -NoLiveCoding ${POC_NULLRHI:--AllowCommandletRendering} -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$LOG > /dev/null 2>&1
echo "exit $?"
grep -E "POCKET |Error: .*(Warsaw|Pocket)|LogPython: Error|Fatal" $LOG | sed 's/.*POCKET //' | cut -c1-260 | tail -${LINES_OUT:-120}
