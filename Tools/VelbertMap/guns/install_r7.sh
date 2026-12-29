#!/bin/sh
# Round 7: textures and material of the atlas Duds, the five graves with the new tails and cases, the collision per section of gun places 1 and 3 (shot test passed 29 Dec 10:11), then the audit, which must say "91 meshes, 0 with a fault". About three minutes.
#   EDITOR=dev python Source/Tools/VelbertMap/run_locked.py ue vel-guns --wait 240 -- sh Source/Tools/VelbertMap/guns/install_r7.sh        (DebugGame: without EDITOR=dev, with --debuggame)
H=D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/guns; L=V:/RR_Velbert/guns/logs
VG_ATLAS=Duds VG_STEPS=materials,meshes sh $H/install.sh Grave_Dud500,Grave_Dud1000,Grave_DudCookie,Grave_DudSticks,Grave_Opened || exit 1
cp $L/install.log $L/install_r7_graves.log
VG_STEPS=nets sh $H/install.sh Place1_Sound,Place3_Sound || exit 1
sh $H/ue.sh $H/ue_build.py audit VG_STEPS=audit
