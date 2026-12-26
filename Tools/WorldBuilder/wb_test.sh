#!/bin/sh
# Runs an automatic world builder test. Usage: wb_test.sh editor|packaged builder|play|mission|lose|losehq|loseheld|menu|tryout [template] [extra args]
# "builder" drives the whole builder and saves the map "WB automatic test"; "play" starts a skirmish on that map,
# "mission" plays and wins the map "WB automatic mission", which the builder test also saves.
# "lose" plays the same map and loses the building that must be protected; "losehq" loses the headquarters during the intro.
# "loseheld" loses it while a trigger holds the camera.
# "tryout" plays "WB automatic mission" from the builder, starting with one trigger, restarts it and comes back to the log.
# "menu" clicks the WORLD BUILDER button of the start menu and comes back.
# WB_EXE=<name> runs another executable of the staged folder.
# WB_EDITOR=-Win64-DebugGame runs the DebugGame editor, which can be built while the owner's editor is open.
# WB_RHI=-nullrhi runs without the graphics card: the checks still count, but there are no pictures.
# WB_RHI="-warp -RenderOffscreen -dpcvars=r.AntiAliasingMethod=1" draws on the processor: slow, with pictures, card stays free.
export MSYS_NO_PATHCONV=1
. "$(dirname "$0")/wb_wait_gap.sh"
MODE=${1:?editor or packaged}; TEST=${2:?builder, play, mission, lose or menu}; THEME=${3:-Highlands}
if [ $# -ge 3 ]; then shift 3; else shift $#; fi
ROOT=D:/UE5Projects/RTS_WorldBuilder
SHOTS=$ROOT/Saved/WorldBuilder/shots/${MODE}_${TEST}_$THEME
LOG=$ROOT/Saved/WorldBuilder/logs/test_${MODE}_${TEST}_$THEME.log
MAP="/Game/RTS_Survival/WorldBuilder/Maps/WB_Template_$THEME?game=/Script/RTS_Survival.WorldBuilderGameMode"
if [ "$TEST" = play ]; then SWITCH=-RTSWorldBuilderPlayTest; MAP="$MAP?bare"; elif [ "$TEST" = mission ]; then SWITCH="-RTSWorldBuilderPlayTest -RTSWorldBuilderMission"; MAP="$MAP?bare"; elif [ "$TEST" = lose ]; then SWITCH="-RTSWorldBuilderPlayTest -RTSWorldBuilderMission -RTSWorldBuilderLose"; MAP="$MAP?bare"; elif [ "$TEST" = losehq ]; then SWITCH="-RTSWorldBuilderPlayTest -RTSWorldBuilderMission -RTSWorldBuilderLoseHQ"; MAP="$MAP?bare"; elif [ "$TEST" = loseheld ]; then SWITCH="-RTSWorldBuilderPlayTest -RTSWorldBuilderMission -RTSWorldBuilderLoseHeld"; MAP="$MAP?bare"; elif [ "$TEST" = tryout ]; then SWITCH=-RTSWorldBuilderTryOutTest; elif [ "$TEST" = menu ]; then SWITCH=-RTSWorldBuilderMenuTest; MAP=/Game/RTS_Survival/Blueprints/GameUI/StartGame/StartGame; else SWITCH=-RTSWorldBuilderTest; fi
mkdir -p "$SHOTS"
# The game keeps its own window size, whatever -ResX says. WB_RES="1280 720" for another size.
set_size() {
  mkdir -p "$1"; INI=$1/GameUserSettings.ini; W=${WB_RES% *}; H=${WB_RES#* }
  grep -q "^ResolutionSizeX" "$INI" 2>/dev/null || printf "[/Script/RTS_Survival.RTSGameUserSettings]\nResolutionSizeX=1\nResolutionSizeY=1\nLastUserConfirmedResolutionSizeX=1\nLastUserConfirmedResolutionSizeY=1\n" >> "$INI"
  sed -i "s/ResolutionSizeX=.*/ResolutionSizeX=$W/;s/ResolutionSizeY=.*/ResolutionSizeY=$H/" "$INI"
}
WB_RES=${WB_RES:-1920 1080}
if [ "$MODE" = packaged ]; then set_size D:/UE5Projects/RR_WorldBuilder/user/Saved/Config/Windows; else set_size $ROOT/Saved/Config/WindowsEditor; fi
rm -f "${SHOTS:?}"/*.png "${LOG:?}"
# The builder test closes the game with a change that is not saved: a copy of the map must be left here.
COPY=$ROOT/Saved/WorldBuilder/close_copy
rm -rf "${COPY:?}"
if [ "$TEST" = builder ]; then SWITCH="$SWITCH -RTSWorldBuilderCloseCopy=$COPY"; fi
ARGS="$SWITCH -RTSWorldBuilderShots=$SHOTS -unattended -nosplash ${WB_SOUND:--nosound} ${WB_RHI:--RenderOffscreen} -windowed -ResX=${WB_RES% *} -ResY=${WB_RES#* } -ForceRes -abslog=$LOG"
if [ "$MODE" = packaged ]; then
  "D:/UE5Projects/RR_WorldBuilder/StagedBuilds/Windows/RTS_SurvivalWorldBuilder/Binaries/Win64/${WB_EXE:-RTS_SurvivalShippingMapTests-Win64-Shipping.exe}" "$MAP" $ARGS -UserDir=D:/UE5Projects/RR_WorldBuilder/user "$@" > /dev/null 2>&1
else
  "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor${WB_EDITOR}-Cmd.exe" $ROOT/RTS_SurvivalWorldBuilder.uproject "$MAP" -game $ARGS -DisablePlugins=Fab,BpGeneratorUltimate "$@" > /dev/null 2>&1
fi
echo "exit $?"
if [ "$TEST" = builder ]; then ls "$COPY"/*.rwbcopy > /dev/null 2>&1 && echo "CLOSE COPY PASS" || echo "CLOSE COPY FAIL: closing the game left no copy"; rm -rf "${COPY:?}"; fi
grep -oE "(RTS_WORLDBUILDER|RTS_CUSTOM_MAP|RTS_CUSTOM_MISSION|RTS_SKIRMISH_MATCH).*" "$LOG" | cut -c1-900
grep -E "Fatal error|Assertion failed|Ensure condition|Error: " "$LOG" | grep -v "FProtoDecoratorWidgetInfo\|InverseFast\|TraceServer" | cut -c1-260 | sort | uniq -c | sort -rn | head -25
ls "$SHOTS"
python "$ROOT/Source/Tools/WorldBuilder/wb_black_check.py" "$SHOTS"
