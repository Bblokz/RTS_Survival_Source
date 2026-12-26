#!/bin/bash
# run_trial8.sh <gen folder> <tag> <views> [request.py ...]   unsaved build on a PRIVATE COPY of the map plus pictures; the real Coop_Paris is only read for the copy.
R=D:/UE5Projects/RTS_Survival; T=$R/Source/Tools/ParisMap/terrain; W=$R/Saved/Paris/terrain; GEN=$1; TAG=$2; VIEWS=$3; shift 3
COPY=$R/Content/ParisTerrainTmp/TMP_Paris_terrain.umap      # req/private_copy.py puts it there
mkdir -p $W/$TAG; [ -f $COPY ] && { echo "STOP: a copy is still there, another trial runs"; exit 1; }
trap '[ -n "$PARIS_KEEP" ] && grep -q "private copy saved True" $W/logs/run_$TAG.txt && mv "$COPY" $W/$TAG/trial.umap; rm -f "$COPY"; rmdir $R/Content/ParisTerrainTmp' EXIT      # PARIS_KEEP=1: the built copy stays as <tag>/trial.umap for run_quiet_pair.sh
export PARIS_MAP=/Game/ParisTerrainTmp/TMP_Paris_terrain PARIS_DEV=1 PARIS_NOSAVE=1 PARIS_GEN=$GEN PARIS_TAG=$TAG PARIS_VIEWS=$VIEWS
bash $T/run_editor.sh gpu 1500 $T/req/private_copy.py $T/req/r2_build.py $T/req/settle.py $T/req/nav_save.py ${PARIS_KEEP:+$T/req/keep_copy.py} $T/req/shots.py "$@" > $W/logs/run_$TAG.txt 2>&1
echo "Default Material: $(grep -c 'Default Material will be used' $W/logs/editor.log)" >> $W/logs/run_$TAG.txt
