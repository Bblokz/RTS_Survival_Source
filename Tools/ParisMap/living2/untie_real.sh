#!/bin/bash
# untie_real.sh map-is-free <md5>   drops the tags of the pieces that hang on something that cannot fall, on the real Coop_Paris: backup, one save, fresh read-back.
# untie_real.sh rehearse            the same on a private copy (deleted at the end).   Only with the orchestrator's word for the real map.
R=D:/UE5Projects/RTS_Survival; S=$R/Source/Tools/ParisMap/living2; L2=$R/Saved/Paris/living2; O=$L2/logs; REAL=$R/Content/RTS_Survival/Maps/COOP/Coop_Paris.umap
case "$1" in
  map-is-free) export LIV2_MD5=$(echo "$2" | tr A-Z a-z); [ "$(md5sum "$REAL" | cut -c1-32)" = "$LIV2_MD5" ] || { echo "STOP: Coop_Paris has the md5 $(md5sum "$REAL" | cut -c1-32)"; exit 1; }
     W=untie_real; KIND=map; MODE=1; FILE=$REAL; export LIV2_MAP=/Game/RTS_Survival/Maps/COOP/Coop_Paris;;
  rehearse) W=untie_rehearse; KIND=ue; MODE=rehearse; FILE=$R/Content/RTS_Survival/Blueprints/Environment/Paris/Living2/TMP_Paris_rehearsal.umap; export LIV2_MAP=/Game/RTS_Survival/Blueprints/Environment/Paris/Living2/TMP_Paris_rehearsal
     cp "${LIV2_FROM:-$REAL}" "$FILE" || exit 1; mkdir -p $L2/before_rehearsal $L2/rehearsal; for f in air_before_save.json air_after_load.json; do cp -p $L2/$f $L2/before_rehearsal/; done
     trap 'rm -f "$FILE"; for f in air_before_save.json air_after_load.json; do cp -p $L2/$f $L2/rehearsal/; cp -p $L2/before_rehearsal/$f $L2/; done' EXIT;;
  *) echo "STOP: untie_real.sh map-is-free <md5> | rehearse"; exit 1;;
esac
powershell -ExecutionPolicy Bypass -File $R/Source/Tools/AgentEditor/status.ps1 | head -1 | grep "^AWAY" || { echo "STOP: the owner is not away"; exit 2; }
python -c "open(r'$FILE','r+b').close()" 2>/dev/null || { echo "STOP: a program holds $FILE"; exit 3; }
LIV2_REAL=$MODE LIV2_NAME=$W bash $S/session.sh $KIND 1500 $S/req_untie.py 2>&1 | tee $O/$W.txt
grep -q "saved True" $O/$W.txt || { echo "STOP: NOT saved, see $O/$W.txt"; exit 4; }
LIV2_NAME=untie_check bash $S/session.sh ue 900 $S/req_untie_check.py 2>&1 | tee $O/${W}_check.txt
grep -q "UNTIE CHECK GOOD" $O/${W}_check.txt && echo "RESULT: saved and checked, no faults, md5 $(md5sum "$FILE" | cut -c1-32)" || { echo "RESULT: saved, but the check found faults"; exit 5; }
