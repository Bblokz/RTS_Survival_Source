#!/bin/bash
# Host and guest on Coop_Paris without the graphics card; the host shoots at the ruins (URuinFallProbe). Compares both logs.
# usage: run_match.sh [more game switches]   (rehearsal without the project setting: CATALOG=1)
R=D:/UE5Projects/RTS_Survival; TOOL="python $R/Source/Tools/ParisMap/run_locked.py"
EXTRA="-RTSRuinFall=Match $*"
[ -n "$NOFALL" ] && EXTRA="$*"      # the same match without a single shot at the ruins (baseline)
# CASE=Return: the guest leaves after the first nest and comes back; rejoin_check.py compares the ruins after that
# LEAVES=2: the guest leaves and comes back twice, the second time after more falls (my own case, no CASE needed)
[ -n "$LEAVES" ] && EXTRA="$EXTRA -RTSRuinFallLeaves=$LEAVES"
# NAVLOG=1: every area that makes navigation work, by its source, and every tile that is built
[ -n "$NAVLOG" ] && EXTRA="$EXTRA -ini:Engine:[Core.Log]:LogNavigationDirtyArea=VeryVerbose,[Core.Log]:LogNavigation=Verbose"
[ -n "$CATALOG" ] && EXTRA="$EXTRA -RTSRuinFallCatalog=/Game/RTS_Survival/Blueprints/Environment/Paris/Haussmann/Sections/DA_ParisRuinCatalog.DA_ParisRuinCatalog"
# Both games run in one slot, like the mission's match.sh; what protects the PC is the memory check, before the slot is taken.
free_gb() { powershell -NoProfile -Command "[int]((Get-CimInstance Win32_OperatingSystem).FreeVirtualMemory/1MB)" | tr -d '\r'; }
RC=75
for TRY in $(seq 30); do
  W=0; until [ "$(free_gb)" -ge 36 ] || [ $W -ge 3600 ]; do sleep 20; W=$((W+20)); done
  powershell -NoProfile -ExecutionPolicy Bypass -File $R/Source/Tools/ParisMap/ruinfall/match_running.ps1 -Seconds 5400
  $TOOL ue ruins-fall --wait 120 -- \
   sh $R/Source/Tools/ParisMap/ruinfall/match_slot.sh "$EXTRA"
  RC=$?; [ $RC -ne 75 ] && break
done
[ $RC -eq 75 ] && { echo "match never started"; exit 75; }
D=$(ls -dt $R/Saved/Paris/mission/play/*_${CASE:-Play} | head -1)
echo "exit $RC  $D"
python $R/Source/Tools/ParisMap/ruinfall/compare_logs.py "$D"
{ [ "$CASE" = Return ] || [ -n "$LEAVES" ]; } && python $R/Source/Tools/ParisMap/ruinfall/rejoin_check.py "$D"
