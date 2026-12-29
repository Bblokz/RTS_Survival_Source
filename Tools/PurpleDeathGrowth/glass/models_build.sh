#!/bin/bash
# Builds the game meshes of the glass test (FBX, textures, previews). usage: bash models_build.sh [Crawler CrawlerToday Ram Growth] [-- --draft|--no-preview]
export MSYS_NO_PATHCONV=1
R=D:/UE5Projects/RTS_Survival; W=$R/Saved/PurpleFaction/glass_test/models; mkdir -p $W
NAMES=(); while [ $# -gt 0 ] && [ "$1" != "--" ]; do NAMES+=("$1"); shift; done; shift
[ ${#NAMES[@]} = 0 ] && NAMES=(Crawler CrawlerToday Ram Growth)
for n in "${NAMES[@]}"; do
  (nice -n 10 D:/Blender/BlenderSoftware/4.0/blender.exe --background --factory-startup -t 3 --python-exit-code 1 \
    --python $R/Source/Tools/PurpleDeathGrowth/glass/generate_glass_models.py -- $n "$@" > $W/log_$n.txt 2>&1; echo "$n exit $?") &
done; wait
for n in "${NAMES[@]}"; do grep -hE "^(UV|BAKE|HEAL|GLASS|BUILT)|Error|error" $W/log_$n.txt | cut -c1-330; done
