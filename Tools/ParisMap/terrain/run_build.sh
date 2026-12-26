#!/bin/bash
# run_build.sh <tag>   full rebuild of the map from gen_r3/ without the graphics card: place, nav check, save. Development: packages bring new C++ classes.
# run_shots.sh <tag>   afterwards: loads the saved map fresh on the graphics card, asks the paths again and takes the pictures.
T=D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/terrain
PARIS_BOOT=$T/req/r2_build.py PARIS_DEV=1 PARIS_TAG=$1 bash $T/run_editor.sh null 1500 $T/req/settle.py $T/req/nav_save.py
