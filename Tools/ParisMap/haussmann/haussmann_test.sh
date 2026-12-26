#!/bin/sh
# haussmann_test.sh holes|death|death2|death3|street [timeout_s]   throwaway rendered editor; log Saved/Paris/haussmann/test/<set>.log
export MSYS_NO_PATHCONV=1 HAUS_TEST=$1
R=D:/UE5Projects/RTS_Survival
mkdir -p $R/Saved/Paris/haussmann/test
PY=haussmann_headless_test.py; [ "$1" = street ] && PY=haussmann_street_shot.py
LOG=$R/Saved/Paris/haussmann/test/$1.log
"D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame.exe" $R/RTS_Survival.uproject "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall" -ExecCmds="py $R/Source/Tools/ParisMap/haussmann/$PY" -LogCmds="LogWallHoleDamage Verbose, LogRTSCoverFinder Verbose" -unattended -nosplash -nosound -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding -abslog=$LOG &
PID=$!; W=0
while kill -0 $PID 2>/dev/null; do
  sleep 5; W=$((W+5))
  if [ $W -ge ${2:-700} ]; then echo "timeout, killing own editor"; taskkill //F //PID $(cat /proc/$PID/winpid) 2>/dev/null; break; fi
done
echo "$1 ended after ${W}s"
