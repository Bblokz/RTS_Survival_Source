#!/bin/sh
# Drives through both openings on Ger_Warschau (drive_test.py). DebugGame editor, no graphics card, nothing is saved, ends by itself after 20 minutes at most.
#   python Source/Tools/WarsawMap/run_locked.py ue citadel --debuggame -- "C:/Program Files/Git/bin/sh.exe" D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/citadel/drive_test.sh
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival; LOG=$R/Saved/Warsaw/citadel/logs/drive.log; OUT=$R/Saved/Warsaw/citadel/drive
S=$(powershell -NoProfile -File $R/Source/Tools/AgentEditor/status.ps1 | head -1 | tr -d '\r'); echo "status $S"
case "$S" in AWAY|WORKING) ;; *) echo "owner status $S, not started"; exit 76;; esac
mkdir -p $OUT; rm -f $OUT/report.txt
"D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame.exe" $R/RTS_Survival.uproject "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=/Engine/Maps/Templates/Template_Default" -ExecCmds="py $R/Source/Tools/WarsawMap/citadel/drive_test.py" -unattended -nosplash -nosound -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding -nullrhi -abslog=$LOG > /dev/null 2>&1 &
PID=$!; W=0
while kill -0 $PID 2>/dev/null; do
  sleep 5; W=$((W+5))
  if [ $W -ge 1200 ]; then echo "20 minutes, stopping my own editor"; WP=$(ps -p $PID | awk 'NR==2{print $4}'); [ -n "$WP" ] && taskkill //F //PID $WP; break; fi
done
echo "editor ended after ${W} s"
tail -1 $OUT/report.txt | grep -q "RESULT OK"
