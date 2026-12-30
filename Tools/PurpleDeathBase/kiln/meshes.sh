#!/bin/bash
# Models and skins of the Glass Kiln and its bow, no Unreal, both at the same time ("nobake" keeps the skins). Logs: Saved/PurpleFaction/base/kiln/build_{body,bow}.log
cd D:/UE5Projects/RTS_Survival; T=Source/Tools/PurpleDeathBase/kiln; O=Saved/PurpleFaction/base/kiln
for w in body bow; do D:/Blender/BlenderSoftware/4.0/blender.exe --background -t 8 --python $T/build_kiln.py -- $w "$@" > $O/build_$w.log 2>&1 & done; wait
for w in body bow; do grep -E "Error|Traceback|line [0-9]|PART|UV used|BAKED|PICTURES|KILN_DONE" $O/build_$w.log | cut -c1-240; grep -q KILN_DONE $O/build_$w.log || { echo "$w FAILED"; tail -12 $O/build_$w.log; }; done
