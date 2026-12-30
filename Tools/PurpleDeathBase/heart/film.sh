#!/bin/bash
# The heart in the game: film.sh <null|gpu> <1|2>; null = headless check, gpu = pictures; 1 = rest, low view, eggs, hard beat; 2 = attacked, weak, death.
# Output: Saved/PurpleFaction/units/spines/runs/pd_heart<1|2>_<mode>/ and .log
R=D:/UE5Projects/RTS_Survival; MODE=${1:-null}; N=${2:-1}; O=$R/Saved/PurpleFaction/base/heart; DRY=dry; [ "$MODE" = gpu ] && DRY=
E:/Python11/python.exe $R/Source/Tools/PurpleDeathBase/heart/heart_film.py $O/film$N.txt $N $DRY
export MAP=/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall OWNER=pd-heart EXTRA="$EXTRA"
bash $R/Source/Tools/PurpleDeathGrowth/spines/play.sh $O/film$N.txt pd_heart${N}_$MODE $MODE
LOG=$R/Saved/PurpleFaction/units/spines/runs/pd_heart${N}_$MODE.log
grep -aE "PDHEART|PDHeart|PD_Heart|Living Heart|Accessed None|Fatal error" $LOG | grep -v "StaticMesh" | sed 's/^\[[^]]*\]\[[^]]*\]//' | sort | uniq -c | cut -c1-260 | head -40
