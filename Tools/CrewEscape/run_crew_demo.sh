#!/bin/bash
# Films a tank's crew bailing out of its wreck, headless, with the Development editor binary (-game).
# Usage: run_crew_demo.sh <label> <ETankSubtype name> [survivors=3] [death=Regular|CookOff|EngineFire] [hatch kind] [extra]
#   -> frames in Saved/CrewEscape/Demo/<label>, log Saved/Logs/CrewEscapeDemo_<label>.log, RTS_CREW lines printed.
# Audit of every subtype (one RTS_TTA + RTS_CREW lines per vehicle, no frames):
#   run_crew_demo.sh audit Tank_None 3 CookOff "" -TurretTossAudit
# CE_BIN=UnrealEditor-Win64-DebugGame-Cmd.exe runs the DebugGame binary instead.
# CE_EXEC="cvar value,..." adds console commands (e.g. rts.CrewEscape.DebugCorpseOnPath 1); CE_RECORD=<s> films longer.
# Uses the turret toss demo (Units/Tanks/WreckTurretToss/Tests) for spawning, killing and filming; the crew escape
# cvars force the survivors (rts.CrewEscape.ForceSurvivors) and optionally the hatch kind (rts.CrewEscape.ForceKind).
LABEL=$1; TANK=$2; SURVIVORS=${3:-3}; DEATH=${4:-Regular}; KIND=$5; shift 5 2>/dev/null || shift $#
cd /d/UE5Projects/RTS_Survival || exit 1
OUT=D:/UE5Projects/RTS_Survival/Saved/CrewEscape/Demo/$LABEL
rm -rf "Saved/CrewEscape/Demo/$LABEL"; mkdir -p "Saved/CrewEscape/Demo/$LABEL"
EXEC="r.TextureStreaming 0,rts.CrewEscape.PoseLog 1,rts.CrewEscape.ForceSurvivors $SURVIVORS"
[ -n "$KIND" ] && EXEC="$EXEC,rts.CrewEscape.ForceKind $KIND"
[ -n "$CE_EXEC" ] && EXEC="$EXEC,$CE_EXEC"
MSYS_NO_PATHCONV=1 timeout 1800 "/d/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/${CE_BIN:-UnrealEditor-Cmd.exe}" \
  "D:/UE5Projects/RTS_Survival/RTS_Survival.uproject" /Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall -game -unattended -nop4 \
  -nosound -RenderOffscreen -windowed -ResX=1280 -ResY=720 -DisablePlugins=Fab,BpGeneratorUltimate -benchmark -fps=30 \
  "-ExecCmds=$EXEC" -TurretTossDemo "-TurretTossDemoDir=$OUT" "-TurretTossDemoAt=16796,-15808" \
  "-TurretTossDemoTank=$TANK" "-TurretTossDemoDeath=$DEATH" -TurretTossDemoRecordSeconds=${CE_RECORD:-16} "$@" \
  "-abslog=D:/UE5Projects/RTS_Survival/Saved/Logs/CrewEscapeDemo_$LABEL.log" > /dev/null 2>&1
echo "exit $?"
grep -a -E "RTS_CREW|RTS_TTA|SUMMARY|Fatal|Ensure|Error: .*CrewEscape" "Saved/Logs/CrewEscapeDemo_$LABEL.log" \
  | sed 's/^.*Display: //' | head -600
echo "frames: $(ls Saved/CrewEscape/Demo/$LABEL 2>/dev/null | wc -l)"
