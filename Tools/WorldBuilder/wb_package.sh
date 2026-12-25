#!/bin/sh
# Cooks and stages the game with the packaged test executable, for the world builder's packaged tests. Build the
# executable first: wb_build.sh RTS_SurvivalShippingMapTests Shipping. Staged files go to D:/UE5Projects/RR_WorldBuilder through a junction,
# cooked files to D:/UE5Projects/WBC: with the long path of Saved/Cooked twenty assets pass 260 characters and are left out of the package.
# Usage: wb_package.sh [extra UAT args, e.g. -skipcook]. Exit 25 of the first pass means reported errors in the cook only.
# WB_TARGET=RTS_Survival packages the plain game, for people instead of tests.
# Waits while another session uses AutomationTool. WB_EDITOR=-Win64-DebugGame cooks with the DebugGame editor.
export MSYS_NO_PATHCONV=1
ROOT=D:/UE5Projects/RTS_WorldBuilder
LOG=$ROOT/Saved/WorldBuilder/logs/package.log
COOKED=D:/UE5Projects/WBC/Windows # must end in the name of the platform: staging looks for the files there
# Coop_Lobby is not in git (Maps/COOP is ignored): copy it from the main tree into a new worktree first.
MAPS=/Game/RTS_Survival/Blueprints/GameUI/StartGame/StartGame+/Game/RTS_Survival/Maps/COOP/Coop_Lobby
for THEME in Desert Highlands RuinedCity Winter Marshland; do MAPS="$MAPS+/Game/RTS_Survival/WorldBuilder/Maps/WB_Template_$THEME"; done
package() {
  "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Build/BatchFiles/RunUAT.bat" BuildCookRun -project=$ROOT/RTS_SurvivalWorldBuilder.uproject \
    -WaitForUATMutex -noP4 -platform=Win64 -clientconfig=Shipping "-target=${WB_TARGET:-RTS_SurvivalShippingMapTests}" -skipbuild "-unrealexe=UnrealEditor${WB_EDITOR}-Cmd.exe" -nocompile -nocompileeditor -nocompileuat \
    -stage -pak -CookOutputDir=$COOKED "-map=$MAPS" -unattended -utf8output "$@" >> "$LOG" 2>&1
}
: > "$LOG"
case " $* " in *" -skipcook "*) package "$@";; *) package -cook "$@";; esac
CODE=$?
if [ $CODE -eq 25 ]; then echo "cook reported errors, staging anyway"; package -skipcook "$@"; CODE=$?; fi
echo "exit $CODE"; grep -E "LogInit: Display: (Success|Failure)|Error: |ERROR:|AutomationTool exiting" "$LOG" | cut -c1-260 | sort | uniq -c | sort -rn | head -40
