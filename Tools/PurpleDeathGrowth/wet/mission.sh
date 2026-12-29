#!/bin/bash
# The proof in a real match: two games play the Paris mission's test case "Artery" (all nests, arteries and the heart open by the mission's own rules),
# the host is drawn and photographed, the guest is blind. Both wear the wet bodies for this run only.
# usage: [BLIND=1] mission.sh <run name>       Pictures in Saved/Paris/death2/look/runs/<run name>; the match log in Saved/Paris/mission/play
R=D:/UE5Projects/RTS_Survival; OUT=$R/Saved/Paris/death2/look/runs/$1; mkdir -p $OUT; export MSYS_NO_PATHCONV=1 UE_PYTHONPATH=$R/Source/Tools/PurpleDeathGrowth/wet/match_shots PYTHONDONTWRITEBYTECODE=1; LOCK="python $R/Source/Tools/ParisMap/run_locked.py"
# "-Extra:value" in one piece: a value that starts with - is read as the next parameter otherwise.
# Without the catalogue no house can be wrapped or eaten on Coop_Paris. It goes to host and guest; play_paris.ps1 joins its arguments with spaces.
CATALOG=-RTSRuinFallCatalog=/Game/RTS_Survival/Blueprints/Environment/Paris/Haussmann/Sections/DA_ParisRuinCatalog.DA_ParisRuinCatalog
python $R/Source/Tools/PurpleDeathGrowth/wet/make_views_mission.py $1
DRAW=-Draw; CARD="$LOCK gpu pd-look --wait 600 --"      # BLIND=1: both games without drawing, no graphics card; proves the start, the camera and the materials worn
[ -n "$BLIND" ] && DRAW="" && CARD=""
for TRY in $(seq 40); do
  $CARD $LOCK ue pd-look --wait 4 -- powershell -NoProfile -ExecutionPolicy Bypass -File $R/Source/Tools/ParisMap/mission/${PLAY:-play_paris.ps1} \
    -Case Artery -Map real $DRAW -Blind guest "-Extra:-ini:Game:[/Script/RTS_Survival.PurpleDeathGrowthSettings]:bWearsWetBodies=True $CATALOG" \
    "-DrawnExtra:-PDMatchShots=$R/Source/Tools/PurpleDeathGrowth/wet/views_mission.txt" > $OUT.match.txt 2>&1
  RC=$?; [ $RC -ne 75 ] && break; sleep 30
done
echo "mission exit $RC"; tail -3 $OUT.match.txt
