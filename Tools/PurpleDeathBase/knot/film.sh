#!/bin/bash
# The knot in the game: film.sh null = headless check, still = some pictures, film = all of them. Output: Saved/PurpleFaction/units/spines/runs/pd_knot_<mode>/ and .log
R=D:/UE5Projects/RTS_Survival; MODE=${1:-null}; O=$R/Saved/PurpleFaction/base/knot; HOW=gpu; [ "$MODE" = null ] && HOW=null
E:/Python11/python.exe $R/Source/Tools/PurpleDeathBase/knot/knot_film.py $O/film_$MODE.txt $MODE > $O/film_parts_$MODE.txt
export MAP=/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall OWNER=pd-knot EXTRA="$EXTRA"
bash $R/Source/Tools/PurpleDeathGrowth/spines/play.sh $O/film_$MODE.txt pd_knot_$MODE $HOW
LOG=$R/Saved/PurpleFaction/units/spines/runs/pd_knot_$MODE.log
grep -aE "PDKNOT|PDKnot|NerveKnot|film_sight|LogPython: Error|Nerve Knot|LogScript: Warning|Accessed None" $LOG | sed 's/^\[[^]]*\]\[[^]]*\]//' | sort | uniq -c | cut -c1-260 | head -40
