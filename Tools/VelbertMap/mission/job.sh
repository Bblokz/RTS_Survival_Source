#!/bin/bash
# usage: job.sh <step> [step...]   Runs several steps one after another in ONE slot, because the queue is long. A failed step ends it.
# Steps: assets | nav | realcopy | tests:<filter+filter> | py:<script> | play:<tag>:<seconds>:<script>   Keep the whole job under about 20 minutes.
#   MAP=<package> plays another map than Ger_Velbert_Flat; DIFFICULTY=Hard another difficulty; VOICES=1 an unheard sound device instead of none.
#   DBG=1 uses the DebugGame editor.
source D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/mission/content/unreal_run.sh
PIE=/Script/RTS_Survival.RTSGameInstancePIEDeveloperSettings
FLAT=/Game/RTS_Survival/Maps/GerMissions/Ger_Velbert_Test/Ger_Velbert_Flat
# While this file exists nothing of the mission starts, so that another agent can save the map or its assets.
HOLD=V:/RR_Velbert/mission/HOLD
if [ -z "$VELBERT_IN_SLOT" ]; then
  export VELBERT_IN_SLOT=1
  while true; do
    while [ -e "$HOLD" ]; do sleep 10; done
    python $W/run_locked.py ue vel-mission --wait 180 ${DBG:+--debuggame} -- "C:/Program Files/Git/usr/bin/bash.exe" $W/mission/job.sh "$@"
    CODE=$?
    [ "$CODE" = 75 ] || exit $CODE
    sleep 30
  done
fi
[ -e "$HOLD" ] && { echo "held back by $HOLD"; exit 75; }
# Another session's failed link deletes the library. The slot goes back, so that its next build can run, and this job queues again.
python $W/mission/check_dll.py ${DBG:+dbg} || exit 75
export PATH="/usr/bin:$PATH"
# Without a device a voice line never reports its end, so later lines look lost.
[ -n "$VOICES" ] && OPTIONS=("${OPTIONS[@]/-nosound/-deterministicaudio}")
for STEP in "$@"; do
  echo "== $STEP" | cut -c1-120
  case "$STEP" in
    assets) bash $C/build.sh || { echo "assets failed"; exit 1; };;
    nav) bash $C/flat_nav.sh || { echo "nav failed"; exit 1; };;
    realcopy)
      # Our own copy of the real map: saving over an old one fails, so the old one goes first.
      rm -f "$R/Content/RTS_Survival/Maps/GerMissions/Ger_Velbert_Test/Ger_Velbert_Mission.umap"
      commandlet content_realcopy $C/make_real_copy.py || { echo "real copy failed"; exit 1; }
      VELBERT_NAV_MAP=Ger_Velbert_Mission bash $C/flat_nav.sh || { echo "nav failed"; exit 1; };;
    py:*) commandlet "$(basename "${STEP#py:}" .py)" "${STEP#py:}" || { echo "py failed"; exit 1; };;
    tests:*)
      FILTER=${STEP#tests:}; OUT=V:/RR_Velbert/mission/runs/tests; mkdir -p $OUT; rm -f $OUT/index.json
      python $W/mission/limit.py 900 "$EDITOR_CMD" $R/RTS_Survival.uproject "${OPTIONS[@]}" \
        "-ExecCmds=Automation RunTests $FILTER;Quit" -TestExit="Automation Test Queue Empty" -ReportExportPath=$OUT -abslog=V:/RR_Velbert/mission/logs/tests.log > /dev/null 2>&1
      echo "tests: exit $?"; python $W/mission/read_tests.py $OUT/index.json;;
    play:*)
      REST=${STEP#play:}; TAG=${REST%%:*}; REST=${REST#*:}; LIMIT=${REST%%:*}; SCRIPT=${REST#*:}
      L=V:/RR_Velbert/mission/logs/game_$TAG
      python $W/mission/limit.py $LIMIT "$EDITOR_CMD" $R/RTS_Survival.uproject ${MAP:-$FLAT} -game "${OPTIONS[@]}" \
        "-ini:Game:[$PIE]:bApplyPIEStartupOverrides=True,[$PIE]:DifficultyLevel=${DIFFICULTY:-Normal}" "-VelbertScript=$SCRIPT" -abslog=$L.log > $L.out 2>&1
      echo "play $TAG: exit $?"
      grep -a "RTS_VELBERT\|Fatal error\|Assertion failed\|Ensure condition\|LogOutputDevice: Error\|Blueprint Runtime Error\|Script Msg" $L.log | cut -c1-900 > $L.txt
      wc -l < $L.txt;;
  esac
done
