#!/bin/bash
# install_fire.sh   only in an installation window: waits until nobody holds my files, then the ruins' fire and the mills into Workshop and the logic test. Puts the old files back if either fails.
# FIRST=<seconds> longest wait for the files (2400)
C=D:/UE5Projects/RTS_Survival/Content/RTS_Survival/Blueprints/Environment/Velbert/Workshop; O=V:/RR_Velbert/workshop/backup_fire; L=V:/RR_Velbert/workshop/logs; unset WS_TRIAL WS_ONLY WS_BIG
cd D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/workshop
W=0; while :; do H=$(powershell -NoProfile -ExecutionPolicy Bypass -File held.ps1 | tr -d '\r'); [ -z "$H" ] && break; [ $W -ge ${FIRST:-2400} ] && { echo "still held, nothing done: $H"; exit 1; }; sleep 10; W=$((W+10)); done
grep -q vel-workshop V:/RR_Velbert/locks/install_window.txt || { echo "no window for vel-workshop: nothing done"; exit 1; }
rm -rf $O; mkdir -p $O/Fx; cp -p $C/BP_VEL_Mill_*.uasset $C/BP_VEL_Chimney.uasset $C/BP_VEL_GoodsShed.uasset $O/ && cp -p $C/Fx/*.uasset $O/Fx/ || { echo "no backup: nothing done"; exit 1; }
back() { cp -p $O/*.uasset $C/; cp -p $O/Fx/* $C/Fx/; [ -e $O/Fx/NS_VEL_Works_Fire.uasset ] || rm -f $C/Fx/NS_VEL_Works_Fire.uasset; echo "FAILED, old state back"; exit 1; }
rm -f $L/install_fire.log $L/test_fire.log
EXE=UnrealEditor-Cmd.exe WS_NULLRHI=-nullrhi sh ue.sh install_fire workshop_build.py WS_STEPS=fire,mills | tail -9
grep -aq "RESULT OK" $L/install_fire.log && ! grep -aq "Error saving" $L/install_fire.log || back
DEV=1 sh ed.sh workshop_test.py test_fire | tail -3
grep -aq "WSP.*RESULT OK" $L/test_fire.log || back
echo "INSTALLED $(date +%H:%M)"
