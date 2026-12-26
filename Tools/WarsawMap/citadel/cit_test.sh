#!/bin/sh
# usage: cit_test.sh <logname> [CIT_PICS=1 [CIT_MAP=/Game/...]] [CIT_EDITOR=dev]   throwaway DebugGame editor (dev = Development) on RTS_ToCopySmall, quits itself
# run it through run_locked.py with --debuggame: "ue" without pictures, "gpu" with CIT_PICS=1
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival; LOG=$R/Saved/Warsaw/citadel/logs/$1.log; shift
RHI=-nullrhi; MAX=1140
for kv in "$@"; do export "$kv"; [ "$kv" = CIT_PICS=1 ] && { RHI="-ResX=1600 -ResY=900"; MAX=1440; }; done
EXE=UnrealEditor-Win64-DebugGame.exe; [ "$CIT_EDITOR" = dev ] && EXE=UnrealEditor.exe
"D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/$EXE" $R/RTS_Survival.uproject "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall" -ExecCmds="py $R/Source/Tools/WarsawMap/citadel/cit_test.py" -LogCmds="LogWallHoleDamage Verbose" -unattended -nosplash -nosound -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding $RHI -abslog=$LOG > /dev/null 2>&1 &
PID=$!
W=0
while kill -0 $PID 2>/dev/null; do
  sleep 5; W=$((W+5))
  if [ $W -ge $MAX ]; then echo "timeout, stopping my own editor"; WP=$(ps -p $PID | awk 'NR==2{print $4}'); [ -n "$WP" ] && taskkill //F //PID $WP; break; fi
done
echo "exit after ${W}s"
grep "CITTEST" "$LOG" | sed 's/.*CITTEST //' | cut -c1-420
grep -E "Ensure condition|Fatal|Error: .*(Citadel|WAR_CIT)" "$LOG" | cut -c1-240 | sort | uniq -c | head -12
