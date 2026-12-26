#!/bin/sh
# Puts the newly drawn atlas (or the dust's material) into the project: waits until no other editor holds the file (every editor with the
# map open does), then builds.   lrv_atlas.sh [atlas|dustlook]
D=/d/UE5Projects/RTS_Survival
STEP=${1:-atlas}; [ $STEP = atlas ] && NAME=T_WAR_LRV_Atlas || NAME=M_WAR_LRV_DustStreak
F=$D/Content/RTS_Survival/Blueprints/Environment/Warsaw/LivingRiver/Materials/$NAME.uasset
START=$(date +%s)
while [ $(( $(date +%s) - START )) -lt ${2:-10800} ]; do
  if python -c "open(r'$(cygpath -w $F)','r+b').close()" 2>/dev/null; then
    LRV_ONLY=$STEP sh $D/Source/Tools/WarsawMap/living_river/run_headless.sh D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/living_river/lrv_build.py $STEP | tail -5 | cut -c1-300
    [ "$(stat -c %Y $F)" -gt $START ] && { echo "$STEP saved $(date)"; exit 0; }
  fi
  sleep 4
done
echo "$STEP still held"; exit 1
