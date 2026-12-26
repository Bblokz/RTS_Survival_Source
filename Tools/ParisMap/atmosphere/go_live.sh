#!/bin/bash
# go_live.sh   once, after the round 8 save, on the coordinator's word: open fog with its new shape, torn smoke, placement on the map, no dust devils on Paris.
# Stops at the first thing that is not right.  The assets as they were: Saved/Paris/atmo/before_golive/.   Nobody may have the map open.
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival; A=$R/Source/Tools/ParisMap/atmosphere; L=$R/Saved/Paris/atmo/logs; K=$R/Saved/Paris/atmo/before_golive; C=$R/Content/RTS_Survival/Blueprints/Environment/Paris/Atmosphere
S=$(powershell -NoProfile -ExecutionPolicy Bypass -File $R/Source/Tools/AgentEditor/status.ps1 | head -1 | tr -d '\r'); echo "owner: $S"
case "$S" in AWAY|WORKING) ;; *) echo "STOP: the owner is $S"; exit 1;; esac
python -c "open('$R/Content/RTS_Survival/Maps/COOP/Coop_Paris.umap','r+b').close()" || { echo "STOP: the map is held by a program"; exit 1; }
[ -d "$K" ] || { mkdir -p "$K" && cp $C/*ParisAtmo_Fog* $C/NS_ParisAtmo_Smoulder_* $R/Config/DefaultGame.ini "$K/"; } || { echo "STOP: no copy of the old assets"; exit 1; }
ls "$K" | grep -v TMP_
cd $A && python atmo_fog_gen.py > $L/golive_gen.txt 2>&1 || { tail -5 $L/golive_gen.txt; echo "STOP: fog shape"; exit 1; }
tail -4 $L/golive_gen.txt
bash go_live_assets.sh || { echo "STOP: nothing done on the map"; exit 1; }          # first run, 25 Dec: the files were held by a measuring run, nothing was saved, and only DONE was asked for
cp $R/Config/DefaultGame.ini $L/DefaultGame_before.ini && python dust_off.py && diff $L/DefaultGame_before.ini $R/Config/DefaultGame.ini
bash apply_to_map.sh
