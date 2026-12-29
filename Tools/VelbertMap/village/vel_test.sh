#!/bin/sh
# vel_test.sh [timeout_s]: vel_test.py in a throwaway editor without graphics; log V:/RR_Velbert/village/logs/test.log
#   python ../run_locked.py ue vel-village --debuggame -- sh vel_test.sh
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival; L=V:/RR_Velbert/village/logs/test.log; LIMIT=${1:-900}
D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame.exe $R/RTS_Survival.uproject "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall" -ExecCmds="scalability 3, py $R/Source/Tools/VelbertMap/village/vel_test.py" -LogCmds="LogWallHoleDamage Verbose" -unattended -nosplash -nosound -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding -nullrhi -abslog=$L &
PID=$!; W=0
while kill -0 $PID 2>/dev/null; do
  sleep 5; W=$((W+5))
  if [ $W -ge $LIMIT ]; then echo "timeout after $W s, ending own editor $PID"; taskkill //F //PID $(cat /proc/$PID/winpid) 2>/dev/null; break; fi
done
echo "ended after ${W}s"; grep -E "VEL_VIL_TEST|Traceback|Error: .*py|Fatal" $L | cut -c1-1500 | tail -40
