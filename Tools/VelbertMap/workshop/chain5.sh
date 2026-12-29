#!/bin/bash
# chain5.sh   the mill's source from V: into Source, both builds, logic test, fire and smoke in play, yard of the trial folder. Takes the source back if a build fails.
W=D:/UE5Projects/RTS_Survival/Source/RTS_Survival/Environment/Velbert/Workshop; N=V:/RR_Velbert/workshop/src; O=V:/RR_Velbert/workshop/src_old
cd D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/workshop
mkdir -p $O; cp $W/VelbertMill.* $O/; cp $N/VelbertMill.* $W/
for K in dbg dev; do
  python ../../WarsawMap/shared_build.py $K vel-workshop > V:/RR_Velbert/workshop/logs/cpp_$K.log 2>&1; X=$?; echo "build $K exit $X"
  if [ $X != 0 ]; then tail -25 V:/RR_Velbert/workshop/logs/cpp_$K.log; cp $O/VelbertMill.* $W/; echo "source taken back"; exit 1; fi
done
sh ed.sh workshop_test.py test_r5 | tail -4
KIND=gpu sh ed.sh workshop_play.py play_p1 TAG=p1
KIND=gpu sh ed.sh workshop_pics.py pics_t1 TAG=t1 WS_TRIAL=1 SHOTS=yard+whole+mill3_lit
