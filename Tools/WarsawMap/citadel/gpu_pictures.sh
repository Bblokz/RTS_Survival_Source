#!/bin/sh
# Both breaches on Ger_Warschau in the running game (breach_pictures.py). Development editor, nothing is saved, ends by itself after 8 minutes at most.
#   python Source/Tools/WarsawMap/run_locked.py gpu citadel --wait 900 -- "C:/Program Files/Git/bin/sh.exe" D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/citadel/gpu_pictures.sh
# Dry run without the graphics card on the test map: the same with  ue  and  CIT_DRY=1  as argument. The name ends in gpu_pictures.sh so that run_locked.py knows it opens the map.
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival; LOG=$R/Saved/Warsaw/citadel/logs/breach.log; OUT=$R/Saved/Warsaw/citadel/breach
RHI="-RenderOffscreen -ResX=1600 -ResY=900"; START=/Engine/Maps/Templates/Template_Default
[ "$1" = CIT_DRY=1 ] && { export CIT_DRY=1; RHI=-nullrhi; START=/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall; LOG=$R/Saved/Warsaw/citadel/logs/breach_dry.log; OUT=${OUT}_dry; }
S=$(powershell -NoProfile -File $R/Source/Tools/AgentEditor/status.ps1 | head -1 | tr -d '\r'); echo "status $S"
case "$S" in AWAY|WORKING) ;; *) echo "owner status $S, not started"; exit 76;; esac
rm -f $OUT/report.txt
"D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor.exe" $R/RTS_Survival.uproject "-ini:Engine:[/Script/EngineSettings.GameMapsSettings]:EditorStartupMap=$START" -ExecCmds="py $R/Source/Tools/WarsawMap/citadel/breach_pictures.py" -LogCmds="LogWallHoleDamage Verbose" -unattended -nosplash -nosound -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding $RHI -abslog=$LOG > /dev/null 2>&1 &
PID=$!; W=0
while kill -0 $PID 2>/dev/null; do
  sleep 5; W=$((W+5))
  if [ $W -ge 480 ]; then echo "8 minutes, stopping my own editor"; WP=$(ps -p $PID | awk 'NR==2{print $4}'); [ -n "$WP" ] && taskkill //F //PID $WP; break; fi
done
echo "editor ended after ${W} s"; cat $OUT/report.txt
grep -E "Ensure condition|Fatal|RTS_WRECK_SHAKE PLAY|collapse BP_WAR_CIT" "$LOG" | sed 's/^\[[^]]*\]\[[^]]*\]//' | cut -c1-200 | sort | uniq -c | head
tail -1 $OUT/report.txt | grep -q "RESULT OK"
