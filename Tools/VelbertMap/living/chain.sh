#!/bin/bash
# chain.sh   All asset steps in one run, then the logic test and the placing test (only when the assets are complete). Never more than one waiting job.
# VEL_ONLY=<steps>: builds only that one. Needs the living classes in the DebugGame DLL.
cd /d/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/living
bash run_cmdlet.sh build.py build_all render
L=V:/RR_Velbert/living/logs/build_all.log
for step in $(echo ${VEL_ONLY:-textures,materials,meshes,sounds,fx,props,train} | tr , " "); do grep -q "VELLIV STEP $step done" $L || { echo "step $step not complete, no tests"; exit 2; }; done
echo "=== logic"; bash test.sh logic
echo "=== place"; bash test.sh place 1500
