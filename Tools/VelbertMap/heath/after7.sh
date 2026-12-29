#!/bin/bash
# after7.sh <tag>: waits for the trial import, proves it, then pictures and routes on own copies of the map (two queues)
cd /d/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/heath; L=/v/RR_Velbert/heath/logs
HEATH7=trial DEV=1 sh cmdlet.sh prove7.py prove7 150 20 | grep -a "PROVE7\|Error\|exit" | cut -c1-700
DEV=1 bash look.sh $1 req_pics7.py > $L/look7.out 2>&1 &
DEV=1 bash nav.sh r7 req_round7.py > $L/nav7.out 2>&1
grep -aE "not as wanted|reach median|corners over|closed 1|FAIL|Error" $L/nav7.out | cut -c1-300
wait; tail -4 $L/look7.out | cut -c1-300
