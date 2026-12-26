#!/bin/bash
# run_repair.sh copy|check|real|fresh|resave [dev]   the named things of repairs_r6.json. copy: on a copy in Saved/Warsaw, deleted afterwards. real: the map itself, with backup, only after a passed copy and only when the coordinator says so.
T=D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/terrain; W=D:/UE5Projects/RTS_Survival/Saved/Warsaw
export WARSAW_REPAIR=$1 WARSAW_DEV=; [ "$2" = dev ] && WARSAW_DEV=1      # DebugGame unless "dev" is given
case "$1" in
  copy) rm -f $W/terrain/repair_copy_passed.json*; bash $T/run_editor.sh ue 900 $T/req/repair_open.py $T/req/settle_long.py $T/req/repair_base.py $T/req/repair_r6.py && bash $T/run_repair.sh check $2;;
  check) export WARSAW_EXTRA="-ini:Engine:[/Script/NavigationSystem.RecastNavMesh]:bForceRebuildOnLoad=False"      # second process: the copy as it is in the file
         bash $T/run_editor.sh ue 900 $T/req/nav_fresh.py; RC=$?; [ -f $W/terrain/repair_copy_passed.json ] && rm -f $W/Ger_Warschau_RepairTest.umap $W/Ger_Warschau_RepairTest_Source.umap; exit $RC;;
  real) python $T/warsaw_save_guard.py 480 || exit 4; bash $T/run_editor.sh null 900 $T/req/repair_open.py $T/req/settle_long.py $T/req/repair_base.py $T/req/repair_r6.py;;
  fresh) export WARSAW_EXTRA="-ini:Engine:[/Script/NavigationSystem.RecastNavMesh]:bForceRebuildOnLoad=False"      # this process only: otherwise the load throws the stored navmesh away before anyone can ask it
         bash $T/run_editor.sh ue 900 $T/req/nav_fresh.py;;      # after the save: is the navmesh in the file the one a rebuild gives?
  resave) python $T/warsaw_save_guard.py 480 || exit 4; bash $T/run_editor.sh null 900 $T/req/resave.py;;      # after run_build.sh, then fresh
  *) echo "copy, check, real, fresh or resave"; exit 1;;
esac
