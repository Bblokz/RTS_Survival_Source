#!/bin/bash
# finish6.sh: waits (outside every queue) until the round 6 files are free, imports what is left, proves the versions in fresh processes. DEV=1 runs in Development.
cd /d/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/heath; L=/v/RR_Velbert/heath/logs
for i in 1 2 3 4 5 6; do
  powershell -NoProfile -File free6.ps1 -Wait 60 || { echo "still held after 60 min"; exit 1; }
  sh cmdlet.sh heath6_ue.py r6b_import 150 60 > $L/imp6b.out 2>&1
  grep -a "R6 MB" $L/imp6b.out | cut -c1-200; grep -aq "LEFT 0 " $L/imp6b.out && break
done
grep -aq "LEFT 0 " $L/imp6b.out || { echo "import incomplete"; tail -5 $L/imp6b.out | cut -c1-300; exit 1; }
grep -a "HEATH PROBLEM\|Error saving" $L/imp6b.out | cut -c1-250
sh cmdlet.sh prove6.py prove6 150 20 | grep -a "PROVE\|Error\|exit" | cut -c1-600
sh cmdlet.sh ue_verify6.py verify_r6b 150 20 | grep -a "VERIFY\|exit" | cut -c1-300
date
