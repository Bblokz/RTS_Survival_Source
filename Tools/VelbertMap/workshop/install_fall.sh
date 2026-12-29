#!/bin/bash
# install_fall.sh   round 7: big fall, prints in the yard, sooty slates of mill 1, covers with a crack of light. Only in an installation window: waits until nobody holds my files, builds into Workshop, runs the logic test. Puts the old files back if either fails.
# FIRST=<seconds> longest wait for the files (2400)
C=D:/UE5Projects/RTS_Survival/Content/RTS_Survival/Blueprints/Environment/Velbert/Workshop; O=V:/RR_Velbert/workshop/backup_fall; L=V:/RR_Velbert/workshop/logs; unset WS_TRIAL WS_ONLY WS_BIG
cd D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/workshop
W=0; while :; do H=$(powershell -NoProfile -ExecutionPolicy Bypass -File held.ps1 | tr -d '\r'); [ -z "$H" ] && break; [ $W -ge ${FIRST:-2400} ] && { echo "still held, nothing done: $H"; exit 1; }; sleep 10; W=$((W+10)); done
grep -q vel-workshop V:/RR_Velbert/locks/install_window.txt || { echo "no window for vel-workshop: nothing done"; exit 1; }
grep -aq GetIsBurning D:/UE5Projects/RTS_Survival/Binaries/Win64/UnrealEditor-RTS_Survival.dll || { echo "the Development library lacks GetIsBurning: nothing done"; exit 1; }
rm -rf $O; mkdir -p $O/Fx $O/Textures $O/Materials; cp -p $C/BP_VEL_WorkshopYard.uasset $O/ && cp -p $C/Textures/T_VEL_WS_Slate_*.uasset $C/Textures/T_VEL_WS_Metal_*.uasset $C/Textures/T_VEL_WS_Atlas_*.uasset $C/Textures/T_VEL_WS_Yard_*.uasset $O/Textures/ && cp -p $C/Materials/*.uasset $O/Materials/ || { echo "no backup: nothing done"; exit 1; }; cp -p $C/BP_VEL_Mill_*.uasset $C/BP_VEL_Chimney.uasset $C/BP_VEL_GoodsShed.uasset $O/ && cp -p $C/Fx/*.uasset $O/Fx/ || { echo "no backup: nothing done"; exit 1; }
back() { cp -p $O/*.uasset $C/; cp -p $O/Fx/* $C/Fx/; cp -p $O/Textures/* $C/Textures/; cp -p $O/Materials/* $C/Materials/; rm -f $C/Textures/T_VEL_WS_Print_*.uasset; for m in $C/Materials/*.uasset; do [ -f $O/Materials/$(basename $m) ] || rm -f $m; done; ls $O/Fx | grep -q Works_Burn || rm -f $C/Fx/NS_VEL_Works_Dust_[123].uasset $C/Fx/NS_VEL_Works_Burn_[123].uasset $C/Fx/NS_VEL_Works_Late_[123].uasset; echo "FAILED, old state back"; exit 1; }
rm -f $L/install_fall.log $L/test_fall.log
EXE=UnrealEditor-Cmd.exe WS_NULLRHI=-nullrhi sh ue.sh install_fall workshop_build.py WS_BIG=1 WS_STEPS=roof,crack,fall,yard_decals,yard,mills | tail -16
grep -aq "RESULT OK" $L/install_fall.log && ! grep -aq "Error saving" $L/install_fall.log || back
DEV=1 sh ed.sh workshop_test.py test_fall | tail -3
grep -aq "WSP.*RESULT OK" $L/test_fall.log || back
echo "INSTALLED $(date +%H:%M)"
