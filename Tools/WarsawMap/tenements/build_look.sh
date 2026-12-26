#!/bin/sh
# Only the look: textures, material instances, track decals; then the placement in memory. sh build_look.sh  (run_locked.py ue tenements --debuggame)
H=$(dirname "$0")
for s in war_material_build:material war_track_build:track war_dry_place:dry; do
  sh "$H/ten_cmd.sh" ${s%%:*}.py ${s##*:} -nullrhi | grep -E "MATERIALS DONE|TRACK done|WAR_TEN DRY|exit|Error" | grep -v "Trace Server\|Callstack\|CachedAssetRegistry" | tail -4 | cut -c1-700
done
