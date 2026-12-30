#!/bin/bash
# Still pictures of the Burrower's ripple and its dust: ripple_pictures.sh small|paris [null]
#   far = 45 m, near = 9 m, dust = where it comes up beside a truck, which has no gun whose smoke would hide the dust. Output: Saved/PurpleFaction/units/worms/ripple/<map>_*.png
# LOCKED=1 = the caller has the graphics card already.
R=D:/UE5Projects/RTS_Survival; OUT=$R/Saved/PurpleFaction/units/worms/ripple; MODE=${2:-gpu}; mkdir -p $OUT
if [ "$1" = paris ]; then
  . $R/Saved/PurpleFaction/units/play/paris_env.sh; PLACE=$FAR
else
  export PLACE="-10145 -18490" YAW=-90 BEGIN=15 MAP=/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall
fi
export OWNER=pd-worms EXTRA="-PDUnitsDuels" FPS=60
E:/Python11/python.exe - "$1" $OUT/$1.txt <<'P'
import math, os, sys
name, out = sys.argv[1:]
X, Y = map(int, os.environ["PLACE"].split())
YAW, T = float(os.environ["YAW"]), float(os.environ["BEGIN"])
PD = "/Game/RTS_Survival/Units/PurpleDeath/Burrower/BP_PD_Burrower.BP_PD_Burrower_C"
TRUCK = "/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/BreakthroughMechDepot/BF_MechanizedDepot_Truck.BF_MechanizedDepot_Truck_C"


def at(right):
    return "%d %d" % (X - right * math.sin(math.radians(YAW)), Y + right * math.cos(math.radians(YAW)))


# The truck is there from the start: without it nobody of player 1 sees the place, and it stays in the fog of war,
# which lifts within some four seconds. The small map itself is dark for its first 18 s.
lines = ["1 start", "%.2f unit prey 1 %s %d %s" % (T, at(2100), YAW - 90, TRUCK), "%.2f unit worm 2 %s %d %s" % (T, at(-2800), YAW + 90, PD)]
# -PDUnitsDuels gives it the order to attack: it drives from the left to the right.
for since, when, right, distance, shot in ((0, 7.0, 100, 4500, "far"), (7.05, 7.5, 150, 900, "near"), (7.55, 8.0, 500, 1800, "middle")):
    lines += ["%.2f view %s 30 %d -30 %d 60" % (T + since, at(right), distance, YAW), "%.2f shot %s_%s" % (T + when, name, shot)]
lines += ["%.2f view %s 60 1900 -28 %d 60" % (T + 8.05, at(1500), YAW)]
lines += ["%.2f shot %s_dust%02d" % (T + 9.5 + .15 * k, name, k) for k in range(40)] + ["%.2f quit" % (T + 16)]
lines.sort(key=lambda line: float(line.split()[0]))
open(out, "w", newline="\n").write("\n".join(lines) + "\n")
P
bash $R/Source/Tools/PurpleDeathGrowth/spines/play.sh $OUT/$1.txt pd_ripple_$1 $MODE
mv $R/Saved/PurpleFaction/units/spines/runs/pd_ripple_$1/$1_*.png $OUT/ 2>/dev/null; ls $OUT
grep -aE "LogMaterial.*(PD_|Soil|Ripple)|LogNiagara: (Error|Warning).*Soil|Failed to compile" $R/Saved/PurpleFaction/units/spines/runs/pd_ripple_$1.log | cut -c1-300 | head
