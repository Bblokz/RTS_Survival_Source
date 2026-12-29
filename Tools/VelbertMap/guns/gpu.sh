#!/bin/sh
# gpu.sh <script.py> <log> [NAME=value ...]: a throwaway DebugGame editor for pictures (KIND=gpu) or the logic test (KIND=ue, no graphics), through the queue. Log V:/RR_Velbert/guns/logs/<log>.log
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival; SCRIPT=$1; L=V:/RR_Velbert/guns/logs/$2.log
if [ "$3" != inside ]; then
  shift 2; for kv in "$@"; do export "$kv"; done
  mkdir -p V:/RR_Velbert/guns/ue V:/RR_Velbert/guns/logs
  exec python $R/Source/Tools/VelbertMap/run_locked.py ${KIND:-gpu} vel-guns --wait 180 $([ "$EDITOR" = dev ] || echo --debuggame) -- sh "$0" "$SCRIPT" "$(basename $L .log)" inside
fi
EXE=UnrealEditor-Win64-DebugGame.exe; [ "$EDITOR" = dev ] && EXE=UnrealEditor.exe                                     # EDITOR=dev: Development, then without --debuggame in the queue
RHI=""; [ "${KIND:-gpu}" = ue ] && RHI=-nullrhi
MAP=${MAP:-/Engine/Maps/Templates/Template_Default}
D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/$EXE $R/RTS_Survival.uproject "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=$MAP" -ExecCmds="py $R/Source/Tools/VelbertMap/guns/$SCRIPT" -unattended -nosplash -nosound -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate -ResX=1600 -ResY=900 $RHI -abslog=$L &
PID=$!; W=0
while kill -0 $PID 2>/dev/null; do
  sleep 5; W=$((W+5))
  if [ $W -ge ${LIMIT:-1800} ]; then echo "timeout, ending own editor $PID"; taskkill //F //PID $(cat /proc/$PID/winpid) 2>/dev/null; break; fi
done
echo "ended after ${W}s"; grep -aE "VELGUNS|Traceback|Fatal|Error: .*VEL_" $L | cut -c1-400 | tail -${LINES_OUT:-60}
