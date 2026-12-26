#!/bin/bash
# The 16 pocket blocks without loose floor plates, inside a "quiet" job that already holds every slot, so without run_locked.py.
# Saves only Warsaw/Pockets/Meshes/SM_WAR_*. Old files: Saved/Warsaw/tenements/before_slab/. Last line: FLOORS OK or FLOORS FAULT <reason>.   "dry": saves nothing.
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival; L=$R/Saved/Warsaw/tenements/logs; C=$R/Content/RTS_Survival/Blueprints/Environment/Warsaw/Pockets/Meshes
N="BR_S0 BR_W0 BR_W1 PW_N0 PW_S0 PW_W0 PW_W1 OT_N0 OT_N1 OT_E2 OT_E3 OT_S0 OT_W0 OT_W1 OT_W2 OT_W3"
B=$R/Saved/Warsaw/tenements/before_slab/assets
changed() { local out= n; for n in $N; do cmp -s "$C/SM_WAR_$n.uasset" "$B/SM_WAR_$n.uasset" || out="$out $n"; done; echo "${out:- none}"; }
fault() { echo "FLOORS FAULT $*; new files are in for:$(changed)"; exit 1; }
run() {
  rm -f "$L/floor_$1.log"
  FLOOR_MODE=$1 timeout -k 5 $2 "D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" $R/RTS_Survival.uproject -run=pythonscript "-script=$R/Source/Tools/WarsawMap/tenements/floor_fix_import.py" -unattended -nosplash -nullrhi -NoSound -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$L/floor_$1.log > /dev/null 2>&1
  echo "$1 exit=$? $(date +%T)"
  grep -a "WAR_TEN FLOOR BAD" $L/floor_$1.log | sed 's/.*FLOOR BAD //' | cut -c1-260 | head -5
  grep -aq "WAR_TEN FLOOR $1 OK" $L/floor_$1.log
}
date +%T
if [ "$1" = dry ]; then run dry 170 || fault "dry run"; run readold 100 || fault "dry read-back"; echo "FLOORS OK (dry, nothing saved)"; exit 0; fi
grep -q "shield-rails-ship" $R/Saved/Paris/locks/build.owner 2>/dev/null && fault "the Shipping build is running, nothing started"
O=$(powershell -NoProfile -File $R/Source/Tools/AgentEditor/status.ps1 | head -1 | tr -d '\r'); case "$O" in PLAYTESTING|HANDS_OFF) fault "owner status $O, nothing started";; esac
free() { for n in $N; do python -c "import sys; open(sys.argv[1], 'r+b').close()" "$C/SM_WAR_$n.uasset" 2>/dev/null || { H=$n; return 1; }; done; }
E=$(( $(date +%s) + 40 )); until free; do [ $(date +%s) -gt $E ] && fault "SM_WAR_$H is held by another program, nothing imported"; sleep 3; done
run import 170 || fault "import: $(grep -aoE 'FLOOR BAD .*|Ran out of memory' $L/floor_import.log | head -1 | cut -c1-200 | grep . || echo 'see logs/floor_import.log')"
run read 80 || fault "saved, but the read-back is not right; old files in Saved/Warsaw/tenements/before_slab/assets"
echo "FLOORS OK"
