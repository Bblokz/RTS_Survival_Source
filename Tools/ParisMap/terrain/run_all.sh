#!/bin/bash
# run_all.sh <gen folder> <tag>   everything after a generator run, without graphics: ground material, road meshes, build, checks, save
T=D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/terrain
bash $T/run_cmdlet_render.sh $T/paris_ground_material.py ground_material | cut -c1-250
bash $T/run_roads.sh
PARIS_GEN=$1 bash $T/run_build.sh $2
