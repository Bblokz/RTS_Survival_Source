#!/bin/bash
# look_build.sh <tag>   materials and test meshes without the graphics card. LOOK_STEPS / ONLY pass through; NOMESH=1 leaves the meshes.
R=D:/UE5Projects/RTS_Survival; T=$R/Source/Tools/ParisMap/ruinlook; W=$R/Saved/Paris/ruins2/look
sh $T/ruinlook_cmd.sh look_material_build.py mat_$1 -nullrhi LOOK_STEPS=${LOOK_STEPS:-textures,master,holes,test}
grep -q "RUINLOOK MATERIAL DONE" $W/logs/mat_$1.log || exit 1
[ -n "$NOMESH" ] && exit 0
sh $T/ruinlook_cmd.sh look_meshes.py mesh_$1 -nullrhi; grep -q "RUINLOOK MESHES" $W/logs/mesh_$1.log
