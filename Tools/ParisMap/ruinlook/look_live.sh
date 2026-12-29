#!/bin/bash
# look_live.sh   the judged look onto the live assets: materials, houses, river walls, yards. One locked job (ue, nothing drawn), saves meshes and materials only, no map.
#   python ../run_locked.py quiet ruins-look --debuggame -- <bash.exe> Source/Tools/ParisMap/ruinlook/look_live.sh          STEPS="mat kit seine yards table" to pick
# Old assets: Saved/Paris/ruins2/look/backup. Not during a Warsaw game: it reads some of these meshes.
R=D:/UE5Projects/RTS_Survival; T=$R/Source/Tools/ParisMap/ruinlook; W=$R/Saved/Paris/ruins2/look
if cat $R/Saved/Paris/locks/*.owner 2>/dev/null | grep -q warsaw; then echo "a Warsaw job holds a slot: not started"; exit 3; fi
# Warsaw's conditions: none of its games holds its map; the owner's status right before every save
free() {
  [ -f $R/Saved/Warsaw/mission/logs/big_map.lock ] && { echo "a Warsaw game holds Ger_Warschau: stopped before $1"; exit 3; }
  S=$(powershell -NoProfile -ExecutionPolicy Bypass -File $R/Source/Tools/AgentEditor/status.ps1 | head -1); echo "status before $1: $S"
  case "$S" in *HANDS_OFF*|*PLAYTESTING*) echo "stopped before $1"; exit 4;; esac
}
free start
powershell -NoProfile -ExecutionPolicy Bypass -File $R/Source/Tools/ParisMap/ruinlook/held_files.ps1 || { echo "a running game or editor holds live assets: nothing changed"; exit 8; }
S=$(powershell -NoProfile -ExecutionPolicy Bypass -File $R/Source/Tools/AgentEditor/status.ps1 | head -1); echo "status: $S"
case "$S" in *HANDS_OFF*|*PLAYTESTING*) echo "not started"; exit 4;; esac
export LIMIT=400
if [ -z "$STEPS" ]; then     # the old state, taken right before the import
  rm -f $W/mesh_table_before.json; sh $T/ruinlook_cmd.sh mesh_table.py table_before -nullrhi TABLE_TAG=before
fi
python -c "import json; assert len(json.load(open('$W/mesh_table_before.json'))) > 90" || { echo "no table of the old meshes"; exit 5; }
P=RTS_Survival/Blueprints/Environment/Paris; B=$W/backup_import_$(date +%m%d_%H%M)      # every file the steps can overwrite
for d in Haussmann ArcInvalides Landmarks Seine Terrain/Meshes; do mkdir -p "$B/$P/$d" && cp -rp "$R/Content/$P/$d/." "$B/$P/$d/" || { echo "no backup"; exit 6; }; done
[ "$(find "$B" -name '*.uasset' | wc -l)" = "$(cd $R/Content/$P && find Haussmann ArcInvalides Landmarks Seine Terrain/Meshes -name '*.uasset' | wc -l)" ] || { echo "backup not complete"; exit 6; }
echo "backup $B"; echo "start $(date +%H:%M:%S)"
for s in ${STEPS:-mat kit seine yards table check}; do
  [ $s = table ] || free $s
  case $s in
    mat) sh $T/ruinlook_cmd.sh look_material_build.py live_mat -nullrhi LOOK_STEPS=${MAT_STEPS:-textures,live,liveothers}; grep -q "RUINLOOK MATERIAL DONE" $W/logs/live_mat.log || exit 1;;
    kit) sh $T/ruinlook_cmd.sh ../haussmann/haussmann_kit_build.py live_kit -nullrhi KIT_STEPS=meshes; grep "PARIS_HAUS done\|PARIS_HAUS FAILED" $W/logs/live_kit.log; grep -q "PARIS_HAUS done.*errors \[\]" $W/logs/live_kit.log || exit 1;;
    seine) N=$(cd $W/backup/ParisSeine/FBX; ls SM_*.fbx | grep -v Sludge | sed 's/.fbx//' | paste -sd,)
           sh $T/ruinlook_cmd.sh ../seine/ue_import.py live_seine -nullrhi PS_STAGES=mesh PS_ONLY=$N; grep -c "SEINE mesh .* OK" $W/logs/live_seine.log; grep "SEINE.*MISMATCH\|SEINE.*CHANGED" $W/logs/live_seine.log | cut -c1-300; grep -q "SEINE done" $W/logs/live_seine.log || exit 1;;
    yards) sh $T/ruinlook_cmd.sh ../terrain/paris_yards_import.py live_yards -nullrhi; grep "PARIS_YARDS" $W/logs/live_yards.log | cut -c1-220; [ "$(grep -c "PARIS_YARDS .* saved True" $W/logs/live_yards.log)" = 4 ] || { echo "not all four yard meshes saved"; exit 1; };;
    table) sh $T/ruinlook_cmd.sh mesh_table.py live_table -nullrhi TABLE_TAG=after; python $T/mesh_table.py before after -q;;
    check) sh $T/ruinlook_cmd.sh look_material_build.py live_check LOOK_STEPS=stats LOOK_TAG=live | cut -c1-1500
       grep -q "RUINLOOK MATERIAL DONE" $W/logs/live_check.log || exit 1
       for l in live_mat live_kit live_seine live_yards live_table live_check; do echo "$l: failed to compile $(grep -aci 'failed to compile' $W/logs/$l.log), default material $(grep -aci 'default material will be used' $W/logs/$l.log)"; done;;
  esac
  echo "$s done $(date +%H:%M:%S)"
done
