#!/bin/bash
[ -f D:/UE5Projects/RTS_Survival/Saved/Warsaw/death/PAUSE ] && { echo PAUSED; exit 1; }                # remove that file to go on
# Plays a growth script (see UPurpleDeathScriptSubsystem) on the test map.
# usage: play_script.sh <script.txt> <run name> [null|gpu]     null = no graphics card (default), gpu = offscreen 1920x1080
# MAP=/Game/... for another map. Output: Saved/Warsaw/death/runs/<run name>/ and <run name>.log beside it.
R=D:/UE5Projects/RTS_Survival; SCRIPT="$1"; NAME="$2"; MODE="${3:-null}"
# The game starts in its own folder: a relative path would load no command, and the game would never end.
case "$SCRIPT" in ?:/*) ;; *) SCRIPT="$R/${SCRIPT#/d/UE5Projects/RTS_Survival/}";; esac
[ -f "$SCRIPT" ] && grep -q " quit" "$SCRIPT" || { echo "NO SCRIPT WITH quit: $SCRIPT"; exit 2; }
MAP="${MAP:-/Game/RTS_Survival/Blueprints/Environment/Warsaw/Death/Tests/DEA_TestMap}"
OUT=$R/Saved/Warsaw/death/runs/$NAME; mkdir -p "$OUT"; LOG=$OUT.log
SLOT=ue; DRAW="-nullrhi"
if [ "$MODE" = gpu ]; then SLOT=gpu; DRAW="-RenderOffscreen -windowed -ResX=1920 -ResY=1080 -ForceRes"; fi
export MSYS_NO_PATHCONV=1
if [ -z "$IN_SLOT" ]; then
  IN_SLOT=1 python $R/Source/Tools/WarsawMap/run_locked.py $SLOT death --wait 240 -- sh $R/Source/Tools/WarsawMap/death/play_script.sh "$SCRIPT" "$NAME" "$MODE"
  exit $?
fi
  "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" $R/RTS_Survival.uproject $MAP \
  -game -unattended -nosound -nosplash -NoLiveCoding $DRAW -DisablePlugins=Fab,BpGeneratorUltimate -benchmark -fps=${FPS:-30} \
  "-ExecCmds=r.VSync 0, t.MaxFPS 0, r.SetRes 1920x1080w, r.ProfileGPU.ShowUI 0" -PurpleDeathScript=$SCRIPT -PurpleDeathOut=$OUT -abslog=$LOG > /dev/null 2>&1
echo "exit $?"
grep -E "PD_SCRIPT DONE|PD_REPORT|PD_MEASURE|PURPLE DEATH OWNER|LogPurpleDeath|WARSAW DEATH|Fatal error|Assertion failed|Failed to compile Material" $LOG | sed 's/^\[[^]]*\]\[[^]]*\]//' | cut -c1-260
