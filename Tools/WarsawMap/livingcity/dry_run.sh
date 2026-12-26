#!/bin/sh
# sh dry_run.sh [others]   Copies Ger_Warschau to TMP_WarsawCity in this package's folder, places the living city there and saves that copy. Delete it after the pictures: rm .../LivingCity/TMP_WarsawCity.umap
R=D:/UE5Projects/RTS_Survival; H=$R/Content/RTS_Survival/Blueprints/Environment/Warsaw/LivingCity
MAP=$(ls $R/Content/RTS_Survival/Maps/GerMissions/Ger_Warschau/Ger_Warschau.umap $R/Content/RTS_Survival/Maps/GerMissions/Ger_Warschau.umap 2>/dev/null | head -1)
[ -n "$MAP" ] || { echo "no Ger_Warschau.umap yet"; exit 1; }
cp "$MAP" "$H/TMP_WarsawCity.umap" || exit 1
WIDTH=1800 sh $R/Source/Tools/WarsawMap/livingcity/run_headless.sh $R/Source/Tools/WarsawMap/livingcity/dry_run.py dry_run "$1 $(date -r "$MAP" +%H:%M:%S)"
