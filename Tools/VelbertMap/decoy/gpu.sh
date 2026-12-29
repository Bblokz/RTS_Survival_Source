#!/bin/sh
# gpu.sh <script.py> <log> [NAME=value ...]: a throwaway DebugGame editor for pictures (KIND=gpu) or the logic test (KIND=ue, no graphics), through the queue. Log V:/RR_Velbert/decoy/logs/<log>.log
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival; SCRIPT=$1; L=V:/RR_Velbert/decoy/logs/$2.log
ONE=V:/RR_Velbert/decoy/one_slot                                                 # <name>.film: the film follows the stills in the same slot
if [ "$3" != inside ]; then
  [ -f "$ONE/$2.done" ] && { rm "$ONE/$2.done"; echo "already filmed behind the stills"; exit 0; }
  shift 2; for kv in "$@"; do export "$kv"; done
  mkdir -p V:/RR_Velbert/decoy/ue V:/RR_Velbert/decoy/logs
  exec python $R/Source/Tools/VelbertMap/run_locked.py ${KIND:-gpu} vel-decoy --wait 180 $([ -z "$DEV" ] && echo --debuggame) -- sh "$0" "$SCRIPT" "$(basename $L .log)" inside
fi
CMD=UnrealEditor-Win64-DebugGame-Cmd.exe; GUI=UnrealEditor-Win64-DebugGame.exe; [ -n "$DEV" ] && CMD=UnrealEditor-Cmd.exe && GUI=UnrealEditor.exe      # DEV=1: Development editor and lane
RHI=""; [ "${KIND:-gpu}" = ue ] && RHI=-nullrhi
W0=V:/RR_Velbert/decoy/one_slot/$(basename $L .log).build                          # content = steps for decoy_build.py, or steps|mesh regex: rebuilt in the same slot, before the pictures
if [ -f "$W0" ]; then
  [ "$DEC_SUFFIX" = _Work ] || { echo "REFUSED: a build before pictures goes to the trial folder, DEC_SUFFIX=_Work"; exit 2; }
  DEC_STEPS=$(cut -d'|' -f1 "$W0") DEC_ONLY=$(cut -s -d'|' -f2 "$W0" | grep . || echo '^$') D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/$CMD $R/RTS_Survival.uproject -run=pythonscript -script="$R/Source/Tools/VelbertMap/decoy/decoy_build.py" -unattended -nosplash -nosound -NoLiveCoding -AllowCommandletRendering -DisablePlugins=Fab,BpGeneratorUltimate -abslog=${L%.log}_build.log > /dev/null 2>&1
  rm "$W0"; grep -aE "DECOY (STATS|DONE|FAILED)|Error saving" ${L%.log}_build.log | cut -c30-260
  grep -aq "DECOY DONE, failures: none" ${L%.log}_build.log || { echo "BUILD FAILED, no pictures"; exit 3; }
fi
X=$R/Content/RTS_Survival/Maps/GerMissions/Ger_Velbert/Scratch/Decoy_Scratch.umap      # own copy of the map (contract section 3), made as late as possible
if [ "$REAL" = 1 ]; then mkdir -p "$(dirname $X)"; cp $R/Content/RTS_Survival/Maps/GerMissions/Ger_Velbert.umap $X || exit 1; fi
[ "$REAL" = 1 ] && [ "$SCRIPT" = decoy_play.py ] && MAP=/Game/RTS_Survival/Maps/GerMissions/Ger_Velbert/Scratch/Decoy_Scratch
MAP=${MAP:-/Engine/Maps/Templates/Template_Default}
D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/$GUI $R/RTS_Survival.uproject "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=$MAP" -ExecCmds="py $R/Source/Tools/VelbertMap/decoy/$SCRIPT" -unattended -nosplash -nosound -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate -ResX=1600 -ResY=900 $RHI -abslog=$L &
PID=$!; W=0
while kill -0 $PID 2>/dev/null; do
  sleep 5; W=$((W+5))
  if [ $W -ge ${LIMIT:-1800} ]; then echo "timeout, ending own editor $PID"; taskkill //F //PID $(cat /proc/$PID/winpid) 2>/dev/null; break; fi
done
[ "$REAL" = 1 ] && rm -f $X
echo "ended after ${W}s"; grep -aE "DECOY|Traceback|Fatal|Error: .*VEL_" $L | cut -c1-400 | tail -${LINES_OUT:-60}
if [ -f "$ONE/$(basename $L .log).film" ]; then
  F=$(cat "$ONE/$(basename $L .log).film"); rm "$ONE/$(basename $L .log).film"
  REAL=0 MODE=film MAP=/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall LIMIT=1200 sh "$0" decoy_play.py $F inside; touch "$ONE/$F.done"
fi
