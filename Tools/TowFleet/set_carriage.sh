#!/bin/bash
# set_carriage.sh <SK_A,SK_B> : backs the meshes up once, writes their carriages and reads them back. Only while the owner is away.
cd /d/UE5Projects/RTS_Survival; export TOW_GUNS=$1
powershell -NoProfile -File Source/Tools/AgentEditor/status.ps1 | head -1 | grep -q AWAY || { echo 'the owner is there, not now'; exit 75; }
for n in ${1//,/ }; do
  f=$(python -c "import json;print(json.load(open('Source/Tools/TowFleet/guns/$n.json'))['mesh'].replace('/Game/','Content/')+'.uasset')")
  mkdir -p Saved/TowFleet/backup; [ -f Saved/TowFleet/backup/$n.uasset ] || cp "$f" Saved/TowFleet/backup/$n.uasset
done
bash Source/Tools/TowFleet/run_py.sh D:/UE5Projects/RTS_Survival/Source/Tools/TowFleet/set_carriage.py tow_set.log
