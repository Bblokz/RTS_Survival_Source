#!/bin/bash
# run_build.sh build|resave|fresh <tag>     build: place everything, check, save (new process 1). resave: open, rebuild the navmesh, check, save (process 2). fresh: is the navmesh in the file good? saves nothing (process 3).
T=D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/terrain; export VELBERT_TAG=$2
case "$1" in
  build) VELBERT_BOOT=$T/req/build.py bash $T/run_editor.sh null 1500 $T/req/settle.py $T/req/nav_save.py;;
  resave) python $T/vel_save_guard.py 480 || exit 4; VELBERT_BOOT=$T/req/resave.py bash $T/run_editor.sh null 1500;;
  fresh) VELBERT_EXTRA="-ini:Engine:[/Script/NavigationSystem.RecastNavMesh]:bForceRebuildOnLoad=False" bash $T/run_editor.sh ue 900 $T/req/nav_fresh.py;;
  *) echo "build, resave or fresh"; exit 1;;
esac
