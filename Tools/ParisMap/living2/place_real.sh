#!/bin/bash
# place_real.sh map-is-free <md5 of the agreed file>   ONE command: puts the second living set on the real Coop_Paris, saves it, reads it back fresh and checks it.
# ONLY after the orchestrator wrote "the map is free for you"; without the word map-is-free it does nothing.
# Safe to run again: it replaces only PAR_LIV2_ actors. The map is backed up in Saved/Paris/map_backups/ first.
# place_real.sh rehearse [ue|gpu]   (ue = without the graphics card, the default) the same steps on a private copy (TMP_Paris_rehearsal, deleted at the end); the real map is only read.
#   LIV2_FROM=<file.umap> place_real.sh rehearse   the same on a copy of that map file (a trial map of terrain). Its lists go to Saved/Paris/living2/rehearsal/.
# Steps: owner status -> map file free -> measure heights and actors of the map as it is now -> place -> does anything of both sets hang in the air? then stop, nothing saved -> backup, save -> new editor -> count and check.
R=D:/UE5Projects/RTS_Survival; S=$R/Source/Tools/ParisMap/living2; O=$R/Saved/Paris/living2/logs; mkdir -p $O
REAL=$R/Content/RTS_Survival/Maps/COOP/Coop_Paris.umap
case "$1" in
  map-is-free) export LIV2_MD5=$(echo "$2" | tr A-Z a-z); [ ${#LIV2_MD5} = 32 ] || { echo "STOP: give the md5 of the agreed map file: place_real.sh map-is-free <md5>"; exit 1; }
     [ "$(md5sum "$REAL" | cut -c1-32)" = "$LIV2_MD5" ] || { echo "STOP: Coop_Paris has another md5: $(md5sum "$REAL" | cut -c1-32)"; exit 1; }
     W=real; KIND=map; FILE=$REAL; export LIV2_MAP=/Game/RTS_Survival/Maps/COOP/Coop_Paris;;
  rehearse) W=rehearse; KIND=${2:-ue}; FILE=$R/Content/RTS_Survival/Blueprints/Environment/Paris/Living2/TMP_Paris_rehearsal.umap
     export LIV2_MAP=/Game/RTS_Survival/Blueprints/Environment/Paris/Living2/TMP_Paris_rehearsal; cp "${LIV2_FROM:-$REAL}" "$FILE" || exit 1; L2=$R/Saved/Paris/living2; KEEP=$L2/before_rehearsal; mkdir -p $KEEP
     LISTS="placed2.json survey.json heights.f32 heights_who.i32 others_before.json air_before_save.json air_after_load.json"      # a trial must not replace the lists of the real map
     for f in $LISTS; do cp -p $L2/$f $KEEP/; done; trap 'rm -f "$FILE"; mkdir -p $L2/rehearsal; for f in $LISTS; do cp -p $L2/$f $L2/rehearsal/; cp -p $KEEP/$f $L2/; done' EXIT;;
  *) echo "STOP: this saves the real Coop_Paris. Only when the map was given to you: place_real.sh map-is-free. Trial on a copy: place_real.sh rehearse"; exit 1;;
esac
powershell -ExecutionPolicy Bypass -File $R/Source/Tools/AgentEditor/status.ps1 | head -1 | tee $O/${W}_status.txt
grep -q "^AWAY" $O/${W}_status.txt || { echo "STOP: the owner is not away, so no headless change of the map"; exit 2; }
python -c "open(r'$FILE','r+b').close()" 2>/dev/null || { echo "STOP: another editor holds $FILE, nothing done"; exit 3; }
cp $R/Saved/Paris/living2/placed2.json $O/placed2_of_the_saved_map.json      # a stopped run must not leave a list that does not fit the map
MODE=1; [ $W = rehearse ] && MODE=rehearse
LIV2_REAL=$MODE LIV2_NAME=$W bash $S/session.sh $KIND 1500 $S/req_survey.py $S/req_save_real.py 2>&1 | tee $O/${W}_place.txt
grep -q "saved True" $O/${W}_place.txt || { cp $O/placed2_of_the_saved_map.json $R/Saved/Paris/living2/placed2.json; grep "AIR FAULT\|^RuntimeError\|STOP" $O/${W}_place.txt; echo "STOP: NOT saved, see $O/${W}_place.txt"; exit 4; }
LIV2_NAME=check bash $S/session.sh ue 900 $S/req_verify.py $S/req_birdcheck.py 2>&1 | tee $O/${W}_check.txt
python $S/living2_count.py $R/Saved/Paris/living2/placed2.json | tee $O/${W}_count.txt
grep -q "faults \[\] 0" $O/${W}_check.txt && grep -q "AIR checked .* faults 0$" $O/${W}_check.txt && echo "RESULT: saved and checked, no faults" || { echo "RESULT: saved, but the check found faults, see $O/${W}_check.txt"; exit 5; }
