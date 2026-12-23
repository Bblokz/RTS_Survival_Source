#!/usr/bin/env bash
# Checks in the running game (headless, no graphics card) that every Soviet vehicle gets its team colour and that each
# mesh with a chevron gets its place: spawns vehicles.txt with a colour for player 1, without one, and for player 2.
# Needs the DebugGame editor target. Usage: run_chevron_test.sh   -> prints PASS or the failures
W=D:/UE5Projects/RTS_Survival/Saved/SovietVehicleTeamColor
E=${RTS_EDITOR:-/d/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Win64-DebugGame-Cmd.exe}
HERE="$(cd "$(dirname "$0")" && pwd)"
run() { # name, extra switches
  local n=$1; shift; rm -f "$W/test_$n.tsv"
  MSYS_NO_PATHCONV=1 timeout 580 "$E" "D:/UE5Projects/RTS_Survival/RTS_Survival.uproject" /Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall \
    -game -unattended -nop4 -nosound -nullrhi -DisablePlugins=Fab -benchmark -fps=30 -VeterancyCamoInventory \
    "-VCIList=$W/vehicles.txt" "-VCIOut=$W/test_$n.tsv" "-VCIAt=16796,-15808" "$@" "-abslog=$W/test_$n.log" > /dev/null 2>&1
}
# Side by side when there is room for three games (about 10 GB each), else one after the other.
FREE=$(powershell -NoProfile -Command "[int]((Get-CimInstance Win32_OperatingSystem).FreeVirtualMemory/1MB)" | tr -d '\r'); echo "free memory ${FREE} GB"
together() { [ "$FREE" -ge 34 ]; }
run color -VCITeamColor=0.8,0.02,0.02 & together || wait
run none "-VCITeamColor=none" & together || wait
run enemy -VCITeamColor=0.8,0.02,0.02 -VCIPlayer=2 & wait
python "$HERE/check_chevron_test.py"
