#!/bin/bash
# run_after.sh <tag>   (ONLY_GROUND=1: stop after the material)   graphics part after a saved build: ground material (needs its files free), all pictures, frame cost in the real game
T=D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/terrain; L=D:/UE5Projects/RTS_Survival/Saved/Paris/terrain/logs; M=D:/UE5Projects/RTS_Survival/Content/RTS_Survival/Blueprints/Environment/Paris/Terrain
for i in $(seq 90); do python -c "open('$M/M_RTS_Landscape_Paris.uasset','r+b'); open('$M/Textures/T_Paris_Setts_D.uasset','r+b')" 2>/dev/null && break; sleep 10; done
bash $T/run_cmdlet_render.sh $T/paris_ground_material.py ground_material | grep "PARIS_\|exit\|Error saving" | cut -c1-300
[ -n "$ONLY_GROUND" ] && exit
PARIS_LOOK=1 bash $T/run_shots.sh $1
bash $T/run_perf.sh $1
