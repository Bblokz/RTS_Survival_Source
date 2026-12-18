#!/usr/bin/env bash
# Pictures team weapons wearing camo drafts (list entries: Name=<class>|Swap=<old MI>><new MI>|TeamColor=r,g,b) in an
# offscreen DebugGame game run, under Saved/AgentLocks/debuggame_build.lockdir. Waits for other DebugGame editors.
# Usage: run_twcamo_capture.sh <list> <output folder>
set -u
LOCKS="/d/UE5Projects/RTS_Survival/Saved/AgentLocks"
until mkdir "$LOCKS/debuggame_build.lockdir" 2>/dev/null; do sleep 15; done
echo "team-weapon-camo capture $(date)" > "$LOCKS/debuggame_build.lockdir/owner"
while tasklist 2>/dev/null | grep -qi "UnrealEditor-Win64-DebugG"; do sleep 15; done
UE_CMD="D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe" \
EXPOSURE_BIAS="${EXPOSURE_BIAS:-2.0}" timeout 1800 \
  bash "D:/UE5Projects/RTS_Survival/Source/Tools/UnitPortraits/run_capture.sh" "$1" "$2" \
  -UnitPortraitShots=0 -UnitPortraitRtsView -UnitPortraitFixedExposure
rm -rf "$LOCKS/debuggame_build.lockdir"
