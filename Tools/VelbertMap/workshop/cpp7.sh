#!/bin/bash
# cpp7.sh   round 7: the mill's source from V: into Source and both builds; takes it back if a build fails
W=D:/UE5Projects/RTS_Survival/Source/RTS_Survival/Environment/Velbert/Workshop; N=V:/RR_Velbert/workshop/src7; O=V:/RR_Velbert/workshop/src_old7; L=V:/RR_Velbert/workshop/logs
cd D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/workshop
mkdir -p $O; cp $W/VelbertMill.* $W/VelbertWorkshopParts.* $O/; cp $N/VelbertMill.* $N/VelbertWorkshopParts.* $W/
for K in ${KINDS:-dbg dev}; do
  python ../../WarsawMap/shared_build.py $K vel-workshop > $L/cpp7_$K.log 2>&1; X=$?; echo "build $K exit $X $(date +%H:%M)"
  if [ $X != 0 ]; then tail -25 $L/cpp7_$K.log; cp $O/* $W/; echo "source taken back"; exit 1; fi
done
