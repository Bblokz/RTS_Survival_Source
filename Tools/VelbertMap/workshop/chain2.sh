#!/bin/bash
# second pass: meshes, shell-hole materials, the Blueprints without own C++ classes. Waits for chain1 (textures, materials)
cd D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/workshop
until grep -q "RESULT" V:/RR_Velbert/workshop/logs/build_tex.log 2>/dev/null; do sleep 15; done
bash ue.sh build_mesh workshop_build.py WS_STEPS=meshes,holes,yard,railway
