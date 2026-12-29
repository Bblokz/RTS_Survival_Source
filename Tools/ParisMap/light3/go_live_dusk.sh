#!/bin/bash
# go_live_dusk.sh map-is-free <md5 of the agreed Coop_Paris.umap>    ONE save of the real map: light B "Violet dusk" + living2's repair (pennant line, parachute).  About 15 minutes.
# go_live_dusk.sh rehearse [ue|gpu]                                  the same on a private copy, which is deleted; the smoke and fog colours are only printed.
# ONLY after the coordinator's word, and nobody may have the map open.  DUSK_ACTORS=<n>: actors the map must have before (default 2855).
# It runs living2/place_real.sh (owner status, md5, backup, navmesh, save, fresh read) with one step more before the save and one more in the check.
# Back again: the backup in Saved/Paris/map_backups/ and Saved/Paris/light3/MPC_ParisAtmosphere_before.uasset.
export MSYS_NO_PATHCONV=1 DUSK_ACTORS=${DUSK_ACTORS:-2855}
R=D:/UE5Projects/RTS_Survival; P=$R/Source/Tools/ParisMap; A=$P/light3; O=$R/Saved/Paris/light3; RUN=$O/logs/place_real_with_light.sh
MPC=$R/Content/RTS_Survival/Blueprints/Environment/Paris/Atmosphere/MPC_ParisAtmosphere.uasset; MAPS=$R/Content/RTS_Survival/Maps/COOP
case "$1" in map-is-free|rehearse) ;; *) sed -n 2,4p "$0"; exit 1;; esac
W=real; [ "$1" = rehearse ] && W=rehearse
# the light steps go into living2's own script; a rehearsal also writes down size and navmesh tiles of the copy before it is deleted
sed -e "s#\$S/req_survey.py \$S/req_save_real.py#\$S/req_survey.py $A/req_light.py \$S/req_save_real.py#" \
    -e "s#\$S/req_verify.py \$S/req_birdcheck.py#\$S/req_verify.py \$S/req_birdcheck.py $A/req_light_check.py#" \
    -e "s#^python \$S/living2_count.py#python $P/terrain/umap_tiles.py \"\$FILE\" | tee $O/logs/tiles_$W.txt\n&#" $P/living2/place_real.sh > $RUN
[ "$(grep -c "light3/req_light\|umap_tiles.py" $RUN)" = 3 ] || { echo "FAIL: living2/place_real.sh has changed, the light step does not fit any more; nothing done"; exit 1; }
echo "before: $(python $P/terrain/umap_tiles.py $MAPS/Coop_Paris.umap)"
bash $RUN "$@"; RC=$?
CHECK=$R/Saved/Paris/living2/logs/${W}_check.txt
[ $RC = 0 ] || { echo "FAIL: exit $RC, smoke and fog colours not changed"; exit $RC; }
echo "after:  $(cat $O/logs/tiles_$W.txt)"
grep "DUSK CHECK" $CHECK; grep -q "DUSK CHECK .*light faults \[\] end" $CHECK || { echo "FAIL: the light is not complete in the saved map, see $CHECK"; exit 6; }
if [ $W = real ]; then
  [ -f $O/MPC_ParisAtmosphere_before.uasset ] || cp -p $MPC $O/MPC_ParisAtmosphere_before.uasset
  bash $P/atmosphere/run_cmdlet.sh $A/light_apply.py dusk_colours colours | tee $O/logs/colours.txt
  grep -q "colours saved True" $O/logs/colours.txt || { echo "FAIL: the map is saved, but the smoke and fog colours are not"; exit 7; }
  md5sum $MAPS/Coop_Paris.umap
else bash $P/atmosphere/run_cmdlet.sh $A/light_apply.py dusk_colours colours_try; fi
echo "PASS $W"
