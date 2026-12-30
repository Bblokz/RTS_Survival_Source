#!/bin/bash
# Builds rigged models on the processor. usage: bash build.sh Crawler [Ram ...] [-- --draft|--shots-only|--no-shots]
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival; W=$R/Saved/PurpleFaction/units/models/Logs
NAMES=(); while [ $# -gt 0 ] && [ "$1" != "--" ]; do NAMES+=("$1"); shift; done; shift
for n in "${NAMES[@]}"; do
  (D:/Blender/BlenderSoftware/4.0/blender.exe --background --factory-startup -t 5 --python-exit-code 1 \
    --python $R/Source/Tools/PurpleDeathUnits/models/build_units.py -- $n "$@" > $W/build_$n.log 2>&1; echo "$n exit $?") &
done; wait
for n in "${NAMES[@]}"; do grep -ahE "^(UV|BAKE|HEAL|GLASS|BUILT|SHOT|SMALL|PARTS|PDU)|Error|error|File \"D" $W/build_$n.log | cut -c1-330; done
