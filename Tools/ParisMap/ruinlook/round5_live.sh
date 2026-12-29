#!/bin/bash
# round5_live.sh   the last pieces with drawn-out pictures onto the live assets: 11 river meshes, 4 column and statue meshes, 3 fallen roofs. Meshes only, no map, no Blueprint, no material.
#   python ../run_locked.py build ruins-look --wait 600 -- <bash.exe> Source/Tools/ParisMap/ruinlook/round5_live.sh
R=D:/UE5Projects/RTS_Survival; P=$R/Source/Tools/ParisMap; T=$P/ruinlook; W=$R/Saved/Paris/ruins2/look; H=$R/Content/RTS_Survival/Blueprints/Environment/Paris
export LIMIT=400
SEINE=SM_PSeine_Quay_Plain,SM_PSeine_Quay_A,SM_PSeine_Quay_B,SM_PSeine_Quay_C,SM_PSeine_Quay_Broken,SM_PSeine_Quay_Short,SM_PSeine_ExcursionBoat,SM_PSeine_MetroCar,SM_PSeine_Trunk_A,SM_PSeine_Trunk_B,SM_PSeine_Concorde_Structure
free() {
  [ -f $R/Saved/Warsaw/mission/logs/big_map.lock ] && { echo "a Warsaw game holds Ger_Warschau: stopped before $1"; exit 3; }
  S=$(powershell -NoProfile -ExecutionPolicy Bypass -File $R/Source/Tools/AgentEditor/status.ps1 | head -1); echo "status before $1: $S"
  case "$S" in *HANDS_OFF*|*PLAYTESTING*) echo "stopped before $1"; exit 4;; esac
}
free start
powershell -NoProfile -ExecutionPolicy Bypass -File $T/held_files.ps1 || { echo "a running game or editor holds live assets: nothing changed"; exit 8; }
rm -f $W/mesh_table_r5before.json $W/mesh_table_r5after.json
sh $T/ruinlook_cmd.sh mesh_table.py r5_table_before -nullrhi TABLE_TAG=r5before
python -c "import json; assert len(json.load(open('$W/mesh_table_r5before.json'))) > 90" || { echo "no table of the old meshes"; exit 5; }
B=$W/backup_import_$(date +%m%d_%H%M)
for d in ArcInvalides/Meshes Seine/Meshes Terrain/Meshes; do mkdir -p "$B/$d" && cp -rp "$H/$d/." "$B/$d/" || { echo "no backup"; exit 6; }; done
[ "$(find "$B" -name '*.uasset' | wc -l)" = "$(cd $H && find ArcInvalides/Meshes Seine/Meshes Terrain/Meshes -name '*.uasset' | wc -l)" ] || { echo "backup not complete"; exit 6; }
(cd $H/.. && find Paris -name '*.uasset' -exec md5sum {} + | sort -k2) > $W/r5_md5_before.txt
echo "backup $B"; echo "start $(date +%H:%M:%S)"
free seine; sh $T/ruinlook_cmd.sh ../seine/ue_import.py r5_seine -nullrhi PS_STAGES=mesh PS_ONLY=$SEINE
grep "SEINE compare\|MISMATCH" $W/logs/r5_seine.log | cut -c1-400; [ "$(grep -c "SEINE compare .* SAME" $W/logs/r5_seine.log)" = 11 ] || echo "SEINE: not all 11 the same, see the table"
grep -q "SEINE done" $W/logs/r5_seine.log || exit 1
free statues; sh $T/ruinlook_cmd.sh ../arcinvalides/pai_ue_build.py r5_inv -nullrhi PAI_STEPS=meshes PAI_ONLY=Inv_ColumnDrums,Inv_Statue; grep "PAI " $W/logs/r5_inv.log | cut -c1-300; grep -q "PAI RESULT OK" $W/logs/r5_inv.log || exit 1
free roofs; sh $T/ruinlook_cmd.sh ../terrain/paris_roofs_import.py r5_roofs -nullrhi; grep "PARIS_ROOF" $W/logs/r5_roofs.log | cut -c1-300; [ "$(grep -c "PARIS_ROOF .* saved True" $W/logs/r5_roofs.log)" = 3 ] || exit 1
echo "last save $(date +%H:%M:%S)"
(cd $H/.. && find Paris -name '*.uasset' -exec md5sum {} + | sort -k2) > $W/r5_md5_after.txt; echo "files changed:"; diff $W/r5_md5_before.txt $W/r5_md5_after.txt | grep '^>' | awk '{print $3}'
sh $T/ruinlook_cmd.sh mesh_table.py r5_table_after -nullrhi TABLE_TAG=r5after; (cd $T; python mesh_table.py r5before r5after) > $W/r5_table_compare.txt; tail -1 $W/r5_table_compare.txt
sh $T/ruinlook_cmd.sh uv_dump.py r5_uv -nullrhi UV_TAG=r5
sh $T/ruinlook_cmd.sh round5_load.py r5_load
for l in r5_seine r5_inv r5_roofs r5_load; do echo "$l: failed to compile $(grep -aci 'failed to compile' $W/logs/$l.log), default material $(grep -aci 'default material will be used' $W/logs/$l.log)"; done
echo "end $(date +%H:%M:%S)"
