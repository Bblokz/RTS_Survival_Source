#!/bin/bash
# usage: job.sh <step> [step...]   Runs several steps one after another in ONE slot, because the queue is long. A failed step ends it.
# Steps: assets | nav | realcopy | tests:<filter+filter> | py:<script> | play:<tag>:<seconds>:<script>   Keep the whole job under about 20 minutes.
source D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/mission/content/unreal_run.sh
PIE=/Script/RTS_Survival.RTSGameInstancePIEDeveloperSettings
FLAT=/Game/RTS_Survival/Maps/GerMissions/Ger_Warschau/Ger_Warschau_Flat
source $W/mission/one_game.sh
OPENS_MAP=; case " $*" in *" play:"*|*" py:"*|*" assets"*|*" nav"*|*" realcopy"*) OPENS_MAP=1;; esac
if [ -z "$WARSAW_IN_SLOT" ]; then
  export WARSAW_IN_SLOT=1
  ${OPENS_MAP:+queue_game} python $W/run_locked.py ue warsaw-mission --wait 180 -- "C:/Program Files/Git/usr/bin/bash.exe" $W/mission/job.sh "$@"
  exit $?
fi
export PATH="/usr/bin:$PATH"
case " $*" in *" play:"*) NEEDS_PROOF=1;; *) NEEDS_PROOF=;; esac
[ -n "$OPENS_MAP" ] && take_game
# VOICES=1: an unheard sound device instead of none. Without a device a voice line never reports its end, so later lines look lost.
[ -n "$VOICES" ] && OPTIONS=("${OPTIONS[@]/-nosound/-deterministicaudio}")
for STEP in "$@"; do
  case "$STEP" in
    assets) bash $C/build.sh || { echo "assets failed"; exit 1; };;
    # Without this nobody sets a difficulty when a map is played on its own; DIFFICULTY=Hard picks another.
    nav) bash $C/flat_nav.sh || { echo "nav failed"; exit 1; };;
    realcopy)
      # Saving over an old copy fails, so the old one goes first.
      rm -f "$R/Content/RTS_Survival/Maps/GerMissions/Ger_Warschau/Ger_Warschau_Mission.umap"
      commandlet content_realcopy $C/make_real_copy.py || { echo "realcopy failed"; exit 1; }
      WARSAW_NAV_MAP=Ger_Warschau_Mission bash $C/flat_nav.sh || { echo "realcopy navigation failed"; exit 1; };;
    py:*)
      L=$R/Saved/Warsaw/mission/logs/py_job.log
      python $W/mission/limit.py 400 "$BIN/UnrealEditor-Cmd.exe" $R/RTS_Survival.uproject -run=pythonscript "-script=${STEP#py:}" "${OPTIONS[@]}" -abslog=$L > /dev/null 2>&1
      echo "py: exit $?, log $L";;
    tests:*)
      L=$R/Saved/Warsaw/mission/logs/tests_job; rm -rf ${L}_report
      python $W/mission/limit.py 900 "$BIN/UnrealEditor-Cmd.exe" $R/RTS_Survival.uproject "${OPTIONS[@]}" "-ExecCmds=Automation RunTests ${STEP#tests:}" \
        "-TestExit=Automation Test Queue Empty" -ReportExportPath=${L}_report -abslog=$L.log > $L.out 2>&1
      python $W/mission/read_tests.py ${L}_report/index.json;;
    play:*)
      IFS=: read -r _ TAG LIMIT SCRIPT <<< "$STEP"
      L=$R/Saved/Warsaw/mission/logs/game_$TAG
      # CAMPAIGN=Breakthrough|Strike: through the faction map and the world map, with a save slot of its own.
      WAY=(); [ -n "$CAMPAIGN" ] && WAY=("-WarsawCampaign=$CAMPAIGN" -RTSWorldCampaignSaveSlot=WarsawTest)
      python $W/mission/limit.py $LIMIT "$BIN/UnrealEditor-Cmd.exe" $R/RTS_Survival.uproject ${MAP:-$FLAT} -game "${OPTIONS[@]}" \
        "-ini:Game:[$PIE]:bApplyPIEStartupOverrides=True,[$PIE]:DifficultyLevel=${DIFFICULTY:-Normal}" "-WarsawScript=$SCRIPT" "${WAY[@]}" -abslog=$L.log > $L.out 2>&1
      echo "play $TAG: exit $?"
      grep -a "RTS_WARSAW\|Fatal error\|Assertion failed\|Ensure condition\|LogOutputDevice: Error\|Blueprint Runtime Error\|Script Msg" $L.log | cut -c1-600 > $L.txt
      wc -l < $L.txt;;
  esac
done
