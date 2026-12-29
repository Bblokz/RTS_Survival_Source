#!/bin/bash
# chain_dev.sh <tag> [first step]   Development editor: materials, build, resave, fresh, pictures; stops at the first failure. First step: materials|build|resave|fresh|pics
T=D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/terrain; L=V:/RR_Velbert/terrain/logs; export VELBERT_DEV=1
FROM=${2:-materials}; GO=""
want() { [ "$1" = "$FROM" ] && GO=1; [ -n "$GO" ]; }
fail() { echo "$1 failed"; tail -${3:-30} "$2" | cut -c1-300; exit 1; }
if want materials; then for try in 1 2 3 4; do python $T/held.py 600; LINES_OUT=30 bash $T/run_cmdlet.sh $T/vel_materials.py materials render > $L/materials.txt 2>&1; grep -q "^exit 0" $L/materials.txt && break; done      # other people's games may hold the files
  grep -q "^exit 0" $L/materials.txt || fail materials $L/materials.txt; echo "materials done $(date +%H:%M)"; fi
for s in build resave fresh; do want $s || continue; bash $T/run_build.sh $s $1 > $L/${s}_$1.txt 2>&1 || fail $s $L/${s}_$1.txt; echo "$s done $(date +%H:%M)"; done
if want pics; then VELBERT_TAG=$1 VELBERT_CHANNEL=terrain-pics bash $T/run_editor.sh gpu 1500 $T/req/pics.py > $L/pics_$1.txt 2>&1 || fail pictures $L/pics_$1.txt; echo "pictures done $(date +%H:%M)"; fi
