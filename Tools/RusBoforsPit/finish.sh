#!/bin/bash
# finish.sh   Waits (max 60 min) until no Unreal process of this project runs, then: saves the BXP step, checks, runs the pit test. Does not build.
cd /d/UE5Projects/RTS_Survival; T=Source/Tools/RusBoforsPit
busy() { powershell -NoProfile -c "@(Get-CimInstance Win32_Process -Filter \"Name like 'UnrealEditor%'\" | Where-Object { \$_.CommandLine -match 'RTS_Survival.uproject' }).Count" | tr -d '\r'; }
free=0
for i in $(seq 1 240); do [ "$(busy)" = "0" ] && { free=1; break; }; sleep 15; done
[ $free = 1 ] || { echo "still busy after an hour, nothing done"; exit 2; }
echo "free $(date +%T)"
BP_STEPS=bxp bash $T/ue.sh ue_build.py build4 | tail -4
bash $T/ue.sh ue_check.py check
# No build here: DebugGame must already be linked with -BoforsPitValidate in it (2026-12-23: one shared link by the COOP QA session).
# A build that links needs -NoEngineChanges until the engine's link lists are repaired.
PIT_VIEWS='rts:820,900,1150:0,0,0:55;low:1150,-650,420:0,0,20:50;crew:-430,330,330:-90,10,40:60;side:-520,-420,380:-60,0,30:60' bash "D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/InfantryAnimations/TeamWeaponCrew/D_Refined/Unreal/pit_tests.sh" boforspit BoforsPitValidate
