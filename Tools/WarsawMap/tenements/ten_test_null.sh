#!/bin/sh
# ten_test_null.sh holes|death|death2|squads|map [timeout_s]   throwaway editor without graphics on RTS_ToCopySmall (never saved); log Saved/Warsaw/tenements/test/<set>.log
#   python ../run_locked.py ue tenements --debuggame -- sh ten_test_null.sh death
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival
OUT=$R/Saved/Warsaw/tenements/test; mkdir -p $OUT
run() {
  export TEN_TEST=$1 TEN_SUFFIX=_null
  PY=war_headless_test.py; case $1 in squads|map) PY=war_fall_test.py; export FALL_MODE=$1;; esac
  D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame.exe $R/RTS_Survival.uproject "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall" -ExecCmds="scalability 3, py $R/Source/Tools/WarsawMap/tenements/$PY" -LogCmds="LogWallHoleDamage Verbose, LogRTSCoverFinder Verbose" -unattended -nosplash -nosound -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding -nullrhi -abslog=$OUT/${1}_null.log &
  PID=$!; W=0
  while kill -0 $PID 2>/dev/null; do
    sleep 5; W=$((W+5))
    if [ $W -ge $2 ]; then echo "$1 timeout after $W s, ending own editor $PID"; taskkill //F //PID $(cat /proc/$PID/winpid) 2>/dev/null; break; fi
  done
  echo "$1 ended after ${W}s"; grep -E "WAR_TEN|Traceback|Error: .*py" $OUT/${1}_null.log | cut -c1-300 | tail -${3:-25}
}
LIMIT=${2:-700}
for s in $(echo $1 | tr '+' ' '); do run $s $LIMIT; done
