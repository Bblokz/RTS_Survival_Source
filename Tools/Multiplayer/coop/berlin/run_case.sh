#!/bin/bash
# Plays one Berlin case and stops early when the match is refused. usage: run_case.sh <Case> <minutes> [extra play_coop_berlin.ps1 switches, e.g. -Package E:/RR_test/Shipping/Windows -OffScreen]
cd /d/UE5Projects/RTS_Survival/Source/Tools/Multiplayer/coop/berlin
powershell -NoProfile -ExecutionPolicy Bypass -File play/play_coop_berlin.ps1 -Check -Case $1 -Minutes $2 "${@:3}" & W=$!
sleep 20; D=$(ls -td /d/UE5Projects/RTS_Survival/Saved/Multiplayer/berlin/play/*/ | head -1)
while kill -0 $W 2>/dev/null; do
 if grep -q 'match start refused\|Fatal error' $D/host.log $D/guest.log 2>/dev/null; then sleep 6; powershell -NoProfile -ExecutionPolicy Bypass -File stop_play.ps1; break; fi; sleep 3
done; wait $W; echo "case $1 exit $? $D"
