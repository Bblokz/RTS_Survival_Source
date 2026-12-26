#!/bin/sh
# Round 6 of Ger_Warschau: low fronts, one collapse, cost of the dust (war_round6.py). Development editor, saves nothing, ends itself after at most 8 minutes; 10 minutes is the hard end.
#   python ../run_locked.py gpu tenements -- sh ten_round6.sh          rehearsal: R6_MAP=test python ../run_locked.py ue tenements -- sh ten_round6.sh -nullrhi
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival
OUT=$R/Saved/Warsaw/tenements/test/round6; mkdir -p $OUT
D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor.exe $R/RTS_Survival.uproject "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Engine/Maps/Templates/Template_Default" -ExecCmds="scalability 3, py $R/Source/Tools/WarsawMap/tenements/war_round6.py" -unattended -nosplash -nosound -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding $1 -abslog=$OUT/round6.log &
PID=$!; W=0
while kill -0 $PID 2>/dev/null; do
  sleep 5; W=$((W+5))
  if [ $W -ge 600 ]; then echo "timeout after $W s, ending own editor $PID"; taskkill //F //PID $(cat /proc/$PID/winpid) 2>/dev/null; break; fi
done
echo "round6 ended after ${W}s"; grep -a "WAR_TEN_R6" $OUT/round6.log | sed 's/.*WAR_TEN_R6/WAR_TEN_R6/' | cut -c1-400 | tail -25
