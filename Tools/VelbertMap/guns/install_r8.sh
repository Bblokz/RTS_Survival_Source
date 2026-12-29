#!/bin/sh
# Round 8: only the three maps of the atlas Works (spent cases, sandbag walls) and the save of its material; then the audit, which must say "91 meshes, 0 with a fault". About two minutes.
#   EDITOR=dev python Source/Tools/VelbertMap/run_locked.py ue vel-guns --wait 240 -- sh Source/Tools/VelbertMap/guns/install_r8.sh
R=D:/UE5Projects/RTS_Survival; H=$R/Source/Tools/VelbertMap/guns; L=V:/RR_Velbert/guns/logs/install_r8.log
python - <<'P' || exit 3
import sys
held = []
for n in ("Textures/T_VEL_GUN_Works_BC", "Textures/T_VEL_GUN_Works_N", "Textures/T_VEL_GUN_Works_ORM", "Materials/MI_VEL_GUN_Works"):
    try:
        open("D:/UE5Projects/RTS_Survival/Content/RTS_Survival/Blueprints/Environment/Velbert/Guns/%s.uasset" % n, "r+b").close()
    except OSError as e:
        held.append("%s: %s" % (n, e))
print("HELD, nothing changed: %s" % held if held else "files free")
sys.exit(bool(held))
P
sh $H/ue.sh $H/ue_build.py install_r8 VG_STEPS=materials VG_ATLAS=Works
grep -qa "VELGUNS RESULT OK" $L && ! grep -qa "Error saving" $L && echo "INSTALL OK" || { echo "INSTALL FAILED"; exit 1; }
sh $H/ue.sh $H/ue_build.py audit VG_STEPS=audit
