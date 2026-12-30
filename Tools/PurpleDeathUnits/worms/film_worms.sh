#!/bin/bash
# The eight duels of the worms of duel_film.py on RTS_ToCopySmall: film_worms.sh gpu makes the pictures, film_worms.sh null only plays them.
# A second word plays only some: film_worms.sh null lasher_tank,burrower
# Elsewhere: PLACE="x y" MAP=/Game/... film_worms.sh gpu. Units and guns of the map within 200 m are cleared, headquarters are not.
# Output: Saved/PurpleFaction/units/spines/runs/pd_worm_duels/f00000.png ... and pd_worm_duels.log (lines PD_DUELS)
R=D:/UE5Projects/RTS_Survival; MODE=${1:-null}; OUT=$R/Saved/PurpleFaction/units/worms; DRY=dry
[ "$MODE" = gpu ] && DRY=
E:/Python11/python.exe $R/Source/Tools/PurpleDeathUnits/worms/duel_film.py $OUT/duels.txt $DRY $2
export MAP=${MAP:-/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall} EXTRA="$EXTRA -PDUnitsDuels" OWNER=${OWNER:-pd-worms}
bash $R/Source/Tools/PurpleDeathGrowth/spines/play.sh $OUT/duels.txt pd_worm_duels $MODE
grep -aoE "PD_DUELS .*" $R/Saved/PurpleFaction/units/spines/runs/pd_worm_duels.log | awk '{k=$2$5; if (k!=last) print prev; prev=$0; last=k} END {print prev}'
