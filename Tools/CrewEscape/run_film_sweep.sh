#!/bin/bash
# Films one wreck per hatch kind (fire hidden, close camera) and builds a contact sheet per escapee
# (Saved/CrewEscape/Sweep/<label>_<soldier>.jpg) from his emerge to his reveal. One film at a time (memgate).
# Usage: run_film_sweep.sh [label:ETankSubtype:survivors:death:kind ...]  (default: the list below)
cd /d/UE5Projects/RTS_Survival || exit 1
HIDE="-dpcvars=fx.EnableNiagaraSpriteRendering=0,fx.EnableNiagaraRibbonRendering=0,fx.EnableNiagaraMeshRendering=0"
LIST=("$@")
[ ${#LIST[@]} -eq 0 ] && LIST=(sw_tt:Tank_TigerH1:2:Regular:TurretTop sw_tr:Tank_PantherG:1:Regular:TurretRear
  sw_ht:Tank_T34_85:2:Regular:HullTop sw_belly:Tank_IS_2:2:Regular:Belly sw_rear:Tank_PantherG:2:Regular:Rear
  sw_side:Tank_T28:1:Regular:Side sw_door:Tank_Sdkfz_231:1:Regular:Door sw_ot:Tank_SU_76:1:Regular:OpenTop
  sw_ring:Tank_T34_85:1:CookOff:TurretRing)
for item in "${LIST[@]}"; do
  IFS=: read -r LABEL TANK SURV DEATH KIND <<< "$item"
  bash Source/Tools/CrewEscape/memgate.sh 25 1800 > /dev/null
  echo "== $LABEL $TANK $DEATH $KIND"
  bash Source/Tools/CrewEscape/run_crew_demo.sh "$LABEL" "$TANK" "$SURV" "$DEATH" "$KIND" -TurretTossDemoCloseFilm "$HIDE" -TurretTossDemoOwner=1 \
    | grep -E "roll|emerge|steer|body_stop|reveal|hatch_|abort|Fatal|frames" | sed 's/run=[0-9]* //' | cut -c1-200
  python Source/Tools/CrewEscape/sweep_sheets.py "$LABEL"
done
