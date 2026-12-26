#!/bin/bash
# Pictures of the fog at the own base, on ground never seen and on ground seen earlier, from one window of a match. The
# other side plays without drawing, which saves about 8 GB. Pictures in Saved/Paris/mission/look.
# usage: look_case.sh <Paris|Berlin> <host|guest: who draws> [tag] [more game arguments, for the drawn side]
R=D:/UE5Projects/RTS_Survival; MAP=$1; DRAWN=$2; TAG=${3:-$MAP}; MORE=$4; LOCK="python $R/Source/Tools/ParisMap/run_locked.py"
BLIND=$([ "$DRAWN" = host ] && echo guest || echo host)
LOOK="-RTSCoopLook=15 -RTSCoopLookTag=$TAG $MORE"
mkdir -p $R/Saved/Paris/mission/look
if [ "$MAP" = Berlin ]; then
  GAME=($R/Source/Tools/Multiplayer/coop/berlin/play/play_coop_berlin.ps1 -Case Full -Minutes 18 -Blind $BLIND -DrawnArguments "$LOOK")
else
  GAME=($R/Source/Tools/ParisMap/mission/play_paris.ps1 -Case Play -Map real -Draw -Minutes 18 -Blind $BLIND -DrawnExtra "$LOOK")
fi
# Exit 75 gives the slot back while others use the memory.
NEED=${NEED_GB:-14}
ROOM="powershell -NoProfile -Command \"if ((Get-CimInstance Win32_OperatingSystem).FreePhysicalMemory -lt ${NEED}MB) { exit 75 }\""
for TRY in $(seq 60); do
  until eval "$ROOM"; do sleep 20; done
  $LOCK gpu paris-mission --wait 60 -- $LOCK ue paris-mission --wait 4 -- "C:/Program Files/Git/usr/bin/bash.exe" -c "$ROOM || exit 75; \"\$@\"" game \
   powershell -NoProfile -ExecutionPolicy Bypass -File "${GAME[@]}"
  RC=$?; [ $RC -ne 75 ] && break
done
echo "look $MAP $DRAWN exit $RC"
