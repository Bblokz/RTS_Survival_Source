#!/bin/bash
# Plays a growth script (UPurpleDeathScriptSubsystem) without a graphics card, or with one. usage: play_script.sh <name of scripts/*.txt> [null|gpu] [run name]
# MAP=/Game/... for another map. Output: V:/RR_Velbert/death/runs/<run name>/ and <run name>.log beside it.
R=D:/UE5Projects/RTS_Survival; T=$R/Source/Tools/VelbertMap; NAME="${3:-$1}"; SCRIPT=$T/death/scripts/$1.txt; MODE="${2:-null}"
grep -q " quit\|^quit" "$SCRIPT" || { echo "NO SCRIPT WITH quit: $SCRIPT"; exit 2; }
MAP="${MAP:-/Game/RTS_Survival/Blueprints/Environment/Velbert/Death/Tests/VEL_DTH_TestMap}"
OUT=V:/RR_Velbert/death/runs/$NAME; mkdir -p "$OUT"; LOG=V:/RR_Velbert/death/logs/run_$NAME.log
SLOT=ue; DRAW="-nullrhi"
if [ "$MODE" = gpu ]; then SLOT=gpu; DRAW="-RenderOffscreen -windowed -ResX=1920 -ResY=1080 -ForceRes"; fi
export MSYS_NO_PATHCONV=1
python $T/run_locked.py $SLOT vel-death --wait 240 -- "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" $R/RTS_Survival.uproject $MAP \
  -game -unattended -nosound -nosplash -NoLiveCoding $DRAW -DisablePlugins=Fab,BpGeneratorUltimate -benchmark -fps=${FPS:-30} \
  "-ExecCmds=r.VSync 0, t.MaxFPS 0, r.SetRes 1920x1080w" -PurpleDeathScript=$SCRIPT -PurpleDeathOut=$OUT -abslog=$LOG > /dev/null 2>&1
echo "exit $?"
grep -E "PD_SCRIPT (DONE|FAILED|no|unk)|REFUSED|PD_END|PD_REPORT.*(unit|covered)|PD_MEASURE|VEL_DEATH|VELBERT DEATH|Fatal error|Assertion failed|Failed to compile Material" $LOG | sed 's/^\[[^]]*\]\[[^]]*\]//; s/LogPurpleDeathScript: Display: //; s/LogVelbert[A-Za-z]*: //' | cut -c1-230
