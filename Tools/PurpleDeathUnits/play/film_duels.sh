#!/bin/bash
# The six duels of duel_film.py on RTS_ToCopySmall: film_duels.sh gpu makes the pictures, film_duels.sh null only plays them.
# A second word plays only some: film_duels.sh null ram_tank,quill
# Elsewhere: PLACE="x y" MAP=/Game/... film_duels.sh gpu. Units and guns of the map within 200 m are cleared, headquarters are not.
# Output: Saved/PurpleFaction/units/spines/runs/pd_duels/f00000.png ... and pd_duels.log (lines PD_DUELS)
R=D:/UE5Projects/RTS_Survival; MODE=${1:-null}; OUT=$R/Saved/PurpleFaction/units/play; DRY=dry
[ "$MODE" = gpu ] && DRY=
E:/Python11/python.exe $R/Source/Tools/PurpleDeathUnits/play/duel_film.py $OUT/duels.txt $DRY $2
export MAP=${MAP:-/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall} EXTRA="$EXTRA -PDUnitsDuels" OWNER=${OWNER:-pd-units-play}
bash $R/Source/Tools/PurpleDeathGrowth/spines/play.sh $OUT/duels.txt pd_duels $MODE
grep -aoE "PD_DUELS .*" $R/Saved/PurpleFaction/units/spines/runs/pd_duels.log | awk '{k=$2$5; if (k!=last) print prev; prev=$0; last=k} END {print prev}'
