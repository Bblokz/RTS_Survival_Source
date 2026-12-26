#!/bin/sh
# Plays the co-op map "WBCoopTest", which the builder test saves, with two games on this PC.
# Usage: wb_coop_test.sh editor|packaged [victory|defeat|lobby] [extra args]. The owner's editor must be closed: with it open the
# games start too slowly for the co-op start. Ends only the two games it started.
# "lobby" starts the host only and takes a picture of the lobby.
# WB_MAP=WBSkirmishTest plays the skirmish map instead, with -RTSSkirmishTeams=<team digit per player> and
# -RTSSkirmishAI=<army>+<army> as extra args; victory and defeat are then those of the host. WB_CASE names its pictures.
# WB_EXE=<name> runs another executable of the staged folder.
# WB_EDITOR=-Win64-DebugGame runs the DebugGame editor.
# WB_ROOT=D:/UE5Projects/RTS_Survival and WB_PROJECT=RTS_Survival play in the main project; "editor" only.
# WB_RHI=-nullrhi runs both games without the graphics card and without pictures.
export MSYS_NO_PATHCONV=1
MODE=${1:?editor or packaged}; END=${2:-victory}
if [ $# -ge 2 ]; then shift 2; else shift $#; fi
ROOT=${WB_ROOT:-D:/UE5Projects/RTS_WorldBuilder}
RUN=$(python -c "import uuid; print(uuid.uuid4().hex)")
SHOTS=$ROOT/Saved/WorldBuilder/shots/${MODE}_${WB_CASE:-coop}_$END
LOGS=$ROOT/Saved/WorldBuilder/logs
mkdir -p "$SHOTS"; rm -f "${SHOTS:?}"/*.png "$LOGS/coop_host.log" "$LOGS/coop_guest.log"
MAP="/Engine/Maps/Entry?game=/Script/RTS_Survival.RTSCoopBrowserMode"
ARGS="-RTSMatch -CoopBerlinPlay -RTSStartTrace -NetSmokeRunId=$RUN -BerlinHostFaction=Breakthrough -BerlinGuestFaction=Strike
 -BerlinEnemyColor=Camo -BerlinDifficulty=Normal -BerlinPersonality=Balanced -RTSNetEventsOn -RTSCustomCoopMap=${WB_MAP:-WBCoopTest}
 -RTSWorldBuilderCoopTest -RTSWorldBuilderCoopEnd=$END -RTSWorldBuilderShots=$SHOTS -unattended -nosplash -nosound -NoTimeouts
 -ini:Engine:[/Script/Engine.Engine]:LocalPlayerClassName=/Script/RTS_Survival.RTSLanLocalPlayer
 -ini:Engine:[OnlineSubsystem]:DefaultPlatformService=NULL -ini:Engine:[OnlineSubsystemNull]:bEnabled=true
 -windowed -ResX=1280 -ResY=720 -ForceRes ${WB_RHI:--RenderOffscreen}"
start_game() { # side, extra switch
  SIDE=$1; SWITCH=$2; shift 2
  if [ "$MODE" = packaged ]; then
    "D:/UE5Projects/RR_WorldBuilder/StagedBuilds/Windows/RTS_SurvivalWorldBuilder/Binaries/Win64/${WB_EXE:-RTS_SurvivalShippingMapTests-Win64-Shipping.exe}" "$MAP" $ARGS $SWITCH -abslog=$LOGS/coop_$SIDE.log -UserDir=D:/UE5Projects/RR_WorldBuilder/user "$@" > /dev/null 2>&1 &
  else
    "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor${WB_EDITOR}.exe" $ROOT/${WB_PROJECT:-RTS_SurvivalWorldBuilder}.uproject "$MAP" -game $ARGS $SWITCH -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$LOGS/coop_$SIDE.log "$@" > /dev/null 2>&1 &
  fi
}
stop_games() {
  powershell -NoProfile -Command "Get-CimInstance Win32_Process | Where-Object { \$_.Name -match 'UnrealEditor|RTS_Survival' -and \$_.CommandLine -match 'NetSmokeRunId=$RUN' } | ForEach-Object { Stop-Process -Id \$_.ProcessId -Force; 'stopped ' + \$_.ProcessId }"
}
start_game host -BerlinHost "$@"; HOST=$!
WAITED=0
until grep -q "BERLIN_READY run=$RUN" "$LOGS/coop_host.log" 2>/dev/null; do
  sleep 1; WAITED=$((WAITED + 1))
  if [ $WAITED -gt 420 ] || ! kill -0 $HOST 2>/dev/null; then echo "the host did not open its lobby"; stop_games; exit 1; fi
done
GUEST=$HOST
if [ "$END" != lobby ]; then start_game guest -BerlinGuest "$@"; GUEST=$!; fi
WAITED=0
while kill -0 $HOST 2>/dev/null || kill -0 $GUEST 2>/dev/null; do
  sleep 2; WAITED=$((WAITED + 2))
  if grep -q "match start refused\|Fatal error" "$LOGS/coop_host.log" "$LOGS/coop_guest.log" 2>/dev/null; then sleep 8; stop_games; break; fi
  if [ $WAITED -gt 900 ]; then echo "stopped after 15 minutes"; stop_games; break; fi
done
for SIDE in host guest; do
  [ -f "$LOGS/coop_$SIDE.log" ] || continue
  echo "== $SIDE"
  grep -oE "(RTS_WORLDBUILDER_COOP|RTS_CUSTOM_|match start refused|BERLIN_).*" "$LOGS/coop_$SIDE.log" | cut -c1-400
  grep -E "Fatal error|Assertion failed|Ensure condition|Error: " "$LOGS/coop_$SIDE.log" | cut -c1-260 | sed 's/^\[[^]]*\]\[[^]]*\]//' | sort | uniq -c | sort -rn | head -20
done
ls "$SHOTS"
for SIDE in host guest; do
  [ -f "$LOGS/coop_$SIDE.log" ] || continue
  if ! grep -q "RESULT PASS" "$LOGS/coop_$SIDE.log"; then echo "co-op test FAILED on the $SIDE"; exit 1; fi
done
echo "co-op test passed"
