#!/bin/bash
# run_defences.sh copy|real   puts the package Saved/Warsaw/defences (new Soviet positions) into a copy of the map, or into the map after a passed copy; backup by save_map.
T=D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/terrain; W=D:/UE5Projects/RTS_Survival/Saved/Warsaw
export WARSAW_REPAIR=$1 WARSAW_DEV=; [ "$2" = dev ] && WARSAW_DEV=1
case "$1" in
  copy) rm -f $W/terrain/repair_copy_passed.json*; WARSAW_BOOT=$T/req/defence_boot.py bash $T/run_editor.sh null 1500 $T/req/settle_long.py $T/req/defence_check.py && bash $T/run_repair.sh check $2;;
  real) python $T/warsaw_save_guard.py 480 || exit 4; WARSAW_BOOT=$T/req/defence_boot.py bash $T/run_editor.sh null 1500 $T/req/settle_long.py $T/req/defence_check.py;;
  *) echo "copy or real"; exit 1;;
esac
