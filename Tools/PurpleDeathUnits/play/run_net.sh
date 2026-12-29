#!/bin/bash
# Host and guest on this PC without the graphics card: the host plays -PDUnitsTest, both log what they see of the units.
#   run_net.sh [seconds] [more host flags, separated by commas]
# Output: Saved/Multiplayer/pd_units (results.txt, compare.txt, errors_client.txt)
R=D:/UE5Projects/RTS_Survival
if [ -z "$PDP_INSIDE" ]; then
  export PDP_INSIDE=1
  exec E:/Python11/python.exe $R/Source/Tools/ParisMap/run_locked.py ue pd-units-play --wait 90 --debuggame -- "C:/Program Files/Git/usr/bin/bash.exe" $R/Source/Tools/PurpleDeathUnits/play/run_net.sh "$@"
fi
export PATH=/usr/bin:/mingw64/bin:$PATH MSYS_NO_PATHCONV=1
UE='D:\UnrealEngine\UE5.5_ReleaseBranch\UnrealEngine\Engine\Binaries\Win64\UnrealEditor-Win64-DebugGame-Cmd.exe'
powershell -NoProfile -ExecutionPolicy Bypass -File $R/Source/Tools/Multiplayer/run_net_smoke.ps1 -Label pd_units -Seconds ${1:-240} -Editor "$UE" \
  -ExtraHostFlags "PDUnitsTest,PDUnitsNoCover,PDUnitsStay,PDUnitsWatch${2:+,$2}" -ExtraClientFlags "PDUnitsWatch" 2>&1 | cut -c1-300 | tail -40
