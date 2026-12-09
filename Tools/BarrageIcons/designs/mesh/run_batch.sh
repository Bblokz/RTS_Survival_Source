#!/bin/bash
# Renders designs/mesh/<name>.py for each name (max 3 Blender at once, CPU) and composes them.
# usage: run_batch.sh <draft|final> name...
MODE=$1; shift
BI=D:/UE5Projects/RTS_Survival/Source/Tools/BarrageIcons
OUT=D:/UE5Projects/RTS_Survival/Saved/MeshIconsPBR
if [ "$MODE" = final ]; then RD=$OUT/renders; OD=$OUT/out; ARGS=""; else RD=$OUT/draft_renders; OD=$OUT/draft_out; ARGS="24 512"; fi
mkdir -p $RD/logs
cd $BI
for n in "$@"; do
  while [ $(tasklist | grep -ci blender.exe) -ge 3 ]; do sleep 2; done
  D:/Blender/BlenderSoftware/4.0/blender.exe -b --factory-startup --python designs/mesh/$n.py -- $RD $ARGS > $RD/logs/$n.log 2>&1 &
  sleep 3
done
wait
for n in "$@"; do grep -E "Traceback|Error" -A3 $RD/logs/$n.log | head -8; done
python pbr_icon_compose.py $RD $OD "$@" | tr '\n' ' '; echo
