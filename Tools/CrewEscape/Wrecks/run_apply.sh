#!/bin/bash
# Usage: run_apply.sh <apply|verify|verify_then_apply> <label> <plan.json> [plan.json ...]
#   Plans: Saved/CrewEscape/Wrecks/plans/<MeshName>.json (MeshName = static mesh asset name, see inventory.json).
#   Report: Saved/CrewEscape/Wrecks/apply_<label>.json ; log: Saved/CrewEscape/Wrecks/logs/apply_<label>.log
#   Optional env CEW_PRE_VERIFY_FILES="a.json b.json": verify those plans first (proof of a previous save).
# One headless -nullrhi editor (DebugGame binary, memgate first; see run_headless.sh). Never run while another editor has these meshes open and unsaved.
MODE=$1; LABEL=$2; shift 2
PLANS=""; PRE=""
for p in ${CEW_PRE_VERIFY_FILES:-}; do PRE="$PRE$(cygpath -m "$(realpath "$p")");"; done
for p in "$@"; do PLANS="$PLANS$(cygpath -m "$(realpath "$p")");"; done
export CEW_PRE_VERIFY=$PRE CEW_MODE=$MODE CEW_PLANS=$PLANS CEW_REPORT=D:/UE5Projects/RTS_Survival/Saved/CrewEscape/Wrecks/apply_$LABEL.json
bash D:/UE5Projects/RTS_Survival/Source/Tools/CrewEscape/Wrecks/run_headless.sh \
  D:/UE5Projects/RTS_Survival/Source/Tools/CrewEscape/Wrecks/apply_hatch_plans.py "apply_$LABEL" | grep -a "CEW_APPLY\|exit\|Error" | cut -c1-600
