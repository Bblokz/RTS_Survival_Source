#!/bin/bash
# The egg in the game: film.sh null = headless check, film.sh gpu = pictures. Output: Saved/PurpleFaction/units/spines/runs/pd_egg_<mode>/ and .log
R=D:/UE5Projects/RTS_Survival; MODE=${1:-null}; O=$R/Saved/PurpleFaction/base/egg; DRY=dry; [ "$MODE" = gpu ] && DRY=
E:/Python11/python.exe $R/Source/Tools/PurpleDeathBase/egg/egg_film.py $O/film_$MODE.txt $DRY > $O/film_parts.txt
export MAP=/Game/RTS_Survival/Maps/UnitTests/RTS_ToCopySmall OWNER=pd-egg EXTRA="$EXTRA"
bash $R/Source/Tools/PurpleDeathGrowth/spines/play.sh $O/film_$MODE.txt pd_egg_$MODE $MODE
grep -aE "PDEGG|PDEgg|PD_Egg|Failed to compile Material" $R/Saved/PurpleFaction/units/spines/runs/pd_egg_$MODE.log | sed 's/^\[[^]]*\]\[[^]]*\]//' | sort | uniq -c | cut -c1-260 | head -40
