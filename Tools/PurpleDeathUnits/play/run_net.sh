#!/bin/bash
# Host and guest on this PC without the graphics card: the host plays -PDUnitsTest, both log what they see of the units.
#   run_net.sh [seconds] [more host flags, separated by commas]
# PDP_NET=float plays -PDFloatTest instead, into Saved/Multiplayer/pd_float. Its last units stand in the growth at the end.
# Output: Saved/Multiplayer/pd_units (results.txt, compare.txt, errors_client.txt)
R=D:/UE5Projects/RTS_Survival
if [ -z "$PDP_INSIDE" ]; then
  export PDP_INSIDE=1
  exec E:/Python11/python.exe $R/Source/Tools/ParisMap/run_locked.py ue pd-units-play --wait 90 --debuggame -- "C:/Program Files/Git/usr/bin/bash.exe" $R/Source/Tools/PurpleDeathUnits/play/run_net.sh "$@"
fi
export PATH=/usr/bin:/mingw64/bin:$PATH MSYS_NO_PATHCONV=1
LABEL=pd_units; TEST=PDUnitsTest,PDUnitsStay
[ "$PDP_NET" = float ] && { LABEL=pd_float; TEST=PDFloatTest,PDFloatStay; }
UE='D:\UnrealEngine\UE5.5_ReleaseBranch\UnrealEngine\Engine\Binaries\Win64\UnrealEditor-Win64-DebugGame-Cmd.exe'
powershell -NoProfile -ExecutionPolicy Bypass -File $R/Source/Tools/Multiplayer/run_net_smoke.ps1 -Label $LABEL -Seconds ${1:-240} -Editor "$UE" \
  -ExtraHostFlags "$TEST,PDUnitsWatch${2:+,$2}" -ExtraClientFlags "PDUnitsWatch" 2>&1 | cut -c1-300 | tail -40
