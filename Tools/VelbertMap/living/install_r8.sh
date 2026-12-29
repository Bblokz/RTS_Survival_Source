#!/bin/bash
# install_r8.sh [plan]   ONLY in an install window that names vel-living. Atlas of round 8 (deeper timber). With "plan" also r8/plan.json (40 more quiet things), only when main allows it after the frame cost.
export MSYS_NO_PATHCONV=1; unset VEL_LIV_OUT VEL_LIV_TRIAL
grep -q vel-living V:/RR_Velbert/locks/install_window.txt 2>/dev/null || { echo "no install window for vel-living, nothing changed"; exit 3; }
R=D:/UE5Projects/RTS_Survival; T=$R/Source/Tools/VelbertMap; L=V:/RR_Velbert/living; B=$L/r8/before/files; C=$R/Content/RTS_Survival/Blueprints/Environment/Velbert/Living; set -e
mkdir -p $B; cp -n $L/plan.json $L/textures/T_VEL_LIV_*.png $C/Materials/T_VEL_LIV_*.uasset $B/
python $T/living/textures.py
VEL_DEV=1 VEL_ONLY=textures bash $T/living/run_cmdlet.sh build.py build_r8 render | tee $L/logs/install_r8.txt
grep -q "DONE errors: 0" $L/logs/install_r8.txt && ! grep -q "Error saving" $L/logs/build_r8.log || { echo "BUILD FAILED, plan.json not changed"; exit 1; }
if [ "$1" = plan ]; then
  python - <<'P' || { echo "atlas is in, plan.json NOT changed: r8/plan.json does not build on the plan in use; run plan_r8.py again"; exit 1; }
import json, sys
old, new = [json.load(open("V:/RR_Velbert/living/" + f))["items"] for f in ("plan.json", "r8/plan.json")]
sys.exit(0 if new[:len(old)] == old else 1)
P
  cp $L/r8/plan.json $L/plan.json
fi
echo "living: round 8 installed ${1:-(atlas only)}"
