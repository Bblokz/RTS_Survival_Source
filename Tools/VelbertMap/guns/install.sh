#!/bin/sh
# VG_STEPS=nets corrects only the collision per section. install.sh [mesh names, comma separated]: puts changed meshes in place of the old ones, about two minutes. Stops before it starts if another program holds one of the files (then: installation window, contract section 3).
#   python Source/Tools/VelbertMap/run_locked.py ue vel-guns --wait 240 --debuggame -- sh Source/Tools/VelbertMap/guns/install.sh
R=D:/UE5Projects/RTS_Survival; H=$R/Source/Tools/VelbertMap/guns; N=${1:-Place1_Destroyed,Place2_Destroyed,Place3_Destroyed}
python - "$N" <<'P' || exit 3
import sys
held = []
for n in sys.argv[1].split(","):
    f = "D:/UE5Projects/RTS_Survival/Content/RTS_Survival/Blueprints/Environment/Velbert/Guns/Meshes/SM_VEL_GUN_%s.uasset" % n
    try:
        open(f, "r+b").close()
    except OSError as e:
        held.append("%s: %s" % (n, e))
print("HELD, nothing changed: %s" % held if held else "files free")
sys.exit(bool(held))
P
sh $H/ue.sh $H/ue_build.py install VG_STEPS=${VG_STEPS:-meshes} "VG_ONLY=$N"
grep -qa "VELGUNS RESULT OK" V:/RR_Velbert/guns/logs/install.log && ! grep -qa "Error saving" V:/RR_Velbert/guns/logs/install.log && echo "INSTALL OK" || { echo "INSTALL FAILED"; exit 1; }
