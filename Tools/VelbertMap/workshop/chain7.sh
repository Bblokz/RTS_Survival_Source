#!/bin/bash
# chain7.sh   the fire of mill 2 at an open place: trial build, film of the fall and of the embers, then the yard in the map
cd D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/workshop
rm -f V:/RR_Velbert/workshop/logs/build_t5.log
WS_NULLRHI=-nullrhi sh ue.sh build_t5 workshop_build.py WS_TRIAL=1 WS_STEPS=mills WS_ONLY=BP_VEL_Mill
grep -aq "RESULT OK" V:/RR_Velbert/workshop/logs/build_t5.log || { echo "trial build failed"; exit 1; }
unset WS_TRIAL WS_STEPS WS_ONLY
KIND=gpu sh ed.sh workshop_play.py play_p3 TAG=p3 FILM=embers
KIND=gpu sh ed.sh workshop_pics.py pics_r5 TAG=r5 SHOTS=yard_stands+yard_column+mill3_lit
