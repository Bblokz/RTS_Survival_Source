#!/bin/bash
# Hands the mission to the importer of the map agent (placement.json, place.py). Only when the assets exist: the importer takes a package at once.
source D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/mission/content/unreal_run.sh
F=$R/Content/RTS_Survival/Blueprints/Missions/GerCampaign/Warsaw
for NAME in BP_WarsawDirector Mission_Warsaw_Praga Mission_Warsaw_Citadel; do [ -f $F/$NAME.uasset ] || { echo "run build.sh first: no $NAME"; exit 1; }; done
cp $C/placement.json $C/place.py $R/Saved/Warsaw/mission/ && echo "delivered to $R/Saved/Warsaw/mission"
