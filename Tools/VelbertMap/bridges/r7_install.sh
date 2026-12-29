#!/bin/bash
# sh r7_install.sh timber|map : round 7 of Bridges into the live folder, each part on its own. Only NEW files (nothing on the map uses them yet), then placement.json gets one row more and `terrain` places the package.
#   timber  SM_VEL_TrestleTimber, BP_VEL_TrestleTimber            map  redraws the layer from terrain/gen_r7, then T_, M_, BP_VEL_MapLayer
# Only in an installation window of `main`. If anything fails, the new files of this part go away again and placement.json stays as it was.
set -u
export MSYS_NO_PATHCONV=1
P=${1:-}
R=D:/UE5Projects/RTS_Survival; T=$R/Source/Tools/VelbertMap; L=V:/RR_Velbert/bridges/logs; E=D:/UnrealEngine/UE5.5_ReleaseBranch/UnrealEngine/Engine/Binaries/Win64/UnrealEditor-Cmd.exe
C=$R/Content/RTS_Survival/Blueprints/Environment/Velbert/Bridges
case "$P" in timber) NEW="Meshes/SM_VEL_TrestleTimber BP_VEL_TrestleTimber";; map) NEW="Textures/T_VEL_MapLayer Materials/M_VEL_MapLayer BP_VEL_MapLayer";; *) echo "timber or map?"; exit 1;; esac
unset BRG_HOME
if [ "${2:-}" != inside ]; then
  S=$(powershell -NoProfile -File $R/Source/Tools/AgentEditor/status.ps1 | head -1 | tr -d '\r\357\273\277'); echo "status $S"
  case "$S" in *HANDS_OFF*|*PLAYTESTING*) echo "NOT INSTALLED: $S"; exit 1;; esac
  for f in $NEW; do [ -e $C/$f.uasset ] && { echo "NOT INSTALLED: $f is already there"; exit 1; }; done
  [ $P = map ] && { python V:/RR_Velbert/bridges/minimap_layer.py gen_r7 || { echo "NOT INSTALLED: the layer was not drawn"; exit 1; }; }
  python $T/run_locked.py ue vel-bridges --wait 240 -- sh "$0" $P inside > $L/r7_install_${P}_lock.log 2>&1; tail -n 9 $L/r7_install_${P}_lock.log; exit; fi
run() { : > $L/r7_live_$P$2.log; $E $R/RTS_Survival.uproject -run=pythonscript -script=$1 -unattended -nosplash -nosound -nullrhi -NoLiveCoding -DisablePlugins=Fab,BpGeneratorUltimate -abslog=$L/r7_live_$P$2.log > /dev/null 2>&1; grep -aE "VELB|VELMM|Traceback|LogPython: Error|Error saving" $L/r7_live_$P$2.log | sed 's/^\[[^]]*\]\[[^]]*\]//' | cut -c1-300; }
has() { grep -aq "$2" $L/r7_live_$P$1.log && ! grep -aqE "Error saving|Traceback" $L/r7_live_$P$1.log; }
OK=1
if [ $P = timber ]; then
  BRG_STAGES=mesh,bp BRG_ONLY=TrestleTimber run $T/bridges/ue_build.py 1; has 1 "VELB DONE meshes 1 blueprints 1 bad \[\]" || OK=0
  BRG_STAGES=check BRG_ONLY=TrestleTimber run $T/bridges/ue_build.py 2; has 2 "VELB DONE meshes 1 blueprints 0 bad \[\]" || OK=0
else
  run $T/bridges/mm_build.py 1; has 1 "VELMM DONE built True" || OK=0
  MM_CHECK=1 run $T/bridges/mm_build.py 2; has 2 "VELMM DONE check True" || OK=0
fi
for f in $NEW; do [ -e $C/$f.uasset ] || { OK=0; echo "missing $f"; }; done
if [ $OK = 1 ]; then cp V:/RR_Velbert/bridges/placement.json V:/RR_Velbert/bridges/placement_before_r7_$P.json; python $T/bridges/make_placement.py publish > /dev/null && echo "INSTALLED $P: $(echo $NEW | wc -w) files, placement.json has $(grep -c '"label"' V:/RR_Velbert/bridges/placement.json) actors"; exit; fi
for f in $NEW; do rm -f "${C:?}"/"${f:?}".uasset; done; echo "FAILED: my new files of part $P removed, placement.json untouched"
