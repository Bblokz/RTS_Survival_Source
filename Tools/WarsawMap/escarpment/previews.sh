#!/bin/sh
# Small Blender previews of the package, one generator per hold of the preview lane:  sh previews.sh [gen_kit.py ...]
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival
E=D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/WarsawEscarpment
B=D:/Blender/BlenderSoftware/5/Blender5.0.exe
L=$R/Saved/Warsaw/escarpment/previews.log
[ $# -gt 0 ] || set -- gen_kit.py gen_ways.py gen_spurs.py gen_praga.py gen_palm.py
: > $L
for f in "$@"; do
  shots=1; [ "$f" = gen_kit.py ] && shots="[('s1',-48,42,48,90),('s2',-16,42,48,90),('s3',16,42,48,90),('s4',48,42,48,90)]"
  t=$(date +%s)
  python $R/Source/Tools/WarsawMap/run_locked.py preview escarpment -- $B -b --factory-startup --python $E/$f -- all "$shots" < /dev/null >> $L 2>&1
  echo "$f exit $? $(( $(date +%s) - t )) s"
done
grep -c SHOT $L; grep -E "Error|Traceback|no room" $L
