#!/bin/bash
# install_yard.sh   only in an installation window: the yard of the trial folder into Workshop (two decal pictures, their materials, BP_VEL_WorkshopYard), then the logic test. Puts the old files back if either fails.
C=D:/UE5Projects/RTS_Survival/Content/RTS_Survival/Blueprints/Environment/Velbert/Workshop; O=V:/RR_Velbert/workshop/backup_yard; unset WS_TRIAL
cd D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/workshop
rm -rf $O; mkdir -p $O/Textures $O/Materials; cp -p $C/BP_VEL_WorkshopYard.uasset $O/ && cp -p $C/Textures/T_VEL_WS_Yard_*.uasset $O/Textures/ && cp -p $C/Materials/MI_VEL_WS_Decal_*.uasset $O/Materials/ || { echo "no backup: nothing done"; exit 1; }
back() { cp -p $O/*.uasset $C/; cp -p $O/Textures/* $C/Textures/; cp -p $O/Materials/* $C/Materials/; echo "FAILED, old state back"; exit 1; }
export WS_NULLRHI=-nullrhi
rm -f V:/RR_Velbert/workshop/logs/install_yard.log V:/RR_Velbert/workshop/logs/test_yard.log
sh ue.sh install_yard workshop_build.py WS_STEPS=yard_decals,yard | tail -6
grep -aq "RESULT OK" V:/RR_Velbert/workshop/logs/install_yard.log && ! grep -aq "Error saving" V:/RR_Velbert/workshop/logs/install_yard.log || back
sh ed.sh workshop_test.py test_yard | tail -3
grep -aq "WSP.*RESULT OK" V:/RR_Velbert/workshop/logs/test_yard.log || back
echo "INSTALLED $(date +%H:%M)"
