#!/bin/bash
# window_imports.sh: the waiting imports of vault, death, living-city and living-river, for the common import window (12-25). Orchestrator only.
# Vault, death and living-city run one after the other in a Development slot, the boat beside them in a DebugGame slot. Saves nothing but those packages' own files.
R=D:/UE5Projects/RTS_Survival; T=$R/Source/Tools/WarsawMap; O=$R/Saved/Warsaw/main/window; mkdir -p $O; rm -f $O/*.txt
S=$(powershell -NoProfile -File $R/Source/Tools/AgentEditor/status.ps1 | head -1 | tr -d '\r')
[ "$S" = AWAY ] || { echo "STOP: status $S"; exit 1; }
( sh $T/vault/import_last.sh > $O/vault.txt 2>&1; bash $T/death/set_factor.sh 2 > $O/death.txt 2>&1; bash $T/livingcity/import_smoke.sh > $O/smoke.txt 2>&1; echo "exit=$?" >> $O/smoke.txt ) &
LRV_ONLY=meshes LRV_KEYS=SandBoat sh $T/living_river/run_headless.sh $T/living_river/lrv_build.py boat > $O/boat.txt 2>&1 &
wait
for f in vault death smoke boat; do echo "== $f"; tail -6 $O/$f.txt | cut -c1-250; done
grep -q "UPDATE DONE" $O/vault.txt && ! grep -q "Error saving" $O/vault.txt && echo "vault OK" || echo "vault NOT OK"
[ "$(tail -1 $O/death.txt)" = SAVED ] && echo "death OK" || echo "death NOT OK"
! grep -qE "Error saving|Traceback|LogPython: Error" $O/boat.txt && grep -q "WARLRV DONE errors: 0" $O/boat.txt && echo "boat OK" || echo "boat NOT OK"
date +"end %T"
