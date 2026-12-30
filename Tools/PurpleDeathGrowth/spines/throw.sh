#!/bin/bash
# Plays scripts/throw_test.txt with bScytheThrowsDown off and on, and reads both. usage: throw.sh
R=D:/UE5Projects/RTS_Survival; S=$R/Source/Tools/PurpleDeathGrowth/spines; O=$R/Saved/PurpleFaction/units/spines/runs
for v in 0 1; do
  MAP=/Game/RTS_Survival/Maps/COOP/Coop_Paris EXTRA="-PurpleDeathScytheThrows=$v -PurpleDeathDifficulty=1 -PurpleDeathAmbush=1" bash $S/play.sh $S/scripts/throw_test.txt throw$v
done
python $S/throw.py $O/throw0.log $O/throw1.log
