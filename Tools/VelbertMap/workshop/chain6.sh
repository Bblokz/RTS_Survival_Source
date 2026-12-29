#!/bin/bash
# chain6.sh   trial mills with the fire, then the film in a running game and a few pictures of the yard in the map
cd D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/workshop
rm -f V:/RR_Velbert/workshop/logs/build_t4.log
WS_NULLRHI=-nullrhi sh ue.sh build_t4 workshop_build.py WS_TRIAL=1 WS_STEPS=fire,mills WS_ONLY=BP_VEL_Mill
grep -aq "RESULT OK" V:/RR_Velbert/workshop/logs/build_t4.log || { echo "trial build failed"; exit 1; }
unset WS_TRIAL WS_STEPS WS_ONLY
KIND=gpu sh ed.sh workshop_play.py play_p2 TAG=p2
KIND=gpu sh ed.sh workshop_pics.py pics_r5 TAG=r5 SHOTS=yard_stands+yard_column+mill3_lit
