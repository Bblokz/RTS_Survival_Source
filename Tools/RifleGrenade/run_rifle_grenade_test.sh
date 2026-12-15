#!/usr/bin/env bash
# Runs UFieldKitRifleGrenadeTestSubsystem (-FieldKitRifleGrenadeValidate) on RTS_ToCopySmall: two Jager-Trupps research
# the Schiessbecher kit and fire three volleys over a Soviet wall onto two Mosin squads.
# Usage: run_rifle_grenade_test.sh            headless check (-nullrhi)
#        run_rifle_grenade_test.sh video DIR  rendered run that also saves 600 frames (20 s at 30 fps) to DIR
# Takes Saved/AgentLocks/debuggame_build.lockdir while it runs (it loads the DebugGame DLL).
set -u
MODE="${1:-check}"
FRAMES="${2:-D:/UE5Projects/RTS_Survival/Saved/RifleGrenade/video/frames}"
LOCKS="/d/UE5Projects/RTS_Survival/Saved/AgentLocks"
MAP="/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall"
ENGINE="D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe"
LOG="D:/UE5Projects/RTS_Survival/Saved/RifleGrenade/test_${MODE}.log"
until mkdir "$LOCKS/debuggame_build.lockdir" 2>/dev/null; do sleep 15; done
echo "rifle-grenade session test $(date)" > "$LOCKS/debuggame_build.lockdir/owner"
if [ "$MODE" = "video" ]; then
  rm -rf "$FRAMES"; mkdir -p "$FRAMES"
  # Rendered offscreen at a fixed 30 fps step, so one tick is one film frame.
  EXTRA=(-RenderOffscreen -windowed -ResX=1280 -ResY=720 -benchmark -fps=30 "-FieldKitRifleGrenadeVideo=$FRAMES")
else
  EXTRA=(-nullrhi -benchmark -fps=30)
fi
MSYS_NO_PATHCONV=1 "$ENGINE" "D:/UE5Projects/RTS_Survival/RTS_Survival.uproject" "$MAP" \
  -game -unattended -nosound -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding \
  -FieldKitRifleGrenadeValidate "${EXTRA[@]}" -abslog="$LOG"
echo "exit=$? log=$LOG"
rm -rf "$LOCKS/debuggame_build.lockdir"
grep -E "RTS_RIFLEGRENADE|Fatal error|Assertion failed" "$LOG" | cut -c1-400
