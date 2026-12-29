#!/bin/bash
# landmark_save.sh <md5 of the agreed map>   the whole turn: eight Blueprints (backup, save), read fresh and tested, then the tags in Coop_Paris (backup, one save, fresh read-back). Stops at the first doubt.
R=D:/UE5Projects/RTS_Survival; S=$R/Source/Tools/ParisMap/living2; L2=$R/Saved/Paris/living2; MAP=$R/Content/RTS_Survival/Maps/COOP/Coop_Paris.umap
powershell -NoProfile -File $R/Source/Tools/AgentEditor/status.ps1 | head -1 | grep "^AWAY" || { echo "STOP: the owner is not away"; exit 2; }
[ "$(md5sum $MAP | cut -c1-32)" = "$1" ] || { echo "STOP: the map is $(md5sum $MAP | cut -c1-32)"; exit 3; }
grep -s "shield-rails-ship" $R/Saved/Paris/locks/build.owner && { echo "STOP: Shipping build"; exit 4; }
bash $S/run_headless.sh $S/landmark_save.py landmark_save | tee $L2/logs/landmark_save.txt
[ $(grep -c "LANDMARK BP_.*saved True" $L2/logs/landmark_save.txt) = 8 ] || { echo "STOP: not all eight Blueprints were saved"; exit 5; }
LM_SAVED=1 bash $S/landmark_test.sh | grep "END\|FAULT\|placed\|DONE"      # fresh from disk, 260 hits
[ $(grep -c "LMTEST END round 2 .*'health': [1-9].*'hidden': False, 'solid': True" $L2/logs/landmark_test_saved.log) -ge 8 ] || { echo "STOP: the saved Blueprints did not pass, the map is not touched"; exit 6; }
bash $S/untie_real.sh map-is-free $1
