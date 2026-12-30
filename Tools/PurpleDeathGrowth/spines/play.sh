#!/bin/bash
# Plays a growth script (UPurpleDeathScriptSubsystem) in the DebugGame game. usage: MAP=/Game/... EXTRA="-Switch" play.sh <script.txt> <run name> [null|gpu]
# LOCKED=1 = the caller holds the slot already. null (default) = without the graphics card. Output: Saved/PurpleFaction/units/spines/runs/<run name>/ and <run name>.log beside it.
# PurpleDeathDifficulty=0..3, PurpleDeathAmbush=0|1, PurpleDeathAimAtHull=0|1, PurpleDeathScytheThrows=0|1, see the docs.
R=D:/UE5Projects/RTS_Survival; SCRIPT="$1"; NAME="$2"; MODE="${3:-null}"
MAP="${MAP:-/Game/RTS_Survival/Environment/PurpleDeathGrowth/Tests/PD_TestMap}"
OUT=$R/Saved/PurpleFaction/units/spines/runs/$NAME; mkdir -p "$OUT"; LOG=$OUT.log
SLOT=ue; DRAW="-nullrhi"
if [ "$MODE" = gpu ]; then SLOT=gpu; DRAW="-RenderOffscreen -windowed -ResX=1920 -ResY=1080 -ForceRes"; fi
export MSYS_NO_PATHCONV=1
LOCK="python $R/Source/Tools/ParisMap/run_locked.py $SLOT ${OWNER:-pd-spines} --wait 600 --debuggame --"; [ -n "$LOCKED" ] && LOCK=""
$LOCK "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe" $R/RTS_Survival.uproject $MAP \
  -game -unattended -nosound -nosplash -NoLiveCoding $DRAW -DisablePlugins=Fab,BpGeneratorUltimate -benchmark -fps=${FPS:-30} $EXTRA \
  "-ExecCmds=r.VSync 0, t.MaxFPS 0, r.SetRes 1920x1080w" -PurpleDeathScript=$SCRIPT -PurpleDeathOut=$OUT -abslog=$LOG > /dev/null 2>&1
echo "== $NAME exit $? $(date +%H:%M:%S)"
echo "attacks: $(grep -aoE 'PD_SPINE attack [a-z]+' $LOG | sort | uniq -c | tr '\n' ' ') hits: $(grep -aoE 'PD_SPINE hit [a-z]+' $LOG | sort | uniq -c | tr '\n' ' ') blocked: $(grep -aoE 'PD_SPINE blocked [a-z]+' $LOG | sort | uniq -c | tr '\n' ' ')"
grep -aE "PD_MEASURE|Fatal error|Assertion failed|PD_SCRIPT (FAILED|no class)|REFUSED" $LOG | sed 's/^\[[^]]*\]\[[^]]*\]//' | cut -c1-220 | head -20
