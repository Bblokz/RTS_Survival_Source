#!/bin/sh
# usage: pai_test.sh <logname> [ENV=value ...]   throwaway editor on RTS_ToCopySmall, quits itself; run through run_locked.py gpu
export MSYS_NO_PATHCONV=1
LOG=D:/UE5Projects/RTS_Survival/Saved/Paris/arcinvalides/$1.log; shift
for kv in "$@"; do export "$kv"; done
"D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame.exe" D:/UE5Projects/RTS_Survival/RTS_Survival.uproject "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall" -ExecCmds="py D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/arcinvalides/pai_test.py" -LogCmds="LogWallHoleDamage Verbose" -unattended -nosplash -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding -deterministicaudio $PAI_ARGS -abslog=$LOG &
PID=$!
W=0
while kill -0 $PID 2>/dev/null; do
  sleep 5; W=$((W+5))
  if [ $W -ge 900 ]; then echo "timeout, stopping my own editor"; taskkill //F //PID $(ps -p $PID -o winpid= 2>/dev/null) 2>/dev/null; kill $PID; break; fi
done
echo "exit after ${W}s"
grep "PAITEST" "$LOG" | sed 's/.*PAITEST //' | cut -c1-900
