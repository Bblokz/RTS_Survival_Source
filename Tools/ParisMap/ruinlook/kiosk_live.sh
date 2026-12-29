#!/bin/bash
# kiosk_live.sh   roof of the burnt kiosk onto the live mesh: one mesh, no map, no Blueprint, no material. Only when the coordinator has given the time.
#   python ../run_locked.py build ruins-look --wait 600 -- <bash.exe> Source/Tools/ParisMap/ruinlook/kiosk_live.sh
R=D:/UE5Projects/RTS_Survival; T=$R/Source/Tools/ParisMap/ruinlook; W=$R/Saved/Paris/ruins2/look; K=$W/kiosk; N=SM_Paris_Kiosk_Burnt
P=$R/Content/RTS_Survival/Blueprints/Environment/Paris; A=$P/Streets/Meshes/$N.uasset; O=D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/ParisStreets
export LIMIT=400
[ -f $R/Saved/Warsaw/mission/logs/big_map.lock ] && { echo "a Warsaw game holds its map: nothing changed"; exit 3; }
S=$(powershell -NoProfile -ExecutionPolicy Bypass -File $R/Source/Tools/AgentEditor/status.ps1 | head -1); echo "status: $S"
case "$S" in *HANDS_OFF*|*PLAYTESTING*) echo "nothing changed"; exit 4;; *AWAY*|*WORKING*) ;; *) echo "status not clear: nothing changed"; exit 4;; esac
powershell -NoProfile -Command "try { \$s=[IO.File]::Open('$A','Open','ReadWrite','None'); \$s.Close() } catch { exit 1 }" || { echo "another process holds the mesh: nothing changed"; exit 8; }
B=$W/backup_import_kiosk_$(date +%m%d_%H%M); mkdir -p $B/FBX
cp -p $A $O/kit.py $O/generate_streets.py $O/ParisStreets.blend $B/ && cp -p $O/FBX/$N.fbx $B/FBX/ && cmp $A $B/$N.uasset || { echo "no backup"; exit 6; }
for f in kit.py generate_streets.py ParisStreets.blend FBX/$N.fbx; do grep -q "^$(md5sum < $O/$f | cut -c1-32)" $K/sources_before.txt || { echo "$f was changed by somebody since the preparation: nothing changed"; exit 7; }; done
back() { cp -p $B/kit.py $B/generate_streets.py $B/ParisStreets.blend $O/; cp -p $B/FBX/$N.fbx $O/FBX/; cp -p $B/$N.uasset $A; echo "FAILED: mesh and sources put back from $B"; exit 1; }
sum() { (cd $P/.. && find Paris -name '*.uasset' -exec md5sum {} + | sort -k2); }
sum > $K/md5_before.txt; echo "backup $B"; echo "start $(date +%H:%M:%S)"
cp $K/kit.py $K/generate_streets.py $K/ParisStreets.blend $O/ && cp $K/FBX/$N.fbx $O/FBX/ || back
sh $T/ruinlook_cmd.sh kiosk_import.py kiosk_import -nullrhi STEP=import
grep -q "RUINLOOK KIOSK SAVED" $W/logs/kiosk_import.log || back
echo "saved $(date +%H:%M:%S)"
sum > $K/md5_after.txt; echo "files changed (one expected; others are other agents' work):"; diff $K/md5_before.txt $K/md5_after.txt | grep '^>' | awk '{print $3}'
sh $T/ruinlook_cmd.sh kiosk_import.py kiosk_check STEP=check
grep -q "RUINLOOK KIOSK CHECK OK" $W/logs/kiosk_check.log || back
sh $T/ruinlook_cmd.sh uv_dump.py kiosk_uv -nullrhi UV_TAG=kiosk UV_ONLY=$N; (cd $T; python uv_measure.py kiosk)
for l in kiosk_import kiosk_check; do echo "$l: failed to compile $(grep -aci 'failed to compile' $W/logs/$l.log), default material $(grep -aci 'default material will be used' $W/logs/$l.log)"; done
echo "end $(date +%H:%M:%S)"
